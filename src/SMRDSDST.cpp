#include <sstream>
#include "SMRDSDST.h"
#include <algorithm>
#include <cmath>
#include <random>
#include <iostream>
#include <cassert>
#include <limits>
#include <stdexcept>
#include <atomic>
#include <cstdlib>

namespace {
int countRebuild = 0;
int countConcat = 0;

std::mt19937& threadRng() {
    static std::atomic<unsigned> threadCounter{0};
    thread_local std::mt19937 generator = [] {
        const char* seedEnv = std::getenv("SEED");
        const unsigned index = threadCounter.fetch_add(1);
        if (seedEnv != nullptr) {
            return std::mt19937(
                static_cast<unsigned>(std::strtoul(seedEnv, nullptr, 10)) +
                index);
        }
        std::random_device randomDevice;
        return std::mt19937(randomDevice());
    }();
    return generator;
}
}

SMRDSDST::SMRDSDST(std::string filename){	  
	
	std::string line; 
    std::ifstream ifs;
	ifs.open(filename);		

	if ( ifs.is_open()){
		
		getline(ifs,line);
        std::stringstream header(line);
        int numberMachinesDisregard;
        header >> numberJobs >> numberMachinesDisregard;
            
		getline(ifs,line);        
        getline(ifs, line); // ignora as duas linhas com 0

        release.resize(numberJobs);
        processing.resize(numberJobs);
        setup.assign(numberJobs + 1, std::vector<int>(numberJobs, 0));

        for (int i = 0; i < numberJobs; ++i) {
            getline(ifs, line);
            std::stringstream ssJob(line);
            int idDisregard, dueDateDisregard;

            ssJob >> idDisregard >> release[i] >> processing[i] >> dueDateDisregard;
        }

        for (int i = 0; i <= numberJobs; ++i) {
            for (int j = 0; j < numberJobs; ++j) {
                ifs >> setup[i][j];
            }
        }
        ifs.close();
	} else{
		std::cout << "Could not open file! \n"<< filename << std::endl;
	}	
}

solSMRDSDST SMRDSDST::construction() {
    solSMRDSDST solution = constructionByMode();
    if (traceEnabled) {
        recordCandidate(solution, 0);
    }
    return solution;
}

void SMRDSDST::enableConvergenceTrace(int replicas, int mcl) {
    traceEnabled = true;
    traceReplicas = std::max(1, replicas);
    traceMcl = std::max(1, mcl);
    traceNeighborCalls.store(0);
    traceBest.store(std::numeric_limits<double>::infinity());
    traceStart = std::chrono::steady_clock::now();
    std::lock_guard<std::mutex> lock(traceMutex);
    trace.clear();
}

void SMRDSDST::recordCandidate(const solSMRDSDST& candidate,
                               long long calls) {
    double best = traceBest.load();
    while (candidate.evalSol < best) {
        if (traceBest.compare_exchange_weak(best, candidate.evalSol)) {
            const double elapsed =
                std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - traceStart)
                    .count();
            std::lock_guard<std::mutex> lock(traceMutex);
            trace.push_back({elapsed,
                             static_cast<double>(calls) /
                                 (static_cast<double>(traceReplicas) * traceMcl),
                             calls, candidate.evalSol});
            return;
        }
    }
}

std::vector<ConvergencePoint> SMRDSDST::convergenceTrace() {
    std::lock_guard<std::mutex> lock(traceMutex);
    std::vector<ConvergencePoint> copy = trace;
    std::sort(copy.begin(), copy.end(),
              [](const ConvergencePoint& a, const ConvergencePoint& b) {
                  return a.makespan > b.makespan;
              });
    return copy;
}

long long SMRDSDST::neighborCalls() const {
    return traceNeighborCalls.load();
}

double SMRDSDST::estimatedPtl() const {
    return static_cast<double>(traceNeighborCalls.load()) /
           (static_cast<double>(traceReplicas) * traceMcl);
}

solSMRDSDST SMRDSDST::constructionByMode() {
    switch (initialConstructionMode) {
    case InitialConstructionMode::Random:
        return constructionRandom();
    case InitialConstructionMode::Grasp:
        break;
    case InitialConstructionMode::Beam:
        break;
    }

    const int constructionIndex = constructionCounter.fetch_add(1);
    const double previousRandomCount =
        std::floor(constructionIndex * initialRandomPercent);
    const double currentRandomCount =
        std::floor((constructionIndex + 1) * initialRandomPercent);
    if (currentRandomCount > previousRandomCount) {
        return constructionRandom();
    }

    if (initialConstructionMode == InitialConstructionMode::Grasp) {
        return constructionGRASP(initialRclPercent);
    }

    return constructionBeamSearch(initialBeamWidth, initialBeamSize,
                                  initialBeamGamma);
}

void SMRDSDST::setConstructionMode(const std::string& mode,
                                    double rclPercent, int beamWidth,
                                    int beamSize, double beamGamma,
                                    double randomPercent) {
    if (mode == "random") {
        initialConstructionMode = InitialConstructionMode::Random;
    } else if (mode == "grasp") {
        initialConstructionMode = InitialConstructionMode::Grasp;
    } else if (mode == "beam") {
        initialConstructionMode = InitialConstructionMode::Beam;
    } else {
        throw std::invalid_argument(
            "construction mode must be random, grasp or beam");
    }

    initialRclPercent = rclPercent;
    initialBeamWidth = beamWidth;
    initialBeamSize = beamSize;
    initialBeamGamma = beamGamma;
    initialRandomPercent = std::clamp(randomPercent, 0.0, 1.0);
    constructionCounter.store(0);
}

void SMRDSDST::setNeighborMode(const std::string& mode) {
    if (mode == "guided") {
        randomNeighborMode = false;
    } else if (mode == "random") {
        randomNeighborMode = true;
    } else {
        throw std::invalid_argument(
            "neighbor mode must be guided or random");
    }
}

void SMRDSDST::setNeighborCandidates(int count) {
    if (count < 1) {
        throw std::invalid_argument("neighbor candidates must be >= 1");
    }
    guidedCandidateCount = count;
}

const std::vector<std::string>& SMRDSDST::neighborOperatorNames() {
    static const std::vector<std::string> names = {
        "swap",            "insertion",        "lblock_insertion",
        "inversion",       "swap_guided",      "insertion_guided",
        "setup_swap",      "setup_insertion",  "setup_inversion",
        "setup_lblock"};
    return names;
}

void SMRDSDST::setNeighborOperators(const std::string& spec) {
    const std::vector<std::string>& names = neighborOperatorNames();
    std::vector<int> enabled;
    const bool isMask =
        spec.size() == names.size() &&
        spec.find_first_not_of("01") == std::string::npos;
    if (isMask) {
        for (std::size_t index = 0; index < spec.size(); ++index) {
            if (spec[index] == '1') {
                enabled.push_back(static_cast<int>(index));
            }
        }
    } else {
        std::stringstream stream(spec);
        std::string token;
        while (std::getline(stream, token, ',')) {
            const auto found = std::find(names.begin(), names.end(), token);
            if (found == names.end()) {
                throw std::invalid_argument("unknown neighbor operator: " +
                                            token);
            }
            const int index = static_cast<int>(found - names.begin());
            if (std::find(enabled.begin(), enabled.end(), index) ==
                enabled.end()) {
                enabled.push_back(index);
            }
        }
        std::sort(enabled.begin(), enabled.end());
    }
    if (enabled.empty()) {
        throw std::invalid_argument(
            "at least one neighbor operator must be enabled");
    }
    enabledOperators = enabled;
}

std::string SMRDSDST::enabledOperatorNames() const {
    std::string text;
    for (int index : enabledOperators) {
        text += (text.empty() ? "" : ",") + neighborOperatorNames()[index];
    }
    return text;
}

solSMRDSDST SMRDSDST::constructionRandom() {
    solSMRDSDST solution;
    std::mt19937& generator = threadRng();

    for (int job = 1; job <= numberJobs; ++job) {
        solution.sequence.push_back(job);
    }

    std::shuffle(solution.sequence.begin(), solution.sequence.end(), generator);

    solution.evalSol = evaluate(solution);
    solution.Nup = false;
    solution.Ndown = false;

    return solution;
}

// segundo metodo de construção GRASP do artigo de Anand. A cada passo, escolhe um job aleatório do RCL (Restricted Candidate List) baseado no idle time induzido
solSMRDSDST SMRDSDST::constructionGRASP(double rclPercent) {
    rclPercent = std::clamp(rclPercent, 0.0, 1.0);

    std::mt19937& generator = threadRng();
    std::vector<int> remainingJobs;
    remainingJobs.reserve(numberJobs);
    for (int job = 1; job <= numberJobs; ++job) {
        remainingJobs.push_back(job);
    }

    std::sort(remainingJobs.begin(), remainingJobs.end(),
              [this](int left, int right) {
                  if (release[left - 1] != release[right - 1]) {
                      return release[left - 1] < release[right - 1];
                  }
                  return left < right;
              });

    const int firstRclSize = std::max(
        1, static_cast<int>(std::ceil(rclPercent * remainingJobs.size())));
    std::uniform_int_distribution<int> firstDistribution(
        0, firstRclSize - 1);
    const int firstJob = remainingJobs[firstDistribution(generator)];

    solSMRDSDST solution;
    solution.sequence.push_back(firstJob);
    remainingJobs.erase(std::find(remainingJobs.begin(), remainingJobs.end(),
                                  firstJob));

    int currentTime = release[firstJob - 1] + processing[firstJob - 1] +
                      setup[0][firstJob - 1];
    int lastJob = firstJob;

    while (!remainingJobs.empty()) {
        std::vector<std::pair<int, int>> candidates;
        candidates.reserve(remainingJobs.size());
        for (int job : remainingJobs) {
            int idle = std::max(0, release[job - 1] - currentTime);
            candidates.emplace_back(idle, job);
        }

        std::sort(candidates.begin(), candidates.end());
        const int rclSize = std::max(
            1, static_cast<int>(std::ceil(rclPercent * candidates.size())));
        std::uniform_int_distribution<int> distribution(0, rclSize - 1);
        const int selectedJob = candidates[distribution(generator)].second;

        solution.sequence.push_back(selectedJob);
        currentTime = std::max(currentTime, release[selectedJob - 1]) +
                      setup[lastJob][selectedJob - 1] +
                      processing[selectedJob - 1];
        lastJob = selectedJob;
        remainingJobs.erase(std::find(remainingJobs.begin(), remainingJobs.end(),
                                      selectedJob));
    }

    solution.evalSol = evaluate(solution);
    solution.Nup = false;
    solution.Ndown = false;
    return solution;
}

solSMRDSDST SMRDSDST::constructionBeamSearch(
    int width, int beamSize, double gamma) {
    struct BeamNode { // sol parcial durante a busca
        std::vector<int> sequence;
        int completionTime = 0;
        int lowerBound = 0; // estimativa otimista
    };

    width = std::max(1, width);
    beamSize = std::max(1, beamSize);
    gamma = std::max(0.0, gamma);
    std::mt19937& generator = threadRng();

    // calc o completiontime qnd um novo job é anexado
    auto completionTime = [this](const BeamNode& node, int job) {
        int lastJob = node.sequence.empty() ? 0 : node.sequence.back();
        return std::max(node.completionTime, release[job - 1]) +
               setup[lastJob][job - 1] + processing[job - 1];
    };

    // calc um limite inferior  para ordenar os nós promissores.
    auto lowerBound = [this](const BeamNode& node) {
        std::vector<bool> scheduled(numberJobs + 1, false);
        for (int job : node.sequence) {
            scheduled[job] = true;
        }
        std::vector<int> unscheduled;
        for (int job = 1; job <= numberJobs; ++job) {
            if (!scheduled[job]) {
                unscheduled.push_back(job);
            }
        }

      
        if (unscheduled.empty()) { 
            return node.completionTime;   // se a sequência já está completa, o LB é o próprio makespan
        }

        int minimumRelease = release[unscheduled.front() - 1];
        int processingSum = 0;
        int setupSum = 0;
        int lastJob = node.sequence.empty() ? 0 : node.sequence.back();

        // p/ cada job restante, usa o menor setup possível para aquelas tarefas que ja foram alocadas e soma também seu processamento
        for (int job : unscheduled) {
            minimumRelease = std::min(minimumRelease, release[job - 1]);
            processingSum += processing[job - 1];

            int minimumSetup = setup[lastJob][job - 1];
            for (int predecessor : unscheduled) {
                if (predecessor != job) {
                    minimumSetup = std::min(
                        minimumSetup, setup[predecessor][job - 1]);
                }
            }
            setupSum += minimumSetup;
        }

        return std::max(node.completionTime, minimumRelease) +
               setupSum + processingSum;
    };

    // nível 0: a raiz ainda não contém nenhum job.
    BeamNode root;
    root.lowerBound = lowerBound(root);
    std::vector<BeamNode> currentLevel{root};

    for (int level = 0; level < numberJobs; ++level) {
        std::vector<BeamNode> nextLevel;
        bool isLastJob = level == numberJobs - 1;

        // expansao de cada nó que sobreviveu à poda do nível anterior
        for (const BeamNode& node : currentLevel) {
            std::vector<bool> scheduled(numberJobs + 1, false);
            for (int job : node.sequence) {
                scheduled[job] = true;
            }

            // cada par (tempo de ociosidade induzido, job) -> jobs com menor ociosidade são considerados primeiro
            std::vector<std::pair<int, int>> jobsByIdle;
            for (int job = 1; job <= numberJobs; ++job) {
                if (scheduled[job]) {
                    continue;
                }

                int lastJob = node.sequence.empty() ? 0 : node.sequence.back();
                int idle = std::max(0, release[job - 1] - node.completionTime) +
                           setup[lastJob][job - 1];
                            jobsByIdle.emplace_back(idle, job);
            }

            std::sort(jobsByIdle.begin(), jobsByIdle.end());
            if (isLastJob) {
                jobsByIdle.resize(1); // no último nível, só existe um job restante.
            } else if (static_cast<int>(jobsByIdle.size()) > width) {
                jobsByIdle.resize(width);
            }

            // adicionando um job a seq
            for (const auto& [idle, job] : jobsByIdle) {
                (void)idle;
                BeamNode child = node;
                child.sequence.push_back(job);
                child.completionTime = completionTime(node, job);
                child.lowerBound = isLastJob
                    ? child.completionTime
                    : lowerBound(child);
                nextLevel.push_back(std::move(child));
            }
        }

        // poda global do nível: mantém apenas beamSize nós
        if (!isLastJob && static_cast<int>(nextLevel.size()) > beamSize) {
            // O LB é o principaç critério
            std::sort(nextLevel.begin(), nextLevel.end(),
                [](const BeamNode& left, const BeamNode& right) {
                    if (left.lowerBound != right.lowerBound) {
                        return left.lowerBound < right.lowerBound;
                    }
                    if (left.completionTime != right.completionTime) {
                        return left.completionTime < right.completionTime;
                    }
                    return left.sequence < right.sequence;
                });

            // gamma aumenta temporariamente a lista de candidatos. candidatePoolSize = (1 + gamma) * beamSize. e embaralha os melhores candidatos para gerar diversidade.
            int candidatePoolSize = static_cast<int>(std::floor(
                (1.0 + gamma) * static_cast<double>(beamSize)));
            candidatePoolSize = std::min(candidatePoolSize,
                                          static_cast<int>(nextLevel.size()));
            if (candidatePoolSize > beamSize) {
                std::shuffle(nextLevel.begin(),
                             nextLevel.begin() + candidatePoolSize,
                             generator);
            }
            nextLevel.resize(beamSize);
        }

        // os nós sobreviventes serão expandidos no próximo nível
        currentLevel = std::move(nextLevel);
    }

    // ao chegar ao último nível, escolhe a sequência completa de menor custo
    solSMRDSDST solution;
    if (!currentLevel.empty()) {
        const BeamNode* best = &currentLevel.front();
        for (const BeamNode& node : currentLevel) {
            if (node.completionTime < best->completionTime ||
                (node.completionTime == best->completionTime &&
                 node.sequence < best->sequence)) {
                best = &node;
            }
        }
        solution.sequence = best->sequence;
        solution.evalSol = best->completionTime;
    }
    solution.Nup = false;
    solution.Ndown = false;
    return solution;
}

solSMRDSDST SMRDSDST::neighbor(solSMRDSDST sol) {
    solSMRDSDST result =
        neighborGuided(std::move(sol),
                       randomNeighborMode ? 1 : guidedCandidateCount);
    if (traceEnabled) {
        const long long calls = traceNeighborCalls.fetch_add(1) + 1;
        recordCandidate(result, calls);
    }
    return result;
}

solSMRDSDST SMRDSDST::neighborGuided(
    solSMRDSDST sol, int candidateCount) {
    if (sol.sequence.size() < 3 || candidateCount <= 0) {
        return sol;
    }

    std::mt19937& generator = threadRng();
    std::uniform_int_distribution<std::size_t> moveDistribution(
        0, enabledOperators.size() - 1);
    const int sequenceSize = static_cast<int>(sol.sequence.size());

    solSMRDSDST bestCandidate;
    double bestValue = std::numeric_limits<double>::infinity();
    const bool useFastEvaluation = candidateCount >= fastEvaluationMinCandidates;

    for (int candidateIndex = 0; candidateIndex < candidateCount;
         ++candidateIndex) {
        solSMRDSDST candidate = sol;
        double candidateValue;
        const int moveType = enabledOperators[moveDistribution(generator)];

        if (moveType == 0) {
            std::uniform_int_distribution<int> positionDistribution(
                0, sequenceSize - 1);
            int first = positionDistribution(generator);
            int second = positionDistribution(generator);
            while (first == second) {
                second = positionDistribution(generator);
            }
            candidateValue = useFastEvaluation ? evaluateSwap(sol, first, second) : 0.0;
            std::swap(candidate.sequence[first], candidate.sequence[second]);
            if (!useFastEvaluation) {
                candidateValue = evaluateSequence(candidate.sequence);
            }
        } else if (moveType == 1) {
            std::uniform_int_distribution<int> positionDistribution(
                0, sequenceSize - 1);
            const int origin = positionDistribution(generator);
            int destination = positionDistribution(generator);
            while (destination == origin) {
                destination = positionDistribution(generator);
            }

            candidateValue = useFastEvaluation
                ? evaluateInsertion(sol, origin, 1, destination)
                : 0.0;
            const int job = candidate.sequence[origin];
            candidate.sequence.erase(candidate.sequence.begin() + origin);
            candidate.sequence.insert(
                candidate.sequence.begin() + destination, job);
            if (!useFastEvaluation) {
                candidateValue = evaluateSequence(candidate.sequence);
            }
        } else if (moveType == 2) {
            std::uniform_int_distribution<int> startDistribution(
                0, sequenceSize - 2);
            const int blockStart = startDistribution(generator);
            std::uniform_int_distribution<int> sizeDistribution(
                2, std::min(sequenceSize - blockStart, sequenceSize - 1));
            const int blockSize = sizeDistribution(generator);
            std::uniform_int_distribution<int> insertionDistribution(
                0, sequenceSize - blockSize - 1);
            int insertionPosition = insertionDistribution(generator);
            if (insertionPosition >= blockStart) {
                ++insertionPosition;
            }

            candidateValue = useFastEvaluation
                ? evaluateInsertion(sol, blockStart, blockSize, insertionPosition)
                : 0.0;
            std::vector<int> block(
                candidate.sequence.begin() + blockStart,
                candidate.sequence.begin() + blockStart + blockSize);
            candidate.sequence.erase(
                candidate.sequence.begin() + blockStart,
                candidate.sequence.begin() + blockStart + blockSize);
            candidate.sequence.insert(
                candidate.sequence.begin() + insertionPosition,
                block.begin(), block.end());
            if (!useFastEvaluation) {
                candidateValue = evaluateSequence(candidate.sequence);
            }
        } else if (moveType == 3) {
            std::uniform_int_distribution<int> positionDistribution(
                0, sequenceSize - 1);
            int first = positionDistribution(generator);
            int last = positionDistribution(generator);
            if (first > last) {
                std::swap(first, last);
            }

            candidateValue = useFastEvaluation
                ? evaluateInversion(sol, first, last) : 0.0;
            std::reverse(candidate.sequence.begin() + first,
                         candidate.sequence.begin() + last + 1);
            if (!useFastEvaluation) {
                candidateValue = evaluateSequence(candidate.sequence);
            }
        } else if (moveType == 4) {
            candidate = neighborSwapGuided(std::move(candidate));
            candidateValue = evaluate(candidate);
        } else if (moveType == 5) {
            candidate = neighborInsertionGuided(std::move(candidate));
            candidateValue = evaluate(candidate);
        } else if (moveType == 6) {
            candidate = neighborSetupSwapGuided(std::move(candidate));
            candidateValue = evaluate(candidate);
        } else if (moveType == 7) {
            candidate = neighborSetupInsertionGuided(std::move(candidate));
            candidateValue = evaluate(candidate);
        } else if (moveType == 8) {
            candidate = neighborSetupInversionGuided(std::move(candidate));
            candidateValue = evaluate(candidate);
        } else {
            std::uniform_int_distribution<int> blockSizeDistribution(
                2, sequenceSize - 1);
            candidate = neighborSetupLBlockInsertionGuided(
                std::move(candidate), blockSizeDistribution(generator));
            candidateValue = evaluate(candidate);
        }

        if (candidateValue < bestValue) {
            candidate.evalSol = candidateValue;
            bestValue = candidateValue;
            bestCandidate = std::move(candidate);
        }
    }

    return bestCandidate;
}

int SMRDSDST::largestSetupPosition(
    const std::vector<int>& sequence) const {
    if (sequence.empty()) {
        return -1;
    }

    std::vector<std::pair<int, int>> setupPositions;
    setupPositions.reserve(sequence.size());
    int previousJob = 0;

    for (int position = 0; position < static_cast<int>(sequence.size());
         ++position) {
        const int job = sequence[position];
        const int setupTime = setup[previousJob][job - 1];
        setupPositions.emplace_back(setupTime, position);
        previousJob = job;
    }

    std::sort(setupPositions.begin(), setupPositions.end(),
              [](const auto& left, const auto& right) {
                  return left.first > right.first;
              });

    const int candidateCount = std::min(
        static_cast<int>(setupPositions.size()),
        std::max(2, static_cast<int>(std::ceil(
                           0.2 * setupPositions.size()))));
    std::mt19937& generator = threadRng();
    std::uniform_int_distribution<int> distribution(
        0, candidateCount - 1);
    return setupPositions[distribution(generator)].second;
}

// troca as pos de dois jobs quaisquer dentro da sequência
solSMRDSDST SMRDSDST::neighborSwap(solSMRDSDST sol) {
    solSMRDSDST neighbor = sol;
    std::mt19937& generator = threadRng();
    std::uniform_int_distribution<int> distribution(0, numberJobs - 1);

    int first;
    int second;
    do {
        first = distribution(generator);
        second = distribution(generator);
    } while (first == second);

    std::swap(neighbor.sequence[first], neighbor.sequence[second]);
    return neighbor;
}

solSMRDSDST SMRDSDST::neighborSwapGuided(solSMRDSDST sol) {
    if (sol.sequence.size() < 2) {
        return sol;
    }

    int currentTime = 0;
    int previousJob = 0;
    int idlePosition = -1;
    int idleStart = 0;

    for (int position = 0;
         position < static_cast<int>(sol.sequence.size()); ++position) {
        const int job = sol.sequence[position];
        const int startTime = std::max(currentTime, release[job - 1]);
        const int idle = startTime - currentTime;
        if (idle > 0) {
            idlePosition = position;
            idleStart = currentTime;
        }

        currentTime = startTime + setup[previousJob][job - 1] +
                      processing[job - 1];
        previousJob = job;
    }

    if (idlePosition < 0 || idlePosition ==
        static_cast<int>(sol.sequence.size()) - 1) {
        return sol;
    }

    std::vector<int> candidates;
    for (int position = idlePosition + 1;
         position < static_cast<int>(sol.sequence.size()); ++position) {
        const int job = sol.sequence[position];
        if (release[job - 1] <= idleStart) {
            candidates.push_back(position);
        }
    }

    if (candidates.empty()) {
        return sol;
    }

    std::mt19937& generator = threadRng();
    std::uniform_int_distribution<int> distribution(
        0, static_cast<int>(candidates.size()) - 1);
    std::swap(sol.sequence[idlePosition],
              sol.sequence[candidates[distribution(generator)]]);
    return sol;
}

solSMRDSDST SMRDSDST::neighborInsertionGuided(solSMRDSDST sol) {
    if (sol.sequence.size() < 2) {
        return sol;
    }

    int currentTime = 0;
    int previousJob = 0;
    int idlePosition = -1;
    int idleStart = 0;

    for (int position = 0;
         position < static_cast<int>(sol.sequence.size()); ++position) {
        const int job = sol.sequence[position];
        const int startTime = std::max(currentTime, release[job - 1]);
        const int idle = startTime - currentTime;
        if (idle > 0) {
            idlePosition = position;
            idleStart = currentTime;
        }

        currentTime = startTime + setup[previousJob][job - 1] +
                      processing[job - 1];
        previousJob = job;
    }

    if (idlePosition < 0 || idlePosition ==
        static_cast<int>(sol.sequence.size()) - 1) {
        return sol;
    }

    std::vector<int> candidates;
    for (int position = idlePosition + 1;
         position < static_cast<int>(sol.sequence.size()); ++position) {
        const int job = sol.sequence[position];
        if (release[job - 1] <= idleStart) {
            candidates.push_back(position);
        }
    }

    if (candidates.empty()) {
        return sol;
    }

    std::mt19937& generator = threadRng();
    std::uniform_int_distribution<int> distribution(
        0, static_cast<int>(candidates.size()) - 1);
    const int selectedPosition = candidates[distribution(generator)];
    const int selectedJob = sol.sequence[selectedPosition];

    sol.sequence.erase(sol.sequence.begin() + selectedPosition);
    sol.sequence.insert(sol.sequence.begin() + idlePosition, selectedJob);
    return sol;
}

solSMRDSDST SMRDSDST::neighborSetupSwapGuided(solSMRDSDST sol) {
    if (sol.sequence.size() < 2) {
        return sol;
    }

    const int setupPosition = largestSetupPosition(sol.sequence);
    std::mt19937& generator = threadRng();
    std::uniform_int_distribution<int> positionDistribution(
        0, static_cast<int>(sol.sequence.size()) - 2);
    int otherPosition = positionDistribution(generator);
    if (otherPosition >= setupPosition) {
        ++otherPosition;
    }

    std::swap(sol.sequence[setupPosition], sol.sequence[otherPosition]);
    return sol;
}

solSMRDSDST SMRDSDST::neighborSetupInsertionGuided(solSMRDSDST sol) {
    if (sol.sequence.size() < 2) {
        return sol;
    }

    const int setupPosition = largestSetupPosition(sol.sequence);
    std::mt19937& generator = threadRng();
    std::uniform_int_distribution<int> positionDistribution(
        0, static_cast<int>(sol.sequence.size()) - 2);
    int selectedPosition = positionDistribution(generator);
    if (selectedPosition >= setupPosition) {
        ++selectedPosition;
    }

    const int selectedJob = sol.sequence[selectedPosition];
    sol.sequence.erase(sol.sequence.begin() + selectedPosition);
    const int insertionPosition = setupPosition -
        (selectedPosition < setupPosition ? 1 : 0);
    sol.sequence.insert(sol.sequence.begin() + insertionPosition, selectedJob);
    return sol;
}

solSMRDSDST SMRDSDST::neighborSetupInversionGuided(solSMRDSDST sol) {
    if (sol.sequence.size() < 2) {
        return sol;
    }

    const int setupPosition = largestSetupPosition(sol.sequence);
    std::mt19937& generator = threadRng();
    std::uniform_int_distribution<int> positionDistribution(
        0, static_cast<int>(sol.sequence.size()) - 2);
    int otherPosition = positionDistribution(generator);
    if (otherPosition >= setupPosition) {
        ++otherPosition;
    }

    const int first = std::min(setupPosition, otherPosition);
    const int last = std::max(setupPosition, otherPosition);
    std::reverse(sol.sequence.begin() + first,
                 sol.sequence.begin() + last + 1);
    return sol;
}

solSMRDSDST SMRDSDST::neighborSetupLBlockInsertionGuided(
    solSMRDSDST sol, int blockSize) {
    const int sequenceSize = static_cast<int>(sol.sequence.size());
    if (sequenceSize < 2 || blockSize <= 0 || blockSize > sequenceSize) {
        return sol;
    }

    const int setupPosition = largestSetupPosition(sol.sequence);
    const int minimumStart = std::max(0, setupPosition - blockSize + 1);
    const int maximumStart = std::min(setupPosition, sequenceSize - blockSize);
    std::mt19937& generator = threadRng();
    std::uniform_int_distribution<int> startDistribution(
        minimumStart, maximumStart);
    const int blockStart = startDistribution(generator);

    std::vector<int> insertionPositions;
    for (int position = 0; position <= sequenceSize - blockSize; ++position) {
        if (position != blockStart) {
            insertionPositions.push_back(position);
        }
    }
    if (insertionPositions.empty()) {
        return sol;
    }

    std::uniform_int_distribution<int> insertionDistribution(
        0, static_cast<int>(insertionPositions.size()) - 1);
    const int insertionPosition =
        insertionPositions[insertionDistribution(generator)];
    std::vector<int> block(
        sol.sequence.begin() + blockStart,
        sol.sequence.begin() + blockStart + blockSize);
    sol.sequence.erase(sol.sequence.begin() + blockStart,
                       sol.sequence.begin() + blockStart + blockSize);
    sol.sequence.insert(sol.sequence.begin() + insertionPosition,
                        block.begin(), block.end());
    return sol;
}

// ref anand
// a block of 𝑙 adjacent jobs is removed from its current position and reinserted in another position of the sequence
solSMRDSDST SMRDSDST::neighborLBlockInsertion(solSMRDSDST sol, int blockSize) {
    solSMRDSDST neighbor = sol;

    if (blockSize <= 0 || blockSize > numberJobs) {
        return neighbor;
    }

    std::mt19937& generator = threadRng();
    std::uniform_int_distribution<int> startDistribution(0, numberJobs - blockSize);
    int blockStart = startDistribution(generator);

    std::vector<int> block(
        neighbor.sequence.begin() + blockStart,
        neighbor.sequence.begin() + blockStart + blockSize);
    neighbor.sequence.erase(
        neighbor.sequence.begin() + blockStart,
        neighbor.sequence.begin() + blockStart + blockSize);

    std::uniform_int_distribution<int> insertionDistribution(0, numberJobs - blockSize);
    int insertionPosition = insertionDistribution(generator);
    neighbor.sequence.insert(
        neighbor.sequence.begin() + insertionPosition,
        block.begin(),
        block.end());

    return neighbor;
}

solSMRDSDST SMRDSDST::neighborInversion(solSMRDSDST sol) {
    solSMRDSDST neighbor = sol;
    std::mt19937& generator = threadRng();
    std::uniform_int_distribution<int> distribution(0, numberJobs - 1);

    int first = distribution(generator);
    int last = distribution(generator);
    if (first > last) {
        std::swap(first, last);
    }

    std::reverse(
        neighbor.sequence.begin() + first,
        neighbor.sequence.begin() + last + 1);
    return neighbor;
}

solSMRDSDST SMRDSDST::localSearchSwap(solSMRDSDST solution) {
    solution.evalSol = evaluate(solution);

    while (true) {
        bool improved = false;

        for (int first = 0; first < numberJobs && !improved; ++first) {
            for (int second = first + 1; second < numberJobs; ++second) {
                double candidateValue = evaluateSwap(solution, first, second);
                if (candidateValue < solution.evalSol) {
                    std::swap(solution.sequence[first], solution.sequence[second]);
                    solution.evalSol = candidateValue;
                    improved = true;
                    break;
                }
            }
        }

        if (!improved) {
            break;
        }
    }

    return solution;
}

SwapValidationStats SMRDSDST::validateSwapNeighborhood(
    const solSMRDSDST& solution) const {
    countRebuild = 0;
    countConcat = 0;

    int neighbors = 0;
    for (int first = 0; first < static_cast<int>(solution.sequence.size());
         ++first) {
        for (int second = first + 1;
             second < static_cast<int>(solution.sequence.size()); ++second) {
            double fastValue = evaluateSwap(solution, first, second);

            solSMRDSDST clone = solution;
            std::swap(clone.sequence[first], clone.sequence[second]);
            double slowValue = evaluateSequence(clone.sequence);

            assert(fastValue == slowValue);
            ++neighbors;
        }
    }

    return {countRebuild, countConcat, neighbors};
}

SolutionValidationReport SMRDSDST::validateSolution(
    const solSMRDSDST& solution) const {
    SolutionValidationReport report;
    report.storedMakespan = solution.evalSol;

    std::vector<int> occurrences(numberJobs + 1, 0);
    for (int job : solution.sequence) {
        if (job < 1 || job > numberJobs) {
            report.errors.push_back("sequence contains an invalid job id: " +
                                   std::to_string(job));
        } else {
            ++occurrences[job];
        }
    }

    if (static_cast<int>(solution.sequence.size()) != numberJobs) {
        report.errors.push_back("sequence size is different from numberJobs");
    }
    for (int job = 1; job <= numberJobs; ++job) {
        if (occurrences[job] == 0) {
            report.errors.push_back("job is missing from sequence: " +
                                   std::to_string(job));
        } else if (occurrences[job] > 1) {
            report.errors.push_back("job appears more than once: " +
                                   std::to_string(job));
        }
    }
    report.permutationValid = report.errors.empty();

    int currentTime = 0;
    int previousJob = 0;
    bool releaseValid = true;
    bool setupsValid = true;
    for (std::size_t position = 0; position < solution.sequence.size();
         ++position) {
        const int job = solution.sequence[position];
        if (job < 1 || job > numberJobs) {
            releaseValid = false;
            setupsValid = false;
            continue;
        }

        if (previousJob < 0 || previousJob > numberJobs ||
            static_cast<int>(setup.size()) <= previousJob ||
            static_cast<int>(setup[previousJob].size()) < job) {
            setupsValid = false;
            report.errors.push_back("setup matrix access is invalid for " +
                                   std::to_string(previousJob) + " -> " +
                                   std::to_string(job));
            continue;
        }

        const int setupStart = std::max(currentTime, release[job - 1]);
        if (setupStart < release[job - 1]) {
            releaseValid = false;
            report.errors.push_back("job starts before release date: " +
                                   std::to_string(job));
        }

        const int setupTime = setup[previousJob][job - 1];
        const int processingStart = setupStart + setupTime;
        currentTime = processingStart + processing[job - 1];
        previousJob = job;
    }

    report.releaseDatesValid = releaseValid;
    report.setupsValid = setupsValid;
    report.linearMakespan = static_cast<double>(currentTime);
    report.makespanValid = report.linearMakespan == report.storedMakespan;
    if (!report.makespanValid) {
        report.errors.push_back("stored evalSol differs from linear makespan");
    }
    report.valid = report.permutationValid && report.releaseDatesValid &&
                   report.setupsValid && report.makespanValid;
    return report;
}

void SMRDSDST::writeGanttJson(const solSMRDSDST& solution,
                              std::ostream& output,
                              const std::string& label) const {
    output << "{\n";
    if (!label.empty()) {
        output << "  \"instance\": \"";
        for (const char character : label) {
            if (character == '"' || character == '\\') {
                output << '\\';
            }
            output << character;
        }
        output << "\",\n";
    }
    output << "  \"makespan\": " << evaluateSequence(solution.sequence)
           << ",\n  \"sequence\": [";
    for (std::size_t index = 0; index < solution.sequence.size(); ++index) {
        if (index > 0) {
            output << ", ";
        }
        output << solution.sequence[index];
    }
    output << "],\n  \"jobs\": [\n";

    int currentTime = 0;
    int previousJob = 0;
    for (std::size_t position = 0; position < solution.sequence.size();
         ++position) {
        const int job = solution.sequence[position];
        const int setupTime = setup[previousJob][job - 1];
        const int startTime = std::max(currentTime, release[job - 1]);
        const int idleStart = currentTime;
        const int setupStart = startTime;
        const int setupEnd = setupStart + setupTime;
        const int processingStart = setupEnd;
        const int endTime = processingStart + processing[job - 1];

        output << "    {\n"
               << "      \"position\": " << position << ",\n"
               << "      \"job\": " << job << ",\n"
               << "      \"release\": " << release[job - 1] << ",\n"
               << "      \"idleStart\": " << idleStart << ",\n"
               << "      \"idleEnd\": " << setupStart << ",\n"
               << "      \"setupStart\": " << setupStart << ",\n"
               << "      \"setupEnd\": " << setupEnd << ",\n"
               << "      \"processingStart\": " << processingStart << ",\n"
               << "      \"end\": " << endTime << ",\n"
               << "      \"setup\": " << setupTime << ",\n"
               << "      \"processing\": " << processing[job - 1] << "\n"
               << "    }" << (position + 1 == solution.sequence.size()
                                  ? "\n" : ",\n");

        currentTime = endTime;
        previousJob = job;
    }

    output << "  ]\n}\n";
}

// [3, 4, 11, 20, 7, 10, 13, 1, 21, 9, 8, 19, 17, 16, 14, 5, 25, 6, 22, 15, 24, 12, 23, 18, 2]

double SMRDSDST::evaluate(solSMRDSDST sol) {
    return evaluateSequence(sol.sequence);
}

double SMRDSDST::evaluateSequence(const std::vector<int>& sequence) const {
    int currentTime = 0;
    int lastJob = 0;

    for (int jobIndex : sequence) {
        int setupTime = setup[lastJob][jobIndex - 1];
        int startTime = std::max(currentTime, release[jobIndex - 1]);
        currentTime = startTime + processing[jobIndex - 1] + setupTime;
        lastJob = jobIndex;
    }

    return static_cast<double>(currentTime);
}

SMRDSDST::ConcatState SMRDSDST::singleJobState(int job) const {
    // uma tarefa isolada ja e um bloco: E e o release e D e o processamento.
    ConcatState state;
    state.F = job;
    state.L = job;
    state.E = release[job - 1];
    state.D = processing[job - 1];
    state.empty = false;
    return state;
}

SMRDSDST::ConcatState SMRDSDST::concatenate(
    const ConcatState& left, const ConcatState& right) const {
    ++countConcat;

    if (left.empty) {
        return right;
    }
    if (right.empty) {
        return left;
    }

    // Algoritmo 3 Anand: junta os blocos e calcula o ocio necessario antes da direita
    int transition = setup[left.L][right.F - 1];
    int completionLeft = left.E + left.D;
    int idle = 0;

    if (completionLeft < right.E) {
        if (completionLeft < release[right.F - 1]) {
            idle = release[right.F - 1] - completionLeft;
        }
        if (completionLeft + idle + transition < right.E) {
            idle = right.E - (completionLeft + transition);
        }
    }

    ConcatState result;
    result.F = left.F;
    result.L = right.L;
    // e desloca o inicio do bloco e D acumula duracoes e o setup da transicao
    result.E = left.E + idle;
    result.D = left.D + right.D + transition;
    result.empty = false;
    return result;
}

void SMRDSDST::rebuildIntervalStates(const std::vector<int>& sequence) const {
    ++countRebuild;

    std::size_t size = sequence.size();
    intervalStates.assign(size + 1, std::vector<ConcatState>(size + 1));
    reverseIntervalStates.assign(size + 1,
                                 std::vector<ConcatState>(size + 1));

    for (std::size_t start = 0; start < size; ++start) {
        ConcatState state;
        for (std::size_t end = start; end < size; ++end) {
            // cada entrada guarda o estado agregado do intervalo [start, end]
            state = concatenate(state, singleJobState(sequence[end]));
            intervalStates[start][end + 1] = state;

            // Mesmo intervalo, mas na ordem necessaria para uma inversao.
            ConcatState reverseState = reverseIntervalStates[start][end];
            reverseIntervalStates[start][end + 1] = concatenate(
                singleJobState(sequence[end]), reverseState);
        }
    }

    cachedSequence = sequence;
}

void SMRDSDST::ensureIntervalStates(const std::vector<int>& sequence) const {
    if (sequence != cachedSequence || intervalStates.size() != sequence.size() + 1) {
        rebuildIntervalStates(sequence);
    }
}

double SMRDSDST::makespanWithDummy(const ConcatState& state) const {
    if (state.empty) {
        return 0.0;
    }

    ConcatState dummy;
    dummy.F = 0;
    dummy.L = 0;
    dummy.E = 0;
    dummy.D = 0;
    dummy.empty = false;

    // O dummy injeta o setup inicial s_0j na avaliacao final
    ConcatState finalState = concatenate(dummy, state);
    return static_cast<double>(finalState.E + finalState.D);
}

double SMRDSDST::evaluateSwap(
    const solSMRDSDST& sol, int first, int second) const {
    if (first < 0 || second < 0 || first >= static_cast<int>(sol.sequence.size()) ||
        second >= static_cast<int>(sol.sequence.size()) || first == second) {
        return evaluateSequence(sol.sequence);
    }

    if (first > second) {
        std::swap(first, second);
    }

    ensureIntervalStates(sol.sequence);

    ConcatState candidate;
    candidate = concatenate(candidate, intervalStates[0][first]);
    candidate = concatenate(candidate, singleJobState(sol.sequence[second]));
    candidate = concatenate(candidate, intervalStates[first + 1][second]);
    candidate = concatenate(candidate, singleJobState(sol.sequence[first]));
    candidate = concatenate(candidate, intervalStates[second + 1][sol.sequence.size()]);

    return makespanWithDummy(candidate);
}

double SMRDSDST::evaluateInsertion(
    const solSMRDSDST& sol, int blockStart, int blockSize,
    int insertionPosition) const {
    const int sequenceSize = static_cast<int>(sol.sequence.size());
    if (blockStart < 0 || blockSize <= 0 ||
        blockStart + blockSize > sequenceSize || insertionPosition < 0 ||
        insertionPosition > sequenceSize - blockSize) {
        return evaluateSequence(sol.sequence);
    }

    ensureIntervalStates(sol.sequence);

    ConcatState candidate;
    if (insertionPosition < blockStart) {
        candidate = concatenate(candidate,
                                intervalStates[0][insertionPosition]);
        candidate = concatenate(candidate,
                                intervalStates[blockStart][blockStart + blockSize]);
        candidate = concatenate(candidate,
                                intervalStates[insertionPosition][blockStart]);
        candidate = concatenate(candidate,
                                intervalStates[blockStart + blockSize][sequenceSize]);
    } else {
        candidate = concatenate(candidate, intervalStates[0][blockStart]);
        candidate = concatenate(candidate,
                                intervalStates[blockStart + blockSize]
                                             [insertionPosition + blockSize]);
        candidate = concatenate(candidate,
                                intervalStates[blockStart][blockStart + blockSize]);
        candidate = concatenate(candidate,
                                intervalStates[insertionPosition + blockSize]
                                             [sequenceSize]);
    }

    return makespanWithDummy(candidate);
}

double SMRDSDST::evaluateInversion(
    const solSMRDSDST& sol, int first, int last) const {
    const int sequenceSize = static_cast<int>(sol.sequence.size());
    if (first < 0 || last < 0 || first >= sequenceSize ||
        last >= sequenceSize) {
        return evaluateSequence(sol.sequence);
    }

    if (first > last) {
        std::swap(first, last);
    }

    ensureIntervalStates(sol.sequence);

    ConcatState candidate;
    candidate = concatenate(candidate, intervalStates[0][first]);
    candidate = concatenate(candidate,
                            reverseIntervalStates[first][last + 1]);
    candidate = concatenate(candidate, intervalStates[last + 1][sequenceSize]);

    return makespanWithDummy(candidate);
}
#include <algorithm>
#include <iostream>
#include <cstdlib>
#include <vector>
#include <cassert>
#include <filesystem>
#include <string>
#include <fstream>
#include "SMRDSDST.h"
#include "WarmStart.h"
#include "ExecTime.h"
#include "PT.h"

static void printUsage(const char* program) {
     std::cerr << "Construction: " << program
                  << " INSTANCE random|grasp|beam [PARAMETERS]\n"
                  << "Gantt/result: " << program
                  << " INSTANCE gantt|result [random|grasp|beam] [PARAMETERS]\n"
                  << "PT short: " << program
                  << " INSTANCE pt TEMP_MIN TEMP_MAX REPLICAS MCL PTL TEMP_DIST "
                      "CONSTRUCTION RCL_PERCENT BEAM_WIDTH BEAM_SIZE GAMMA "
                      "[RANDOM_PERCENT]\n"
                  << "PT full: " << program
                  << " INSTANCE pt TEMP_MIN TEMP_MAX REPLICAS MCL PTL TEMP_DIST "
                      "UPDATE_TYPE TEMP_UPDATE THREADS CONSTRUCTION RCL_PERCENT "
                      "BEAM_WIDTH BEAM_SIZE GAMMA [RANDOM_PERCENT]\n"
                  << "Warm start: " << program
                  << " INSTANCE warmstart [PROBABILITY=0.9] [SAMPLES=10000] "
                      "[CONSTRUCTION=random] [RCL_PERCENT BEAM_WIDTH BEAM_SIZE "
                      "GAMMA RANDOM_PERCENT]\n"
                  << "Gantt of a given sequence: " << program
                  << " INSTANCE gantt-solution JOB_1 ... JOB_N\n"
                  << "Validate: " << program
                  << " INSTANCE validate-solution EVAL_SOL JOB_1 ... JOB_N\n";
}

int main(int argc, char* argv[]) {
    if (argc < 3) {
          printUsage(argv[0]);
        return 1;
    }

    const std::string filename = argv[1];
    SMRDSDST problem(filename);
    const char* neighborMode = std::getenv("NEIGHBOR_MODE");
    if (neighborMode != nullptr) {
        problem.setNeighborMode(neighborMode);
    }
    const char* candidatesEnv = std::getenv("NEIGHBOR_CANDIDATES");
    const char* operatorsEnv = std::getenv("NEIGHBOR_OPERATORS");
    try {
        if (candidatesEnv != nullptr) {
            problem.setNeighborCandidates(std::atoi(candidatesEnv));
        }
        if (operatorsEnv != nullptr) {
            problem.setNeighborOperators(operatorsEnv);
        }
    } catch (const std::invalid_argument& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    const std::string constructionMode = argv[2];
    bool usePT = constructionMode == "pt";
    bool useBeamSearch = constructionMode == "beam";
    bool useGrasp = constructionMode == "grasp";
    bool useWarmStart = constructionMode == "warmstart";

    if (!usePT && !useWarmStart && !useBeamSearch && !useGrasp && constructionMode != "random" &&
        constructionMode != "gantt" && constructionMode != "result" &&
        constructionMode != "validate-solution" &&
        constructionMode != "gantt-solution") {
        std::cerr << "Unknown mode: " << constructionMode << '\n';
        printUsage(argv[0]);
        return 1;
    }

    if (constructionMode == "gantt" || constructionMode == "result") {
        const std::string ganttMode = argc > 3 ? argv[3] : "random";
        solSMRDSDST solution;
        if (ganttMode == "beam") {
            const int width = argc > 4 ? std::atoi(argv[4]) : 2;
            const int beamSize = argc > 5 ? std::atoi(argv[5]) : 8;
            const double gamma = argc > 6 ? std::atof(argv[6]) : 0.01;
            solution = problem.constructionBeamSearch(width, beamSize, gamma);
        } else if (ganttMode == "grasp") {
            const double rclPercent = argc > 4 ? std::atof(argv[4]) : 0.2;
            solution = problem.constructionGRASP(rclPercent);
        } else {
            solution = problem.constructionRandom();
        }

        if (constructionMode == "gantt") {
            problem.writeGanttJson(
                solution, std::cout,
                std::filesystem::path(filename).filename().string());
        } else {
            const std::string instanceName =
                std::filesystem::path(filename).filename().string();
            std::cout << instanceName << ',' << solution.evalSol << "\n[";
            for (std::size_t index = 0; index < solution.sequence.size();
                 ++index) {
                if (index > 0) {
                    std::cout << ", ";
                }
                std::cout << solution.sequence[index];
            }
            std::cout << "]\n\n";
        }
        return 0;
    }

    if (useWarmStart) {
        const double probability = argc > 3 ? std::atof(argv[3]) : 0.9;
        const int samples = argc > 4 ? std::atoi(argv[4]) : 10000;
        const std::string wsConstruction = argc > 5 ? argv[5] : "random";
        const double wsRcl = argc > 6 ? std::atof(argv[6]) : 0.2;
        const int wsWidth = argc > 7 ? std::atoi(argv[7]) : 2;
        const int wsBeamSize = argc > 8 ? std::atoi(argv[8]) : 8;
        const double wsGamma = argc > 9 ? std::atof(argv[9]) : 0.01;
        const double wsRandomPercent = argc > 10 ? std::atof(argv[10]) : 0.0;

        problem.setConstructionMode(wsConstruction, wsRcl, wsWidth,
                                    wsBeamSize, wsGamma, wsRandomPercent);

        ExecTime executionTime;
        const char* wsModeEnv = std::getenv("WARMSTART_MODE");
        const std::string wsMode = wsModeEnv != nullptr ? wsModeEnv : "walk";
        const WarmStartResult ws =
            wsMode == "descent"
                ? warmStartDescent(&problem, probability, samples)
                : warmStart(&problem, probability, samples);
        const int executionTimeMs = executionTime.getTimeMs();

        std::cout << "instance=" << filename << '\n'
                  << "probability=" << ws.acceptanceProbability << '\n'
                  << "tmax=" << ws.tMax << '\n'
                  << "tmax_mean_delta=" << ws.tMaxMeanDelta << '\n'
                  << "achieved_acceptance=" << ws.achievedAcceptance << '\n'
                  << "samples=" << ws.samples << '\n'
                  << "worsening=" << ws.worseningMoves << '\n'
                  << "improving=" << ws.improvingMoves << '\n'
                  << "neutral=" << ws.neutralMoves << '\n'
                  << "mean_delta=" << ws.meanPositiveDelta << '\n'
                  << "min_delta=" << ws.minPositiveDelta << '\n'
                  << "max_delta=" << ws.maxPositiveDelta << '\n'
                  << "initial_eval=" << ws.initialEval << '\n'
                  << "best_eval=" << ws.bestEval << '\n'
                  << "warmstart_mode=" << wsMode << '\n'
                  << "construction=" << wsConstruction << '\n'
                  << "neighbor_mode="
                  << (neighborMode != nullptr ? neighborMode : "guided") << '\n'
                  << "time_ms=" << executionTimeMs << '\n';
        return 0;
    }

    if (constructionMode == "gantt-solution") {
        // JSON do visualizador para uma sequencia dada (ex.: resultado do PT
        // ou solucao do Anand). Escreve o JSON em stdout.
        solSMRDSDST solution;
        for (int argument = 3; argument < argc; ++argument) {
            solution.sequence.push_back(std::atoi(argv[argument]));
        }
        solution.evalSol = problem.evaluate(solution);
        const SolutionValidationReport report =
            problem.validateSolution(solution);
        if (!report.permutationValid) {
            std::cerr << "Invalid sequence: not a permutation of 1.."
                      << problem.numberOfJobs() << '\n';
            const std::size_t shown = std::min<std::size_t>(report.errors.size(), 3);
            for (std::size_t index = 0; index < shown; ++index) {
                std::cerr << "error: " << report.errors[index] << '\n';
            }
            if (report.errors.size() > shown) {
                std::cerr << "... (" << report.errors.size() - shown
                          << " more errors)\n";
            }
            return 2;
        }
        problem.writeGanttJson(
            solution, std::cout,
            std::filesystem::path(filename).filename().string());
        return 0;
    }

    if (constructionMode == "validate-solution") {
        if (argc < 5) {
            std::cerr << "Usage: " << argv[0]
                      << " INSTANCE validate-solution EVAL_SOL JOB_1 ... JOB_N\n";
            return 1;
        }

        solSMRDSDST solution;
        solution.evalSol = std::atof(argv[3]);
        for (int argument = 4; argument < argc; ++argument) {
            solution.sequence.push_back(std::atoi(argv[argument]));
        }

        const SolutionValidationReport report =
            problem.validateSolution(solution);
        std::cout << "Solution validation\n"
                  << "instance: " << filename << '\n'
                  << "permutation: "
                  << (report.permutationValid ? "PASS" : "FAIL") << '\n'
                  << "release dates: "
                  << (report.releaseDatesValid ? "PASS" : "FAIL") << '\n'
                  << "sequence-dependent setups: "
                  << (report.setupsValid ? "PASS" : "FAIL") << '\n'
                  << "linear makespan: " << report.linearMakespan << '\n'
                  << "stored evalSol: " << report.storedMakespan << '\n'
                  << "makespan parity: "
                  << (report.makespanValid ? "PASS" : "FAIL") << '\n'
                  << "overall: " << (report.valid ? "VALID" : "INVALID")
                  << '\n';
        for (const std::string& error : report.errors) {
            std::cout << "error: " << error << '\n';
        }
        return report.valid ? 0 : 2;
    }

    if (usePT) {
        if (argc < 14) {
            std::cerr << "PT requires at least the short configuration.\n";
            return 1;
        }

        const float tempMin = std::atof(argv[3]);
        float tempMax = std::atof(argv[4]);
        const int replicas = std::atoi(argv[5]);
        const int mcl = std::atoi(argv[6]);
        const int ptl = std::atoi(argv[7]);
        const int tempDistribution = std::atoi(argv[8]);
        const bool fullConfiguration = argc >= 18;
        const int updateType = fullConfiguration ? std::atoi(argv[9]) : 0;
        const int tempUpdate = fullConfiguration ? std::atoi(argv[10]) : 50;
        const int threads = fullConfiguration ? std::atoi(argv[11]) : 1;
        const int constructionIndex = fullConfiguration ? 12 : 9;
        const int rclIndex = fullConfiguration ? 13 : 10;
        const int widthIndex = fullConfiguration ? 14 : 11;
        const int beamSizeIndex = fullConfiguration ? 15 : 12;
        const int gammaIndex = fullConfiguration ? 16 : 13;
        const int randomPercentIndex = fullConfiguration ? 17 : 14;
        const std::string ptConstruction = argv[constructionIndex];
        const double ptRclPercent = std::atof(argv[rclIndex]);
        const int ptBeamWidth = std::atoi(argv[widthIndex]);
        const int ptBeamSize = std::atoi(argv[beamSizeIndex]);
        const double ptBeamGamma = std::atof(argv[gammaIndex]);
        const double ptRandomPercent = argc > randomPercentIndex
            ? std::atof(argv[randomPercentIndex])
            : 0.3;

        problem.setConstructionMode(ptConstruction, ptRclPercent,
                                    ptBeamWidth, ptBeamSize, ptBeamGamma,
                                    ptRandomPercent);

        // TIME_LIMIT (segundos): para o PT por tempo, mesmo que o PTL nao
        // tenha acabado. CONVERGENCE_CSV: grava cada melhoria da melhor
        // solucao (tempo, PTL estimado, makespan).
        const char* timeLimitEnv = std::getenv("TIME_LIMIT");
        const int timeLimit = timeLimitEnv != nullptr ? std::atoi(timeLimitEnv) : 0;
        const char* convergenceEnv = std::getenv("CONVERGENCE_CSV");
        const std::string convergenceCsv =
            convergenceEnv != nullptr ? convergenceEnv : "";
        problem.enableConvergenceTrace(replicas, mcl);

        // TMAX_MODE=descent|walk: calcula o Tmax desta instancia com warm
        // start (probabilidade TMAX_PROB, padrao 0.9; amostras TMAX_SAMPLES,
        // padrao 10000) em vez de usar TEMP_MAX. O tempo entra no time_ms.
        ExecTime totalTime;
        const char* tmaxModeEnv = std::getenv("TMAX_MODE");
        const std::string tmaxMode = tmaxModeEnv != nullptr ? tmaxModeEnv : "";
        if (tmaxMode == "descent" || tmaxMode == "walk") {
            const char* probEnv = std::getenv("TMAX_PROB");
            const char* samplesEnv = std::getenv("TMAX_SAMPLES");
            const double prob = probEnv != nullptr ? std::atof(probEnv) : 0.9;
            const int samples =
                samplesEnv != nullptr ? std::atoi(samplesEnv) : 10000;
            const WarmStartResult ws =
                tmaxMode == "descent"
                    ? warmStartDescent(&problem, prob, samples)
                    : warmStart(&problem, prob, samples);
            tempMax = static_cast<float>(ws.tMax);
            problem.enableConvergenceTrace(replicas, mcl); // zera o rastro
        }

        PT<solSMRDSDST> algorithm(tempMin, tempMax, replicas, mcl, ptl,
                                  tempDistribution, updateType, tempUpdate);
        if (timeLimit > 0) {
            algorithm.setTimeEnd(timeLimit);
        }
        solSMRDSDST solution = algorithm.start(threads, &problem);
        const int executionTimeMs = totalTime.getTimeMs();
        const std::vector<ConvergencePoint> trace = problem.convergenceTrace();

        if (!convergenceCsv.empty()) {
            std::ofstream output(convergenceCsv);
            output << "time_ms,ptl,neighbor_calls,makespan\n";
            for (const ConvergencePoint& point : trace) {
                output << point.timeMs << ',' << point.ptl << ','
                       << point.neighborCalls << ',' << point.makespan << '\n';
            }
            output << executionTimeMs << ',' << problem.estimatedPtl() << ','
                   << problem.neighborCalls() << ',' << solution.evalSol
                   << '\n';
        }

        std::cout << "instance=" << filename << '\n'
              << "sequence=";
        for (std::size_t index = 0; index < solution.sequence.size(); ++index) {
            if (index > 0) {
                std::cout << ' ';
            }
            std::cout << solution.sequence[index];
        }
        std::cout << '\n'
              << "solution=" << solution.evalSol << '\n'
              << "time_ms=" << executionTimeMs << '\n'
              << "ptl_executed=" << problem.estimatedPtl() << '\n'
              << "best_ptl=" << (trace.empty() ? 0.0 : trace.back().ptl) << '\n'
              << "best_time_ms=" << (trace.empty() ? 0.0 : trace.back().timeMs) << '\n'
              << "improvements=" << trace.size() << '\n'
              << "time_limit_s=" << timeLimit << '\n'
              << "neighbor_operators=" << problem.enabledOperatorNames() << '\n'
              << "tmax_mode=" << (tmaxMode.empty() ? "fixed" : tmaxMode) << '\n'
              << "tmax_used=" << tempMax << '\n'
              << "PT configuration: "
              << "temp_min=" << tempMin << ';';
        std::cout << "temp_max=" << tempMax << ';';
        std::cout << "replicas=" << replicas << ';' ;
        std::cout << "mcl=" << mcl << ';';
        std::cout << "ptl=" << ptl << ';';
        std::cout << "temp_distribution=" << tempDistribution << ';';
        std::cout << "update_type=" << updateType << ';';
        std::cout << "temp_update=" << tempUpdate << ';';
        std::cout << "threads=" << threads << ';';
        std::cout << "construction=" << ptConstruction << ';';
        std::cout << "random_percent=" << ptRandomPercent << ';';
        std::cout << "rcl_percent=" << ptRclPercent << ';';
        std::cout << "beam_width=" << ptBeamWidth << ';';
        std::cout << "beam_size=" << ptBeamSize << ';';
        std::cout << "beam_gamma=" << ptBeamGamma << '\n';
        return 0;
    }

    const int width = argc > 3 ? std::atoi(argv[3]) : 2;
    const int beamSize = argc > 4 ? std::atoi(argv[4]) : 8;
    const double gamma = argc > 5 ? std::atof(argv[5]) : 0.01;
    const double rclPercent = argc > 3 ? std::atof(argv[3]) : 0.2;

    ExecTime executionTime;
    solSMRDSDST initial = useBeamSearch
        ? problem.constructionBeamSearch(width, beamSize, gamma)
        : useGrasp ? problem.constructionGRASP(rclPercent)
                   : problem.constructionRandom();
    const int executionTimeMs = executionTime.getTimeMs();

    std::cout << "instance=" << filename << ";sequence=";
    for (std::size_t index = 0; index < initial.sequence.size(); ++index) {
        if (index > 0) {
            std::cout << ' ';
        }
        std::cout << initial.sequence[index];
    }
    std::cout << ";solution=" << initial.evalSol
              << ";time_ms=" << executionTimeMs << '\n';

    if (argc > 1 && std::string(argv[1]) == "validate") {
        SwapValidationStats stats = problem.validateSwapNeighborhood(initial);
        int jobs = static_cast<int>(initial.sequence.size());
        int expectedRebuilds = 1;
        int expectedConcats = jobs * (jobs + 1) / 2 + 6 * stats.neighbors;

        assert(stats.rebuilds == expectedRebuilds);
        assert(stats.concatenations == expectedConcats);

        std::cout << "Validacao\n"
                  << "vizinhos: " << stats.neighbors << "\n"
                  << "rebuilds: " << stats.rebuilds << "\n"
                  << "concatenations: " << stats.concatenations << "\n";
    }

    return 0;
}
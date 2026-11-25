// Calibra um Tmax fixo para todas as instancias a partir de varias execucoes
// do warm start.
//
// Uso:
//   build/calibrateTmax [DIR_INSTANCIAS] [RUNS=1000] [PROB=0.9]
//                       [SAMPLES=10000] [SEED=42] [CSV_SAIDA]
//
// 1. Sorteia (com SEED) RUNS instancias distintas do diretorio para calibrar;
//    as restantes ficam para validacao.
// 2. Em cada instancia de calibracao roda o warm start (passeio aleatorio de
//    SAMPLES vizinhos) e guarda as pioras observadas.
// 3. O Tmax fixo e o T que faz a media, entre as execucoes, da aceitacao media
//    de pioras ser PROB (cada instancia tem o mesmo peso):
//        (1/R) * soma_r [ (1/|D_r|) * soma_{d em D_r} exp(-d/T) ] = PROB
// 4. Roda o warm start de novo nas instancias de validacao e mede a
//    aceitacao que o Tmax fixo produz nelas.
//
// A vizinhanca segue NEIGHBOR_MODE (padrao random, igual ao baseline).

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "SMRDSDST.h"
#include "WarmStart.h"
#include "ExecTime.h"

namespace fs = std::filesystem;

struct RunRecord {
    std::string instance;
    std::string group;
    int jobs = 0;
    bool calibration = true;
    double ownTmax = 0.0;
    double acceptanceAtFixed = 0.0;
    int worsening = 0;
    double meanDelta = 0.0;
};

static double averageAcceptance(
    const std::vector<std::vector<double>>& deltasPerRun, double temperature) {
    double sum = 0.0;
    for (const auto& deltas : deltasPerRun) {
        sum += deltas.empty() ? 1.0 : meanAcceptance(deltas, temperature);
    }
    return sum / static_cast<double>(deltasPerRun.size());
}

static double solveFixedTemperature(
    const std::vector<std::vector<double>>& deltasPerRun,
    double probability) {
    double low = 1e-9;
    double high = 1.0;
    while (averageAcceptance(deltasPerRun, high) < probability) {
        high *= 2.0;
    }
    for (int iteration = 0; iteration < 200; ++iteration) {
        const double middle = 0.5 * (low + high);
        if (averageAcceptance(deltasPerRun, middle) < probability) {
            low = middle;
        } else {
            high = middle;
        }
        if (high - low <= 1e-9 * high) {
            break;
        }
    }
    return high;
}

static double percentile(std::vector<double> values, double fraction) {
    if (values.empty()) {
        return 0.0;
    }
    std::sort(values.begin(), values.end());
    const double position = fraction * (values.size() - 1);
    const std::size_t lower = static_cast<std::size_t>(std::floor(position));
    const std::size_t upper = static_cast<std::size_t>(std::ceil(position));
    const double weight = position - lower;
    return values[lower] * (1.0 - weight) + values[upper] * weight;
}

static double mean(const std::vector<double>& values) {
    double sum = 0.0;
    for (double value : values) {
        sum += value;
    }
    return values.empty() ? 0.0 : sum / values.size();
}

static void printDistribution(const std::string& label,
                              const std::vector<double>& values) {
    std::cout << label << ": media=" << mean(values)
              << " mediana=" << percentile(values, 0.5)
              << " p10=" << percentile(values, 0.1)
              << " p90=" << percentile(values, 0.9)
              << " min=" << percentile(values, 0.0)
              << " max=" << percentile(values, 1.0) << '\n';
}

static std::vector<double> sampleInstance(const std::string& path,
                                          const std::string& neighborMode,
                                          int samples,
                                          WarmStartResult& result) {
    SMRDSDST problem(path);
    problem.setNeighborMode(neighborMode);
    problem.setConstructionMode("random");
    return sampleWorseningDeltas(&problem, samples, result);
}

int main(int argc, char* argv[]) {
    const std::string directory =
        argc > 1 ? argv[1] : "data/instances/Instances";
    const int runs = argc > 2 ? std::atoi(argv[2]) : 1000;
    const double probability = argc > 3 ? std::atof(argv[3]) : 0.9;
    const int samples = argc > 4 ? std::atoi(argv[4]) : 10000;
    const unsigned seed = argc > 5 ? std::atoi(argv[5]) : 42;
    const std::string outputCsv =
        argc > 6 ? argv[6] : "results/SMRDSDST/WarmStart/tmax_fixed.csv";
    const char* neighborEnv = std::getenv("NEIGHBOR_MODE");
    const std::string neighborMode =
        neighborEnv != nullptr ? neighborEnv : "random";

    std::vector<std::string> instances;
    for (const auto& entry : fs::directory_iterator(directory)) {
        if (entry.is_regular_file() && entry.path().extension() == ".dat") {
            instances.push_back(entry.path().string());
        }
    }
    std::sort(instances.begin(), instances.end());
    if (instances.empty() || runs <= 0) {
        std::cerr << "no .dat instances in " << directory << '\n';
        return 2;
    }

    std::mt19937 generator(seed);
    std::shuffle(instances.begin(), instances.end(), generator);
    const std::size_t calibrationCount =
        std::min<std::size_t>(runs, instances.size());

    ExecTime executionTime;
    std::vector<RunRecord> records;
    std::vector<std::vector<double>> calibrationDeltas;
    std::vector<double> ownTmaxCalibration;

    // Calibracao
    for (std::size_t index = 0; index < calibrationCount; ++index) {
        const std::string& path = instances[index];
        WarmStartResult result;
        std::vector<double> deltas =
            sampleInstance(path, neighborMode, samples, result);
        summarizeDeltas(deltas, probability, result);

        RunRecord record;
        record.instance = fs::path(path).filename().string();
        record.group = record.instance.substr(0, 4);
        std::ifstream header(path);
        header >> record.jobs;
        record.calibration = true;
        record.ownTmax = result.tMax;
        record.worsening = result.worseningMoves;
        record.meanDelta = result.meanPositiveDelta;
        records.push_back(record);
        ownTmaxCalibration.push_back(result.tMax);
        calibrationDeltas.push_back(std::move(deltas));

        if ((index + 1) % 100 == 0) {
            std::cerr << "calibracao " << index + 1 << '/' << calibrationCount
                      << '\n';
        }
    }

    const double fixedTmax =
        solveFixedTemperature(calibrationDeltas, probability);
    for (std::size_t index = 0; index < calibrationCount; ++index) {
        const auto& deltas = calibrationDeltas[index];
        records[index].acceptanceAtFixed =
            deltas.empty() ? 1.0 : meanAcceptance(deltas, fixedTmax);
    }

    // Validacao nas instancias que nao foram sorteadas
    for (std::size_t index = calibrationCount; index < instances.size();
         ++index) {
        const std::string& path = instances[index];
        WarmStartResult result;
        std::vector<double> deltas =
            sampleInstance(path, neighborMode, samples, result);
        summarizeDeltas(deltas, probability, result);

        RunRecord record;
        record.instance = fs::path(path).filename().string();
        record.group = record.instance.substr(0, 4);
        std::ifstream header(path);
        header >> record.jobs;
        record.calibration = false;
        record.ownTmax = result.tMax;
        record.worsening = result.worseningMoves;
        record.meanDelta = result.meanPositiveDelta;
        record.acceptanceAtFixed =
            deltas.empty() ? 1.0 : meanAcceptance(deltas, fixedTmax);
        records.push_back(record);
    }

    // CSV por instancia
    fs::create_directories(fs::path(outputCsv).parent_path());
    std::ofstream csv(outputCsv);
    csv << "instance,group,jobs,set,own_tmax,acceptance_at_fixed_tmax,"
           "worsening,mean_delta\n";
    for (const RunRecord& record : records) {
        csv << record.instance << ',' << record.group << ',' << record.jobs
            << ',' << (record.calibration ? "calibration" : "validation")
            << ',' << std::fixed << std::setprecision(4) << record.ownTmax
            << ',' << record.acceptanceAtFixed << ',' << record.worsening
            << ',' << record.meanDelta << '\n';
        csv.unsetf(std::ios::fixed);
    }

    // Resumo
    std::vector<double> acceptCalibration, acceptValidation, ownValidation;
    std::map<int, std::vector<double>> acceptByJobs, ownByJobs;
    std::map<std::string, std::vector<double>> acceptByGroup, ownByGroup;
    for (const RunRecord& record : records) {
        (record.calibration ? acceptCalibration : acceptValidation)
            .push_back(record.acceptanceAtFixed);
        if (!record.calibration) {
            ownValidation.push_back(record.ownTmax);
        }
        acceptByJobs[record.jobs].push_back(record.acceptanceAtFixed);
        ownByJobs[record.jobs].push_back(record.ownTmax);
        acceptByGroup[record.group].push_back(record.acceptanceAtFixed);
        ownByGroup[record.group].push_back(record.ownTmax);
    }

    std::cout << std::fixed << std::setprecision(3);
    std::cout << "diretorio=" << directory << '\n'
              << "instancias=" << instances.size() << '\n'
              << "execucoes_calibracao=" << calibrationCount << '\n'
              << "instancias_validacao="
              << instances.size() - calibrationCount << '\n'
              << "probabilidade=" << probability << '\n'
              << "amostras_por_execucao=" << samples << '\n'
              << "seed=" << seed << '\n'
              << "neighbor_mode=" << neighborMode << '\n'
              << "\nTMAX_FIXO=" << fixedTmax << "\n\n";
    printDistribution("Tmax proprio (calibracao)", ownTmaxCalibration);
    printDistribution("Tmax proprio (validacao)", ownValidation);
    printDistribution("Aceitacao com Tmax fixo (calibracao)",
                      acceptCalibration);
    printDistribution("Aceitacao com Tmax fixo (validacao)",
                      acceptValidation);

    std::cout << "\nPor numero de jobs (todas as instancias):\n";
    for (const auto& [jobs, values] : acceptByJobs) {
        std::cout << "  n=" << std::setw(3) << jobs
                  << "  tmax_proprio_medio=" << mean(ownByJobs[jobs])
                  << "  aceitacao_com_fixo: media=" << mean(values)
                  << " min=" << percentile(values, 0.0)
                  << " max=" << percentile(values, 1.0) << '\n';
    }
    std::cout << "\nPor grupo (todas as instancias):\n";
    for (const auto& [group, values] : acceptByGroup) {
        std::cout << "  " << group
                  << "  tmax_proprio_medio=" << mean(ownByGroup[group])
                  << "  aceitacao_com_fixo: media=" << mean(values)
                  << " min=" << percentile(values, 0.0)
                  << " max=" << percentile(values, 1.0) << '\n';
    }
    std::cout << "\ncsv=" << outputCsv << '\n'
              << "time_ms=" << executionTime.getTimeMs() << '\n';
    return 0;
}

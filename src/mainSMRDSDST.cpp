#include <iostream>
#include <cstdlib>
#include <vector>
#include <cassert>
#include <string>
#include "SMRDSDST.h"
#include "../lib/pt-api/include/ExecTime.h"
#include "../lib/pt-api/include/PT.h"

// Forma completa:
// ./mainSMRDSDST INSTANCE pt TEMP_MIN TEMP_MAX REPLICAS MCL PTL \
//     TEMP_DIST UPDATE_TYPE TEMP_UPDATE THREADS CONSTRUCTION \
//     RCL_PERCENT BEAM_WIDTH BEAM_SIZE GAMMA RANDOM_PERCENT
// Forma curta: UPDATE_TYPE=0, TEMP_UPDATE=50 e THREADS=1.
int main(int argc, char* argv[]) {
    if (argc < 3) {
        std::cerr << "Usage: " << argv[0]
                  << " INSTANCE pt TEMP_MIN TEMP_MAX REPLICAS MCL PTL"
                     " TEMP_DIST UPDATE_TYPE TEMP_UPDATE THREADS"
                            " CONSTRUCTION RCL_PERCENT BEAM_WIDTH BEAM_SIZE"
                            " GAMMA RANDOM_PERCENT\n";
        return 1;
    }

    const std::string filename = argv[1];
    SMRDSDST problem(filename);
    const std::string constructionMode = argv[2];
    bool usePT = constructionMode == "pt";
    bool useBeamSearch = constructionMode == "beam";
    bool useGrasp = constructionMode == "grasp";

    if (usePT) {
        if (argc < 14) {
            std::cerr << "PT requires at least the short configuration.\n";
            return 1;
        }

        const float tempMin = std::atof(argv[3]);
        const float tempMax = std::atof(argv[4]);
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

        PT<solSMRDSDST> algorithm(tempMin, tempMax, replicas, mcl, ptl,
                                  tempDistribution, updateType, tempUpdate);
        ExecTime executionTime;
        solSMRDSDST solution = algorithm.start(threads, &problem);
        const int executionTimeMs = executionTime.getTimeMs();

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
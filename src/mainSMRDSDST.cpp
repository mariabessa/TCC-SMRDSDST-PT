#include <iostream>
#include <cstdlib>
#include <vector>
#include <cassert>
#include "SMRDSDST.h"

int main(int argc, char* argv[]) {
    std::string filename = "data/instances/Instances/in02_001.dat"; 
    SMRDSDST problem(filename);

    solSMRDSDST s;
    s.sequence = {3, 4, 11, 20, 7, 10, 13, 1, 21, 9, 8, 19, 17, 16, 14, 5, 25, 6, 22, 15, 24, 12, 23, 18, 2};  
    double value = problem.evaluate(s);

    std::cout << "Sequence: ";
    for (int j : s.sequence) std::cout << j << " ";
    std::cout << "\n";

    std::cout << "Evaluate = " << value << "\n";

    std::string constructionMode = argc > 1 ? argv[1] : "random";
    bool useBeamSearch = constructionMode == "beam";
    bool useGrasp = constructionMode == "grasp";
    int width = argc > 2 ? std::atoi(argv[2]) : 2;
    int beamSize = argc > 3 ? std::atoi(argv[3]) : 8;
    double gamma = argc > 4 ? std::atof(argv[4]) : 0.01;
    double rclPercent = argc > 2 ? std::atof(argv[2]) : 0.2;

    solSMRDSDST initial = useBeamSearch
        ? problem.constructionBeamSearch(width, beamSize, gamma)
        : useGrasp ? problem.constructionGRASP(rclPercent)
                   : problem.construction();
    std::cout << (useBeamSearch ? "Initial beam-search construction: "
                 : useGrasp ? "Initial GRASP construction: "
                            : "Initial random construction: ");
    for (int j : initial.sequence) std::cout << j << " ";
    std::cout << "\n";
    std::cout << "Initial evaluate = " << initial.evalSol << "\n";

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
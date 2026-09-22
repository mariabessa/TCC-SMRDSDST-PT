#ifndef SMRDSDST_H
#define SMRDSDST_H
#include <iostream>
#include <fstream>
#include <sstream>
#include <atomic>
#include <atomic>



#include "../lib/pt-api/include/Problem.h"
//Single Machine Scheduling with Release Dates and Sequence-Dependent Setup Times
struct solSMRDSDST : public solution {
    std::vector<int> sequence;
};

struct SwapValidationStats {
    int rebuilds;
    int concatenations;
    int neighbors;
};

class SMRDSDST : public Problem<solSMRDSDST> {
private:
    enum class InitialConstructionMode { Random, Grasp, Beam };

    struct ConcatState {
        int F = -1;
        int L = -1;
        int E = 0;
        int D = 0;
        bool empty = true;
    };

    int numberJobs;
    InitialConstructionMode initialConstructionMode =
        InitialConstructionMode::Random;
    mutable std::atomic<int> constructionCounter{0};
    double initialRandomPercent = 0.3;
    double initialRclPercent = 0.2;
    int initialBeamWidth = 2;
    int initialBeamSize = 8;
    double initialBeamGamma = 0.01;
    std::vector<int> release;
    std::vector<int> processing;
    std::vector<std::vector<int>> setup;

    mutable std::vector<int> cachedSequence;
    mutable std::vector<std::vector<ConcatState>> intervalStates;
    mutable std::vector<std::vector<ConcatState>> reverseIntervalStates;

    ConcatState singleJobState(int job) const;
    ConcatState concatenate(const ConcatState& left, const ConcatState& right) const;
    void rebuildIntervalStates(const std::vector<int>& sequence) const;
    void ensureIntervalStates(const std::vector<int>& sequence) const;
    double makespanWithDummy(const ConcatState& state) const;
    double evaluateSequence(const std::vector<int>& sequence) const;

public:
    SMRDSDST(std::string filename);

    solSMRDSDST construction() override;
    void setConstructionMode(const std::string& mode, double rclPercent = 0.2,
                             int beamWidth = 2, int beamSize = 8,
                             double beamGamma = 0.01,
                             double randomPercent = 0.3);
    solSMRDSDST constructionRandom();
    solSMRDSDST constructionGRASP(double rclPercent = 0.2);
    solSMRDSDST constructionBeamSearch(
        int width = 2, int beamSize = 8, double gamma = 0.01);
    solSMRDSDST neighbor(solSMRDSDST sol) override;
    solSMRDSDST neighborGuided(solSMRDSDST sol, int candidateCount = 12);
    solSMRDSDST neighborSwap(solSMRDSDST sol);
    solSMRDSDST neighborLBlockInsertion(solSMRDSDST sol, int blockSize);
    solSMRDSDST neighborInversion(solSMRDSDST sol);
    solSMRDSDST localSearchSwap(solSMRDSDST solution);
    SwapValidationStats validateSwapNeighborhood(
        const solSMRDSDST& solution) const;
    double evaluate(solSMRDSDST sol) override;
    double evaluateSwap(const solSMRDSDST& sol, int first, int second) const;
    double evaluateInsertion(const solSMRDSDST& sol, int blockStart,
                             int blockSize, int insertionPosition) const;
    double evaluateInversion(const solSMRDSDST& sol, int first, int last) const;
};

#endif
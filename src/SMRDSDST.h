#ifndef SMRDSDST_H
#define SMRDSDST_H
#include <iostream>
#include <fstream>
#include <sstream>
#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <vector>
#include <limits>



#include "Problem.h"
//Single Machine Scheduling with Release Dates and Sequence-Dependent Setup Times
struct solSMRDSDST : public solution {
    std::vector<int> sequence;
};

// Ponto da curva de convergencia: registrado sempre que a melhor solucao
// global do PT melhora.
struct ConvergencePoint {
    double timeMs;
    double ptl;          // PTL estimado: chamadas de neighbor / (replicas * MCL)
    long long neighborCalls;
    double makespan;
};

struct SwapValidationStats {
    int rebuilds;
    int concatenations;
    int neighbors;
};

struct SolutionValidationReport {
    bool permutationValid = false;
    bool releaseDatesValid = false;
    bool setupsValid = false;
    bool makespanValid = false;
    bool valid = false;
    double linearMakespan = 0.0;
    double storedMakespan = 0.0;
    std::vector<std::string> errors;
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
    bool randomNeighborMode = false;
    int guidedCandidateCount = 12;
    // Operadores de vizinhanca ligados (indices em kNeighborOperatorNames);
    // o PT sorteia uniformemente entre eles.
    std::vector<int> enabledOperators{0, 1, 2, 3, 4, 5, 6, 7, 8};
    // Numero minimo de candidatos por passo para usar a avaliacao rapida.
    int fastEvaluationMinCandidates = 2;
    std::vector<int> release;
    std::vector<int> processing;
    std::vector<std::vector<int>> setup;

    // Rastreamento de convergencia (desligado por padrao)
    bool traceEnabled = false;
    int traceReplicas = 1;
    int traceMcl = 1;
    std::atomic<long long> traceNeighborCalls{0};
    std::atomic<double> traceBest{std::numeric_limits<double>::infinity()};
    std::chrono::steady_clock::time_point traceStart;
    std::mutex traceMutex;
    std::vector<ConvergencePoint> trace;
    void recordCandidate(const solSMRDSDST& candidate, long long calls);

    mutable std::vector<int> cachedSequence;
    mutable std::vector<std::vector<ConcatState>> intervalStates;
    mutable std::vector<std::vector<ConcatState>> reverseIntervalStates;

    ConcatState singleJobState(int job) const;
    ConcatState concatenate(const ConcatState& left, const ConcatState& right) const;
    int largestSetupPosition(const std::vector<int>& sequence) const;
    void rebuildIntervalStates(const std::vector<int>& sequence) const;
    void ensureIntervalStates(const std::vector<int>& sequence) const;
    double makespanWithDummy(const ConcatState& state) const;
    double evaluateSequence(const std::vector<int>& sequence) const;

public:
    SMRDSDST(std::string filename);

    int numberOfJobs() const { return numberJobs; }
    solSMRDSDST construction() override;
    solSMRDSDST constructionByMode();
    void setConstructionMode(const std::string& mode, double rclPercent = 0.2,
                             int beamWidth = 2, int beamSize = 8,
                             double beamGamma = 0.01,
                             double randomPercent = 0.3);
    void setNeighborMode(const std::string& mode);
    void setNeighborCandidates(int count);
    // Liga/desliga operadores: lista de nomes separados por virgula
    // (ex.: "swap,inversion") ou mascara de 9 caracteres 0/1 (ex.:
    // "101000110"). Pelo menos um deve ficar ligado.
    void setNeighborOperators(const std::string& spec);
    static const std::vector<std::string>& neighborOperatorNames();
    std::string enabledOperatorNames() const;
    void enableConvergenceTrace(int replicas, int mcl);
    std::vector<ConvergencePoint> convergenceTrace();
    long long neighborCalls() const;
    double estimatedPtl() const;
    solSMRDSDST constructionRandom();
    solSMRDSDST constructionGRASP(double rclPercent = 0.2);
    solSMRDSDST constructionBeamSearch(
        int width = 2, int beamSize = 8, double gamma = 0.01);
    solSMRDSDST neighbor(solSMRDSDST sol) override;
    solSMRDSDST neighborGuided(solSMRDSDST sol, int candidateCount = 12);
    solSMRDSDST neighborSwap(solSMRDSDST sol);
    solSMRDSDST neighborSwapGuided(solSMRDSDST sol);
    solSMRDSDST neighborInsertionGuided(solSMRDSDST sol);
    solSMRDSDST neighborSetupSwapGuided(solSMRDSDST sol);
    solSMRDSDST neighborSetupInsertionGuided(solSMRDSDST sol);
    solSMRDSDST neighborSetupInversionGuided(solSMRDSDST sol);
    solSMRDSDST neighborSetupLBlockInsertionGuided(
        solSMRDSDST sol, int blockSize);
    solSMRDSDST neighborLBlockInsertion(solSMRDSDST sol, int blockSize);
    solSMRDSDST neighborInversion(solSMRDSDST sol);
    solSMRDSDST localSearchSwap(solSMRDSDST solution);
    SwapValidationStats validateSwapNeighborhood(
        const solSMRDSDST& solution) const;
    SolutionValidationReport validateSolution(
        const solSMRDSDST& solution) const;
    // label (opcional): nome da instancia/origem, gravado em "instance" no JSON
    void writeGanttJson(const solSMRDSDST& solution, std::ostream& output,
                        const std::string& label = "") const;
    double evaluate(solSMRDSDST sol) override;
    double evaluateSwap(const solSMRDSDST& sol, int first, int second) const;
    double evaluateInsertion(const solSMRDSDST& sol, int blockStart,
                             int blockSize, int insertionPosition) const;
    double evaluateInversion(const solSMRDSDST& sol, int first, int last) const;
};

#endif
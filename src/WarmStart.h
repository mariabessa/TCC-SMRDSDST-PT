#ifndef WARM_START_H
#define WARM_START_H

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <vector>

#include "Problem.h"

// Warm start para definir a temperatura maxima (Tmax) do PT.
//
// A pt-api aceita uma piora delta > 0 com probabilidade exp(-delta / T).
// O warm start faz um passeio aleatorio (todo vizinho e aceito) usando os
// mesmos construction() e neighbor() do PT, guarda as pioras observadas e
// escolhe Tmax de forma que a probabilidade media de aceitar essas pioras
// seja igual a acceptanceProbability (por exemplo 0,9):
//
//     (1 / |D+|) * soma_{delta em D+} exp(-delta / Tmax) = p
//
// A equacao e resolvida por bissecao, pois o lado esquerdo cresce com T.
// Tambem e informada a aproximacao classica Tmax = -media(D+) / ln(p).

struct WarmStartResult {
    double acceptanceProbability = 0.0;
    double tMax = 0.0;            // resolve a media de exp(-delta/T) = p
    double tMaxMeanDelta = 0.0;   // -media(delta+) / ln(p)
    int samples = 0;              // vizinhos avaliados
    int worseningMoves = 0;       // vizinhos com delta > 0
    int improvingMoves = 0;       // vizinhos com delta < 0
    int neutralMoves = 0;         // vizinhos com delta = 0
    double meanPositiveDelta = 0.0;
    double minPositiveDelta = 0.0;
    double maxPositiveDelta = 0.0;
    double initialEval = 0.0;
    double bestEval = 0.0;
    double achievedAcceptance = 0.0; // media de exp(-delta/tMax) nas pioras
};

inline double meanAcceptance(const std::vector<double>& deltas,
                             double temperature) {
    double sum = 0.0;
    for (double delta : deltas) {
        sum += std::exp(-delta / temperature);
    }
    return sum / static_cast<double>(deltas.size());
}

// Encontra T tal que meanAcceptance(deltas, T) = probability.
inline double solveTemperature(const std::vector<double>& deltas,
                               double probability) {
    double low = 1e-12;
    double high = std::max(1.0, *std::max_element(deltas.begin(),
                                                  deltas.end()));
    while (meanAcceptance(deltas, high) < probability) {
        high *= 2.0;
    }
    for (int iteration = 0; iteration < 200; ++iteration) {
        const double middle = 0.5 * (low + high);
        if (meanAcceptance(deltas, middle) < probability) {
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

// Passeio aleatorio (todo vizinho e aceito) que devolve as pioras (delta > 0)
// observadas e preenche as contagens em result.
template <typename S>
std::vector<double> sampleWorseningDeltas(Problem<S>* problem, int samples,
                                          WarmStartResult& result,
                                          int restartEvery = 0) {
    if (samples <= 0) {
        throw std::invalid_argument("samples must be positive");
    }
    result.samples = samples;

    std::vector<double> positiveDeltas;
    positiveDeltas.reserve(samples);

    S current = problem->construction();
    current.evalSol = problem->evaluate(current);
    result.initialEval = current.evalSol;
    result.bestEval = current.evalSol;

    for (int sample = 0; sample < samples; ++sample) {
        if (restartEvery > 0 && sample > 0 && sample % restartEvery == 0) {
            current = problem->construction();
            current.evalSol = problem->evaluate(current);
        }

        S neighbor = problem->neighbor(current);
        neighbor.evalSol = problem->evaluate(neighbor);
        const double delta = neighbor.evalSol - current.evalSol;

        if (delta > 0.0) {
            positiveDeltas.push_back(delta);
        } else if (delta < 0.0) {
            ++result.improvingMoves;
        } else {
            ++result.neutralMoves;
        }

        result.bestEval = std::min(result.bestEval, neighbor.evalSol);
        current = neighbor; // passeio aleatorio: temperatura infinita
    }

    result.worseningMoves = static_cast<int>(positiveDeltas.size());
    return positiveDeltas;
}

// Preenche Tmax e as estatisticas a partir das pioras amostradas.
inline void summarizeDeltas(const std::vector<double>& positiveDeltas,
                            double acceptanceProbability,
                            WarmStartResult& result) {
    result.acceptanceProbability = acceptanceProbability;
    if (positiveDeltas.empty()) {
        // Nenhuma piora observada: qualquer T > 0 aceita tudo.
        result.tMax = 1.0;
        result.tMaxMeanDelta = 1.0;
        result.achievedAcceptance = 1.0;
        return;
    }

    result.meanPositiveDelta =
        std::accumulate(positiveDeltas.begin(), positiveDeltas.end(), 0.0) /
        static_cast<double>(positiveDeltas.size());
    result.minPositiveDelta =
        *std::min_element(positiveDeltas.begin(), positiveDeltas.end());
    result.maxPositiveDelta =
        *std::max_element(positiveDeltas.begin(), positiveDeltas.end());
    result.tMaxMeanDelta =
        -result.meanPositiveDelta / std::log(acceptanceProbability);
    result.tMax = solveTemperature(positiveDeltas, acceptanceProbability);
    result.achievedAcceptance = meanAcceptance(positiveDeltas, result.tMax);
}

template <typename S>
WarmStartResult warmStart(Problem<S>* problem, double acceptanceProbability,
                          int samples, int restartEvery = 0) {
    if (acceptanceProbability <= 0.0 || acceptanceProbability >= 1.0) {
        throw std::invalid_argument(
            "acceptance probability must be in (0, 1)");
    }

    WarmStartResult result;
    const std::vector<double> positiveDeltas =
        sampleWorseningDeltas(problem, samples, result, restartEvery);
    summarizeDeltas(positiveDeltas, acceptanceProbability, result);
    return result;
}

// Variante "descida": so anda quando o vizinho melhora ou empata; quando
// piora, guarda o delta e NAO anda. Mede as pioras a partir de solucoes boas
// (barreiras entre otimos locais). A cada samples/restarts passos recomeca de
// uma nova construcao, para nao depender de um unico otimo local.
template <typename S>
std::vector<double> sampleDescentDeltas(Problem<S>* problem, int samples,
                                        WarmStartResult& result,
                                        int restarts = 10) {
    if (samples <= 0) {
        throw std::invalid_argument("samples must be positive");
    }
    result.samples = samples;
    const int perRestart = std::max(1, samples / std::max(1, restarts));

    std::vector<double> positiveDeltas;
    positiveDeltas.reserve(samples);

    S current = problem->construction();
    current.evalSol = problem->evaluate(current);
    result.initialEval = current.evalSol;
    result.bestEval = current.evalSol;

    for (int sample = 0; sample < samples; ++sample) {
        if (sample > 0 && sample % perRestart == 0) {
            current = problem->construction();
            current.evalSol = problem->evaluate(current);
        }

        S neighbor = problem->neighbor(current);
        neighbor.evalSol = problem->evaluate(neighbor);
        const double delta = neighbor.evalSol - current.evalSol;

        if (delta > 0.0) {
            positiveDeltas.push_back(delta); // so guarda, nao aceita
        } else {
            if (delta < 0.0) {
                ++result.improvingMoves;
            } else {
                ++result.neutralMoves;
            }
            current = neighbor;
            result.bestEval = std::min(result.bestEval, current.evalSol);
        }
    }

    result.worseningMoves = static_cast<int>(positiveDeltas.size());
    return positiveDeltas;
}

template <typename S>
WarmStartResult warmStartDescent(Problem<S>* problem,
                                 double acceptanceProbability, int samples,
                                 int restarts = 10) {
    if (acceptanceProbability <= 0.0 || acceptanceProbability >= 1.0) {
        throw std::invalid_argument(
            "acceptance probability must be in (0, 1)");
    }
    WarmStartResult result;
    const std::vector<double> positiveDeltas =
        sampleDescentDeltas(problem, samples, result, restarts);
    summarizeDeltas(positiveDeltas, acceptanceProbability, result);
    return result;
}

#endif

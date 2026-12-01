#pragma once

#include "domain/prediction/HourlyVitals.h"
#include "domain/prediction/PredictionFeatures.h"

#include <optional>
#include <vector>

// Monta as features do modelo a partir de uma leitura por hora, refazendo o pré-processamento
// do treino como o StreamingNews2Predictor (machine_learning/edge/news2Predictor.py):
// - leitura fora da faixa plausível conta como ausente;
// - sinal vital ausente repete o último valor conhecido (forward-fill causal);
// - FiO₂ ausente repete o último registro por até 4 h e depois volta a ar ambiente;
// - a hora só vale se todos os sinais vitais tiverem valor, e a predição precisa de duas
//   horas válidas (t e t-1).
class PredictionFeatureBuilder
{
public:
    struct Result
    {
        // vazio enquanto não há t e t-1 completas
        std::optional<PredictionFeatures> features;
        // sinais vitais nunca medidos até esta hora (o que impede a predição)
        std::vector<ModelVital> missing;
    };

    explicit PredictionFeatureBuilder(const ModelContract& contract);

    Result add(const HourlyVitals& hour);

private:
    using Reading = std::array<double, ModelVitalCount>;

    std::array<std::optional<double>, ModelVitalCount> fill(const HourlyVitals& hour);
    PredictionFeatures features(const Reading& current, const Reading& previous) const;

    ModelContract m_contract;
    std::array<std::optional<double>, ModelVitalCount> m_lastKnown{};
    int m_hoursSinceOxygenRecord = 0;
    std::optional<Reading> m_previous;
};

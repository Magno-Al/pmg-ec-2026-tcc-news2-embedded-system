#pragma once

#include "domain/prediction/PredictionFeatures.h"

// Fronteira com o modelo de predição (XGBoost do machine_learning): probabilidade, de 0 a 1, de
// o NEWS2 atingir 5 ou mais em alguma das próximas horas do horizonte.
class DeteriorationPredictor
{
public:
    virtual ~DeteriorationPredictor() = default;

    virtual const ModelContract& contract() const = 0;
    virtual double probability(const PredictionFeatures& features) const = 0;
};

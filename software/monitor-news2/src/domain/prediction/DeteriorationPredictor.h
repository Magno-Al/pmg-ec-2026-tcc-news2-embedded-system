#pragma once

#include "domain/prediction/HourlyVitals.h"

#include <QString>

#include <functional>
#include <optional>
#include <vector>

// Resultado de uma execução do modelo para a última hora corrida do plantão.
struct DeteriorationPrediction
{
    // probabilidade, de 0 a 1, de o NEWS2 atingir 5 ou mais nas próximas horas do horizonte;
    // vazia enquanto o modelo não tem a hora atual e a anterior completas
    std::optional<double> probability;
    bool isAlert = false;
    double alertThreshold = 0.0;
    // sinais vitais nunca medidos no plantão, que impedem a execução
    std::vector<ModelVital> missing;
    // vazio quando o modelo rodou
    QString error;
};

// Fronteira com o modelo de predição do machine_learning (XGBoost). Recebe as horas completas
// do plantão que terminam no instante da execução, em ordem, e responde depois, de forma
// assíncrona: o modelo roda fora do app.
class DeteriorationPredictor
{
public:
    using Completion = std::function<void(const DeteriorationPrediction&)>;

    virtual ~DeteriorationPredictor() = default;

    virtual void predict(const std::vector<HourlyVitals>& hours, Completion completion) = 0;
};

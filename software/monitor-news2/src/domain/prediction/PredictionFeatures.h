#pragma once

#include "domain/prediction/HourlyVitals.h"

#include <array>
#include <utility>

// As 21 features do modelo (machine_learning/features.json): valor na hora t, valor na hora
// t-1 (lag1) e a variação entre elas (delta) de cada sinal vital e do NEWS2, na ordem das
// colunas do treino.
constexpr int PredictionFeatureCount = 21;

using PredictionFeatures = std::array<float, PredictionFeatureCount>;

constexpr std::array<const char*, PredictionFeatureCount> PredictionFeatureNames = {
    "Resp", "O2Sat", "SBP", "HR", "Temp", "FiO2",
    "Resp_lag1", "Resp_delta",
    "O2Sat_lag1", "O2Sat_delta",
    "SBP_lag1", "SBP_delta",
    "HR_lag1", "HR_delta",
    "Temp_lag1", "Temp_delta",
    "FiO2_lag1", "FiO2_delta",
    "news2", "news2_lag1", "news2_delta"
};

// O que o modelo exportado exige das leituras (machine_learning/edge/model/metadata.json).
struct ModelContract
{
    // faixa plausível de cada sinal vital: fora dela, a leitura é tratada como ausente
    std::array<std::pair<double, double>, ModelVitalCount> plausibleRanges{};
    // FiO₂ de ar ambiente, usada quando não há registro de oxigênio
    double roomAirInspiredOxygenFraction = 0.21;
    // horas que o último registro de FiO₂ continua valendo
    int inspiredOxygenFillLimitHours = 4;
    // probabilidade a partir da qual a predição é um alerta (recall de 80% na validação)
    double alertThreshold = 0.5;
    int horizonHours = 6;
};

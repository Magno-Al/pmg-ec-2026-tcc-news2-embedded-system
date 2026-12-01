#pragma once

#include <QtGlobal>

#include <array>
#include <optional>

// Sinais vitais que o modelo de predição usa, na ordem das colunas do treino (PhysioNet 2019:
// Resp, O2Sat, SBP, HR, Temp, FiO2).
enum class ModelVital
{
    RespiratoryRate,
    OxygenSaturation,
    SystolicPressure,
    HeartRate,
    Temperature,
    InspiredOxygenFraction
};

constexpr int ModelVitalCount = 6;

constexpr std::array<ModelVital, ModelVitalCount> AllModelVitals = {
    ModelVital::RespiratoryRate,
    ModelVital::OxygenSaturation,
    ModelVital::SystolicPressure,
    ModelVital::HeartRate,
    ModelVital::Temperature,
    ModelVital::InspiredOxygenFraction
};

// Uma hora de sinais vitais, como as linhas do treino: a mediana do que foi medido na hora;
// vazio quando nada foi medido (o modelo repete o último valor conhecido).
struct HourlyVitals
{
    qint64 hourStart = 0;
    std::array<std::optional<double>, ModelVitalCount> values{};

    std::optional<double>& operator[](ModelVital vital) { return values[size_t(vital)]; }
    const std::optional<double>& operator[](ModelVital vital) const
    {
        return values[size_t(vital)];
    }
};

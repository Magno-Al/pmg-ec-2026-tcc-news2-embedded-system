#pragma once

#include "domain/prediction/DeteriorationPredictor.h"
#include "domain/prediction/ForecastRepository.h"
#include "domain/prediction/HourlyVitalsAggregator.h"
#include "domain/prediction/PredictionFeatureBuilder.h"

#include <QtGlobal>

#include <optional>
#include <vector>

// Predição de deterioração durante o plantão. As horas contam a partir do início do plantão;
// cada hora fecha com a mediana de cada sinal vital (como as linhas do treino) e dispara uma
// execução do modelo com a hora atual e a anterior. A primeira probabilidade sai, no mínimo,
// 2 h depois do início, e só com todos os sinais vitais já medidos (a PA é digitada). As horas
// e as execuções vão para o repositório, para a predição continuar após um reinício.
class DeteriorationForecast
{
public:
    static constexpr qint64 HourMilliseconds = 3'600'000;
    // FiO₂ para "O₂ suplementar": o registro manual não informa o fluxo. Valor provisório, de
    // uma cânula nasal a ~2 L/min, até o registro passar a pedir o fluxo ou a FiO₂.
    static constexpr double SupplementalOxygenFraction = 0.28;

    struct Run
    {
        qint64 at = 0;
        std::optional<double> probability;
        // sinais vitais nunca medidos no plantão, que impediram a execução
        std::vector<ModelVital> missing;
    };

    // predictor nulo: modelo indisponível (a predição não roda); repository nulo: sem persistência
    DeteriorationForecast(DeteriorationPredictor* predictor, ForecastRepository* repository);

    bool isAvailable() const { return m_predictor != nullptr; }
    bool isActive() const { return m_shiftStartedAt.has_value(); }

    // retoma o plantão gravado, se houver; devolve o início dele
    std::optional<qint64> resumeOpenShift();
    void startShift(qint64 now);
    void finishShift();

    void recordPulseOximetry(int heartRate, int oxygenSaturation, int respiratoryRate);
    void recordTemperature(double celsius);
    void recordSystolicPressure(int systolic);
    void recordOxygen(bool isOnSupplementalOxygen);

    // fecha as horas vencidas até now; devolve as execuções feitas
    std::vector<Run> update(qint64 now);

    const std::optional<Run>& lastRun() const { return m_lastRun; }
    std::optional<double> previousProbability() const { return m_previousProbability; }
    std::optional<qint64> shiftStartedAt() const { return m_shiftStartedAt; }
    qint64 nextRunAt() const { return m_currentHourStart + HourMilliseconds; }
    qint64 earliestResultAt() const;
    bool isAlert(double probability) const;
    double alertThreshold() const;

private:
    Run closeHour(qint64 hourStart);
    void rememberRun(const Run& run);

    DeteriorationPredictor* m_predictor;
    ForecastRepository* m_repository;
    std::optional<qint64> m_shiftStartedAt;
    qint64 m_currentHourStart = 0;
    HourlyVitalsAggregator m_aggregator;
    std::optional<PredictionFeatureBuilder> m_featureBuilder;
    std::optional<bool> m_isOnSupplementalOxygen;
    std::optional<Run> m_lastRun;
    std::optional<double> m_previousProbability;
};

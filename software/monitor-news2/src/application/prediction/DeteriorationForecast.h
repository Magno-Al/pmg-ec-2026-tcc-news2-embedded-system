#pragma once

#include "domain/prediction/DeteriorationPredictor.h"
#include "domain/prediction/ForecastRepository.h"
#include "domain/prediction/HourlyVitalsAggregator.h"

#include <QtGlobal>

#include <memory>
#include <optional>
#include <vector>

// Predição de deterioração durante o plantão. As horas contam a partir do início do plantão;
// cada hora fecha com a mediana de cada sinal vital (como as linhas do treino) e dispara uma
// execução do modelo com todas as horas do plantão. O modelo responde depois (roda fora do
// app); a primeira probabilidade sai, no mínimo, 2 h após o início, e só com todos os sinais
// vitais já medidos (a PA é digitada). As horas e as execuções vão para o repositório, para a
// predição continuar após um reinício.
class DeteriorationForecast
{
public:
    static constexpr qint64 HourMilliseconds = 3'600'000;
    // FiO₂ para "O₂ suplementar": o registro manual não informa o fluxo. Valor provisório, de
    // uma cânula nasal a ~2 L/min, até o registro passar a pedir o fluxo ou a FiO₂.
    static constexpr double SupplementalOxygenFraction = 0.28;
    // FiO₂ de ar ambiente
    static constexpr double RoomAirOxygenFraction = 0.21;

    struct Run
    {
        // fim da hora que a execução avaliou
        qint64 at = 0;
        std::optional<double> probability;
        bool isAlert = false;
        std::vector<ModelVital> missing;
        QString error;
    };

    // predictor nulo: predição desligada; repository nulo: sem persistência
    DeteriorationForecast(DeteriorationPredictor* predictor, ForecastRepository* repository);

    bool isAvailable() const { return m_predictor != nullptr; }
    bool isActive() const { return m_shiftStartedAt.has_value(); }
    bool isPredicting() const { return m_pendingRunAt.has_value(); }

    // retoma o plantão gravado, se houver; devolve o início dele
    std::optional<qint64> resumeOpenShift();
    void startShift(qint64 now);
    void finishShift();

    void recordPulseOximetry(int heartRate, int oxygenSaturation, int respiratoryRate);
    void recordTemperature(double celsius);
    void recordSystolicPressure(int systolic);
    void recordOxygen(bool isOnSupplementalOxygen);

    // fecha as horas vencidas até now e pede a execução da última
    void update(qint64 now);
    // execuções que terminaram desde a chamada anterior
    std::vector<Run> takeCompletedRuns();

    const std::optional<Run>& lastRun() const { return m_lastRun; }
    std::optional<double> previousProbability() const { return m_previousProbability; }
    const std::vector<HourlyVitals>& hours() const { return m_hours; }
    qint64 nextRunAt() const { return m_currentHourStart + HourMilliseconds; }
    qint64 earliestResultAt() const;

private:
    void closeHour(qint64 hourStart);
    void requestRun(qint64 at);
    void complete(qint64 at, const DeteriorationPrediction& prediction);
    void rememberRun(const Run& run);

    DeteriorationPredictor* m_predictor;
    ForecastRepository* m_repository;
    std::optional<qint64> m_shiftStartedAt;
    qint64 m_currentHourStart = 0;
    HourlyVitalsAggregator m_aggregator;
    std::vector<HourlyVitals> m_hours;
    std::optional<bool> m_isOnSupplementalOxygen;
    std::optional<qint64> m_pendingRunAt;
    std::vector<Run> m_completedRuns;
    std::optional<Run> m_lastRun;
    std::optional<double> m_previousProbability;
    // muda a cada plantão: a resposta de uma execução de um plantão anterior é ignorada, e a de
    // um objeto já destruído também (o weak_ptr não trava mais)
    std::shared_ptr<int> m_shiftGeneration = std::make_shared<int>(0);
};

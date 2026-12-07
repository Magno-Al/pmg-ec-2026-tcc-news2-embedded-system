#pragma once

#include "domain/prediction/DeteriorationPredictor.h"
#include "domain/prediction/ForecastRepository.h"
#include "domain/prediction/SlidingHours.h"
#include "domain/prediction/VitalsBlockAggregator.h"

#include <QtGlobal>

#include <memory>
#include <optional>
#include <vector>

// Predição de deterioração durante o plantão. A cada 5 min, contados do início do plantão, um
// bloco fecha com a mediana de cada sinal vital e vai para o repositório. Fechado o bloco, e a
// partir de 1 h de plantão, o modelo roda com as horas completas que terminam ali (SlidingHours):
// a hora atual (t) é a última hora corrida, e não a hora do relógio, por isso há uma predição
// nova a cada 5 min. O modelo responde depois (roda fora do app). Ele precisa de t e t-1, então
// a primeira probabilidade sai 2 h após o início, e só com todos os sinais vitais já medidos
// (a PA é digitada); antes disso a execução devolve o que falta. Blocos e execuções ficam
// gravados, para a predição continuar após um reinício.
class DeteriorationForecast
{
public:
    static constexpr qint64 BlockMilliseconds = 300'000;
    static constexpr qint64 HourMilliseconds = SlidingHours::HourMilliseconds;
    // FiO₂ para "O₂ suplementar": o registro manual não informa o fluxo. Valor provisório, de
    // uma cânula nasal a ~2 L/min, até o registro passar a pedir o fluxo ou a FiO₂.
    static constexpr double SupplementalOxygenFraction = 0.28;
    // FiO₂ de ar ambiente
    static constexpr double RoomAirOxygenFraction = 0.21;

    struct Run
    {
        // fim da hora que a execução avaliou (fim do bloco)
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

    // fecha os blocos vencidos até now e pede a execução do último
    void update(qint64 now);
    // execuções que terminaram desde a chamada anterior
    std::vector<Run> takeCompletedRuns();

    const std::optional<Run>& lastRun() const { return m_lastRun; }
    std::optional<double> previousProbability() const { return m_previousProbability; }
    const std::vector<VitalsBlock>& blocks() const { return m_blocks; }
    qint64 shiftStartedAt() const { return m_shiftStartedAt.value_or(0); }
    qint64 nextRunAt() const;
    qint64 earliestResultAt() const;

private:
    void closeBlock(qint64 blockStart);
    void requestRun(qint64 at);
    void complete(qint64 at, const DeteriorationPrediction& prediction);
    void rememberRun(const Run& run);

    DeteriorationPredictor* m_predictor;
    ForecastRepository* m_repository;
    std::optional<qint64> m_shiftStartedAt;
    qint64 m_currentBlockStart = 0;
    VitalsBlockAggregator m_aggregator;
    std::vector<VitalsBlock> m_blocks;
    std::optional<bool> m_isOnSupplementalOxygen;
    std::optional<qint64> m_pendingRunAt;
    std::vector<Run> m_completedRuns;
    std::optional<Run> m_lastRun;
    std::optional<double> m_previousProbability;
    // muda a cada plantão: a resposta de uma execução de um plantão anterior é ignorada, e a de
    // um objeto já destruído também (o weak_ptr não trava mais)
    std::shared_ptr<int> m_shiftGeneration = std::make_shared<int>(0);
};

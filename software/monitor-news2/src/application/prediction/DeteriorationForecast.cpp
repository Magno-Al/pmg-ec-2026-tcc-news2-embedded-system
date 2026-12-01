#include "application/prediction/DeteriorationForecast.h"

#include <algorithm>

namespace
{

// o modelo roda a partir da primeira hora completa (t); o resultado precisa também de t-1
constexpr qint64 FirstRunHours = 1;
constexpr qint64 FirstResultHours = 2;

}

DeteriorationForecast::DeteriorationForecast(
    DeteriorationPredictor* predictor,
    ForecastRepository* repository
)
    : m_predictor(predictor)
    , m_repository(repository)
{
}

std::optional<qint64> DeteriorationForecast::resumeOpenShift()
{
    if(!m_repository)
    {
        return std::nullopt;
    }
    const std::optional<StoredShift> stored = m_repository->openShift();
    if(!stored)
    {
        return std::nullopt;
    }
    ++*m_shiftGeneration;
    m_shiftStartedAt = stored->startedAt;
    m_aggregator = VitalsBlockAggregator();
    m_blocks = stored->blocks;
    m_currentBlockStart = m_blocks.empty() ? stored->startedAt
                                           : m_blocks.back().start + BlockMilliseconds;
    for(const ForecastRun& run : stored->runs)
    {
        rememberRun(Run{run.at, run.probability, run.isAlert, {}, {}});
    }
    return m_shiftStartedAt;
}

void DeteriorationForecast::startShift(qint64 now)
{
    ++*m_shiftGeneration;
    m_shiftStartedAt = now;
    m_currentBlockStart = now;
    m_aggregator = VitalsBlockAggregator();
    m_blocks.clear();
    m_isOnSupplementalOxygen.reset();
    m_pendingRunAt.reset();
    m_completedRuns.clear();
    m_lastRun.reset();
    m_previousProbability.reset();
    if(m_repository)
    {
        m_repository->startShift(now);
    }
}

void DeteriorationForecast::finishShift()
{
    ++*m_shiftGeneration;
    m_shiftStartedAt.reset();
    m_blocks.clear();
    m_isOnSupplementalOxygen.reset();
    m_pendingRunAt.reset();
    m_completedRuns.clear();
    m_lastRun.reset();
    m_previousProbability.reset();
    if(m_repository)
    {
        m_repository->finishShift();
    }
}

void DeteriorationForecast::recordPulseOximetry(
    int heartRate,
    int oxygenSaturation,
    int respiratoryRate
)
{
    if(!isActive())
    {
        return;
    }
    // 0 é leitura ainda não fechada pelo sensor, não medida
    if(heartRate > 0)
    {
        m_aggregator.add(ModelVital::HeartRate, heartRate);
    }
    if(oxygenSaturation > 0)
    {
        m_aggregator.add(ModelVital::OxygenSaturation, oxygenSaturation);
    }
    if(respiratoryRate > 0)
    {
        m_aggregator.add(ModelVital::RespiratoryRate, respiratoryRate);
    }
}

void DeteriorationForecast::recordTemperature(double celsius)
{
    if(isActive())
    {
        m_aggregator.add(ModelVital::Temperature, celsius);
    }
}

void DeteriorationForecast::recordSystolicPressure(int systolic)
{
    if(isActive())
    {
        m_aggregator.add(ModelVital::SystolicPressure, systolic);
    }
}

void DeteriorationForecast::recordOxygen(bool isOnSupplementalOxygen)
{
    m_isOnSupplementalOxygen = isOnSupplementalOxygen;
}

void DeteriorationForecast::update(qint64 now)
{
    if(!isActive())
    {
        return;
    }
    // Os blocos perdidos com o equipamento desligado fecham vazios (o modelo repete o último
    // valor conhecido, como no treino); só o último é avaliado.
    bool hasClosedBlock = false;
    while(now >= m_currentBlockStart + BlockMilliseconds)
    {
        closeBlock(m_currentBlockStart);
        m_currentBlockStart += BlockMilliseconds;
        hasClosedBlock = true;
    }
    const qint64 firstRunAt = *m_shiftStartedAt + FirstRunHours * HourMilliseconds;
    if(hasClosedBlock && m_currentBlockStart >= firstRunAt)
    {
        requestRun(m_currentBlockStart);
    }
}

std::vector<DeteriorationForecast::Run> DeteriorationForecast::takeCompletedRuns()
{
    std::vector<Run> runs;
    runs.swap(m_completedRuns);
    return runs;
}

void DeteriorationForecast::closeBlock(qint64 blockStart)
{
    VitalsBlock block = m_aggregator.close(blockStart);
    const bool hasMeasurement = std::any_of(
        block.values.begin(), block.values.end(),
        [](const std::optional<double>& value) { return value.has_value(); }
    );
    // bloco vazio (sem dedo, equipamento desligado) não guarda nada: nem o O₂ entra sozinho
    if(!hasMeasurement)
    {
        return;
    }
    // o estado de O₂ registrado vale para o bloco inteiro; sem registro, o modelo usa ar ambiente
    if(m_isOnSupplementalOxygen)
    {
        block[ModelVital::InspiredOxygenFraction] =
            *m_isOnSupplementalOxygen ? SupplementalOxygenFraction : RoomAirOxygenFraction;
    }
    m_blocks.push_back(block);
    if(m_repository)
    {
        m_repository->saveBlock(block);
    }
}

void DeteriorationForecast::requestRun(qint64 at)
{
    // uma execução ainda sem resposta (modelo lento) não é sobreposta: o bloco seguinte a cobre
    if(!m_predictor || m_pendingRunAt)
    {
        return;
    }
    m_pendingRunAt = at;
    const std::weak_ptr<int> generation = m_shiftGeneration;
    const int requestedGeneration = *m_shiftGeneration;
    m_predictor->predict(
        SlidingHours::endingAt(m_blocks, *m_shiftStartedAt, at),
        [this, generation, requestedGeneration, at](const DeteriorationPrediction& prediction) {
            const std::shared_ptr<int> current = generation.lock();
            if(!current || *current != requestedGeneration)
            {
                return;
            }
            complete(at, prediction);
        }
    );
}

void DeteriorationForecast::complete(qint64 at, const DeteriorationPrediction& prediction)
{
    m_pendingRunAt.reset();
    const Run run{
        at, prediction.probability, prediction.isAlert, prediction.missing, prediction.error
    };
    if(m_repository && prediction.error.isEmpty())
    {
        m_repository->saveRun({run.at, run.probability, run.isAlert});
    }
    rememberRun(run);
    m_completedRuns.push_back(run);
}

void DeteriorationForecast::rememberRun(const Run& run)
{
    if(m_lastRun && m_lastRun->probability)
    {
        m_previousProbability = m_lastRun->probability;
    }
    m_lastRun = run;
}

qint64 DeteriorationForecast::nextRunAt() const
{
    return std::max(
        m_currentBlockStart + BlockMilliseconds,
        shiftStartedAt() + FirstRunHours * HourMilliseconds
    );
}

qint64 DeteriorationForecast::earliestResultAt() const
{
    return m_shiftStartedAt.value_or(0) + FirstResultHours * HourMilliseconds;
}

#include "application/prediction/DeteriorationForecast.h"

namespace
{

// a primeira execução com resultado precisa de duas horas fechadas (t e t-1)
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
    m_aggregator = HourlyVitalsAggregator();
    m_hours = stored->hours;
    m_currentHourStart = m_hours.empty() ? stored->startedAt
                                         : m_hours.back().hourStart + HourMilliseconds;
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
    m_currentHourStart = now;
    m_aggregator = HourlyVitalsAggregator();
    m_hours.clear();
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
    m_hours.clear();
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
    // O equipamento desligado por mais de uma hora fecha as horas perdidas vazias (o modelo
    // repete o último valor conhecido, como no treino); só a última hora é avaliada.
    bool hasClosedHour = false;
    while(now >= m_currentHourStart + HourMilliseconds)
    {
        closeHour(m_currentHourStart);
        m_currentHourStart += HourMilliseconds;
        hasClosedHour = true;
    }
    if(hasClosedHour)
    {
        requestRun(m_currentHourStart);
    }
}

std::vector<DeteriorationForecast::Run> DeteriorationForecast::takeCompletedRuns()
{
    std::vector<Run> runs;
    runs.swap(m_completedRuns);
    return runs;
}

void DeteriorationForecast::closeHour(qint64 hourStart)
{
    HourlyVitals hour = m_aggregator.close(hourStart);
    // o estado de O₂ registrado vale para a hora inteira; sem registro, o modelo usa ar ambiente
    if(m_isOnSupplementalOxygen)
    {
        hour[ModelVital::InspiredOxygenFraction] =
            *m_isOnSupplementalOxygen ? SupplementalOxygenFraction : RoomAirOxygenFraction;
    }
    m_hours.push_back(hour);
    if(m_repository)
    {
        m_repository->saveHour(hour);
    }
}

void DeteriorationForecast::requestRun(qint64 at)
{
    // uma execução ainda sem resposta (modelo lento) não é sobreposta: a hora seguinte a cobre
    if(!m_predictor || m_pendingRunAt)
    {
        return;
    }
    m_pendingRunAt = at;
    const std::weak_ptr<int> generation = m_shiftGeneration;
    const int requestedGeneration = *m_shiftGeneration;
    m_predictor->predict(
        m_hours,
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

qint64 DeteriorationForecast::earliestResultAt() const
{
    return m_shiftStartedAt.value_or(0) + FirstResultHours * HourMilliseconds;
}

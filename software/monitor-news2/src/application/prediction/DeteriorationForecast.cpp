#include "application/prediction/DeteriorationForecast.h"

namespace
{

// a primeira execução precisa de duas horas fechadas (t e t-1)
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
    if(!m_predictor || !m_repository)
    {
        return std::nullopt;
    }
    const std::optional<StoredShift> stored = m_repository->openShift();
    if(!stored)
    {
        return std::nullopt;
    }
    m_shiftStartedAt = stored->startedAt;
    m_featureBuilder.emplace(m_predictor->contract());
    m_aggregator = HourlyVitalsAggregator();
    m_currentHourStart = stored->startedAt;
    for(const HourlyVitals& hour : stored->hours)
    {
        m_featureBuilder->add(hour);
        m_currentHourStart = hour.hourStart + HourMilliseconds;
    }
    for(const ForecastRun& run : stored->runs)
    {
        rememberRun(Run{run.at, run.probability, {}});
    }
    return m_shiftStartedAt;
}

void DeteriorationForecast::startShift(qint64 now)
{
    m_shiftStartedAt = now;
    m_currentHourStart = now;
    m_aggregator = HourlyVitalsAggregator();
    m_isOnSupplementalOxygen.reset();
    m_lastRun.reset();
    m_previousProbability.reset();
    if(m_predictor)
    {
        m_featureBuilder.emplace(m_predictor->contract());
    }
    if(m_repository)
    {
        m_repository->startShift(now);
    }
}

void DeteriorationForecast::finishShift()
{
    m_shiftStartedAt.reset();
    m_featureBuilder.reset();
    m_isOnSupplementalOxygen.reset();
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

std::vector<DeteriorationForecast::Run> DeteriorationForecast::update(qint64 now)
{
    std::vector<Run> runs;
    if(!isActive() || !m_featureBuilder)
    {
        return runs;
    }
    // o equipamento desligado por mais de uma hora fecha as horas perdidas vazias: o modelo
    // repete o último valor conhecido, como no treino
    while(now >= m_currentHourStart + HourMilliseconds)
    {
        runs.push_back(closeHour(m_currentHourStart));
        m_currentHourStart += HourMilliseconds;
    }
    return runs;
}

DeteriorationForecast::Run DeteriorationForecast::closeHour(qint64 hourStart)
{
    HourlyVitals hour = m_aggregator.close(hourStart);
    // o estado de O₂ registrado vale para a hora inteira; sem registro, o modelo usa ar ambiente
    if(m_isOnSupplementalOxygen)
    {
        hour[ModelVital::InspiredOxygenFraction] = *m_isOnSupplementalOxygen
            ? SupplementalOxygenFraction
            : m_predictor->contract().roomAirInspiredOxygenFraction;
    }
    const PredictionFeatureBuilder::Result result = m_featureBuilder->add(hour);
    Run run;
    run.at = hourStart + HourMilliseconds;
    run.missing = result.missing;
    if(result.features)
    {
        run.probability = m_predictor->probability(*result.features);
    }
    if(m_repository)
    {
        m_repository->saveHour(hour);
        m_repository->saveRun({run.at, run.probability});
    }
    rememberRun(run);
    return run;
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

double DeteriorationForecast::alertThreshold() const
{
    return m_predictor ? m_predictor->contract().alertThreshold : 1.0;
}

bool DeteriorationForecast::isAlert(double probability) const
{
    return probability >= alertThreshold();
}

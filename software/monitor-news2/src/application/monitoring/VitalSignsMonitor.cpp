#include "application/monitoring/VitalSignsMonitor.h"

namespace
{

constexpr int TrendWindowReadings = 15;

}

VitalSignsMonitor::VitalSignsMonitor()
    : m_heartRateTrend(3.0, TrendWindowReadings)
    , m_oxygenSaturationTrend(1.0, TrendWindowReadings)
    , m_respiratoryRateTrend(1.0, TrendWindowReadings)
{
}

void VitalSignsMonitor::recordPulseOximetry(
    int heartRate,
    int oxygenSaturation,
    int respiratoryRate,
    qint64 now
)
{
    m_hasEverHadContact = true;
    m_lastOptical = OpticalReading{heartRate, oxygenSaturation, respiratoryRate, now};
    // 0 = o sensor real ainda não fechou a medida (a FR leva ~40 s): fica fora da tendência
    if(heartRate > 0)
    {
        m_heartRateTrend.addReading(heartRate, now);
    }
    if(oxygenSaturation > 0)
    {
        m_oxygenSaturationTrend.addReading(oxygenSaturation, now);
    }
    if(respiratoryRate > 0)
    {
        m_respiratoryRateTrend.addReading(respiratoryRate, now);
    }
}

void VitalSignsMonitor::recordTemperature(double celsius)
{
    m_temperature = celsius;
}

VitalSignsMonitor::ContactChange VitalSignsMonitor::recordFingerContact(
    bool hasFingerContact,
    qint64 now
)
{
    if(hasFingerContact == m_hasFingerContact)
    {
        return ContactChange::Unchanged;
    }
    m_hasFingerContact = hasFingerContact;
    if(hasFingerContact)
    {
        m_lastOptical.reset();
    }
    // Ao ligar sem dedo o monitor só aguarda; "sem contato" é alarme técnico apenas quando
    // havia leitura e o dedo saiu.
    if(!m_hasEverHadContact)
    {
        m_hasEverHadContact = hasFingerContact;
        return ContactChange::Initial;
    }
    if(hasFingerContact)
    {
        return ContactChange::Reconnected;
    }
    m_contactLostAt = now;
    return ContactChange::Lost;
}

void VitalSignsMonitor::fillNews2Inputs(News2::Inputs& inputs) const
{
    if(hasOpticalReading())
    {
        const auto measured = [](int value) {
            return value > 0 ? std::optional<int>(value) : std::nullopt;
        };
        inputs.heartRate = measured(m_lastOptical->heartRate);
        inputs.oxygenSaturation = measured(m_lastOptical->oxygenSaturation);
        inputs.respiratoryRate = measured(m_lastOptical->respiratoryRate);
    }
    inputs.temperature = m_temperature;
}

VitalSample VitalSignsMonitor::sample(qint64 now) const
{
    VitalSample sample;
    sample.takenAt = now;
    sample.hasFingerContact = hasOpticalReading();
    // sem temperatura (DS18B20 ausente) a amostra vale pelos sinais ópticos; 0 = sem leitura
    sample.vitals.temperature = m_temperature.value_or(0.0);
    if(m_lastOptical)
    {
        sample.vitals.heartRate = m_lastOptical->heartRate;
        sample.vitals.oxygenSaturation = m_lastOptical->oxygenSaturation;
        sample.vitals.respiratoryRate = m_lastOptical->respiratoryRate;
    }
    return sample;
}

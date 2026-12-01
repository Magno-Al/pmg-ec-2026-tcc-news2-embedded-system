#include "domain/prediction/PredictionFeatureBuilder.h"

namespace
{

// NEWS2 com as regras do treino (machine_learning/preProcessingData), não as da tabela do
// app: o modelo aprendeu com estes valores na feature "news2". A temperatura difere da tabela
// do Royal College of Physicians (≤ 35,0 °C vale 1 aqui e 3 lá; 35,1–36,0 °C vale 0 aqui e 1
// lá) e ainda será revista no treino.
int trainingNews2(const std::array<double, ModelVitalCount>& reading)
{
    const double respiratoryRate = reading[size_t(ModelVital::RespiratoryRate)];
    const double oxygenSaturation = reading[size_t(ModelVital::OxygenSaturation)];
    const double systolicPressure = reading[size_t(ModelVital::SystolicPressure)];
    const double heartRate = reading[size_t(ModelVital::HeartRate)];
    const double temperature = reading[size_t(ModelVital::Temperature)];
    const double inspiredOxygen = reading[size_t(ModelVital::InspiredOxygenFraction)];

    const int respiratoryScore = respiratoryRate <= 8 ? 3
        : respiratoryRate <= 11 ? 1
        : respiratoryRate <= 20 ? 0
        : respiratoryRate <= 24 ? 2
                                : 3;
    const int saturationScore = oxygenSaturation <= 91 ? 3
        : oxygenSaturation <= 93 ? 2
        : oxygenSaturation <= 95 ? 1
                                 : 0;
    const int pressureScore = systolicPressure <= 90 ? 3
        : systolicPressure <= 100 ? 2
        : systolicPressure <= 110 ? 1
        : systolicPressure <= 219 ? 0
                                  : 3;
    const int heartRateScore = heartRate <= 40 ? 3
        : heartRate <= 50 ? 1
        : heartRate <= 90 ? 0
        : heartRate <= 110 ? 1
        : heartRate <= 130 ? 2
                           : 3;
    const int temperatureScore = temperature <= 35.0 ? 1
        : temperature <= 38.0 ? 0
        : temperature <= 39.0 ? 1
                              : 2;
    const int oxygenScore = inspiredOxygen > 0.21 ? 2 : 0;
    return respiratoryScore + saturationScore + pressureScore + heartRateScore + temperatureScore
        + oxygenScore;
}

}

PredictionFeatureBuilder::PredictionFeatureBuilder(const ModelContract& contract)
    : m_contract(contract)
{
}

std::array<std::optional<double>, ModelVitalCount> PredictionFeatureBuilder::fill(
    const HourlyVitals& hour
)
{
    std::array<std::optional<double>, ModelVitalCount> filled{};
    for(ModelVital vital : AllModelVitals)
    {
        const size_t index = size_t(vital);
        std::optional<double> value = hour[vital];
        if(value)
        {
            const auto [lowest, highest] = m_contract.plausibleRanges[index];
            if(*value < lowest || *value > highest)
            {
                value.reset();
            }
        }
        if(vital == ModelVital::InspiredOxygenFraction)
        {
            if(value)
            {
                m_hoursSinceOxygenRecord = 0;
            }
            else
            {
                ++m_hoursSinceOxygenRecord;
                if(m_hoursSinceOxygenRecord > m_contract.inspiredOxygenFillLimitHours)
                {
                    m_lastKnown[index].reset();
                }
                value = m_lastKnown[index].value_or(m_contract.roomAirInspiredOxygenFraction);
            }
        }
        else if(!value)
        {
            value = m_lastKnown[index];
        }
        if(value)
        {
            m_lastKnown[index] = value;
        }
        filled[index] = value;
    }
    return filled;
}

PredictionFeatureBuilder::Result PredictionFeatureBuilder::add(const HourlyVitals& hour)
{
    const std::array<std::optional<double>, ModelVitalCount> filled = fill(hour);
    Result result;
    Reading current{};
    for(ModelVital vital : AllModelVitals)
    {
        const std::optional<double>& value = filled[size_t(vital)];
        if(!value)
        {
            result.missing.push_back(vital);
            continue;
        }
        current[size_t(vital)] = *value;
    }
    // como no treino, uma hora incompleta é descartada e não vira o t-1 da seguinte
    if(!result.missing.empty())
    {
        return result;
    }
    const std::optional<Reading> previous = m_previous;
    m_previous = current;
    if(previous)
    {
        result.features = features(current, *previous);
    }
    return result;
}

PredictionFeatures PredictionFeatureBuilder::features(
    const Reading& current,
    const Reading& previous
) const
{
    PredictionFeatures features{};
    int column = 0;
    for(ModelVital vital : AllModelVitals)
    {
        features[column++] = float(current[size_t(vital)]);
    }
    for(ModelVital vital : AllModelVitals)
    {
        const double now = current[size_t(vital)];
        const double before = previous[size_t(vital)];
        features[column++] = float(before);
        features[column++] = float(now - before);
    }
    const int news2Now = trainingNews2(current);
    const int news2Before = trainingNews2(previous);
    features[column++] = float(news2Now);
    features[column++] = float(news2Before);
    features[column++] = float(news2Now - news2Before);
    return features;
}

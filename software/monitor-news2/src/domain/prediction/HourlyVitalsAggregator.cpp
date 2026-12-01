#include "domain/prediction/HourlyVitalsAggregator.h"

#include "domain/ppg/Statistics.h"

void HourlyVitalsAggregator::add(ModelVital vital, double value)
{
    m_readings[size_t(vital)].push_back(value);
}

HourlyVitals HourlyVitalsAggregator::close(qint64 hourStart)
{
    HourlyVitals hour;
    hour.hourStart = hourStart;
    for(ModelVital vital : AllModelVitals)
    {
        std::vector<double>& readings = m_readings[size_t(vital)];
        if(!readings.empty())
        {
            hour[vital] = Statistics::median(readings);
        }
        readings.clear();
    }
    return hour;
}

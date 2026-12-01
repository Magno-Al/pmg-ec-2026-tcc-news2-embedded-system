#include "domain/ppg/HeartRateEstimator.h"

#include "domain/ppg/Statistics.h"

#include <cmath>

namespace
{

constexpr size_t IntervalHistory = 8;
constexpr size_t MinimumIntervalsForRate = 3;
constexpr double IntervalTolerance = 0.25;

}

void HeartRateEstimator::addInterval(double intervalSeconds)
{
    m_intervals.push_back(intervalSeconds);
    if(m_intervals.size() > IntervalHistory)
    {
        m_intervals.pop_front();
    }
}

std::optional<double> HeartRateEstimator::typicalIntervalSeconds() const
{
    if(m_intervals.size() < MinimumIntervalsForRate)
    {
        return std::nullopt;
    }
    return Statistics::median({m_intervals.begin(), m_intervals.end()});
}

std::optional<int> HeartRateEstimator::heartRate() const
{
    const std::optional<double> typicalInterval = typicalIntervalSeconds();
    if(!typicalInterval)
    {
        return std::nullopt;
    }
    double sum = 0.0;
    int count = 0;
    for(double interval : m_intervals)
    {
        if(std::fabs(interval - *typicalInterval) <= IntervalTolerance * *typicalInterval)
        {
            sum += interval;
            ++count;
        }
    }
    if(count < 2)
    {
        return std::nullopt;
    }
    return int(std::lround(60.0 / (sum / count)));
}

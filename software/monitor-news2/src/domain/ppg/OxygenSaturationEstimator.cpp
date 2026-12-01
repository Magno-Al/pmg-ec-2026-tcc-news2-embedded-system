#include "domain/ppg/OxygenSaturationEstimator.h"

#include "domain/ppg/Statistics.h"

#include <algorithm>
#include <cmath>

namespace
{

constexpr size_t RatioHistory = 8;
constexpr size_t MinimumRatiosForSaturation = 4;
constexpr double MinimumRatio = 0.2;
constexpr double MaximumRatio = 2.0;

}

void OxygenSaturationEstimator::addBeat(
    double infraredAmplitude,
    double redAmplitude,
    double infraredDc,
    double redDc
)
{
    if(infraredAmplitude <= 0.0 || redAmplitude <= 0.0 || infraredDc <= 0.0 || redDc <= 0.0)
    {
        return;
    }
    const double ratio = (redAmplitude / redDc) / (infraredAmplitude / infraredDc);
    if(ratio < MinimumRatio || ratio > MaximumRatio)
    {
        return;
    }
    m_ratios.push_back(ratio);
    if(m_ratios.size() > RatioHistory)
    {
        m_ratios.pop_front();
    }
}

std::optional<int> OxygenSaturationEstimator::oxygenSaturation() const
{
    if(m_ratios.size() < MinimumRatiosForSaturation)
    {
        return std::nullopt;
    }
    const double ratio = Statistics::median({m_ratios.begin(), m_ratios.end()});
    const double saturation = -45.060 * ratio * ratio + 30.354 * ratio + 94.845;
    return int(std::lround(std::clamp(saturation, 70.0, 100.0)));
}

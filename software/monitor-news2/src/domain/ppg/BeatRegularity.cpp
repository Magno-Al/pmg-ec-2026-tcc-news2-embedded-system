#include "domain/ppg/BeatRegularity.h"

#include "domain/ppg/Statistics.h"

#include <cmath>

namespace
{

constexpr double RegularIntervalTolerance = 0.3;
constexpr size_t AmplitudeHistory = 8;
constexpr size_t MinimumAmplitudesForCheck = 3;
constexpr double AmplitudeOutlierFactor = 2.0;

}

bool BeatRegularity::isRegular(
    double intervalSeconds,
    std::optional<double> typicalIntervalSeconds,
    double relativeAmplitude
)
{
    const double typicalInterval = typicalIntervalSeconds.value_or(intervalSeconds);
    const bool hasRegularInterval = std::fabs(intervalSeconds - typicalInterval)
        <= RegularIntervalTolerance * typicalInterval;

    bool hasRegularAmplitude = true;
    if(m_amplitudes.size() >= MinimumAmplitudesForCheck)
    {
        const double typicalAmplitude =
            Statistics::median({m_amplitudes.begin(), m_amplitudes.end()});
        hasRegularAmplitude = relativeAmplitude <= AmplitudeOutlierFactor * typicalAmplitude
            && relativeAmplitude >= typicalAmplitude / AmplitudeOutlierFactor;
    }
    m_amplitudes.push_back(relativeAmplitude);
    if(m_amplitudes.size() > AmplitudeHistory)
    {
        m_amplitudes.pop_front();
    }
    return hasRegularInterval && hasRegularAmplitude;
}

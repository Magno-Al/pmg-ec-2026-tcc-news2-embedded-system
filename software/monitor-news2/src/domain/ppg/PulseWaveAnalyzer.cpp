#include "domain/ppg/PulseWaveAnalyzer.h"

#include <algorithm>
#include <cmath>

namespace
{

// O dedo assentando no sensor gera um transitório que inflaria o limiar de picos: a amplitude
// só é aprendida depois de 3 s de contato.
constexpr int64_t WarmupSamples = 75;
constexpr int PeakHalfWindow = 6;
constexpr double AmplitudeDecayPerSample = 0.995;
constexpr double PeakThresholdFraction = 0.5;
constexpr double MinimumBeatIntervalSeconds = 0.3;
constexpr double MaximumBeatIntervalSeconds = 2.0;
constexpr size_t RecentFilteredCapacity = 80;
constexpr double DcSmoothing = 0.02;

}

PulseWaveAnalyzer::PulseWaveAnalyzer()
    : m_infraredHighPass(Biquad::highPass(0.5, Ppg::SampleRateHz))
    , m_infraredLowPass(Biquad::lowPass(4.0, Ppg::SampleRateHz))
    , m_redHighPass(Biquad::highPass(0.5, Ppg::SampleRateHz))
    , m_redLowPass(Biquad::lowPass(4.0, Ppg::SampleRateHz))
{
}

bool PulseWaveAnalyzer::isWarmingUp() const
{
    return m_sampleIndex <= WarmupSamples;
}

PulseWaveAnalyzer::Result PulseWaveAnalyzer::add(const PpgSample& sample)
{
    const double infrared = sample.infrared;
    const double red = sample.red;
    if(m_sampleIndex == 0)
    {
        m_infraredHighPass.settle(-infrared);
        m_redHighPass.settle(-red);
        m_infraredDc = infrared;
        m_redDc = red;
    }
    ++m_sampleIndex;
    m_infraredDc += DcSmoothing * (infrared - m_infraredDc);
    m_redDc += DcSmoothing * (red - m_redDc);

    const FilteredSample filtered{
        m_infraredLowPass.process(m_infraredHighPass.process(-infrared)),
        m_redLowPass.process(m_redHighPass.process(-red))
    };
    m_recentFiltered.push_back(filtered);
    if(m_recentFiltered.size() > RecentFilteredCapacity)
    {
        m_recentFiltered.pop_front();
    }

    Result result{filtered.infrared, std::nullopt};
    if(isWarmingUp())
    {
        return result;
    }
    m_amplitude = std::max(m_amplitude * AmplitudeDecayPerSample, std::fabs(filtered.infrared));
    result.beat = detectBeat();
    return result;
}

std::optional<PulseWaveAnalyzer::Beat> PulseWaveAnalyzer::detectBeat()
{
    const size_t windowLength = 2 * PeakHalfWindow + 1;
    const size_t size = m_recentFiltered.size();
    if(size < windowLength)
    {
        return std::nullopt;
    }
    const size_t center = size - 1 - PeakHalfWindow;
    const double candidate = m_recentFiltered[center].infrared;
    for(size_t index = size - windowLength; index < size; ++index)
    {
        if(index != center && m_recentFiltered[index].infrared >= candidate)
        {
            return std::nullopt;
        }
    }
    if(candidate < PeakThresholdFraction * m_amplitude)
    {
        return std::nullopt;
    }

    // vértice da parábola pelos vizinhos: resolução abaixo dos 40 ms de uma amostra
    const double before = m_recentFiltered[center - 1].infrared;
    const double after = m_recentFiltered[center + 1].infrared;
    const double curvature = before - 2.0 * candidate + after;
    const double offset = curvature != 0.0 ? 0.5 * (before - after) / curvature : 0.0;
    const int64_t centerIndex = m_sampleIndex - 1 - PeakHalfWindow;
    const double peakPosition = double(centerIndex) + offset;

    if(!m_lastPeakPosition)
    {
        m_lastPeakPosition = peakPosition;
        return std::nullopt;
    }
    const double intervalSeconds = (peakPosition - *m_lastPeakPosition) / Ppg::SampleRateHz;
    if(intervalSeconds < MinimumBeatIntervalSeconds)
    {
        return std::nullopt;
    }
    if(intervalSeconds > MaximumBeatIntervalSeconds)
    {
        m_lastPeakPosition = peakPosition;
        return std::nullopt;
    }

    const int64_t oldestIndex = m_sampleIndex - int64_t(size);
    const int64_t beatStart = std::max<int64_t>(
        oldestIndex, int64_t(std::ceil(*m_lastPeakPosition))
    );
    double infraredLow = candidate;
    double infraredHigh = candidate;
    double redLow = m_recentFiltered[center].red;
    double redHigh = redLow;
    for(int64_t index = beatStart; index <= centerIndex; ++index)
    {
        const FilteredSample& value = m_recentFiltered[size_t(index - oldestIndex)];
        infraredLow = std::min(infraredLow, value.infrared);
        infraredHigh = std::max(infraredHigh, value.infrared);
        redLow = std::min(redLow, value.red);
        redHigh = std::max(redHigh, value.red);
    }
    m_lastPeakPosition = peakPosition;
    return Beat{
        peakPosition,
        intervalSeconds,
        infraredHigh - infraredLow,
        redHigh - redLow,
        m_infraredDc,
        m_redDc
    };
}

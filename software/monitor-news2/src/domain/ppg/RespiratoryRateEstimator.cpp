#include "domain/ppg/RespiratoryRateEstimator.h"

#include "domain/ppg/Statistics.h"

#include <algorithm>
#include <cmath>

namespace
{

// As modulações só começam com o sinal já no platô (fim do aquecimento cardíaco, 3 s após o
// contato): o degrau de 50k contagens do dedo encostando leva ~10 s para sair do passa-alta.
// Depois disso, mais 5 s descartados e 32 s de janela.
constexpr int WarmupSamples = 25;
constexpr size_t WindowSamples = 160;
constexpr int64_t EstimateEverySamples = 25;
constexpr double BeatGridStepSeconds = 1.0 / Ppg::RespirationSampleRateHz;
constexpr double MinimumBreathHz = 0.13;
constexpr double MaximumBreathHz = 0.6;
constexpr double SpectrumStepHz = 0.005;
// o pico tem que concentrar ao menos 25% da potência da banda a ±1,5 irpm dele
constexpr double BreathPeakHalfWidthHz = 0.025;
constexpr double MinimumBreathPeakPower = 0.25;
constexpr double MinimumBeatsPerBreath = 4.0;
constexpr int64_t HoldSamples = 100;
// No registro real, a FR saltava entre picos vizinhos do espectro (8 → 23 → 12 → 34 irpm).
constexpr double SpectrumUpdateWeight = 0.4;
constexpr size_t MedianLength = 3;

}

void RespiratoryRateEstimator::Modulation::add(double value)
{
    if(!isPrimed)
    {
        highPass.settle(value);
        isPrimed = true;
    }
    const double filtered = lowPass.process(highPass.process(value));
    ++sampleCount;
    if(sampleCount > WarmupSamples)
    {
        window.push_back(filtered);
        if(window.size() > WindowSamples)
        {
            window.pop_front();
        }
    }
}

void RespiratoryRateEstimator::skipBaselineSample()
{
    ++m_sampleIndex;
}

void RespiratoryRateEstimator::addBaselineSample(
    double invertedBaseline,
    std::optional<int> heartRate
)
{
    ++m_sampleIndex;
    m_baseline.add(invertedBaseline);
    if(m_sampleIndex % EstimateEverySamples == 0)
    {
        estimate(heartRate);
    }
}

void RespiratoryRateEstimator::addRegularBeat(
    double beatSeconds,
    double relativeAmplitude,
    double intervalSeconds
)
{
    if(!m_lastRegularBeat)
    {
        m_lastRegularBeat = RegularBeat{beatSeconds, relativeAmplitude, intervalSeconds};
        m_beatGridSeconds = beatSeconds;
        return;
    }
    // Reamostra a 5 Hz por interpolação linear entre o batimento regular anterior e este:
    // a série chega com um batimento de atraso, irrelevante para uma janela de 32 s.
    const RegularBeat previous = *m_lastRegularBeat;
    const double span = beatSeconds - previous.seconds;
    while(m_beatGridSeconds <= beatSeconds)
    {
        const double fraction = span > 0.0 ? (m_beatGridSeconds - previous.seconds) / span : 1.0;
        m_amplitude.add(previous.amplitude + (relativeAmplitude - previous.amplitude) * fraction);
        m_interval.add(previous.interval + (intervalSeconds - previous.interval) * fraction);
        m_beatGridSeconds += BeatGridStepSeconds;
    }
    m_lastRegularBeat = RegularBeat{beatSeconds, relativeAmplitude, intervalSeconds};
}

std::optional<int> RespiratoryRateEstimator::respiratoryRate() const
{
    if(!m_rate)
    {
        return std::nullopt;
    }
    return int(std::lround(*m_rate));
}

void RespiratoryRateEstimator::expireHeldRate()
{
    if(m_rate && m_sampleIndex - m_rateAt > HoldSamples)
    {
        m_rate.reset();
    }
}

void RespiratoryRateEstimator::estimate(std::optional<int> heartRate)
{
    if(m_baseline.window.size() < WindowSamples)
    {
        expireHeldRate();
        return;
    }
    const std::vector<double> baselineSpectrum = normalizedSpectrum(m_baseline.window);

    // Amplitude e intervalo são amostrados uma vez por batimento: com menos de ~4 batimentos
    // por respiração o espectro deles ganha um pico falso (subharmônica). Nessa faixa vale só
    // a linha de base, amostrada sempre.
    const std::optional<double> baselineRate = breathRateFromSpectrum(baselineSpectrum);
    const bool hasFewBeatsPerBreath = baselineRate && heartRate
        && *heartRate / *baselineRate < MinimumBeatsPerBreath;
    if(hasFewBeatsPerBreath)
    {
        if(!publish(baselineSpectrum))
        {
            expireHeldRate();
        }
        return;
    }

    std::vector<double> fusedSpectrum = baselineSpectrum;
    int spectrumCount = 1;
    for(const Modulation* modulation : {&m_amplitude, &m_interval})
    {
        if(modulation->window.size() < WindowSamples)
        {
            continue;
        }
        const std::vector<double> spectrum = normalizedSpectrum(modulation->window);
        for(size_t index = 0; index < spectrum.size(); ++index)
        {
            fusedSpectrum[index] += spectrum[index];
        }
        ++spectrumCount;
    }
    if(spectrumCount >= 2)
    {
        for(double& power : fusedSpectrum)
        {
            power /= spectrumCount;
        }
        if(publish(fusedSpectrum))
        {
            return;
        }
    }
    expireHeldRate();
}

bool RespiratoryRateEstimator::publish(const std::vector<double>& spectrum)
{
    if(m_averagedSpectrum.size() != spectrum.size())
    {
        m_averagedSpectrum = spectrum;
    }
    else
    {
        for(size_t bin = 0; bin < spectrum.size(); ++bin)
        {
            double& averaged = m_averagedSpectrum[bin];
            averaged += SpectrumUpdateWeight * (spectrum[bin] - averaged);
        }
    }
    const std::optional<double> rate = breathRateFromSpectrum(m_averagedSpectrum);
    if(!rate)
    {
        return false;
    }
    m_recentRates.push_back(*rate);
    if(m_recentRates.size() > MedianLength)
    {
        m_recentRates.pop_front();
    }
    m_rate = Statistics::median({m_recentRates.begin(), m_recentRates.end()});
    m_rateAt = m_sampleIndex;
    return true;
}

std::vector<double> RespiratoryRateEstimator::normalizedSpectrum(const std::deque<double>& window)
{
    // tira a reta de mínimos quadrados (resto de deriva) e aplica Hann antes da DFT
    const size_t length = window.size();
    const double center = (length - 1) / 2.0;
    double mean = 0.0;
    for(double value : window)
    {
        mean += value;
    }
    mean /= length;
    double slopeNumerator = 0.0;
    double slopeDenominator = 0.0;
    for(size_t index = 0; index < length; ++index)
    {
        slopeNumerator += (index - center) * (window[index] - mean);
        slopeDenominator += (index - center) * (index - center);
    }
    const double slope = slopeNumerator / slopeDenominator;
    std::vector<double> prepared(length);
    for(size_t index = 0; index < length; ++index)
    {
        const double hann = 0.5 - 0.5 * std::cos(2.0 * M_PI * index / (length - 1));
        prepared[index] = (window[index] - mean - slope * (index - center)) * hann;
    }

    const int binCount =
        int(std::lround((MaximumBreathHz - MinimumBreathHz) / SpectrumStepHz)) + 1;
    std::vector<double> spectrum(binCount);
    double total = 0.0;
    for(int bin = 0; bin < binCount; ++bin)
    {
        const double omega = 2.0 * M_PI * (MinimumBreathHz + bin * SpectrumStepHz)
            / Ppg::RespirationSampleRateHz;
        double real = 0.0;
        double imaginary = 0.0;
        for(size_t index = 0; index < length; ++index)
        {
            real += prepared[index] * std::cos(omega * index);
            imaginary -= prepared[index] * std::sin(omega * index);
        }
        spectrum[bin] = real * real + imaginary * imaginary;
        total += spectrum[bin];
    }
    if(total > 0.0)
    {
        for(double& power : spectrum)
        {
            power /= total;
        }
    }
    return spectrum;
}

std::optional<double> RespiratoryRateEstimator::breathRateFromSpectrum(
    const std::vector<double>& spectrum
)
{
    const auto peak = std::max_element(spectrum.begin(), spectrum.end());
    const size_t bin = size_t(peak - spectrum.begin());
    // pico na borda é a encosta de algo fora da banda (deriva, ondas de Mayer), não respiração
    if(bin == 0 || bin + 1 >= spectrum.size())
    {
        return std::nullopt;
    }
    const int halfWidthBins = int(std::lround(BreathPeakHalfWidthHz / SpectrumStepHz));
    double peakPower = 0.0;
    for(int offset = -halfWidthBins; offset <= halfWidthBins; ++offset)
    {
        const int neighbor = int(bin) + offset;
        if(neighbor >= 0 && neighbor < int(spectrum.size()))
        {
            peakPower += spectrum[neighbor];
        }
    }
    if(peakPower < MinimumBreathPeakPower)
    {
        return std::nullopt;
    }
    const double before = spectrum[bin - 1];
    const double after = spectrum[bin + 1];
    const double curvature = before - 2.0 * *peak + after;
    const double offset = curvature != 0.0 ? 0.5 * (before - after) / curvature : 0.0;
    return 60.0 * (MinimumBreathHz + (bin + offset) * SpectrumStepHz);
}

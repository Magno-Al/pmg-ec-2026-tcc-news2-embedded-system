#pragma once

#include "domain/ppg/Biquad.h"
#include "domain/ppg/PpgSample.h"

#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

// FR pelas três modulações respiratórias do PPG (Karlen et al., 2013): linha de base (RIIV),
// amplitude do pulso (RIAV) e intervalo entre batimentos (RIFV). As séries de amplitude e
// intervalo são interpoladas entre batimentos regulares a 5 Hz; as três são filtradas a
// 0,13–0,6 Hz (7,8–36 irpm, acima das ondas de Mayer de ~0,1 Hz). A cada 5 s, em janelas de
// 32 s, os espectros normalizados (Hann) das três são somados e a FR é o pico, publicado só se
// for um máximo local fora da borda da banda e concentrar a potência. O espectro novo entra com
// peso 0,4 na média dos anteriores e a saída é a mediana das 3 últimas estimativas.
class RespiratoryRateEstimator
{
public:
    // uma amostra de 5 Hz durante o aquecimento do contato: só conta o tempo
    void skipBaselineSample();
    // uma amostra de 5 Hz da linha de base já invertida; heartRate decide se há batimentos
    // suficientes por respiração para usar amplitude e intervalo
    void addBaselineSample(double invertedBaseline, std::optional<int> heartRate);
    void addRegularBeat(double beatSeconds, double relativeAmplitude, double intervalSeconds);

    std::optional<int> respiratoryRate() const;

private:
    struct Modulation
    {
        Biquad highPass = Biquad::highPass(0.13, Ppg::RespirationSampleRateHz);
        Biquad lowPass = Biquad::lowPass(0.6, Ppg::RespirationSampleRateHz);
        bool isPrimed = false;
        int sampleCount = 0;
        std::deque<double> window;

        void add(double value);
    };

    struct RegularBeat
    {
        double seconds = 0.0;
        double amplitude = 0.0;
        double interval = 0.0;
    };

    void estimate(std::optional<int> heartRate);
    bool publish(const std::vector<double>& spectrum);
    void expireHeldRate();

    static std::vector<double> normalizedSpectrum(const std::deque<double>& window);
    static std::optional<double> breathRateFromSpectrum(const std::vector<double>& spectrum);

    Modulation m_baseline;
    Modulation m_amplitude;
    Modulation m_interval;
    std::optional<RegularBeat> m_lastRegularBeat;
    double m_beatGridSeconds = 0.0;
    int64_t m_sampleIndex = 0;
    std::vector<double> m_averagedSpectrum;
    std::deque<double> m_recentRates;
    std::optional<double> m_rate;
    int64_t m_rateAt = 0;
};

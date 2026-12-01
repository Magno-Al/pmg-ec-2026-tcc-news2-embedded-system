#pragma once

#include "domain/ppg/Biquad.h"
#include "domain/ppg/PpgSample.h"

#include <cstdint>
#include <deque>
#include <optional>

// Onda de pulso de um contato do dedo, a 25 Hz: passa-banda 0,5–4 Hz no vermelho e no IR
// invertidos (o sangue da sístole absorve mais luz), nível DC por média exponencial e detecção
// de batimentos no IR. Um pico só conta se for o máximo numa janela de ±0,24 s e passar de
// metade da amplitude recente; a posição é refinada pela parábola dos vizinhos.
class PulseWaveAnalyzer
{
public:
    struct Beat
    {
        // posição do pico, em amostras desde o início do contato (com fração)
        double peakPosition = 0.0;
        double intervalSeconds = 0.0;
        // pico a pico do batimento no passa-banda (AC) e nível médio (DC) de cada canal
        double infraredAmplitude = 0.0;
        double redAmplitude = 0.0;
        double infraredDc = 0.0;
        double redDc = 0.0;
    };

    struct Result
    {
        double filteredInfrared = 0.0;
        std::optional<Beat> beat;
    };

    PulseWaveAnalyzer();

    Result add(const PpgSample& sample);

    // nos primeiros 3 s de contato o dedo ainda assenta e nenhum batimento é procurado
    bool isWarmingUp() const;

private:
    struct FilteredSample
    {
        double infrared = 0.0;
        double red = 0.0;
    };

    std::optional<Beat> detectBeat();

    int64_t m_sampleIndex = 0;
    Biquad m_infraredHighPass;
    Biquad m_infraredLowPass;
    Biquad m_redHighPass;
    Biquad m_redLowPass;
    double m_infraredDc = 0.0;
    double m_redDc = 0.0;
    std::deque<FilteredSample> m_recentFiltered;
    double m_amplitude = 0.0;
    std::optional<double> m_lastPeakPosition;
};

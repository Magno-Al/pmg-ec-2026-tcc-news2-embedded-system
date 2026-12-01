#pragma once

#include "application/monitoring/PlethysmographyDisplay.h"
#include "application/monitoring/RespirationDisplay.h"
#include "domain/ppg/BeatRegularity.h"
#include "domain/ppg/FingerContactDetector.h"
#include "domain/ppg/HeartRateEstimator.h"
#include "domain/ppg/OxygenSaturationEstimator.h"
#include "domain/ppg/PpgSample.h"
#include "domain/ppg/PulseWaveAnalyzer.h"
#include "domain/ppg/RespiratoryRateEstimator.h"

#include <optional>
#include <vector>

// Liga as peças do domínio do PPG às amostras de 25 Hz de um contato do dedo: o contato decide
// se há medida; cada amostra passa pela onda de pulso, que entrega os batimentos; os batimentos
// alimentam FC, SpO₂ e as séries respiratórias; a linha de base do IR, a 5 Hz, alimenta a FR.
// Também gera as duas curvas da tela. Tudo recomeça quando o dedo encosta ou sai.
class PpgProcessor
{
public:
    static constexpr double SampleRateHz = Ppg::SampleRateHz;
    static constexpr double RespirationSampleRateHz = Ppg::RespirationSampleRateHz;

    struct Output
    {
        bool hasFingerContactChanged = false;
        // valores já normalizados (0..1) para desenhar; vazios quando não há amostra nova
        std::optional<double> plethysmographyDisplay;
        // a curva respiratória sai a 5 Hz: no máximo um valor a cada 5 amostras
        std::vector<double> respirationDisplay;
    };

    Output addSample(const PpgSample& sample);

    bool hasFingerContact() const { return m_fingerContact.hasContact(); }
    std::optional<int> heartRate() const { return m_measurements.heartRate.heartRate(); }
    std::optional<int> oxygenSaturation() const;
    std::optional<int> respiratoryRate() const;

private:
    // medidas de um contato do dedo, refeitas do zero a cada troca de contato
    struct Measurements
    {
        PulseWaveAnalyzer pulseWave;
        HeartRateEstimator heartRate;
        BeatRegularity beatRegularity;
        OxygenSaturationEstimator oxygenSaturation;
        RespiratoryRateEstimator respiratoryRate;
        PlethysmographyDisplay plethysmographyDisplay;
        RespirationDisplay respirationDisplay;
        double baselineSum = 0.0;
        int baselineCount = 0;
    };

    void onBeat(const PulseWaveAnalyzer::Beat& beat);
    void processBaseline(Output& output);

    FingerContactDetector m_fingerContact;
    Measurements m_measurements;
};

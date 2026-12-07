#pragma once

#include <deque>
#include <optional>

// SpO₂ pela razão das razões, R = (AC/DC do vermelho) / (AC/DC do IR), de cada batimento
// regular: mediana dos últimos 8 R, convertida pela curva empírica do design de referência da
// Maxim (RD117), SpO₂ = −45,060·R² + 30,354·R + 94,845. Não é calibrada clinicamente.
class OxygenSaturationEstimator
{
public:
    void addBeat(double infraredAmplitude, double redAmplitude, double infraredDc, double redDc);

    // vazio enquanto há menos de 4 batimentos com R plausível (0,2 a 2)
    std::optional<int> oxygenSaturation() const;

private:
    std::deque<double> m_ratios;
};

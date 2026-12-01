#pragma once

#include "domain/ppg/Biquad.h"

#include <cstdint>

// Curva de respiração da tela, a 5 Hz: a linha de base do IR num passa-banda de 4ª ordem
// 0,1–0,5 Hz (duas seções de 2ª ordem de cada lado), escalada por envelope de pico (controle
// automático de ganho) em vez de mín./máx. de uma janela, que saltava a cada valor extremo. O
// envelope sobe em ~1,5 s quando a onda cresce e decai em ~10 s, com 40% de folga: subida
// instantânea achatava o topo de cada onda que crescia; mais lenta, a curva cortava no limite.
// Só começa após 10 s, fora do transitório do dedo.
class RespirationDisplay
{
public:
    RespirationDisplay();

    double value(double invertedBaseline);

private:
    Biquad m_highPass[2];
    Biquad m_lowPass[2];
    bool m_isPrimed = false;
    double m_envelope = 0.0;
    int64_t m_sampleCount = 0;
};

#pragma once

#include <deque>
#include <optional>

// Decide se um batimento é regular. Um batimento perdido vira um intervalo dobrado; o primeiro
// pulso do contato, uma amplitude de 3×. Nas séries respiratórias isso é um degrau que domina o
// espectro, então só batimentos regulares entram nelas e na SpO₂: intervalo a até ±30% do
// típico e amplitude relativa (AC/DC) entre metade e o dobro da mediana recente.
class BeatRegularity
{
public:
    // typicalIntervalSeconds vazio: ainda sem histórico, o intervalo vale por si
    bool isRegular(
        double intervalSeconds,
        std::optional<double> typicalIntervalSeconds,
        double relativeAmplitude
    );

private:
    std::deque<double> m_amplitudes;
};

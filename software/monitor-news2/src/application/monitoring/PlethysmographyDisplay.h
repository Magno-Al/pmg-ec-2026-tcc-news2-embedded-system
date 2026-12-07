#pragma once

#include <deque>

// Curva de pletismografia da tela: o IR filtrado normalizado (0,1–0,9) pelo mínimo e máximo
// dos últimos 2 s, para a onda ocupar a altura da linha qualquer que seja a perfusão.
class PlethysmographyDisplay
{
public:
    double value(double filteredInfrared);

private:
    std::deque<double> m_recent;
};

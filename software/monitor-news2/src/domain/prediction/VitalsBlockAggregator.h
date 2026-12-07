#pragma once

#include "domain/prediction/HourlyVitals.h"

#include <array>
#include <vector>

// Junta as leituras de um bloco de 5 min e fecha o bloco com a mediana de cada sinal vital.
class VitalsBlockAggregator
{
public:
    void add(ModelVital vital, double value);

    // mediana de cada sinal vital desde o fechamento anterior; recomeça vazio
    VitalsBlock close(qint64 blockStart);

private:
    std::array<std::vector<double>, ModelVitalCount> m_readings;
};

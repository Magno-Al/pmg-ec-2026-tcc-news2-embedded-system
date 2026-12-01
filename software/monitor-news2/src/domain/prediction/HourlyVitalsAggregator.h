#pragma once

#include "domain/prediction/HourlyVitals.h"

#include <array>
#include <vector>

// Junta as leituras de uma hora e fecha a hora com a mediana de cada sinal vital, como o
// pré-processamento do treino fez com os registros da PhysioNet.
class HourlyVitalsAggregator
{
public:
    void add(ModelVital vital, double value);

    // mediana de cada sinal vital desde o fechamento anterior; recomeça vazio
    HourlyVitals close(qint64 hourStart);

private:
    std::array<std::vector<double>, ModelVitalCount> m_readings;
};

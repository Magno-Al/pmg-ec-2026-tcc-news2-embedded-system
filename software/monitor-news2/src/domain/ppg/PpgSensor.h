#pragma once

#include "domain/ppg/PpgSample.h"

#include <QString>

#include <cstdint>
#include <vector>

// Fronteira com o oxímetro de pulso: entrega as amostras na taxa própria do sensor
// (sampleRateHz), na ordem em que foram medidas. Implementada pelo MAX30102 (infra) e por
// sensores falsos nos testes.
class PpgSensor
{
public:
    virtual ~PpgSensor() = default;

    // nome para o log, ex. "MAX30102"
    virtual QString name() const = 0;
    virtual int sampleRateHz() const = 0;

    virtual bool open() = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;
    virtual QString errorString() const = 0;

    // acrescenta ao vetor as amostras medidas desde a leitura anterior; false em falha de
    // comunicação (as amostras lidas antes da falha ficam no vetor)
    virtual bool readAvailableSamples(std::vector<PpgSample>& samples) = 0;
    // amostras que o sensor descartou por não terem sido lidas a tempo, desde a criação
    virtual uint64_t lostSampleCount() const = 0;
};

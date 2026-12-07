#pragma once

#include <cstdint>

// Uma leitura do oxímetro: contagens do LED vermelho e do infravermelho.
struct PpgSample
{
    uint32_t red = 0;
    uint32_t infrared = 0;
};

namespace Ppg
{

// taxa das amostras de que saem contato, SpO₂, FR e as curvas (média de 4 das 100 do sensor)
constexpr double SampleRateHz = 25.0;
// taxa das séries respiratórias (linha de base, amplitude e intervalo entre batimentos)
constexpr double RespirationSampleRateHz = 5.0;

}

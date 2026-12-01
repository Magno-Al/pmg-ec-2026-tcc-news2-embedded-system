#pragma once

#include "domain/prediction/HourlyVitals.h"

#include <vector>

// Janelas de 1 h que terminam num instante qualquer do plantão, montadas com os blocos de 5 min.
// O modelo foi treinado com uma linha por hora (t e t-1); recortar as horas a partir do instante
// da execução, e não do início do plantão, permite uma predição nova a cada bloco fechado.
namespace SlidingHours
{

constexpr qint64 HourMilliseconds = 3'600'000;

// Horas completas dentro do plantão que terminam em end, da mais antiga para a mais recente
// (a última é [end - 1 h, end)). Cada sinal vital da hora é a mediana das medianas dos blocos
// que começam nela; uma hora sem bloco medido fica vazia. Na hora mais antiga, o sinal vital
// sem medida recebe o último valor medido antes dela (a PA digitada no começo do plantão, por
// exemplo), como o forward-fill do treino faria se visse esse trecho.
std::vector<HourlyVitals> endingAt(
    const std::vector<VitalsBlock>& blocks,
    qint64 shiftStartedAt,
    qint64 end
);

}

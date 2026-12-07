#pragma once

#include "domain/alarm/AlarmIndicator.h"
#include "domain/news2/News2Score.h"

// Fadiga de alarme: o som só pausa por tempo limitado, nunca de forma permanente
// (prioridades no padrão IEC 60601-1-8).
namespace AlarmPolicy
{

qint64 muteDurationMilliseconds(News2::ResponseLevel level);

bool shouldCancelMute(News2::ResponseLevel previousLevel, News2::ResponseLevel currentLevel);

struct Indication
{
    LedPattern led = LedPattern::SteadyGreen;
    BuzzerPattern buzzer = BuzzerPattern::Silent;

    bool operator==(const Indication& other) const
    {
        return led == other.led && buzzer == other.buzzer;
    }
};

// LED e buzzer do estado atual: o alarme clínico (vermelho na emergência, laranja nos demais)
// tem prioridade sobre o técnico (sensor sem contato, branco); silenciado, o LED fica fixo e o
// buzzer quieto; no modo noturno, sem alarme, o LED apaga.
Indication indication(
    News2::ResponseLevel level,
    bool isMuted,
    bool isTechnicalAlarmActive,
    bool isNightMode
);

}

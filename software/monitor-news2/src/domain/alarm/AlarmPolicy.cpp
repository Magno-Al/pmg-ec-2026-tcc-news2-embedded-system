#include "domain/alarm/AlarmPolicy.h"

namespace AlarmPolicy
{

qint64 muteDurationMilliseconds(News2::ResponseLevel level)
{
    return level == News2::ResponseLevel::Emergency ? 60'000 : 120'000;
}

bool shouldCancelMute(News2::ResponseLevel previousLevel, News2::ResponseLevel currentLevel)
{
    return static_cast<int>(currentLevel) > static_cast<int>(previousLevel);
}

Indication indication(
    News2::ResponseLevel level,
    bool isMuted,
    bool isTechnicalAlarmActive,
    bool isNightMode
)
{
    if(level != News2::ResponseLevel::None)
    {
        const bool isEmergency = level == News2::ResponseLevel::Emergency;
        if(isMuted)
        {
            return {isEmergency ? LedPattern::SteadyRed : LedPattern::SteadyOrange,
                    BuzzerPattern::Silent};
        }
        return {isEmergency ? LedPattern::BlinkingRed : LedPattern::BlinkingOrange,
                isEmergency ? BuzzerPattern::HighPriority : BuzzerPattern::MediumPriority};
    }
    if(isTechnicalAlarmActive)
    {
        return {LedPattern::SteadyWhite,
                isMuted ? BuzzerPattern::Silent : BuzzerPattern::LowPriority};
    }
    return {isNightMode ? LedPattern::Off : LedPattern::SteadyGreen, BuzzerPattern::Silent};
}

}

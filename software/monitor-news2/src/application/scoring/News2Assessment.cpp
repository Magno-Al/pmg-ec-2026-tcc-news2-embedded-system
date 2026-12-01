#include "application/scoring/News2Assessment.h"

#include "domain/alarm/AlarmPolicy.h"

using News2::ResponseLevel;

News2Assessment::Outcome News2Assessment::assess(const News2::Inputs& inputs, qint64 now)
{
    const News2::Snapshot previous = m_snapshot;
    const News2::Snapshot snapshot = News2::evaluate(inputs, now);
    const ResponseLevel currentLevel = News2::responseLevel(snapshot);
    m_snapshot = snapshot;

    Outcome outcome;
    const bool isScoreChange = previous.takenAt != 0
        && previous.isComplete
        && snapshot.isComplete
        && previous.total != snapshot.total;
    if(isScoreChange)
    {
        outcome.scoreChange = std::make_pair(previous.total, snapshot.total);
    }
    if(AlarmPolicy::shouldCancelMute(m_previousLevel, currentLevel))
    {
        m_muteUntil = 0;
        outcome.raisedLevel = currentLevel;
    }
    if(currentLevel == ResponseLevel::None && m_previousLevel != ResponseLevel::None)
    {
        outcome.isAlarmCleared = true;
    }
    m_previousLevel = currentLevel;
    return outcome;
}

News2Assessment::MuteChange News2Assessment::toggleMute(qint64 now)
{
    if(level() != ResponseLevel::None)
    {
        return MuteChange::Refused;
    }
    if(isMuted(now))
    {
        m_muteUntil = 0;
        return MuteChange::Unmuted;
    }
    m_muteUntil = now + AlarmPolicy::muteDurationMilliseconds(level());
    return MuteChange::Muted;
}

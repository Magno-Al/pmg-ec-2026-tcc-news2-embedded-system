#include "application/shift/ShiftRecord.h"

#include <algorithm>

ShiftRecord::ShiftRecord(PatientSession session)
    : m_session(std::move(session))
{
}

void ShiftRecord::resume(qint64 startedAt)
{
    clearRecords();
    m_session.shiftStartedAt = startedAt;
}

void ShiftRecord::start(qint64 now)
{
    clearRecords();
    m_session.shiftStartedAt = now;
}

void ShiftRecord::finish()
{
    clearRecords();
    m_session.shiftStartedAt.reset();
}

void ShiftRecord::clearRecords()
{
    m_session.pressureHistory.clear();
    m_session.oxygen.reset();
    m_session.events.clear();
    m_session.scoreLog.clear();
    m_session.vitalHistory.clear();
}

void ShiftRecord::addEvent(qint64 at, const QString& text, EventKind kind)
{
    if(isActive())
    {
        m_session.events.append({at, text, kind});
    }
}

void ShiftRecord::logScore(const News2::Snapshot& snapshot)
{
    if(isActive())
    {
        m_session.scoreLog.append({
            snapshot.takenAt,
            snapshot.total,
            snapshot.isComplete,
            News2::monitoringIntervalMinutes(snapshot)
        });
    }
}

void ShiftRecord::recordVitalSample(const VitalSample& sample)
{
    if(isActive())
    {
        m_session.vitalHistory.append(sample);
    }
}

void ShiftRecord::recordManualEntry(int systolic, bool isOnSupplementalOxygen, qint64 at)
{
    m_session.pressureHistory.append({systolic, at});
    m_session.oxygen = OxygenRecord{isOnSupplementalOxygen, at};
}

std::optional<PressureRecord> ShiftRecord::lastPressure() const
{
    if(m_session.pressureHistory.isEmpty())
    {
        return std::nullopt;
    }
    return m_session.pressureHistory.last();
}

int ShiftRecord::lastCompleteIntervalMinutes() const
{
    const auto lastComplete = std::find_if(
        m_session.scoreLog.crbegin(), m_session.scoreLog.crend(),
        [](const ScoreLogEntry& entry) { return entry.isComplete; }
    );
    return lastComplete != m_session.scoreLog.crend() ? lastComplete->intervalMinutes : 240;
}

int ShiftRecord::highestScoreIn(qint64 slotStart, qint64 slotLength) const
{
    int highest = -1;
    for(const ScoreLogEntry& entry : m_session.scoreLog)
    {
        if(entry.at >= slotStart && entry.at < slotStart + slotLength)
        {
            highest = std::max(highest, entry.total);
        }
    }
    return highest;
}

int ShiftRecord::highestScore() const
{
    int highest = -1;
    for(const ScoreLogEntry& entry : m_session.scoreLog)
    {
        highest = std::max(highest, entry.total);
    }
    return highest;
}

int ShiftRecord::alarmCount() const
{
    return int(std::count_if(
        m_session.events.cbegin(), m_session.events.cend(),
        [](const ClinicalEvent& event) { return event.kind == EventKind::Alarm; }
    ));
}

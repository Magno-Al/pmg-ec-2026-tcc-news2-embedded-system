#pragma once

#include "domain/patient/PatientSession.h"

#include <QtGlobal>

#include <optional>

// Registros do plantão do leito: eventos, log do NEWS2, histórico de sinais vitais e registros
// manuais de PA e O₂. Fora de um plantão nada é registrado, exceto a PA/O₂ digitada, que vale
// para o escore ao vivo. Iniciar ou finalizar o plantão apaga tudo do paciente.
class ShiftRecord
{
public:
    explicit ShiftRecord(PatientSession session);

    bool isActive() const { return m_session.shiftStartedAt.has_value(); }
    std::optional<qint64> startedAt() const { return m_session.shiftStartedAt; }
    // retoma um plantão gravado (equipamento reiniciado): só o início volta, os registros não
    void resume(qint64 startedAt);
    void start(qint64 now);
    void finish();

    void addEvent(qint64 at, const QString& text, EventKind kind);
    void logScore(const News2::Snapshot& snapshot);
    void recordVitalSample(const VitalSample& sample);
    void recordManualEntry(int systolic, bool isOnSupplementalOxygen, qint64 at);

    const PatientInfo& patient() const { return m_session.patient; }
    bool useOxygenScale2() const { return m_session.useOxygenScale2; }
    std::optional<PressureRecord> lastPressure() const;
    const std::optional<OxygenRecord>& oxygen() const { return m_session.oxygen; }
    const QVector<PressureRecord>& pressureHistory() const { return m_session.pressureHistory; }
    const QVector<VitalSample>& vitalHistory() const { return m_session.vitalHistory; }
    const QVector<ClinicalEvent>& events() const { return m_session.events; }

    // intervalo de aferição do último NEWS2 completo; 240 min sem nenhum
    int lastCompleteIntervalMinutes() const;
    // maior NEWS2 registrado numa janela [slotStart, slotStart + slotLength); -1 sem registro
    int highestScoreIn(qint64 slotStart, qint64 slotLength) const;
    int highestScore() const;
    int alarmCount() const;

private:
    void clearRecords();

    PatientSession m_session;
};

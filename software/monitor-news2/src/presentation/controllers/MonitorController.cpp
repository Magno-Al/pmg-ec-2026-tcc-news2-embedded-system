#include "presentation/controllers/MonitorController.h"

#include "application/formatting/TimeFormat.h"
#include "application/session/MonitoringSession.h"
#include "domain/vital-signs/VitalSignsSource.h"

#include <QDateTime>
#include <QPointF>

#include <algorithm>
#include <cmath>

using News2::Parameter;
using News2::ResponseLevel;
using TimeFormat::Hour;
using TimeFormat::Minute;

MonitorController* MonitorController::s_instance = nullptr;

namespace
{

constexpr int TickMilliseconds = 500;
constexpr qint64 WakeDuration = 30'000;
constexpr qint64 ScoreSlot = 30 * Minute;
constexpr int UnknownScore = -1;
constexpr int HandoffSlotCount = 24;

int toInt(ResponseLevel level)
{
    return static_cast<int>(level);
}

int scoreOrUnknown(const std::optional<int>& value)
{
    return value.value_or(UnknownScore);
}

QString shortLabel(Parameter parameter)
{
    switch(parameter)
    {
        case Parameter::RespiratoryRate:
            return QStringLiteral("FR");
        case Parameter::OxygenSaturation:
            return QStringLiteral("SpO₂");
        case Parameter::SupplementalOxygen:
            return QStringLiteral("O₂");
        case Parameter::SystolicPressure:
            return QStringLiteral("PA");
        case Parameter::HeartRate:
            return QStringLiteral("FC");
        case Parameter::Temperature:
            return QStringLiteral("T°");
    }
    return {};
}

QString provenanceOf(Parameter parameter)
{
    switch(parameter)
    {
        case Parameter::SupplementalOxygen:
        case Parameter::SystolicPressure:
            return QStringLiteral("recorded");
        default:
            return QStringLiteral("measured");
    }
}

QString eventKindName(EventKind kind)
{
    switch(kind)
    {
        case EventKind::Score:
            return QStringLiteral("score");
        case EventKind::Alarm:
            return QStringLiteral("alarm");
        case EventKind::Prediction:
            return QStringLiteral("prediction");
        case EventKind::Registration:
            return QStringLiteral("registration");
        case EventKind::Staff:
            return QStringLiteral("staff");
        case EventKind::Technical:
            return QStringLiteral("technical");
    }
    return {};
}

double clampedFraction(double value)
{
    return std::clamp(value, 0.0, 1.0);
}

}

MonitorController::MonitorController(
    MonitoringSession& session,
    VitalSignsSource& vitalSignsSource,
    QObject* parent
)
    : QObject{parent}
    , m_session(session)
    , m_vitalSignsSource(vitalSignsSource)
{
    m_now = QDateTime::currentMSecsSinceEpoch();

    connect(
        &m_vitalSignsSource, &VitalSignsSource::pulseOximetryMeasured,
        this, &MonitorController::onPulseOximetry
    );
    connect(
        &m_vitalSignsSource, &VitalSignsSource::temperatureMeasured,
        this, &MonitorController::onTemperature
    );
    connect(
        &m_vitalSignsSource, &VitalSignsSource::fingerContactChanged,
        this, &MonitorController::onFingerContactChanged
    );

    m_tickTimer.setInterval(TickMilliseconds);
    connect(&m_tickTimer, &QTimer::timeout, this, &MonitorController::tick);
}

void MonitorController::setInstance(MonitorController* instance)
{
    s_instance = instance;
}

MonitorController* MonitorController::create(QQmlEngine*, QJSEngine* jsEngine)
{
    Q_ASSERT(s_instance);
    Q_ASSERT(jsEngine->thread() == s_instance->thread());
    QJSEngine::setObjectOwnership(s_instance, QJSEngine::CppOwnership);
    return s_instance;
}

void MonitorController::start()
{
    m_vitalSignsSource.start();
    m_session.start(m_now);
    m_tickTimer.start();
    refreshViews();
}

QString MonitorController::clockText() const
{
    return TimeFormat::hoursMinutesSeconds(m_now);
}

void MonitorController::onPulseOximetry(int heartRate, int oxygenSaturation, int respiratoryRate)
{
    m_session.recordPulseOximetry(heartRate, oxygenSaturation, respiratoryRate, m_now);
}

void MonitorController::onTemperature(double celsius)
{
    m_session.recordTemperature(celsius);
}

void MonitorController::onFingerContactChanged(bool hasFingerContact)
{
    if(m_session.recordFingerContact(hasFingerContact, m_now))
    {
        refreshViews();
    }
}

void MonitorController::tick()
{
    m_now = QDateTime::currentMSecsSinceEpoch();
    m_isBlinkOn = !m_isBlinkOn;
    m_session.tick(m_now);
    refreshViews();
}

void MonitorController::showToast(const QString& text, qint64 durationMilliseconds)
{
    m_toastText = text;
    m_toastUntil = m_now + durationMilliseconds;
}

void MonitorController::toggleMute()
{
    if(m_session.toggleMute(m_now) != News2Assessment::MuteChange::Refused)
    {
        refreshViews();
    }
}

void MonitorController::toggleNightMode()
{
    m_isNightMode = !m_isNightMode;
    m_wakeUntil = 0;
    refreshViews();
}

void MonitorController::wake()
{
    if(m_isNightMode && m_now > m_wakeUntil)
    {
        m_wakeUntil = m_now + WakeDuration;
        refreshViews();
    }
}

void MonitorController::recordManualEntry(int systolic, bool isOnSupplementalOxygen)
{
    m_session.recordManualEntry(systolic, isOnSupplementalOxygen, m_now);
    showToast(
        QStringLiteral("PA %1 mmHg · %2 · gravado às %3")
            .arg(systolic)
            .arg(isOnSupplementalOxygen ? QStringLiteral("O₂ suplementar")
                                        : QStringLiteral("ar ambiente"),
                 TimeFormat::hoursMinutes(m_now)),
        5000
    );
    refreshViews();
}

int MonitorController::projectedTotal(int systolic, int oxygenChoice) const
{
    News2::Inputs inputs = m_session.currentInputs();
    inputs.systolicPressure = systolic;
    if(oxygenChoice >= 0)
    {
        inputs.isOnSupplementalOxygen = oxygenChoice == 1;
    }
    else if(!inputs.isOnSupplementalOxygen)
    {
        inputs.isOnSupplementalOxygen = false;
    }
    return News2::evaluate(inputs, m_now).total;
}

int MonitorController::pressureScore(int systolic) const
{
    return News2::scoreSystolicPressure(systolic);
}

void MonitorController::startShift()
{
    if(!m_session.startShift(m_now))
    {
        return;
    }
    showToast(
        QStringLiteral("Plantão iniciado às %1").arg(TimeFormat::hoursMinutes(m_now)),
        4000
    );
    refreshViews();
}

void MonitorController::finishShift()
{
    if(!m_session.finishShift(m_now))
    {
        return;
    }
    showToast(QStringLiteral("Plantão finalizado · registros apagados"), 4000);
    refreshViews();
}

int MonitorController::scoreSlotValue(qint64 slotStart) const
{
    const ShiftRecord& shift = m_session.shift();
    const qint64 slotEnd = slotStart + ScoreSlot;
    if(!shift.isActive() || slotEnd <= *shift.startedAt() || slotStart > m_now)
    {
        return UnknownScore;
    }
    const int highest = shift.highestScoreIn(slotStart, ScoreSlot);
    if(highest == UnknownScore && m_now < slotEnd)
    {
        return m_session.assessment().snapshot().total;
    }
    return highest;
}

qint64 MonitorController::firstScoreSlot(int slotCount) const
{
    const ShiftRecord& shift = m_session.shift();
    const qint64 currentSlot = (m_now / ScoreSlot) * ScoreSlot;
    if(!shift.isActive())
    {
        return currentSlot - (slotCount - 1) * ScoreSlot;
    }
    const qint64 shiftSlot = (*shift.startedAt() / ScoreSlot) * ScoreSlot;
    return std::max(shiftSlot, currentSlot - (slotCount - 1) * ScoreSlot);
}

QVariantList MonitorController::recentScoreBars(int slotCount) const
{
    const qint64 start = firstScoreSlot(slotCount);
    QVariantList bars;
    for(int index = 0; index < slotCount; ++index)
    {
        bars.append(scoreSlotValue(start + index * ScoreSlot));
    }
    return bars;
}

QVariantMap MonitorController::handoffSummary() const
{
    const ShiftRecord& shift = m_session.shift();
    const News2::Snapshot& snapshot = m_session.assessment().snapshot();
    if(!shift.isActive())
    {
        return {
            {"isActive", false},
            {"bars", QVariantList{}},
            {"ticks", QVariantList{}},
            {"events", QVariantList{}}
        };
    }

    const qint64 start = firstScoreSlot(HandoffSlotCount);
    const qint64 currentSlot = (m_now / ScoreSlot) * ScoreSlot;
    QVariantList bars;
    for(int index = 0; index < HandoffSlotCount; ++index)
    {
        const qint64 slotStart = start + index * ScoreSlot;
        bars.append(QVariantMap{
            {"value", scoreSlotValue(slotStart)},
            {"isLabelVisible", index % 2 == 1 || slotStart == currentSlot}
        });
    }

    QVariantList ticks;
    for(int index = 0; index < 7; ++index)
    {
        ticks.append(TimeFormat::hoursMinutes(start + index * 4 * ScoreSlot));
    }

    const int highest = std::max(
        snapshot.total, shift.highestScore()
    );
    const int alarmCount = shift.alarmCount();

    QVariantList events;
    const QVector<ClinicalEvent>& shiftEvents = shift.events();
    const int firstShown = std::max(0, int(shiftEvents.size()) - 8);
    for(int index = firstShown; index < shiftEvents.size(); ++index)
    {
        const ClinicalEvent& event = shiftEvents[index];
        events.append(QVariantMap{
            {"time", TimeFormat::hoursMinutes(event.at)},
            {"text", event.text},
            {"kind", eventKindName(event.kind)}
        });
    }

    const qint64 startedAt = *shift.startedAt();
    return {
        {"isActive", true},
        {"rangeText", QStringLiteral("início %1 (%2)")
             .arg(TimeFormat::hoursMinutes(startedAt), TimeFormat::duration(m_now - startedAt))},
        {"statsText", QStringLiteral("NEWS2 máx. %1 · %2 alarme(s)")
             .arg(highest).arg(alarmCount)},
        {"bars", bars},
        {"ticks", ticks},
        {"events", events}
    };
}

QVariantMap MonitorController::trends(const QString& range) const
{
    const ShiftRecord& shift = m_session.shift();
    const VitalSignsMonitor& vitals = m_session.vitals();
    if(!shift.isActive())
    {
        return {{"rows", QVariantList{}}, {"ticks", QVariantList{}}, {"rangeText", QString()}};
    }
    qint64 start = *shift.startedAt();
    if(range == QLatin1String("24"))
    {
        start = std::max(start, m_now - 24 * Hour);
    }
    else if(range == QLatin1String("12"))
    {
        start = std::max(start, m_now - 12 * Hour);
    }
    const qint64 span = std::max(Minute, m_now - start);
    const qint64 step = span > 30 * Hour ? 30 * Minute : span > 13 * Hour ? 15 * Minute
                                                                          : 10 * Minute;
    const auto timeToX = [start, span](qint64 at) { return double(at - start) / span * 1000.0; };
    const auto valueToY = [](double value, double low, double high) {
        return std::clamp(100.0 - (value - low) / (high - low) * 100.0, 0.0, 100.0);
    };

    struct RowDefinition
    {
        QString key;
        QString name;
        QString unit;
        double low;
        double high;
        double normalLow;
        double normalHigh;
    };
    const QList<RowDefinition> definitions = {
        {"hr", "FC", "bpm", 40, 140, 51, 90},
        {"spo2", "SpO₂", "%", 84, 100, shift.useOxygenScale2() ? 88.0 : 96.0, 100},
        {"rr", "FR", "irpm", 4, 36, 12, 20},
        {"temp", "Temp", "°C", 34.5, 40, 36.1, 38},
        {"pa", "PA", "mmHg", 80, 200, 111, 200}
    };

    const auto sampleValue = [](const VitalSample& sample, const QString& key) -> double {
        if(key == QLatin1String("hr"))
        {
            return sample.vitals.heartRate;
        }
        if(key == QLatin1String("spo2"))
        {
            return sample.vitals.oxygenSaturation;
        }
        if(key == QLatin1String("rr"))
        {
            return sample.vitals.respiratoryRate;
        }
        return sample.vitals.temperature;
    };
    const auto formatValue = [](const QString& key, double value) {
        return key == QLatin1String("temp") ? TimeFormat::decimal(value)
                                            : QString::number(std::lround(value));
    };

    QVariantList rows;
    for(const RowDefinition& definition : definitions)
    {
        QVariantList points;
        QList<double> values;
        const bool isPressure = definition.key == QLatin1String("pa");
        const bool isOptical = !isPressure && definition.key != QLatin1String("temp");

        if(isPressure)
        {
            for(const PressureRecord& record : shift.pressureHistory())
            {
                if(record.recordedAt < start || record.recordedAt > m_now)
                {
                    continue;
                }
                values.append(record.systolic);
                points.append(QPointF(
                    timeToX(record.recordedAt),
                    valueToY(record.systolic, definition.low, definition.high)
                ));
            }
        }
        else
        {
            qint64 nextAt = start;
            for(const VitalSample& sample : shift.vitalHistory())
            {
                if(sample.takenAt < nextAt || (isOptical && !sample.hasFingerContact))
                {
                    continue;
                }
                const double value = sampleValue(sample, definition.key);
                if(value <= 0.0)
                {
                    continue;
                }
                values.append(value);
                points.append(QPointF(
                    timeToX(sample.takenAt),
                    valueToY(value, definition.low, definition.high)
                ));
                nextAt = sample.takenAt + step;
            }
        }

        QString nowText = QStringLiteral("—");
        if(isPressure)
        {
            if(const auto record = shift.lastPressure())
            {
                nowText = QString::number(record->systolic);
            }
        }
        else if(definition.key == QLatin1String("temp") && vitals.temperature())
        {
            nowText = TimeFormat::decimal(*vitals.temperature());
            points.append(QPointF(1000.0, valueToY(*vitals.temperature(), definition.low,
                                                   definition.high)));
            values.append(*vitals.temperature());
        }
        else if(isOptical && vitals.hasOpticalReading())
        {
            const VitalSample current{
                m_now,
                {vitals.lastOptical()->heartRate, vitals.lastOptical()->oxygenSaturation,
                 vitals.lastOptical()->respiratoryRate, 0.0},
                true
            };
            const double value = sampleValue(current, definition.key);
            if(value > 0.0)
            {
                nowText = formatValue(definition.key, value);
                points.append(QPointF(1000.0, valueToY(value, definition.low, definition.high)));
                values.append(value);
            }
        }

        QString rangeText = QStringLiteral("sem dados");
        if(!values.isEmpty())
        {
            const auto [lowest, highest] = std::minmax_element(values.cbegin(), values.cend());
            rangeText = QStringLiteral("mín %1 · máx %2")
                .arg(formatValue(definition.key, *lowest), formatValue(definition.key, *highest));
            if(isPressure)
            {
                rangeText.prepend(QStringLiteral("%1 registros · ").arg(values.size()));
            }
        }

        rows.append(QVariantMap{
            {"key", definition.key},
            {"name", definition.name},
            {"unit", definition.unit},
            {"tag", isPressure ? "MANUAL" : "MEDIDO"},
            {"nowText", nowText},
            {"rangeText", rangeText},
            {"points", points},
            {"isDashed", isPressure},
            {"hasDots", isPressure},
            {"bandTop", valueToY(definition.normalHigh, definition.low, definition.high)},
            {"bandBottom", valueToY(definition.normalLow, definition.low, definition.high)},
            {"axisTop", formatValue(definition.key, definition.high)},
            {"axisBottom", formatValue(definition.key, definition.low)}
        });
    }

    const auto tickText = [span](qint64 at) {
        return span > 24 * Hour ? TimeFormat::dayMonthHoursMinutes(at)
                                : TimeFormat::hoursMinutes(at);
    };
    QVariantList ticks;
    for(int index = 0; index < 5; ++index)
    {
        ticks.append(tickText(start + span * index / 4));
    }

    return {
        {"rows", rows},
        {"ticks", ticks},
        {"rangeText", QStringLiteral("de %1 a %2 (%3)")
             .arg(tickText(start), TimeFormat::hoursMinutes(m_now), TimeFormat::duration(span))}
    };
}

void MonitorController::refreshViews()
{
    const ShiftRecord& shift = m_session.shift();
    m_patientView = {
        {"bed", shift.patient().bed},
        {"isShiftActive", shift.isActive()},
        {"shiftSince", shift.isActive()
             ? QStringLiteral("desde %1").arg(TimeFormat::hoursMinutes(*shift.startedAt()))
             : QStringLiteral("sem plantão")}
    };

    refreshVitalsView();
    refreshScoreView();
    refreshPressureView();
    refreshPredictionView();
    refreshAlarmView();
    refreshDisplayView();
    m_session.applyAlarmIndicator(m_now, m_isNightMode);

    ++m_revision;
    emit updated();
}

void MonitorController::refreshVitalsView()
{
    const ShiftRecord& shift = m_session.shift();
    const VitalSignsMonitor& vitals = m_session.vitals();
    const News2::Snapshot& snapshot = m_session.assessment().snapshot();
    const VitalSignsMonitor::OpticalReading optical =
        vitals.lastOptical().value_or(VitalSignsMonitor::OpticalReading{});

    const auto lastText = [&optical](int value) {
        if(value <= 0)
        {
            return QString();
        }
        return QStringLiteral("último %1 às %2")
            .arg(value).arg(TimeFormat::hoursMinutes(optical.at));
    };
    const auto sinceText = [](const TrendTracker& tracker) {
        return tracker.direction() == TrendTracker::Direction::Steady
            ? QString()
            : TimeFormat::hoursMinutes(tracker.since());
    };

    const std::optional<qint64> measuringUntil = vitals.measuringUntil();
    const qint64 measuringSecondsLeft = measuringUntil
        ? std::max<qint64>(0, (*measuringUntil - m_now + 999) / 1000)
        : 0;

    m_vitalsView = {
        {"hasFingerContact", vitals.hasOpticalReading()},
        {"isWaitingForFinger", vitals.isWaitingForFinger()},
        {"isMeasuring", vitals.isMeasuring()},
        {"measuringText", measuringUntil
             ? QStringLiteral("valores em %1 s").arg(measuringSecondsLeft)
             : QStringLiteral("estabilizando a leitura")},
        {"temperatureNote", vitals.hasStabilized() ? QStringLiteral("sensor axilar · ao vivo")
                                                   : QStringLiteral("sensor axilar · medindo")},
        {"heartRate", optical.heartRate},
        {"oxygenSaturation", optical.oxygenSaturation},
        {"respiratoryRate", optical.respiratoryRate},
        {"temperatureText", vitals.temperature() ? TimeFormat::decimal(*vitals.temperature())
                                                 : QStringLiteral("—")},
        {"heartRateScore", scoreOrUnknown(snapshot.subscore(Parameter::HeartRate))},
        {"oxygenSaturationScore",
         scoreOrUnknown(snapshot.subscore(Parameter::OxygenSaturation))},
        {"respiratoryRateScore", scoreOrUnknown(snapshot.subscore(Parameter::RespiratoryRate))},
        {"temperatureScore", scoreOrUnknown(snapshot.subscore(Parameter::Temperature))},
        {"heartRateTrend", int(vitals.heartRateTrend().direction())},
        {"oxygenSaturationTrend", int(vitals.oxygenSaturationTrend().direction())},
        {"respiratoryRateTrend", int(vitals.respiratoryRateTrend().direction())},
        {"heartRateTrendSince", sinceText(vitals.heartRateTrend())},
        {"oxygenSaturationTrendSince", sinceText(vitals.oxygenSaturationTrend())},
        {"respiratoryRateTrendSince", sinceText(vitals.respiratoryRateTrend())},
        {"oxygenSaturationUnit", shift.useOxygenScale2() ? QStringLiteral("% · Esc. 2")
                                                         : QStringLiteral("%")},
        {"heartRateLast", lastText(optical.heartRate)},
        {"oxygenSaturationLast", lastText(optical.oxygenSaturation)},
        {"respiratoryRateLast", lastText(optical.respiratoryRate)}
    };
}

void MonitorController::refreshScoreView()
{
    const News2Assessment& assessment = m_session.assessment();
    const News2::Snapshot& snapshot = m_session.assessment().snapshot();
    const ResponseLevel level = assessment.level();
    const int total = snapshot.total;
    const int bandIndex = total >= 7 ? 3 : total >= 5 ? 2 : total >= 1 ? 1 : 0;
    const bool isSoundOn = level != ResponseLevel::None && !assessment.isMuted(m_now);

    QStringList missing;
    for(Parameter parameter : News2::AllParameters)
    {
        if(!snapshot.subscore(parameter))
        {
            missing << shortLabel(parameter);
        }
    }

    QString scoreText = QStringLiteral("—");
    if(snapshot.isComplete)
    {
        scoreText = QString::number(total);
    }
    else if(total >= 5)
    {
        scoreText = QStringLiteral("≥%1").arg(total);
    }

    QString title;
    QString action;
    QString titleTone = QString::number(bandIndex);
    if(!snapshot.isComplete && total < 5)
    {
        title = QStringLiteral("INCOMPLETO");
        action = QStringLiteral("Faltam %1. Parcial: %2").arg(missing.join(", ")).arg(total);
        titleTone = QStringLiteral("text");
    }
    else if(level == ResponseLevel::Emergency)
    {
        title = QStringLiteral("EMERGÊNCIA · ≥ 7");
        action = QStringLiteral("Equipe de cuidado crítico · considerar UTI");
    }
    else if(level == ResponseLevel::Urgent)
    {
        title = QStringLiteral("URGENTE · 5–6");
        action = QStringLiteral("Avaliação médica urgente · aferir a cada 1 h");
    }
    else if(level == ResponseLevel::SingleParameter)
    {
        title = QStringLiteral("3 EM %1 · parâmetro único")
            .arg(shortLabel(*snapshot.parameterScoringThree));
        action = QStringLiteral("Enfermeiro informa equipe médica · aferir a cada 1 h");
        titleTone = QStringLiteral("2");
    }
    else if(total >= 1)
    {
        title = QStringLiteral("BAIXO · 1–4");
        action = QStringLiteral("Informar o enfermeiro · aferir a cada 4–6 h");
    }
    else
    {
        title = QStringLiteral("BAIXO · 0");
        action = QStringLiteral("Rotina · aferir a cada 12 h");
    }

    const qint64 secondsToNext = std::max<qint64>(
        0, (MonitoringSession::SnapshotPeriod - (m_now - snapshot.takenAt) + 999) / 1000
    );

    m_scoreView = {
        {"total", total},
        {"isComplete", snapshot.isComplete},
        {"isFilled", snapshot.isComplete || total >= 5},
        {"text", scoreText},
        {"bandIndex", bandIndex},
        {"level", toInt(level)},
        {"title", title},
        {"titleTone", titleTone},
        {"action", action},
        {"isSoundOn", isSoundOn},
        {"calculationText", QStringLiteral("às %1 · próx. %2 s")
             .arg(TimeFormat::hoursMinutesSeconds(snapshot.takenAt)).arg(secondsToNext)}
    };

    m_ribbonView.clear();
    for(Parameter parameter : News2::AllParameters)
    {
        m_ribbonView.append(QVariantMap{
            {"label", shortLabel(parameter)},
            {"score", scoreOrUnknown(snapshot.subscore(parameter))},
            {"provenance", provenanceOf(parameter)}
        });
    }
}

void MonitorController::refreshPressureView()
{
    const ShiftRecord& shift = m_session.shift();
    const News2::Snapshot& snapshot = m_session.assessment().snapshot();
    const int intervalMinutes = m_session.effectiveIntervalMinutes();
    const auto record = shift.lastPressure();

    QVariantMap view = {
        {"hasRecord", record.has_value()},
        {"valueText", QStringLiteral("—")},
        {"opacity", 1.0},
        {"isStruck", false},
        {"ageFraction", 0.0},
        {"ageTone", "orange"},
        {"ageText", QStringLiteral("sem registro · use Inserir PA")},
        {"border", "normal"},
        {"dueShort", QStringLiteral("sem registro")},
        {"dueFull", QStringLiteral("sem registro — registrar agora")},
        {"isOverdue", true},
        {"previousText", QStringLiteral("sem registro anterior")},
        {"previousValue", 0}
    };

    if(record)
    {
        const qint64 age = m_now - record->recordedAt;
        const qint64 interval = intervalMinutes * Minute;
        const double fraction = interval > 0 ? double(age) / interval : 1.0;
        const bool isOverdue = fraction >= 1.0;
        const QString tone = isOverdue ? "red" : fraction >= 0.75 ? "yellow" : "dim";

        view["valueText"] = QString::number(record->systolic);
        view["opacity"] = isOverdue ? 0.5 : 1.0 - 0.35 * std::min(1.0, fraction);
        view["isStruck"] = isOverdue;
        view["ageFraction"] = clampedFraction(fraction);
        view["ageTone"] = tone;
        view["isOverdue"] = isOverdue;
        view["border"] = isOverdue ? "overdue" : "normal";
        view["previousText"] = QStringLiteral("anterior %1 às %2")
            .arg(record->systolic).arg(TimeFormat::hoursMinutes(record->recordedAt));
        view["previousValue"] = record->systolic;

        if(interval == 0)
        {
            view["ageText"] = QStringLiteral("%1 · reaferir já").arg(TimeFormat::duration(age));
            view["dueShort"] = QStringLiteral("aferir agora");
            view["dueFull"] = QStringLiteral("registrada há %1 — reaferir agora "
                                             "(monitoramento contínuo)")
                                  .arg(TimeFormat::duration(age));
        }
        else if(isOverdue)
        {
            const QString overdueFor = TimeFormat::duration(age - interval);
            view["ageText"] = QStringLiteral("VENCIDA há %1").arg(overdueFor);
            view["dueShort"] = QStringLiteral("vencida há %1").arg(overdueFor);
            view["dueFull"] = QStringLiteral("vencida desde %1 — reaferir")
                                  .arg(TimeFormat::hoursMinutes(record->recordedAt + interval));
        }
        else
        {
            const QString intervalText = intervalMinutes >= 240
                ? QStringLiteral("4–6 h")
                : QStringLiteral("%1 h").arg(intervalMinutes / 60);
            view["ageText"] = QStringLiteral("%1 · vence %2")
                                  .arg(TimeFormat::duration(age),
                                       TimeFormat::duration(interval - age));
            view["dueShort"] = QStringLiteral("vence em %1")
                                   .arg(TimeFormat::duration(interval - age));
            view["dueFull"] = QStringLiteral("vence às %1 (intervalo %2)")
                                  .arg(TimeFormat::hoursMinutes(record->recordedAt + interval),
                                       intervalText);
        }
        if(snapshot.subscore(Parameter::SystolicPressure) == 3)
        {
            view["border"] = "critical";
        }
    }

    view["oxygenText"] = shift.oxygen()
        ? (shift.oxygen()->isOnSupplementalOxygen ? QStringLiteral("O₂ suplementar")
                                                    : QStringLiteral("Ar ambiente"))
        : QStringLiteral("O₂ não registrado");
    view["oxygenChoice"] = shift.oxygen()
        ? (shift.oxygen()->isOnSupplementalOxygen ? 1 : 0)
        : -1;
    view["score"] = scoreOrUnknown(snapshot.subscore(Parameter::SystolicPressure));
    view["oxygenScore"] = scoreOrUnknown(snapshot.subscore(Parameter::SupplementalOxygen));
    m_pressureView = view;
}

void MonitorController::refreshPredictionView()
{
    const ShiftRecord& shift = m_session.shift();
    const VitalSignsMonitor& vitals = m_session.vitals();
    const News2::Snapshot& snapshot = m_session.assessment().snapshot();
    const DeteriorationForecast& forecast = m_session.forecast();
    if(!shift.isActive())
    {
        m_predictionView = {
            {"state", "idle"},
            {"headline", QStringLiteral("SEM PLANTÃO")},
            {"isSlowBlinkOn", true},
            {"title", QStringLiteral("Predição 6 h")},
            {"nextRunText", QStringLiteral("Inicie o plantão para coletar dados")},
            {"progress", 0.0},
            {"lastResultText", QStringLiteral("Nenhuma execução ainda")},
            {"timing", QStringLiteral("sem plantão · nenhum dado coletado")}
        };
        return;
    }
    if(!forecast.isAvailable())
    {
        m_predictionView = {
            {"state", "paused"},
            {"headline", QStringLiteral("INDISPONÍVEL")},
            {"isSlowBlinkOn", true},
            {"title", QStringLiteral("Predição 6 h")},
            {"nextRunText", QStringLiteral("Predição desligada nesta compilação")},
            {"progress", 0.0},
            {"lastResultText", QStringLiteral("Sem modelo de predição")},
            {"timing", QStringLiteral("predição desligada")}
        };
        return;
    }

    const std::optional<DeteriorationForecast::Run>& lastRun = forecast.lastRun();
    const std::optional<double> probability = lastRun ? lastRun->probability : std::nullopt;
    const bool isCollecting = !probability;
    const bool isPositive = probability && lastRun->isAlert;
    const qint64 nextRunAt = forecast.nextRunAt();
    const qint64 earliestResultAt = forecast.earliestResultAt();
    const bool isBeforeFirstResult = m_now < earliestResultAt;
    // antes da primeira probabilidade a barra mede as 2 h de coleta; depois, o bloco de 5 min
    const double progress = isBeforeFirstResult
        ? double(m_now - forecast.shiftStartedAt())
              / double(earliestResultAt - forecast.shiftStartedAt())
        : double(m_now - (nextRunAt - DeteriorationForecast::BlockMilliseconds))
              / double(DeteriorationForecast::BlockMilliseconds);

    QString state;
    QString headline;
    if(isCollecting)
    {
        state = QStringLiteral("collecting");
        headline = QStringLiteral("ESTIMANDO…");
    }
    else if(!vitals.hasFingerContact())
    {
        state = QStringLiteral("paused");
        headline = QStringLiteral("PAUSADA");
    }
    else if(snapshot.total >= 5)
    {
        state = QStringLiteral("reached");
        headline = QStringLiteral("LIMIAR ATINGIDO");
    }
    else if(isPositive)
    {
        state = QStringLiteral("risk");
        headline = QStringLiteral("RISCO DE PIORA");
    }
    else
    {
        state = QStringLiteral("clear");
        headline = QStringLiteral("SEM ALERTA");
    }

    QStringList missing;
    if(lastRun)
    {
        for(ModelVital vital : lastRun->missing)
        {
            switch(vital)
            {
                case ModelVital::RespiratoryRate:
                    missing << QStringLiteral("FR");
                    break;
                case ModelVital::OxygenSaturation:
                    missing << QStringLiteral("SpO₂");
                    break;
                case ModelVital::SystolicPressure:
                    missing << QStringLiteral("PA");
                    break;
                case ModelVital::HeartRate:
                    missing << QStringLiteral("FC");
                    break;
                case ModelVital::Temperature:
                    missing << QStringLiteral("T°");
                    break;
                case ModelVital::InspiredOxygenFraction:
                    missing << QStringLiteral("O₂");
                    break;
            }
        }
    }

    QString lastResult = QStringLiteral("Nenhuma execução ainda");
    if(forecast.isPredicting())
    {
        lastResult = QStringLiteral("Calculando a predição…");
    }
    else if(lastRun && !lastRun->error.isEmpty())
    {
        lastResult = QStringLiteral("Última execução %1 · falhou")
            .arg(TimeFormat::hoursMinutes(lastRun->at));
    }
    else if(lastRun && probability)
    {
        lastResult = QStringLiteral("Última execução %1 · %2% · %3")
            .arg(TimeFormat::hoursMinutes(lastRun->at))
            .arg(std::lround(*probability * 100.0))
            .arg(isPositive ? QStringLiteral("risco de piora") : QStringLiteral("sem alerta"));
    }
    else if(lastRun)
    {
        lastResult = QStringLiteral("Última execução %1 · %2")
            .arg(TimeFormat::hoursMinutes(lastRun->at),
                 missing.isEmpty() ? QStringLiteral("dados insuficientes")
                                   : QStringLiteral("falta %1").arg(missing.join(", ")));
    }

    QString title = QStringLiteral("Predição 6 h");
    QString timing = QStringLiteral("última execução %1 · próxima %2")
        .arg(lastRun ? TimeFormat::hoursMinutes(lastRun->at) : QStringLiteral("—"),
             TimeFormat::hoursMinutes(nextRunAt));
    if(isCollecting && isBeforeFirstResult)
    {
        title = QStringLiteral("Predição em %1")
            .arg(TimeFormat::duration(earliestResultAt - m_now));
        timing = QStringLiteral("coletando dados · resultado às %1")
            .arg(TimeFormat::hoursMinutes(earliestResultAt));
    }
    else if(isCollecting && !missing.isEmpty())
    {
        timing = QStringLiteral("aguardando %1 · próxima execução %2")
            .arg(missing.join(", "), TimeFormat::hoursMinutes(nextRunAt));
    }

    m_predictionView = {
        {"state", state},
        {"headline", headline},
        {"isSlowBlinkOn", (m_now / 1500) % 2 == 0},
        {"title", title},
        {"nextRunText", QStringLiteral("Próxima execução em %1")
             .arg(TimeFormat::duration(nextRunAt - m_now))},
        {"progress", clampedFraction(progress)},
        {"lastResultText", lastResult},
        {"timing", timing}
    };
}

void MonitorController::refreshAlarmView()
{
    const VitalSignsMonitor& vitals = m_session.vitals();
    const News2Assessment& assessment = m_session.assessment();
    const News2::Snapshot& snapshot = m_session.assessment().snapshot();
    const ResponseLevel level = assessment.level();
    const bool isClinical = level != ResponseLevel::None;
    const bool isTechnical = vitals.isContactLost();
    const bool isMutedNow = assessment.isMuted(m_now);
    const bool isClinicalSoundOn = isClinical && !isMutedNow;
    const bool isTechnicalSoundOn = !isClinical && isTechnical && !isMutedNow;

    QString title;
    QString subtitle;
    QString tone;
    if(isClinical)
    {
        tone = level == ResponseLevel::Emergency ? QStringLiteral("red") : QStringLiteral("orange");
        switch(level)
        {
            case ResponseLevel::Emergency:
                title = QStringLiteral("NEWS2 %1 · EMERGÊNCIA").arg(snapshot.total);
                subtitle = QStringLiteral("Chamar equipe de cuidado crítico · considerar UTI");
                break;
            case ResponseLevel::Urgent:
                title = QStringLiteral("NEWS2 %1 · RESPOSTA URGENTE").arg(snapshot.total);
                subtitle = QStringLiteral("Avaliação médica urgente · aferir a cada 1 h");
                break;
            default:
                title = QStringLiteral("%1 em 3 pontos · parâmetro único")
                    .arg(shortLabel(*snapshot.parameterScoringThree));
                subtitle = QStringLiteral("Enfermeiro informa a equipe médica");
                break;
        }
        if(isTechnical)
        {
            subtitle = QStringLiteral("Sensor de dedo sem contato · escore parcial");
        }
    }

    m_alarmView = {
        {"isVisible", isClinical},
        {"isClinical", isClinical},
        {"level", toInt(level)},
        {"tone", tone},
        {"title", title},
        {"subtitle", subtitle},
        {"isMuted", isMutedNow},
        {"isSounding", isClinicalSoundOn || isTechnicalSoundOn},
        {"isTechnicalSoundOn", isTechnicalSoundOn},
        {"soundTone", level == ResponseLevel::Emergency ? "red" : "orange"},
        {"muteText", isMutedNow
             ? QStringLiteral("volta em %1")
                   .arg(TimeFormat::minutesSeconds(assessment.muteUntil() - m_now))
             : QStringLiteral("Silenciar")},
        {"frameTone", level == ResponseLevel::Emergency ? "red"
                      : level == ResponseLevel::Urgent  ? "orange"
                                                        : ""}
    };
}

void MonitorController::refreshDisplayView()
{
    const News2Assessment& assessment = m_session.assessment();
    const bool isToastVisible = m_now < m_toastUntil;
    const bool isNightDimmed = m_isNightMode
        && assessment.level() == ResponseLevel::None
        && m_now > m_wakeUntil;
    m_displayView = {
        {"isNightMode", m_isNightMode},
        {"isNightDimmed", isNightDimmed},
        {"toastText", isToastVisible ? m_toastText : QString()}
    };
}

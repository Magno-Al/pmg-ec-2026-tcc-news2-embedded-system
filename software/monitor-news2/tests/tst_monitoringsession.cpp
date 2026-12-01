#include "application/session/MonitoringSession.h"
#include "domain/alarm/AlarmIndicator.h"

#include <QTest>

namespace
{

constexpr qint64 Start = 1'700'000'000'000;

// Responde na hora, com a probabilidade dada, e guarda as horas recebidas.
class ImmediatePredictor : public DeteriorationPredictor
{
public:
    void predict(const std::vector<HourlyVitals>& hours, Completion completion) override
    {
        lastHours = hours;
        DeteriorationPrediction prediction;
        if(hours.size() >= 2)
        {
            prediction.probability = probability;
            prediction.isAlert = probability >= 0.4585;
        }
        completion(prediction);
    }

    double probability = 0.87;
    std::vector<HourlyVitals> lastHours;
};

class RecordingAlarmIndicator : public AlarmIndicator
{
public:
    void apply(LedPattern ledPattern, BuzzerPattern buzzerPattern) override
    {
        led = ledPattern;
        buzzer = buzzerPattern;
    }

    LedPattern led = LedPattern::Off;
    BuzzerPattern buzzer = BuzzerPattern::Silent;
};

QStringList eventTexts(const MonitoringSession& session)
{
    QStringList texts;
    for(const ClinicalEvent& event : session.shift().events())
    {
        texts << event.text;
    }
    return texts;
}

}

// O monitoramento de um leito: leituras, NEWS2, log do plantão e LED/buzzer.
class MonitoringSessionTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void test_scoresTheReadingsEveryThirtySeconds();
    void test_logsScoreChangeAndAlarmDuringTheShift();
    void test_nothingIsLoggedWithoutShift();
    void test_fingerLeavingTheSensorIsATechnicalAlarm();
    void test_waitingForTheFirstFingerIsNotAnAlarm();
    void test_manualPressureCompletesTheScore();
    void test_shiftCannotStartTwice();
    void test_logsThePredictionOfEachClosedHour();

private:
    RecordingAlarmIndicator* m_indicator = nullptr;
    DeteriorationForecast* m_forecast = nullptr;
    MonitoringSession* m_session = nullptr;
};

void MonitoringSessionTest::init()
{
    m_indicator = new RecordingAlarmIndicator;
    m_forecast = new DeteriorationForecast(nullptr, nullptr);
    m_session = new MonitoringSession(PatientSession{}, *m_forecast, *m_indicator);
    m_session->start(Start);
}

void MonitoringSessionTest::cleanup()
{
    delete m_session;
    delete m_forecast;
    delete m_indicator;
}

void MonitoringSessionTest::test_scoresTheReadingsEveryThirtySeconds()
{
    m_session->recordPulseOximetry(80, 97, 16, Start + 1000);
    m_session->tick(Start + 29'000);
    QVERIFY(!m_session->assessment().snapshot().subscore(News2::Parameter::HeartRate));

    m_session->tick(Start + 30'000);

    QCOMPARE(m_session->assessment().snapshot().subscore(News2::Parameter::HeartRate), 0);
}

void MonitoringSessionTest::test_logsScoreChangeAndAlarmDuringTheShift()
{
    m_session->startShift(Start);
    m_session->recordManualEntry(120, false, Start);
    m_session->recordTemperature(37.0);
    m_session->recordPulseOximetry(80, 97, 16, Start);
    m_session->tick(Start + 30'000);

    // FR 26 vale 3: parâmetro único em 3
    m_session->recordPulseOximetry(80, 97, 26, Start + 31'000);
    m_session->tick(Start + 60'000);

    const QStringList texts = eventTexts(*m_session);
    QVERIFY(texts.contains(QStringLiteral("Plantão iniciado")));
    QVERIFY(texts.contains(QStringLiteral("NEWS2 0 → 3")));
    QVERIFY(texts.contains(QStringLiteral("Alarme: parâmetro único em 3")));
}

void MonitoringSessionTest::test_nothingIsLoggedWithoutShift()
{
    m_session->recordPulseOximetry(80, 97, 26, Start);
    m_session->tick(Start + 30'000);

    QVERIFY(m_session->shift().events().isEmpty());
    QCOMPARE(m_session->assessment().level(), News2::ResponseLevel::SingleParameter);
}

void MonitoringSessionTest::test_fingerLeavingTheSensorIsATechnicalAlarm()
{
    m_session->startShift(Start);
    m_session->recordPulseOximetry(80, 97, 16, Start);

    QVERIFY(m_session->recordFingerContact(false, Start + 5000));
    m_session->applyAlarmIndicator(Start + 5000, false);

    QVERIFY(m_session->vitals().isContactLost());
    QCOMPARE(m_indicator->led, LedPattern::SteadyWhite);
    QCOMPARE(m_indicator->buzzer, BuzzerPattern::LowPriority);
    QVERIFY(eventTexts(*m_session).contains(
        QStringLiteral("Sensor de dedo sem contato — FC, SpO₂, FR suspensos")
    ));

    m_session->recordFingerContact(true, Start + 65'000);
    QVERIFY(eventTexts(*m_session).contains(QStringLiteral("Sensor reconectado após 1:00")));
}

void MonitoringSessionTest::test_waitingForTheFirstFingerIsNotAnAlarm()
{
    m_session->recordFingerContact(false, Start);
    m_session->applyAlarmIndicator(Start, false);

    QVERIFY(m_session->vitals().isWaitingForFinger());
    QCOMPARE(m_indicator->led, LedPattern::SteadyGreen);
    QCOMPARE(m_indicator->buzzer, BuzzerPattern::Silent);
}

void MonitoringSessionTest::test_manualPressureCompletesTheScore()
{
    m_session->recordPulseOximetry(80, 97, 16, Start);
    m_session->recordTemperature(37.0);
    m_session->tick(Start + 30'000);
    QVERIFY(!m_session->assessment().snapshot().isComplete);

    m_session->recordManualEntry(95, false, Start + 31'000);

    QVERIFY(m_session->assessment().snapshot().isComplete);
    QCOMPARE(m_session->assessment().snapshot().total, 2);
}

void MonitoringSessionTest::test_shiftCannotStartTwice()
{
    QVERIFY(m_session->startShift(Start));
    QVERIFY(!m_session->startShift(Start + 1000));
    QVERIFY(m_session->finishShift(Start + 2000));
    QVERIFY(!m_session->finishShift(Start + 3000));
}

void MonitoringSessionTest::test_logsThePredictionOfEachClosedHour()
{
    ImmediatePredictor predictor;
    RecordingAlarmIndicator indicator;
    DeteriorationForecast forecast(&predictor, nullptr);
    MonitoringSession session(PatientSession{}, forecast, indicator);
    session.start(Start);
    session.startShift(Start);
    session.recordManualEntry(105, true, Start);

    constexpr qint64 Minute = 60'000;
    for(qint64 minute = 1; minute <= 120; ++minute)
    {
        session.recordPulseOximetry(100 + int(minute / 6), 93, 22, Start + minute * Minute);
        session.recordTemperature(38.2);
        session.tick(Start + minute * Minute);
    }

    QCOMPARE(predictor.lastHours.size(), size_t(2));
    QCOMPARE(predictor.lastHours[1][ModelVital::SystolicPressure], std::nullopt);
    QCOMPARE(predictor.lastHours[0][ModelVital::SystolicPressure], 105.0);
    QVERIFY(eventTexts(session).contains(QStringLiteral("Predição 6 h: risco de piora (87%)")));
}

QTEST_APPLESS_MAIN(MonitoringSessionTest)
#include "tst_monitoringsession.moc"

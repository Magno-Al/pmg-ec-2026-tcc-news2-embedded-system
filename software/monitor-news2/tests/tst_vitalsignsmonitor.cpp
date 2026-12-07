#include "application/monitoring/VitalSignsMonitor.h"

#include <QTest>

namespace
{

constexpr qint64 Start = 1'700'000'000'000;
constexpr qint64 Stabilization = VitalSignsMonitor::StabilizationMilliseconds;

}

// O minuto de medição de cada contato do dedo: as leituras dele não valem e todos os valores
// aparecem juntos ao fim dele.
class VitalSignsMonitorTest : public QObject
{
    Q_OBJECT

private slots:
    void test_readingsOfTheFirstMinuteAreDiscarded();
    void test_valuesAndTemperatureAppearTogetherAfterOneMinute();
    void test_measuringUntilCountsFromTheContact();
    void test_reconnectingStartsANewMinuteButKeepsTheTemperature();
    void test_sourceWithoutContactNoticeStartsAtTheFirstReading();
    void test_waitingForFingerIsNotMeasuring();
};

void VitalSignsMonitorTest::test_readingsOfTheFirstMinuteAreDiscarded()
{
    VitalSignsMonitor vitals;
    vitals.recordFingerContact(false, Start);
    vitals.recordFingerContact(true, Start);

    QVERIFY(!vitals.recordPulseOximetry(80, 97, 16, Start + Stabilization - 1));

    QVERIFY(vitals.isMeasuring());
    QVERIFY(!vitals.hasOpticalReading());
    News2::Inputs inputs;
    vitals.fillNews2Inputs(inputs);
    QVERIFY(!inputs.heartRate);
    QVERIFY(vitals.heartRateTrend().direction() == TrendTracker::Direction::Steady);
}

void VitalSignsMonitorTest::test_valuesAndTemperatureAppearTogetherAfterOneMinute()
{
    VitalSignsMonitor vitals;
    vitals.recordFingerContact(false, Start);
    vitals.recordFingerContact(true, Start);
    vitals.recordTemperature(36.4);
    QVERIFY(!vitals.temperature());

    QVERIFY(vitals.recordPulseOximetry(80, 97, 16, Start + Stabilization));

    QVERIFY(!vitals.isMeasuring());
    QVERIFY(vitals.hasOpticalReading());
    QCOMPARE(vitals.lastOptical()->heartRate, 80);
    QCOMPARE(vitals.temperature(), 36.4);
    News2::Inputs inputs;
    vitals.fillNews2Inputs(inputs);
    QCOMPARE(inputs.heartRate, 80);
    QCOMPARE(inputs.temperature, 36.4);
}

void VitalSignsMonitorTest::test_measuringUntilCountsFromTheContact()
{
    VitalSignsMonitor vitals;
    vitals.recordFingerContact(false, Start);
    QVERIFY(!vitals.measuringUntil());

    vitals.recordFingerContact(true, Start + 5000);

    QCOMPARE(vitals.measuringUntil(), Start + 5000 + Stabilization);
}

void VitalSignsMonitorTest::test_reconnectingStartsANewMinuteButKeepsTheTemperature()
{
    VitalSignsMonitor vitals;
    vitals.recordFingerContact(false, Start);
    vitals.recordFingerContact(true, Start);
    vitals.recordTemperature(36.9);
    vitals.recordPulseOximetry(80, 97, 16, Start + Stabilization);
    vitals.recordFingerContact(false, Start + 90'000);
    const qint64 reconnectedAt = Start + 120'000;

    vitals.recordFingerContact(true, reconnectedAt);

    QVERIFY(vitals.isMeasuring());
    QVERIFY(!vitals.recordPulseOximetry(82, 97, 16, reconnectedAt + 30'000));
    QCOMPARE(vitals.temperature(), 36.9);
    QVERIFY(vitals.recordPulseOximetry(82, 97, 16, reconnectedAt + Stabilization));
}

void VitalSignsMonitorTest::test_sourceWithoutContactNoticeStartsAtTheFirstReading()
{
    VitalSignsMonitor vitals;

    QVERIFY(!vitals.recordPulseOximetry(80, 97, 16, Start));
    QCOMPARE(vitals.measuringUntil(), Start + Stabilization);
    QVERIFY(vitals.recordPulseOximetry(80, 97, 16, Start + Stabilization));
}

void VitalSignsMonitorTest::test_waitingForFingerIsNotMeasuring()
{
    VitalSignsMonitor vitals;
    vitals.recordFingerContact(false, Start);

    QVERIFY(vitals.isWaitingForFinger());
    QVERIFY(!vitals.isMeasuring());
    QVERIFY(!vitals.recordPulseOximetry(80, 97, 16, Start + Stabilization));
}

QTEST_APPLESS_MAIN(VitalSignsMonitorTest)
#include "tst_vitalsignsmonitor.moc"

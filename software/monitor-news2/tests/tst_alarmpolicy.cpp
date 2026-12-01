#include "domain/alarm/AlarmPolicy.h"

#include <QTest>

using News2::ResponseLevel;

class AlarmPolicyTest : public QObject
{
    Q_OBJECT

private slots:
    void test_emergencyMutesForOneMinute();
    void test_otherLevelsMuteForTwoMinutes();
    void test_risingLevelCancelsMute();
    void test_sameOrFallingLevelKeepsMute();
    void test_emergencyBlinksRedWithHighPriorityBuzzer();
    void test_mutedClinicalAlarmKeepsTheLightSteady();
    void test_clinicalAlarmOverridesTechnicalAlarm();
    void test_sensorWithoutContactIsALowPriorityAlarm();
    void test_nightModeWithoutAlarmTurnsTheLightOff();
};

void AlarmPolicyTest::test_emergencyMutesForOneMinute()
{
    QCOMPARE(AlarmPolicy::muteDurationMilliseconds(ResponseLevel::Emergency), 60'000);
}

void AlarmPolicyTest::test_otherLevelsMuteForTwoMinutes()
{
    QCOMPARE(AlarmPolicy::muteDurationMilliseconds(ResponseLevel::Urgent), 120'000);
    QCOMPARE(AlarmPolicy::muteDurationMilliseconds(ResponseLevel::SingleParameter), 120'000);
    QCOMPARE(AlarmPolicy::muteDurationMilliseconds(ResponseLevel::None), 120'000);
}

void AlarmPolicyTest::test_risingLevelCancelsMute()
{
    QVERIFY(AlarmPolicy::shouldCancelMute(ResponseLevel::Urgent, ResponseLevel::Emergency));
    QVERIFY(AlarmPolicy::shouldCancelMute(ResponseLevel::None, ResponseLevel::SingleParameter));
}

void AlarmPolicyTest::test_sameOrFallingLevelKeepsMute()
{
    QVERIFY(!AlarmPolicy::shouldCancelMute(ResponseLevel::Urgent, ResponseLevel::Urgent));
    QVERIFY(!AlarmPolicy::shouldCancelMute(ResponseLevel::Emergency, ResponseLevel::Urgent));
}

void AlarmPolicyTest::test_emergencyBlinksRedWithHighPriorityBuzzer()
{
    const AlarmPolicy::Indication indication =
        AlarmPolicy::indication(ResponseLevel::Emergency, false, false, false);

    QVERIFY(indication == (AlarmPolicy::Indication{LedPattern::BlinkingRed,
                                                   BuzzerPattern::HighPriority}));
}

void AlarmPolicyTest::test_mutedClinicalAlarmKeepsTheLightSteady()
{
    const AlarmPolicy::Indication indication =
        AlarmPolicy::indication(ResponseLevel::Urgent, true, false, false);

    QVERIFY(indication == (AlarmPolicy::Indication{LedPattern::SteadyOrange,
                                                   BuzzerPattern::Silent}));
}

void AlarmPolicyTest::test_clinicalAlarmOverridesTechnicalAlarm()
{
    const AlarmPolicy::Indication indication =
        AlarmPolicy::indication(ResponseLevel::SingleParameter, false, true, false);

    QVERIFY(indication == (AlarmPolicy::Indication{LedPattern::BlinkingOrange,
                                                   BuzzerPattern::MediumPriority}));
}

void AlarmPolicyTest::test_sensorWithoutContactIsALowPriorityAlarm()
{
    QVERIFY(AlarmPolicy::indication(ResponseLevel::None, false, true, false)
            == (AlarmPolicy::Indication{LedPattern::SteadyWhite, BuzzerPattern::LowPriority}));
    QVERIFY(AlarmPolicy::indication(ResponseLevel::None, true, true, false)
            == (AlarmPolicy::Indication{LedPattern::SteadyWhite, BuzzerPattern::Silent}));
}

void AlarmPolicyTest::test_nightModeWithoutAlarmTurnsTheLightOff()
{
    QVERIFY(AlarmPolicy::indication(ResponseLevel::None, false, false, true)
            == (AlarmPolicy::Indication{LedPattern::Off, BuzzerPattern::Silent}));
    QVERIFY(AlarmPolicy::indication(ResponseLevel::None, false, false, false)
            == (AlarmPolicy::Indication{LedPattern::SteadyGreen, BuzzerPattern::Silent}));
}

QTEST_APPLESS_MAIN(AlarmPolicyTest)
#include "tst_alarmpolicy.moc"

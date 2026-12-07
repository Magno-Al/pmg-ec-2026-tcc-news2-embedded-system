#include "domain/prediction/SlidingHours.h"

#include <QTest>

namespace
{

constexpr qint64 Minute = 60'000;
constexpr qint64 ShiftStart = 1'700'000'000'000;

VitalsBlock block(qint64 minutesFromStart, std::optional<double> heartRate)
{
    VitalsBlock vitals;
    vitals.start = ShiftStart + minutesFromStart * Minute;
    vitals[ModelVital::HeartRate] = heartRate;
    return vitals;
}

// um bloco a cada 5 min, de 0 até minutes (exclusive), com FC = minuto do início do bloco
std::vector<VitalsBlock> blocksUntil(qint64 minutes)
{
    std::vector<VitalsBlock> blocks;
    for(qint64 minute = 0; minute < minutes; minute += 5)
    {
        blocks.push_back(block(minute, double(minute)));
    }
    return blocks;
}

}

// As horas que o modelo recebe: janelas de 1 h que terminam no instante da execução, montadas
// com os blocos de 5 min do plantão.
class SlidingHoursTest : public QObject
{
    Q_OBJECT

private slots:
    void test_noHourBeforeTheFirstHourOfTheShift();
    void test_lastHourEndsAtTheGivenInstant();
    void test_onlyHoursCompletelyInsideTheShift();
    void test_hourValueIsTheMedianOfItsBlocks();
    void test_blockWithoutTheVitalDoesNotCount();
    void test_hourWithoutBlocksIsEmpty();
    void test_valueMeasuredBeforeTheOldestHourIsCarriedIntoIt();
    void test_carriedValueIsTheLastOneBeforeTheOldestHour();
};

void SlidingHoursTest::test_noHourBeforeTheFirstHourOfTheShift()
{
    QVERIFY(SlidingHours::endingAt(blocksUntil(55), ShiftStart, ShiftStart + 55 * Minute)
                .empty());
}

void SlidingHoursTest::test_lastHourEndsAtTheGivenInstant()
{
    const std::vector<HourlyVitals> hours =
        SlidingHours::endingAt(blocksUntil(125), ShiftStart, ShiftStart + 125 * Minute);

    QCOMPARE(hours.size(), size_t(2));
    QCOMPARE(hours[0].hourStart, ShiftStart + 5 * Minute);
    QCOMPARE(hours[1].hourStart, ShiftStart + 65 * Minute);
}

void SlidingHoursTest::test_onlyHoursCompletelyInsideTheShift()
{
    // às 1:55, a hora anterior a [0:55, 1:55) começaria antes do plantão
    const std::vector<HourlyVitals> hours =
        SlidingHours::endingAt(blocksUntil(115), ShiftStart, ShiftStart + 115 * Minute);

    QCOMPARE(hours.size(), size_t(1));
    QCOMPARE(hours[0].hourStart, ShiftStart + 55 * Minute);
}

void SlidingHoursTest::test_hourValueIsTheMedianOfItsBlocks()
{
    const std::vector<HourlyVitals> hours =
        SlidingHours::endingAt(blocksUntil(60), ShiftStart, ShiftStart + 60 * Minute);

    // blocos 0, 5, …, 55: mediana (25 + 30) / 2
    QCOMPARE(hours[0][ModelVital::HeartRate], 27.5);
    QVERIFY(!hours[0][ModelVital::Temperature]);
}

void SlidingHoursTest::test_blockWithoutTheVitalDoesNotCount()
{
    const std::vector<VitalsBlock> blocks = {
        block(0, 80.0), block(5, std::nullopt), block(10, 90.0)
    };

    const std::vector<HourlyVitals> hours =
        SlidingHours::endingAt(blocks, ShiftStart, ShiftStart + 60 * Minute);

    QCOMPARE(hours[0][ModelVital::HeartRate], 85.0);
}

void SlidingHoursTest::test_hourWithoutBlocksIsEmpty()
{
    // equipamento desligado de 1:00 a 2:00
    const std::vector<HourlyVitals> hours =
        SlidingHours::endingAt(blocksUntil(60), ShiftStart, ShiftStart + 120 * Minute);

    QCOMPARE(hours.size(), size_t(2));
    QCOMPARE(hours[0][ModelVital::HeartRate], 27.5);
    QVERIFY(!hours[1][ModelVital::HeartRate]);
}

void SlidingHoursTest::test_valueMeasuredBeforeTheOldestHourIsCarriedIntoIt()
{
    // PA digitada no primeiro bloco do plantão: às 2:05 as horas começam em 0:05
    std::vector<VitalsBlock> blocks = blocksUntil(125);
    blocks[0][ModelVital::SystolicPressure] = 118.0;

    const std::vector<HourlyVitals> hours =
        SlidingHours::endingAt(blocks, ShiftStart, ShiftStart + 125 * Minute);

    QCOMPARE(hours[0][ModelVital::SystolicPressure], 118.0);
    // as demais horas ficam vazias: o forward-fill do preditor repete o valor
    QVERIFY(!hours[1][ModelVital::SystolicPressure]);
    // um sinal medido na própria hora não é trocado
    QCOMPARE(hours[0][ModelVital::HeartRate], 32.5);
}

void SlidingHoursTest::test_carriedValueIsTheLastOneBeforeTheOldestHour()
{
    std::vector<VitalsBlock> blocks = {block(0, std::nullopt), block(5, std::nullopt)};
    blocks[0][ModelVital::SystolicPressure] = 140.0;
    blocks[1][ModelVital::SystolicPressure] = 118.0;

    const std::vector<HourlyVitals> hours =
        SlidingHours::endingAt(blocks, ShiftStart, ShiftStart + 70 * Minute);

    QCOMPARE(hours.size(), size_t(1));
    QCOMPARE(hours[0][ModelVital::SystolicPressure], 118.0);
}

QTEST_APPLESS_MAIN(SlidingHoursTest)
#include "tst_slidinghours.moc"

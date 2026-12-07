#include "infra/storage/SqliteForecastRepository.h"

#include <QTemporaryDir>
#include <QTest>

namespace
{

VitalsBlock blockWithHeartRate(qint64 blockStart, double heartRate)
{
    VitalsBlock block;
    block.start = blockStart;
    block[ModelVital::HeartRate] = heartRate;
    block[ModelVital::Temperature] = 36.9;
    return block;
}

}

// O que a predição precisa para continuar após um reinício fica no arquivo.
class SqliteForecastRepositoryTest : public QObject
{
    Q_OBJECT

private slots:
    void test_withoutShiftThereIsNothingOpen();
    void test_keepsTheOpenShiftAcrossReopening();
    void test_finishedShiftIsNoLongerOpen();
    void test_newShiftStartsEmpty();
    void test_rejectsAPathThatCannotBeCreated();
};

void SqliteForecastRepositoryTest::test_withoutShiftThereIsNothingOpen()
{
    QTemporaryDir directory;
    QString error;
    const auto repository =
        SqliteForecastRepository::open(directory.filePath("forecast.sqlite"), error);

    QVERIFY2(repository, qPrintable(error));
    QVERIFY(!repository->openShift());
}

void SqliteForecastRepositoryTest::test_keepsTheOpenShiftAcrossReopening()
{
    QTemporaryDir directory;
    const QString path = directory.filePath("forecast.sqlite");
    QString error;
    {
        const auto repository = SqliteForecastRepository::open(path, error);
        repository->startShift(1000);
        repository->saveBlock(blockWithHeartRate(1000, 82.0));
        repository->saveRun({301000, std::nullopt});
        repository->saveBlock(blockWithHeartRate(301000, 88.5));
        repository->saveRun({601000, 0.37, false});
    }

    const auto reopened = SqliteForecastRepository::open(path, error);
    const std::optional<StoredShift> shift = reopened->openShift();

    QVERIFY(shift);
    QCOMPARE(shift->startedAt, 1000);
    QCOMPARE(shift->blocks.size(), size_t(2));
    QCOMPARE(shift->blocks[1].start, 301000);
    QCOMPARE(shift->blocks[1][ModelVital::HeartRate], 88.5);
    QVERIFY(!shift->blocks[1][ModelVital::SystolicPressure]);
    QCOMPARE(shift->runs.size(), size_t(2));
    QVERIFY(!shift->runs[0].probability);
    QCOMPARE(shift->runs[1].probability, 0.37);
    QVERIFY(!shift->runs[1].isAlert);
}

void SqliteForecastRepositoryTest::test_finishedShiftIsNoLongerOpen()
{
    QTemporaryDir directory;
    QString error;
    const auto repository =
        SqliteForecastRepository::open(directory.filePath("forecast.sqlite"), error);
    repository->startShift(1000);
    repository->saveBlock(blockWithHeartRate(1000, 82.0));

    repository->finishShift();

    QVERIFY(!repository->openShift());
}

void SqliteForecastRepositoryTest::test_newShiftStartsEmpty()
{
    QTemporaryDir directory;
    QString error;
    const auto repository =
        SqliteForecastRepository::open(directory.filePath("forecast.sqlite"), error);
    repository->startShift(1000);
    repository->saveBlock(blockWithHeartRate(1000, 82.0));

    repository->startShift(9000);

    QCOMPARE(repository->openShift()->startedAt, 9000);
    QVERIFY(repository->openShift()->blocks.empty());
}

void SqliteForecastRepositoryTest::test_rejectsAPathThatCannotBeCreated()
{
    QString error;
    const auto repository =
        SqliteForecastRepository::open(QStringLiteral("/nao/existe/forecast.sqlite"), error);

    QVERIFY(!repository);
    QVERIFY(!error.isEmpty());
}

QTEST_GUILESS_MAIN(SqliteForecastRepositoryTest)
#include "tst_sqliteforecastrepository.moc"

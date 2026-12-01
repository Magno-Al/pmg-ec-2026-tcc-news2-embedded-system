#include "application/prediction/DeteriorationForecast.h"
#include "infra/storage/SqliteForecastRepository.h"

#include <QTemporaryDir>
#include <QTest>

namespace
{

constexpr qint64 Block = DeteriorationForecast::BlockMilliseconds;
constexpr qint64 Minute = 60'000;
constexpr qint64 ShiftStart = 1'700'000'000'000;

// Guarda cada pedido; o teste responde quando quiser, como o processo do modelo.
class PendingPredictor : public DeteriorationPredictor
{
public:
    void predict(const std::vector<HourlyVitals>& hours, Completion completion) override
    {
        requests.push_back(hours);
        m_completion = std::move(completion);
    }

    bool hasPending() const { return bool(m_completion); }

    void answer(std::optional<double> probability, bool isAlert = false)
    {
        DeteriorationPrediction prediction;
        prediction.probability = probability;
        prediction.isAlert = isAlert;
        if(!probability)
        {
            prediction.missing = {ModelVital::SystolicPressure};
        }
        Completion completion = std::move(m_completion);
        m_completion = nullptr;
        completion(prediction);
    }

    std::vector<std::vector<HourlyVitals>> requests;

private:
    Completion m_completion;
};

void measureBlock(DeteriorationForecast& forecast, int heartRate)
{
    for(int reading = 0; reading < 10; ++reading)
    {
        forecast.recordPulseOximetry(heartRate + reading % 3, 96, 16);
        forecast.recordTemperature(36.8);
    }
}

// Mede e fecha os blocos de first a last (o bloco k fecha em ShiftStart + k × 5 min) com
// FC 60 + k. Os pedidos ao modelo são respondidos sem probabilidade, menos o do último bloco,
// que fica pendente.
void closeBlocks(DeteriorationForecast& forecast, PendingPredictor& predictor, int first, int last)
{
    for(int block = first; block <= last; ++block)
    {
        measureBlock(forecast, 60 + block);
        forecast.update(ShiftStart + block * Block);
        if(block < last && predictor.hasPending())
        {
            predictor.answer(std::nullopt);
        }
    }
}

}

// A predição durante o plantão: um bloco de 5 min fechado com a mediana de cada sinal vital, um
// pedido ao modelo por bloco a partir de 1 h, com as horas corridas que terminam no bloco,
// resposta assíncrona e retomada depois de reiniciar o equipamento.
class DeteriorationForecastTest : public QObject
{
    Q_OBJECT

private slots:
    void test_closedBlockCarriesTheMedianOfEachVital();
    void test_nothingIsAskedInTheFirstHour();
    void test_firstRunAtOneHourThenOneEveryFiveMinutes();
    void test_runGetsTheHoursEndingAtTheClosedBlock();
    void test_firstResultIsPossibleTwoHoursAfterTheStart();
    void test_answerArrivesLaterAsACompletedRun();
    void test_supplementalOxygenEntersAsInspiredFraction();
    void test_blocksMissedWhileOffAreNotStoredAndAskedOnce();
    void test_doesNotOverlapARunStillWithoutAnswer();
    void test_answerFromAFinishedShiftIsIgnored();
    void test_resumesTheOpenShiftAfterRestart();
    void test_withoutModelNothingIsAsked();
};

void DeteriorationForecastTest::test_closedBlockCarriesTheMedianOfEachVital()
{
    PendingPredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);
    forecast.recordSystolicPressure(118);
    measureBlock(forecast, 80);

    forecast.update(ShiftStart + Block);

    QCOMPARE(forecast.blocks().size(), size_t(1));
    const VitalsBlock& block = forecast.blocks().front();
    QCOMPARE(block.start, ShiftStart);
    QCOMPARE(block[ModelVital::HeartRate], 81.0);
    QCOMPARE(block[ModelVital::SystolicPressure], 118.0);
    QCOMPARE(block[ModelVital::Temperature], 36.8);
    // sem registro de O₂, o modelo usa ar ambiente por conta própria
    QVERIFY(!block[ModelVital::InspiredOxygenFraction]);
}

void DeteriorationForecastTest::test_nothingIsAskedInTheFirstHour()
{
    PendingPredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);
    QCOMPARE(forecast.nextRunAt(), ShiftStart + 60 * Minute);

    closeBlocks(forecast, predictor, 1, 11);

    QCOMPARE(forecast.blocks().size(), size_t(11));
    QVERIFY(predictor.requests.empty());
    QCOMPARE(forecast.nextRunAt(), ShiftStart + 60 * Minute);
}

void DeteriorationForecastTest::test_firstRunAtOneHourThenOneEveryFiveMinutes()
{
    PendingPredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);

    closeBlocks(forecast, predictor, 1, 14);

    QCOMPARE(predictor.requests.size(), size_t(3));
    // a primeira execução tem só a hora t: sem t-1 o modelo responde o que falta
    QCOMPARE(predictor.requests.front().size(), size_t(1));
    QCOMPARE(predictor.requests.front().front().hourStart, ShiftStart);
    QCOMPARE(forecast.nextRunAt(), ShiftStart + 75 * Minute);
}

void DeteriorationForecastTest::test_runGetsTheHoursEndingAtTheClosedBlock()
{
    PendingPredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);

    closeBlocks(forecast, predictor, 1, 25);

    // às 2 h 05: t-1 = [0:05, 1:05) e t = [1:05, 2:05), cada uma com a mediana dos seus blocos
    const std::vector<HourlyVitals>& hours = predictor.requests.back();
    QCOMPARE(hours.size(), size_t(2));
    QCOMPARE(hours[0].hourStart, ShiftStart + 5 * Minute);
    QCOMPARE(hours[1].hourStart, ShiftStart + 65 * Minute);
    QCOMPARE(hours[0][ModelVital::HeartRate], 68.5);
    QCOMPARE(hours[1][ModelVital::HeartRate], 80.5);
}

void DeteriorationForecastTest::test_firstResultIsPossibleTwoHoursAfterTheStart()
{
    PendingPredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);

    closeBlocks(forecast, predictor, 1, 23);
    QCOMPARE(predictor.requests.back().size(), size_t(1));
    predictor.answer(std::nullopt);
    closeBlocks(forecast, predictor, 24, 24);

    QCOMPARE(forecast.earliestResultAt(), ShiftStart + 120 * Minute);
    QCOMPARE(predictor.requests.back().size(), size_t(2));
}

void DeteriorationForecastTest::test_answerArrivesLaterAsACompletedRun()
{
    PendingPredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);
    closeBlocks(forecast, predictor, 1, 24);
    QVERIFY(forecast.isPredicting());
    // 1:00 a 1:55: doze execuções sem probabilidade (ainda sem t-1)
    QCOMPARE(forecast.takeCompletedRuns().size(), size_t(12));

    predictor.answer(0.62, true);

    QVERIFY(!forecast.isPredicting());
    const std::vector<DeteriorationForecast::Run> runs = forecast.takeCompletedRuns();
    QCOMPARE(runs.size(), size_t(1));
    QCOMPARE(runs.front().at, ShiftStart + 120 * Minute);
    QCOMPARE(runs.front().probability, 0.62);
    QVERIFY(runs.front().isAlert);
    QCOMPARE(forecast.lastRun()->probability, 0.62);
    QVERIFY(forecast.takeCompletedRuns().empty());
}

void DeteriorationForecastTest::test_supplementalOxygenEntersAsInspiredFraction()
{
    PendingPredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);
    forecast.recordOxygen(true);
    measureBlock(forecast, 80);

    forecast.update(ShiftStart + Block);

    QCOMPARE(forecast.blocks().front()[ModelVital::InspiredOxygenFraction],
             DeteriorationForecast::SupplementalOxygenFraction);
}

void DeteriorationForecastTest::test_blocksMissedWhileOffAreNotStoredAndAskedOnce()
{
    PendingPredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);
    closeBlocks(forecast, predictor, 1, 12);
    predictor.answer(std::nullopt);

    forecast.update(ShiftStart + 20 * Block + 10);

    QCOMPARE(forecast.blocks().size(), size_t(12));
    QCOMPARE(predictor.requests.size(), size_t(2));
    // a hora t [0:40, 1:40) só tem os blocos medidos até 1:00
    QCOMPARE(predictor.requests.back().back().hourStart, ShiftStart + 40 * Minute);
    QCOMPARE(predictor.requests.back().back()[ModelVital::HeartRate], 71.5);
    QCOMPARE(forecast.nextRunAt(), ShiftStart + 21 * Block);
}

void DeteriorationForecastTest::test_doesNotOverlapARunStillWithoutAnswer()
{
    PendingPredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);
    closeBlocks(forecast, predictor, 1, 12);

    measureBlock(forecast, 90);
    forecast.update(ShiftStart + 13 * Block);

    QCOMPARE(predictor.requests.size(), size_t(1));
    QCOMPARE(forecast.blocks().size(), size_t(13));
}

void DeteriorationForecastTest::test_answerFromAFinishedShiftIsIgnored()
{
    PendingPredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);
    closeBlocks(forecast, predictor, 1, 12);

    forecast.finishShift();
    forecast.startShift(ShiftStart + 2 * 60 * Minute);
    predictor.answer(0.9, true);

    QVERIFY(!forecast.lastRun());
    QVERIFY(forecast.takeCompletedRuns().empty());
}

void DeteriorationForecastTest::test_resumesTheOpenShiftAfterRestart()
{
    QTemporaryDir directory;
    const QString path = directory.filePath("forecast.sqlite");
    PendingPredictor predictor;
    {
        QString error;
        const auto repository = SqliteForecastRepository::open(path, error);
        DeteriorationForecast forecast(&predictor, repository.get());
        forecast.startShift(ShiftStart);
        closeBlocks(forecast, predictor, 1, 24);
        predictor.answer(0.41);
    }

    QString error;
    const auto repository = SqliteForecastRepository::open(path, error);
    DeteriorationForecast restarted(&predictor, repository.get());
    const std::optional<qint64> startedAt = restarted.resumeOpenShift();
    measureBlock(restarted, 96);
    restarted.update(ShiftStart + 25 * Block);

    QCOMPARE(startedAt, ShiftStart);
    QCOMPARE(restarted.blocks().size(), size_t(25));
    QCOMPARE(restarted.lastRun()->probability, 0.41);
    // os blocos gravados entram nas horas do primeiro pedido depois do reinício
    QCOMPARE(predictor.requests.back().size(), size_t(2));
    QCOMPARE(predictor.requests.back()[0][ModelVital::HeartRate], 68.5);
    QCOMPARE(restarted.nextRunAt(), ShiftStart + 26 * Block);
}

void DeteriorationForecastTest::test_withoutModelNothingIsAsked()
{
    DeteriorationForecast forecast(nullptr, nullptr);
    forecast.startShift(ShiftStart);
    measureBlock(forecast, 80);
    forecast.update(ShiftStart + 5 * 60 * Minute);

    QVERIFY(!forecast.isAvailable());
    QVERIFY(!forecast.isPredicting());
    QVERIFY(!forecast.lastRun());
}

QTEST_GUILESS_MAIN(DeteriorationForecastTest)
#include "tst_deteriorationforecast.moc"

#include "application/prediction/DeteriorationForecast.h"
#include "infra/storage/SqliteForecastRepository.h"

#include <QTemporaryDir>
#include <QTest>

namespace
{

constexpr qint64 Hour = DeteriorationForecast::HourMilliseconds;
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
        completion(prediction);
    }

    std::vector<std::vector<HourlyVitals>> requests;

private:
    Completion m_completion;
};

void measureHour(DeteriorationForecast& forecast, int heartRate)
{
    for(int reading = 0; reading < 10; ++reading)
    {
        forecast.recordPulseOximetry(heartRate + reading % 3, 96, 16);
        forecast.recordTemperature(36.8);
    }
}

}

// A predição durante o plantão: horas fechadas com a mediana, um pedido ao modelo por hora,
// resposta assíncrona e retomada depois de reiniciar o equipamento.
class DeteriorationForecastTest : public QObject
{
    Q_OBJECT

private slots:
    void test_closedHourCarriesTheMedianOfEachVital();
    void test_eachClosedHourAsksTheModelWithTheWholeShift();
    void test_answerArrivesLaterAsACompletedRun();
    void test_supplementalOxygenEntersAsInspiredFraction();
    void test_hoursMissedWhileOffAreClosedEmptyAndAskedOnce();
    void test_doesNotOverlapARunStillWithoutAnswer();
    void test_answerFromAFinishedShiftIsIgnored();
    void test_resumesTheOpenShiftAfterRestart();
    void test_withoutModelNothingIsAsked();
};

void DeteriorationForecastTest::test_closedHourCarriesTheMedianOfEachVital()
{
    PendingPredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);
    forecast.recordSystolicPressure(118);
    measureHour(forecast, 80);

    forecast.update(ShiftStart + Hour);

    QCOMPARE(forecast.hours().size(), size_t(1));
    const HourlyVitals& hour = forecast.hours().front();
    QCOMPARE(hour.hourStart, ShiftStart);
    QCOMPARE(hour[ModelVital::HeartRate], 81.0);
    QCOMPARE(hour[ModelVital::SystolicPressure], 118.0);
    QCOMPARE(hour[ModelVital::Temperature], 36.8);
    // sem registro de O₂, o modelo usa ar ambiente por conta própria
    QVERIFY(!hour[ModelVital::InspiredOxygenFraction]);
}

void DeteriorationForecastTest::test_eachClosedHourAsksTheModelWithTheWholeShift()
{
    PendingPredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);
    for(int hour = 1; hour <= 3; ++hour)
    {
        measureHour(forecast, 70 + 10 * hour);
        forecast.update(ShiftStart + hour * Hour - 1);
        forecast.update(ShiftStart + hour * Hour);
        predictor.answer(std::nullopt);
    }

    QCOMPARE(predictor.requests.size(), size_t(3));
    QCOMPARE(predictor.requests.back().size(), size_t(3));
    QCOMPARE(predictor.requests.back().back()[ModelVital::HeartRate], 101.0);
    QCOMPARE(forecast.nextRunAt(), ShiftStart + 4 * Hour);
}

void DeteriorationForecastTest::test_answerArrivesLaterAsACompletedRun()
{
    PendingPredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);
    measureHour(forecast, 80);
    forecast.update(ShiftStart + Hour);
    QVERIFY(forecast.isPredicting());
    QVERIFY(forecast.takeCompletedRuns().empty());

    predictor.answer(0.62, true);

    QVERIFY(!forecast.isPredicting());
    const std::vector<DeteriorationForecast::Run> runs = forecast.takeCompletedRuns();
    QCOMPARE(runs.size(), size_t(1));
    QCOMPARE(runs.front().at, ShiftStart + Hour);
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
    measureHour(forecast, 80);

    forecast.update(ShiftStart + Hour);

    QCOMPARE(forecast.hours().front()[ModelVital::InspiredOxygenFraction],
             DeteriorationForecast::SupplementalOxygenFraction);
}

void DeteriorationForecastTest::test_hoursMissedWhileOffAreClosedEmptyAndAskedOnce()
{
    PendingPredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);
    measureHour(forecast, 80);

    forecast.update(ShiftStart + 3 * Hour + 10);

    QCOMPARE(forecast.hours().size(), size_t(3));
    QVERIFY(!forecast.hours().back()[ModelVital::HeartRate]);
    QCOMPARE(predictor.requests.size(), size_t(1));
    predictor.answer(0.3);
    QCOMPARE(forecast.lastRun()->at, ShiftStart + 3 * Hour);
}

void DeteriorationForecastTest::test_doesNotOverlapARunStillWithoutAnswer()
{
    PendingPredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);
    forecast.update(ShiftStart + Hour);

    forecast.update(ShiftStart + 2 * Hour);

    QCOMPARE(predictor.requests.size(), size_t(1));
    QCOMPARE(forecast.hours().size(), size_t(2));
}

void DeteriorationForecastTest::test_answerFromAFinishedShiftIsIgnored()
{
    PendingPredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);
    forecast.update(ShiftStart + Hour);

    forecast.finishShift();
    forecast.startShift(ShiftStart + 2 * Hour);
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
        measureHour(forecast, 80);
        forecast.update(ShiftStart + Hour);
        predictor.answer(std::nullopt);
        measureHour(forecast, 84);
        forecast.update(ShiftStart + 2 * Hour);
        predictor.answer(0.41);
    }

    QString error;
    const auto repository = SqliteForecastRepository::open(path, error);
    DeteriorationForecast restarted(&predictor, repository.get());
    const std::optional<qint64> startedAt = restarted.resumeOpenShift();
    measureHour(restarted, 96);
    restarted.update(ShiftStart + 3 * Hour);

    QCOMPARE(startedAt, ShiftStart);
    QCOMPARE(restarted.lastRun()->probability, 0.41);
    // a hora 3 vai ao modelo junto com as duas gravadas, sem esperar duas horas novas
    QCOMPARE(predictor.requests.back().size(), size_t(3));
    QCOMPARE(predictor.requests.back()[1][ModelVital::HeartRate], 85.0);
    QCOMPARE(restarted.nextRunAt(), ShiftStart + 4 * Hour);
}

void DeteriorationForecastTest::test_withoutModelNothingIsAsked()
{
    DeteriorationForecast forecast(nullptr, nullptr);
    forecast.startShift(ShiftStart);
    measureHour(forecast, 80);
    forecast.update(ShiftStart + 5 * Hour);

    QVERIFY(!forecast.isAvailable());
    QVERIFY(!forecast.isPredicting());
    QVERIFY(!forecast.lastRun());
}

QTEST_GUILESS_MAIN(DeteriorationForecastTest)
#include "tst_deteriorationforecast.moc"

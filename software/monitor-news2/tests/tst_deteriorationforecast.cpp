#include "application/prediction/DeteriorationForecast.h"
#include "infra/storage/SqliteForecastRepository.h"

#include <QTemporaryDir>
#include <QTest>

namespace
{

constexpr qint64 Hour = DeteriorationForecast::HourMilliseconds;
constexpr qint64 ShiftStart = 1'700'000'000'000;

// Probabilidade conhecida a partir da FC da hora t (feature 3), para o teste saber o que
// entrou no modelo.
class HeartRatePredictor : public DeteriorationPredictor
{
public:
    HeartRatePredictor()
    {
        m_contract.plausibleRanges = {{
            {4, 60}, {70, 100}, {60, 270}, {20, 250}, {25, 45}, {0.21, 1.0}
        }};
        m_contract.alertThreshold = 0.5;
    }

    const ModelContract& contract() const override { return m_contract; }

    double probability(const PredictionFeatures& features) const override
    {
        lastFeatures = features;
        return features[3] / 200.0;
    }

    mutable PredictionFeatures lastFeatures{};

private:
    ModelContract m_contract;
};

void measureHour(DeteriorationForecast& forecast, int heartRate)
{
    for(int reading = 0; reading < 10; ++reading)
    {
        forecast.recordPulseOximetry(heartRate, 96, 16);
        forecast.recordTemperature(36.8);
    }
}

}

// A predição durante o plantão: horas fechadas a partir do início, primeira execução com t e
// t-1, o que falta para rodar e a retomada depois de reiniciar o equipamento.
class DeteriorationForecastTest : public QObject
{
    Q_OBJECT

private slots:
    void test_firstResultNeedsTwoClosedHours();
    void test_eachClosedHourRunsTheModel();
    void test_reportsVitalNeverMeasured();
    void test_supplementalOxygenEntersAsInspiredFraction();
    void test_hoursMissedWhileOffAreClosedEmpty();
    void test_resumesTheOpenShiftAfterRestart();
    void test_withoutModelNothingRuns();
};

void DeteriorationForecastTest::test_firstResultNeedsTwoClosedHours()
{
    HeartRatePredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);
    forecast.recordSystolicPressure(120);

    measureHour(forecast, 80);
    const auto firstHour = forecast.update(ShiftStart + Hour);
    measureHour(forecast, 90);
    const auto secondHour = forecast.update(ShiftStart + 2 * Hour - 1);
    const auto secondHourClosed = forecast.update(ShiftStart + 2 * Hour);

    QCOMPARE(firstHour.size(), size_t(1));
    QVERIFY(!firstHour.front().probability);
    QVERIFY(secondHour.empty());
    QCOMPARE(secondHourClosed.size(), size_t(1));
    QCOMPARE(*secondHourClosed.front().probability, 90 / 200.0);
    QCOMPARE(forecast.earliestResultAt(), ShiftStart + 2 * Hour);
}

void DeteriorationForecastTest::test_eachClosedHourRunsTheModel()
{
    HeartRatePredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);
    forecast.recordSystolicPressure(120);
    for(int hour = 1; hour <= 4; ++hour)
    {
        measureHour(forecast, 70 + 10 * hour);
        forecast.update(ShiftStart + hour * Hour);
    }

    QCOMPARE(forecast.lastRun()->at, ShiftStart + 4 * Hour);
    QCOMPARE(*forecast.lastRun()->probability, 110 / 200.0);
    QCOMPARE(*forecast.previousProbability(), 100 / 200.0);
    QVERIFY(forecast.isAlert(*forecast.lastRun()->probability));
    QCOMPARE(forecast.nextRunAt(), ShiftStart + 5 * Hour);
}

void DeteriorationForecastTest::test_reportsVitalNeverMeasured()
{
    HeartRatePredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);
    measureHour(forecast, 80);
    forecast.update(ShiftStart + Hour);
    measureHour(forecast, 80);
    forecast.update(ShiftStart + 2 * Hour);

    QVERIFY(!forecast.lastRun()->probability);
    QCOMPARE(forecast.lastRun()->missing, (std::vector<ModelVital>{ModelVital::SystolicPressure}));
}

void DeteriorationForecastTest::test_supplementalOxygenEntersAsInspiredFraction()
{
    HeartRatePredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);
    forecast.recordSystolicPressure(120);
    forecast.recordOxygen(true);
    measureHour(forecast, 80);
    forecast.update(ShiftStart + Hour);
    measureHour(forecast, 80);
    forecast.update(ShiftStart + 2 * Hour);

    QCOMPARE(predictor.lastFeatures[5], float(DeteriorationForecast::SupplementalOxygenFraction));
}

void DeteriorationForecastTest::test_hoursMissedWhileOffAreClosedEmpty()
{
    HeartRatePredictor predictor;
    DeteriorationForecast forecast(&predictor, nullptr);
    forecast.startShift(ShiftStart);
    forecast.recordSystolicPressure(120);
    measureHour(forecast, 80);

    const auto runs = forecast.update(ShiftStart + 3 * Hour + 10);

    QCOMPARE(runs.size(), size_t(3));
    // as horas vazias repetem a última leitura: FC 80 em t e t-1
    QCOMPARE(*runs.back().probability, 80 / 200.0);
}

void DeteriorationForecastTest::test_resumesTheOpenShiftAfterRestart()
{
    QTemporaryDir directory;
    const QString path = directory.filePath("forecast.sqlite");
    HeartRatePredictor predictor;
    {
        QString error;
        const auto repository = SqliteForecastRepository::open(path, error);
        DeteriorationForecast forecast(&predictor, repository.get());
        forecast.startShift(ShiftStart);
        forecast.recordSystolicPressure(120);
        measureHour(forecast, 80);
        forecast.update(ShiftStart + Hour);
        measureHour(forecast, 84);
        forecast.update(ShiftStart + 2 * Hour);
    }

    QString error;
    const auto repository = SqliteForecastRepository::open(path, error);
    DeteriorationForecast restarted(&predictor, repository.get());
    const std::optional<qint64> startedAt = restarted.resumeOpenShift();
    measureHour(restarted, 96);
    const auto runs = restarted.update(ShiftStart + 3 * Hour);

    QCOMPARE(startedAt, ShiftStart);
    QCOMPARE(restarted.nextRunAt(), ShiftStart + 4 * Hour);
    // a hora 3 usa a hora 2 gravada como t-1, sem esperar duas horas novas
    QCOMPARE(runs.size(), size_t(1));
    QCOMPARE(*runs.front().probability, 96 / 200.0);
    QCOMPARE(predictor.lastFeatures[12], 84.0f);
}

void DeteriorationForecastTest::test_withoutModelNothingRuns()
{
    DeteriorationForecast forecast(nullptr, nullptr);
    forecast.startShift(ShiftStart);
    measureHour(forecast, 80);

    QVERIFY(!forecast.isAvailable());
    QVERIFY(forecast.update(ShiftStart + 5 * Hour).empty());
}

QTEST_GUILESS_MAIN(DeteriorationForecastTest)
#include "tst_deteriorationforecast.moc"

#include "CsvFixture.h"
#include "domain/prediction/HourlyVitalsAggregator.h"
#include "domain/prediction/PredictionFeatureBuilder.h"
#include "infra/prediction/XgboostJsonPredictor.h"

#include <QTest>

#include <cmath>

namespace
{

ModelContract trainingContract()
{
    ModelContract contract;
    contract.plausibleRanges = {{
        {4, 60}, {70, 100}, {60, 270}, {20, 250}, {25, 45}, {0.21, 1.0}
    }};
    return contract;
}

HourlyVitals hour(
    std::optional<double> respiratoryRate,
    std::optional<double> oxygenSaturation,
    std::optional<double> systolicPressure,
    std::optional<double> heartRate,
    std::optional<double> temperature,
    std::optional<double> inspiredOxygen
)
{
    HourlyVitals vitals;
    vitals.values = {
        respiratoryRate, oxygenSaturation, systolicPressure, heartRate, temperature, inspiredOxygen
    };
    return vitals;
}

float feature(const PredictionFeatures& features, const char* name)
{
    for(int index = 0; index < PredictionFeatureCount; ++index)
    {
        if(QLatin1String(PredictionFeatureNames[size_t(index)]) == QLatin1String(name))
        {
            return features[size_t(index)];
        }
    }
    return std::nanf("");
}

}

// Montagem das features hora a hora, com as mesmas regras do treino (StreamingNews2Predictor).
class PredictionFeatureBuilderTest : public QObject
{
    Q_OBJECT

private slots:
    void test_aggregatorClosesTheHourWithTheMedian();
    void test_needsTwoCompleteHours();
    void test_featuresHoldCurrentPreviousAndDelta();
    void test_missingVitalRepeatsTheLastKnownValue();
    void test_vitalNeverMeasuredBlocksThePrediction();
    void test_implausibleReadingCountsAsMissing();
    void test_oxygenRecordExpiresAfterFourHours();
    void test_matchesTheTrainingPreprocessingHourByHour();
};

void PredictionFeatureBuilderTest::test_aggregatorClosesTheHourWithTheMedian()
{
    HourlyVitalsAggregator aggregator;
    for(double heartRate : {80.0, 120.0, 82.0, 84.0, 30.0})
    {
        aggregator.add(ModelVital::HeartRate, heartRate);
    }

    const HourlyVitals closed = aggregator.close(3600000);

    QCOMPARE(closed.hourStart, 3600000);
    QCOMPARE(closed[ModelVital::HeartRate], 82.0);
    QVERIFY(!closed[ModelVital::SystolicPressure]);
    QVERIFY(!aggregator.close(7200000)[ModelVital::HeartRate]);
}

void PredictionFeatureBuilderTest::test_needsTwoCompleteHours()
{
    PredictionFeatureBuilder builder(trainingContract());

    QVERIFY(!builder.add(hour(18, 96, 125, 88, 37.2, 0.21)).features);
    QVERIFY(builder.add(hour(23, 93, 108, 104, 38.1, 0.21)).features);
}

void PredictionFeatureBuilderTest::test_featuresHoldCurrentPreviousAndDelta()
{
    PredictionFeatureBuilder builder(trainingContract());
    builder.add(hour(18, 96, 125, 88, 37.2, 0.21));

    const PredictionFeatures features = *builder.add(hour(23, 93, 108, 104, 38.1, 0.21)).features;

    QCOMPARE(feature(features, "Resp"), 23.0f);
    QCOMPARE(feature(features, "Resp_lag1"), 18.0f);
    QCOMPARE(feature(features, "Resp_delta"), 5.0f);
    QCOMPARE(feature(features, "HR_delta"), 16.0f);
    // t: FR 23 → 2, SpO₂ 93 → 2, PA 108 → 1, FC 104 → 1, T 38,1 → 1 = 7; t-1: tudo normal = 0
    QCOMPARE(feature(features, "news2"), 7.0f);
    QCOMPARE(feature(features, "news2_lag1"), 0.0f);
    QCOMPARE(feature(features, "news2_delta"), 7.0f);
}

void PredictionFeatureBuilderTest::test_missingVitalRepeatsTheLastKnownValue()
{
    PredictionFeatureBuilder builder(trainingContract());
    builder.add(hour(18, 96, 125, 88, 37.2, 0.21));

    // PA aferida de horas em horas: a hora sem PA usa a última
    const PredictionFeatures features =
        *builder.add(hour(18, 96, std::nullopt, 90, 37.2, std::nullopt)).features;

    QCOMPARE(feature(features, "SBP"), 125.0f);
    QCOMPARE(feature(features, "SBP_delta"), 0.0f);
    QCOMPARE(feature(features, "FiO2"), 0.21f);
}

void PredictionFeatureBuilderTest::test_vitalNeverMeasuredBlocksThePrediction()
{
    PredictionFeatureBuilder builder(trainingContract());

    const PredictionFeatureBuilder::Result first =
        builder.add(hour(18, 96, std::nullopt, 88, 37.2, std::nullopt));
    const PredictionFeatureBuilder::Result second =
        builder.add(hour(18, 96, std::nullopt, 88, 37.2, std::nullopt));

    QVERIFY(!second.features);
    QCOMPARE(second.missing.size(), size_t(1));
    QCOMPARE(second.missing.front(), ModelVital::SystolicPressure);
    QCOMPARE(first.missing, second.missing);
}

void PredictionFeatureBuilderTest::test_implausibleReadingCountsAsMissing()
{
    PredictionFeatureBuilder builder(trainingContract());
    builder.add(hour(18, 96, 125, 88, 37.2, 0.21));

    const PredictionFeatures features = *builder.add(hour(18, 96, 125, 400, 37.2, 0.21)).features;

    QCOMPARE(feature(features, "HR"), 88.0f);
}

void PredictionFeatureBuilderTest::test_oxygenRecordExpiresAfterFourHours()
{
    PredictionFeatureBuilder builder(trainingContract());
    builder.add(hour(18, 96, 125, 88, 37.2, 0.4));
    std::vector<float> inspiredOxygen;
    for(int hourIndex = 0; hourIndex < 5; ++hourIndex)
    {
        const auto result = builder.add(hour(18, 96, 125, 88, 37.2, std::nullopt));
        inspiredOxygen.push_back(feature(*result.features, "FiO2"));
    }

    QCOMPARE(inspiredOxygen, (std::vector<float>{0.4f, 0.4f, 0.4f, 0.4f, 0.21f}));
}

void PredictionFeatureBuilderTest::test_matchesTheTrainingPreprocessingHourByHour()
{
    QString error;
    const auto predictor = XgboostJsonPredictor::load(
        modelFile("xgb_news2.json"), modelFile("metadata.json"), error
    );
    QVERIFY2(predictor, qPrintable(error));
    PredictionFeatureBuilder builder(predictor->contract());
    const QList<QStringList> rows = readCsvFixture("hourly_stream.csv");
    QCOMPARE(rows.size(), 60);

    int predictionCount = 0;
    for(int index = 0; index < rows.size(); ++index)
    {
        const QStringList& row = rows[index];
        HourlyVitals vitals;
        for(int column = 0; column < ModelVitalCount; ++column)
        {
            if(!row[column].isEmpty())
            {
                vitals.values[size_t(column)] = row[column].toDouble();
            }
        }
        const PredictionFeatureBuilder::Result result = builder.add(vitals);
        const QString expected = row[ModelVitalCount];
        QVERIFY2(expected.isEmpty() == !result.features, qPrintable(QString::number(index)));
        if(result.features)
        {
            const double probability = predictor->probability(*result.features);
            QVERIFY2(
                std::fabs(probability - expected.toDouble()) < 1e-6,
                qPrintable(QStringLiteral("hora %1: %2 contra %3")
                               .arg(index).arg(probability).arg(expected))
            );
            ++predictionCount;
        }
    }
    QVERIFY(predictionCount > 40);
}

QTEST_APPLESS_MAIN(PredictionFeatureBuilderTest)
#include "tst_predictionfeaturebuilder.moc"

#include "CsvFixture.h"
#include "infra/prediction/XgboostJsonPredictor.h"

#include <QTemporaryDir>
#include <QTest>

#include <cmath>

// A inferência em C++ tem de dar a mesma probabilidade que o XGBoost 3.3.0 do treino
// (tests/data/xgb_parity.csv, gerado por tools/prediction/make_test_fixtures.py).
class XgboostPredictorTest : public QObject
{
    Q_OBJECT

private slots:
    void test_loadsTheExportedModel();
    void test_probabilityMatchesXgboostOnAThousandVectors();
    void test_contractComesFromTheMetadata();
    void test_rejectsMetadataWithAnotherFeatureOrder();
    void test_rejectsMissingModelFile();
};

void XgboostPredictorTest::test_loadsTheExportedModel()
{
    QString error;
    const auto predictor = XgboostJsonPredictor::load(
        modelFile("xgb_news2.json"), modelFile("metadata.json"), error
    );

    QVERIFY2(predictor, qPrintable(error));
    QCOMPARE(predictor->treeCount(), 756);
}

void XgboostPredictorTest::test_probabilityMatchesXgboostOnAThousandVectors()
{
    QString error;
    const auto predictor = XgboostJsonPredictor::load(
        modelFile("xgb_news2.json"), modelFile("metadata.json"), error
    );
    QVERIFY2(predictor, qPrintable(error));
    const QList<QStringList> rows = readCsvFixture("xgb_parity.csv");
    QCOMPARE(rows.size(), 1000);

    double largestDifference = 0.0;
    int alertCount = 0;
    for(const QStringList& row : rows)
    {
        PredictionFeatures features{};
        for(int column = 0; column < PredictionFeatureCount; ++column)
        {
            features[size_t(column)] = row[column].toFloat();
        }
        const double expected = row[PredictionFeatureCount].toDouble();
        const double probability = predictor->probability(features);
        largestDifference = std::max(largestDifference, std::fabs(probability - expected));
        alertCount += probability >= predictor->contract().alertThreshold;
    }

    QVERIFY2(largestDifference < 1e-6, qPrintable(QString::number(largestDifference)));
    // o conjunto tem as duas classes: a paridade não vale só para probabilidades baixas
    QVERIFY(alertCount > 100 && alertCount < 900);
}

void XgboostPredictorTest::test_contractComesFromTheMetadata()
{
    QString error;
    const auto predictor = XgboostJsonPredictor::load(
        modelFile("xgb_news2.json"), modelFile("metadata.json"), error
    );
    QVERIFY2(predictor, qPrintable(error));
    const ModelContract& contract = predictor->contract();

    QCOMPARE(contract.alertThreshold, 0.45851194858551025);
    QCOMPARE(contract.horizonHours, 6);
    QCOMPARE(contract.inspiredOxygenFillLimitHours, 4);
    QCOMPARE(contract.roomAirInspiredOxygenFraction, 0.21);
    const auto heartRateRange = contract.plausibleRanges[size_t(ModelVital::HeartRate)];
    QCOMPARE(heartRateRange.first, 20.0);
    QCOMPARE(heartRateRange.second, 250.0);
}

void XgboostPredictorTest::test_rejectsMetadataWithAnotherFeatureOrder()
{
    QFile original(modelFile("metadata.json"));
    QVERIFY(original.open(QIODevice::ReadOnly));
    QByteArray metadata = original.readAll();
    // troca a ordem de duas colunas: o vetor montado pelo app não serviria a este modelo
    metadata.replace("\"Resp\",\n    \"O2Sat\"", "\"O2Sat\",\n    \"Resp\"");
    QTemporaryDir directory;
    QFile changed(directory.filePath("metadata.json"));
    QVERIFY(changed.open(QIODevice::WriteOnly));
    changed.write(metadata);
    changed.close();

    QString error;
    const auto predictor = XgboostJsonPredictor::load(
        modelFile("xgb_news2.json"), changed.fileName(), error
    );

    QVERIFY(!predictor);
    QVERIFY(error.contains(QStringLiteral("features")));
}

void XgboostPredictorTest::test_rejectsMissingModelFile()
{
    QString error;
    const auto predictor = XgboostJsonPredictor::load(
        QStringLiteral("/nao/existe/xgb_news2.json"), modelFile("metadata.json"), error
    );

    QVERIFY(!predictor);
    QVERIFY(!error.isEmpty());
}

QTEST_APPLESS_MAIN(XgboostPredictorTest)
#include "tst_xgboostpredictor.moc"

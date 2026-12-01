#include "infra/prediction/PythonProcessPredictor.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace
{

QString writeScript(const QTemporaryDir& directory, const QString& name, const QByteArray& code)
{
    QFile file(directory.filePath(name));
    file.open(QIODevice::WriteOnly);
    file.write(code);
    return file.fileName();
}

struct Answer
{
    bool isDone = false;
    DeteriorationPrediction prediction;
};

void run(
    PythonProcessPredictor& predictor,
    const std::vector<HourlyVitals>& hours,
    Answer& answer
)
{
    predictor.predict(hours, [&answer](const DeteriorationPrediction& prediction) {
        answer.isDone = true;
        answer.prediction = prediction;
    });
}

HourlyVitals hour(double respiratoryRate, double oxygenSaturation, std::optional<double> systolic,
                  double heartRate, double temperature, double inspiredOxygen)
{
    HourlyVitals vitals;
    vitals.values = {respiratoryRate, oxygenSaturation, systolic, heartRate, temperature,
                     inspiredOxygen};
    return vitals;
}

}

// O processo Python do preditor: o que vai pelo stdin, como a saída é lida e o que acontece
// quando o processo falha, demora ou nem inicia.
class PythonProcessPredictorTest : public QObject
{
    Q_OBJECT

private slots:
    void test_inputHasOneReadingPerHourWithNullForMissing();
    void test_readsProbabilityAndAlertFromTheOutput();
    void test_readsWhatIsMissingWhenThereIsNoProbability();
    void test_scriptReceivesTheHoursAndAnswers();
    void test_scriptErrorBecomesTheRunError();
    void test_scriptThatHangsIsStoppedAtTheTimeLimit();
    void test_missingInterpreterIsAnError();
    void test_machineLearningPredictorAnswersTheExportedExample();
};

void PythonProcessPredictorTest::test_inputHasOneReadingPerHourWithNullForMissing()
{
    const QByteArray json = PythonProcessPredictor::inputJson(
        {hour(18, 96, std::nullopt, 88, 37.2, 0.21)}
    );

    const QJsonObject reading =
        QJsonDocument::fromJson(json).object().value("horas").toArray().first().toObject();
    QCOMPARE(reading.value("Resp").toDouble(), 18.0);
    QCOMPARE(reading.value("HR").toDouble(), 88.0);
    QCOMPARE(reading.value("FiO2").toDouble(), 0.21);
    QVERIFY(reading.value("SBP").isNull());
}

void PythonProcessPredictorTest::test_readsProbabilityAndAlertFromTheOutput()
{
    const DeteriorationPrediction prediction = PythonProcessPredictor::parseOutput(
        R"({"probabilidade": 0.87, "alerta": true, "limiar": 0.4585, "news2_atual": 7,
            "horizonte_horas": 6})"
    );

    QCOMPARE(prediction.probability, 0.87);
    QVERIFY(prediction.isAlert);
    QCOMPARE(prediction.alertThreshold, 0.4585);
    QVERIFY(prediction.error.isEmpty());
}

void PythonProcessPredictorTest::test_readsWhatIsMissingWhenThereIsNoProbability()
{
    const DeteriorationPrediction prediction = PythonProcessPredictor::parseOutput(
        R"({"probabilidade": null, "faltando": ["SBP", "Temp"]})"
    );

    QVERIFY(!prediction.probability);
    QCOMPARE(prediction.missing,
             (std::vector<ModelVital>{ModelVital::SystolicPressure, ModelVital::Temperature}));
}

void PythonProcessPredictorTest::test_scriptReceivesTheHoursAndAnswers()
{
    QTemporaryDir directory;
    const QString script = writeScript(directory, "eco.py", R"(
import json, sys
hours = json.load(sys.stdin)["horas"]
json.dump({"probabilidade": len(hours) / 10, "alerta": hours[-1]["HR"] > 100}, sys.stdout)
)");
    PythonProcessPredictor predictor(QStringLiteral("python3"), script);

    Answer answer;
    run(predictor,
        {hour(18, 96, 120, 88, 37.2, 0.21), hour(24, 92, 105, 112, 38.4, 0.21)},
        answer);
    QTRY_VERIFY_WITH_TIMEOUT(answer.isDone, 30000);

    QCOMPARE(answer.prediction.probability, 0.2);
    QVERIFY(answer.prediction.isAlert);
}

void PythonProcessPredictorTest::test_scriptErrorBecomesTheRunError()
{
    QTemporaryDir directory;
    const QString script = writeScript(directory, "falha.py", R"(
import sys
print("ModuleNotFoundError: No module named 'xgboost'", file=sys.stderr)
sys.exit(1)
)");
    PythonProcessPredictor predictor(QStringLiteral("python3"), script);

    Answer answer;
    run(predictor, {hour(18, 96, 120, 88, 37.2, 0.21)}, answer);
    QTRY_VERIFY_WITH_TIMEOUT(answer.isDone, 30000);

    QVERIFY(!answer.prediction.probability);
    QCOMPARE(answer.prediction.error,
             QStringLiteral("ModuleNotFoundError: No module named 'xgboost'"));
}

void PythonProcessPredictorTest::test_scriptThatHangsIsStoppedAtTheTimeLimit()
{
    QTemporaryDir directory;
    const QString script = writeScript(directory, "lento.py", "import time\ntime.sleep(30)\n");
    PythonProcessPredictor predictor(QStringLiteral("python3"), script, 500);

    Answer answer;
    run(predictor, {hour(18, 96, 120, 88, 37.2, 0.21)}, answer);
    QTRY_VERIFY_WITH_TIMEOUT(answer.isDone, 30000);

    QVERIFY(answer.prediction.error.contains(QStringLiteral("tempo limite")));
}

void PythonProcessPredictorTest::test_missingInterpreterIsAnError()
{
    PythonProcessPredictor predictor(
        QStringLiteral("/nao/existe/python3"), QStringLiteral("predict_shift.py")
    );

    Answer answer;
    run(predictor, {hour(18, 96, 120, 88, 37.2, 0.21)}, answer);
    QTRY_VERIFY_WITH_TIMEOUT(answer.isDone, 30000);

    QVERIFY(answer.prediction.error.startsWith(QStringLiteral("não iniciou")));
}

void PythonProcessPredictorTest::test_machineLearningPredictorAnswersTheExportedExample()
{
    // o script de verdade precisa de numpy, scipy e xgboost (os mesmos do treino)
    if(QProcess::execute(QStringLiteral("python3"),
                         {QStringLiteral("-c"), QStringLiteral("import xgboost")}) != 0)
    {
        QSKIP("python3 deste computador não tem xgboost");
    }
    PythonProcessPredictor predictor(
        QStringLiteral("python3"),
        QStringLiteral(MONITOR_NEWS2_SOURCE_DIR "/prediction/predict_shift.py")
    );

    // o exemplo do news2Predictor.py: t-1 e t
    Answer answer;
    run(predictor,
        {hour(18, 96, 125, 88, 37.2, 0.21), hour(23, 93, 108, 104, 38.1, 0.21)},
        answer);
    QTRY_VERIFY_WITH_TIMEOUT(answer.isDone, 30000);

    QVERIFY2(answer.prediction.error.isEmpty(), qPrintable(answer.prediction.error));
    QVERIFY(std::abs(*answer.prediction.probability - 0.8708950281143188) < 1e-9);
    QVERIFY(answer.prediction.isAlert);
}

QTEST_GUILESS_MAIN(PythonProcessPredictorTest)
#include "tst_pythonprocesspredictor.moc"

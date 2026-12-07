#include "infra/prediction/PythonProcessPredictor.h"

#include <QDebug>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTimer>

#include <array>
#include <memory>

namespace
{

// nomes dos sinais vitais no script, na ordem de ModelVital
constexpr std::array<const char*, ModelVitalCount> VitalNames = {
    "Resp", "O2Sat", "SBP", "HR", "Temp", "FiO2"
};

std::optional<ModelVital> vitalNamed(const QString& name)
{
    for(ModelVital vital : AllModelVitals)
    {
        if(name == QLatin1String(VitalNames[size_t(vital)]))
        {
            return vital;
        }
    }
    return std::nullopt;
}

DeteriorationPrediction failure(const QString& error)
{
    DeteriorationPrediction prediction;
    prediction.error = error;
    return prediction;
}

}

PythonProcessPredictor::PythonProcessPredictor(
    QString pythonExecutable,
    QString scriptPath,
    int timeoutMilliseconds,
    QObject* parent
)
    : QObject{parent}
    , m_pythonExecutable(std::move(pythonExecutable))
    , m_scriptPath(std::move(scriptPath))
    , m_timeoutMilliseconds(timeoutMilliseconds)
{
}

QByteArray PythonProcessPredictor::inputJson(const std::vector<HourlyVitals>& hours)
{
    QJsonArray readings;
    for(const HourlyVitals& hour : hours)
    {
        QJsonObject reading;
        for(ModelVital vital : AllModelVitals)
        {
            const std::optional<double>& value = hour[vital];
            reading.insert(
                QLatin1String(VitalNames[size_t(vital)]),
                value ? QJsonValue(*value) : QJsonValue(QJsonValue::Null)
            );
        }
        readings.append(reading);
    }
    return QJsonDocument(QJsonObject{{QStringLiteral("horas"), readings}})
        .toJson(QJsonDocument::Compact);
}

DeteriorationPrediction PythonProcessPredictor::parseOutput(const QByteArray& output)
{
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(output, &parseError);
    if(!document.isObject())
    {
        return failure(QStringLiteral("saída inválida do preditor: %1")
                           .arg(parseError.errorString()));
    }
    const QJsonObject result = document.object();
    DeteriorationPrediction prediction;
    const QJsonValue probability = result.value(QStringLiteral("probabilidade"));
    if(probability.isDouble())
    {
        prediction.probability = probability.toDouble();
    }
    prediction.isAlert = result.value(QStringLiteral("alerta")).toBool();
    prediction.alertThreshold = result.value(QStringLiteral("limiar")).toDouble();
    for(const QJsonValue& name : result.value(QStringLiteral("faltando")).toArray())
    {
        if(const std::optional<ModelVital> vital = vitalNamed(name.toString()))
        {
            prediction.missing.push_back(*vital);
        }
    }
    return prediction;
}

void PythonProcessPredictor::predict(const std::vector<HourlyVitals>& hours, Completion completion)
{
    auto* process = new QProcess(this);
    // a conclusão é chamada uma vez só, venha do término, da falha ao iniciar ou do tempo limite
    auto finish = std::make_shared<Completion>(std::move(completion));
    const auto complete = [process, finish](const DeteriorationPrediction& prediction) {
        if(!*finish)
        {
            return;
        }
        const Completion callback = std::move(*finish);
        *finish = nullptr;
        process->deleteLater();
        callback(prediction);
    };
    auto clock = std::make_shared<QElapsedTimer>();
    clock->start();

    connect(process, &QProcess::errorOccurred, this,
            [process, complete](QProcess::ProcessError error) {
        if(error == QProcess::FailedToStart)
        {
            complete(failure(QStringLiteral("não iniciou %1: %2")
                                 .arg(process->program(), process->errorString())));
        }
    });
    connect(process, &QProcess::finished, this,
            [process, complete, clock](int exitCode, QProcess::ExitStatus status) {
        if(status != QProcess::NormalExit || exitCode != 0)
        {
            const QString detail = QString::fromUtf8(process->readAllStandardError()).trimmed();
            complete(failure(detail.isEmpty()
                                 ? QStringLiteral("preditor terminou com código %1").arg(exitCode)
                                 : detail.section(QLatin1Char('\n'), -1)));
            return;
        }
        qInfo().noquote() << "predição: script respondeu em" << clock->elapsed() << "ms";
        complete(parseOutput(process->readAllStandardOutput()));
    });
    QTimer::singleShot(m_timeoutMilliseconds, process, [process, complete]() {
        if(process->state() != QProcess::NotRunning)
        {
            process->kill();
            complete(failure(QStringLiteral("preditor não respondeu no tempo limite")));
        }
    });

    process->start(m_pythonExecutable, {m_scriptPath});
    process->write(inputJson(hours));
    process->closeWriteChannel();
}

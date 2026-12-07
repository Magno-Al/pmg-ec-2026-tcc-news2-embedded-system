#pragma once

#include "domain/prediction/DeteriorationPredictor.h"

#include <QObject>
#include <QString>

// Roda o preditor do machine_learning (prediction/predict_shift.py, que usa o
// edge/news2Predictor.py sem alterações) num processo Python por execução: as horas do
// plantão vão em JSON pelo stdin, o resultado volta em JSON pelo stdout e o processo encerra.
// Não bloqueia a interface: a resposta chega pelo laço de eventos do Qt. Um processo que não
// termina no tempo limite é encerrado e a execução vira erro.
class PythonProcessPredictor : public QObject, public DeteriorationPredictor
{
    Q_OBJECT

public:
    PythonProcessPredictor(
        QString pythonExecutable,
        QString scriptPath,
        int timeoutMilliseconds = 120'000,
        QObject* parent = nullptr
    );

    void predict(const std::vector<HourlyVitals>& hours, Completion completion) override;

    // o JSON da entrada e a leitura da saída do script, separados para os testes
    static QByteArray inputJson(const std::vector<HourlyVitals>& hours);
    static DeteriorationPrediction parseOutput(const QByteArray& output);

private:
    QString m_pythonExecutable;
    QString m_scriptPath;
    int m_timeoutMilliseconds;
};

#pragma once

#include "application/monitoring/PpgProcessor.h"
#include "domain/ppg/PipelineVitalsEstimator.h"
#include "domain/ppg/PpgDecimator.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

class AcquisitionTrace;
class PpgSensor;

// Aquisição e cálculo do PPG. Roda numa thread própria, longe da thread da interface: a FIFO
// do MAX30102 guarda só 320 ms de amostras, e um travamento da interface (carga do QML,
// captura de tela) não pode atrasar a leitura. Na mesma thread, o pior atraso da leitura é uma
// janela do pipeline (~20 ms na Pi 3).
//
// Lê o sensor (PpgSensor) a cada 40 ms. As amostras na taxa do sensor (100 Hz no MAX30102) vão
// para o pipeline (MSPTD), que dá a FC; a média delas a 25 Hz vai para o PpgProcessor, que
// decide o contato do dedo, gera as curvas e calcula SpO₂ e FR (e a FC dos primeiros ~35 s,
// até a janela do pipeline fechar). Escolha pela comparação na BIDMC e no sensor real
// (comparativo.md): o pipeline erra menos a FC, e o PpgProcessor a FR, sem o falso 6–7 irpm das
// ondas de Mayer. As curvas vão para os LiveSignalBuffer a cada amostra e FC/SpO₂/FR são
// publicadas uma vez por segundo, com 0 quando ainda não há leitura. FC e FR são corrigidas
// pela taxa real do sensor (~1% abaixo da nominal no MAX30102). Sem amostras por 3 s, ou com
// falha de comunicação, o sensor é reaberto.
class PpgAcquisition : public QObject
{
    Q_OBJECT

public:
    // sensor e traço (opcional) precisam durar mais que a aquisição
    PpgAcquisition(PpgSensor& sensor, AcquisitionTrace* trace, QObject* parent = nullptr);
    // fecha o sensor (desliga os LEDs) na thread da aquisição
    ~PpgAcquisition() override;

public slots:
    void start();

signals:
    void pulseOximetryMeasured(int heartRate, int oxygenSaturation, int respiratoryRate);
    void fingerContactChanged(bool hasFingerContact);

private:
    void openSensor();
    void poll();
    void processSample(const PpgSample& sample);
    void publishReading();
    void onFingerContactChanged();
    void handleSensorFailure(const QString& reason);
    void trackSampleRate(size_t newSampleCount);
    double sampleRateCorrection() const;

    PpgSensor& m_sensor;
    AcquisitionTrace* m_trace;
    PpgDecimator m_decimator;
    QElapsedTimer m_sinceLastSample;
    PpgProcessor m_processor;
    PipelineVitalsEstimator m_heartRateEstimator;
    // último total de amostras perdidas já avisado no log
    uint64_t m_reportedLostSampleCount = 0;
    // taxa real: amostras (25 Hz) contadas desde o primeiro lote após abrir o sensor
    QElapsedTimer m_sampleRateClock;
    long m_samplesSinceFirstBatch = 0;
    // filhos deste objeto: vão junto para a thread de aquisição no moveToThread
    QTimer m_pollTimer{this};
    QTimer m_publishTimer{this};
    QTimer m_reconnectTimer{this};
};

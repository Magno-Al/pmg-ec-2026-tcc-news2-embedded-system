#include "application/acquisition/PpgAcquisition.h"

#include "application/acquisition/AcquisitionTrace.h"
#include "application/monitoring/LiveSignalBuffer.h"
#include "domain/ppg/PpgSensor.h"

#include <QDebug>

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace
{

constexpr int PollIntervalMilliseconds = 40;
constexpr int PublishIntervalMilliseconds = 1000;
constexpr int ReconnectIntervalMilliseconds = 2000;
// vigia: o barramento pode responder sem que a FIFO do chip receba amostras (chip reiniciado,
// por exemplo); sem amostra por 3 s, o sensor é reaberto e reconfigurado
constexpr int StalledSensorMilliseconds = 3000;
// O oscilador do MAX30102 fica ~1% abaixo da taxa nominal (24,7 Hz medidos contra 25), o que
// desloca FC e FR na mesma proporção. A taxa é medida pela inclinação amostras × tempo a partir
// do primeiro lote, o que elimina o atraso fixo entre a amostra e a leitura, e só é aplicada
// depois de 20 s de medição; ±5% é o limite de plausibilidade.
constexpr qint64 SampleRateMeasureMilliseconds = 20000;
constexpr double MaximumSampleRateCorrection = 0.05;

int roundedOrZero(std::optional<double> value)
{
    return value ? int(std::lround(*value)) : 0;
}

}

PpgAcquisition::PpgAcquisition(PpgSensor& sensor, AcquisitionTrace* trace, QObject* parent)
    : QObject{parent}
    , m_sensor(sensor)
    , m_trace(trace)
    , m_decimator(int(std::lround(sensor.sampleRateHz() / Ppg::SampleRateHz)))
    , m_heartRateEstimator(sensor.sampleRateHz(), PipelineVitalsEstimator::Outputs::HeartRateOnly)
{
    // a leitura a cada 40 ms tem só 320 ms de folga na FIFO do chip: sem a folga de ~5% do
    // timer padrão do Qt
    m_pollTimer.setTimerType(Qt::PreciseTimer);
    m_pollTimer.setInterval(PollIntervalMilliseconds);
    connect(&m_pollTimer, &QTimer::timeout, this, &PpgAcquisition::poll);
    m_publishTimer.setInterval(PublishIntervalMilliseconds);
    connect(&m_publishTimer, &QTimer::timeout, this, &PpgAcquisition::publishReading);
    m_reconnectTimer.setInterval(ReconnectIntervalMilliseconds);
    m_reconnectTimer.setSingleShot(true);
    connect(&m_reconnectTimer, &QTimer::timeout, this, &PpgAcquisition::openSensor);
}

PpgAcquisition::~PpgAcquisition()
{
    m_sensor.close();
}

void PpgAcquisition::start()
{
    LiveSignalBuffer::forChannel(LiveSignalBuffer::Channel::Plethysmography)
        .configure(Ppg::SampleRateHz);
    LiveSignalBuffer::forChannel(LiveSignalBuffer::Channel::Respiration)
        .configure(Ppg::RespirationSampleRateHz);
    emit fingerContactChanged(false);
    m_publishTimer.start();
    openSensor();
}

void PpgAcquisition::openSensor()
{
    if(!m_sensor.open())
    {
        qWarning().noquote() << m_sensor.name() + ':' << m_sensor.errorString()
                             << "- nova tentativa em 2 s";
        m_reconnectTimer.start();
        return;
    }
    // um bloco de média deixado por uma conexão anterior não continua este sinal
    m_decimator.reset();
    m_processor = PpgProcessor();
    m_sinceLastSample.start();
    m_sampleRateClock.invalidate();
    m_samplesSinceFirstBatch = 0;
    qInfo().noquote() << m_sensor.name() + ':' << m_sensor.sampleRateHz()
                      << "amostras/s, leitura a cada 40 ms";
    m_pollTimer.start();
}

void PpgAcquisition::poll()
{
    std::vector<PpgSample> fullRateSamples;
    const bool isHealthy = m_sensor.readAvailableSamples(fullRateSamples);
    std::vector<PpgSample> samples;
    for(const PpgSample& sample : fullRateSamples)
    {
        m_decimator.add(sample, samples);
    }
    if(!samples.empty())
    {
        m_sinceLastSample.restart();
        trackSampleRate(samples.size());
    }
    if(m_sensor.lostSampleCount() > m_reportedLostSampleCount)
    {
        qWarning().noquote() << m_sensor.name() + ": amostras descartadas pelo sensor:"
                             << m_sensor.lostSampleCount() - m_reportedLostSampleCount
                             << "(total" << m_sensor.lostSampleCount() << ")";
        m_reportedLostSampleCount = m_sensor.lostSampleCount();
    }

    for(const PpgSample& sample : samples)
    {
        processSample(sample);
    }
    if(m_processor.hasFingerContact())
    {
        for(const PpgSample& sample : fullRateSamples)
        {
            m_heartRateEstimator.addSample(sample);
        }
    }

    if(!isHealthy)
    {
        handleSensorFailure(m_sensor.errorString());
    }
}

void PpgAcquisition::processSample(const PpgSample& sample)
{
    const PpgProcessor::Output output = m_processor.addSample(sample);
    if(output.hasFingerContactChanged)
    {
        onFingerContactChanged();
    }
    if(output.plethysmographyDisplay)
    {
        LiveSignalBuffer::forChannel(LiveSignalBuffer::Channel::Plethysmography)
            .append(*output.plethysmographyDisplay);
    }
    for(double respirationValue : output.respirationDisplay)
    {
        LiveSignalBuffer::forChannel(LiveSignalBuffer::Channel::Respiration)
            .append(respirationValue);
    }
    if(m_trace)
    {
        m_trace->recordSample(
            sample,
            m_processor.hasFingerContact(),
            output.plethysmographyDisplay,
            output.respirationDisplay
        );
    }
}

void PpgAcquisition::trackSampleRate(size_t newSampleCount)
{
    if(!m_sampleRateClock.isValid())
    {
        m_sampleRateClock.start();
        return;
    }
    m_samplesSinceFirstBatch += long(newSampleCount);
}

double PpgAcquisition::sampleRateCorrection() const
{
    if(!m_sampleRateClock.isValid()
       || m_sampleRateClock.elapsed() < SampleRateMeasureMilliseconds)
    {
        return 1.0;
    }
    const double measuredRateHz =
        m_samplesSinceFirstBatch / (m_sampleRateClock.elapsed() / 1000.0);
    const double correction = measuredRateHz / Ppg::SampleRateHz;
    return std::clamp(
        correction, 1.0 - MaximumSampleRateCorrection, 1.0 + MaximumSampleRateCorrection
    );
}

void PpgAcquisition::handleSensorFailure(const QString& reason)
{
    qWarning().noquote() << m_sensor.name() + ':' << reason << "- reconectando";
    m_pollTimer.stop();
    m_sensor.close();
    if(m_processor.hasFingerContact())
    {
        m_processor = PpgProcessor();
        emit fingerContactChanged(false);
    }
    m_reconnectTimer.start();
}

void PpgAcquisition::publishReading()
{
    if(m_sensor.isOpen() && m_sinceLastSample.elapsed() > StalledSensorMilliseconds)
    {
        handleSensorFailure(QStringLiteral("nenhuma amostra há 3 s"));
        return;
    }
    if(!m_processor.hasFingerContact())
    {
        return;
    }
    std::optional<double> heartRate;
    if(const auto value = m_processor.heartRate())
    {
        heartRate = *value;
    }
    // a FC do pipeline na taxa do sensor substitui a do PpgProcessor assim que fecha (~35 s
    // de contato)
    if(const auto precise = m_heartRateEstimator.preciseHeartRate())
    {
        heartRate = precise;
    }
    std::optional<double> respiratoryRate;
    if(const auto value = m_processor.respiratoryRate())
    {
        respiratoryRate = *value;
    }
    const double correction = sampleRateCorrection();
    if(heartRate)
    {
        *heartRate *= correction;
    }
    if(respiratoryRate)
    {
        *respiratoryRate *= correction;
    }
    const int oxygenSaturation = m_processor.oxygenSaturation().value_or(0);
    emit pulseOximetryMeasured(
        roundedOrZero(heartRate), oxygenSaturation, roundedOrZero(respiratoryRate)
    );
    if(m_trace)
    {
        m_trace->recordPublication({
            roundedOrZero(heartRate),
            oxygenSaturation,
            roundedOrZero(respiratoryRate),
            m_processor.heartRate().value_or(0),
            m_heartRateEstimator.preciseHeartRate().value_or(0.0),
            m_processor.respiratoryRate().value_or(0),
            correction,
            m_sensor.lostSampleCount()
        });
    }
}

void PpgAcquisition::onFingerContactChanged()
{
    const bool hasFingerContact = m_processor.hasFingerContact();
    m_heartRateEstimator.reset();
    emit fingerContactChanged(hasFingerContact);
    if(hasFingerContact)
    {
        // a curva começa a andar já no contato, antes da primeira FC fechar
        publishReading();
        m_publishTimer.start();
    }
}

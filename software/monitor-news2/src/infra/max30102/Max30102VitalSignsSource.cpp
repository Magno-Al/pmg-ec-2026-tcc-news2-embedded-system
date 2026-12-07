#include "infra/max30102/Max30102VitalSignsSource.h"

#include "application/acquisition/PpgAcquisition.h"
#include "infra/trace/CsvAcquisitionTrace.h"

#include <QDebug>
#include <QMetaObject>

namespace
{

std::unique_ptr<AcquisitionTrace> traceFromEnvironment()
{
    const QString path = qEnvironmentVariable("MONITOR_NEWS2_TRACE");
    if(path.isEmpty())
    {
        return nullptr;
    }
    std::unique_ptr<AcquisitionTrace> trace = CsvAcquisitionTrace::open(path);
    if(trace)
    {
        qInfo().noquote() << "traço em" << path;
    }
    return trace;
}

}

Max30102VitalSignsSource::Max30102VitalSignsSource(QObject* parent)
    : VitalSignsSource{parent}
    , m_trace(traceFromEnvironment())
    , m_acquisition(new PpgAcquisition(m_sensor, m_trace.get()))
{
    m_acquisitionThread.setObjectName(QStringLiteral("max30102"));
    m_acquisition->moveToThread(&m_acquisitionThread);
    connect(
        &m_acquisitionThread, &QThread::finished,
        m_acquisition, &QObject::deleteLater
    );
    connect(
        m_acquisition, &PpgAcquisition::pulseOximetryMeasured,
        this, &VitalSignsSource::pulseOximetryMeasured
    );
    connect(
        m_acquisition, &PpgAcquisition::fingerContactChanged,
        this, &VitalSignsSource::fingerContactChanged
    );
    connect(
        &m_thermometer, &Ds18b20Thermometer::temperatureMeasured,
        this, &VitalSignsSource::temperatureMeasured
    );
}

Max30102VitalSignsSource::~Max30102VitalSignsSource()
{
    // sem start() a thread nunca roda e o finished que apagaria a aquisição não chega
    if(!m_acquisitionThread.isRunning() && !m_acquisitionThread.isFinished())
    {
        delete m_acquisition;
        return;
    }
    m_acquisitionThread.quit();
    m_acquisitionThread.wait();
}

void Max30102VitalSignsSource::start()
{
    if(m_acquisitionThread.isRunning())
    {
        return;
    }
    m_acquisitionThread.start();
    QMetaObject::invokeMethod(m_acquisition, &PpgAcquisition::start, Qt::QueuedConnection);
    m_thermometer.start();
}

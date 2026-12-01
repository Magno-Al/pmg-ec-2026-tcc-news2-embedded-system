#include "infra/trace/CsvAcquisitionTrace.h"

#include <QStringList>

std::unique_ptr<CsvAcquisitionTrace> CsvAcquisitionTrace::open(const QString& path)
{
    auto file = std::make_unique<QFile>(path);
    if(!file->open(QIODevice::WriteOnly | QIODevice::Text))
    {
        return nullptr;
    }
    return std::unique_ptr<CsvAcquisitionTrace>(new CsvAcquisitionTrace(std::move(file)));
}

CsvAcquisitionTrace::CsvAcquisitionTrace(std::unique_ptr<QFile> file)
    : m_file(std::move(file))
    , m_stream(m_file.get())
{
    m_stream << "tipo,ms,a,b,c,d,e,f,g,h\n"
             << "# s,ms,red,ir,contato,curva_pleth,curva_resp(;)\n"
             << "# p,ms,fc,spo2,fr,fc_processor,fc_pipeline,fr_bruta,correcao,"
                "amostras_perdidas\n";
    m_clock.start();
}

void CsvAcquisitionTrace::recordSample(
    const PpgSample& sample,
    bool hasFingerContact,
    std::optional<double> plethysmographyDisplay,
    const std::vector<double>& respirationDisplay
)
{
    QStringList respiration;
    for(double value : respirationDisplay)
    {
        respiration << QString::number(value, 'f', 3);
    }
    m_stream << "s," << m_clock.elapsed() << ',' << sample.red << ',' << sample.infrared << ','
             << int(hasFingerContact) << ','
             << (plethysmographyDisplay ? QString::number(*plethysmographyDisplay, 'f', 3)
                                        : QString())
             << ',' << respiration.join(';') << '\n';
}

void CsvAcquisitionTrace::recordPublication(const Publication& publication)
{
    m_stream << "p," << m_clock.elapsed() << ',' << publication.heartRate << ','
             << publication.oxygenSaturation << ',' << publication.respiratoryRate << ','
             << publication.processorHeartRate << ',' << publication.pipelineHeartRate << ','
             << publication.rawRespiratoryRate << ',' << publication.sampleRateCorrection << ','
             << publication.lostSampleCount << '\n';
    m_stream.flush();
}

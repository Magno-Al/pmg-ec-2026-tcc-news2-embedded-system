#pragma once

#include "application/acquisition/AcquisitionTrace.h"

#include <QElapsedTimer>
#include <QFile>
#include <QTextStream>

#include <memory>

// Traço da aquisição num CSV, com o tempo em ms desde a abertura:
//   s,ms,red,ir,contato,curva_pleth,curva_resp(;)  — cada amostra de 25 Hz
//   p,ms,fc,spo2,fr,fc_processor,fc_pipeline,fr_bruta,correcao,amostras_perdidas  — publicação
class CsvAcquisitionTrace : public AcquisitionTrace
{
public:
    // nulo quando o arquivo não abre
    static std::unique_ptr<CsvAcquisitionTrace> open(const QString& path);

    void recordSample(
        const PpgSample& sample,
        bool hasFingerContact,
        std::optional<double> plethysmographyDisplay,
        const std::vector<double>& respirationDisplay
    ) override;
    void recordPublication(const Publication& publication) override;

private:
    explicit CsvAcquisitionTrace(std::unique_ptr<QFile> file);

    std::unique_ptr<QFile> m_file;
    QTextStream m_stream;
    QElapsedTimer m_clock;
};

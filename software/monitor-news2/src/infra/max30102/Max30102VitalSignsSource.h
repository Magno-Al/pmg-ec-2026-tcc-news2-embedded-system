#pragma once

#include "application/acquisition/AcquisitionTrace.h"
#include "domain/vital-signs/VitalSignsSource.h"
#include "infra/ds18b20/Ds18b20Thermometer.h"
#include "infra/max30102/Max30102.h"

#include <QThread>

#include <memory>

class PpgAcquisition;

// Fonte de sinais vitais do equipamento, na thread principal: monta o MAX30102 com a
// PpgAcquisition na thread "max30102" e o DS18B20. O PPG (FC, SpO₂, FR, contato do dedo e
// curvas) vem da PpgAcquisition; a temperatura vem do DS18B20
// (Ds18b20Thermometer), a cada 10 s, na thread dele, independente do dedo. Os sinais das duas
// threads chegam aqui enfileirados pelo Qt e seguem para o MonitorController na thread principal.
class Max30102VitalSignsSource : public VitalSignsSource
{
    Q_OBJECT

public:
    explicit Max30102VitalSignsSource(QObject* parent = nullptr);
    // para a thread de aquisição e espera ela terminar: o sensor é fechado lá
    ~Max30102VitalSignsSource() override;

    void start() override;

private:
    Max30102 m_sensor;
    // com MONITOR_NEWS2_TRACE=<arquivo>, a aquisição grava o traço de depuração nele
    std::unique_ptr<AcquisitionTrace> m_trace;
    QThread m_acquisitionThread;
    // sem pai: pertence à thread de aquisição e é apagado quando ela termina
    PpgAcquisition* m_acquisition;
    Ds18b20Thermometer m_thermometer;
};

#pragma once

#include "domain/news2/News2Score.h"
#include "domain/vital-signs/TrendTracker.h"
#include "domain/vital-signs/VitalSigns.h"

#include <QtGlobal>

#include <optional>

// Estado ao vivo dos sinais medidos: a última leitura do oxímetro (FC, SpO₂, FR, com 0 para
// "ainda sem leitura"), a temperatura, o contato do dedo e a tendência de cada sinal óptico.
//
// Cada contato do dedo começa com 1 min de medição em que nenhuma leitura vale: os cálculos do
// PPG precisam da janela cheia (a FC do pipeline fecha em ~35 s, a FR em ~40 s) e o DS18B20
// leva ~1 min para chegar à temperatura da pele. As leituras desse minuto são descartadas, e
// todos os valores aparecem juntos ao fim dele. A temperatura vale a partir da primeira
// estabilização e continua valendo se o dedo sair (o sensor é outro).
class VitalSignsMonitor
{
public:
    static constexpr qint64 StabilizationMilliseconds = 60'000;

    struct OpticalReading
    {
        int heartRate = 0;
        int oxygenSaturation = 0;
        int respiratoryRate = 0;
        qint64 at = 0;
    };

    enum class ContactChange
    {
        Unchanged,
        // primeira notícia do sensor antes de qualquer leitura: só aguarda, sem alarme
        Initial,
        Lost,
        Reconnected
    };

    VitalSignsMonitor();

    // false quando a leitura cai no minuto de medição e é descartada
    bool recordPulseOximetry(int heartRate, int oxygenSaturation, int respiratoryRate, qint64 now);
    void recordTemperature(double celsius);
    ContactChange recordFingerContact(bool hasFingerContact, qint64 now);

    bool hasFingerContact() const { return m_hasFingerContact; }
    // dedo no sensor e já com leitura
    bool hasOpticalReading() const { return m_hasFingerContact && m_lastOptical.has_value(); }
    // dedo no sensor, ainda no minuto de medição
    bool isMeasuring() const { return m_hasFingerContact && !m_lastOptical; }
    // quando o minuto de medição termina; vazio sem contato (ou antes da primeira leitura de uma
    // fonte que não avisa o contato)
    std::optional<qint64> measuringUntil() const;
    // já houve um minuto de medição completo desde que o monitor ligou
    bool hasStabilized() const { return m_hasStabilized; }
    // ainda não houve leitura desde que o monitor ligou
    bool isWaitingForFinger() const { return !m_hasFingerContact && !m_hasEverHadContact; }
    // havia leitura e o dedo saiu
    bool isContactLost() const { return !m_hasFingerContact && m_hasEverHadContact; }
    qint64 contactLostAt() const { return m_contactLostAt; }

    const std::optional<OpticalReading>& lastOptical() const { return m_lastOptical; }
    // vazia até a primeira estabilização
    std::optional<double> temperature() const;

    const TrendTracker& heartRateTrend() const { return m_heartRateTrend; }
    const TrendTracker& oxygenSaturationTrend() const { return m_oxygenSaturationTrend; }
    const TrendTracker& respiratoryRateTrend() const { return m_respiratoryRateTrend; }

    // FC, SpO₂ e FR só com o dedo no sensor; temperatura sempre que houver
    void fillNews2Inputs(News2::Inputs& inputs) const;
    VitalSample sample(qint64 now) const;

private:
    std::optional<OpticalReading> m_lastOptical;
    std::optional<double> m_temperature;
    // começa como "com contato": a fonte real avisa a ausência do dedo ao iniciar, e a
    // simulada nunca avisa
    bool m_hasFingerContact = true;
    bool m_hasEverHadContact = false;
    qint64 m_contactLostAt = 0;
    std::optional<qint64> m_contactStartedAt;
    bool m_hasStabilized = false;
    TrendTracker m_heartRateTrend;
    TrendTracker m_oxygenSaturationTrend;
    TrendTracker m_respiratoryRateTrend;
};

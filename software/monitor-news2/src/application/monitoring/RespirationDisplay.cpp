#include "application/monitoring/RespirationDisplay.h"

#include "domain/ppg/PpgSample.h"

#include <algorithm>
#include <cmath>

namespace
{

constexpr double AttackSeconds = 1.5;
constexpr double ReleaseSeconds = 10.0;
constexpr double Headroom = 1.4;
constexpr int64_t WarmupSamples = 50;

}

RespirationDisplay::RespirationDisplay()
    : m_highPass{
          Biquad::highPass(0.1, Ppg::RespirationSampleRateHz),
          Biquad::highPass(0.1, Ppg::RespirationSampleRateHz)
      }
    , m_lowPass{
          Biquad::lowPass(0.5, Ppg::RespirationSampleRateHz),
          Biquad::lowPass(0.5, Ppg::RespirationSampleRateHz)
      }
{
}

double RespirationDisplay::value(double invertedBaseline)
{
    if(!m_isPrimed)
    {
        // a 1ª seção parte no nível do sinal; a 2ª recebe a saída da 1ª, que já é zero
        m_highPass[0].settle(invertedBaseline);
        m_isPrimed = true;
    }
    double filtered = m_highPass[1].process(m_highPass[0].process(invertedBaseline));
    filtered = m_lowPass[1].process(m_lowPass[0].process(filtered));

    ++m_sampleCount;
    if(m_sampleCount <= WarmupSamples)
    {
        // o envelope parte do maior |x| do aquecimento, para não começar com ganho exagerado
        m_envelope = std::max(m_envelope, std::fabs(filtered));
        return 0.5;
    }
    const double magnitude = std::fabs(filtered);
    if(magnitude > m_envelope)
    {
        const double attack = 1.0 - std::exp(-1.0 / (AttackSeconds * Ppg::RespirationSampleRateHz));
        m_envelope += attack * (magnitude - m_envelope);
    }
    else
    {
        m_envelope *= std::exp(-1.0 / (ReleaseSeconds * Ppg::RespirationSampleRateHz));
    }
    if(m_envelope <= 1e-9)
    {
        return 0.5;
    }
    const double scaled = 0.42 * filtered / (Headroom * m_envelope);
    return std::clamp(0.5 + scaled, 0.03, 0.97);
}

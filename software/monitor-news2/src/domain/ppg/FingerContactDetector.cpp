#include "domain/ppg/FingerContactDetector.h"

namespace
{

constexpr uint32_t FingerOnThreshold = 50000;
constexpr uint32_t FingerOffThreshold = 30000;
constexpr int ContactConfirmSamples = 12;
constexpr int LossConfirmSamples = 8;

}

bool FingerContactDetector::update(uint32_t infrared)
{
    const bool looksLikeContact = m_hasContact ? infrared >= FingerOffThreshold
                                               : infrared > FingerOnThreshold;
    if(looksLikeContact == m_hasContact)
    {
        m_candidateCount = 0;
        return false;
    }
    ++m_candidateCount;
    const int requiredCount = m_hasContact ? LossConfirmSamples : ContactConfirmSamples;
    if(m_candidateCount < requiredCount)
    {
        return false;
    }
    m_hasContact = !m_hasContact;
    m_candidateCount = 0;
    return true;
}

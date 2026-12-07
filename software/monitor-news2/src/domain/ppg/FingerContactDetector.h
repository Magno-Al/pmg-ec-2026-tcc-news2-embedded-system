#pragma once

#include <cstdint>

// Contato do dedo pelo IR: com o dedo encostado o IR fica na casa de 10⁵ contagens; sem dedo,
// abaixo de 10³. Histerese entre os limiares de entrada e saída e algumas amostras de
// confirmação evitam que o dedo apoiado de leve fique alternando o estado.
class FingerContactDetector
{
public:
    // true quando o estado de contato mudou com esta amostra
    bool update(uint32_t infrared);

    bool hasContact() const { return m_hasContact; }

private:
    bool m_hasContact = false;
    int m_candidateCount = 0;
};

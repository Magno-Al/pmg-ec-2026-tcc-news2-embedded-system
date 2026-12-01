#pragma once

#include <deque>
#include <optional>

// FC pelos intervalos entre batimentos: média dos últimos 8 que estão a até 25% da mediana, o
// que descarta batimento perdido ou contado em dobro.
class HeartRateEstimator
{
public:
    void addInterval(double intervalSeconds);

    // mediana dos intervalos recentes; vazio enquanto há menos de 3
    std::optional<double> typicalIntervalSeconds() const;
    std::optional<int> heartRate() const;

private:
    std::deque<double> m_intervals;
};

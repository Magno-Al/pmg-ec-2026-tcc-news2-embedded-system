#include "application/monitoring/PlethysmographyDisplay.h"

#include <algorithm>

namespace
{

constexpr size_t WindowSamples = 50;

}

double PlethysmographyDisplay::value(double filteredInfrared)
{
    m_recent.push_back(filteredInfrared);
    if(m_recent.size() > WindowSamples)
    {
        m_recent.pop_front();
    }
    const auto [lowest, highest] = std::minmax_element(m_recent.begin(), m_recent.end());
    const double range = *highest - *lowest;
    if(range <= 1e-9)
    {
        return 0.5;
    }
    return 0.1 + 0.8 * (filteredInfrared - *lowest) / range;
}

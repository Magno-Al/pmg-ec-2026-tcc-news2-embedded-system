#include "domain/prediction/VitalsBlockAggregator.h"

#include "domain/ppg/Statistics.h"

void VitalsBlockAggregator::add(ModelVital vital, double value)
{
    m_readings[size_t(vital)].push_back(value);
}

VitalsBlock VitalsBlockAggregator::close(qint64 blockStart)
{
    VitalsBlock block;
    block.start = blockStart;
    for(ModelVital vital : AllModelVitals)
    {
        std::vector<double>& readings = m_readings[size_t(vital)];
        if(!readings.empty())
        {
            block[vital] = Statistics::median(readings);
        }
        readings.clear();
    }
    return block;
}

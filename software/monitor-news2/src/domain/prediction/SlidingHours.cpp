#include "domain/prediction/SlidingHours.h"

#include "domain/ppg/Statistics.h"

#include <algorithm>

namespace
{

// O que foi medido antes da hora mais antiga (o começo do plantão que não fecha uma hora
// inteira) não chega ao preditor. Para o forward-fill dele continuar a partir desse valor, a
// hora mais antiga recebe o último valor medido antes dela em cada sinal vital que ela não tem.
void carryEarlierValues(const std::vector<VitalsBlock>& blocks, HourlyVitals& oldestHour)
{
    for(ModelVital vital : AllModelVitals)
    {
        if(oldestHour[vital])
        {
            continue;
        }
        for(const VitalsBlock& block : blocks)
        {
            if(block.start < oldestHour.hourStart && block[vital])
            {
                oldestHour[vital] = block[vital];
            }
        }
    }
}

}

std::vector<HourlyVitals> SlidingHours::endingAt(
    const std::vector<VitalsBlock>& blocks,
    qint64 shiftStartedAt,
    qint64 end
)
{
    const qint64 completeHours = std::max<qint64>(0, (end - shiftStartedAt) / HourMilliseconds);
    std::vector<HourlyVitals> hours;
    hours.reserve(size_t(completeHours));
    for(qint64 hoursBack = completeHours; hoursBack >= 1; --hoursBack)
    {
        HourlyVitals hour;
        hour.hourStart = end - hoursBack * HourMilliseconds;
        const qint64 hourEnd = hour.hourStart + HourMilliseconds;
        for(ModelVital vital : AllModelVitals)
        {
            std::vector<double> blockMedians;
            for(const VitalsBlock& block : blocks)
            {
                if(block.start >= hour.hourStart && block.start < hourEnd && block[vital])
                {
                    blockMedians.push_back(*block[vital]);
                }
            }
            if(!blockMedians.empty())
            {
                hour[vital] = Statistics::median(blockMedians);
            }
        }
        hours.push_back(hour);
    }
    if(!hours.empty())
    {
        carryEarlierValues(blocks, hours.front());
    }
    return hours;
}

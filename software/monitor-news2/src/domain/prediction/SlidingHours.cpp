#include "domain/prediction/SlidingHours.h"

#include "domain/ppg/Statistics.h"

#include <algorithm>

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
    return hours;
}

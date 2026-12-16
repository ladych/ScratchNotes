#include "engine/CallbackLoad.h"

#include <algorithm>

namespace snotes::engine
{

void CallbackLoad::prepare(double sampleRate) noexcept
{
    sampleRate_.store(sampleRate);
    late_.store(0);
    mean_.store(-1.0);
    peak_.store(-1.0);
    windowBusy_ = 0.0;
    windowBudget_ = 0.0;
    windowPeak_ = 0.0;
}

void CallbackLoad::add(double elapsedSeconds, int numSamples) noexcept
{
    const double sampleRate = sampleRate_.load();
    if (sampleRate <= 0.0 || numSamples <= 0)
        return;
    const double budget = numSamples / sampleRate;
    if (elapsedSeconds > budget)
        late_.fetch_add(1);
    windowBusy_ += elapsedSeconds;
    windowBudget_ += budget;
    windowPeak_ = std::max(windowPeak_, elapsedSeconds / budget);
    if (windowBudget_ < kWindowSeconds)
        return;
    mean_.store(windowBusy_ / windowBudget_);
    peak_.store(windowPeak_);
    windowBusy_ = 0.0;
    windowBudget_ = 0.0;
    windowPeak_ = 0.0;
}

} // namespace snotes::engine

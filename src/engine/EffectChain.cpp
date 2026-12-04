#include "engine/EffectChain.h"

#include <utility>

namespace snotes::engine
{

EffectChain::EffectChain(std::vector<std::shared_ptr<AudioEffect>> effects) : effects_(std::move(effects))
{
    std::erase(effects_, nullptr);
    for (const auto& effect : effects_)
        latency_ += effect->latencySamples();
}

void EffectChain::prepare(double sampleRate)
{
    // An effect may report another latency at another sample rate.
    latency_ = 0;
    for (const auto& effect : effects_)
    {
        effect->prepare(sampleRate, kMaxBlockSize);
        latency_ += effect->latencySamples();
    }
}

void EffectChain::process(float* left, float* right, int numSamples) noexcept
{
    for (const auto& effect : effects_)
        effect->process(left, right, numSamples);
}

} // namespace snotes::engine

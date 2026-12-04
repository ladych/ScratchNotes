#pragma once

#include "engine/AudioEffect.h"

#include <vector>

namespace snotes::engine
{

/// Multiplies the left channel by `leftGain` and the right one by `rightGain`, and records its calls.
class FakeEffect : public AudioEffect
{
public:
    explicit FakeEffect(float leftGain = 1.0F, float rightGain = 1.0F, int latency = 0)
        : leftGain_(leftGain), rightGain_(rightGain), latency_(latency)
    {
    }

    void prepare(double sampleRate, int maxBlockSize) override
    {
        preparedRate = sampleRate;
        preparedBlockSize = maxBlockSize;
        if (latencyAfterPrepare >= 0)
            latency_ = latencyAfterPrepare;
    }

    void process(float* left, float* right, int numSamples) noexcept override
    {
        blockSizes.push_back(numSamples);
        for (int sample = 0; sample < numSamples; ++sample)
        {
            left[sample] *= leftGain_;
            right[sample] *= rightGain_;
        }
    }

    [[nodiscard]] int latencySamples() const noexcept override { return latency_; }

    double preparedRate = 0.0;
    int preparedBlockSize = 0;
    /// The latency the effect reports after prepare(), -1 for unchanged.
    int latencyAfterPrepare = -1;
    std::vector<int> blockSizes;

private:
    float leftGain_;
    float rightGain_;
    int latency_;
};

} // namespace snotes::engine

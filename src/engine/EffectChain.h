#pragma once

#include "engine/AudioEffect.h"

#include <memory>
#include <vector>

namespace snotes::engine
{

/// The effects a voice plays through, in order (F-FX-01). Built on the GUI thread for each snapshot from the
/// effects that are not bypassed; the effects themselves live longer and are shared by the snapshots, which
/// the audio thread reads one at a time, so an effect is never processed twice at once.
class EffectChain
{
public:
    /// The largest block process() gets; the mixer cuts longer blocks into pieces of this size.
    static constexpr int kMaxBlockSize = 512;

    /// Null entries are left out. The latency is taken now, on the GUI thread.
    explicit EffectChain(std::vector<std::shared_ptr<AudioEffect>> effects);

    /// Driver thread before the device starts (AudioEngine::prepare); takes the latencies again.
    void prepare(double sampleRate);
    /// Audio thread: runs the two channels through every effect in order, at most kMaxBlockSize samples.
    void process(float* left, float* right, int numSamples) noexcept;
    /// Sum of the effects' latencies when the chain was built or last prepared (F-FX-03).
    [[nodiscard]] int latencySamples() const noexcept { return latency_; }
    [[nodiscard]] bool empty() const noexcept { return effects_.empty(); }

private:
    std::vector<std::shared_ptr<AudioEffect>> effects_;
    int latency_ = 0;
};

} // namespace snotes::engine

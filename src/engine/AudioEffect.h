#pragma once

namespace snotes::engine
{

/// One effect of a voice's effect chain (F-FX-01), e.g. a VST3 plugin. Behind an interface, so the engine
/// and its tests need no plugin format (E-04).
class AudioEffect
{
public:
    virtual ~AudioEffect() = default;

    /// GUI thread, or the driver thread before the device starts: the sample rate and the largest block
    /// process() gets. The audio thread does not process the effect meanwhile.
    virtual void prepare(double sampleRate, int maxBlockSize) = 0;
    /// Audio thread: processes the two channels in place. No allocation, no lock (Q-04).
    virtual void process(float* left, float* right, int numSamples) noexcept = 0;
    /// The delay the effect adds, in samples (F-FX-03).
    [[nodiscard]] virtual int latencySamples() const noexcept = 0;

protected:
    AudioEffect() = default;
    AudioEffect(const AudioEffect&) = default;
    AudioEffect(AudioEffect&&) = default;
    AudioEffect& operator=(const AudioEffect&) = default;
    AudioEffect& operator=(AudioEffect&&) = default;
};

} // namespace snotes::engine

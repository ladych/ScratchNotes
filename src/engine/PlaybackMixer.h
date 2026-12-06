#pragma once

#include "engine/ProjectSnapshot.h"

#include <array>
#include <cstdint>

namespace snotes::engine
{

/// Mixes the voices into the outputs on the audio thread (F-WI-02, F-WI-03, F-WI-06): the takes of every
/// audible voice at their place in the song, and the inputs of the monitored voices, each signal (DI and
/// processed) as the snapshot says it is heard. Every voice plays on all outputs. A signal with an effect
/// chain (F-FX-02) plays its take and its monitored input through the chain instead, in stereo: left on the
/// even outputs, right on the odd ones. No allocation, no lock (Q-04).
class PlaybackMixer
{
public:
    static constexpr int kChunk = EffectChain::kMaxBlockSize;

    /// Adds the takes from song position `position` on. A take recorded from song sample S with latency L
    /// plays from S - L: what was played to the heard playback lands where it was heard (F-WI-05). While the
    /// snapshot plays the transcription, the voices play their notes instead (F-NA-05). Signals with an
    /// effect chain are left to renderEffects() unless the transcription plays.
    void renderTakes(const ProjectSnapshot& snapshot,
                     std::int64_t position,
                     float* const* outputs,
                     int numOutputs,
                     int numSamples) noexcept;
    /// Adds the monitored inputs of every voice. Inputs of signals with an effect chain are left to
    /// renderEffects().
    static void renderMonitoring(const ProjectSnapshot& snapshot,
                                 const float* const* inputs,
                                 int numInputs,
                                 float* const* outputs,
                                 int numOutputs,
                                 int numSamples) noexcept;

    /// Runs every signal with an effect chain (F-FX-02): its take while `playing` (unless the transcription
    /// plays or the voice is not audible) and its monitored input, summed into the chain. The take is read
    /// ahead by the chain's latency, so it still lands where it was played (F-FX-03). The chain runs while
    /// the voice is silent too, so reverb and delay tails ring out.
    void renderEffects(const ProjectSnapshot& snapshot,
                       bool playing,
                       std::int64_t position,
                       const float* const* inputs,
                       int numInputs,
                       float* const* outputs,
                       int numOutputs,
                       int numSamples) noexcept;

private:
    /// What runs into the chain of one signal in one block.
    struct EffectSources
    {
        /// Null while the take does not play.
        const TakeAudio* take = nullptr;
        /// Song sample at which the take is read from its start, ahead by the chain's latency.
        std::int64_t takeStart = 0;
        /// The monitored input, else null.
        const float* monitored = nullptr;
        float gain = 1.0F;
        bool heard = false;
    };

    /// Where one block goes.
    struct Destination
    {
        float* const* outputs = nullptr;
        int numOutputs = 0;
    };

    [[nodiscard]] static bool hasChain(const SignalSnapshot& signal) noexcept;
    [[nodiscard]] static const float*
    monitoredInput(const SignalSnapshot& signal, const float* const* inputs, int numInputs) noexcept;
    void renderTake(const VoiceSnapshot& voice,
                    const SignalSnapshot& signal,
                    float gain,
                    std::int64_t position,
                    Destination destination,
                    int numSamples) noexcept;
    void renderEffectSignal(const ProjectSnapshot& snapshot,
                            const VoiceSnapshot& voice,
                            const SignalSnapshot& signal,
                            bool playing,
                            std::int64_t position,
                            const float* const* inputs,
                            int numInputs,
                            Destination destination,
                            int numSamples) noexcept;
    void renderEffectChunk(EffectChain& chain,
                           const EffectSources& sources,
                           std::int64_t position,
                           int offset,
                           int count,
                           Destination destination) noexcept;
    static void add(const float* source, float gain, Destination destination, int offset, int count) noexcept;

    std::array<float, kChunk> scratch_{};
    std::array<float, kChunk> right_{};
};

} // namespace snotes::engine

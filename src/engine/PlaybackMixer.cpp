#include "engine/PlaybackMixer.h"

#include <algorithm>
#include <cstddef>

namespace snotes::engine
{

void PlaybackMixer::renderTakes(const ProjectSnapshot& snapshot,
                                std::int64_t position,
                                float* const* outputs,
                                int numOutputs,
                                int numSamples) noexcept
{
    for (const auto& voice : snapshot.voices)
    {
        if (!voice.audible)
            continue;
        const float gain = voice.gain * snapshot.masterGain;
        if (snapshot.playsTranscription)
        {
            if (voice.notes)
                NoteSynth::render(
                    *voice.notes, snapshot.sampleRate, position, gain, outputs, numOutputs, numSamples);
            continue;
        }
        if (!voice.audio || hasChain(voice))
            continue;
        const std::int64_t start = voice.takeStartSample - voice.takeLatencyOffsetSamples;
        for (int offset = 0; offset < numSamples; offset += kChunk)
        {
            const int count = std::min(kChunk, numSamples - offset);
            voice.audio->read(position + offset - start, count, scratch_.data());
            add(scratch_.data(), gain, outputs, numOutputs, offset, count);
        }
    }
}

void PlaybackMixer::renderMonitoring(const ProjectSnapshot& snapshot,
                                     const float* const* inputs,
                                     int numInputs,
                                     float* const* outputs,
                                     int numOutputs,
                                     int numSamples) noexcept
{
    for (const auto& voice : snapshot.voices)
    {
        if (voice.monitor == MonitorSource::off ||
            (voice.monitor == MonitorSource::processed && hasChain(voice)))
            continue;
        const int input = voice.monitor == MonitorSource::processed ? voice.inputWet : voice.inputDi;
        if (input < 0 || input >= numInputs || inputs[input] == nullptr)
            continue;
        add(inputs[input], voice.gain * snapshot.masterGain, outputs, numOutputs, 0, numSamples);
    }
}

void PlaybackMixer::renderEffects(const ProjectSnapshot& snapshot,
                                  bool playing,
                                  std::int64_t position,
                                  const float* const* inputs,
                                  int numInputs,
                                  float* const* outputs,
                                  int numOutputs,
                                  int numSamples) noexcept
{
    for (const auto& voice : snapshot.voices)
        if (hasChain(voice))
            renderEffectVoice(
                snapshot, voice, playing, position, inputs, numInputs, outputs, numOutputs, numSamples);
}

bool PlaybackMixer::hasChain(const VoiceSnapshot& voice) noexcept
{
    return voice.effects != nullptr && !voice.effects->empty();
}

const float*
PlaybackMixer::monitoredInput(const VoiceSnapshot& voice, const float* const* inputs, int numInputs) noexcept
{
    if (voice.monitor != MonitorSource::processed || voice.inputDi < 0 || voice.inputDi >= numInputs)
        return nullptr;
    return inputs[voice.inputDi];
}

void PlaybackMixer::renderEffectVoice(const ProjectSnapshot& snapshot,
                                      const VoiceSnapshot& voice,
                                      bool playing,
                                      std::int64_t position,
                                      const float* const* inputs,
                                      int numInputs,
                                      float* const* outputs,
                                      int numOutputs,
                                      int numSamples) noexcept
{
    EffectChain& chain = *voice.effects;
    const bool takePlays = playing && !snapshot.playsTranscription && voice.audible && voice.audio != nullptr;
    const float* const monitored = monitoredInput(voice, inputs, numInputs);
    // What the chain gives out is heard if the voice is audible, or monitored even while muted, like a
    // monitored input without chain.
    const bool heard = voice.audible || monitored != nullptr;
    const float gain = voice.gain * snapshot.masterGain;
    const std::int64_t takeStart =
        voice.takeStartSample - voice.takeLatencyOffsetSamples - chain.latencySamples();
    for (int offset = 0; offset < numSamples; offset += kChunk)
    {
        const int count = std::min(kChunk, numSamples - offset);
        if (takePlays)
            voice.audio->read(position + offset - takeStart, count, scratch_.data());
        else
            std::fill_n(scratch_.begin(), count, 0.0F);
        if (monitored != nullptr)
            for (int sample = 0; sample < count; ++sample)
                scratch_[static_cast<std::size_t>(sample)] += monitored[offset + sample];
        std::copy_n(scratch_.begin(), count, right_.begin());
        chain.process(scratch_.data(), right_.data(), count);
        if (!heard)
            continue;
        for (int channel = 0; channel < numOutputs; ++channel)
        {
            float* const output = outputs[channel];
            if (output == nullptr)
                continue;
            const auto& source = channel % 2 == 0 ? scratch_ : right_;
            for (int sample = 0; sample < count; ++sample)
                output[offset + sample] += gain * source[static_cast<std::size_t>(sample)];
        }
    }
}

void PlaybackMixer::add(
    const float* source, float gain, float* const* outputs, int numOutputs, int offset, int count) noexcept
{
    for (int channel = 0; channel < numOutputs; ++channel)
    {
        float* const output = outputs[channel];
        if (output == nullptr)
            continue;
        for (int sample = 0; sample < count; ++sample)
            output[offset + sample] += gain * source[sample];
    }
}

} // namespace snotes::engine

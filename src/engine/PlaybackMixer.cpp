#include "engine/PlaybackMixer.h"

#include <algorithm>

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
    EffectSources sources{
        .take = takePlays ? voice.audio.get() : nullptr,
        .takeStart = voice.takeStartSample - voice.takeLatencyOffsetSamples - chain.latencySamples(),
        .monitored = monitoredInput(voice, inputs, numInputs),
        .gain = voice.gain * snapshot.masterGain,
    };
    // What the chain gives out is heard if the voice is audible, or monitored even while muted, like a
    // monitored input without chain.
    sources.heard = voice.audible || sources.monitored != nullptr;
    for (int offset = 0; offset < numSamples; offset += kChunk)
        renderEffectChunk(
            chain, sources, position, offset, std::min(kChunk, numSamples - offset), outputs, numOutputs);
}

void PlaybackMixer::renderEffectChunk(EffectChain& chain,
                                      const EffectSources& sources,
                                      std::int64_t position,
                                      int offset,
                                      int count,
                                      float* const* outputs,
                                      int numOutputs) noexcept
{
    float* const left = scratch_.data();
    float* const right = right_.data();
    if (sources.take != nullptr)
        sources.take->read(position + offset - sources.takeStart, count, left);
    else
        std::fill_n(left, count, 0.0F);
    if (sources.monitored != nullptr)
        for (int sample = 0; sample < count; ++sample)
            left[sample] += sources.monitored[offset + sample];
    std::copy_n(left, count, right);
    chain.process(left, right, count);
    if (!sources.heard)
        return;
    for (int channel = 0; channel < numOutputs; ++channel)
    {
        float* const output = outputs[channel];
        if (output == nullptr)
            continue;
        const float* const source = channel % 2 == 0 ? left : right;
        for (int sample = 0; sample < count; ++sample)
            output[offset + sample] += sources.gain * source[sample];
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

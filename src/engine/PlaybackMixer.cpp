#include "engine/PlaybackMixer.h"

#include <algorithm>
#include <initializer_list>

namespace snotes::engine
{

void PlaybackMixer::renderTakes(const ProjectSnapshot& snapshot,
                                std::int64_t position,
                                float* const* outputs,
                                int numOutputs,
                                int numSamples) noexcept
{
    const Destination destination{.outputs = outputs, .numOutputs = numOutputs};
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
        for (const auto* signal : {&voice.di, &voice.processed})
            if (signal->audio && !hasChain(*signal))
                renderTake(voice, *signal, gain, position, destination, numSamples);
    }
}

void PlaybackMixer::renderMonitoring(const ProjectSnapshot& snapshot,
                                     const float* const* inputs,
                                     int numInputs,
                                     float* const* outputs,
                                     int numOutputs,
                                     int numSamples) noexcept
{
    const Destination destination{.outputs = outputs, .numOutputs = numOutputs};
    for (const auto& voice : snapshot.voices)
        for (const auto* signal : {&voice.di, &voice.processed})
        {
            if (hasChain(*signal))
                continue;
            if (const float* const input = monitoredInput(*signal, inputs, numInputs); input != nullptr)
                add(input, voice.gain * snapshot.masterGain, destination, 0, numSamples);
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
    const Destination destination{.outputs = outputs, .numOutputs = numOutputs};
    for (const auto& voice : snapshot.voices)
        for (const auto* signal : {&voice.di, &voice.processed})
            if (hasChain(*signal))
                renderEffectSignal(
                    snapshot, voice, *signal, playing, position, inputs, numInputs, destination, numSamples);
}

bool PlaybackMixer::hasChain(const SignalSnapshot& signal) noexcept
{
    return signal.effects != nullptr && !signal.effects->empty();
}

const float* PlaybackMixer::monitoredInput(const SignalSnapshot& signal,
                                           const float* const* inputs,
                                           int numInputs) noexcept
{
    if (signal.monitoredInput < 0 || signal.monitoredInput >= numInputs)
        return nullptr;
    return inputs[signal.monitoredInput];
}

void PlaybackMixer::renderTake(const VoiceSnapshot& voice,
                               const SignalSnapshot& signal,
                               float gain,
                               std::int64_t position,
                               Destination destination,
                               int numSamples) noexcept
{
    const std::int64_t start = voice.takeStartSample - voice.takeLatencyOffsetSamples;
    for (int offset = 0; offset < numSamples; offset += kChunk)
    {
        const int count = std::min(kChunk, numSamples - offset);
        signal.audio->read(position + offset - start, count, scratch_.data());
        add(scratch_.data(), gain, destination, offset, count);
    }
}

void PlaybackMixer::renderEffectSignal(const ProjectSnapshot& snapshot,
                                       const VoiceSnapshot& voice,
                                       const SignalSnapshot& signal,
                                       bool playing,
                                       std::int64_t position,
                                       const float* const* inputs,
                                       int numInputs,
                                       Destination destination,
                                       int numSamples) noexcept
{
    EffectChain& chain = *signal.effects;
    const bool takePlays =
        playing && !snapshot.playsTranscription && voice.audible && signal.audio != nullptr;
    EffectSources sources{
        .take = takePlays ? signal.audio.get() : nullptr,
        .takeStart = voice.takeStartSample - voice.takeLatencyOffsetSamples - chain.latencySamples(),
        .monitored = monitoredInput(signal, inputs, numInputs),
        .gain = voice.gain * snapshot.masterGain,
    };
    // What the chain gives out is heard if the voice is audible, or monitored even while muted, like a
    // monitored input without chain.
    sources.heard = voice.audible || sources.monitored != nullptr;
    for (int offset = 0; offset < numSamples; offset += kChunk)
        renderEffectChunk(
            chain, sources, position, offset, std::min(kChunk, numSamples - offset), destination);
}

void PlaybackMixer::renderEffectChunk(EffectChain& chain,
                                      const EffectSources& sources,
                                      std::int64_t position,
                                      int offset,
                                      int count,
                                      Destination destination) noexcept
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
    for (int channel = 0; channel < destination.numOutputs; ++channel)
    {
        float* const output = destination.outputs[channel];
        if (output == nullptr)
            continue;
        const float* const source = channel % 2 == 0 ? left : right;
        for (int sample = 0; sample < count; ++sample)
            output[offset + sample] += sources.gain * source[sample];
    }
}

void PlaybackMixer::add(
    const float* source, float gain, Destination destination, int offset, int count) noexcept
{
    for (int channel = 0; channel < destination.numOutputs; ++channel)
    {
        float* const output = destination.outputs[channel];
        if (output == nullptr)
            continue;
        for (int sample = 0; sample < count; ++sample)
            output[offset + sample] += gain * source[sample];
    }
}

} // namespace snotes::engine

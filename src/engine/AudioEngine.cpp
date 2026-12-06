#include "engine/AudioEngine.h"

#include <initializer_list>

namespace snotes::engine
{

void AudioEngine::prepare(double sampleRate)
{
    parts_.tone.prepare(sampleRate);
    parts_.probe.prepare(sampleRate);
    click_.prepare(sampleRate);
    // The device is not running yet, so the audio thread does not process the effects meanwhile.
    if (const ProjectSnapshot* const snapshot = parts_.snapshots.acquire(); snapshot != nullptr)
        for (const auto& voice : snapshot->voices)
            for (const auto* signal : {&voice.di, &voice.processed})
                if (signal->effects)
                    signal->effects->prepare(sampleRate);
}

void AudioEngine::process(
    const float* const* inputs, int numInputs, float* const* outputs, int numOutputs, int numSamples) noexcept
{
    const ProjectSnapshot* const snapshot = parts_.snapshots.acquire();
    const TransportBlock block = parts_.transport.beginBlock();
    parts_.meter.process(inputs, numInputs, numSamples);
    // Recording only runs with the transport, so its first sample has a song position.
    if (block.playing)
        parts_.recorder.process(inputs, numInputs, numSamples, block.position);
    // The tone overwrites the outputs, silence while it is off; everything else adds to them.
    parts_.tone.render(outputs, numOutputs, numSamples);
    if (snapshot != nullptr)
    {
        if (block.playing)
        {
            mixer_.renderTakes(*snapshot, block.position, outputs, numOutputs, numSamples);
            click_.render(outputs, numOutputs, numSamples, block.position, snapshot->clickBpm);
        }
        PlaybackMixer::renderMonitoring(*snapshot, inputs, numInputs, outputs, numOutputs, numSamples);
        mixer_.renderEffects(
            *snapshot, block.playing, block.position, inputs, numInputs, outputs, numOutputs, numSamples);
    }
    parts_.probe.process(inputs, numInputs, outputs, numOutputs, numSamples);
    parts_.transport.endBlock(block, numSamples);
}

} // namespace snotes::engine

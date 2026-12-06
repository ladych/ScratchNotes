#include "model/SnapshotBuilder.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace snotes::model
{
namespace
{

/// Which signals of a voice are heard.
struct Heard
{
    bool di = false;
    bool processed = false;
};

Heard heard(const engine::VoiceSnapshot& entry, bool hasProcessed)
{
    const bool diChain = entry.di.effects != nullptr;
    const bool processedChain = entry.processed.effects != nullptr;
    return {.di = diChain || !hasProcessed, .processed = hasProcessed && (processedChain || !diChain)};
}

void setMonitoring(engine::VoiceSnapshot& entry, const Voice& voice)
{
    const auto monitor = voice.monitor();
    if (monitor == engine::MonitorSource::di)
        entry.di.monitoredInput = voice.inputDi();
    if (monitor != engine::MonitorSource::processed)
        return;
    const auto signals = heard(entry, true);
    if (signals.di)
        entry.di.monitoredInput = voice.inputDi();
    if (signals.processed)
        entry.processed.monitoredInput = voice.inputWet();
}

void setTake(engine::VoiceSnapshot& entry, const Take& take, const TakeAudioSource& audio)
{
    entry.takeStartSample = take.startSample();
    entry.takeLatencyOffsetSamples = take.latencyOffsetSamples();
    const auto wet = take.wetFile();
    const auto signals = heard(entry, !wet.empty());
    if (signals.di)
        entry.di.audio = audio(take.diFile());
    if (signals.processed)
        entry.processed.audio = audio(wet);
}

engine::VoiceSnapshot voiceSnapshot(const Voice& voice,
                                    bool anySolo,
                                    const TakeAudioSource& audio,
                                    const EffectChainSource& effects)
{
    engine::VoiceSnapshot entry;
    entry.gain = static_cast<float>(voice.gain());
    entry.audible = !voice.isMuted() && (!anySolo || voice.isSolo());
    if (effects)
    {
        entry.di.effects = effects(voice, Signal::di);
        entry.processed.effects = effects(voice, Signal::processed);
    }
    setMonitoring(entry, voice);
    if (const auto take = voice.activeTake())
        setTake(entry, *take, audio);
    return entry;
}

/// Gives every voice the first notes left with its name.
void addNotes(engine::ProjectSnapshot& snapshot, const Project& project, std::vector<ScoreVoiceNotes> notes)
{
    for (int index = 0; index < project.numVoices(); ++index)
    {
        const auto name = project.voice(index).name();
        for (auto& entry : notes)
            if (entry.notes && entry.name == name)
            {
                snapshot.voices[static_cast<std::size_t>(index)].notes = std::move(entry.notes);
                break;
            }
    }
}

} // namespace

std::unique_ptr<const engine::ProjectSnapshot> SnapshotBuilder::build(const Project& project,
                                                                      const TakeAudioSource& audio,
                                                                      const ScoreNotesSource& notes,
                                                                      const EffectChainSource& effects)
{
    auto snapshot = std::make_unique<engine::ProjectSnapshot>();
    snapshot->sampleRate = project.sampleRate();
    const auto mix = project.mix();
    snapshot->masterGain = static_cast<float>(mix.masterGain());
    if (mix.isClickOn())
        snapshot->clickBpm = mix.clickBpm();

    bool anySolo = false;
    for (int index = 0; index < project.numVoices(); ++index)
        if (project.voice(index).isSolo())
            anySolo = true;

    for (int index = 0; index < project.numVoices(); ++index)
        snapshot->voices.push_back(voiceSnapshot(project.voice(index), anySolo, audio, effects));
    if (project.playback() == Project::Playback::transcription)
    {
        snapshot->playsTranscription = true;
        addNotes(*snapshot, project, notes());
    }
    return snapshot;
}

} // namespace snotes::model

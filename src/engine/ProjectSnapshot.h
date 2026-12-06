#pragma once

#include "engine/EffectChain.h"
#include "engine/NoteSynth.h"
#include "engine/TakeAudio.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace snotes::engine
{

/// One signal of a voice, DI or processed, as it is heard (F-WI-02, F-WI-06, F-FX-02). Which signals are
/// heard is decided when the snapshot is built (model::SnapshotBuilder).
struct SignalSnapshot
{
    /// The input channel heard while the voice is monitored, -1 if this signal is not.
    int monitoredInput = -1;
    /// The file of the active take with this signal if it plays, null if not or if the file is missing.
    /// Freed with the snapshot on the GUI thread.
    std::shared_ptr<const TakeAudio> audio;
    /// The effects of this signal that are switched on (F-FX-01), null if there are none. The take and the
    /// monitored input of this signal play through them.
    std::shared_ptr<EffectChain> effects;
};

/// What the audio thread needs of one voice. Built on the GUI thread and read-only afterwards.
struct VoiceSnapshot
{
    float gain = 1.0F;
    /// False if muted, or if another voice is solo and this one is not.
    bool audible = true;
    std::int64_t takeStartSample = 0;
    std::int64_t takeLatencyOffsetSamples = 0;
    SignalSnapshot di;
    SignalSnapshot processed;
    /// The voice's notes in the score as sound (F-NA-05), null if it has none; they play instead of the take
    /// while the snapshot plays the transcription.
    std::shared_ptr<const SynthNotes> notes;
};

/// Immutable state of the project for the audio thread (Pflichtenheft chapter 4), handed over through
/// SnapshotExchange.
struct ProjectSnapshot
{
    double sampleRate = 0.0;
    float masterGain = 1.0F;
    /// Click tempo in beats per minute, 0 while the click is off (F-WI-07).
    double clickBpm = 0.0;
    /// The transcription plays instead of the takes, to compare (F-NA-05).
    bool playsTranscription = false;
    std::vector<VoiceSnapshot> voices;
};

} // namespace snotes::engine

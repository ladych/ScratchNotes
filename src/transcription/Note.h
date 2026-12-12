#pragma once

namespace snotes::transcription
{

/// How a note is played beyond its attack (F-TX-11).
struct Technique
{
    /// Semitones the note is bent up; 0 if it is not bent.
    int bend = 0;
    /// The bend goes back to the note before it ends.
    bool release = false;
    /// The note is reached by sliding from the note before it, without a new attack.
    bool slide = false;

    bool operator==(const Technique&) const = default;
};

/// A detected note in the time of the recording.
struct Note
{
    double startSeconds = 0.0;
    double endSeconds = 0.0;
    /// MIDI note.
    int pitch = 0;
    /// Mean note activation of the model, 0..1.
    float amplitude = 0.0F;
    Technique technique;

    bool operator==(const Note&) const = default;
};

} // namespace snotes::transcription

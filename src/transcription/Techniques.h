#pragma once

#include "transcription/BasicPitch.h"
#include "transcription/NoteCreation.h"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace snotes::transcription
{

/// Parameters of the detection of bends and slides (F-TX-11).
struct TechniqueSettings
{
    bool detect = true;
    /// The next note starts at most this many frames (about 0.1 s) after the end of the note before it; while
    /// the pitch moves, the model often hears no note.
    int maxGapFrames = 10;
    /// The pitch glides within this many frames before and after the start of the next note.
    int glideFrames = 12;
    /// Contour activation from which a frame has a pitch; while the pitch moves it stays low (0.2 to 0.3).
    float voiced = 0.2F;
    /// The audio gets this much louder (RMS) at a new attack; less is legato.
    double attackRatio = 1.4;
    /// Bends go up at most this many semitones; larger intervals are slides.
    int maxBend = 3;
    int maxSlide = 12;
    /// A bend takes at least this many frames per semitone (about 45 ms); a slide is faster, about 25 to
    /// 40 ms per fret.
    int bendFramesPerSemitone = 4;
};

/// The pitch of the strongest contour bin from lowPitch to highPitch (MIDI notes, both included) in
/// semitones, with thirds of a semitone; none if no bin reaches voiced.
[[nodiscard]] std::optional<double>
contourPitch(const Activations& activations, int frame, int lowPitch, int highPitch, float voiced);

enum class Glide : std::uint8_t
{
    bend,
    slide,
};

/// How the pitch moves from one note to the next one without a new attack: a bend glides up slowly, a slide
/// quickly or down or further than a bend; none if the pitch jumps, the next note is struck,
/// or other notes sound around it. audio is what the model analysed, at its rate.
[[nodiscard]] std::optional<Glide> glideBetween(const FrameNote& from,
                                                const FrameNote& to,
                                                const std::vector<FrameNote>& notes,
                                                const Activations& activations,
                                                std::span<const float> audio,
                                                const TechniqueSettings& settings);

/// Finds bends and slides between single notes (F-TX-11): a bent note and the note it reaches become one
/// note bent by the interval, with release if it glides back to the first pitch; the note at the end of a
/// slide keeps its pitch and is marked as slid to. The next note of a note is the first one that starts
/// after it within maxSlide semitones; overtones further away are left alone. After a bend, a note of the
/// same pitch that follows without a new attack belongs to the bent note.
[[nodiscard]] std::vector<FrameNote> detectTechniques(std::vector<FrameNote> notes,
                                                      const Activations& activations,
                                                      std::span<const float> audio,
                                                      const TechniqueSettings& settings);

} // namespace snotes::transcription

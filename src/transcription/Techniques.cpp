#include "transcription/Techniques.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <vector>

namespace snotes::transcription
{
namespace
{

using namespace basicpitch;

/// A contour pitch this close to a semitone lies on it; the bins are a third of a semitone apart.
constexpr double kOnPitch = 0.2;
/// Notes this many semitones away from a glide are overtones or other strings, not part of it.
constexpr int kOtherNotes = 12;
/// Samples (about 23 ms at the model's rate) whose loudness tells a new attack.
constexpr int kAttackSamples = 2 * kFftHop;

/// Root mean square of the audio from first (included) to last (excluded), within its bounds.
double loudness(std::span<const float> audio, std::ptrdiff_t first, std::ptrdiff_t last)
{
    first = std::clamp<std::ptrdiff_t>(first, 0, static_cast<std::ptrdiff_t>(audio.size()));
    last = std::clamp<std::ptrdiff_t>(last, first, static_cast<std::ptrdiff_t>(audio.size()));
    double sum = 0.0;
    for (auto index = first; index < last; ++index)
        sum += static_cast<double>(audio[static_cast<std::size_t>(index)]) *
               audio[static_cast<std::size_t>(index)];
    return last > first ? std::sqrt(sum / static_cast<double>(last - first)) : 0.0;
}

bool struck(const FrameNote& note, std::span<const float> audio, double attackRatio)
{
    const auto start =
        static_cast<std::ptrdiff_t>(std::lround(frameToSeconds(note.startFrame) * kSampleRate));
    const auto before = loudness(audio, start - kAttackSamples, start);
    const auto after = loudness(audio, start, start + kAttackSamples);
    return after > before * attackRatio;
}

/// Other notes near the pitches of the glide sounding while it happens.
bool othersSound(const FrameNote& from,
                 const FrameNote& to,
                 const std::vector<FrameNote>& notes,
                 int firstFrame,
                 int lastFrame)
{
    const int low = std::min(from.pitch, to.pitch) - kOtherNotes;
    const int high = std::max(from.pitch, to.pitch) + kOtherNotes;
    return std::ranges::any_of(notes,
                               [&](const FrameNote& note)
                               {
                                   return note != from && note != to && note.pitch > low &&
                                          note.pitch < high && note.startFrame < lastFrame &&
                                          note.endFrame > firstFrame;
                               });
}

} // namespace

std::optional<double>
contourPitch(const Activations& activations, int frame, int lowPitch, int highPitch, float voiced)
{
    // The middle bin of a pitch is on it.
    const int first = std::max(0, ((lowPitch - kLowestPitch) * kContourBinsPerSemitone) + 1);
    const int last =
        std::min(kNumContourBins - 1, ((highPitch - kLowestPitch) * kContourBinsPerSemitone) + 1);
    int best = first;
    for (int bin = first; bin <= last; ++bin)
        if (activations.contour(frame, bin) > activations.contour(frame, best))
            best = bin;
    if (activations.contour(frame, best) < voiced)
        return std::nullopt;
    return kLowestPitch + (static_cast<double>(best - 1) / kContourBinsPerSemitone);
}

namespace
{

/// The frames the pitch takes from the first note to the second one: it leaves the first note for the last
/// time, then moves only towards the second one until it reaches it. None if it does not glide.
std::optional<std::ptrdiff_t>
glideLength(const std::vector<std::optional<double>>& pitches, int fromPitch, int toPitch)
{
    const int direction = toPitch > fromPitch ? 1 : -1;
    const auto at = [](const std::optional<double>& pitch, int target)
    { return pitch && std::abs(*pitch - target) < kOnPitch; };
    const auto reached = std::ranges::find_if(pitches, [&](const auto& pitch) { return at(pitch, toPitch); });
    if (reached == pitches.end())
        return std::nullopt;
    auto begin = reached;
    while (begin != pitches.begin() && !at(*std::prev(begin), fromPitch))
        --begin;
    if (begin == pitches.begin())
        return std::nullopt; // never left the first note
    if (begin == reached)
        return std::nullopt; // jumped without passing anything in between
    double previous = fromPitch;
    for (auto pitch = begin; pitch != reached; ++pitch)
    {
        const auto& value = *pitch;
        if (!value.has_value() || (*value - previous) * direction < -kOnPitch)
            return std::nullopt;
        previous = *value;
    }
    return reached - begin;
}

} // namespace

std::optional<Glide> glideBetween(const FrameNote& from,
                                  const FrameNote& to,
                                  const std::vector<FrameNote>& notes,
                                  const Activations& activations,
                                  std::span<const float> audio,
                                  const TechniqueSettings& settings)
{
    const int interval = to.pitch - from.pitch;
    if (interval == 0 || std::abs(interval) > settings.maxSlide || to.startFrame <= from.startFrame ||
        to.startFrame > from.endFrame + settings.maxGapFrames)
        return std::nullopt;
    const int firstFrame = std::max(from.startFrame, to.startFrame - settings.glideFrames);
    const int lastFrame =
        std::min({to.endFrame, to.startFrame + settings.glideFrames, activations.numFrames});
    if (othersSound(from, to, notes, firstFrame, lastFrame) || struck(to, audio, settings.attackRatio))
        return std::nullopt;

    std::vector<std::optional<double>> pitches;
    const int low = std::min(from.pitch, to.pitch);
    const int high = std::max(from.pitch, to.pitch);
    for (int frame = firstFrame; frame < lastFrame; ++frame)
        pitches.push_back(contourPitch(activations, frame, low, high, settings.voiced));
    const auto frames = glideLength(pitches, from.pitch, to.pitch);
    if (!frames)
        return std::nullopt;
    if (interval > 0 && interval <= settings.maxBend &&
        *frames >= static_cast<std::ptrdiff_t>(settings.bendFramesPerSemitone) * interval)
        return Glide::bend;
    return Glide::slide;
}

namespace
{

/// Finds the glides of the notes, which are sorted by start, and merges bent notes.
class TechniqueFinder
{
public:
    TechniqueFinder(std::vector<FrameNote>& notes,
                    const Activations& activations,
                    std::span<const float> audio,
                    const TechniqueSettings& settings)
        : notes_(notes), activations_(activations), audio_(audio), settings_(settings), merged_(notes.size())
    {
    }

    std::vector<FrameNote> run()
    {
        std::vector<FrameNote> result;
        for (std::size_t index = 0; index < notes_.size(); ++index)
        {
            if (merged_[index])
                continue;
            auto note = notes_[index];
            if (const auto next = nextOf(index))
                glideTo(note, *next);
            result.push_back(note);
        }
        return result;
    }

private:
    /// Marks a slide to the next note, or merges the next note into a bend.
    void glideTo(FrameNote& note, std::size_t next)
    {
        const auto glide = glideBetween(note, notes_[next], notes_, activations_, audio_, settings_);
        if (glide == Glide::slide)
            notes_[next].technique.slide = true;
        if (glide == Glide::bend)
            bend(note, next);
    }

    /// The first note after the one at index within reach of a slide that is not part of another note.
    [[nodiscard]] std::optional<std::size_t> nextOf(std::size_t index) const
    {
        const auto& note = notes_[index];
        for (auto other = index + 1; other < notes_.size(); ++other)
            if (!merged_[other] && notes_[other].startFrame > note.startFrame &&
                std::abs(notes_[other].pitch - note.pitch) <= settings_.maxSlide)
                return other;
        return std::nullopt;
    }

    /// The bent note lasts until the end of the note it reaches, of the release back and of what follows
    /// without a new attack on the same pitch.
    void bend(FrameNote& note, std::size_t target)
    {
        note.technique.bend = notes_[target].pitch - note.pitch;
        absorb(note, target);
        auto last = target;
        const auto back = nextOf(target);
        if (back && notes_[*back].pitch == note.pitch &&
            glideBetween(notes_[target], notes_[*back], notes_, activations_, audio_, settings_))
        {
            note.technique.release = true;
            absorb(note, *back);
            last = *back;
        }
        for (auto same = nextOf(last); same && notes_[*same].pitch == notes_[last].pitch &&
                                       notes_[*same].startFrame <= note.endFrame + settings_.maxGapFrames &&
                                       !struck(notes_[*same], audio_, settings_.attackRatio);
             same = nextOf(last))
        {
            absorb(note, *same);
            last = *same;
        }
    }

    void absorb(FrameNote& note, std::size_t other)
    {
        note.endFrame = std::max(note.endFrame, notes_[other].endFrame);
        merged_[other] = true;
    }

    std::vector<FrameNote>& notes_;
    const Activations& activations_;
    std::span<const float> audio_;
    const TechniqueSettings& settings_;
    std::vector<bool> merged_;
};

} // namespace

std::vector<FrameNote> detectTechniques(std::vector<FrameNote> notes,
                                        const Activations& activations,
                                        std::span<const float> audio,
                                        const TechniqueSettings& settings)
{
    if (!settings.detect)
        return notes;
    std::ranges::stable_sort(notes,
                             [](const FrameNote& left, const FrameNote& right)
                             { return left.startFrame < right.startFrame; });
    return TechniqueFinder{notes, activations, audio, settings}.run();
}

} // namespace snotes::transcription

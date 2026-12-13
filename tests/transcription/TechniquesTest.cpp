#include "transcription/Techniques.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <vector>

namespace snotes::transcription
{
namespace
{

using namespace basicpitch;

constexpr int kFrames = 120;

/// Model output with no notes and no pitch; the pitch is set frame by frame.
Activations silence()
{
    Activations activations;
    activations.numFrames = kFrames;
    activations.frames.resize(Activations::index(kFrames, 0));
    activations.onsets.resize(activations.frames.size());
    activations.contours.resize(static_cast<std::size_t>(kFrames) * kNumContourBins);
    return activations;
}

/// The contour has its strongest bin at pitch (thirds of a semitone) from frame first to last, excluded.
void sing(Activations& activations, int first, int last, double pitch, float strength = 0.9F)
{
    const auto bin = static_cast<std::size_t>(std::lround((pitch - kLowestPitch) * 3.0)) + 1;
    for (int frame = first; frame < last; ++frame)
        activations.contours[(static_cast<std::size_t>(frame) * kNumContourBins) + bin] = strength;
}

/// framesEach frames per pitch from frame first on.
void glide(Activations& activations, int first, std::initializer_list<double> pitches, int framesEach = 1)
{
    for (const auto pitch : pitches)
    {
        sing(activations, first, first + framesEach, pitch);
        first += framesEach;
    }
}

/// A decaying string without a new attack.
std::vector<float> ringing()
{
    std::vector<float> audio(static_cast<std::size_t>(kSampleRate * 2.0));
    for (std::size_t index = 0; index < audio.size(); ++index)
        audio[index] = (index % 2 == 0 ? 0.5F : -0.5F) *
                       static_cast<float>(std::exp(-0.5 * static_cast<double>(index) / kSampleRate));
    return audio;
}

FrameNote note(int start, int end, int pitch)
{
    return {.startFrame = start, .endFrame = end, .pitch = pitch, .amplitude = 0.5F};
}

/// G3 bent up a whole tone from frame 16 to 26, 116 ms.
class BendTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        sing(activations, 0, 16, 55);
        glide(activations, 16, {55.33, 55.67, 56, 56.33, 56.67}, 2);
        sing(activations, 26, 60, 57);
    }

    Activations activations = silence();
    std::vector<float> audio = ringing();
    TechniqueSettings settings;
    FrameNote bent = note(0, 20, 55);
    FrameNote target = note(24, 60, 57);
};

TEST(TechniquesTest, FTX11_TheContourPitchIsTheStrongestBinBetweenThePitches)
{
    auto activations = silence();
    sing(activations, 3, 4, 55.33, 0.5F);
    sing(activations, 3, 4, 50.0, 0.9F);
    sing(activations, 3, 4, 70.0, 0.9F);

    EXPECT_DOUBLE_EQ(*contourPitch(activations, 3, 55, 57, 0.3F), 55.0 + (1.0 / 3.0));
    EXPECT_DOUBLE_EQ(*contourPitch(activations, 3, 21, 60, 0.3F), 50.0);
    EXPECT_EQ(contourPitch(activations, 3, 55, 57, 0.6F), std::nullopt);
    EXPECT_EQ(contourPitch(activations, 2, 55, 57, 0.3F), std::nullopt);
    // Pitches beyond the model's range are clamped to it.
    EXPECT_DOUBLE_EQ(*contourPitch(activations, 3, 0, 200, 0.3F), 50.0);
}

TEST_F(BendTest, FTX11_ASmoothRiseIsABend)
{
    EXPECT_EQ(glideBetween(bent, target, {bent, target}, activations, audio, settings), Glide::bend);

    const auto notes = detectTechniques({target, bent}, activations, audio, settings);

    ASSERT_EQ(notes.size(), 1U);
    EXPECT_EQ(notes[0].pitch, 55);
    EXPECT_EQ(notes[0].startFrame, 0);
    EXPECT_EQ(notes[0].endFrame, 60);
    EXPECT_EQ(notes[0].technique, (Technique{.bend = 2}));
}

TEST_F(BendTest, FTX11_GlidingBackToTheFirstPitchIsARelease)
{
    glide(activations, 60, {56.67, 56.33, 56, 55.67, 55.33}, 2);
    sing(activations, 70, 100, 55);
    const auto back = note(66, 100, 55);

    const auto notes = detectTechniques({bent, target, back}, activations, audio, settings);

    ASSERT_EQ(notes.size(), 1U);
    EXPECT_EQ(notes[0].endFrame, 100);
    EXPECT_EQ(notes[0].technique, (Technique{.bend = 2, .release = true}));
}

TEST_F(BendTest, FTX11_AFirstPitchStruckAgainIsNoRelease)
{
    sing(activations, 62, 100, 55);
    const auto again = note(62, 100, 55);

    const auto notes = detectTechniques({bent, target, again}, activations, audio, settings);

    ASSERT_EQ(notes.size(), 2U);
    EXPECT_EQ(notes[0].technique, (Technique{.bend = 2}));
    EXPECT_EQ(notes[1], again);
}

TEST_F(BendTest, FTX11_TheBentPitchHeldOnWithoutAttackBelongsToTheBend)
{
    sing(activations, 60, 100, 57);
    const auto held = note(62, 80, 57);
    const auto far = note(95, 100, 57);
    const auto chordNote = note(0, 10, 40);

    const auto notes = detectTechniques({bent, target, chordNote, held, far}, activations, audio, settings);

    ASSERT_EQ(notes.size(), 3U);
    EXPECT_EQ(notes[0].endFrame, 80);
    EXPECT_EQ(notes[1], chordNote);
    EXPECT_EQ(notes[2], far);
}

TEST_F(BendTest, FTX11_TheBentPitchStruckAgainIsANewNote)
{
    sing(activations, 60, 100, 57);
    const auto again = note(62, 80, 57);
    const auto start = static_cast<std::size_t>(std::lround(frameToSeconds(62) * kSampleRate));
    for (auto index = start; index < audio.size(); ++index)
        audio[index] *= 4.0F;

    const auto notes = detectTechniques({bent, target, again}, activations, audio, settings);

    ASSERT_EQ(notes.size(), 2U);
    EXPECT_EQ(notes[0].endFrame, 60);
}

TEST_F(BendTest, FTX11_ANoteAboveTheBendIsNoRelease)
{
    sing(activations, 60, 100, 59);
    const auto higher = note(62, 100, 59);

    const auto notes = detectTechniques({bent, target, higher}, activations, audio, settings);

    ASSERT_EQ(notes.size(), 2U);
    EXPECT_EQ(notes[0].technique, (Technique{.bend = 2}));
    EXPECT_EQ(notes[1].pitch, 59);
}

TEST_F(BendTest, FTX11_WithoutAudioThereIsNoAttack)
{
    EXPECT_EQ(glideBetween(bent, target, {}, activations, {}, settings), Glide::bend);
}

TEST(TechniquesTest, FTX11_TechniquesAndNotesCompareAllFields)
{
    const Technique technique{.bend = 1, .release = true, .slide = true};
    EXPECT_NE(technique, (Technique{.bend = 2, .release = true, .slide = true}));
    EXPECT_NE(technique, (Technique{.bend = 1, .release = false, .slide = true}));
    EXPECT_NE(technique, (Technique{.bend = 1, .release = true, .slide = false}));
    const Note plain{.startSeconds = 1.0, .endSeconds = 2.0, .pitch = 40, .amplitude = 0.5F};
    auto withTechnique = plain;
    withTechnique.technique = technique;
    EXPECT_NE(plain, withTechnique);
    const auto frameNote = note(0, 10, 40);
    auto otherFrameNote = frameNote;
    otherFrameNote.technique = technique;
    EXPECT_NE(frameNote, otherFrameNote);
}

TEST_F(BendTest, FTX11_ANewAttackIsNoBend)
{
    const auto start = static_cast<std::size_t>(std::lround(frameToSeconds(target.startFrame) * kSampleRate));
    for (auto index = start; index < audio.size(); ++index)
        audio[index] *= 4.0F;

    EXPECT_EQ(glideBetween(bent, target, {bent, target}, activations, audio, settings), std::nullopt);
}

TEST_F(BendTest, FTX11_OtherNotesAroundTheGlideStopIt)
{
    const auto other = note(10, 30, 50);
    const auto overtone = note(10, 30, 70);
    const auto later = note(40, 50, 50);

    EXPECT_EQ(glideBetween(bent, target, {bent, target, other}, activations, audio, settings), std::nullopt);
    EXPECT_EQ(glideBetween(bent, target, {bent, target, overtone, later}, activations, audio, settings),
              Glide::bend);
}

TEST_F(BendTest, FTX11_NotesFarApartOrOfTheSamePitchDoNotGlide)
{
    EXPECT_EQ(glideBetween(bent, note(31, 60, 57), {}, activations, audio, settings), std::nullopt);
    EXPECT_EQ(glideBetween(bent, note(19, 60, 55), {}, activations, audio, settings), std::nullopt);
    EXPECT_EQ(glideBetween(bent, note(19, 60, 68), {}, activations, audio, settings), std::nullopt);
    EXPECT_EQ(glideBetween(bent, note(0, 60, 57), {}, activations, audio, settings), std::nullopt);
}

TEST_F(BendTest, FTX11_APitchThatDropsOutOrTurnsBackIsNoGlide)
{
    auto gap = silence();
    sing(gap, 0, 16, 55);
    glide(gap, 16, {55.33, 55.67, 56}, 2);
    glide(gap, 23, {56.33, 56.67});
    sing(gap, 25, 60, 57);
    auto back = silence();
    sing(back, 0, 16, 55);
    glide(back, 16, {56.33, 56.33, 55.67, 56.67, 56.67});
    sing(back, 21, 60, 57);

    EXPECT_EQ(glideBetween(bent, target, {}, gap, audio, settings), std::nullopt);
    EXPECT_EQ(glideBetween(bent, target, {}, back, audio, settings), std::nullopt);
}

TEST_F(BendTest, FTX11_AJumpOrAPitchThatNeverArrivesIsNoGlide)
{
    auto jump = silence();
    sing(jump, 0, 24, 55);
    sing(jump, 24, 60, 57);
    auto never = silence();
    sing(never, 0, 60, 55);
    auto nowhere = silence();
    sing(nowhere, 0, 60, 57);

    EXPECT_EQ(glideBetween(bent, target, {}, jump, audio, settings), std::nullopt);
    EXPECT_EQ(glideBetween(bent, target, {}, never, audio, settings), std::nullopt);
    EXPECT_EQ(glideBetween(bent, target, {}, nowhere, audio, settings), std::nullopt);
}

TEST_F(BendTest, FTX11_WithoutDetectionTheNotesStay)
{
    settings.detect = false;

    EXPECT_EQ(detectTechniques({target, bent}, activations, audio, settings),
              (std::vector<FrameNote>{target, bent}));
}

TEST(TechniquesTest, FTX11_StepsFromFretToFretAreASlide)
{
    auto activations = silence();
    sing(activations, 0, 20, 50);
    glide(activations, 20, {51, 52, 53});
    sing(activations, 23, 60, 54);
    const auto first = note(0, 21, 50);
    const auto second = note(21, 60, 54);

    const auto notes = detectTechniques({first, second}, activations, ringing(), {});

    ASSERT_EQ(notes.size(), 2U);
    EXPECT_EQ(notes[0], first);
    EXPECT_EQ(notes[1].technique, (Technique{.slide = true}));
}

TEST(TechniquesTest, FTX11_AQuickGlideUpIsASlide)
{
    auto activations = silence();
    sing(activations, 0, 20, 55);
    glide(activations, 20, {55.67, 56.33});
    sing(activations, 22, 60, 57);

    EXPECT_EQ(glideBetween(note(0, 21, 55), note(21, 60, 57), {}, activations, ringing(), {}), Glide::slide);
}

TEST(TechniquesTest, FTX11_SmoothGlidesDownOrBeyondABendAreSlides)
{
    auto down = silence();
    sing(down, 0, 20, 57);
    glide(down, 20, {56.67, 56.33, 56, 55.67, 55.33});
    sing(down, 25, 60, 55);
    auto wide = silence();
    sing(wide, 0, 20, 50);
    glide(wide, 20, {50.33, 50.67, 51.33, 51.67, 52.33, 52.67, 53.33, 53.67});
    sing(wide, 28, 60, 54);
    const auto audio = ringing();

    EXPECT_EQ(glideBetween(note(0, 22, 57), note(22, 60, 55), {}, down, audio, {}), Glide::slide);
    EXPECT_EQ(glideBetween(note(0, 22, 50), note(22, 60, 54), {}, wide, audio, {}), Glide::slide);
}

TEST(TechniquesTest, FTX11_SilenceBeforeTheNextNoteIsNoAttack)
{
    auto activations = silence();
    sing(activations, 0, 20, 50);
    glide(activations, 20, {51, 52, 53});
    sing(activations, 23, 60, 54);
    std::vector<float> audio(static_cast<std::size_t>(kSampleRate * 2.0));

    EXPECT_EQ(glideBetween(note(0, 21, 50), note(21, 60, 54), {}, activations, audio, {}), Glide::slide);
}

} // namespace
} // namespace snotes::transcription

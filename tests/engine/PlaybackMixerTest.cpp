#include "engine/PlaybackMixer.h"

#include "engine/FakeEffect.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <array>
#include <memory>
#include <vector>

namespace snotes::engine
{
namespace
{

using ::testing::Each;
using ::testing::ElementsAre;

std::shared_ptr<const TakeAudio> take(std::vector<float> samples)
{
    return std::make_shared<const TakeAudio>(std::move(samples));
}

VoiceSnapshot voiceWith(std::shared_ptr<const TakeAudio> audio)
{
    VoiceSnapshot voice;
    voice.di.audio = std::move(audio);
    return voice;
}

/// Two outputs of four samples plus an inactive third one.
struct Outputs
{
    std::array<float, 4> left{};
    std::array<float, 4> right{};
    std::array<float*, 3> channels{left.data(), right.data(), nullptr};
};

TEST(PlaybackMixerTest, FWI02_PlaysTheTakeOnAllOutputs)
{
    ProjectSnapshot snapshot;
    snapshot.voices.push_back(voiceWith(take({0.1F, 0.2F, 0.3F, 0.4F})));
    PlaybackMixer mixer;
    Outputs out;

    mixer.renderTakes(snapshot, 0, out.channels.data(), 3, 4);

    EXPECT_THAT(out.left, ElementsAre(0.1F, 0.2F, 0.3F, 0.4F));
    EXPECT_EQ(out.left, out.right);
}

TEST(PlaybackMixerTest, FWI05_TakePlaysFromItsStartMinusTheLatency)
{
    ProjectSnapshot snapshot;
    auto voice = voiceWith(take({1.0F, 2.0F, 3.0F}));
    voice.takeStartSample = 10;
    voice.takeLatencyOffsetSamples = 3;
    snapshot.voices.push_back(voice);
    PlaybackMixer mixer;
    Outputs out;

    mixer.renderTakes(snapshot, 5, out.channels.data(), 1, 4); // song samples 5..8, take starts at 7

    EXPECT_THAT(out.left, ElementsAre(0.0F, 0.0F, 1.0F, 2.0F));
}

TEST(PlaybackMixerTest, FWI03_GainAndMasterGainScaleTheTake)
{
    ProjectSnapshot snapshot;
    snapshot.masterGain = 0.5F;
    auto voice = voiceWith(take({1.0F, 1.0F, 1.0F, 1.0F}));
    voice.gain = 0.5F;
    snapshot.voices.push_back(voice);
    PlaybackMixer mixer;
    Outputs out;

    mixer.renderTakes(snapshot, 0, out.channels.data(), 1, 4);

    EXPECT_THAT(out.left, Each(0.25F));
}

TEST(PlaybackMixerTest, FWI03_InaudibleVoicesAndVoicesWithoutAudioAreSilent)
{
    ProjectSnapshot snapshot;
    auto muted = voiceWith(take({1.0F, 1.0F, 1.0F, 1.0F}));
    muted.audible = false;
    snapshot.voices.push_back(muted);
    snapshot.voices.push_back(voiceWith(nullptr));
    PlaybackMixer mixer;
    Outputs out;

    mixer.renderTakes(snapshot, 0, out.channels.data(), 1, 4);

    EXPECT_THAT(out.left, Each(0.0F));
}

TEST(PlaybackMixerTest, FWI02_VoicesAreMixedAndLongBlocksPlayInChunks)
{
    constexpr int kLength = PlaybackMixer::kChunk + 3;
    ProjectSnapshot snapshot;
    snapshot.voices.push_back(voiceWith(take(std::vector<float>(kLength, 0.25F))));
    snapshot.voices.push_back(voiceWith(take(std::vector<float>(kLength, 0.5F))));
    PlaybackMixer mixer;
    std::vector<float> samples(kLength, 0.0F);
    std::array<float*, 1> outputs{samples.data()};

    mixer.renderTakes(snapshot, 0, outputs.data(), 1, kLength);

    EXPECT_THAT(samples, Each(0.75F));
}

TEST(PlaybackMixerTest, FWI06_MonitorsTheChosenInputs)
{
    std::array<float, 4> di{0.1F, 0.1F, 0.1F, 0.1F};
    std::array<float, 4> wet{0.2F, 0.2F, 0.2F, 0.2F};
    const std::array<const float*, 3> inputs{di.data(), wet.data(), nullptr};
    ProjectSnapshot snapshot;
    VoiceSnapshot processed;
    processed.processed.monitoredInput = 1;
    VoiceSnapshot dry;
    dry.di.monitoredInput = 0;
    dry.gain = 2.0F;
    snapshot.voices = {processed, dry};
    Outputs out;

    PlaybackMixer::renderMonitoring(snapshot, inputs.data(), 3, out.channels.data(), 3, 4);

    EXPECT_THAT(out.left, Each(::testing::FloatEq(0.4F)));
}

TEST(PlaybackMixerTest, FWI06_UnmonitoredOrUnroutedInputsAreNotHeard)
{
    std::array<float, 4> di{0.1F, 0.1F, 0.1F, 0.1F};
    const std::array<const float*, 2> inputs{di.data(), nullptr};
    ProjectSnapshot snapshot;
    VoiceSnapshot notMonitored;
    VoiceSnapshot missingInput;
    missingInput.di.monitoredInput = 7;
    VoiceSnapshot inactiveInput;
    inactiveInput.processed.monitoredInput = 1;
    snapshot.voices = {notMonitored, missingInput, inactiveInput};
    Outputs out;

    PlaybackMixer::renderMonitoring(snapshot, inputs.data(), 2, out.channels.data(), 1, 4);

    EXPECT_THAT(out.left, Each(0.0F));
}

TEST(PlaybackMixerTest, FNA05_TheTranscriptionPlaysInsteadOfTheTakes)
{
    ProjectSnapshot snapshot;
    snapshot.sampleRate = 1000.0;
    snapshot.masterGain = 0.5F;
    snapshot.playsTranscription = true;
    auto voice = voiceWith(take({0.1F, 0.2F, 0.3F, 0.4F}));
    voice.gain = 0.5F;
    const auto notes = std::make_shared<const SynthNotes>(
        SynthNotes{.notes = {{.start = 0, .end = 100, .frequency = 110.0}}, .longest = 100});
    voice.notes = notes;
    snapshot.voices.push_back(voice);
    // A voice without notes is silent, as is a muted one.
    snapshot.voices.push_back(voiceWith(take({1.0F, 1.0F, 1.0F, 1.0F})));
    auto muted = voice;
    muted.audible = false;
    snapshot.voices.push_back(muted);
    PlaybackMixer mixer;
    Outputs out;

    mixer.renderTakes(snapshot, 1, out.channels.data(), 3, 4);

    for (std::size_t index = 0; index < out.left.size(); ++index)
        EXPECT_FLOAT_EQ(
            out.left[index],
            0.25F * NoteSynth::sampleAt(notes->notes.front(), 1 + static_cast<std::int64_t>(index), 1000.0));
    EXPECT_EQ(out.left, out.right);
}

std::shared_ptr<EffectChain> chainOf(const std::shared_ptr<FakeEffect>& effect)
{
    return std::make_shared<EffectChain>(std::vector<std::shared_ptr<AudioEffect>>{effect});
}

TEST(PlaybackMixerTest, FFX02_TakePlaysThroughTheChainInStereo)
{
    ProjectSnapshot snapshot;
    snapshot.masterGain = 0.5F;
    auto effect = std::make_shared<FakeEffect>(0.5F, 2.0F);
    auto voice = voiceWith(take({1.0F, 1.0F, 1.0F, 1.0F}));
    voice.di.effects = chainOf(effect);
    snapshot.voices.push_back(voice);
    PlaybackMixer mixer;
    Outputs out;

    mixer.renderTakes(snapshot, 0, out.channels.data(), 3, 4);
    EXPECT_THAT(out.left, Each(0.0F)); // left to renderEffects

    mixer.renderEffects(snapshot, true, 0, nullptr, 0, out.channels.data(), 3, 4);
    EXPECT_THAT(out.left, Each(0.25F));
    EXPECT_THAT(out.right, Each(1.0F));
}

TEST(PlaybackMixerTest, FFX03_TakeIsReadAheadByTheChainLatency)
{
    ProjectSnapshot snapshot;
    auto voice = voiceWith(take({1.0F, 2.0F, 3.0F, 4.0F, 5.0F, 6.0F}));
    voice.takeStartSample = 10;
    voice.takeLatencyOffsetSamples = 3;
    voice.di.effects = chainOf(std::make_shared<FakeEffect>(1.0F, 1.0F, 2));
    snapshot.voices.push_back(voice);
    PlaybackMixer mixer;
    Outputs out;

    // The take plays from song sample 7, ahead by the chain's 2 samples of latency: from 5.
    mixer.renderEffects(snapshot, true, 5, nullptr, 0, out.channels.data(), 1, 4);

    EXPECT_THAT(out.left, ElementsAre(1.0F, 2.0F, 3.0F, 4.0F));
}

TEST(PlaybackMixerTest, FFX02_MonitoredInputPlaysThroughTheChainOfItsSignal)
{
    const std::array<float, 4> di{0.1F, 0.2F, 0.3F, 0.4F};
    const std::array<float, 4> wet{1.0F, 1.0F, 1.0F, 1.0F};
    const std::array<const float*, 2> inputs{di.data(), wet.data()};
    ProjectSnapshot snapshot;
    VoiceSnapshot voice;
    voice.di.monitoredInput = 0;
    voice.audible = false; // monitored even while muted, like without chain
    voice.di.effects = chainOf(std::make_shared<FakeEffect>(2.0F, 2.0F));
    snapshot.voices.push_back(voice);
    PlaybackMixer mixer;
    Outputs out;

    PlaybackMixer::renderMonitoring(snapshot, inputs.data(), 2, out.channels.data(), 2, 4);
    EXPECT_THAT(out.left, Each(0.0F)); // left to renderEffects

    mixer.renderEffects(snapshot, false, 0, inputs.data(), 2, out.channels.data(), 2, 4);
    EXPECT_THAT(out.left, ElementsAre(0.2F, 0.4F, 0.6F, 0.8F));
    EXPECT_EQ(out.left, out.right);
}

TEST(PlaybackMixerTest, FFX02_BothSignalsPlayEachThroughItsOwnChain)
{
    const std::array<float, 4> di{0.1F, 0.1F, 0.1F, 0.1F};
    const std::array<float, 4> wet{0.2F, 0.2F, 0.2F, 0.2F};
    const std::array<const float*, 2> inputs{di.data(), wet.data()};
    ProjectSnapshot snapshot;
    VoiceSnapshot voice;
    voice.di.audio = take({1.0F, 1.0F, 1.0F, 1.0F});
    voice.di.effects = chainOf(std::make_shared<FakeEffect>(2.0F, 2.0F));
    voice.di.monitoredInput = 0;
    voice.processed.audio = take({0.5F, 0.5F, 0.5F, 0.5F});
    voice.processed.effects = chainOf(std::make_shared<FakeEffect>(3.0F, 3.0F, 1));
    voice.processed.monitoredInput = 1;
    snapshot.voices.push_back(voice);
    PlaybackMixer mixer;
    Outputs out;

    mixer.renderTakes(snapshot, 0, out.channels.data(), 1, 4);
    PlaybackMixer::renderMonitoring(snapshot, inputs.data(), 2, out.channels.data(), 1, 4);
    EXPECT_THAT(out.left, Each(0.0F));
    mixer.renderEffects(snapshot, true, 0, inputs.data(), 2, out.channels.data(), 1, 4);

    // DI: (1 + 0.1) * 2; processed, read ahead by its own latency of 1: (0.5 + 0.2) * 3 except the last
    // sample, which is past the take's end.
    EXPECT_THAT(out.left,
                ElementsAre(::testing::FloatEq(4.3F),
                            ::testing::FloatEq(4.3F),
                            ::testing::FloatEq(4.3F),
                            ::testing::FloatEq(2.8F)));
}

TEST(PlaybackMixerTest, FWI02_BothSignalsWithoutChainsPlayTogether)
{
    ProjectSnapshot snapshot;
    VoiceSnapshot voice;
    voice.di.audio = take({0.25F, 0.25F, 0.25F, 0.25F});
    voice.processed.audio = take({0.5F, 0.5F, 0.5F, 0.5F});
    snapshot.voices.push_back(voice);
    PlaybackMixer mixer;
    Outputs out;

    mixer.renderTakes(snapshot, 0, out.channels.data(), 1, 4);

    EXPECT_THAT(out.left, Each(0.75F));
}

TEST(PlaybackMixerTest, FFX02_ChainRunsOnSilenceWhenNothingPlaysButIsNotHeardWhileMuted)
{
    const std::array<float, 4> di{1.0F, 1.0F, 1.0F, 1.0F};
    std::array<const float*, 2> inputs{di.data(), nullptr};
    ProjectSnapshot snapshot;
    auto effect = std::make_shared<FakeEffect>(1.0F, 1.0F);
    auto muted = voiceWith(take({1.0F, 1.0F, 1.0F, 1.0F}));
    muted.audible = false;
    muted.di.effects = chainOf(effect);
    // Monitoring without a usable input adds nothing.
    auto noInput = muted;
    noInput.audible = true;
    noInput.di.audio = nullptr;
    auto missingInput = noInput;
    missingInput.di.monitoredInput = 5;
    auto inactiveInput = noInput;
    inactiveInput.di.monitoredInput = 1;
    snapshot.voices = {muted, noInput, missingInput, inactiveInput};
    PlaybackMixer mixer;
    Outputs out;

    mixer.renderEffects(snapshot, true, 0, inputs.data(), 2, out.channels.data(), 1, 4);

    EXPECT_THAT(out.left, Each(0.0F));
    EXPECT_THAT(effect->blockSizes, ElementsAre(4, 4, 4, 4)); // tails ring out
}

TEST(PlaybackMixerTest, FFX02_StoppedOrTranscriptionPlaysNoTakeThroughTheChain)
{
    ProjectSnapshot snapshot;
    auto voice = voiceWith(take({1.0F, 1.0F, 1.0F, 1.0F}));
    voice.di.effects = chainOf(std::make_shared<FakeEffect>());
    snapshot.voices.push_back(voice);
    PlaybackMixer mixer;
    Outputs out;

    mixer.renderEffects(snapshot, false, 0, nullptr, 0, out.channels.data(), 1, 4);
    snapshot.playsTranscription = true;
    mixer.renderEffects(snapshot, true, 0, nullptr, 0, out.channels.data(), 1, 4);

    EXPECT_THAT(out.left, Each(0.0F));
}

TEST(PlaybackMixerTest, FFX02_LongBlocksRunThroughTheChainInChunks)
{
    ProjectSnapshot snapshot;
    auto effect = std::make_shared<FakeEffect>();
    auto voice = voiceWith(take(std::vector<float>(600, 1.0F)));
    voice.di.effects = chainOf(effect);
    snapshot.voices.push_back(voice);
    PlaybackMixer mixer;
    std::vector<float> left(600, 0.0F);
    std::array<float*, 1> outputs{left.data()};

    mixer.renderEffects(snapshot, true, 0, nullptr, 0, outputs.data(), 1, 600);

    EXPECT_THAT(effect->blockSizes, ElementsAre(PlaybackMixer::kChunk, 600 - PlaybackMixer::kChunk));
    EXPECT_THAT(left, Each(1.0F));
}

TEST(PlaybackMixerTest, FFX02_AnEmptyChainCountsAsNone)
{
    const std::array<float, 4> wet{0.5F, 0.5F, 0.5F, 0.5F};
    const std::array<const float*, 2> inputs{nullptr, wet.data()};
    ProjectSnapshot snapshot;
    auto voice = voiceWith(take({1.0F, 1.0F, 1.0F, 1.0F}));
    voice.di.monitoredInput = 1;
    voice.di.effects = std::make_shared<EffectChain>(std::vector<std::shared_ptr<AudioEffect>>{});
    snapshot.voices.push_back(voice);
    PlaybackMixer mixer;
    Outputs out;

    mixer.renderEffects(snapshot, true, 0, inputs.data(), 2, out.channels.data(), 1, 4);
    EXPECT_THAT(out.left, Each(0.0F));
    mixer.renderTakes(snapshot, 0, out.channels.data(), 1, 4);
    PlaybackMixer::renderMonitoring(snapshot, inputs.data(), 2, out.channels.data(), 1, 4);
    EXPECT_THAT(out.left, Each(1.5F));
}

} // namespace
} // namespace snotes::engine

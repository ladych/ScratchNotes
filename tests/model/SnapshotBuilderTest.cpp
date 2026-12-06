#include "model/SnapshotBuilder.h"

#include "model/ProjectFactory.h"
#include "model/SnapshotPublisher.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace snotes::model
{
namespace
{

/// Take files the fake audio source can read.
class FakeTakeFiles
{
public:
    std::shared_ptr<const engine::TakeAudio> add(const std::string& file)
    {
        auto audio = std::make_shared<const engine::TakeAudio>(std::vector<float>{0.5F});
        files_[file] = audio;
        return audio;
    }

    [[nodiscard]] TakeAudioSource source()
    {
        return [this](const std::string& file) -> std::shared_ptr<const engine::TakeAudio>
        {
            requested.push_back(file);
            const auto found = files_.find(file);
            if (found == files_.end())
                return nullptr;
            return found->second;
        };
    }

    std::vector<std::string> requested;

private:
    std::map<std::string, std::shared_ptr<const engine::TakeAudio>> files_;
};

class SnapshotBuilderTest : public ::testing::Test
{
protected:
    Voice addVoice(const std::string& id, int input)
    {
        return project.addVoice(
            {.id = id, .name = id, .profileId = "guitar6-e", .inputDi = input, .inputWet = kNoInput});
    }

    [[nodiscard]] std::unique_ptr<const engine::ProjectSnapshot> build()
    {
        return SnapshotBuilder::build(project, files.source(), [this] { return scoreNotes; });
    }

    /// Builds with the chains given: every voice gets `di` as DI chain and `processed` as the chain of the
    /// processed signal.
    [[nodiscard]] std::unique_ptr<const engine::ProjectSnapshot>
    buildWithChains(const std::shared_ptr<engine::EffectChain>& di,
                    const std::shared_ptr<engine::EffectChain>& processed)
    {
        return SnapshotBuilder::build(
            project,
            files.source(),
            [this] { return scoreNotes; },
            [&](const Voice& /*voice*/, Signal signal) { return signal == Signal::di ? di : processed; });
    }

    /// A voice recording both signals, monitoring the processed one, with a take of both.
    void addBothSignals()
    {
        auto voice = addVoice("v1", 0);
        voice.setInputWet(1);
        voice.setMonitor(engine::MonitorSource::processed);
        voice.addTake({.id = "t1", .diFile = "audio/t1 DI.wav", .wetFile = "audio/t1 bearbeitet.wav"});
    }

    static std::shared_ptr<engine::EffectChain> chain()
    {
        return std::make_shared<engine::EffectChain>(std::vector<std::shared_ptr<engine::AudioEffect>>{});
    }

    juce::ValueTree tree = ProjectFactory::createDefault("Notizen");
    Project project{tree, nullptr};
    FakeTakeFiles files;
    std::vector<ScoreVoiceNotes> scoreNotes;
};

TEST_F(SnapshotBuilderTest, FWI03_CopiesVoiceAndMixSettings)
{
    auto voice = addVoice("v1", 2);
    voice.setInputWet(3);
    voice.setGain(0.5);
    voice.setMonitor(engine::MonitorSource::di);
    project.mix().setMasterGain(2.0);

    const auto snapshot = build();

    EXPECT_DOUBLE_EQ(snapshot->sampleRate, 48000.0);
    EXPECT_FLOAT_EQ(snapshot->masterGain, 2.0F);
    ASSERT_EQ(snapshot->voices.size(), 1U);
    const auto& entry = snapshot->voices[0];
    EXPECT_EQ(entry.di.monitoredInput, 2);
    EXPECT_EQ(entry.processed.monitoredInput, -1);
    EXPECT_FLOAT_EQ(entry.gain, 0.5F);
    EXPECT_TRUE(entry.audible);
    EXPECT_EQ(entry.di.audio, nullptr);
    EXPECT_EQ(entry.processed.audio, nullptr);
    EXPECT_EQ(entry.di.effects, nullptr);
    EXPECT_DOUBLE_EQ(snapshot->clickBpm, 0.0);
}

TEST_F(SnapshotBuilderTest, FWI02_PlaysTheProcessedChannelIfRecorded)
{
    const auto wet = files.add("audio/t1 bearbeitet.wav");
    files.add("audio/t1 DI.wav");
    addVoice("v1", 0).addTake(
        {.id = "t1", .diFile = "audio/t1 DI.wav", .wetFile = "audio/t1 bearbeitet.wav"});

    const auto snapshot = build();
    EXPECT_EQ(snapshot->voices[0].processed.audio, wet);
    EXPECT_EQ(snapshot->voices[0].di.audio, nullptr);
}

TEST_F(SnapshotBuilderTest, FWI02_PlaysTheDiChannelWithoutProcessedOne)
{
    const auto di = files.add("audio/t1 DI.wav");
    addVoice("v1", 0).addTake({.id = "t1", .diFile = "audio/t1 DI.wav"});

    const auto snapshot = build();
    EXPECT_EQ(snapshot->voices[0].di.audio, di);
    EXPECT_EQ(snapshot->voices[0].processed.audio, nullptr);
}

TEST_F(SnapshotBuilderTest, FWI06_MonitoringProcessedHearsTheProcessedInputOnly)
{
    addBothSignals();
    auto voice = addVoice("v2", 2);
    voice.setMonitor(engine::MonitorSource::processed);
    addVoice("v3", 3);

    const auto snapshot = build();

    EXPECT_EQ(snapshot->voices[0].processed.monitoredInput, 1);
    EXPECT_EQ(snapshot->voices[0].di.monitoredInput, -1);
    // Without a processed input nothing is heard, as before the second chain.
    EXPECT_EQ(snapshot->voices[1].processed.monitoredInput, kNoInput);
    EXPECT_EQ(snapshot->voices[1].di.monitoredInput, -1);
    EXPECT_EQ(snapshot->voices[2].di.monitoredInput, -1);
    EXPECT_EQ(snapshot->voices[2].processed.monitoredInput, -1);
}

TEST_F(SnapshotBuilderTest, FFX01_AsksForTheChainOfBothSignalsOfEveryVoice)
{
    addVoice("v1", 0);
    addVoice("v2", 1);
    const auto amp = chain();
    const auto hall = chain();
    std::vector<std::string> asked;

    const auto snapshot = SnapshotBuilder::build(
        project,
        files.source(),
        [this] { return scoreNotes; },
        [&](const Voice& voice, Signal signal) -> std::shared_ptr<engine::EffectChain>
        {
            asked.push_back(voice.id() + (signal == Signal::di ? " DI" : " bearbeitet"));
            if (voice.id() != "v1")
                return nullptr;
            return signal == Signal::di ? amp : hall;
        });

    EXPECT_EQ(asked, (std::vector<std::string>{"v1 DI", "v1 bearbeitet", "v2 DI", "v2 bearbeitet"}));
    EXPECT_EQ(snapshot->voices[0].di.effects, amp);
    EXPECT_EQ(snapshot->voices[0].processed.effects, hall);
    EXPECT_EQ(snapshot->voices[1].di.effects, nullptr);
    EXPECT_EQ(snapshot->voices[1].processed.effects, nullptr);
}

TEST_F(SnapshotBuilderTest, FFX02_DiChainMakesTheProcessedSoundFromTheDi)
{
    const auto di = files.add("audio/t1 DI.wav");
    files.add("audio/t1 bearbeitet.wav");
    addBothSignals();

    const auto snapshot = buildWithChains(chain(), nullptr);
    const auto& voice = snapshot->voices[0];

    EXPECT_EQ(voice.di.audio, di);
    EXPECT_EQ(voice.processed.audio, nullptr);
    EXPECT_EQ(voice.di.monitoredInput, 0);
    EXPECT_EQ(voice.processed.monitoredInput, -1);
}

TEST_F(SnapshotBuilderTest, FFX02_ProcessedChainRunsOnTheProcessedSignal)
{
    files.add("audio/t1 DI.wav");
    const auto wet = files.add("audio/t1 bearbeitet.wav");
    addBothSignals();

    const auto snapshot = buildWithChains(nullptr, chain());
    const auto& voice = snapshot->voices[0];

    EXPECT_EQ(voice.di.audio, nullptr);
    EXPECT_EQ(voice.processed.audio, wet);
    EXPECT_EQ(voice.di.monitoredInput, -1);
    EXPECT_EQ(voice.processed.monitoredInput, 1);
}

TEST_F(SnapshotBuilderTest, FFX02_WithBothChainsBothSignalsAreHeard)
{
    const auto di = files.add("audio/t1 DI.wav");
    const auto wet = files.add("audio/t1 bearbeitet.wav");
    addBothSignals();

    const auto snapshot = buildWithChains(chain(), chain());
    const auto& voice = snapshot->voices[0];

    EXPECT_EQ(voice.di.audio, di);
    EXPECT_EQ(voice.processed.audio, wet);
    EXPECT_EQ(voice.di.monitoredInput, 0);
    EXPECT_EQ(voice.processed.monitoredInput, 1);
}

TEST_F(SnapshotBuilderTest, FFX02_ProcessedChainWithoutProcessedTakePlaysTheDi)
{
    const auto di = files.add("audio/t1 DI.wav");
    addVoice("v1", 0).addTake({.id = "t1", .diFile = "audio/t1 DI.wav"});

    const auto snapshot = buildWithChains(nullptr, chain());
    const auto& voice = snapshot->voices[0];

    EXPECT_EQ(voice.di.audio, di);
    EXPECT_EQ(voice.processed.audio, nullptr);
}

TEST_F(SnapshotBuilderTest, FFX02_MonitoringDiHearsTheDiInputThroughTheDiChainOnly)
{
    addBothSignals();
    project.voice(0).setMonitor(engine::MonitorSource::di);

    const auto snapshot = buildWithChains(chain(), chain());
    const auto& voice = snapshot->voices[0];

    EXPECT_EQ(voice.di.monitoredInput, 0);
    EXPECT_EQ(voice.processed.monitoredInput, -1);
}

TEST_F(SnapshotBuilderTest, FPJ03_MissingTakeFilePlaysNothing)
{
    addVoice("v1", 0).addTake({.id = "t1", .diFile = "audio/weg.wav"});

    const auto snapshot = build();

    EXPECT_EQ(snapshot->voices[0].di.audio, nullptr);
    EXPECT_EQ(files.requested, std::vector<std::string>{"audio/weg.wav"});
}

TEST_F(SnapshotBuilderTest, FWI07_CarriesTheClickTempoWhileTheClickIsOn)
{
    auto mix = project.mix();
    mix.setClickBpm(90.0);
    EXPECT_DOUBLE_EQ(build()->clickBpm, 0.0);

    mix.setClickOn(true);
    EXPECT_DOUBLE_EQ(build()->clickBpm, 90.0);
}

TEST_F(SnapshotBuilderTest, FAU04_CarriesThePositionOfTheActiveTake)
{
    addVoice("v1", 0).addTake(
        {.id = "t1", .diFile = "audio/t1.wav", .startSample = 48000, .latencyOffsetSamples = 240});

    const auto snapshot = build();

    EXPECT_EQ(snapshot->voices[0].takeStartSample, 48000);
    EXPECT_EQ(snapshot->voices[0].takeLatencyOffsetSamples, 240);
}

TEST_F(SnapshotBuilderTest, FWI03_MutedVoiceIsSilent)
{
    addVoice("v1", 0).setMuted(true);
    addVoice("v2", 1);

    const auto snapshot = build();

    EXPECT_FALSE(snapshot->voices[0].audible);
    EXPECT_TRUE(snapshot->voices[1].audible);
}

TEST_F(SnapshotBuilderTest, FWI03_SoloSilencesTheOtherVoices)
{
    addVoice("v1", 0);
    addVoice("v2", 1).setSolo(true);
    auto mutedSolo = addVoice("v3", 2);
    mutedSolo.setSolo(true);
    mutedSolo.setMuted(true);

    const auto snapshot = build();

    EXPECT_FALSE(snapshot->voices[0].audible);
    EXPECT_TRUE(snapshot->voices[1].audible);
    EXPECT_FALSE(snapshot->voices[2].audible);
}

TEST_F(SnapshotBuilderTest, FNA05_TheTranscriptionPlaysTheNotesOfTheVoiceWithTheSameName)
{
    addVoice("Bass", 0);
    addVoice("Gitarre", 1);
    addVoice("Gitarre", 2);
    addVoice("Leer", 3);
    const auto notes = [](std::int64_t start)
    {
        return std::make_shared<const engine::SynthNotes>(engine::SynthNotes{
            .notes = {{.start = start, .end = start + 1, .frequency = 110.0}}, .longest = 1});
    };
    scoreNotes = {{.name = "Gitarre", .notes = notes(1)},
                  {.name = "Bass", .notes = notes(2)},
                  {.name = "Gitarre", .notes = notes(3)},
                  {.name = "Leer", .notes = nullptr}};
    EXPECT_FALSE(build()->playsTranscription);
    EXPECT_EQ(build()->voices[0].notes, nullptr);

    project.setPlayback(Project::Playback::transcription);
    const auto snapshot = build();

    EXPECT_TRUE(snapshot->playsTranscription);
    EXPECT_EQ(snapshot->voices[0].notes->notes.front().start, 2);
    EXPECT_EQ(snapshot->voices[1].notes->notes.front().start, 1);
    EXPECT_EQ(snapshot->voices[2].notes->notes.front().start, 3);
    EXPECT_EQ(snapshot->voices[3].notes, nullptr);
}

TEST(SnapshotPublisherTest, FPJ04_PublishesOnStartAndAfterEveryChange)
{
    juce::UndoManager undoManager;
    auto tree = ProjectFactory::createDefault("Notizen");
    ProjectSnapshotExchange exchange;
    FakeTakeFiles files;
    const SnapshotPublisher publisher{
        tree, exchange, files.source(), [] { return std::vector<ScoreVoiceNotes>{}; }};

    ASSERT_NE(exchange.acquire(), nullptr);
    EXPECT_TRUE(exchange.acquire()->voices.empty());

    Project project{tree, &undoManager};
    project.addVoice({.id = "v1", .name = "Gitarre", .profileId = "guitar6-e", .inputDi = 0});
    EXPECT_EQ(exchange.acquire()->voices.size(), 1U);

    undoManager.undo();
    EXPECT_TRUE(exchange.acquire()->voices.empty());
}

} // namespace
} // namespace snotes::model

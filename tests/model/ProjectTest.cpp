#include "model/Project.h"

#include "model/ModelIds.h"
#include "model/ProjectFactory.h"

#include <gtest/gtest.h>

namespace snotes::model
{
namespace
{

class ProjectTest : public ::testing::Test
{
protected:
    Voice addGuitar()
    {
        return project.addVoice(
            {.id = "v1", .name = "Gitarre", .profileId = "guitar6-e", .inputDi = 0, .inputWet = 1});
    }

    static TakeData takeData(const std::string& id)
    {
        return {.id = id,
                .diFile = "audio/" + id + "-di.wav",
                .wetFile = "audio/" + id + "-wet.wav",
                .startSample = 480,
                .latencyOffsetSamples = 96,
                .recordedAt = "2026-10-17T09:40:00"};
    }

    juce::UndoManager undoManager;
    juce::ValueTree tree = ProjectFactory::createDefault("Notizen");
    Project project{tree, &undoManager};
};

TEST_F(ProjectTest, FPJ01_NewProjectHasNameSampleRateAndNoVoices)
{
    EXPECT_EQ(project.name(), "Notizen");
    EXPECT_DOUBLE_EQ(project.sampleRate(), 48000.0);
    EXPECT_EQ(project.numVoices(), 0);
    EXPECT_DOUBLE_EQ(project.mix().masterGain(), 1.0);
    EXPECT_TRUE(tree.getChildWithName(ids::beatGrid).isValid());
}

TEST_F(ProjectTest, FNA02_TheViewIsSavedWithoutUndo)
{
    EXPECT_EQ(project.view(), Project::View::both);

    project.setView(Project::View::notes);
    EXPECT_EQ(project.view(), Project::View::notes);
    EXPECT_EQ(tree[ids::view].toString(), "notes");
    project.setView(Project::View::tracks);
    EXPECT_EQ(project.view(), Project::View::tracks);
    project.setView(Project::View::both);
    EXPECT_EQ(project.view(), Project::View::both);
    EXPECT_FALSE(undoManager.canUndo());

    tree.setProperty(ids::view, "unbekannt", nullptr);
    EXPECT_EQ(project.view(), Project::View::both);
}

TEST_F(ProjectTest, FNA05_WhatPlaysIsSavedWithoutUndo)
{
    EXPECT_EQ(project.playback(), Project::Playback::recording);

    project.setPlayback(Project::Playback::transcription);
    EXPECT_EQ(project.playback(), Project::Playback::transcription);
    EXPECT_EQ(tree[ids::playback].toString(), "transcription");
    project.setPlayback(Project::Playback::recording);
    EXPECT_EQ(project.playback(), Project::Playback::recording);
    EXPECT_FALSE(undoManager.canUndo());
}

TEST_F(ProjectTest, FPJ01_RenamesTheProject)
{
    project.setName("Probe Dienstag");

    EXPECT_EQ(project.name(), "Probe Dienstag");
}

TEST_F(ProjectTest, FAU01_AddedVoiceKeepsItsSettings)
{
    const auto voice = addGuitar();

    ASSERT_EQ(project.numVoices(), 1);
    EXPECT_EQ(project.voice(0).id(), "v1");
    EXPECT_EQ(voice.name(), "Gitarre");
    EXPECT_EQ(voice.profileId(), "guitar6-e");
    EXPECT_EQ(voice.inputDi(), 0);
    EXPECT_EQ(voice.inputWet(), 1);
    EXPECT_DOUBLE_EQ(voice.gain(), 1.0);
    EXPECT_FALSE(voice.isMuted());
    EXPECT_FALSE(voice.isSolo());
    EXPECT_EQ(voice.monitor(), engine::MonitorSource::off);
    EXPECT_EQ(voice.numTakes(), 0);
    EXPECT_FALSE(voice.activeTake().has_value());
}

TEST_F(ProjectTest, FAU01_ChangesVoiceSettings)
{
    auto voice = addGuitar();

    voice.setName("Bass");
    voice.setProfileId("bass4-e");
    voice.setInputDi(2);
    voice.setInputWet(kNoInput);
    voice.setGain(0.5);
    voice.setMuted(true);
    voice.setSolo(true);
    voice.setMonitor(engine::MonitorSource::di);

    EXPECT_EQ(voice.name(), "Bass");
    EXPECT_EQ(voice.profileId(), "bass4-e");
    EXPECT_EQ(voice.inputDi(), 2);
    EXPECT_EQ(voice.inputWet(), kNoInput);
    EXPECT_DOUBLE_EQ(voice.gain(), 0.5);
    EXPECT_TRUE(voice.isMuted());
    EXPECT_TRUE(voice.isSolo());
    EXPECT_EQ(voice.monitor(), engine::MonitorSource::di);

    voice.setMuted(false);
    voice.setSolo(false);
    voice.setMonitor(engine::MonitorSource::processed);
    EXPECT_FALSE(voice.isMuted());
    EXPECT_FALSE(voice.isSolo());
    EXPECT_EQ(voice.monitor(), engine::MonitorSource::processed);
    voice.setMonitor(engine::MonitorSource::off);
    EXPECT_EQ(voice.monitor(), engine::MonitorSource::off);
}

TEST_F(ProjectTest, FWI06_UnknownMonitorValuesMeanOff)
{
    auto voice = addGuitar();

    juce::ValueTree{voice.tree()}.setProperty(ids::monitor, 7, nullptr);

    EXPECT_EQ(voice.monitor(), engine::MonitorSource::off);
}

TEST_F(ProjectTest, FWI03_GainIsClampedToPlusTwelveDecibels)
{
    auto voice = addGuitar();

    voice.setGain(10.0);
    EXPECT_DOUBLE_EQ(voice.gain(), 4.0);
    voice.setGain(-1.0);
    EXPECT_DOUBLE_EQ(voice.gain(), 0.0);

    project.mix().setMasterGain(5.0);
    EXPECT_DOUBLE_EQ(project.mix().masterGain(), 4.0);
}

TEST_F(ProjectTest, FWI07_ClickIsOffWith120BeatsPerMinuteByDefault)
{
    EXPECT_FALSE(project.mix().isClickOn());
    EXPECT_DOUBLE_EQ(project.mix().clickBpm(), 120.0);
}

TEST_F(ProjectTest, FWI07_ClickTempoIsClamped)
{
    auto mix = project.mix();
    mix.setClickOn(true);
    mix.setClickBpm(500.0);
    EXPECT_TRUE(mix.isClickOn());
    EXPECT_DOUBLE_EQ(mix.clickBpm(), 300.0);
    mix.setClickBpm(10.0);
    EXPECT_DOUBLE_EQ(mix.clickBpm(), 30.0);
    mix.setClickOn(false);
    EXPECT_FALSE(mix.isClickOn());
}

TEST_F(ProjectTest, FAU01_FindsVoicesById)
{
    addGuitar();

    EXPECT_EQ(project.findVoice("v1")->name(), "Gitarre");
    EXPECT_FALSE(project.findVoice("v2").has_value());
}

TEST_F(ProjectTest, FAU01_RemovesVoices)
{
    addGuitar();

    project.removeVoice(0);

    EXPECT_EQ(project.numVoices(), 0);
}

TEST_F(ProjectTest, FAU04_NewTakeBecomesActive)
{
    auto voice = addGuitar();

    voice.addTake(takeData("t1"));
    const auto take = voice.addTake(takeData("t2"));

    EXPECT_EQ(voice.numTakes(), 2);
    EXPECT_EQ(voice.take(0).id(), "t1");
    EXPECT_EQ(voice.activeTake()->id(), "t2");
    EXPECT_EQ(take.diFile(), "audio/t2-di.wav");
    EXPECT_EQ(take.wetFile(), "audio/t2-wet.wav");
    EXPECT_EQ(take.startSample(), 480);
    EXPECT_EQ(take.latencyOffsetSamples(), 96);
    EXPECT_EQ(take.recordedAt(), "2026-10-17T09:40:00");
    EXPECT_FALSE(take.isAudioMissing());
}

TEST_F(ProjectTest, FAU04_TakeDataRoundTrips)
{
    auto voice = addGuitar();
    const auto data = takeData("t1");

    const auto read = voice.addTake(data).data();

    EXPECT_EQ(read.id, data.id);
    EXPECT_EQ(read.diFile, data.diFile);
    EXPECT_EQ(read.wetFile, data.wetFile);
    EXPECT_EQ(read.startSample, data.startSample);
    EXPECT_EQ(read.latencyOffsetSamples, data.latencyOffsetSamples);
    EXPECT_EQ(read.recordedAt, data.recordedAt);
}

TEST_F(ProjectTest, FAU04_TakeWithoutProcessedSignalHasNoWetFile)
{
    auto voice = addGuitar();
    auto data = takeData("t1");
    data.wetFile.clear();

    const auto take = voice.addTake(data);

    EXPECT_EQ(take.wetFile(), "");
    EXPECT_FALSE(take.tree().hasProperty(ids::wetFile));
}

TEST_F(ProjectTest, FTX01_TakesRememberTheirNotesWithoutUndo)
{
    auto voice = addGuitar();
    auto take = voice.addTake(takeData("t1"));
    EXPECT_EQ(take.notesFile(), "");
    EXPECT_EQ(take.noteCount(), 0);
    EXPECT_FALSE(take.hasNotes());
    undoManager.clearUndoHistory();

    take.setNotes("audio/Stimme 1 Take 1 DI.notes.csv", 42);

    EXPECT_EQ(take.notesFile(), "audio/Stimme 1 Take 1 DI.notes.csv");
    EXPECT_EQ(take.noteCount(), 42);
    EXPECT_TRUE(take.hasNotes());
    EXPECT_FALSE(undoManager.canUndo());

    take.clearNotes();

    EXPECT_FALSE(take.tree().hasProperty(ids::notesFile));
    EXPECT_FALSE(take.tree().hasProperty(ids::noteCount));
}

TEST_F(ProjectTest, FTX09_TakesRememberOnsetsAndEventsWithTheirNotes)
{
    auto voice = addGuitar();
    auto take = voice.addTake(takeData("t1"));
    EXPECT_EQ(take.onsetsFile(), "");
    EXPECT_EQ(take.eventsFile(), "");
    EXPECT_EQ(take.eventCount(), 0);
    undoManager.clearUndoHistory();

    take.setNotes("audio/t1.notes.csv", 42);
    take.setOnsets("audio/t1.onsets.csv");
    take.setEvents("audio/t1.events.csv", 17);

    EXPECT_EQ(take.onsetsFile(), "audio/t1.onsets.csv");
    EXPECT_EQ(take.eventsFile(), "audio/t1.events.csv");
    EXPECT_EQ(take.eventCount(), 17);
    EXPECT_FALSE(undoManager.canUndo());

    take.clearEvents();
    EXPECT_EQ(take.eventsFile(), "");
    EXPECT_FALSE(take.tree().hasProperty(ids::eventCount));
    EXPECT_EQ(take.onsetsFile(), "audio/t1.onsets.csv");

    take.setEvents("audio/t1.events.csv", 17);
    take.clearNotes();
    EXPECT_FALSE(take.tree().hasProperty(ids::onsetsFile));
    EXPECT_FALSE(take.tree().hasProperty(ids::eventsFile));
}

TEST_F(ProjectTest, FKO04_TakesKeepTheCorrectionsOfTheirNotesWithUndo)
{
    auto voice = addGuitar();
    auto take = voice.addTake(takeData("t1"));
    EXPECT_TRUE(take.noteEdits().empty());
    undoManager.beginNewTransaction();

    const rhythm::NoteEdit deleted{.seconds = 1.5, .pitch = 40, .deleted = true};
    const rhythm::NoteEdit moved{.seconds = 2.0, .pitch = 45, .toPitch = 47, .string = 2, .durationTicks = 6};
    auto node = take.tree();
    node.appendChild(juce::ValueTree{"OTHER"}, nullptr);
    take.setNoteEdit(deleted);
    take.setNoteEdit(moved);
    EXPECT_EQ(take.noteEdits(), (std::vector<rhythm::NoteEdit>{deleted, moved}));
    undoManager.beginNewTransaction();

    // The same note gets its edit replaced.
    const rhythm::NoteEdit again{.seconds = 2.00001, .pitch = 45, .toPitch = 48};
    take.setNoteEdit(again);
    EXPECT_EQ(take.noteEdits(), (std::vector<rhythm::NoteEdit>{deleted, again}));

    undoManager.undo();
    EXPECT_EQ(take.noteEdits(), (std::vector<rhythm::NoteEdit>{deleted, moved}));
    undoManager.undo();
    EXPECT_TRUE(take.noteEdits().empty());
}

TEST_F(ProjectTest, FAU04_MovesTakes)
{
    auto voice = addGuitar();
    auto take = voice.addTake(takeData("t1"));

    take.setStartSample(1000);
    take.setLatencyOffsetSamples(-12);

    EXPECT_EQ(take.startSample(), 1000);
    EXPECT_EQ(take.latencyOffsetSamples(), -12);
}

TEST_F(ProjectTest, FAU04_FindsTheIndexOfATake)
{
    auto voice = addGuitar();
    voice.addTake(takeData("t1"));
    voice.addTake(takeData("t2"));

    EXPECT_EQ(voice.takeIndex("t2"), 1);
    EXPECT_EQ(voice.takeIndex("t9"), -1);
}

TEST_F(ProjectTest, FAU04_KnowsTheIndexOfTheActiveTake)
{
    auto voice = addGuitar();
    EXPECT_EQ(voice.activeTakeIndex(), -1);

    voice.addTake(takeData("t1"));
    voice.addTake(takeData("t2"));

    EXPECT_EQ(voice.activeTakeIndex(), 1);
}

TEST_F(ProjectTest, FAU04_ChoosesTheActiveTake)
{
    auto voice = addGuitar();
    voice.addTake(takeData("t1"));
    voice.addTake(takeData("t2"));

    voice.setActiveTake("t1");
    EXPECT_EQ(voice.activeTake()->id(), "t1");

    voice.setActiveTake("unknown");
    EXPECT_EQ(voice.activeTake()->id(), "t1");
    EXPECT_FALSE(voice.findTake("unknown").has_value());
}

TEST_F(ProjectTest, FAU04_RemovingTheActiveTakeActivatesTheLastOne)
{
    auto voice = addGuitar();
    voice.addTake(takeData("t1"));
    voice.addTake(takeData("t2"));
    voice.addTake(takeData("t3"));
    voice.setActiveTake("t2");

    voice.removeTake(1);

    EXPECT_EQ(voice.numTakes(), 2);
    EXPECT_EQ(voice.activeTake()->id(), "t3");
}

TEST_F(ProjectTest, FAU04_RemovingAnotherTakeKeepsTheActiveOne)
{
    auto voice = addGuitar();
    voice.addTake(takeData("t1"));
    voice.addTake(takeData("t2"));

    voice.removeTake(0);

    EXPECT_EQ(voice.activeTake()->id(), "t2");
}

TEST_F(ProjectTest, FAU04_RemovingTheLastTakeLeavesNoActiveTake)
{
    auto voice = addGuitar();
    voice.addTake(takeData("t1"));

    voice.removeTake(0);

    EXPECT_FALSE(voice.activeTake().has_value());
}

TEST_F(ProjectTest, FFX01_EffectChainIsEditedWithUndo)
{
    auto voice = addGuitar();
    EXPECT_EQ(voice.numEffects(Signal::di), 0);
    EXPECT_FALSE(voice.findEffect("e1").has_value());

    undoManager.beginNewTransaction();
    voice.addEffect(Signal::di, {.id = "e1", .pluginId = "VST3-Amp-1", .name = "Amp"});
    voice.addEffect(Signal::di, {.id = "e2", .pluginId = "VST3-Hall-2", .name = "Hall"});
    ASSERT_EQ(voice.numEffects(Signal::di), 2);
    EXPECT_EQ(voice.effect(Signal::di, 0).id(), "e1");
    EXPECT_EQ(voice.effect(Signal::di, 0).pluginId(), "VST3-Amp-1");
    EXPECT_EQ(voice.effect(Signal::di, 0).name(), "Amp");
    EXPECT_FALSE(voice.effect(Signal::di, 0).isBypassed());
    EXPECT_EQ(voice.findEffect("e2")->name(), "Hall");

    undoManager.beginNewTransaction();
    voice.moveEffect(Signal::di, 1, 0);
    EXPECT_EQ(voice.effect(Signal::di, 0).id(), "e2");
    undoManager.beginNewTransaction();
    voice.effect(Signal::di, 0).setBypassed(true);
    EXPECT_TRUE(voice.effect(Signal::di, 0).isBypassed());
    undoManager.beginNewTransaction();
    voice.removeEffect(Signal::di, 0);
    EXPECT_EQ(voice.numEffects(Signal::di), 1);

    undoManager.undo();
    undoManager.undo();
    EXPECT_FALSE(voice.effect(Signal::di, 0).isBypassed());
    undoManager.undo();
    EXPECT_EQ(voice.effect(Signal::di, 0).id(), "e1");
    undoManager.undo();
    EXPECT_EQ(voice.numEffects(Signal::di), 0);
}

TEST_F(ProjectTest, FFX01_MovingIgnoresIndexesOutsideTheChain)
{
    auto voice = addGuitar();
    voice.addEffect(Signal::di, {.id = "e1", .pluginId = "p1", .name = "A"});
    voice.addEffect(Signal::di, {.id = "e2", .pluginId = "p2", .name = "B"});

    voice.moveEffect(Signal::di, -1, 0);
    voice.moveEffect(Signal::di, 2, 0);
    voice.moveEffect(Signal::di, 0, -1);
    voice.moveEffect(Signal::di, 0, 2);
    voice.moveEffect(Signal::di, 1, 1);

    EXPECT_EQ(voice.effect(Signal::di, 0).id(), "e1");
    EXPECT_EQ(voice.effect(Signal::di, 1).id(), "e2");
}

TEST_F(ProjectTest, FFX01_DiAndProcessedSignalHaveTheirOwnChains)
{
    auto voice = addGuitar();
    voice.addEffect(Signal::di, {.id = "amp", .pluginId = "p1", .name = "Amp"});
    undoManager.beginNewTransaction();
    voice.addEffect(Signal::processed, {.id = "hall", .pluginId = "p2", .name = "Hall"});
    voice.addEffect(Signal::processed, {.id = "eq", .pluginId = "p3", .name = "EQ"});

    EXPECT_EQ(voice.numEffects(Signal::di), 1);
    ASSERT_EQ(voice.numEffects(Signal::processed), 2);
    EXPECT_EQ(voice.effect(Signal::processed, 0).id(), "hall");
    // The DI chain keeps the element of the single chain before, so older projects load it as the DI chain.
    EXPECT_EQ(voice.tree().getChildWithName(ids::effects).getChild(0)[ids::id].toString(), "amp");
    EXPECT_EQ(voice.tree().getChildWithName(ids::effectsWet).getNumChildren(), 2);
    EXPECT_EQ(voice.findEffect("amp")->name(), "Amp");
    EXPECT_EQ(voice.findEffect("eq")->name(), "EQ");

    undoManager.beginNewTransaction();
    voice.moveEffect(Signal::processed, 1, 0);
    EXPECT_EQ(voice.effect(Signal::processed, 0).id(), "eq");
    voice.removeEffect(Signal::processed, 0);
    EXPECT_EQ(voice.numEffects(Signal::processed), 1);
    EXPECT_EQ(voice.numEffects(Signal::di), 1);

    undoManager.undo();
    undoManager.undo();
    EXPECT_EQ(voice.numEffects(Signal::processed), 0);
    EXPECT_EQ(voice.numEffects(Signal::di), 1);
}

TEST_F(ProjectTest, FFX06_PluginStateIsStoredWithoutUndo)
{
    auto voice = addGuitar();
    auto effect = voice.addEffect(Signal::di, {.id = "e1", .pluginId = "p1", .name = "A"});
    EXPECT_EQ(effect.state(), "");
    undoManager.beginNewTransaction();

    effect.setState("QUJD");

    EXPECT_EQ(voice.effect(Signal::di, 0).state(), "QUJD");
    undoManager.undo(); // undoes adding the effect, not the state
    EXPECT_EQ(voice.numEffects(Signal::di), 0);
}

TEST_F(ProjectTest, FPJ04_ChangesCanBeUndone)
{
    addGuitar();
    undoManager.beginNewTransaction();
    project.voice(0).setName("Bass");

    undoManager.undo();
    EXPECT_EQ(project.voice(0).name(), "Gitarre");

    undoManager.undo();
    EXPECT_EQ(project.numVoices(), 0);

    undoManager.redo();
    EXPECT_EQ(project.numVoices(), 1);
}

TEST_F(ProjectTest, FPJ03_ReadsTheMissingAudioMarker)
{
    auto voice = addGuitar();
    auto take = voice.addTake(takeData("t1"));
    juce::ValueTree marked = take.tree();
    marked.setProperty(ids::audioMissing, true, nullptr);

    EXPECT_TRUE(voice.take(0).isAudioMissing());
}

TEST_F(ProjectTest, FPJ02_AddsMissingSectionsToOldFiles)
{
    juce::ValueTree bare{ids::project};
    juce::ValueTree voices{ids::voices};
    voices.appendChild(juce::ValueTree{ids::voice}, nullptr);
    bare.appendChild(voices, nullptr);

    ProjectFactory::addMissingSections(bare);

    EXPECT_TRUE(bare.getChildWithName(ids::beatGrid).isValid());
    EXPECT_DOUBLE_EQ(Project(bare, nullptr).mix().masterGain(), 1.0);
    EXPECT_EQ(Project(bare, nullptr).voice(0).numTakes(), 0);
    EXPECT_TRUE(bare.getChildWithName(ids::voices).getChild(0).getChildWithName(ids::takes).isValid());
}

TEST_F(ProjectTest, FPJ02_KeepsAnExistingMasterGain)
{
    project.mix().setMasterGain(0.5);

    ProjectFactory::addMissingSections(tree);

    EXPECT_DOUBLE_EQ(project.mix().masterGain(), 0.5);
}

} // namespace
} // namespace snotes::model

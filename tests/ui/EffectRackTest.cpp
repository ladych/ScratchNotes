#include "ui/EffectRack.h"

#include "model/FakeIdGenerator.h"
#include "model/ProjectFactory.h"
#include "ui/FakePluginHost.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace snotes::ui
{
namespace
{

constexpr auto kDi = model::Signal::di;
constexpr auto kProcessed = model::Signal::processed;

class EffectRackTest : public ::testing::Test
{
protected:
    EffectRackTest()
    {
        project.addVoice({.id = "v1", .name = "Gitarre", .profileId = "guitar6-e", .inputDi = 0});
        project.addVoice({.id = "v2", .name = "Bass", .profileId = "bass4-e", .inputDi = 1});
        host.install("amp", 48);
        host.install("hall", 96);
        undoManager.clearUndoHistory();
    }

    static PluginDescription plugin(const std::string& id) { return {.id = id, .name = id + " Name"}; }

    [[nodiscard]] model::Voice voice(int index) const { return project.voice(index); }

    juce::UndoManager undoManager;
    juce::ValueTree tree = model::ProjectFactory::createDefault("Notizen");
    model::Project project{tree, &undoManager};
    FakePluginHost host;
    model::FakeIdGenerator ids;
    double deviceRate = 96000.0;
    EffectRack rack{tree, undoManager, host, ids, [this] { return deviceRate; }};
};

TEST_F(EffectRackTest, FFX01_AddsPluginsToTheChainOfAVoice)
{
    EXPECT_TRUE(rack.add("v1", kDi, plugin("amp")));
    EXPECT_TRUE(rack.add("v1", kDi, plugin("hall")));

    const auto rows = rack.rows("v1", kDi);
    ASSERT_EQ(rows.size(), 2U);
    EXPECT_EQ(rows[0].id, "id-1");
    EXPECT_EQ(rows[0].name, "amp Name");
    EXPECT_FALSE(rows[0].bypassed);
    EXPECT_FALSE(rows[0].missing);
    EXPECT_EQ(voice(0).effect(kDi, 1).pluginId(), "hall");
    EXPECT_TRUE(rack.rows("v2", kDi).empty());
    EXPECT_TRUE(rack.rows("unknown", kDi).empty());
    // Loaded once, prepared for the device.
    EXPECT_EQ(host.created, (std::vector<std::string>{"amp", "hall"}));
    EXPECT_DOUBLE_EQ(host.lastRate, 96000.0);
    EXPECT_EQ(host.lastBlockSize, engine::EffectChain::kMaxBlockSize);
}

TEST_F(EffectRackTest, FFX01_DiAndProcessedSignalHaveSeparateChains)
{
    rack.add("v1", kDi, plugin("amp"));
    rack.add("v1", kProcessed, plugin("hall"));
    rack.add("v1", kProcessed, plugin("amp"));

    ASSERT_EQ(rack.rows("v1", kDi).size(), 1U);
    const auto processed = rack.rows("v1", kProcessed);
    ASSERT_EQ(processed.size(), 2U);
    EXPECT_EQ(processed[0].name, "hall Name");
    EXPECT_EQ(rack.chain(voice(0), kDi)->latencySamples(), 48);
    EXPECT_EQ(rack.chain(voice(0), kProcessed)->latencySamples(), 96 + 48);
    EXPECT_DOUBLE_EQ(rack.latencyMs("v1", kProcessed), 1.5);
    // Each loaded once, also the same plugin in both chains.
    EXPECT_EQ(host.created, (std::vector<std::string>{"amp", "hall", "amp"}));

    rack.setBypassed("v1", kProcessed, 0, true);
    rack.move("v1", kProcessed, 1, 0);
    EXPECT_EQ(rack.rows("v1", kProcessed)[0].name, "amp Name");
    EXPECT_TRUE(rack.rows("v1", kProcessed)[1].bypassed);
    EXPECT_FALSE(rack.rows("v1", kDi)[0].bypassed);
    rack.remove("v1", kProcessed, 0);
    EXPECT_EQ(rack.rows("v1", kProcessed).size(), 1U);
    EXPECT_EQ(rack.rows("v1", kDi).size(), 1U);
}

TEST_F(EffectRackTest, FFX06_StatesOfTheProcessedChainAreStoredAndItsPluginsFreed)
{
    rack.add("v1", kProcessed, plugin("hall"));
    host.instances[0]->currentState = "aA==";
    host.instances[0]->changed = true;
    const std::weak_ptr<FakePlugin> hall = host.instances[0];
    host.instances.clear();

    rack.poll();
    EXPECT_EQ(voice(0).effect(kProcessed, 0).state(), "aA==");
    EXPECT_NE(rack.instance("id-1"), nullptr);

    rack.remove("v1", kProcessed, 0);
    EXPECT_TRUE(hall.expired());
}

TEST_F(EffectRackTest, FFX01_APluginThatCannotBeLoadedIsNotAdded)
{
    EXPECT_FALSE(rack.add("v1", kDi, plugin("broken")));
    EXPECT_FALSE(rack.add("unknown", kDi, plugin("amp")));

    EXPECT_EQ(voice(0).numEffects(kDi), 0);
}

TEST_F(EffectRackTest, FFX02_ChainHoldsTheLoadedEffectsThatAreSwitchedOn)
{
    rack.add("v1", kDi, plugin("amp"));
    rack.add("v1", kDi, plugin("hall"));
    EXPECT_EQ(rack.chain(voice(1), kDi), nullptr);

    auto chain = rack.chain(voice(0), kDi);
    ASSERT_NE(chain, nullptr);
    EXPECT_EQ(chain->latencySamples(), 48 + 96);
    EXPECT_DOUBLE_EQ(rack.latencyMs("v1", kDi), 1.5);

    rack.setBypassed("v1", kDi, 1, true);
    EXPECT_TRUE(rack.rows("v1", kDi)[1].bypassed);
    EXPECT_EQ(rack.chain(voice(0), kDi)->latencySamples(), 48);
    rack.setBypassed("v1", kDi, 0, true);
    EXPECT_EQ(rack.chain(voice(0), kDi), nullptr);
    EXPECT_DOUBLE_EQ(rack.latencyMs("v1", kDi), 0.0);
    EXPECT_DOUBLE_EQ(rack.latencyMs("unknown", kDi), 0.0);

    rack.setBypassed("v1", kDi, 0, false);
    EXPECT_EQ(rack.chain(voice(0), kDi)->latencySamples(), 48);
}

TEST_F(EffectRackTest, FFX03_LatencyUsesTheFallbackRateWithoutDevice)
{
    deviceRate = 0.0;
    rack.add("v1", kDi, plugin("amp"));

    EXPECT_DOUBLE_EQ(host.lastRate, EffectRack::kFallbackSampleRate);
    EXPECT_DOUBLE_EQ(rack.latencyMs("v1", kDi), 1.0);
}

TEST_F(EffectRackTest, FFX01_EditsAreUndoable)
{
    rack.add("v1", kDi, plugin("amp"));
    rack.add("v1", kDi, plugin("hall"));

    rack.move("v1", kDi, 1, 0);
    EXPECT_EQ(rack.rows("v1", kDi)[0].name, "hall Name");
    rack.remove("v1", kDi, 0);
    EXPECT_EQ(rack.rows("v1", kDi).size(), 1U);

    undoManager.undo();
    EXPECT_EQ(rack.rows("v1", kDi)[0].name, "hall Name");
    undoManager.undo();
    EXPECT_EQ(rack.rows("v1", kDi)[0].name, "amp Name");
    undoManager.undo();
    EXPECT_EQ(rack.rows("v1", kDi).size(), 1U);
}

TEST_F(EffectRackTest, FFX01_IgnoresUnknownVoicesAndIndexes)
{
    rack.add("v1", kDi, plugin("amp"));

    rack.remove("v1", kDi, 1);
    rack.remove("v1", kDi, -1);
    rack.remove("unknown", kDi, 0);
    rack.setBypassed("v1", kDi, 1, true);
    rack.setBypassed("v1", kDi, -1, true);
    rack.setBypassed("unknown", kDi, 0, true);
    rack.move("unknown", kDi, 0, 1);

    ASSERT_EQ(rack.rows("v1", kDi).size(), 1U);
    EXPECT_FALSE(rack.rows("v1", kDi)[0].bypassed);
}

TEST_F(EffectRackTest, FFX06_RemovingKeepsTheStateForUndo)
{
    rack.add("v1", kDi, plugin("amp"));
    host.instances[0]->currentState = "Z2Fpbg==";

    rack.remove("v1", kDi, 0);
    undoManager.undo();

    // The plugin was freed with its effect and comes back with the state it had.
    const auto restored = rack.instance("id-1");
    ASSERT_NE(restored, nullptr);
    EXPECT_EQ(host.instances.size(), 2U);
    EXPECT_EQ(host.instances[1]->restored, (std::vector<std::string>{"Z2Fpbg=="}));
    EXPECT_EQ(voice(0).effect(kDi, 0).state(), "Z2Fpbg==");
}

TEST_F(EffectRackTest, FFX06_PollStoresTheStateOfChangedPlugins)
{
    rack.add("v1", kDi, plugin("amp"));
    rack.add("v1", kDi, plugin("hall"));
    host.instances[0]->currentState = "YQ==";
    host.instances[0]->changed = true;
    host.instances[1]->currentState = "Yg==";

    rack.poll();

    EXPECT_EQ(voice(0).effect(kDi, 0).state(), "YQ==");
    EXPECT_EQ(voice(0).effect(kDi, 1).state(), ""); // reported no change
    EXPECT_FALSE(undoManager.canRedo());

    rack.storeStates();
    EXPECT_EQ(voice(0).effect(kDi, 1).state(), "Yg==");
}

TEST_F(EffectRackTest, FFX06_StoringAnUnchangedStateLeavesTheProjectAlone)
{
    rack.add("v1", kDi, plugin("amp"));
    host.instances[0]->currentState = "YQ==";
    rack.storeStates();
    int changes = 0;
    const model::TreeChangeListener listener{tree, [&changes] { ++changes; }};

    rack.storeStates();

    EXPECT_EQ(changes, 0);
}

TEST_F(EffectRackTest, FFX06_LoadsSavedEffectsWithTheirState)
{
    voice(1).addEffect(kDi, {.id = "e1", .pluginId = "amp", .name = "Amp"}).setState("c2F2ZWQ=");
    voice(1).addEffect(kDi, {.id = "e2", .pluginId = "hall", .name = "Hall"});

    ASSERT_NE(rack.chain(voice(1), kDi), nullptr);

    ASSERT_EQ(host.instances.size(), 2U);
    EXPECT_EQ(host.instances[0]->restored, (std::vector<std::string>{"c2F2ZWQ="}));
    EXPECT_TRUE(host.instances[1]->restored.empty());
    // Restoring is no change by the user.
    rack.poll();
    EXPECT_EQ(voice(1).effect(kDi, 0).state(), "c2F2ZWQ=");
    EXPECT_FALSE(host.instances[0]->changed);
}

TEST_F(EffectRackTest, FFX06_MissingPluginIsSkippedAndKeepsItsState)
{
    voice(0).addEffect(kDi, {.id = "e1", .pluginId = "gone", .name = "Fehlt"}).setState("eA==");
    voice(0).addEffect(kDi, {.id = "e2", .pluginId = "amp", .name = "Amp"});

    const auto chain = rack.chain(voice(0), kDi);
    ASSERT_NE(chain, nullptr);
    EXPECT_EQ(chain->latencySamples(), 48);
    const auto rows = rack.rows("v1", kDi);
    EXPECT_TRUE(rows[0].missing);
    EXPECT_FALSE(rows[1].missing);
    EXPECT_EQ(rack.instance("e1"), nullptr);
    rack.storeStates();
    EXPECT_EQ(voice(0).effect(kDi, 0).state(), "eA==");
    // Tried once, not for every snapshot.
    EXPECT_EQ(std::count(host.created.begin(), host.created.end(), "gone"), 1);

    host.install("gone");
    rack.retryMissing();
    EXPECT_NE(rack.instance("e1"), nullptr);
    EXPECT_EQ(rack.instance("unknown"), nullptr);
}

TEST_F(EffectRackTest, FFX01_PluginsOfEffectsLeavingTheProjectAreFreed)
{
    rack.add("v1", kDi, plugin("amp"));
    const std::weak_ptr<FakePlugin> amp = host.instances[0];
    host.instances.clear();
    auto chain = rack.chain(voice(0), kDi);

    project.removeVoice(0);
    EXPECT_FALSE(amp.expired()); // a snapshot still plays it

    chain.reset();
    EXPECT_TRUE(amp.expired());
}

TEST_F(EffectRackTest, FFX01_RemovesEffectsWhosePluginWasNeverLoadedOrIsMissing)
{
    voice(0).addEffect(kDi, {.id = "e1", .pluginId = "amp", .name = "Amp"});
    voice(0).addEffect(kDi, {.id = "e2", .pluginId = "gone", .name = "Fehlt"});
    EXPECT_TRUE(rack.rows("v1", kDi)[1].missing);
    voice(0).addEffect(kDi, {.id = "e3", .pluginId = "hall", .name = "Hall"});
    host.created.clear();

    rack.storeStates(); // e3 was never loaded, e2 is missing
    rack.remove("v1", kDi, 2);
    rack.remove("v1", kDi, 1);

    EXPECT_EQ(voice(0).numEffects(kDi), 1);
    EXPECT_TRUE(host.created.empty());
}

} // namespace
} // namespace snotes::ui

#pragma once

#include "engine/EffectChain.h"
#include "model/IIdGenerator.h"
#include "model/Project.h"
#include "model/TreeChangeListener.h"
#include "ui/IPluginHost.h"

#include <juce_data_structures/juce_data_structures.h>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace snotes::ui
{

/// One line of the effect chain window.
struct EffectRow
{
    std::string id;
    std::string name;
    bool bypassed = false;
    /// The plugin is not installed on this computer or could not be loaded; it is skipped, its state kept.
    bool missing = false;
};

/// The effect chains of the voices, one for the DI and one for the processed signal (F-FX-01 to F-FX-03,
/// F-FX-06): edits them in the project and keeps one
/// loaded plugin per effect, which the snapshots share (model::EffectChainSource). Plugins are loaded when a
/// snapshot or the editor first needs them, and freed when their effect leaves the project; the last
/// snapshot that still plays one frees it on the GUI thread.
///
/// The plugins' states live in the project: poll() copies the state of every plugin that reported a change,
/// so the project counts as changed, and storeStates() copies all of them before the project is saved, for
/// plugins that change without telling.
class EffectRack
{
public:
    /// The sample rate of the audio device, 0 without one.
    using SampleRateSource = std::function<double()>;

    /// Used while no device is open.
    static constexpr double kFallbackSampleRate = 48000.0;

    EffectRack(juce::ValueTree project,
               juce::UndoManager& undoManager,
               IPluginHost& host,
               model::IIdGenerator& ids,
               SampleRateSource sampleRate);

    /// The effects of the signal's chain that are switched on and loaded, null if there are none.
    [[nodiscard]] std::shared_ptr<engine::EffectChain> chain(const model::Voice& voice, model::Signal signal);
    [[nodiscard]] std::vector<EffectRow> rows(const std::string& voiceId, model::Signal signal);
    /// The delay of the signal's chain in milliseconds (F-FX-03): compensated in playback, heard when
    /// monitoring.
    [[nodiscard]] double latencyMs(const std::string& voiceId, model::Signal signal);

    /// Appends the plugin to the signal's chain; false, and nothing changes, if it cannot be loaded.
    bool add(const std::string& voiceId, model::Signal signal, const PluginDescription& plugin);
    /// The plugin's state is stored first, so undo brings it back as it was.
    void remove(const std::string& voiceId, model::Signal signal, int index);
    void move(const std::string& voiceId, model::Signal signal, int from, int to);
    void setBypassed(const std::string& voiceId, model::Signal signal, int index, bool bypassed);

    /// The loaded plugin of an effect, for its editor; null if it is missing.
    [[nodiscard]] std::shared_ptr<PluginInstance> instance(const std::string& effectId);

    /// GUI timer: stores the state of every plugin that reported a change.
    void poll();
    /// Before saving: stores the state of every loaded plugin.
    void storeStates();
    /// After a new plugin search: tries the missing plugins again.
    void retryMissing();

private:
    [[nodiscard]] model::Project project() const;
    [[nodiscard]] std::optional<model::Voice> voice(const std::string& voiceId) const;
    [[nodiscard]] std::optional<model::Effect> findEffect(const std::string& effectId) const;
    [[nodiscard]] double sampleRate() const;
    /// Loads the plugin of the effect unless it is loaded or known to be missing.
    std::shared_ptr<PluginInstance> load(const model::Effect& effect);
    std::shared_ptr<PluginInstance> create(const std::string& pluginId, const std::string& state);
    static void store(model::Effect& effect, PluginInstance& instance);
    static void storeIfChanged(model::Effect& effect, PluginInstance& instance);
    /// Runs `action` for every effect in the project, in both chains of every voice.
    void forEachEffect(const std::function<void(model::Effect&)>& action) const;
    /// Runs `action` for every effect in the project whose plugin is loaded.
    void forEachLoaded(const std::function<void(model::Effect&, PluginInstance&)>& action);
    /// Frees the plugins of effects no longer in the project.
    void prune();

    juce::ValueTree project_;
    juce::UndoManager& undoManager_;
    IPluginHost& host_;
    model::IIdGenerator& ids_;
    SampleRateSource sampleRate_;
    /// Loaded plugins by effect id; null for a plugin known to be missing.
    std::map<std::string, std::shared_ptr<PluginInstance>> entries_;
    /// The effect add() is putting into the project.
    std::string adding_;
    model::TreeChangeListener listener_;
};

} // namespace snotes::ui

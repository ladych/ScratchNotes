#pragma once

#include "io/SettingsStore.h"
#include "ui/IPluginHost.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace snotes::app
{

/// Humble object (E-03): a loaded juce::AudioPluginInstance as an effect of a chain (F-FX-02). The chain
/// hands it two channels of at most the prepared block size; it copies them into a buffer of the plugin's own
/// channel count, preferring stereo in and out.
class JucePluginInstance final : public ui::PluginInstance, private juce::AudioProcessorListener
{
public:
    explicit JucePluginInstance(std::unique_ptr<juce::AudioPluginInstance> plugin);
    ~JucePluginInstance() override;

    JucePluginInstance(const JucePluginInstance&) = delete;
    JucePluginInstance& operator=(const JucePluginInstance&) = delete;
    JucePluginInstance(JucePluginInstance&&) = delete;
    JucePluginInstance& operator=(JucePluginInstance&&) = delete;

    void prepare(double sampleRate, int maxBlockSize) override;
    void process(float* left, float* right, int numSamples) noexcept override;
    [[nodiscard]] int latencySamples() const noexcept override;
    [[nodiscard]] std::string state() const override;
    void setState(const std::string& state) override;
    [[nodiscard]] bool takeChanged() noexcept override;

    [[nodiscard]] juce::AudioPluginInstance& plugin() { return *plugin_; }

private:
    void audioProcessorParameterChanged(juce::AudioProcessor* processor, int index, float value) override;
    void audioProcessorChanged(juce::AudioProcessor* processor, const ChangeDetails& details) override;

    std::unique_ptr<juce::AudioPluginInstance> plugin_;
    juce::AudioBuffer<float> buffer_;
    juce::MidiBuffer midi_;
    int inputs_ = 0;
    int outputs_ = 0;
    bool prepared_ = false;
    std::atomic<bool> changed_{false};
};

/// Humble object (E-03): finds and loads VST3 and VST2 plugins (VST2 through FST unless SNOTES_VST2=OFF) with
/// JUCE (F-FX-04). The list of known plugins is kept in a settings file; a plugin is identified by format,
/// unique id and name, which stay the same on every computer, unlike its file path.
class JucePluginHost final : public ui::IPluginHost, private juce::ChangeListener
{
public:
    /// `listChanged` is called after a search changed the known plugins.
    JucePluginHost(io::SettingsStore& knownPlugins,
                   const juce::File& settingsFolder,
                   std::function<void()> listChanged);
    ~JucePluginHost() override;

    JucePluginHost(const JucePluginHost&) = delete;
    JucePluginHost& operator=(const JucePluginHost&) = delete;
    JucePluginHost(JucePluginHost&&) = delete;
    JucePluginHost& operator=(JucePluginHost&&) = delete;

    [[nodiscard]] std::vector<ui::PluginDescription> plugins() const override;
    [[nodiscard]] std::shared_ptr<ui::PluginInstance>
    create(const std::string& pluginId, double sampleRate, int maxBlockSize) override;

    /// The search dialog (juce::PluginListComponent). Every plugin is checked in a helper process
    /// (PluginScanWorker): one that crashes is listed as failed and the search goes on.
    [[nodiscard]] std::unique_ptr<juce::Component> createPluginList();

private:
    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
    [[nodiscard]] static std::string idOf(const juce::PluginDescription& description);

    io::SettingsStore& store_;
    juce::File deadMansPedal_;
    std::unique_ptr<juce::PropertiesFile> searchSettings_;
    std::function<void()> listChanged_;
    juce::AudioPluginFormatManager formats_;
    juce::KnownPluginList known_;
};

} // namespace snotes::app

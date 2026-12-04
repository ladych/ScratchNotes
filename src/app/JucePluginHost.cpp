#include "app/JucePluginHost.h"

#include "app/PluginScanWorker.h"

#include <algorithm>
#include <utility>

namespace snotes::app
{
namespace
{

constexpr int kMidiEvents = 256;

} // namespace

JucePluginInstance::JucePluginInstance(std::unique_ptr<juce::AudioPluginInstance> plugin)
    : plugin_(std::move(plugin))
{
    plugin_->addListener(this);
}

JucePluginInstance::~JucePluginInstance()
{
    plugin_->removeListener(this);
    if (prepared_)
        plugin_->releaseResources();
}

void JucePluginInstance::prepare(double sampleRate, int maxBlockSize)
{
    if (prepared_)
        plugin_->releaseResources();
    // Stereo in and out where the plugin takes it; otherwise it keeps its own layout.
    plugin_->enableAllBuses();
    auto layout = plugin_->getBusesLayout();
    if (!layout.inputBuses.isEmpty())
        layout.inputBuses.getReference(0) = juce::AudioChannelSet::stereo();
    if (!layout.outputBuses.isEmpty())
        layout.outputBuses.getReference(0) = juce::AudioChannelSet::stereo();
    if (plugin_->checkBusesLayoutSupported(layout))
        plugin_->setBusesLayout(layout);
    inputs_ = plugin_->getTotalNumInputChannels();
    outputs_ = plugin_->getTotalNumOutputChannels();
    plugin_->setRateAndBufferSizeDetails(sampleRate, maxBlockSize);
    plugin_->prepareToPlay(sampleRate, maxBlockSize);
    buffer_.setSize(std::max({inputs_, outputs_, 2}), maxBlockSize);
    midi_.ensureSize(kMidiEvents);
    prepared_ = true;
}

void JucePluginInstance::process(float* left, float* right, int numSamples) noexcept
{
    // Refers to the prepared buffer: no allocation for up to 32 channels.
    juce::AudioBuffer<float> block{buffer_.getArrayOfWritePointers(), buffer_.getNumChannels(), numSamples};
    block.clear();
    if (inputs_ >= 2)
    {
        block.copyFrom(0, 0, left, numSamples);
        block.copyFrom(1, 0, right, numSamples);
    }
    else if (inputs_ == 1)
    {
        block.copyFrom(0, 0, left, numSamples, 0.5F);
        block.addFrom(0, 0, right, numSamples, 0.5F);
    }
    midi_.clear();
    plugin_->processBlock(block, midi_);
    const float* const outLeft = block.getReadPointer(0);
    const float* const outRight = block.getReadPointer(outputs_ >= 2 ? 1 : 0);
    if (outputs_ == 0)
    {
        std::fill_n(left, numSamples, 0.0F);
        std::fill_n(right, numSamples, 0.0F);
        return;
    }
    std::copy_n(outLeft, numSamples, left);
    std::copy_n(outRight, numSamples, right);
}

int JucePluginInstance::latencySamples() const noexcept
{
    return plugin_->getLatencySamples();
}

std::string JucePluginInstance::state() const
{
    juce::MemoryBlock data;
    plugin_->getStateInformation(data);
    return data.toBase64Encoding().toStdString();
}

void JucePluginInstance::setState(const std::string& state)
{
    juce::MemoryBlock data;
    if (data.fromBase64Encoding(juce::String::fromUTF8(state.c_str())) && data.getSize() > 0)
        plugin_->setStateInformation(data.getData(), static_cast<int>(data.getSize()));
}

bool JucePluginInstance::takeChanged() noexcept
{
    return changed_.exchange(false);
}

void JucePluginInstance::audioProcessorParameterChanged(juce::AudioProcessor* /*processor*/,
                                                        int /*index*/,
                                                        float /*value*/)
{
    changed_.store(true);
}

void JucePluginInstance::audioProcessorChanged(juce::AudioProcessor* /*processor*/,
                                               const ChangeDetails& /*details*/)
{
    changed_.store(true);
}

JucePluginHost::JucePluginHost(io::SettingsStore& knownPlugins,
                               const juce::File& settingsFolder,
                               std::function<void()> listChanged)
    : store_(knownPlugins), deadMansPedal_(settingsFolder.getChildFile("plugin-search-crash.txt")),
      listChanged_(std::move(listChanged))
{
    juce::PropertiesFile::Options options;
    options.applicationName = "plugin-search";
    options.filenameSuffix = ".settings";
    options.folderName = settingsFolder.getFullPathName();
    searchSettings_ = std::make_unique<juce::PropertiesFile>(
        settingsFolder.getChildFile("plugin-search.settings"), options);
    // The format manager owns the formats it is given.
    formats_.addFormat(new juce::VST3PluginFormat()); // NOLINT(cppcoreguidelines-owning-memory)
    if (const auto saved = store_.load())
        if (const auto xml = juce::parseXML(juce::String::fromUTF8(saved->c_str())))
            known_.recreateFromXml(*xml);
    // Each plugin is checked in a helper process, so one that crashes does not take the program down.
    known_.setCustomScanner(makeOutOfProcessScanner());
    known_.addChangeListener(this);
}

JucePluginHost::~JucePluginHost()
{
    known_.removeChangeListener(this);
}

std::vector<ui::PluginDescription> JucePluginHost::plugins() const
{
    std::vector<ui::PluginDescription> found;
    for (const auto& type : known_.getTypes())
        found.push_back({.id = idOf(type),
                         .name = type.name.toStdString(),
                         .manufacturer = type.manufacturerName.toStdString(),
                         .format = type.pluginFormatName.toStdString()});
    std::ranges::sort(found, {}, &ui::PluginDescription::name);
    return found;
}

std::shared_ptr<ui::PluginInstance>
JucePluginHost::create(const std::string& pluginId, double sampleRate, int maxBlockSize)
{
    for (const auto& type : known_.getTypes())
    {
        if (idOf(type) != pluginId)
            continue;
        juce::String error;
        auto plugin = formats_.createPluginInstance(type, sampleRate, maxBlockSize, error);
        if (plugin == nullptr)
            return nullptr;
        auto instance = std::make_shared<JucePluginInstance>(std::move(plugin));
        instance->prepare(sampleRate, maxBlockSize);
        return instance;
    }
    return nullptr;
}

std::unique_ptr<juce::Component> JucePluginHost::createPluginList()
{
    return std::make_unique<juce::PluginListComponent>(
        formats_, known_, deadMansPedal_, searchSettings_.get());
}

void JucePluginHost::changeListenerCallback(juce::ChangeBroadcaster* /*source*/)
{
    if (const auto xml = known_.createXml())
        store_.save(xml->toString().toStdString());
    listChanged_();
}

std::string JucePluginHost::idOf(const juce::PluginDescription& description)
{
    return (description.pluginFormatName + "-" + juce::String::toHexString(description.uniqueId) + "-" +
            description.name)
        .toStdString();
}

} // namespace snotes::app

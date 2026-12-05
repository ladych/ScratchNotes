#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <mutex>
#include <queue>

namespace snotes::app
{

/// Command line marker of the plugin search helper process (F-FX-04).
inline constexpr const char* kPluginScanWorkerId = "scratchnotes-plugin-scan";

/// Humble object (E-03): Scratch Notes started as the helper process of the plugin search. It checks one
/// plugin file per message from the program and sends back what it found. A plugin that crashes takes only
/// this process down; the program marks it as failed and goes on. Follows JUCE's AudioPluginHost.
class PluginScanWorker final : private juce::ChildProcessWorker, private juce::AsyncUpdater
{
public:
    PluginScanWorker();
    ~PluginScanWorker() override;

    PluginScanWorker(const PluginScanWorker&) = delete;
    PluginScanWorker& operator=(const PluginScanWorker&) = delete;
    PluginScanWorker(PluginScanWorker&&) = delete;
    PluginScanWorker& operator=(PluginScanWorker&&) = delete;

    /// True if this process was started as the helper; then it serves until the program closes the
    /// connection.
    bool start(const juce::String& commandLine);

private:
    void handleMessageFromCoordinator(const juce::MemoryBlock& message) override;
    void handleConnectionLost() override;
    void handleAsyncUpdate() override;
    [[nodiscard]] juce::OwnedArray<juce::PluginDescription> scan(const juce::MemoryBlock& message);
    void sendResults(const juce::OwnedArray<juce::PluginDescription>& results);

    std::mutex mutex_;
    std::queue<juce::MemoryBlock> pending_;
    juce::AudioPluginFormatManager formats_;
};

/// Lets juce::KnownPluginList check every plugin file in the helper process (PluginScanWorker).
[[nodiscard]] std::unique_ptr<juce::KnownPluginList::CustomScanner> makeOutOfProcessScanner();

} // namespace snotes::app

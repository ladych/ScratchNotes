#pragma once

#include "engine/AudioEffect.h"

#include <memory>
#include <string>
#include <vector>

namespace snotes::ui
{

/// A plugin the host knows (F-FX-04).
struct PluginDescription
{
    /// Identifies the plugin on every computer, independent of where it is installed.
    std::string id;
    std::string name;
    std::string manufacturer;
    /// E.g. "VST3".
    std::string format;
};

/// A loaded plugin in an effect chain: the effect the audio thread runs, plus its state (F-FX-06).
class PluginInstance : public engine::AudioEffect
{
public:
    /// GUI thread: the plugin's whole state as Base64.
    [[nodiscard]] virtual std::string state() const = 0;
    /// GUI thread: restores a state from state(); ignores one the plugin cannot read.
    virtual void setState(const std::string& state) = 0;
    /// GUI thread: true once after the plugin reported a change of a parameter, e.g. in its editor.
    [[nodiscard]] virtual bool takeChanged() noexcept = 0;
};

/// Loads plugins (F-FX-04). Behind an interface, so the effect chain is tested without plugin formats (E-04).
class IPluginHost
{
public:
    virtual ~IPluginHost() = default;

    /// The plugins found by the last search, sorted by name.
    [[nodiscard]] virtual std::vector<PluginDescription> plugins() const = 0;
    /// Loads a plugin and prepares it; null if it is not installed here or cannot be loaded.
    [[nodiscard]] virtual std::shared_ptr<PluginInstance>
    create(const std::string& pluginId, double sampleRate, int maxBlockSize) = 0;

protected:
    IPluginHost() = default;
    IPluginHost(const IPluginHost&) = default;
    IPluginHost(IPluginHost&&) = default;
    IPluginHost& operator=(const IPluginHost&) = default;
    IPluginHost& operator=(IPluginHost&&) = default;
};

} // namespace snotes::ui

#pragma once

#include "model/Project.h"
#include "ui/EffectRack.h"
#include "ui/IPluginHost.h"

#include <string>
#include <vector>

namespace snotes::ui
{

/// Title of the effect chain window of a voice, e.g. "Effects · Gitarre".
[[nodiscard]] std::string effectWindowTitle(const std::string& voiceName);
/// Heading of the chain of one signal in the effect chain window, saying what it runs on.
[[nodiscard]] std::string effectChainHeading(model::Signal signal);
/// The name of an effect, marked if its plugin is missing on this computer (F-FX-06).
[[nodiscard]] std::string effectRowLabel(const EffectRow& row);
/// The latency of the chain (F-FX-03), e.g. "Latency 2,7 ms: compensated in playback, heard when monitoring".
[[nodiscard]] std::string effectLatencyText(double milliseconds);

/// The plugins of one manufacturer in the "add plugin" menu.
struct PluginMenuGroup
{
    std::string manufacturer;
    std::vector<PluginDescription> plugins;
};

/// The known plugins grouped by manufacturer, both sorted by name without regard to case; plugins without
/// manufacturer come under "Other".
[[nodiscard]] std::vector<PluginMenuGroup> pluginMenu(std::vector<PluginDescription> plugins);

} // namespace snotes::ui

#include "ui/EffectChainText.h"

#include "i18n/Translate.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <utility>

namespace snotes::ui
{
namespace
{

std::string lower(std::string text)
{
    std::ranges::transform(
        text, text.begin(), [](unsigned char letter) { return static_cast<char>(std::tolower(letter)); });
    return text;
}

} // namespace

std::string effectWindowTitle(const std::string& voiceName)
{
    return i18n::tr("Effects · %1", voiceName);
}

std::string effectChainHeading(model::Signal signal)
{
    return signal == model::Signal::di ? i18n::tr("DI chain: runs on the DI signal, e.g. an amp simulation")
                                       : i18n::tr("Processed chain: runs on the processed signal");
}

std::string effectRowLabel(const EffectRow& row)
{
    return row.missing ? i18n::tr("%1 (not installed)", row.name) : row.name;
}

std::string effectLatencyText(double milliseconds)
{
    const long long tenths = std::llround(milliseconds * 10.0);
    if (tenths == 0)
        return i18n::tr("No latency");
    return i18n::tr(
        "Latency %1: compensated in playback, heard when monitoring",
        i18n::tr("%1 ms",
                 std::to_string(tenths / 10) + i18n::decimalSeparator() + std::to_string(tenths % 10)));
}

std::vector<PluginMenuGroup> pluginMenu(std::vector<PluginDescription> plugins)
{
    for (auto& plugin : plugins)
        if (plugin.manufacturer.empty())
            plugin.manufacturer = i18n::tr("Other");
    std::ranges::sort(plugins,
                      [](const PluginDescription& left, const PluginDescription& right)
                      {
                          const auto leftMaker = lower(left.manufacturer);
                          const auto rightMaker = lower(right.manufacturer);
                          if (leftMaker != rightMaker)
                              return leftMaker < rightMaker;
                          return lower(left.name) < lower(right.name);
                      });
    std::vector<PluginMenuGroup> groups;
    // No manufacturer is empty any more, so the first plugin starts a group.
    std::string current;
    for (auto& plugin : plugins)
    {
        auto key = lower(plugin.manufacturer);
        if (key != current)
        {
            groups.push_back({.manufacturer = plugin.manufacturer, .plugins = {}});
            current = std::move(key);
        }
        groups.back().plugins.push_back(std::move(plugin));
    }
    return groups;
}

} // namespace snotes::ui

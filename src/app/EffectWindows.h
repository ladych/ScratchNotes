#pragma once

#include "app/JucePluginHost.h"
#include "ui/EffectRack.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <memory>
#include <string>

namespace snotes::app
{

class EffectChainPanel;
class EffectChainsPanel;

/// Humble object (E-03): the windows of the effect chains (F-FX-01), with both chains of a voice in one, and
/// of the plugin editors (F-FX-05), one per voice and one per effect, and the plugin search dialog (F-FX-04).
/// Edits go to ui::EffectRack, texts come from ui/EffectChainText. Windows of voices and effects that left
/// the project close in poll().
class EffectWindows
{
public:
    EffectWindows(juce::ValueTree project, ui::EffectRack& rack, JucePluginHost& host);
    ~EffectWindows();

    EffectWindows(const EffectWindows&) = delete;
    EffectWindows& operator=(const EffectWindows&) = delete;
    EffectWindows(EffectWindows&&) = delete;
    EffectWindows& operator=(EffectWindows&&) = delete;

    void showChain(const std::string& voiceId);
    void showEditor(const std::string& effectId);
    void showPluginList();
    /// GUI timer: closes the windows of voices and effects no longer in the project.
    void poll();

private:
    class Window;

    static void close(std::map<std::string, std::unique_ptr<Window>>& windows, const std::string& id);
    [[nodiscard]] juce::String effectTitle(const std::string& effectId) const;

    juce::ValueTree project_;
    ui::EffectRack& rack_;
    JucePluginHost& host_;
    std::map<std::string, std::unique_ptr<Window>> chains_;
    std::map<std::string, std::unique_ptr<Window>> editors_;
    std::unique_ptr<Window> pluginList_;
};

} // namespace snotes::app

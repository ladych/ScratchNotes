#include "app/EffectWindows.h"

#include "app/Theme.h"
#include "i18n/Translate.h"
#include "model/Project.h"
#include "model/TreeChangeListener.h"
#include "ui/EffectChainText.h"

#include <functional>
#include <utility>
#include <vector>

namespace snotes::app
{
namespace
{

constexpr int kRowHeight = 28;
constexpr int kPadding = 8;
constexpr int kButton = 30;
constexpr int kEditorButton = 70;
constexpr int kPanelWidth = 460;
constexpr int kPluginListWidth = 700;
constexpr int kPluginListHeight = 500;

juce::String fromUtf8(const std::string& text)
{
    return juce::String::fromUTF8(text.c_str());
}

} // namespace

/// A window that keeps its content and tells when its close button was pressed. A plugin's editor is
/// deleted before the plugin it shows, which the window holds.
class EffectWindows::Window final : public juce::DocumentWindow
{
public:
    Window(const juce::String& title,
           juce::Component* content,
           bool canResize,
           std::function<void()> onClose,
           std::shared_ptr<ui::PluginInstance> plugin = nullptr)
        : DocumentWindow(title,
                         juce::LookAndFeel::getDefaultLookAndFeel().findColour(
                             juce::ResizableWindow::backgroundColourId),
                         juce::DocumentWindow::closeButton),
          onClose_(std::move(onClose)), plugin_(std::move(plugin))
    {
        setUsingNativeTitleBar(true);
        setContentOwned(content, true);
        setResizable(canResize, false);
        centreWithSize(getWidth(), getHeight());
        setVisible(true);
    }

    ~Window() override { clearContentComponent(); }

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    Window(Window&&) = delete;
    Window& operator=(Window&&) = delete;

    void closeButtonPressed() override
    {
        // The owner deletes the window; not from within its own callback.
        juce::MessageManager::callAsync(onClose_);
    }

private:
    std::function<void()> onClose_;
    std::shared_ptr<ui::PluginInstance> plugin_;
};

/// The effect chain of one signal of a voice: its heading, a line per effect with on/off, name, editor, up,
/// down and remove, below them "add plugin", "search plugins" and the latency of the chain.
class EffectChainPanel final : public juce::Component, private juce::AsyncUpdater
{
public:
    EffectChainPanel(ui::EffectRack& rack,
                     JucePluginHost& host,
                     juce::ValueTree project,
                     std::string voiceId,
                     model::Signal signal,
                     std::function<void(const std::string&)> showEditor,
                     std::function<void()> showPluginList)
        : rack_(rack), host_(host), voiceId_(std::move(voiceId)), signal_(signal),
          showEditor_(std::move(showEditor)), showPluginList_(std::move(showPluginList)),
          listener_(std::move(project), [this] { triggerAsyncUpdate(); })
    {
        heading_.setText(fromUtf8(ui::effectChainHeading(signal_)), juce::dontSendNotification);
        heading_.setFont(heading_.getFont().boldened());
        add_.setButtonText(i18n::trJuce("Add plugin..."));
        add_.onClick = [this] { showAddMenu(); };
        search_.setButtonText(i18n::trJuce("Search plugins..."));
        search_.onClick = [this] { showPluginList_(); };
        empty_.setText(i18n::trJuce("No effects yet."), juce::dontSendNotification);
        empty_.setJustificationType(juce::Justification::centred);
        for (auto* component :
             std::initializer_list<juce::Component*>{&heading_, &add_, &search_, &latency_, &empty_})
            addAndMakeVisible(component);
        rebuild();
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(kPadding);
        heading_.setBounds(area.removeFromTop(kRowHeight));
        auto bottom = area.removeFromBottom(kRowHeight * 2 + kPadding);
        latency_.setBounds(bottom.removeFromBottom(kRowHeight));
        bottom.removeFromBottom(kPadding);
        add_.setBounds(bottom.removeFromLeft(bottom.getWidth() / 2).withTrimmedRight(kPadding / 2));
        search_.setBounds(bottom.withTrimmedLeft(kPadding / 2));
        empty_.setBounds(area);
        for (auto& row : rows_)
            row->setBounds(area.removeFromTop(kRowHeight));
    }

private:
    struct Row final : public juce::Component
    {
        juce::ToggleButton on;
        juce::Label name;
        juce::TextButton editor;
        juce::TextButton up;
        juce::TextButton down;
        juce::TextButton remove;

        Row()
        {
            for (auto* component :
                 std::initializer_list<juce::Component*>{&on, &name, &editor, &up, &down, &remove})
                addAndMakeVisible(component);
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced(0, 2);
            on.setBounds(area.removeFromLeft(kButton));
            remove.setBounds(area.removeFromRight(kButton));
            down.setBounds(area.removeFromRight(kButton));
            up.setBounds(area.removeFromRight(kButton));
            editor.setBounds(area.removeFromRight(kEditorButton).withTrimmedRight(4));
            name.setBounds(area);
        }
    };

    void handleAsyncUpdate() override { rebuild(); }

    void rebuild()
    {
        rows_.clear();
        const auto rows = rack_.rows(voiceId_, signal_);
        const int count = static_cast<int>(rows.size());
        for (int index = 0; index < count; ++index)
        {
            rows_.push_back(makeRow(rows[static_cast<std::size_t>(index)], index, count));
            addAndMakeVisible(*rows_.back());
        }
        empty_.setVisible(rows_.empty());
        latency_.setText(fromUtf8(ui::effectLatencyText(rack_.latencyMs(voiceId_, signal_))),
                         juce::dontSendNotification);
        resized();
    }

    std::unique_ptr<Row> makeRow(const ui::EffectRow& entry, int index, int count)
    {
        auto row = std::make_unique<Row>();
        row->on.setToggleState(!entry.bypassed, juce::dontSendNotification);
        row->on.setTooltip(i18n::trJuce("Switch the effect on or off"));
        row->on.onClick = [this, index, button = &row->on]
        { rack_.setBypassed(voiceId_, signal_, index, !button->getToggleState()); };
        row->name.setText(fromUtf8(ui::effectRowLabel(entry)), juce::dontSendNotification);
        row->editor.setButtonText(i18n::trJuce("Editor"));
        row->editor.setEnabled(!entry.missing);
        row->editor.onClick = [this, id = entry.id] { showEditor_(id); };
        row->up.setButtonText(juce::String::fromUTF8("▲"));
        row->up.setEnabled(index > 0);
        row->up.onClick = [this, index] { rack_.move(voiceId_, signal_, index, index - 1); };
        row->down.setButtonText(juce::String::fromUTF8("▼"));
        row->down.setEnabled(index + 1 < count);
        row->down.onClick = [this, index] { rack_.move(voiceId_, signal_, index, index + 1); };
        row->remove.setButtonText(juce::String::fromUTF8("×"));
        row->remove.setTooltip(i18n::trJuce("Remove effect"));
        row->remove.onClick = [this, index] { rack_.remove(voiceId_, signal_, index); };
        return row;
    }

    void showAddMenu()
    {
        const auto groups = ui::pluginMenu(host_.plugins());
        if (groups.empty())
        {
            showPluginList_();
            return;
        }
        juce::PopupMenu menu;
        std::vector<ui::PluginDescription> choices;
        for (const auto& group : groups)
        {
            juce::PopupMenu sub;
            for (const auto& plugin : group.plugins)
            {
                choices.push_back(plugin);
                sub.addItem(static_cast<int>(choices.size()), fromUtf8(plugin.name));
            }
            menu.addSubMenu(fromUtf8(group.manufacturer), sub);
        }
        menu.showMenuAsync(juce::PopupMenu::Options{}.withTargetComponent(&add_),
                           [this, choices](int chosen)
                           {
                               if (chosen > 0)
                                   add(choices[static_cast<std::size_t>(chosen - 1)]);
                           });
    }

    void add(const ui::PluginDescription& plugin)
    {
        if (rack_.add(voiceId_, signal_, plugin))
            return;
        juce::AlertWindow::showAsync(juce::MessageBoxOptions::makeOptionsOk(
                                         juce::MessageBoxIconType::WarningIcon,
                                         i18n::trJuce("Add plugin..."),
                                         fromUtf8(i18n::tr("\"%1\" could not be loaded.", plugin.name))),
                                     nullptr);
    }

    ui::EffectRack& rack_;
    JucePluginHost& host_;
    std::string voiceId_;
    model::Signal signal_;
    std::function<void(const std::string&)> showEditor_;
    std::function<void()> showPluginList_;
    juce::Label heading_;
    juce::TextButton add_;
    juce::TextButton search_;
    juce::Label latency_;
    juce::Label empty_;
    std::vector<std::unique_ptr<Row>> rows_;
    model::TreeChangeListener listener_;
};

/// Both effect chains of a voice, the DI chain above the one of the processed signal.
class EffectChainsPanel final : public juce::Component
{
public:
    EffectChainsPanel(ui::EffectRack& rack,
                      JucePluginHost& host,
                      const juce::ValueTree& project,
                      const std::string& voiceId,
                      const std::function<void(const std::string&)>& showEditor,
                      const std::function<void()>& showPluginList)
        : di_(rack, host, project, voiceId, model::Signal::di, showEditor, showPluginList),
          processed_(rack, host, project, voiceId, model::Signal::processed, showEditor, showPluginList)
    {
        addAndMakeVisible(di_);
        addAndMakeVisible(processed_);
    }

    void resized() override
    {
        auto area = getLocalBounds();
        di_.setBounds(area.removeFromTop(area.getHeight() / 2));
        processed_.setBounds(area);
    }

    void paint(juce::Graphics& graphics) override
    {
        graphics.setColour(findColour(juce::Label::textColourId).withAlpha(0.3F));
        graphics.drawHorizontalLine(getHeight() / 2, kPadding, static_cast<float>(getWidth() - kPadding));
    }

private:
    EffectChainPanel di_;
    EffectChainPanel processed_;
};

EffectWindows::EffectWindows(juce::ValueTree project, ui::EffectRack& rack, JucePluginHost& host)
    : project_(std::move(project)), rack_(rack), host_(host)
{
}

EffectWindows::~EffectWindows() = default;

void EffectWindows::showChain(const std::string& voiceId)
{
    if (const auto open = chains_.find(voiceId); open != chains_.end())
    {
        open->second->toFront(true);
        return;
    }
    const auto voice = model::Project{project_, nullptr}.findVoice(voiceId);
    if (!voice)
        return;
    auto* panel = new EffectChainsPanel(
        rack_,
        host_,
        project_,
        voiceId,
        [this](const std::string& effectId) { showEditor(effectId); },
        [this] { showPluginList(); });
    constexpr int kPanelHeight = 600;
    panel->setSize(kPanelWidth, kPanelHeight);
    chains_[voiceId] = std::make_unique<Window>(fromUtf8(ui::effectWindowTitle(voice->name())),
                                                panel,
                                                true,
                                                [this, voiceId] { close(chains_, voiceId); });
}

void EffectWindows::showEditor(const std::string& effectId)
{
    if (const auto open = editors_.find(effectId); open != editors_.end())
    {
        open->second->toFront(true);
        return;
    }
    auto instance = rack_.instance(effectId);
    auto* loaded = dynamic_cast<JucePluginInstance*>(instance.get());
    if (loaded == nullptr)
        return;
    juce::AudioProcessorEditor* editor = loaded->plugin().createEditorIfNeeded();
    if (editor == nullptr)
        editor = new juce::GenericAudioProcessorEditor(loaded->plugin());
    const bool resizable = editor->isResizable();
    editors_[effectId] = std::make_unique<Window>(
        effectTitle(effectId), editor, resizable, [this, effectId] { close(editors_, effectId); }, instance);
}

void EffectWindows::showPluginList()
{
    if (pluginList_)
    {
        pluginList_->toFront(true);
        return;
    }
    auto list = host_.createPluginList();
    list->setSize(kPluginListWidth, kPluginListHeight);
    pluginList_ = std::make_unique<Window>(
        i18n::trJuce("Plugins"), list.release(), true, [this] { pluginList_.reset(); });
}

void EffectWindows::poll()
{
    const model::Project project{project_, nullptr};
    std::erase_if(chains_, [&project](const auto& entry) { return !project.findVoice(entry.first); });
    std::erase_if(editors_, [this](const auto& entry) { return rack_.instance(entry.first) == nullptr; });
}

void EffectWindows::close(std::map<std::string, std::unique_ptr<Window>>& windows, const std::string& id)
{
    windows.erase(id);
}

juce::String EffectWindows::effectTitle(const std::string& effectId) const
{
    const model::Project project{project_, nullptr};
    for (int index = 0; index < project.numVoices(); ++index)
    {
        const auto voice = project.voice(index);
        if (const auto effect = voice.findEffect(effectId))
            return fromUtf8(voice.name() + " · " + effect->name());
    }
    return {};
}

} // namespace snotes::app

#include "app/AppComposition.h"
#include "app/PluginScanWorker.h"
#include "app/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

namespace snotes::app
{
namespace
{

class MainWindow final : public juce::DocumentWindow
{
public:
    MainWindow(const juce::String& name, std::unique_ptr<juce::Component> content, MainMenu& menu)
        : DocumentWindow(name,
                         juce::Desktop::getInstance().getDefaultLookAndFeel().findColour(
                             juce::ResizableWindow::backgroundColourId),
                         DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar(true);
        setMenuBar(&menu);
        addKeyListener(menu.keyMappings());
        setContentOwned(content.release(), true);
        setResizable(true, true);
        centreWithSize(getWidth(), getHeight());
        setVisible(true);
    }

    ~MainWindow() override { setMenuBar(nullptr); }

    MainWindow(const MainWindow&) = delete;
    MainWindow& operator=(const MainWindow&) = delete;
    MainWindow(MainWindow&&) = delete;
    MainWindow& operator=(MainWindow&&) = delete;

    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
};

class ScratchNotesApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    /// Only the helper process of the plugin search runs beside the program.
    bool moreThanOneInstanceAllowed() override
    {
        return getCommandLineParameters().contains(kPluginScanWorkerId);
    }

    void initialise(const juce::String& commandLine) override
    {
        if (auto worker = std::make_unique<PluginScanWorker>(); worker->start(commandLine))
        {
            scanWorker_ = std::move(worker);
            return;
        }
        if (commandLine.contains(kPluginScanWorkerId))
        {
            // A helper process without its coordinator (it timed out or quit) must not become a second
            // program: the single-instance lock does not apply to it, and it would take the audio device.
            juce::Logger::writeToLog("Plugin scan helper without connection, quitting");
            quit();
            return;
        }
        juce::LookAndFeel::setDefaultLookAndFeel(&lookAndFeel_);
        composition_ = std::make_unique<AppComposition>(lookAndFeel_, [] { quit(); });
        mainWindow_ = std::make_unique<MainWindow>(
            getApplicationName(), composition_->createMainComponent(), composition_->mainMenu());
        composition_->setDialogParent(mainWindow_.get());
        composition_->setTitleSink([window = mainWindow_.get()](const juce::String& title)
                                   { window->setName(title); });
        composition_->checkAudioDevice();
    }

    void shutdown() override
    {
        scanWorker_.reset();
        mainWindow_.reset();
        composition_.reset();
        juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    }

    /// Window close button, the menu and the operating system: asks for unsaved changes first.
    void systemRequestedQuit() override
    {
        if (composition_)
            composition_->requestQuit();
        else
            quit();
    }

private:
    theme::LookAndFeel lookAndFeel_;
    std::unique_ptr<AppComposition> composition_;
    std::unique_ptr<MainWindow> mainWindow_;
    std::unique_ptr<PluginScanWorker> scanWorker_;
};

} // namespace
} // namespace snotes::app

START_JUCE_APPLICATION(snotes::app::ScratchNotesApplication)

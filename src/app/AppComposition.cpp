#include "app/AppComposition.h"

#include "LanguageData.h"
#include "ModelData.h"

#include "app/Dialogs.h"
#include "app/MainComponent.h"
#include "i18n/Translate.h"
#include "io/Utf8Path.h"
#include "model/Project.h"
#include "model/ProjectFactory.h"
#include "ui/AboutInfo.h"
#include "ui/VoiceList.h"

#include <filesystem>
#include <span>
#include <utility>

namespace snotes::app
{
namespace
{

constexpr double kTestToneFrequencyHz = 440.0;
constexpr int kWatchIntervalMs = 1000;
constexpr float kTestToneGain = 0.2F;
/// Opened on a device without saved settings; JUCE opens only the channels the device has. 32 covers the
/// interfaces of the project (UR44C, Clarett 2Pre, SSL 12) with every input.
constexpr AudioDeviceSupervisor::ChannelCounts kDefaultChannels{.inputs = 32, .outputs = 2};
#if defined(JUCE_ASIO) && JUCE_ASIO
constexpr bool kWithAsio = true;
#else
constexpr bool kWithAsio = false;
#endif

juce::File settingsFolder()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("ScratchNotes");
}

std::filesystem::path settingsFile(const char* name)
{
    const auto file = settingsFolder().getChildFile(name);
    const std::string utf8 = file.getFullPathName().toStdString();
    // JUCE strings are UTF-8; std::filesystem only treats char8_t input as UTF-8 on every platform.
    return {std::u8string{utf8.begin(), utf8.end()}};
}

/// New projects get their folder here (F-PJ-01).
std::filesystem::path projectsFolder()
{
    return io::pathFromUtf8(juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                                .getChildFile("Scratch Notes")
                                .getFullPathName()
                                .toStdString());
}

/// The language of the operating system, e.g. "de-DE".
std::string systemLanguage()
{
    return juce::SystemStats::getDisplayLanguage().toStdString();
}

/// The translation files built into the program (resources/Languages), with the saved language applied.
i18n::LanguageCatalog appliedLanguages(const io::SettingsStore& settings)
{
    i18n::LanguageCatalog catalog;
    for (const auto* name : std::span{&LanguageData::namedResourceList[0],
                                      static_cast<std::size_t>(LanguageData::namedResourceListSize)})
    {
        int size = 0;
        const auto* data = LanguageData::getNamedResource(name, size);
        const juce::String fileName{LanguageData::getNamedResourceOriginalFilename(name)};
        catalog.add(fileName.upToLastOccurrenceOf(".", false, false).toStdString(),
                    std::string{data, static_cast<std::size_t>(size)});
    }
    catalog.apply(
        catalog.resolve(settings.load().value_or(i18n::LanguageCatalog::kSystemLanguage), systemLanguage()));
    return catalog;
}

void showWarning(const std::string& title, const std::string& message)
{
    juce::AlertWindow::showAsync(
        juce::MessageBoxOptions::makeOptionsOk(juce::MessageBoxIconType::WarningIcon,
                                               juce::String::fromUTF8(title.c_str()),
                                               juce::String::fromUTF8(message.c_str())),
        nullptr);
}

} // namespace

AppComposition::AppComposition(theme::LookAndFeel& lookAndFeel, std::function<void()> quit)
    : quit_(std::move(quit)), languageSettings_(fileSystem_, settingsFile("language.txt")),
      languages_(appliedLanguages(languageSettings_)), themeSettings_(fileSystem_, settingsFile("theme.txt")),
      themeSetting_(
          themeSettings_,
          [] { return juce::Desktop::getInstance().isDarkModeActive(); },
          [&lookAndFeel](ui::Theme shown)
          {
              lookAndFeel.setTheme(shown);
              theme::refreshWindows();
          }),
      project_(model::ProjectFactory::createDefault({})),
      pluginSettings_(fileSystem_, settingsFile("plugins.xml")), pluginHost_(pluginSettings_,
                                                                             settingsFolder(),
                                                                             [this]
                                                                             {
                                                                                 // A new search may have
                                                                                 // found plugins the project
                                                                                 // misses.
                                                                                 effectRack_.retryMissing();
                                                                                 snapshotPublisher_.publish();
                                                                             }),
      effectRack_(project_, undoManager_, pluginHost_, idGenerator_, [this] { return deviceSampleRate(); }),
      takeAudio_(takeLoader_, [this] { return document_.currentFolder(); }),
      scoreSounds_(fileSystem_, [this] { return document_.currentFolder(); }),
      snapshotPublisher_(
          project_,
          snapshots_,
          [this](const std::string& file) { return takeAudio_.audio(file); },
          [this] { return scoreSounds_.voices(project_); },
          [this](const model::Voice& voice, model::Signal signal)
          { return effectRack_.chain(voice, signal); }),
      projectRepository_(fileSystem_), lastProjectSettings_(fileSystem_, settingsFile("last-project.txt")),
      document_(
          project_,
          undoManager_,
          projectRepository_,
          documentView_,
          {.projectsFolder = projectsFolder(),
           .timestamp = [] { return juce::Time::getCurrentTime().formatted("%Y-%m-%d %H-%M").toStdString(); },
           .rememberFolder = [this](const std::filesystem::path& folder)
           { lastProjectSettings_.save(io::utf8FromPath(folder)); },
           .recoveryState = [this] { return recording_.projectWithRunningTakes(); }}),
      transcriptionThread_(ModelData::basicpitch_onnx, ModelData::basicpitch_onnxSize),
      transcription_(
          project_,
          fileSystem_,
          transcriptionThread_,
          {.projectFolder = [this] { return document_.currentFolder(); }, .showMessage = showWarning}),
      gridCorrection_(
          project_,
          fileSystem_,
          {.projectFolder = [this] { return document_.currentFolder(); }, .showMessage = showWarning}),
      noteCorrection_(
          project_,
          undoManager_,
          fileSystem_,
          {.projectFolder = [this] { return document_.currentFolder(); }, .showMessage = showWarning}),
      beatTapper_(gridCorrection_,
                  {.positionSeconds = [this] { return transportControl_.positionSeconds(); },
                   .isPlaying = [this] { return transportControl_.isPlaying(); },
                   .outputLatencySeconds = [this] { return ui::outputLatencyMs(deviceInfo()) / 1000.0; }}),
      scoreExport_(
          project_,
          fileSystem_,
          documentView_,
          [this] { return document_.currentFolder(); },
          pdfPrinter_,
          io::pathFromUtf8(juce::File::getSpecialLocation(juce::File::currentExecutableFile)
                               .getSiblingFile("verovio-data")
                               .getFullPathName()
                               .toStdString())),
      latencySettings_(fileSystem_, settingsFile("latency-offset.txt")), latency_(latencySettings_),
      trackEditor_(model::Project{project_, &undoManager_}),
      recording_(
          project_,
          undoManager_,
          recorder_,
          transport_,
          fileSystem_,
          writerThread_,
          idGenerator_,
          {.projectFolder = [this](const ui::RecordingEnvironment::FolderCallback& onFolder)
           { document_.withFolder(onFolder); },
           .deviceSampleRate = [this] { return deviceSampleRate(); },
           .latencySamples = [this] { return latency_.samples(deviceInfo()); },
           .now = [] { return juce::Time::getCurrentTime().formatted("%Y-%m-%dT%H:%M:%S").toStdString(); },
           .showMessage = showWarning,
           .takesRecorded = [this](const std::vector<std::string>& takeIds)
           { transcription_.transcribeNew(takeIds); },
           .deviceStarts = [this] { return audioCallback_.deviceStarts(); },
           .takesStarted = [this] { document_.writeRecovery(); }}),
      takeImport_(
          project_,
          undoManager_,
          fileSystem_,
          audioReader_,
          idGenerator_,
          documentView_,
          {.projectFolder = [this](const ui::TakeImportEnvironment::FolderCallback& onFolder)
           { document_.withFolder(onFolder); },
           .isRecording = [this] { return recording_.state() != ui::RecordingController::State::idle; },
           .numInputs = [this] { return static_cast<int>(inputNames().size()); },
           .now = [] { return juce::Time::getCurrentTime().formatted("%Y-%m-%dT%H:%M:%S").toStdString(); },
           .showMessage = showWarning,
           .takesImported = [this](const std::vector<std::string>& takeIds)
           { transcription_.transcribeNew(takeIds); }}),
      transportControl_(
          transport_,
          {.sampleRate = [this] { return deviceSampleRate(); },
           .isRecording = [this] { return recording_.state() != ui::RecordingController::State::idle; },
           .stopRecording = [this] { recording_.stop(); }}),
      latencyCalibration_(latencyProbe_, transport_, latency_, [this] { return deviceInfo(); }),
      deviceSettings_(fileSystem_, settingsFile("audio-device.xml")),
      testTone_(kTestToneFrequencyHz, kTestToneGain), audioCallback_({.snapshots = snapshots_,
                                                                      .transport = transport_,
                                                                      .meter = inputMeter_,
                                                                      .recorder = recorder_,
                                                                      .tone = testTone_,
                                                                      .probe = latencyProbe_}),
      deviceSupervisor_(deviceManager_, deviceSettings_, audioCallback_, kDefaultChannels),
      effectWindows_(project_, effectRack_, pluginHost_),
      mainMenu_(
          [this] { requestQuit(); },
          {.newProject = [this] { document_.newProject(); },
           .open = [this] { document_.open(); },
           .save = [this] { save(); },
           .saveAs = [this] { saveAs(); },
           .importAudio = [this] { takeImport_.importAsNewVoice(); },
           .exportMidi = [this] { scoreExport_.exportAs(ui::ExportFormat::midi); },
           .exportMusicXml = [this] { scoreExport_.exportAs(ui::ExportFormat::musicXml); },
           .exportPdf = [this] { scoreExport_.exportAs(ui::ExportFormat::pdf); },
           .exportSvg = [this] { scoreExport_.exportAs(ui::ExportFormat::svg); }},
          {.undo = [this] { document_.undo(); },
           .redo = [this] { document_.redo(); },
           .canUndo = [this] { return document_.canUndo(); },
           .canRedo = [this] { return document_.canRedo(); },
           .addVoice = [this] { addVoice(); }},
          {.togglePlay = [this] { transportControl_.togglePlay(); },
           .returnToStart = [this] { transportControl_.returnToStart(); },
           .toggleRecord = [this] { recording_.toggle(); },
           .toggleClick = [this]
           { trackEditor_.setClickOn(!model::Project{project_, nullptr}.mix().isClickOn()); },
           .toggleTranscription = [this]
           { trackEditor_.setPlaysTranscription(!trackEditor_.playsTranscription()); },
           .playing = [this] { return transportControl_.isPlaying(); },
           .recording = [this] { return recording_.state() != ui::RecordingController::State::idle; },
           .clickOn = [this] { return model::Project{project_, nullptr}.mix().isClickOn(); },
           .playsTranscription = [this] { return trackEditor_.playsTranscription(); }},
          {.showSettings = [this] { showAudioSettings(); },
           .toggleTestTone = [this] { testTone_.setEnabled(!testTone_.isEnabled()); },
           .testToneOn = [this] { return testTone_.isEnabled(); },
           .showLatency = [this] { showLatency(); },
           .showPlugins = [this] { effectWindows_.showPluginList(); }},
          {.transcribe = [this] { transcription_.transcribeActiveTakes(); },
           .cancel = [this] { transcription_.cancel(); },
           .detectGridAgain = [this] { gridCorrection_.detectAgain(); },
           .tapBeat = [this] { beatTapper_.tap(); },
           .running = [this] { return transcription_.isRunning(); }},
          {.showAbout = [this]
           { showAboutDialog(ui::makeAboutInfo(JUCE_APPLICATION_VERSION_STRING, kWithAsio), dialogParent_); },
           .languages =
               [this]
           {
               return languages_.choices(
                   languageSettings_.load().value_or(i18n::LanguageCatalog::kSystemLanguage),
                   systemLanguage());
           },
           .chooseLanguage = [this](const std::string& setting) { chooseLanguage(setting); },
           .themes = [this] { return themeSetting_.choices(); },
           .chooseTheme = [this](const std::string& setting) { themeSetting_.choose(setting); }})
{
    const auto lastProject = lastProjectSettings_.load();
    document_.start(lastProject ? std::optional{io::pathFromUtf8(*lastProject)} : std::nullopt);
    themeSetting_.apply();
    juce::Desktop::getInstance().addDarkModeSettingListener(this);
    deviceSupervisor_.open();
    deviceManager_.addAudioCallback(&audioCallback_);
    deviceManager_.addChangeListener(this);
    startTimer(kWatchIntervalMs);
}

AppComposition::~AppComposition()
{
    stopTimer();
    juce::Desktop::getInstance().removeDarkModeSettingListener(this);
    deviceManager_.removeChangeListener(this);
    deviceManager_.removeAudioCallback(&audioCallback_);
    deviceManager_.closeAudioDevice();
}

std::unique_ptr<juce::Component> AppComposition::createMainComponent()
{
    return std::make_unique<MainComponent>(
        deviceManager_,
        deviceSupervisor_,
        TrackViewContext{.project = project_,
                         .editor = trackEditor_,
                         .recording = recording_,
                         .imports = takeImport_,
                         .transcription = transcription_,
                         .grid = gridCorrection_,
                         .notes = noteCorrection_,
                         .tapper = beatTapper_,
                         .transport = transportControl_,
                         .meter = inputMeter_,
                         .inputNames = [this] { return inputNames(); },
                         .projectFolder = [this] { return document_.currentFolder(); },
                         .showEffects = [this](const std::string& voiceId)
                         { effectWindows_.showChain(voiceId); }},
        [this] { addVoice(); });
}

void AppComposition::requestQuit()
{
    effectRack_.storeStates();
    document_.requestClose(quit_);
}

void AppComposition::save()
{
    effectRack_.storeStates();
    document_.save();
}

void AppComposition::saveAs()
{
    effectRack_.storeStates();
    document_.saveAs();
}

void AppComposition::changeListenerCallback(juce::ChangeBroadcaster* /*source*/)
{
    if (const auto xml = deviceManager_.createStateXml())
        deviceSettings_.save(xml->toString().toStdString());
}

void AppComposition::timerCallback()
{
    recording_.watchDevice(deviceSupervisor_.isRunning());
    effectRack_.poll();
    effectWindows_.poll();
    document_.poll();
}

void AppComposition::chooseLanguage(const std::string& setting)
{
    // An empty setting follows the system language, like no setting at all.
    languageSettings_.save(setting);
    const auto code = languages_.resolve(setting, systemLanguage());
    juce::AlertWindow::showMessageBoxAsync(
        juce::MessageBoxIconType::InfoIcon,
        juce::String::fromUTF8(languages_.translate(code, "Language").c_str()),
        juce::String::fromUTF8(languages_.restartNotice(setting, systemLanguage()).c_str()));
}

void AppComposition::addVoice()
{
    model::Project project{project_, &undoManager_};
    static_cast<void>(ui::addVoice(project, idGenerator_, static_cast<int>(inputNames().size())));
}

std::vector<std::string> AppComposition::inputNames()
{
    std::vector<std::string> names;
    if (auto* device = deviceManager_.getCurrentAudioDevice())
        for (const auto& name : device->getInputChannelNames())
            names.push_back(name.toStdString());
    return names;
}

void AppComposition::showAudioSettings()
{
    showAudioSettingsDialog(deviceManager_, dialogParent_);
}

void AppComposition::checkAudioDevice()
{
    const auto info = deviceInfo();
    if (info.open)
        return;
    // AlertWindow button results for three buttons: first = 1, second = 2, third = 0.
    constexpr int kSettings = 1;
    constexpr int kQuit = 0;
    auto options = juce::MessageBoxOptions()
                       .withIconType(juce::MessageBoxIconType::WarningIcon)
                       .withTitle(i18n::trJuce("No audio device"))
                       .withMessage(juce::String::fromUTF8(ui::audioProblemText(info).c_str()))
                       .withButton(i18n::trJuce("Audio settings..."))
                       .withButton(i18n::trJuce("Continue without audio"))
                       .withButton(i18n::trJuce("Quit"))
                       .withAssociatedComponent(dialogParent_);
    juce::AlertWindow::showAsync(options,
                                 [this](int result)
                                 {
                                     if (result == kSettings)
                                         showAudioSettings();
                                     else if (result == kQuit)
                                         requestQuit();
                                 });
}

void AppComposition::showLatency()
{
    showLatencyDialog(latencyCalibration_, latency_, inputNames(), dialogParent_);
}

ui::AudioDeviceInfo AppComposition::deviceInfo()
{
    return describeDevice(deviceManager_, deviceSupervisor_);
}

double AppComposition::deviceSampleRate()
{
    auto* device = deviceManager_.getCurrentAudioDevice();
    return device != nullptr ? device->getCurrentSampleRate() : 0.0;
}

} // namespace snotes::app

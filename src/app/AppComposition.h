#pragma once

#include "app/AudioCallback.h"
#include "app/AudioDeviceSupervisor.h"
#include "app/EffectWindows.h"
#include "app/JuceDocumentView.h"
#include "app/JucePluginHost.h"
#include "app/JuceTakeAudioLoader.h"
#include "app/MainMenu.h"
#include "app/PdfPrinter.h"
#include "app/Theme.h"
#include "app/TranscriptionThread.h"
#include "app/WriterThread.h"
#include "engine/InputMeter.h"
#include "engine/LatencyProbe.h"
#include "engine/Recorder.h"
#include "engine/TestToneSource.h"
#include "engine/Transport.h"
#include "i18n/LanguageCatalog.h"
#include "io/ProjectRepository.h"
#include "io/SettingsStore.h"
#include "io/StdFileSystem.h"
#include "model/SnapshotPublisher.h"
#include "model/UuidGenerator.h"
#include "ui/BeatTapper.h"
#include "ui/DocumentController.h"
#include "ui/EffectRack.h"
#include "ui/GridCorrection.h"
#include "ui/LatencyCalibration.h"
#include "ui/LatencyCompensation.h"
#include "ui/NoteCorrection.h"
#include "ui/RecordingController.h"
#include "ui/ScoreExport.h"
#include "ui/ScoreSounds.h"
#include "ui/TakeAudioCache.h"
#include "ui/TakeImport.h"
#include "ui/ThemeSetting.h"
#include "ui/TrackList.h"
#include "ui/TranscriptionController.h"
#include "ui/TransportControl.h"

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace snotes::app
{

/// Composition root (E-05): the only place where the object graph is created and wired. Members are
/// declared in dependency order, so they are destroyed in reverse.
class AppComposition final : private juce::ChangeListener,
                             private juce::DarkModeSettingListener,
                             private juce::Timer
{
public:
    /// The colour scheme is shown through `lookAndFeel`, the program's default look and feel.
    AppComposition(theme::LookAndFeel& lookAndFeel, std::function<void()> quit);
    ~AppComposition() override;

    AppComposition(const AppComposition&) = delete;
    AppComposition& operator=(const AppComposition&) = delete;
    AppComposition(AppComposition&&) = delete;
    AppComposition& operator=(AppComposition&&) = delete;

    [[nodiscard]] std::unique_ptr<juce::Component> createMainComponent();
    [[nodiscard]] MainMenu& mainMenu() { return mainMenu_; }
    /// Component the dialogs are centred on.
    void setDialogParent(juce::Component* parent) { dialogParent_ = parent; }
    /// Without an open audio device, asks whether to open the audio settings, go on without audio or quit
    /// (F-AO-03). Call once the main window is shown.
    void checkAudioDevice();
    /// Shows the window title with the project name.
    void setTitleSink(JuceDocumentView::TitleSink sink) { documentView_.setTitleSink(std::move(sink)); }
    /// Quits unless the user cancels the question for unsaved changes (F-PJ-02).
    void requestQuit();

private:
    /// Saves the device settings whenever they change (F-AO-04).
    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
    /// The operating system switched between light and dark mode.
    void darkModeSettingChanged() override { themeSetting_.systemChanged(); }
    /// Once a second: the recovery file (F-AU-06), a recording on a failed device (F-AO-04) and the plugin
    /// states (F-FX-06).
    void timerCallback() override;
    /// Saves the language of "Hilfe > Sprache"; it shows after a restart.
    void chooseLanguage(const std::string& setting);
    void showAudioSettings();
    void showLatency();
    [[nodiscard]] ui::AudioDeviceInfo deviceInfo();
    [[nodiscard]] double deviceSampleRate();
    void addVoice();
    /// Stores the plugin states in the project, then saves it (F-FX-06).
    void save();
    void saveAs();
    [[nodiscard]] std::vector<std::string> inputNames();

    std::function<void()> quit_;
    io::StdFileSystem fileSystem_;
    // Language: applied before any other member, so every text is created in it.
    io::SettingsStore languageSettings_;
    i18n::LanguageCatalog languages_;
    // Colour scheme: applied before the components are created, which take its colours.
    io::SettingsStore themeSettings_;
    ui::ThemeSetting themeSetting_;
    // Project (AP1): one tree for the whole run; new and opened projects are copied into it.
    juce::UndoManager undoManager_;
    juce::ValueTree project_;
    // Effect chains (AP12): the plugins outlive the snapshots that play them.
    io::SettingsStore pluginSettings_;
    JucePluginHost pluginHost_;
    model::UuidGenerator idGenerator_;
    ui::EffectRack effectRack_;
    model::ProjectSnapshotExchange snapshots_;
    // Playback (AP3): the snapshots carry the takes, read once and shared while they play.
    JuceTakeAudioLoader takeLoader_;
    ui::TakeAudioCache takeAudio_;
    // Playing the transcription to compare (AP9): the notes of the score's MIDI file.
    ui::ScoreSounds scoreSounds_;
    model::SnapshotPublisher snapshotPublisher_;
    io::ProjectRepository projectRepository_;
    io::SettingsStore lastProjectSettings_;
    JuceDocumentView documentView_;
    ui::DocumentController document_;
    // Note detection (AP4): one take after the other on its own thread.
    TranscriptionThread transcriptionThread_;
    ui::TranscriptionController transcription_;
    // Correction (AP9): the beat grid of all voices.
    ui::GridCorrection gridCorrection_;
    ui::NoteCorrection noteCorrection_;
    ui::BeatTapper beatTapper_;
    // Export (AP8, AP11): the score files of the last note detection, copied or printed where the user wants.
    PdfPrinter pdfPrinter_;
    ui::ScoreExport scoreExport_;
    // Recording (AP2): the audio thread fills the session's rings, the writer thread writes the files.
    engine::InputMeter inputMeter_;
    engine::Recorder recorder_;
    engine::Transport transport_;
    engine::LatencyProbe latencyProbe_;
    io::SettingsStore latencySettings_;
    ui::LatencyCompensation latency_;
    WriterThread writerThread_;
    ui::TrackEditor trackEditor_;
    ui::RecordingController recording_;
    // Import (AP10): audio files as takes, transcribed like recordings.
    io::AudioFileReader audioReader_;
    ui::TakeImport takeImport_;
    ui::TransportControl transportControl_;
    ui::LatencyCalibration latencyCalibration_;
    io::SettingsStore deviceSettings_;
    engine::TestToneSource testTone_;
    AudioCallback audioCallback_;
    juce::AudioDeviceManager deviceManager_;
    AudioDeviceSupervisor deviceSupervisor_;
    // Windows of the effect chains and plugin editors: closed before the plugins are freed.
    EffectWindows effectWindows_;
    MainMenu mainMenu_;
    juce::Component* dialogParent_ = nullptr;
};

} // namespace snotes::app

# Testable logic (E-02): everything in this library is measured by the coverage gate.
add_library(snotes_core STATIC
    audio/DeviceRecovery.cpp
    audio/DriverChoice.cpp
    engine/AudioEngine.cpp
    engine/AudioRingBuffer.cpp
    engine/CallbackLoad.cpp
    engine/ClickTrack.cpp
    engine/EffectChain.cpp
    engine/InputMeter.cpp
    engine/LatencyProbe.cpp
    engine/NoteSynth.cpp
    engine/PlaybackMixer.cpp
    engine/RecordingSession.cpp
    engine/TakeAudio.cpp
    engine/TestToneSource.cpp
    engine/Transport.cpp
    i18n/LanguageCatalog.cpp
    i18n/Translate.cpp
    io/AudioFileReader.cpp
    io/ProjectRepository.cpp
    io/ProjectSerializer.cpp
    io/SettingsStore.cpp
    io/StdFileSystem.cpp
    io/TakeFileWriter.cpp
    io/WavWriter.cpp
    model/BeatGrid.cpp
    model/InstrumentProfile.cpp
    model/Project.cpp
    model/ProjectFactory.cpp
    model/SnapshotBuilder.cpp
    model/SnapshotPublisher.cpp
    model/TreeChangeListener.cpp
    model/TreeNode.cpp
    model/UuidGenerator.cpp
    notation/MusicXml.cpp
    notation/PdfDocument.cpp
    notation/Score.cpp
    notation/ScoreMidi.cpp
    notation/ScoreRenderer.cpp
    notation/SvgForJuce.cpp
    rhythm/BeatTracker.cpp
    rhythm/CleanUp.cpp
    rhythm/Fft.cpp
    rhythm/Meter.cpp
    rhythm/NoteEdit.cpp
    rhythm/OnsetStrength.cpp
    rhythm/Quantizer.cpp
    rhythm/RhythmAnalysis.cpp
    rhythm/RhythmCsv.cpp
    rhythm/Statistics.cpp
    tab/TabText.cpp
    tab/Tablature.cpp
    transcription/CommandLine.cpp
    transcription/LevelGate.cpp
    transcription/NoteCsv.cpp
    transcription/NoteMidi.cpp
    transcription/NoteCreation.cpp
    transcription/OnnxPitchModel.cpp
    transcription/OnnxRuntime.cpp
    transcription/PitchAnalysis.cpp
    transcription/Resampler.cpp
    transcription/Techniques.cpp
    transcription/Transcriber.cpp
    ui/AboutInfo.cpp
    ui/AudioStatus.cpp
    ui/BeatTapper.cpp
    ui/DocumentController.cpp
    ui/EffectChainText.cpp
    ui/EffectRack.cpp
    ui/GridCorrection.cpp
    ui/LatencyCalibration.cpp
    ui/LatencyCompensation.cpp
    ui/LevelMeter.cpp
    ui/NoteCorrection.cpp
    ui/RecordingController.cpp
    ui/RecordingTime.cpp
    ui/RhythmUpdate.cpp
    ui/ScoreDisplay.cpp
    ui/ScoreExport.cpp
    ui/ScoreSounds.cpp
    ui/TakeAudioCache.cpp
    ui/TakeFileNames.cpp
    ui/TakeImport.cpp
    ui/ThemeSetting.cpp
    ui/TrackList.cpp
    ui/TranscriptionController.cpp
    ui/TransportControl.cpp
    ui/VoiceList.cpp
)
target_include_directories(snotes_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(snotes_core PUBLIC snotes_juce snotes_onnxruntime PRIVATE snotes_verovio)
snotes_enable_warnings(snotes_core)

if(NOT SNOTES_BUILD_APP)
    return()
endif()

# Humble objects (E-03): JUCE glue without logic, listed in coverage-exclusions.txt.
set(SNOTES_APP_SOURCES
    app/Main.cpp
    app/AboutDialog.cpp
    app/AppComposition.cpp
    app/AudioDeviceSupervisor.cpp
    app/Dialogs.cpp
    app/EffectWindows.cpp
    app/JuceDocumentView.cpp
    app/JucePluginHost.cpp
    app/JuceTakeAudioLoader.cpp
    app/LatencyDialog.cpp
    app/MainComponent.cpp
    app/MainMenu.cpp
    app/PdfPrinter.cpp
    app/PluginScanWorker.cpp
    app/ScoreView.cpp
    app/TrackView.cpp
    app/TranscriptionThread.cpp
    app/WriterThread.cpp
)

juce_add_gui_app(ScratchNotes
    PRODUCT_NAME "Scratch Notes"
    COMPANY_NAME "ladych"
    VERSION ${PROJECT_VERSION}
    ICON_BIG "${PROJECT_SOURCE_DIR}/resources/Icon/ScratchNotes.png"
)

target_sources(ScratchNotes PRIVATE ${SNOTES_APP_SOURCES})
snotes_enable_warnings_for_sources(${SNOTES_APP_SOURCES})

target_compile_definitions(ScratchNotes PRIVATE
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:ScratchNotes,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:ScratchNotes,JUCE_VERSION>"
)

# Translation files (i18n::LanguageCatalog): one file per language, see resources/Languages/de.txt.
file(GLOB SNOTES_LANGUAGE_FILES CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/resources/Languages/*.txt")
juce_add_binary_data(ScratchNotesLanguages
    HEADER_NAME LanguageData.h
    NAMESPACE LanguageData
    SOURCES ${SNOTES_LANGUAGE_FILES})
# Its generated header is included as a system header, so clang-tidy does not check it.
target_link_libraries(ScratchNotes PRIVATE $<LINK_ONLY:ScratchNotesLanguages>)
target_include_directories(ScratchNotes SYSTEM PRIVATE
    $<TARGET_PROPERTY:ScratchNotesLanguages,INTERFACE_INCLUDE_DIRECTORIES>)

# JUCE itself comes compiled from snotes_juce through snotes_core (cmake/ScratchNotesJuce.cmake).
target_link_libraries(ScratchNotes PRIVATE snotes_core)
snotes_copy_onnxruntime(ScratchNotes)
snotes_copy_verovio_data(ScratchNotes)

# The Basic Pitch model (Apache 2.0, resources/Models/LICENSE) is built into the program and the command line
# tool, so the note detection needs no files next to them (F-TX-02).
juce_add_binary_data(ScratchNotesModel
    HEADER_NAME ModelData.h
    NAMESPACE ModelData
    SOURCES "${PROJECT_SOURCE_DIR}/resources/Models/basic-pitch.onnx")
target_link_libraries(ScratchNotes PRIVATE $<LINK_ONLY:ScratchNotesModel>)
target_include_directories(ScratchNotes SYSTEM PRIVATE
    $<TARGET_PROPERTY:ScratchNotesModel,INTERFACE_INCLUDE_DIRECTORIES>)

# Command line tool (Pflichtenheft 3): the note detection without the program. Humble main, logic in
# transcription/CommandLine, NoteCsv and NoteMidi.
add_executable(scratchnotes-transcribe cli/TranscribeMain.cpp)
snotes_enable_warnings(scratchnotes-transcribe)
target_link_libraries(scratchnotes-transcribe PRIVATE snotes_core $<LINK_ONLY:ScratchNotesModel>)
target_include_directories(scratchnotes-transcribe SYSTEM PRIVATE
    $<TARGET_PROPERTY:ScratchNotesModel,INTERFACE_INCLUDE_DIRECTORIES>)
snotes_copy_onnxruntime(scratchnotes-transcribe)

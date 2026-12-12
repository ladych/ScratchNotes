#include "ui/AudioStatus.h"

#include "i18n/TestLanguage.h"

#include <gtest/gtest.h>

namespace snotes::ui
{
namespace
{

AudioDeviceInfo jack128()
{
    return {.open = true,
            .driver = "JACK",
            .device = "system",
            .sampleRate = 48000.0,
            .bufferSize = 128,
            .inputLatencySamples = 128,
            .outputLatencySamples = 256,
            .inputChannels = 4,
            .outputChannels = 2};
}

TEST(AudioStatusTest, Q02_LatenciesAreTheDriversValues)
{
    EXPECT_NEAR(inputLatencyMs(jack128()), 2.667, 1.0e-3);
    EXPECT_NEAR(outputLatencyMs(jack128()), 5.333, 1.0e-3);
}

TEST(AudioStatusTest, Q02_WithoutDriverValueEachLatencyIsOneBuffer)
{
    auto info = jack128();
    info.inputLatencySamples = 0;
    info.outputLatencySamples = 0;
    EXPECT_NEAR(inputLatencyMs(info), 2.667, 1.0e-3);
    EXPECT_NEAR(outputLatencyMs(info), 2.667, 1.0e-3);
}

TEST(AudioStatusTest, Q01_RoundTripIsInputPlusOutputLatency)
{
    EXPECT_NEAR(roundTripLatencyMs(jack128()), 8.0, 1.0e-9);
}

TEST(AudioStatusTest, Q02_StatusLineShowsDeviceBufferLatenciesAndChannels)
{
    EXPECT_EQ(audioStatusText(jack128()),
              "JACK | system | 48000 Hz | Buffer 128 (2,7 ms) | Roundtrip 8,0 ms (Eingang 2,7 ms, Ausgang "
              "5,3 ms) | "
              "4 Eingänge, 2 Ausgänge");
}

TEST(AudioStatusTest, FUI01_StatusLineInEnglishUsesDecimalPoints)
{
    const i18n::test::ScopedEnglish english;
    EXPECT_EQ(
        audioStatusText(jack128()),
        "JACK | system | 48000 Hz | Buffer 128 (2.7 ms) | Round trip 8.0 ms (input 2.7 ms, output 5.3 ms) | "
        "4 inputs, 2 outputs");
}

TEST(AudioStatusTest, Q01_MarksARoundTripAboveTenMilliseconds)
{
    auto info = jack128();
    info.outputLatencySamples = 384;
    EXPECT_NE(audioStatusText(info).find("Roundtrip 10,7 ms über 10 ms (Eingang"), std::string::npos);
    info.outputLatencySamples = 352; // exactly 10 ms
    EXPECT_EQ(audioStatusText(info).find("über 10 ms"), std::string::npos);
}

TEST(AudioStatusTest, FAU01_WarnsWhenTheDeviceHasNoInputs)
{
    auto info = jack128();
    info.inputChannels = 0;
    EXPECT_NE(audioStatusText(info).find("| Kein Eingang, Aufnahme nicht möglich, 2 Ausgänge"),
              std::string::npos);
}

TEST(AudioStatusTest, Q02_ClosedDevice)
{
    AudioDeviceInfo info;
    EXPECT_EQ(audioStatusText(info), "Kein Audio-Gerät geöffnet");
    info.open = true;
    EXPECT_EQ(audioStatusText(info), "Kein Audio-Gerät geöffnet");
}

TEST(AudioStatusTest, Q03_ShowsDropoutsWhenTheDriverCountsThem)
{
    auto info = jack128();
    info.xruns = 3;
    EXPECT_EQ(audioStatusText(info),
              "JACK | system | 48000 Hz | Buffer 128 (2,7 ms) | Roundtrip 8,0 ms (Eingang 2,7 ms, Ausgang "
              "5,3 ms) | "
              "4 Eingänge, 2 Ausgänge | XRuns: 3");
    info.xruns = 0;
    EXPECT_NE(audioStatusText(info).find("| XRuns: 0"), std::string::npos);
}

TEST(AudioStatusTest, Q09_WarnsWhileTheDeviceGivesNoAudio)
{
    auto info = jack128();
    info.stalled = true;
    EXPECT_EQ(audioStatusText(info).rfind("Audio-Gerät antwortet nicht, neuer Versuch läuft | JACK | ", 0),
              0U);
    AudioDeviceInfo closed;
    closed.stalled = true;
    EXPECT_EQ(audioStatusText(closed),
              "Audio-Gerät antwortet nicht, neuer Versuch läuft | Kein Audio-Gerät geöffnet");
}

TEST(AudioStatusTest, FAO03_NamesTheDeviceAFallbackReplaces)
{
    auto info = jack128();
    info.driver = "Windows Audio";
    info.device = "Lautsprecher";
    info.replacedDevice = "ASIO: SSL 12 ASIO Driver";
    EXPECT_EQ(audioStatusText(info).rfind(
                  "Ersatz für ASIO: SSL 12 ASIO Driver | Windows Audio | Lautsprecher | ", 0),
              0U);
}

AudioDeviceInfo busyUr44c()
{
    AudioDeviceInfo info;
    info.failedType = "ALSA";
    info.failedDevice = "Steinberg UR44C, USB Audio; Direct hardware device without any conversions";
    info.failure = "no channels";
    return info;
}

TEST(AudioStatusTest, FAO03_AlsaReportsABusyDeviceAsNoChannels)
{
    EXPECT_TRUE(isDeviceBusy("ALSA", "no channels"));
    EXPECT_TRUE(isDeviceBusy("ALSA HW", "no channels"));
    EXPECT_TRUE(isDeviceBusy("ALSA", "The device \"hw:1\" is busy (another application is using it)."));
    EXPECT_FALSE(isDeviceBusy("JACK", "no channels"));
    EXPECT_FALSE(isDeviceBusy("ALSA", "device didn't start"));
}

TEST(AudioStatusTest, FAO03_NamesTheBusyChosenDeviceWhenNoneIsOpen)
{
    auto info = busyUr44c();
    info.stalled = true;
    EXPECT_EQ(audioStatusText(info),
              "Kein Audio-Gerät geöffnet: Steinberg UR44C, USB Audio ist belegt, ein anderes Programm (z. B. "
              "eine DAW) benutzt es. Neuer Versuch alle paar Sekunden");
}

TEST(AudioStatusTest, FAO03_NamesTheDriversErrorForOtherFailures)
{
    auto info = busyUr44c();
    info.failure = "device didn't start";
    EXPECT_EQ(audioStatusText(info),
              "Kein Audio-Gerät geöffnet: Steinberg UR44C, USB Audio ließ sich nicht öffnen (device didn't "
              "start). Neuer Versuch alle paar Sekunden");
}

TEST(AudioStatusTest, FAO03_SaysWhenTheChosenDeviceIsNotConnected)
{
    auto info = busyUr44c();
    info.failure =
        "No such device: Steinberg UR44C, USB Audio; Direct hardware device without any conversions";
    EXPECT_EQ(
        audioStatusText(info),
        "Kein Audio-Gerät geöffnet: Steinberg UR44C, USB Audio ist nicht angeschlossen. Neuer Versuch alle "
        "paar Sekunden");
}

TEST(AudioStatusTest, FAO03_DialogTextNamesTheReasonAndWhatToDo)
{
    EXPECT_EQ(audioProblemText(busyUr44c())
                  .rfind("Steinberg UR44C, USB Audio ist belegt, ein anderes Programm (z. "
                         "B. eine DAW) benutzt es.\n\nWähle in den Audio-Einstellungen",
                         0),
              0U);
    EXPECT_EQ(audioProblemText(AudioDeviceInfo{}).rfind("Es ließ sich kein Audio-Gerät öffnen.\n\n", 0), 0U);
}

TEST(AudioStatusTest, FAO03_NamesTheBusyDeviceAFallbackReplaces)
{
    auto info = jack128();
    info.replacedDevice = "ALSA: Steinberg UR44C, USB Audio; Direct hardware device without any conversions";
    const auto busy = busyUr44c();
    info.failedType = busy.failedType;
    info.failedDevice = busy.failedDevice;
    info.failure = busy.failure;
    EXPECT_EQ(
        audioStatusText(info).rfind("Steinberg UR44C, USB Audio ist belegt, ein anderes Programm (z. B. eine "
                                    "DAW) benutzt es | JACK | system | ",
                                    0),
        0U);
}

TEST(AudioStatusTest, Q03_ShowsSlowCallbacksOnlyIfThereAreAny)
{
    auto info = jack128();
    info.xruns = 0;
    EXPECT_EQ(audioStatusText(info).find("Callbacks"), std::string::npos);
    info.slowCallbacks = 2;
    EXPECT_TRUE(audioStatusText(info).ends_with("| XRuns: 0 | Zu langsame Callbacks: 2"));
    info.xruns = -1;
    EXPECT_TRUE(audioStatusText(info).ends_with("2 Ausgänge | Zu langsame Callbacks: 2"));
}

TEST(AudioStatusTest, Q03_ShowsTheCallbackLoadOnceMeasured)
{
    auto info = jack128();
    info.xruns = 0;
    info.loadMean = 0.124;
    info.loadPeak = 0.305;
    EXPECT_TRUE(audioStatusText(info).ends_with("| XRuns: 0 | CPU 12 % (Spitze 31 %)"));
}

TEST(AudioStatusTest, Q03_NamesCountsSinceTheRecordingStarted)
{
    auto info = jack128();
    info.xruns = 1;
    info.slowCallbacks = 2;
    info.sinceRecording = true;
    EXPECT_TRUE(audioStatusText(info).ends_with(
        "| XRuns seit Aufnahmestart: 1 | Zu langsame Callbacks seit Aufnahmestart: 2"));
}

TEST(AudioStatusTest, Q03_CountsDropoutsFromTheStartOfTheRecording)
{
    DropoutCounter counter;
    auto info = jack128();
    info.xruns = 5;
    info.slowCallbacks = 3;
    counter.update(info, false);
    EXPECT_EQ(info.xruns, 5);
    EXPECT_FALSE(info.sinceRecording);

    counter.update(info, true);
    EXPECT_EQ(info.xruns, 0);
    EXPECT_EQ(info.slowCallbacks, 0);
    EXPECT_TRUE(info.sinceRecording);

    info = jack128();
    info.xruns = 7;
    info.slowCallbacks = 4;
    counter.update(info, true);
    EXPECT_EQ(info.xruns, 2);
    EXPECT_EQ(info.slowCallbacks, 1);

    info = jack128();
    info.xruns = 7;
    info.slowCallbacks = 4;
    counter.update(info, false);
    EXPECT_EQ(info.xruns, 7);
    EXPECT_FALSE(info.sinceRecording);
}

TEST(AudioStatusTest, Q03_AReopenedDeviceCountsFromZero)
{
    DropoutCounter counter;
    auto info = jack128();
    info.xruns = 5;
    info.slowCallbacks = 3;
    counter.update(info, true);

    info = jack128();
    info.xruns = 1;
    info.slowCallbacks = 2;
    counter.update(info, true);
    EXPECT_EQ(info.xruns, 1);
    EXPECT_EQ(info.slowCallbacks, 2);
}

TEST(AudioStatusTest, Q03_ADriverWithoutCountStaysWithoutCount)
{
    DropoutCounter counter;
    auto info = jack128();
    counter.update(info, true);
    counter.update(info, true);
    EXPECT_EQ(info.xruns, -1);
}

} // namespace
} // namespace snotes::ui

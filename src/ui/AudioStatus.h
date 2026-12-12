#pragma once

#include <cstdint>
#include <string>

namespace snotes::ui
{

/// What the status bar shows about the audio device (Q-01, Q-02).
struct AudioDeviceInfo
{
    bool open = false;
    std::string driver;
    std::string device;
    double sampleRate = 0.0;
    int bufferSize = 0;
    int inputLatencySamples = 0;  ///< as reported by the driver, 0 if unknown
    int outputLatencySamples = 0; ///< as reported by the driver, 0 if unknown
    int inputChannels = 0;        ///< active input channels
    int outputChannels = 0;       ///< active output channels
    int xruns = -1; ///< dropouts since the device opened, -1 if the driver does not count them (Q-03)
    std::int64_t slowCallbacks = 0; ///< callbacks longer than their buffer lasts (Q-03)
    bool sinceRecording = false;    ///< xruns and slowCallbacks count from the start of the recording
    double loadMean = -1.0;         ///< callback time / buffer time, recently; -1 if not measured yet
    double loadPeak = -1.0;         ///< the longest recent callback / buffer time; -1 if not measured yet
    bool stalled = false;           ///< the device gives no audio, a reopen is under way (Q-09)
    std::string replacedDevice; ///< "type: device" the open fallback stands in for, empty if none (F-AO-03)
    /// The chosen device that could not be opened at the last attempt, empty if it opened (F-AO-03).
    std::string failedType;
    std::string failedDevice;
    std::string failure; ///< the driver's error text for failedDevice
};

/// True if the driver's error says another program holds the device. ALSA hands a device to one program
/// only; JUCE then reads no channels from it and reports "no channels" instead of "busy".
[[nodiscard]] bool isDeviceBusy(const std::string& driverType, const std::string& error);

/// Input latency in ms: the driver's value, or one buffer if the driver reports none.
[[nodiscard]] double inputLatencyMs(const AudioDeviceInfo& info);
/// Output latency in ms: the driver's value, or one buffer if the driver reports none.
[[nodiscard]] double outputLatencyMs(const AudioDeviceInfo& info);
/// Time from the instrument at the input to the sound at the output in ms, as heard while recording an
/// overdub with software monitoring (Q-01). Measure it with a loopback cable (docs/Latenzmessung.md).
[[nodiscard]] double roundTripLatencyMs(const AudioDeviceInfo& info);
/// Why no device is open and what to do, for the dialog at the start (F-AO-03).
[[nodiscard]] std::string audioProblemText(const AudioDeviceInfo& info);
/// Status line, e.g. "JACK | system | 48000 Hz | Buffer 128 (2,7 ms) | Roundtrip 8,0 ms (Eingang 2,7 ms,
/// Ausgang 5,3 ms) | 4 Eingänge, 2 Ausgänge | XRuns: 0 | CPU 12 % (Spitze 30 %)", marked when the round trip
/// is above the 10 ms of Q-01, with a warning in front while the device hangs or a fallback replaces the
/// chosen device. Without an open device it names the chosen device and why it could not be opened, e.g.
/// another program holds it.
[[nodiscard]] std::string audioStatusText(const AudioDeviceInfo& info);

/// Counts the dropouts of a recording (Q-03): while a recording runs, the status bar shows the XRuns and slow
/// callbacks since it started instead of those since the device opened.
class DropoutCounter
{
public:
    /// GUI timer: info holds the counts since the device opened; they become those since the recording
    /// started while one runs.
    void update(AudioDeviceInfo& info, bool recording);

private:
    bool recording_ = false;
    int xrunsAtStart_ = 0;
    std::int64_t slowAtStart_ = 0;
};

} // namespace snotes::ui

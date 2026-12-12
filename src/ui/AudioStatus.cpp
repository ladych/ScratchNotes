#include "ui/AudioStatus.h"

#include "i18n/Translate.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace snotes::ui
{
namespace
{

constexpr double kMsPerSecond = 1000.0;
/// Upper limit of the round trip (Q-01); the target is 5 ms.
constexpr double kRoundTripLimitMs = 10.0;

/// One decimal with the decimal separator of the language.
std::string formatMs(double milliseconds)
{
    const long long tenths = std::llround(milliseconds * 10.0);
    return i18n::tr("%1 ms",
                    std::to_string(tenths / 10) + i18n::decimalSeparator() + std::to_string(tenths % 10));
}

double samplesToMs(int samples, const AudioDeviceInfo& info)
{
    return (samples > 0 ? samples : info.bufferSize) * kMsPerSecond / info.sampleRate;
}

/// " | XRuns: 3 | Slow callbacks: 1", the slow callbacks only if there are any.
std::string dropoutText(const AudioDeviceInfo& info)
{
    const char* xruns = i18n::marked(" | XRuns: %1");
    const char* slow = i18n::marked(" | Slow callbacks: %1");
    if (info.sinceRecording)
    {
        xruns = i18n::marked(" | XRuns since recording start: %1");
        slow = i18n::marked(" | Slow callbacks since recording start: %1");
    }
    std::string text;
    if (info.xruns >= 0)
        text = i18n::tr(xruns, std::to_string(info.xruns));
    if (info.slowCallbacks > 0)
        text += i18n::tr(slow, std::to_string(info.slowCallbacks));
    return text;
}

/// " | CPU 12 % (peak 30 %)" once the load is measured.
std::string loadText(const AudioDeviceInfo& info)
{
    if (info.loadMean < 0.0)
        return {};
    constexpr double kPercent = 100.0;
    return i18n::tr(" | CPU %1 % (peak %2 %)",
                    std::to_string(std::llround(info.loadMean * kPercent)),
                    std::to_string(std::llround(info.loadPeak * kPercent)));
}

std::string latencyText(const AudioDeviceInfo& info)
{
    const double roundTrip = roundTripLatencyMs(info);
    // Rounded first, so a value shown as "10,0 ms" is not marked as above 10 ms.
    const bool tooHigh = std::llround(roundTrip * 10.0) > std::llround(kRoundTripLimitMs * 10.0);
    return i18n::tr("Round trip %1%2 (input %3, output %4)",
                    formatMs(roundTrip),
                    tooHigh ? i18n::tr(" above 10 ms") : std::string{},
                    formatMs(inputLatencyMs(info)),
                    formatMs(outputLatencyMs(info)));
}

std::string channelText(const AudioDeviceInfo& info)
{
    const auto outputs = i18n::tr("%1 outputs", std::to_string(info.outputChannels));
    if (info.inputChannels <= 0)
        return i18n::tr("No input, recording not possible") + ", " + outputs;
    return i18n::tr("%1 inputs", std::to_string(info.inputChannels)) + ", " + outputs;
}

/// ALSA's device names carry a description after the first ';', e.g. "UR44C, USB Audio; Direct hardware
/// device without any conversions".
std::string shortName(const std::string& device)
{
    return device.substr(0, device.find(';'));
}

std::string failureText(const AudioDeviceInfo& info)
{
    const auto device = shortName(info.failedDevice);
    if (isDeviceBusy(info.failedType, info.failure))
        return i18n::tr("%1 is busy, another program (e.g. a DAW) is using it", device);
    // JUCE's text when the driver no longer lists the device, e.g. unplugged.
    if (info.failure.starts_with("No such device"))
        return i18n::tr("%1 is not connected", device);
    return i18n::tr("%1 could not be opened (%2)", device, info.failure);
}

} // namespace

bool isDeviceBusy(const std::string& driverType, const std::string& error)
{
    return error.find("busy") != std::string::npos ||
           (driverType.starts_with("ALSA") && error == "no channels");
}

double inputLatencyMs(const AudioDeviceInfo& info)
{
    return samplesToMs(info.inputLatencySamples, info);
}

double outputLatencyMs(const AudioDeviceInfo& info)
{
    return samplesToMs(info.outputLatencySamples, info);
}

double roundTripLatencyMs(const AudioDeviceInfo& info)
{
    return inputLatencyMs(info) + outputLatencyMs(info);
}

std::string audioProblemText(const AudioDeviceInfo& info)
{
    const auto reason =
        info.failedDevice.empty() ? i18n::tr("No audio device could be opened") : failureText(info);
    return reason + ".\n\n" +
           i18n::tr(
               "Choose another interface or driver (e.g. ALSA or JACK) in the audio settings, or close the "
               "other program. Until then Scratch Notes tries again every few seconds.");
}

std::string audioStatusText(const AudioDeviceInfo& info)
{
    std::string warning;
    if (info.stalled)
        warning = i18n::tr("Audio device not responding, retrying | ");
    if (!info.open || info.sampleRate <= 0.0)
    {
        if (!info.failedDevice.empty())
            // Without a fallback the chosen device is tried again every few seconds (audio::DeviceRecovery).
            return i18n::tr("No audio device open: %1. Trying again every few seconds", failureText(info));
        return warning + i18n::tr("No audio device open");
    }
    std::string replaced;
    if (!info.replacedDevice.empty())
        replaced = i18n::tr("Replacing %1 | ", info.replacedDevice);
    if (!info.failedDevice.empty())
        replaced = failureText(info) + " | ";
    const auto xruns = dropoutText(info) + loadText(info);
    const double bufferMs = info.bufferSize * kMsPerSecond / info.sampleRate;
    return warning + replaced + info.driver + " | " + info.device + " | " +
           i18n::tr("%1 Hz | Buffer %2 (%3) | ",
                    std::to_string(std::llround(info.sampleRate)),
                    std::to_string(info.bufferSize),
                    formatMs(bufferMs)) +
           latencyText(info) + " | " + channelText(info) + xruns;
}

void DropoutCounter::update(AudioDeviceInfo& info, bool recording)
{
    if (recording && !recording_)
    {
        xrunsAtStart_ = std::max(info.xruns, 0);
        slowAtStart_ = info.slowCallbacks;
    }
    recording_ = recording;
    if (!recording)
        return;
    // A reopened device counts from zero again.
    if (info.xruns < xrunsAtStart_)
        xrunsAtStart_ = 0;
    // A driver without a count stays at -1.
    if (info.slowCallbacks < slowAtStart_)
        slowAtStart_ = 0;
    if (info.xruns > 0)
        info.xruns -= xrunsAtStart_;
    info.slowCallbacks -= slowAtStart_;
    info.sinceRecording = true;
}

} // namespace snotes::ui

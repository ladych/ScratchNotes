#pragma once

#include "engine/AudioEngine.h"
#include "engine/CallbackLoad.h"

#include <juce_audio_devices/juce_audio_devices.h>

#include <atomic>
#include <chrono>
#include <cstdint>

namespace snotes::app
{

/// Humble object (E-03): forwards the driver callback to the engine::AudioEngine.
class AudioCallback final : public juce::AudioIODeviceCallback
{
public:
    explicit AudioCallback(engine::AudioEngine::Parts parts) : engine_(parts) {}

    void audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                          int numInputChannels,
                                          float* const* outputChannelData,
                                          int numOutputChannels,
                                          int numSamples,
                                          const juce::AudioIODeviceCallbackContext& /*context*/) override
    {
        const auto start = std::chrono::steady_clock::now();
        engine_.process(inputChannelData, numInputChannels, outputChannelData, numOutputChannels, numSamples);
        load_.add(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(),
                  numSamples);
        blocks_.fetch_add(1, std::memory_order_relaxed);
    }

    /// Callbacks so far; the GUI sees from it whether the driver still runs (Q-09).
    [[nodiscard]] std::uint64_t blockCount() const noexcept
    {
        return blocks_.load(std::memory_order_relaxed);
    }

    /// Starts of a device so far; a new start during a recording means the device was replaced (F-AO-04).
    [[nodiscard]] std::uint64_t deviceStarts() const noexcept
    {
        return starts_.load(std::memory_order_relaxed);
    }

    /// How long the callbacks take compared to their buffers (Q-03).
    [[nodiscard]] const engine::CallbackLoad& load() const noexcept { return load_; }

    void audioDeviceAboutToStart(juce::AudioIODevice* device) override
    {
        engine_.prepare(device->getCurrentSampleRate());
        load_.prepare(device->getCurrentSampleRate());
        starts_.fetch_add(1, std::memory_order_relaxed);
    }

    void audioDeviceStopped() override {}

private:
    engine::AudioEngine engine_;
    engine::CallbackLoad load_;
    std::atomic<std::uint64_t> blocks_{0};
    std::atomic<std::uint64_t> starts_{0};
};

} // namespace snotes::app

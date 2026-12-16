#pragma once

#include <atomic>
#include <cstdint>

namespace snotes::engine
{

/// How much of the time a buffer lasts the audio callback needs (Q-03). The audio thread adds the duration
/// of every callback; a callback that takes longer than its buffer lasts is late and very likely an audible
/// dropout, also with drivers that count no XRuns. Load averages and peaks are published every
/// kWindowSeconds of audio, so the GUI reads them lock-free without resetting anything.
class CallbackLoad
{
public:
    static constexpr double kWindowSeconds = 0.5;

    /// Before the first callback of a device: starts counting from zero.
    void prepare(double sampleRate) noexcept;
    /// Audio thread: one callback of numSamples took elapsedSeconds.
    void add(double elapsedSeconds, int numSamples) noexcept;

    /// Callbacks since prepare() that took longer than their buffer lasts.
    [[nodiscard]] std::int64_t lateCallbacks() const noexcept { return late_.load(); }
    /// Callback time divided by buffer time over the last window, -1 before the first window ended.
    [[nodiscard]] double meanLoad() const noexcept { return mean_.load(); }
    /// The longest callback of the last window divided by its buffer time, -1 before the first window ended.
    [[nodiscard]] double peakLoad() const noexcept { return peak_.load(); }

private:
    std::atomic<double> sampleRate_{0.0};
    std::atomic<std::int64_t> late_{0};
    std::atomic<double> mean_{-1.0};
    std::atomic<double> peak_{-1.0};
    // Audio thread only.
    double windowBusy_ = 0.0;
    double windowBudget_ = 0.0;
    double windowPeak_ = 0.0;
};

} // namespace snotes::engine

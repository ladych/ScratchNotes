// Offline soak test for Q-03 (docs/Dauertest.md): a simulated overdub through the real audio engine, ring
// buffers and writer, without an audio device. Four voices with two channels each are recorded and heard
// while four earlier voices play and the click runs, at buffer 128 and 48 kHz. Checks that no sample is
// lost and that every callback stays within the time its buffer lasts.
//
//   snotes_dauertest [--minutes 30] [--speed 1] [--dir <folder for the WAV files>]
//
// --speed 1 paces the callbacks like a device, 2 twice as fast, 0 as fast as possible. Without --dir the
// files are only counted, not written.

#include "engine/AudioEngine.h"
#include "engine/CallbackLoad.h"
#include "io/StdFileSystem.h"
#include "io/TakeFileWriter.h"
#include "io/WavWriter.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <memory>
#include <numbers>
#include <span>
#include <string>
#include <thread>
#include <vector>

namespace
{

using namespace snotes;
using Clock = std::chrono::steady_clock;

constexpr double kSampleRate = 48000.0;
constexpr int kBuffer = 128;
constexpr int kVoices = 4;
constexpr int kChannels = 2 * kVoices;
constexpr auto kWriterInterval = std::chrono::milliseconds(10); // as app::WriterThread

struct Options
{
    double minutes = 30.0;
    double speed = 1.0;
    std::filesystem::path dir;
};

Options parse(int argc, char** argv)
{
    Options options;
    const std::vector<std::string> args(argv + 1, argv + argc);
    for (std::size_t index = 0; index + 1 < args.size(); index += 2)
    {
        if (args[index] == "--minutes")
            options.minutes = std::stod(args[index + 1]);
        else if (args[index] == "--speed")
            options.speed = std::stod(args[index + 1]);
        else if (args[index] == "--dir")
            options.dir = args[index + 1];
    }
    return options;
}

/// Counts the bytes instead of writing them.
class CountingFile final : public io::IBinaryFile
{
public:
    explicit CountingFile(std::uint64_t& bytes) : bytes_(bytes) {}
    bool append(std::span<const std::byte> bytes) override
    {
        bytes_ += bytes.size();
        return true;
    }
    bool overwrite(std::uint64_t /*offset*/, std::span<const std::byte> /*bytes*/) override { return true; }
    bool flush() override { return true; }

private:
    std::uint64_t& bytes_;
};

/// Earlier takes that play during the overdub: a quiet chord as long as the test.
std::shared_ptr<const engine::TakeAudio> earlierTake(std::int64_t samples)
{
    std::vector<float> audio(static_cast<std::size_t>(samples));
    for (std::size_t sample = 0; sample < audio.size(); ++sample)
        audio[sample] = 0.1F * static_cast<float>(std::sin(2.0 * std::numbers::pi * 110.0 *
                                                           static_cast<double>(sample) / kSampleRate));
    return std::make_shared<const engine::TakeAudio>(std::move(audio));
}

std::unique_ptr<engine::ProjectSnapshot> overdub(std::int64_t samples)
{
    auto snapshot = std::make_unique<engine::ProjectSnapshot>();
    snapshot->sampleRate = kSampleRate;
    snapshot->clickBpm = 120.0;
    const auto take = earlierTake(samples);
    for (int voice = 0; voice < kVoices; ++voice)
    {
        engine::VoiceSnapshot played;
        played.di.audio = take;
        played.processed.audio = take;
        snapshot->voices.push_back(played);
        engine::VoiceSnapshot recorded;
        recorded.di.monitoredInput = 2 * voice;
        recorded.processed.monitoredInput = (2 * voice) + 1;
        snapshot->voices.push_back(recorded);
    }
    return snapshot;
}

struct Statistics
{
    std::int64_t callbacks = 0;
    std::int64_t late = 0;
    double longestSeconds = 0.0;
    double busySeconds = 0.0;
    std::vector<double> loads; // per callback, for the percentiles
};

double percentile(std::vector<double> values, double fraction)
{
    if (values.empty())
        return 0.0;
    const auto index = static_cast<std::size_t>(fraction * static_cast<double>(values.size() - 1));
    std::nth_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(index), values.end());
    return values[index];
}

} // namespace

int main(int argc, char** argv)
{
    const auto options = parse(argc, argv);
    const auto blocks = static_cast<std::int64_t>(options.minutes * 60.0 * kSampleRate / kBuffer);
    const std::int64_t samples = blocks * kBuffer;
    const double budgetSeconds = kBuffer / kSampleRate;
    std::cout << "Dauertest: " << options.minutes << " min, " << kVoices << " Stimmen à 2 Kanäle, Puffer "
              << kBuffer << ", " << kSampleRate << " Hz, Tempo x" << options.speed << '\n';

    engine::SnapshotExchange<engine::ProjectSnapshot> snapshots;
    snapshots.publish(overdub(samples));
    engine::Transport transport;
    engine::InputMeter meter;
    engine::Recorder recorder;
    engine::TestToneSource tone{440.0, 0.2F};
    engine::LatencyProbe probe;
    engine::AudioEngine audio{{.snapshots = snapshots,
                               .transport = transport,
                               .meter = meter,
                               .recorder = recorder,
                               .tone = tone,
                               .probe = probe}};
    audio.prepare(kSampleRate);

    std::vector<int> inputs(kChannels);
    for (int channel = 0; channel < kChannels; ++channel)
        inputs[static_cast<std::size_t>(channel)] = channel;
    engine::RecordingSession session{inputs};
    std::vector<std::uint64_t> counted(kChannels, 0);
    std::vector<std::unique_ptr<io::WavWriter>> writers;
    io::StdFileSystem fileSystem;
    if (!options.dir.empty())
        fileSystem.createDirectories(options.dir);
    for (int channel = 0; channel < kChannels; ++channel)
    {
        auto file = options.dir.empty()
                        ? std::make_unique<CountingFile>(counted[static_cast<std::size_t>(channel)])
                        : fileSystem.createBinaryFile(options.dir /
                                                      ("Kanal " + std::to_string(channel + 1) + ".wav"));
        if (file == nullptr)
        {
            std::cerr << "Datei in " << options.dir << " lässt sich nicht anlegen\n";
            return 2;
        }
        writers.push_back(std::make_unique<io::WavWriter>(std::move(file), kSampleRate));
    }
    io::TakeFileWriter writer{session, std::move(writers)};

    std::atomic<bool> recording{true};
    std::thread writerThread{[&]
                             {
                                 while (recording.load())
                                 {
                                     writer.pump();
                                     std::this_thread::sleep_for(kWriterInterval);
                                 }
                             }};

    // The audio thread: input like a guitar signal on every channel, the callback timed as in
    // app::AudioCallback.
    Statistics statistics;
    statistics.loads.reserve(static_cast<std::size_t>(blocks));
    engine::CallbackLoad load;
    load.prepare(kSampleRate);
    std::thread audioThread{
        [&]
        {
            std::vector<std::vector<float>> in(kChannels, std::vector<float>(kBuffer));
            std::vector<std::vector<float>> out(2, std::vector<float>(kBuffer));
            std::vector<const float*> inPointers;
            std::vector<float*> outPointers;
            for (auto& channel : in)
                inPointers.push_back(channel.data());
            for (auto& channel : out)
                outPointers.push_back(channel.data());
            recorder.start(session);
            transport.play();
            auto deadline = Clock::now();
            const auto period = std::chrono::duration_cast<Clock::duration>(
                std::chrono::duration<double>(options.speed > 0.0 ? budgetSeconds / options.speed : 0.0));
            for (std::int64_t block = 0; block < blocks; ++block)
            {
                for (std::size_t channel = 0; channel < in.size(); ++channel)
                    for (int sample = 0; sample < kBuffer; ++sample)
                        in[channel][static_cast<std::size_t>(sample)] =
                            0.3F * static_cast<float>(std::sin(
                                       2.0 * std::numbers::pi * (82.4 * static_cast<double>(channel + 1)) *
                                       static_cast<double>((block * kBuffer) + sample) / kSampleRate));
                const auto start = Clock::now();
                audio.process(inPointers.data(), kChannels, outPointers.data(), 2, kBuffer);
                const double elapsed = std::chrono::duration<double>(Clock::now() - start).count();
                load.add(elapsed, kBuffer);
                ++statistics.callbacks;
                statistics.busySeconds += elapsed;
                statistics.longestSeconds = std::max(statistics.longestSeconds, elapsed);
                statistics.loads.push_back(elapsed / budgetSeconds);
                if (elapsed > budgetSeconds)
                    ++statistics.late;
                if (options.speed > 0.0)
                {
                    deadline += period;
                    std::this_thread::sleep_until(deadline);
                }
            }
            recorder.stop();
        }};
    audioThread.join();
    recording.store(false);
    writerThread.join();
    const bool written = writer.finish();

    const auto recorded = session.recordedSamples();
    const auto dropped = session.droppedSamples();
    bool filesComplete = true;
    if (options.dir.empty())
        for (const auto bytes : counted)
            filesComplete = filesComplete &&
                            bytes == io::WavWriter::kHeaderSize + (static_cast<std::uint64_t>(recorded) * 4U);

    std::printf("Callbacks: %lld, zu langsam (> %.2f ms): %lld\n",
                static_cast<long long>(statistics.callbacks),
                budgetSeconds * 1000.0,
                static_cast<long long>(statistics.late));
    std::printf("CPU-Last: Mittel %.1f %%, 99,9 %% %.1f %%, Spitze %.1f %% (längster Callback %.3f ms)\n",
                100.0 * statistics.busySeconds / (budgetSeconds * static_cast<double>(statistics.callbacks)),
                100.0 * percentile(statistics.loads, 0.999),
                100.0 * statistics.longestSeconds / budgetSeconds,
                statistics.longestSeconds * 1000.0);
    std::printf("Aufgenommen: %lld von %lld Samples je Kanal, verloren: %lld, Dateien %s\n",
                static_cast<long long>(recorded),
                static_cast<long long>(samples),
                static_cast<long long>(dropped),
                written && filesComplete ? "vollständig" : "UNVOLLSTÄNDIG");

    const bool passed =
        recorded == samples && dropped == 0 && written && filesComplete && statistics.late == 0;
    std::cout << (passed ? "BESTANDEN" : "NICHT BESTANDEN") << '\n';
    return passed ? 0 : 1;
}

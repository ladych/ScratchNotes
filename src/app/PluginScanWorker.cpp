#include "app/PluginScanWorker.h"

#include <chrono>
#include <condition_variable>
#include <utility>

namespace snotes::app
{
namespace
{

constexpr int kWaitMs = 50;

juce::MemoryBlock request(const juce::String& formatName, const juce::String& fileOrIdentifier)
{
    juce::MemoryBlock block;
    juce::MemoryOutputStream stream{block, true};
    stream.writeString(formatName);
    stream.writeString(fileOrIdentifier);
    stream.flush();
    return block;
}

/// The program's side of the helper process.
class ScanCoordinator final : private juce::ChildProcessCoordinator
{
public:
    enum class State : std::uint8_t
    {
        timeout,
        gotResult,
        connectionLost
    };

    struct Response
    {
        State state = State::timeout;
        std::unique_ptr<juce::XmlElement> xml;
    };

    ScanCoordinator()
    {
        started_ = launchWorkerProcess(
            juce::File::getSpecialLocation(juce::File::currentExecutableFile), kPluginScanWorkerId, 0, 0);
    }

    ~ScanCoordinator() override { killWorkerProcess(); }

    ScanCoordinator(const ScanCoordinator&) = delete;
    ScanCoordinator& operator=(const ScanCoordinator&) = delete;
    ScanCoordinator(ScanCoordinator&&) = delete;
    ScanCoordinator& operator=(ScanCoordinator&&) = delete;

    bool send(const juce::MemoryBlock& message) { return started_ && sendMessageToWorker(message); }

    Response response()
    {
        std::unique_lock<std::mutex> lock{mutex_};
        if (!condition_.wait_for(
                lock, std::chrono::milliseconds{kWaitMs}, [this] { return gotResult_ || connectionLost_; }))
            return {};
        const auto state = connectionLost_ ? State::connectionLost : State::gotResult;
        gotResult_ = false;
        connectionLost_ = false;
        return {state, std::move(xml_)};
    }

private:
    void handleMessageFromWorker(const juce::MemoryBlock& message) override
    {
        const std::lock_guard<std::mutex> lock{mutex_};
        xml_ = juce::parseXML(message.toString());
        gotResult_ = true;
        condition_.notify_one();
    }

    void handleConnectionLost() override
    {
        const std::lock_guard<std::mutex> lock{mutex_};
        connectionLost_ = true;
        condition_.notify_one();
    }

    bool started_ = false;
    std::mutex mutex_;
    std::condition_variable condition_;
    std::unique_ptr<juce::XmlElement> xml_;
    bool gotResult_ = false;
    bool connectionLost_ = false;
};

class OutOfProcessScanner final : public juce::KnownPluginList::CustomScanner
{
public:
    bool findPluginTypesFor(juce::AudioPluginFormat& format,
                            juce::OwnedArray<juce::PluginDescription>& result,
                            const juce::String& fileOrIdentifier) override
    {
        if (scan(format.getName(), fileOrIdentifier, result))
            return true;
        // The helper crashed on this plugin, or could not start: a new one checks the next plugin, and this
        // one is listed as failed.
        coordinator_.reset();
        return false;
    }

    void scanFinished() override { coordinator_.reset(); }

private:
    bool scan(const juce::String& formatName,
              const juce::String& fileOrIdentifier,
              juce::OwnedArray<juce::PluginDescription>& result)
    {
        if (coordinator_ == nullptr)
            coordinator_ = std::make_unique<ScanCoordinator>();
        if (!coordinator_->send(request(formatName, fileOrIdentifier)))
            return false;
        for (;;)
        {
            if (shouldExit())
                return true;
            auto response = coordinator_->response();
            if (response.state == ScanCoordinator::State::timeout)
                continue;
            if (response.xml != nullptr)
                for (const auto* item : response.xml->getChildIterator())
                {
                    auto description = std::make_unique<juce::PluginDescription>();
                    if (description->loadFromXml(*item))
                        result.add(std::move(description));
                }
            return response.state == ScanCoordinator::State::gotResult;
        }
    }

    std::unique_ptr<ScanCoordinator> coordinator_;
};

} // namespace

PluginScanWorker::PluginScanWorker()
{
    // The format manager owns the formats it is given.
    formats_.addFormat(new juce::VST3PluginFormat()); // NOLINT(cppcoreguidelines-owning-memory)
}

PluginScanWorker::~PluginScanWorker()
{
    cancelPendingUpdate();
}

bool PluginScanWorker::start(const juce::String& commandLine)
{
    return initialiseFromCommandLine(commandLine, kPluginScanWorkerId);
}

void PluginScanWorker::handleMessageFromCoordinator(const juce::MemoryBlock& message)
{
    if (message.isEmpty())
        return;
    const std::lock_guard<std::mutex> lock{mutex_};
    // Most formats load plugins on the message thread; this callback runs on the connection's thread.
    pending_.push(message);
    triggerAsyncUpdate();
}

void PluginScanWorker::handleConnectionLost()
{
    juce::JUCEApplicationBase::quit();
}

void PluginScanWorker::handleAsyncUpdate()
{
    for (;;)
    {
        juce::MemoryBlock message;
        {
            const std::lock_guard<std::mutex> lock{mutex_};
            if (pending_.empty())
                return;
            message = std::move(pending_.front());
            pending_.pop();
        }
        sendResults(scan(message));
    }
}

juce::OwnedArray<juce::PluginDescription> PluginScanWorker::scan(const juce::MemoryBlock& message)
{
    juce::MemoryInputStream stream{message, false};
    const auto formatName = stream.readString();
    const auto identifier = stream.readString();
    juce::OwnedArray<juce::PluginDescription> results;
    for (auto* format : formats_.getFormats())
        if (format->getName() == formatName)
            format->findAllTypesForFile(results, identifier);
    return results;
}

void PluginScanWorker::sendResults(const juce::OwnedArray<juce::PluginDescription>& results)
{
    juce::XmlElement xml{"LIST"};
    for (const auto* description : results)
        xml.addChildElement(description->createXml().release());
    const auto text = xml.toString();
    sendMessageToCoordinator({text.toRawUTF8(), text.getNumBytesAsUTF8()});
}

std::unique_ptr<juce::KnownPluginList::CustomScanner> makeOutOfProcessScanner()
{
    return std::make_unique<OutOfProcessScanner>();
}

} // namespace snotes::app

#pragma once

#include "engine/FakeEffect.h"
#include "ui/IPluginHost.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace snotes::ui
{

/// A plugin whose state is a string the test sets, and which reports changes when told to.
class FakePlugin final : public PluginInstance
{
public:
    explicit FakePlugin(int latency) : effect_(1.0F, 1.0F, latency) {}

    void prepare(double sampleRate, int maxBlockSize) override { effect_.prepare(sampleRate, maxBlockSize); }
    void process(float* left, float* right, int numSamples) noexcept override
    {
        effect_.process(left, right, numSamples);
    }
    [[nodiscard]] int latencySamples() const noexcept override { return effect_.latencySamples(); }

    [[nodiscard]] std::string state() const override { return currentState; }
    void setState(const std::string& state) override
    {
        currentState = state;
        restored.push_back(state);
        changed = true; // like a plugin telling about the restored parameters
    }
    [[nodiscard]] bool takeChanged() noexcept override
    {
        const bool was = changed;
        changed = false;
        return was;
    }

    std::string currentState;
    std::vector<std::string> restored;
    bool changed = false;

private:
    engine::FakeEffect effect_;
};

/// Knows the plugins the test adds; creates the installed ones.
class FakePluginHost final : public IPluginHost
{
public:
    void install(const std::string& id, int latency = 0) { latencies_[id] = latency; }
    void uninstall(const std::string& id) { latencies_.erase(id); }

    [[nodiscard]] std::vector<PluginDescription> plugins() const override
    {
        std::vector<PluginDescription> found;
        for (const auto& [id, latency] : latencies_)
            found.push_back({.id = id, .name = id, .manufacturer = "Test", .format = "VST3"});
        return found;
    }

    [[nodiscard]] std::shared_ptr<PluginInstance>
    create(const std::string& pluginId, double sampleRate, int maxBlockSize) override
    {
        created.push_back(pluginId);
        const auto found = latencies_.find(pluginId);
        if (found == latencies_.end())
            return nullptr;
        auto plugin = std::make_shared<FakePlugin>(found->second);
        plugin->prepare(sampleRate, maxBlockSize);
        lastRate = sampleRate;
        lastBlockSize = maxBlockSize;
        instances.push_back(plugin);
        return plugin;
    }

    std::vector<std::string> created;
    std::vector<std::shared_ptr<FakePlugin>> instances;
    double lastRate = 0.0;
    int lastBlockSize = 0;

private:
    std::map<std::string, int> latencies_;
};

} // namespace snotes::ui

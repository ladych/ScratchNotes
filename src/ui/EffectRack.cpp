#include "ui/EffectRack.h"

#include <set>
#include <utility>

namespace snotes::ui
{

EffectRack::EffectRack(juce::ValueTree project,
                       juce::UndoManager& undoManager,
                       IPluginHost& host,
                       model::IIdGenerator& ids,
                       SampleRateSource sampleRate)
    : project_(std::move(project)), undoManager_(undoManager), host_(host), ids_(ids),
      sampleRate_(std::move(sampleRate)), listener_(project_, [this] { prune(); })
{
}

std::shared_ptr<engine::EffectChain> EffectRack::chain(const model::Voice& voice)
{
    std::vector<std::shared_ptr<engine::AudioEffect>> effects;
    for (int index = 0; index < voice.numEffects(); ++index)
    {
        const auto effect = voice.effect(index);
        if (effect.isBypassed())
            continue;
        if (auto loaded = load(effect))
            effects.push_back(std::move(loaded));
    }
    if (effects.empty())
        return nullptr;
    return std::make_shared<engine::EffectChain>(std::move(effects));
}

std::vector<EffectRow> EffectRack::rows(const std::string& voiceId)
{
    std::vector<EffectRow> rows;
    const auto found = voice(voiceId);
    if (!found)
        return rows;
    for (int index = 0; index < found->numEffects(); ++index)
    {
        const auto effect = found->effect(index);
        rows.push_back({.id = effect.id(),
                        .name = effect.name(),
                        .bypassed = effect.isBypassed(),
                        .missing = load(effect) == nullptr});
    }
    return rows;
}

double EffectRack::latencyMs(const std::string& voiceId)
{
    const auto found = voice(voiceId);
    if (!found)
        return 0.0;
    const auto effects = chain(*found);
    if (!effects)
        return 0.0;
    constexpr double kMsPerSecond = 1000.0;
    return effects->latencySamples() * kMsPerSecond / sampleRate();
}

bool EffectRack::add(const std::string& voiceId, const PluginDescription& plugin)
{
    auto found = voice(voiceId);
    if (!found)
        return false;
    auto instance = create(plugin.id, {});
    if (!instance)
        return false;
    const auto id = ids_.next();
    // Known before the effect enters the project, so the snapshot built for it finds the plugin; kept while
    // the voice first gets its list of effects, before the effect is in it.
    entries_[id] = std::move(instance);
    adding_ = id;
    undoManager_.beginNewTransaction();
    found->addEffect({.id = id, .pluginId = plugin.id, .name = plugin.name});
    adding_.clear();
    return true;
}

void EffectRack::remove(const std::string& voiceId, int index)
{
    auto found = voice(voiceId);
    if (!found || index < 0 || index >= found->numEffects())
        return;
    auto effect = found->effect(index);
    if (const auto entry = entries_.find(effect.id()); entry != entries_.end() && entry->second)
        store(effect, *entry->second);
    undoManager_.beginNewTransaction();
    found->removeEffect(index);
}

void EffectRack::move(const std::string& voiceId, int from, int to)
{
    if (auto found = voice(voiceId))
    {
        undoManager_.beginNewTransaction();
        found->moveEffect(from, to);
    }
}

void EffectRack::setBypassed(const std::string& voiceId, int index, bool bypassed)
{
    auto found = voice(voiceId);
    if (!found || index < 0 || index >= found->numEffects())
        return;
    undoManager_.beginNewTransaction();
    found->effect(index).setBypassed(bypassed);
}

std::shared_ptr<PluginInstance> EffectRack::instance(const std::string& effectId)
{
    const auto effect = findEffect(effectId);
    if (!effect)
        return nullptr;
    return load(*effect);
}

void EffectRack::poll()
{
    forEachLoaded(
        [this](model::Effect& effect, PluginInstance& instance)
        {
            if (instance.takeChanged())
                store(effect, instance);
        });
}

void EffectRack::storeStates()
{
    forEachLoaded([this](model::Effect& effect, PluginInstance& instance) { store(effect, instance); });
}

void EffectRack::retryMissing()
{
    std::erase_if(entries_, [](const auto& entry) { return entry.second == nullptr; });
}

model::Project EffectRack::project() const
{
    return {project_, &undoManager_};
}

std::optional<model::Voice> EffectRack::voice(const std::string& voiceId) const
{
    return project().findVoice(voiceId);
}

std::optional<model::Effect> EffectRack::findEffect(const std::string& effectId) const
{
    const auto whole = project();
    for (int index = 0; index < whole.numVoices(); ++index)
        if (auto effect = whole.voice(index).findEffect(effectId))
            return effect;
    return std::nullopt;
}

double EffectRack::sampleRate() const
{
    const double rate = sampleRate_();
    return rate > 0.0 ? rate : kFallbackSampleRate;
}

std::shared_ptr<PluginInstance> EffectRack::load(const model::Effect& effect)
{
    const auto id = effect.id();
    if (const auto entry = entries_.find(id); entry != entries_.end())
        return entry->second;
    auto instance = create(effect.pluginId(), effect.state());
    entries_[id] = instance;
    return instance;
}

std::shared_ptr<PluginInstance> EffectRack::create(const std::string& pluginId, const std::string& state)
{
    auto instance = host_.create(pluginId, sampleRate(), engine::EffectChain::kMaxBlockSize);
    if (!instance)
        return nullptr;
    if (!state.empty())
        instance->setState(state);
    // Restoring the state is no change by the user.
    static_cast<void>(instance->takeChanged());
    return instance;
}

void EffectRack::store(model::Effect& effect, const PluginInstance& instance)
{
    const auto state = instance.state();
    if (state != effect.state())
        effect.setState(state);
}

void EffectRack::forEachLoaded(const std::function<void(model::Effect&, PluginInstance&)>& action)
{
    const auto whole = project();
    for (int voiceIndex = 0; voiceIndex < whole.numVoices(); ++voiceIndex)
    {
        const auto voice = whole.voice(voiceIndex);
        for (int index = 0; index < voice.numEffects(); ++index)
        {
            auto effect = voice.effect(index);
            if (const auto entry = entries_.find(effect.id()); entry != entries_.end() && entry->second)
                action(effect, *entry->second);
        }
    }
}

void EffectRack::prune()
{
    std::set<std::string> present;
    present.insert(adding_);
    const auto whole = project();
    for (int voiceIndex = 0; voiceIndex < whole.numVoices(); ++voiceIndex)
    {
        const auto voice = whole.voice(voiceIndex);
        for (int index = 0; index < voice.numEffects(); ++index)
            present.insert(voice.effect(index).id());
    }
    std::erase_if(entries_, [&present](const auto& entry) { return !present.contains(entry.first); });
}

} // namespace snotes::ui

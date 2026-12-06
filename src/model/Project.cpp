#include "model/Project.h"

#include "model/ModelIds.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace snotes::model
{
namespace
{

constexpr double kMaxGain = 4.0;

juce::String toJuce(const std::string& utf8)
{
    return juce::String::fromUTF8(utf8.c_str());
}

double clampGain(double gain)
{
    return std::clamp(gain, 0.0, kMaxGain);
}

rhythm::NoteEdit noteEditOf(const juce::ValueTree& child)
{
    return {.seconds = child[ids::seconds],
            .pitch = child.getProperty(ids::pitch, rhythm::NoteEdit::kNone),
            .deleted = child[ids::deleted],
            .toPitch = child.getProperty(ids::toPitch, rhythm::NoteEdit::kNone),
            .string = child.getProperty(ids::string, rhythm::NoteEdit::kNone),
            .durationTicks = static_cast<juce::int64>(child[ids::durationTicks])};
}

const juce::Identifier& chainType(Signal signal)
{
    return signal == Signal::di ? ids::effects : ids::effectsWet;
}

} // namespace

Take::Take(juce::ValueTree tree, juce::UndoManager* undoManager) : TreeNode(std::move(tree), undoManager) {}

TakeData Take::data() const
{
    return {.id = id(),
            .diFile = diFile(),
            .wetFile = wetFile(),
            .startSample = startSample(),
            .latencyOffsetSamples = latencyOffsetSamples(),
            .recordedAt = recordedAt()};
}

std::string Take::id() const
{
    return getString(ids::id);
}

std::string Take::diFile() const
{
    return getString(ids::diFile);
}

std::string Take::wetFile() const
{
    return getString(ids::wetFile);
}

std::int64_t Take::startSample() const
{
    return getInt64(ids::startSample, 0);
}

std::int64_t Take::latencyOffsetSamples() const
{
    return getInt64(ids::latencyOffsetSamples, 0);
}

std::string Take::recordedAt() const
{
    return getString(ids::recordedAt);
}

bool Take::isAudioMissing() const
{
    return static_cast<bool>(tree().getProperty(ids::audioMissing, false));
}

std::string Take::notesFile() const
{
    return getString(ids::notesFile);
}

int Take::noteCount() const
{
    return getInt(ids::noteCount, 0);
}

bool Take::hasNotes() const
{
    return tree().hasProperty(ids::notesFile);
}

void Take::setNotes(const std::string& file, int count)
{
    mutableTree().setProperty(ids::notesFile, juce::String::fromUTF8(file.c_str()), nullptr);
    mutableTree().setProperty(ids::noteCount, count, nullptr);
}

std::string Take::onsetsFile() const
{
    return getString(ids::onsetsFile);
}

std::string Take::eventsFile() const
{
    return getString(ids::eventsFile);
}

int Take::eventCount() const
{
    return getInt(ids::eventCount, 0);
}

void Take::setOnsets(const std::string& file)
{
    mutableTree().setProperty(ids::onsetsFile, juce::String::fromUTF8(file.c_str()), nullptr);
}

void Take::setEvents(const std::string& file, int count)
{
    mutableTree().setProperty(ids::eventsFile, juce::String::fromUTF8(file.c_str()), nullptr);
    mutableTree().setProperty(ids::eventCount, count, nullptr);
}

void Take::clearEvents()
{
    mutableTree().removeProperty(ids::eventsFile, nullptr);
    mutableTree().removeProperty(ids::eventCount, nullptr);
}

void Take::clearNotes()
{
    mutableTree().removeProperty(ids::notesFile, nullptr);
    mutableTree().removeProperty(ids::noteCount, nullptr);
    mutableTree().removeProperty(ids::onsetsFile, nullptr);
    clearEvents();
}

std::vector<rhythm::NoteEdit> Take::noteEdits() const
{
    std::vector<rhythm::NoteEdit> edits;
    for (const auto& child : tree())
        if (child.hasType(ids::noteEdit))
            edits.push_back(noteEditOf(child));
    return edits;
}

void Take::setNoteEdit(const rhythm::NoteEdit& edit)
{
    juce::ValueTree changed{ids::noteEdit};
    changed.setProperty(ids::seconds, edit.seconds, nullptr);
    changed.setProperty(ids::pitch, edit.pitch, nullptr);
    changed.setProperty(ids::deleted, edit.deleted, nullptr);
    changed.setProperty(ids::toPitch, edit.toPitch, nullptr);
    changed.setProperty(ids::string, edit.string, nullptr);
    changed.setProperty(ids::durationTicks, static_cast<juce::int64>(edit.durationTicks), nullptr);
    for (auto child : tree())
        if (child.hasType(ids::noteEdit) && noteEditOf(child).sameNote(edit))
        {
            child.copyPropertiesFrom(changed, undoManager());
            return;
        }
    mutableTree().appendChild(changed, undoManager());
}

void Take::setStartSample(std::int64_t startSample)
{
    set(ids::startSample, static_cast<juce::int64>(startSample));
}

void Take::setLatencyOffsetSamples(std::int64_t latencyOffsetSamples)
{
    set(ids::latencyOffsetSamples, static_cast<juce::int64>(latencyOffsetSamples));
}

Voice::Voice(juce::ValueTree tree, juce::UndoManager* undoManager) : TreeNode(std::move(tree), undoManager) {}

std::string Voice::id() const
{
    return getString(ids::id);
}

std::string Voice::name() const
{
    return getString(ids::name);
}

std::string Voice::profileId() const
{
    return getString(ids::profileId);
}

int Voice::inputDi() const
{
    return getInt(ids::inputDi, kNoInput);
}

int Voice::inputWet() const
{
    return getInt(ids::inputWet, kNoInput);
}

double Voice::gain() const
{
    return getDouble(ids::gain, 1.0);
}

bool Voice::isMuted() const
{
    return getInt(ids::mute, 0) != 0;
}

bool Voice::isSolo() const
{
    return getInt(ids::solo, 0) != 0;
}

engine::MonitorSource Voice::monitor() const
{
    // Older projects stored 1 for "monitored", which meant the processed input.
    switch (getInt(ids::monitor, 0))
    {
    case 1:
        return engine::MonitorSource::processed;
    case 2:
        return engine::MonitorSource::di;
    default:
        return engine::MonitorSource::off;
    }
}

void Voice::setName(const std::string& name)
{
    setString(ids::name, name);
}

void Voice::setProfileId(const std::string& profileId)
{
    setString(ids::profileId, profileId);
}

void Voice::setInputDi(int input)
{
    set(ids::inputDi, input);
}

void Voice::setInputWet(int input)
{
    set(ids::inputWet, input);
}

void Voice::setGain(double gain)
{
    set(ids::gain, clampGain(gain));
}

void Voice::setMuted(bool muted)
{
    set(ids::mute, muted ? 1 : 0);
}

void Voice::setSolo(bool solo)
{
    set(ids::solo, solo ? 1 : 0);
}

void Voice::setMonitor(engine::MonitorSource source)
{
    set(ids::monitor, static_cast<int>(source));
}

int Voice::numTakes() const
{
    return tree().getChildWithName(ids::takes).getNumChildren();
}

Take Voice::take(int index) const
{
    return {tree().getChildWithName(ids::takes).getChild(index), undoManager()};
}

std::optional<Take> Voice::findTake(const std::string& id) const
{
    auto found = tree().getChildWithName(ids::takes).getChildWithProperty(ids::id, toJuce(id));
    if (!found.isValid())
        return std::nullopt;
    return Take{found, undoManager()};
}

std::optional<Take> Voice::activeTake() const
{
    return findTake(getString(ids::activeTakeId));
}

int Voice::activeTakeIndex() const
{
    const auto takes = tree().getChildWithName(ids::takes);
    return takes.indexOf(takes.getChildWithProperty(ids::id, tree()[ids::activeTakeId]));
}

int Voice::takeIndex(const std::string& id) const
{
    const auto takes = tree().getChildWithName(ids::takes);
    return takes.indexOf(takes.getChildWithProperty(ids::id, toJuce(id)));
}

Take Voice::addTake(const TakeData& data)
{
    juce::ValueTree take{ids::take};
    take.setProperty(ids::id, toJuce(data.id), nullptr);
    take.setProperty(ids::diFile, toJuce(data.diFile), nullptr);
    if (!data.wetFile.empty())
        take.setProperty(ids::wetFile, toJuce(data.wetFile), nullptr);
    take.setProperty(ids::startSample, static_cast<juce::int64>(data.startSample), nullptr);
    take.setProperty(ids::latencyOffsetSamples, static_cast<juce::int64>(data.latencyOffsetSamples), nullptr);
    take.setProperty(ids::recordedAt, toJuce(data.recordedAt), nullptr);
    mutableTree().getOrCreateChildWithName(ids::takes, undoManager()).appendChild(take, undoManager());
    setString(ids::activeTakeId, data.id);
    return {take, undoManager()};
}

void Voice::removeTake(int index)
{
    auto takes = mutableTree().getChildWithName(ids::takes);
    const bool wasActive = takes.getChild(index)[ids::id].toString() == tree()[ids::activeTakeId].toString();
    takes.removeChild(index, undoManager());
    if (!wasActive)
        return;
    const auto last = takes.getChild(takes.getNumChildren() - 1);
    set(ids::activeTakeId, last[ids::id]);
}

void Voice::setActiveTake(const std::string& id)
{
    if (findTake(id))
        setString(ids::activeTakeId, id);
}

int Voice::numEffects(Signal signal) const
{
    return tree().getChildWithName(chainType(signal)).getNumChildren();
}

Effect Voice::effect(Signal signal, int index) const
{
    return {tree().getChildWithName(chainType(signal)).getChild(index), undoManager()};
}

std::optional<Effect> Voice::findEffect(const std::string& id) const
{
    for (const auto signal : {Signal::di, Signal::processed})
    {
        auto found = tree().getChildWithName(chainType(signal)).getChildWithProperty(ids::id, toJuce(id));
        if (found.isValid())
            return Effect{found, undoManager()};
    }
    return std::nullopt;
}

Effect Voice::addEffect(Signal signal, const EffectData& data)
{
    juce::ValueTree effect{ids::effect};
    effect.setProperty(ids::id, toJuce(data.id), nullptr);
    effect.setProperty(ids::pluginId, toJuce(data.pluginId), nullptr);
    effect.setProperty(ids::name, toJuce(data.name), nullptr);
    mutableTree()
        .getOrCreateChildWithName(chainType(signal), undoManager())
        .appendChild(effect, undoManager());
    return {effect, undoManager()};
}

void Voice::removeEffect(Signal signal, int index)
{
    mutableTree().getChildWithName(chainType(signal)).removeChild(index, undoManager());
}

void Voice::moveEffect(Signal signal, int from, int to)
{
    auto effects = mutableTree().getChildWithName(chainType(signal));
    const int count = effects.getNumChildren();
    if (from < 0 || from >= count || to < 0 || to >= count || from == to)
        return;
    effects.moveChild(from, to, undoManager());
}

Effect::Effect(juce::ValueTree tree, juce::UndoManager* undoManager) : TreeNode(std::move(tree), undoManager)
{
}

std::string Effect::id() const
{
    return getString(ids::id);
}

std::string Effect::pluginId() const
{
    return getString(ids::pluginId);
}

std::string Effect::name() const
{
    return getString(ids::name);
}

bool Effect::isBypassed() const
{
    return getInt(ids::bypass, 0) != 0;
}

std::string Effect::state() const
{
    return getString(ids::state);
}

void Effect::setBypassed(bool bypassed)
{
    set(ids::bypass, bypassed ? 1 : 0);
}

void Effect::setState(const std::string& state)
{
    mutableTree().setProperty(ids::state, toJuce(state), nullptr);
}

Mix::Mix(juce::ValueTree tree, juce::UndoManager* undoManager) : TreeNode(std::move(tree), undoManager) {}

double Mix::masterGain() const
{
    return getDouble(ids::masterGain, 1.0);
}

void Mix::setMasterGain(double gain)
{
    set(ids::masterGain, clampGain(gain));
}

bool Mix::isClickOn() const
{
    return getInt(ids::click, 0) != 0;
}

double Mix::clickBpm() const
{
    return getDouble(ids::clickBpm, kDefaultClickBpm);
}

void Mix::setClickOn(bool on)
{
    set(ids::click, on ? 1 : 0);
}

void Mix::setClickBpm(double beatsPerMinute)
{
    set(ids::clickBpm, std::clamp(beatsPerMinute, kMinClickBpm, kMaxClickBpm));
}

Project::Project(juce::ValueTree tree, juce::UndoManager* undoManager)
    : TreeNode(std::move(tree), undoManager)
{
}

std::string Project::name() const
{
    return getString(ids::name);
}

double Project::sampleRate() const
{
    return getDouble(ids::sampleRate, 0.0);
}

void Project::setName(const std::string& name)
{
    setString(ids::name, name);
}

int Project::numVoices() const
{
    return child(ids::voices).getNumChildren();
}

Voice Project::voice(int index) const
{
    return {child(ids::voices).getChild(index), undoManager()};
}

std::optional<Voice> Project::findVoice(const std::string& id) const
{
    auto found = child(ids::voices).getChildWithProperty(ids::id, toJuce(id));
    if (!found.isValid())
        return std::nullopt;
    return Voice{found, undoManager()};
}

Voice Project::addVoice(const VoiceData& data)
{
    juce::ValueTree voice{ids::voice};
    voice.setProperty(ids::id, toJuce(data.id), nullptr);
    voice.setProperty(ids::name, toJuce(data.name), nullptr);
    voice.setProperty(ids::profileId, toJuce(data.profileId), nullptr);
    voice.setProperty(ids::inputDi, data.inputDi, nullptr);
    voice.setProperty(ids::inputWet, data.inputWet, nullptr);
    voice.appendChild(juce::ValueTree{ids::takes}, nullptr);
    mutableTree().getOrCreateChildWithName(ids::voices, undoManager()).appendChild(voice, undoManager());
    return {voice, undoManager()};
}

void Project::removeVoice(int index)
{
    mutableTree().getChildWithName(ids::voices).removeChild(index, undoManager());
}

Mix Project::mix() const
{
    return {child(ids::mix), undoManager()};
}

BeatGrid Project::beatGrid() const
{
    return BeatGrid{child(ids::beatGrid)};
}

Project::View Project::view() const
{
    const auto name = getString(ids::view);
    if (name == "tracks")
        return View::tracks;
    return name == "notes" ? View::notes : View::both;
}

void Project::setView(View view)
{
    constexpr std::array<const char*, 3> kNames{"tracks", "notes", "both"};
    mutableTree().setProperty(ids::view, kNames.at(static_cast<std::size_t>(view)), nullptr);
}

Project::Playback Project::playback() const
{
    return getString(ids::playback) == "transcription" ? Playback::transcription : Playback::recording;
}

void Project::setPlayback(Playback playback)
{
    mutableTree().setProperty(
        ids::playback, playback == Playback::transcription ? "transcription" : "recording", nullptr);
}

juce::ValueTree Project::child(const juce::Identifier& type) const
{
    return tree().getChildWithName(type);
}

} // namespace snotes::model

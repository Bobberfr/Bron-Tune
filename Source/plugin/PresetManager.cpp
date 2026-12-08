#include "PresetManager.h"

namespace bron {
namespace {

struct Value { const char* id; float value; };
struct Factory { const char* name; std::vector<Value> values; };

// Anything not listed returns to its default. Key, scale and monitoring settings are left alone.
const std::vector<Factory>& factory()
{
    static const std::vector<Factory> presets {
        { "Underground Hard Tune", { { "retune", 0 }, { "vibNatural", 0 }, { "preserve", 100 } } },
        { "Pluggnb Float", { { "retune", 28 }, { "humanize", 40 }, { "flex", 10 }, { "transition", 45 },
                             { "vibNatural", 85 }, { "formant", 0.8f } } },
        { "Rage Lock", { { "retune", 0 }, { "smoothing", 35 }, { "octaveGuard", 90 }, { "formant", 1.5f } } },
        { "Melodic Trap", { { "retune", 12 }, { "humanize", 30 }, { "transition", 20 }, { "vibNatural", 40 } } },
        { "Dreamy Vocals", { { "retune", 90 }, { "humanize", 50 }, { "flex", 25 }, { "transition", 90 },
                             { "naturalness", 30 }, { "vibNatural", 100 }, { "vibDepth", 15 }, { "vibDelay", 400 },
                             { "formant", 1.0f } } },
        { "Robotic", { { "retune", 0 }, { "smoothing", 70 }, { "octaveGuard", 100 }, { "vibNatural", 0 },
                       { "formant", -0.5f } } },
        { "Natural Studio", { { "retune", 110 }, { "humanize", 40 }, { "flex", 35 }, { "amount", 85 },
                              { "transition", 60 }, { "naturalness", 50 }, { "vibNatural", 100 } } },
        { "High Pitch", { { "retune", 8 }, { "range", 5 }, { "transition", 10 }, { "formant", -0.5f } } },
        { "Low Voice", { { "retune", 10 }, { "range", 1 }, { "lowProtect", 1 }, { "octaveGuard", 90 },
                         { "transition", 15 } } },
    };
    return presets;
}

} // namespace

PresetManager::PresetManager (juce::AudioProcessorValueTreeState& s) : state (s)
{
    for (auto* p : state.processor.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (! isSessionSetting (r->paramID)) state.addParameterListener (r->paramID, this);
}

PresetManager::~PresetManager()
{
    for (auto* p : state.processor.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
            state.removeParameterListener (r->paramID, this);
}

bool PresetManager::isSessionSetting (const juce::String& id)
{
    return id == "key" || id == "scale" || id.startsWith ("note") || id == "targetMode" || id == "manualNote"
        || id == "quality" || id == "output" || id == "bypass";
}

juce::StringArray PresetManager::factoryNames()
{
    juce::StringArray names;
    for (auto& f : factory()) names.add (f.name);
    return names;
}

juce::File PresetManager::userFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Hachitune").getChildFile ("Bron Tune").getChildFile ("Presets");
}

juce::StringArray PresetManager::userNames() const
{
    juce::StringArray names;
    for (auto& f : userFolder().findChildFiles (juce::File::findFiles, false, "*.brontune"))
        names.add (f.getFileNameWithoutExtension());
    names.sortNatural();
    return names;
}

void PresetManager::set (const juce::String& id, float value)
{
    if (auto* p = state.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
}

void PresetManager::loadFactory (int index)
{
    if (index < 0 || index >= (int) factory().size()) return;
    loading = true;
    for (auto* p : state.processor.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (! isSessionSetting (r->paramID)) set (r->paramID, r->convertFrom0to1 (r->getDefaultValue()));
    for (auto& v : factory()[(size_t) index].values) set (v.id, v.value);
    loading = false;
    setCurrentName (factory()[(size_t) index].name);
}

bool PresetManager::saveUser (const juce::String& name)
{
    const auto safe = juce::File::createLegalFileName (name).trim();
    if (safe.isEmpty() || ! userFolder().createDirectory()) return false;
    if (auto xml = state.copyState().createXml())
        if (xml->writeTo (userFolder().getChildFile (safe + ".brontune")))
        {
            setCurrentName (safe);
            return true;
        }
    return false;
}

bool PresetManager::loadUser (const juce::String& name)
{
    auto xml = juce::XmlDocument::parse (userFolder().getChildFile (name + ".brontune"));
    if (xml == nullptr || ! xml->hasTagName (state.state.getType())) return false;
    loading = true;
    for (auto* child : xml->getChildWithTagNameIterator ("PARAM"))
    {
        const auto id = child->getStringAttribute ("id");
        if (id != "bypass") set (id, (float) child->getDoubleAttribute ("value"));
    }
    loading = false;
    setCurrentName (name);
    return true;
}

juce::String PresetManager::currentName() const { return modified ? juce::String ("Custom") : loadedName; }

} // namespace bron

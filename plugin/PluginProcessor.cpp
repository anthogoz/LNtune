// LNtune - AGPL-3.0-only
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "lntune/Presets.h"

namespace {

const juce::StringArray noteNames { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

/*  Les projets se partagent entre toutes les versions : ne jamais renommer, retirer ou deplacer un reglage,
    ni changer ses bornes, sa courbe ou sa liste de choix. Un nouveau reglage s'ajoute a la fin, avec un
    ParameterID de version superieure et une valeur par defaut qui ne change pas le son.
    tests/projects/parameters.txt le verifie. */
juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    const auto d = lntune::presets::natural();

    auto number = [&] (const char* id, const char* name, float lo, float hi, float step, float def, const char* unit, float centre = 0.0f)
    {
        NormalisableRange<float> range (lo, hi, step);
        if (centre > lo) range.setSkewForCentre (centre);
        // L'unite fait partie du texte : l'hote et l'interface affichent la meme chose.
        const String suffix = String (unit) == "%" ? "%" : " " + String (unit);
        const bool whole = step >= 1, sign = lo < 0;
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID (id, 1), name, range, def, AudioParameterFloatAttributes()
            .withStringFromValueFunction ([=] (float v, int)
            {
                auto t = whole ? String (roundToInt (v)) : String (v, 1);
                if (t.endsWith (".0")) t = t.dropLastCharacters (2);
                if (t == "-0") t = "0";
                return (sign && v > 0 && t != "0" ? "+" : "") + t + suffix;
            })
            .withValueFromStringFunction ([] (const String& t) { return t.replaceCharacter (',', '.').getFloatValue(); })));
    };
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID ("key", 1), "Key", noteNames, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID ("scale", 1), "Scale",
        StringArray { "Chromatic", "Major", "Minor", "Phrygian", "Custom" }, 0));
    number ("speed", "Speed", 0, 400, 1, d.speedMs, "ms", 80);
    number ("amount", "Amount", 0, 100, 1, 100 * d.amount, "%");
    number ("formant", "Formant", -12, 12, 0.1f, 0, "st");
    number ("vibDelay", "Vibrato Delay", 0, 2000, 10, d.vibratoDelayMs, "ms", 500);
    number ("vibRate", "Vibrato Rate", 1, 10, 0.1f, d.vibratoRateHz, "Hz");
    number ("vibPitch", "Vibrato Pitch", 0, 100, 1, 0, "ct");
    number ("vibVolume", "Vibrato Volume", 0, 6, 0.1f, 0, "dB");
    number ("vibFormant", "Vibrato Formant", 0, 3, 0.1f, 0, "st");
    for (int i = 0; i < 12; ++i)
        layout.add (std::make_unique<AudioParameterBool> (ParameterID ("note" + String (i), 1), "Note " + noteNames[i], true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID ("lowLatency", 1), "Low Latency", false));
    number ("mix", "Mix", 0, 100, 1, 100, "%");
    layout.add (std::make_unique<AudioParameterBool> (ParameterID ("bypass", 1), "Bypass", false));
    return layout;
}

} // namespace

LNtuneProcessor::LNtuneProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "LNtune", createLayout())
{
    auto get = [this] (const juce::String& id) { return state.getRawParameterValue (id); };
    raw = { get ("key"), get ("scale"), get ("speed"), get ("amount"), get ("formant"), get ("vibDelay"), get ("vibRate"),
            get ("vibPitch"), get ("vibVolume"), get ("vibFormant"), get ("lowLatency"), get ("mix"), get ("bypass"), {} };
    for (int i = 0; i < 12; ++i) raw.notes[(size_t) i] = get ("note" + juce::String (i));
    // La latence ne se declare a l'hote que depuis le thread de messages, jamais depuis le thread audio.
    startTimerHz (10);
}

bool LNtuneProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return in == out && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void LNtuneProcessor::prepareToPlay (double sampleRate, int)
{
    lowLatency = raw.low->load() > 0.5f;
    engine.setParams (readParams (false));
    engine.prepare (sampleRate);
    traceRead = 0;
    setLatencySamples (engine.latencyFor (lowLatency));
}

void LNtuneProcessor::applyLatency()
{
    const bool wanted = raw.low->load() > 0.5f;
    if (wanted == lowLatency.load() || getSampleRate() <= 0) return;
    lowLatency = wanted;
    setLatencySamples (engine.latencyFor (wanted));
}

lntune::Params LNtuneProcessor::readParams (bool bypassed) const noexcept
{
    lntune::Params p;
    p.key = (int) raw.key->load();
    p.scale = (lntune::Scale) (int) raw.scale->load();
    p.customNotes = 0;
    for (int i = 0; i < 12; ++i) if (raw.notes[(size_t) i]->load() > 0.5f) p.customNotes |= (uint16_t) (1 << i);
    p.speedMs = raw.speed->load();
    p.amount = 0.01f * raw.amount->load();
    p.formantSemis = raw.formant->load();
    p.vibratoDelayMs = raw.vibDelay->load();
    p.vibratoRateHz = raw.vibRate->load();
    p.vibratoPitchCents = raw.vibPitch->load();
    p.vibratoVolumeDb = raw.vibVolume->load();
    p.vibratoFormantSemis = raw.vibFormant->load();
    p.lowLatency = lowLatency.load();
    // Contournement : signal d'origine, toujours retarde de la latence declaree.
    p.mix = bypassed ? 0.0f : 0.01f * raw.mix->load();
    return p;
}

void LNtuneProcessor::run (juce::AudioBuffer<float>& buffer, bool bypassed) noexcept
{
    const juce::ScopedNoDenormals noDenormals;
    const int channels = juce::jmin (getTotalNumInputChannels(), buffer.getNumChannels(), lntune::Engine::maxChannels);
    const int total = buffer.getNumSamples();
    for (int c = channels; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, total);
    if (channels == 0 || total == 0) return;

    inputPeak.store (juce::jmax (inputPeak.load (std::memory_order_relaxed), buffer.getMagnitude (0, total)), std::memory_order_relaxed);
    engine.setParams (readParams (bypassed));

    float* io[lntune::Engine::maxChannels] {};
    for (int c = 0; c < channels; ++c) io[c] = buffer.getWritePointer (c);
    engine.process (io, io, channels, total);

    if (traceWanted.load (std::memory_order_relaxed)) pushTrace();
}

void LNtuneProcessor::pushTrace() noexcept
{
    const int64_t total = engine.frameTotal();
    if (traceRead > total) traceRead = 0;                        // le moteur a ete remis a zero
    traceRead = juce::jmax (traceRead, total - 200);
    const auto scope = traceFifo.write ((int) (total - traceRead));
    scope.forEach ([this] (int i)
    {
        const auto& c = engine.frameAt (traceRead++);
        trace[(size_t) i] = { c.time / getSampleRate(), c.inMidi, c.outMidi, c.voiced };
    });
    traceRead = total;                                           // file pleine : on abandonne le surplus
}

int LNtuneProcessor::readTrace (TracePoint* dest, int maxPoints) noexcept
{
    const auto scope = traceFifo.read (juce::jmin (maxPoints, traceFifo.getNumReady()));
    int n = 0;
    scope.forEach ([&] (int i) { dest[n++] = trace[(size_t) i]; });
    return n;
}

void LNtuneProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) { run (b, raw.bypass->load() > 0.5f); }
void LNtuneProcessor::processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer&) { run (b, true); }

juce::AudioProcessorEditor* LNtuneProcessor::createEditor() { return new LNtuneEditor (*this); }

void LNtuneProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto saved = state.copyState();
    saved.setProperty ("version", JucePlugin_VersionString, nullptr);
    if (const auto xml = saved.createXml()) copyXmlToBinary (*xml, dest);
}

void LNtuneProcessor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    // JUCE remet par defaut un reglage absent et conserve un reglage inconnu : tests/plugin_tests.cpp le verifie.
    if (xml != nullptr && xml->hasTagName (state.state.getType())) state.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LNtuneProcessor(); }

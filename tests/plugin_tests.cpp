// LNtune - AGPL-3.0-only
// Teste le plugin et son interface sans hote. Option : --shots dossier entree.wav pour produire des captures.
#include "AudioSettings.h"
#include "PluginEditor.h"
#include "SynthVoice.h"
#include "../tools/WavFile.h"
#include <cstdio>
#if JUCE_WINDOWS
 #define NOMINMAX
 #include <windows.h>
#endif

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("  [%s] %s\n", ok ? "ok" : "ECHEC", what); if (! ok) ++failures; }

static void pump (int ms)
{
#if JUCE_WINDOWS
    const auto end = GetTickCount64() + (ULONGLONG) ms;
    MSG m;
    do { while (PeekMessageW (&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage (&m); DispatchMessageW (&m); } Sleep (1); } while (GetTickCount64() < end);
#else
    juce::ignoreUnused (ms);
#endif
}

template <class T> static T* findTitled (juce::Component& root, const juce::String& title, int nth = 0)
{
    std::vector<T*> found;
    std::function<void (juce::Component&)> walk = [&] (juce::Component& c) { for (auto* k : c.getChildren()) { if (auto* t = dynamic_cast<T*> (k); t != nullptr && k->getTitle() == title) found.push_back (t); walk (*k); } };
    walk (root);
    return (size_t) nth < found.size() ? found[(size_t) nth] : nullptr;
}

static void play (LNtuneProcessor& p, LNtuneEditor* e, const std::vector<float>& x, size_t from, size_t to)
{
    juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
    for (size_t i = from; i + 512 <= std::min (to, x.size()); i += 512)
    { for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, x.data() + i, 512); p.processBlock (b, m); if (e != nullptr) e->refresh(); }
}

static void shot (juce::Component& c, const juce::File& f)
{
    const auto image = c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f);
    f.deleteFile(); juce::FileOutputStream out (f); juce::PNGImageFormat().writeImageToStream (image, out);
}

static void set (LNtuneProcessor& p, const char* id, float v) { auto* q = p.state.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }

/** Carte son fictive : trois entrees, quatre sorties. */
struct FakeDevice final : juce::AudioIODevice
{
    FakeDevice() : AudioIODevice ("Fake", "Fake") {}
    juce::StringArray getOutputChannelNames() override { return { "1", "2", "3", "4" }; }
    juce::StringArray getInputChannelNames() override { return { "1", "2", "3" }; }
    juce::Array<double> getAvailableSampleRates() override { return { 48000.0 }; }
    juce::Array<int> getAvailableBufferSizes() override { return { 480 }; }
    int getDefaultBufferSize() override { return 480; }
    juce::String open (const juce::BigInteger&, const juce::BigInteger&, double, int) override { return {}; }
    void close() override {}
    bool isOpen() override { return true; }
    void start (juce::AudioIODeviceCallback*) override {}
    void stop() override {}
    bool isPlaying() override { return true; }
    juce::String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return 480; }
    double getCurrentSampleRate() override { return 48000; }
    int getCurrentBitDepth() override { return 32; }
    juce::BigInteger getActiveOutputChannels() const override { return 15; }
    juce::BigInteger getActiveInputChannels() const override { return 7; }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
};

static void standaloneTests()
{
    const double fs = 48000;
    testvoice::Synth s (fs, 9);
    s.voiced (1.0, [] (double) { return 440 * std::exp2 ((57.3 - 69) / 12); });
    const auto total = s.x.size() / 1000 * 1000;
    std::vector<float> noise (total);
    juce::Random rng (4); for (auto& v : noise) v = rng.nextFloat() - 0.5f;

    // Blocs de 1000 alors que la carte annonce 480 : l'entree 2 seule doit passer, a gauche comme a droite.
    auto run = [&] (bool on, int channel, int numIn)
    {
        LNtuneProcessor p; set (p, "speed", 0); set (p, "amount", 100);
        AudioHost h (p); FakeDevice d; h.inputOn = on; h.inputChannel = channel;
        h.audioDeviceAboutToStart (&d);
        std::vector<std::vector<float>> out (4, std::vector<float> (total, 9.0f));
        for (size_t i = 0; i < total; i += 1000)
        {
            const float* in[] = { noise.data() + i, s.x.data() + i, noise.data() + i };
            float* o[] = { out[0].data() + i, out[1].data() + i, out[2].data() + i, out[3].data() + i };
            h.audioDeviceIOCallbackWithContext (in, numIn, o, 4, 1000, {});
        }
        h.audioDeviceStopped();
        return out;
    };
    auto peak = [] (const std::vector<float>& v) { float m = 0; for (float x : v) m = std::max (m, std::abs (x)); return m; };

    LNtuneProcessor q; set (q, "speed", 0); set (q, "amount", 100); q.setPlayConfigDetails (2, 2, fs, 480); q.prepareToPlay (fs, 480);
    std::vector<float> want (total); juce::MidiBuffer m;
    for (size_t i = 0; i < total;)
    {
        const int n = (int) std::min<size_t> (i % 1000 == 960 ? 40 : 480, total - i);
        juce::AudioBuffer<float> b (2, n); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, s.x.data() + i, n);
        q.processBlock (b, m); std::copy_n (b.getReadPointer (0), n, want.begin() + (std::ptrdiff_t) i); i += (size_t) n;
    }
    const auto on = run (true, 1, 3);
    check (on[0] == want && on[1] == want && peak (on[0]) > 0.05f, "autonome : l'entree choisie sort corrigee des deux cotes, meme avec de grands blocs");
    check (peak (on[2]) == 0 && peak (on[3]) == 0, "autonome : les autres sorties restent muettes");
    const auto off = run (false, 1, 3);
    check (peak (off[0]) == 0 && peak (off[1]) == 0, "autonome : entree coupee = silence");
    check (peak (run (true, 0, 0)[0]) == 0, "autonome : aucune entree = silence");
    check (run (true, 7, 2)[0] == want, "autonome : un numero d'entree trop grand retombe sur la derniere");

    LNtuneProcessor p; AudioHost h (p);
    check (! h.inputOn.load(), "autonome : entree coupee au premier lancement");
    std::unique_ptr<LNtuneEditor> e (static_cast<LNtuneEditor*> (p.createEditor()));
    auto shown = [&] (const char* t) { auto* b = findTitled<FlatButton> (*e, t); return b != nullptr && b->isVisible() ? b : nullptr; };
    check (shown ("Turn input on") == nullptr && shown ("Audio settings") == nullptr, "plugin : pas de reglage de carte son dans un DAW");
    int opened = 0;
    e->setStandalone ({ [&] { return h.inputOn.load(); }, [&] (bool v) { h.inputOn = v; }, [] { return true; }, [&] { ++opened; } });
    auto* input = shown ("Turn input on"); auto* audio = shown ("Audio settings"); auto* more = shown ("Advanced");
    check (input != nullptr && audio != nullptr && ! input->getBounds().intersects (audio->getBounds()) && ! input->getBounds().intersects (more->getBounds())
           && audio->getRight() <= 740, "autonome : les deux liens tiennent en bas a droite");
    input->onClick(); audio->onClick();
    check (h.inputOn.load() && input->getButtonText() == "Turn input off" && opened == 1, "autonome : ouvrir l'entree et les reglages en un clic");
}

// Un projet partage doit s'ouvrir dans toutes les versions : voir tests/projects.
static void saveProject (const juce::File& file)
{
    const auto held = std::make_unique<LNtuneProcessor>(); auto& p = *held; p.setPlayConfigDetails (2, 2, 48000, 512); p.prepareToPlay (48000, 512);
    set (p, "key", 9); set (p, "scale", 3); set (p, "speed", 35); set (p, "amount", 85); set (p, "formant", -2.5f); set (p, "vibDelay", 700); set (p, "vibRate", 6);
    set (p, "vibPitch", 40); set (p, "vibVolume", 1.5f); set (p, "vibFormant", 0.4f); set (p, "note1", 0); set (p, "lowLatency", 1); set (p, "mix", 90);
    juce::MemoryBlock b; p.getStateInformation (b); file.replaceWithData (b.getData(), b.getSize());
}

static juce::StringArray openProject (const juce::File& file)
{
    const auto held = std::make_unique<LNtuneProcessor>(); auto& p = *held; p.setPlayConfigDetails (2, 2, 48000, 512); p.prepareToPlay (48000, 512);
    juce::MemoryBlock b; file.loadFileAsData (b); p.setStateInformation (b.getData(), (int) b.getSize());
    juce::StringArray out;
    for (auto* a : p.getParameters()) { auto* r = dynamic_cast<juce::RangedAudioParameter*> (a); out.add (r->getParameterID() + " = " + r->getCurrentValueAsText()); }
    return out;
}

// Tout ce dont dependent les projets et les automations : ordre, identifiant, defaut, bornes, courbe, choix.
static juce::StringArray listParameters()
{
    const auto held = std::make_unique<LNtuneProcessor>(); auto& p = *held; juce::StringArray out;
    for (auto* a : p.getParameters())
    {
        auto* r = dynamic_cast<juce::RangedAudioParameter*> (a);
        juce::StringArray v;
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (a)) v = c->choices;
        else for (float n : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f }) v.add (juce::String (r->convertFrom0to1 (n), 2));
        out.add (r->getParameterID() + " | default " + juce::String (r->convertFrom0to1 (r->getDefaultValue()), 2) + " | " + v.joinIntoString (", "));
    }
    return out;
}

static juce::StringArray lines (const juce::File& f) { juce::StringArray l; f.readLines (l); l.removeEmptyStrings(); return l; }
static bool startsWith (const juce::StringArray& all, const juce::StringArray& first)
{
    if (first.isEmpty() || all.size() < first.size()) return false;
    for (int i = 0; i < first.size(); ++i) if (all[i] != first[i]) { std::printf ("   attendu : %s\n   obtenu  : %s\n", first[i].toRawUTF8(), all[i].toRawUTF8()); return false; }
    return true;
}

static void testSharing()
{
    const juce::File dir (LNTUNE_PROJECTS_DIR);
    check (startsWith (listParameters(), lines (dir.getChildFile ("parameters.txt"))), "reglages publies inchanges, nouveaux a la fin");
    const auto expected = lines (dir.getChildFile ("expected.txt"));
    const auto projects = dir.findChildFiles (juce::File::findFiles, false, "*.state");
    check (! projects.isEmpty(), "projets de reference presents");
    for (const auto& f : projects) check (startsWith (openProject (f), expected), ("projet partage : " + f.getFileName()).toRawUTF8());

    auto value = [] (LNtuneProcessor& p, const char* id) { return p.state.getRawParameterValue (id)->load(); };
    auto xmlOf = [] (LNtuneProcessor& p) { juce::MemoryBlock b; p.getStateInformation (b); return juce::AudioProcessor::getXmlFromBinary (b.getData(), (int) b.getSize()); };
    auto load = [] (LNtuneProcessor& p, const juce::XmlElement& x) { juce::MemoryBlock b; juce::AudioProcessor::copyXmlToBinary (x, b); p.setStateInformation (b.getData(), (int) b.getSize()); };
    auto find = [] (juce::XmlElement& x, const char* id) { return x.getChildByAttribute ("id", id); };

    const auto heldA = std::make_unique<LNtuneProcessor>(); auto& a = *heldA; set (a, "speed", 200); set (a, "mix", 50);
    auto older = xmlOf (a);
    check (older->getStringAttribute ("version") == JucePlugin_VersionString, "version enregistree dans le projet");
    older->removeChildElement (find (*older, "mix"), true); older->removeAttribute ("version");
    const auto heldB = std::make_unique<LNtuneProcessor>(); auto& b = *heldB; set (b, "mix", 20); load (b, *older);
    check (value (b, "mix") == 100 && std::abs (value (b, "speed") - 200) < 0.6f, "projet plus ancien : reglage absent remis par defaut");

    auto newer = xmlOf (a);
    newer->setAttribute ("version", "9.0.0"); find (*newer, "scale")->setAttribute ("value", 12.0);
    auto* extra = newer->createNewChildElement ("PARAM"); extra->setAttribute ("id", "futureSetting"); extra->setAttribute ("value", 0.7);
    const auto heldC = std::make_unique<LNtuneProcessor>(); auto& c = *heldC; c.setPlayConfigDetails (2, 2, 48000, 512); c.prepareToPlay (48000, 512); load (c, *newer);
    juce::AudioBuffer<float> audio (2, 512); juce::MidiBuffer midi; audio.clear(); c.processBlock (audio, midi);
    check (std::abs (value (c, "speed") - 200) < 0.6f && value (c, "mix") == 50 && value (c, "scale") <= 4, "projet plus recent : reglages connus gardes, choix inconnu borne");
    auto resaved = xmlOf (c);
    check (find (*resaved, "futureSetting") != nullptr && std::abs (find (*resaved, "futureSetting")->getDoubleAttribute ("value") - 0.7) < 1.0e-6, "projet plus recent : reglage inconnu conserve en reenregistrant");
}

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);      // en cas de plantage, on voit jusqu'ou les tests sont alles
    const juce::ScopedJuceInitialiser_GUI gui;
    if (argc > 2 && juce::String (argv[1]) == "--save-project") { saveProject (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2])); return 0; }
    if (argc > 1 && juce::String (argv[1]) == "--list-parameters") { std::printf ("%s\n", listParameters().joinIntoString ("\n").toRawUTF8()); return 0; }
    if (argc > 2 && juce::String (argv[1]) == "--open-project") { std::printf ("%s\n", openProject (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2])).joinIntoString ("\n").toRawUTF8()); return 0; }
    auto value = [] (LNtuneProcessor& p, const juce::String& id) { return p.state.getRawParameterValue (id)->load(); };

    if (argc >= 4 && juce::String (argv[1]) == "--shots")
    {
        const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
        const auto a = wav::read (argv[3]);
        const auto end = (size_t) ((argc > 4 ? std::atof (argv[4]) : 12.0) * a.sampleRate);
        LNtuneProcessor p; p.setPlayConfigDetails (2, 2, a.sampleRate, 512); p.prepareToPlay (a.sampleRate, 512);
        if (argc > 6) { set (p, "key", (float) std::atof (argv[5])); set (p, "scale", (float) std::atof (argv[6])); }
        std::unique_ptr<LNtuneEditor> e (static_cast<LNtuneEditor*> (p.createEditor()));
        shot (*e, dir.getChildFile ("ui-1-empty.png"));
        play (p, e.get(), a.channels[0], 0, end);
        shot (*e, dir.getChildFile ("ui-2-main.png"));
        set (p, "speed", 0); set (p, "amount", 100); set (p, "vibPitch", 35); set (p, "vibVolume", 1.5f); set (p, "vibFormant", 0.5f);
        p.prepareToPlay (a.sampleRate, 512); e->setAdvanced (true);
        play (p, e.get(), a.channels[0], 0, end);
        shot (*e, dir.getChildFile ("ui-3-advanced.png"));
        e->setVisible (true); e->addToDesktop (0); pump (100);
        if (auto* s = findTitled<juce::ComboBox> (*e, "Scale")) { s->showPopup(); shot (*e, dir.getChildFile ("ui-4-menu.png")); juce::PopupMenu::dismissAllActiveMenus(); pump (100); }
        return 0;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--standalone-shots")
    {
        // Ouvre la vraie carte son, entree coupee : a garder hors du depot, les noms des peripheriques sont prives.
        const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
        LNtuneProcessor p; AudioHost h (p); h.open (nullptr);
        std::unique_ptr<LNtuneEditor> e (static_cast<LNtuneEditor*> (p.createEditor()));
        e->setStandalone ({ [&] { return h.inputOn.load(); }, [&] (bool v) { h.inputOn = v; }, [&] { return h.devices.getCurrentAudioDevice() != nullptr; }, [] {} });
        shot (*e, dir.getChildFile ("standalone.png"));
        AudioSettings a (h); shot (a, dir.getChildFile ("settings.png"));
        for (auto* t : h.devices.getAvailableDeviceTypes()) std::printf ("pilote : %s\n", t->getTypeName().toRawUTF8());
        std::printf ("erreur : '%s'\n", h.error.toRawUTF8());
        return 0;
    }

    standaloneTests();
    const double fs = 48000;
    testvoice::Synth s (fs, 3);
    s.silence (0.1); s.voiced (1.5, [] (double) { return 440 * std::exp2 ((57.3 - 69) / 12); });
    LNtuneProcessor p; p.setPlayConfigDetails (2, 2, fs, 512); p.prepareToPlay (fs, 512);
    check (p.getLatencySamples() == 1152, "latence normale declaree : 1152 echantillons");
    set (p, "lowLatency", 1); pump (250);
   #if JUCE_WINDOWS
    check (p.getLatencySamples() == 288, "faible latence declaree apres changement : 288");
   #endif
    set (p, "lowLatency", 0); pump (250);

    {
        auto* c = dynamic_cast<juce::AudioParameterChoice*> (p.state.getParameter ("scale"));
        check (c != nullptr && c->choices.joinIntoString (",") == "Chromatic,Major,Minor,Phrygian,Custom" && c->choices.size() == (int) lntune::Scale::count, "gammes : Chromatic, Major, Minor, Phrygian, Custom");
        bool ok = true;
        for (int k = 0; k < 12; ++k)
        {
            const auto minor = lntune::scaleMask (lntune::Scale::minor, k, 0), phrygian = lntune::scaleMask (lntune::Scale::phrygian, k, 0);
            ok &= phrygian == ((minor & ~(1 << ((k + 2) % 12))) | (1 << ((k + 1) % 12)));      // la seconde baisse d'un demi-ton
            ok &= phrygian == lntune::scaleMask (lntune::Scale::major, k + 8, 0);                // memes notes que le majeur relatif
        }
        check (ok, "Phrygian : gamme mineure avec la deuxieme note un demi-ton plus bas, dans les 12 tonalites");
    }
    {
        // Sans prereglage, Speed a 0 et Amount a 100 doivent suffire a verrouiller une note tenue avec vibrato.
        testvoice::Synth v (fs, 5);
        v.silence (0.1); v.voiced (2.0, [] (double t) { return 440 * std::exp2 ((57.0 + 0.4 * std::sin (2 * 3.14159265 * 5.5 * t) - 69) / 12); });
        LNtuneProcessor h; h.setPlayConfigDetails (2, 2, fs, 512); h.prepareToPlay (fs, 512); h.traceWanted = true;
        set (h, "speed", 0); set (h, "amount", 100);
        play (h, nullptr, v.x, 0, v.x.size());
        std::vector<LNtuneProcessor::TracePoint> t (4096); t.resize ((size_t) h.readTrace (t.data(), 4096));
        double worst = 0, sung = 0; int n = 0;
        for (const auto& q : t) if (q.voiced && q.seconds > 0.8 && q.seconds < 1.9) { worst = std::max (worst, 100.0 * std::abs (q.tuned - 57)); sung = std::max (sung, 100.0 * std::abs (q.sung - 57)); ++n; }
        std::printf ("       vibrato chante +/- %.0f cents, apres correction +/- %.1f cents (%d points)\n", sung, worst, n);
        check (n > 300 && sung > 30 && worst < 1, "Speed 0 + Amount 100 suffisent pour l'effet robot");
    }

    check (! p.acceptsMidi() && p.state.getParameter ("midi") == nullptr, "aucune entree ni reglage MIDI");
    check (p.state.getParameter ("humanize") == nullptr && p.state.getParameter ("output") == nullptr, "Humanize et Gain retires");
    check (Readout::describe (60).startsWith ("C3 ") && Readout::describe (59).startsWith ("B2 ") && Readout::describe (69).startsWith ("A3 ") && Readout::describe (0).startsWith ("C-2 "), "noms des octaves : note 60 = C3");
    {
        // Attaque ratee d'une octave pendant 20 ms, puis une vraie note, puis un vrai saut d'octave chante.
        PitchView v; std::vector<LNtuneProcessor::TracePoint> t;
        auto add = [&] (double from, double to, float m, bool voiced) { for (double k = from; k < to - 1e-9; k += 0.0025) t.push_back ({ k, m, m, voiced }); };
        add (0, 0.1, 0, false); add (0.1, 0.12, 50, true); add (0.12, 0.6, 62, true); add (0.6, 0.7, 0, false);
        v.add (t.data(), (int) t.size());
        int hidden = 0, wrong = 0; for (const auto& q : v.points()) if (q.voiced) { hidden += ! q.shown; wrong += q.shown != (q.sung > 55); }
        check (hidden == 8 && wrong == 0 && v.lowest() > 55, "graphique : fausse attaque masquee, echelle inchangee");
        t.clear(); add (0.7, 1.0, 50, true); v.add (t.data(), (int) t.size());
        check (v.points().back().shown && v.lowest() < 50, "graphique : une vraie note une octave plus bas reste visible");
    }
    std::unique_ptr<LNtuneEditor> e (static_cast<LNtuneEditor*> (p.createEditor()));
    check (e->getWidth() == 760 && e->getHeight() == 420, "taille initiale 760 x 420, panneau replie");
    check (std::abs (value (p, "speed") - 80) < 0.6f && value (p, "amount") == 90, "reglages de depart : 80 ms, 90 %");
    auto* normal = findTitled<FlatButton> (*e, "Normal 24 ms"); auto* low = findTitled<FlatButton> (*e, "Low 6 ms");
    check (normal != nullptr && low != nullptr && normal->isVisible() && low->isVisible() && ! e->isAdvanced(), "latence visible sans ouvrir Advanced");
    low->onClick(); pump (250);
    check (value (p, "lowLatency") == 1 && low->getToggleState() && ! normal->getToggleState(), "Low en un clic");
   #if JUCE_WINDOWS
    check (p.getLatencySamples() == 288, "le clic sur Low change la latence declaree a l'hote");
   #endif
    normal->onClick(); pump (250);
    check (value (p, "lowLatency") == 0 && normal->getToggleState() && p.getLatencySamples() == 1152, "retour a Normal en un clic");

    set (p, "key", 9); set (p, "scale", 2); e->refresh();     // la mineur
    auto note = [&] (const char* n) { return findTitled<FlatButton> (*e, n); };
    check (note ("A")->getToggleState() && ! note ("G#")->getToggleState(), "les notes affichees suivent la gamme");
    note ("G#")->onClick();
    check ((int) value (p, "scale") == (int) lntune::Scale::custom && note ("G#")->getToggleState() && note ("A")->getToggleState() && ! note ("C#")->getToggleState(), "cliquer une note passe en Custom sans perdre la gamme");
    set (p, "scale", 2); e->refresh();

    play (p, e.get(), s.x, 0, s.x.size());
    auto* r = [&] { Readout* f = nullptr; for (auto* c : e->getChildComponent (0)->getChildren()) if (auto* q = dynamic_cast<Readout*> (c)) f = q; return f; }();
    check (r != nullptr && r->big == "A2", "note corrigee affichee : la 220 Hz = A2, do central = C3");
    if (r != nullptr) std::printf ("       chantee %s, corrigee %s\n", r->sungText.toRawUTF8(), r->tunedText.toRawUTF8());

    if (r != nullptr)
    {
        float widest = 0;
        for (const char* name : { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }) for (int o = 0; o < 8; ++o)     // detection des 65 Hz (C1) : jamais d'octave negative
            widest = std::max (widest, juce::GlyphArrangement::getStringWidth (Readout::noteFont(), name + juce::String (o)));
        std::printf ("       note la plus large : %.1f px pour %d px\n", widest, r->getWidth());
        check (widest <= (float) r->getWidth(), "toutes les notes tiennent dans la colonne de droite");
    }

    auto* speed = findTitled<ValueBlock> (*e, "Speed");
    check (speed->getTextFromValue (speed->getValue()) == "80 ms", "texte de valeur : 80 ms");
    auto* f = p.state.getParameter ("formant");
    check (f->getText (f->convertTo0to1 (3), 0) == "+3 st" && std::abs (f->convertFrom0to1 (f->getValueForText ("-2,5")) + 2.5f) < 0.06f, "saisie avec virgule decimale");

    e->setAdvanced (true);
    check (e->getWidth() == 760 && e->getHeight() == 612, "panneau Advanced deplie : 760 x 612");
    e->setAdvanced (false);
    check (e->getWidth() == 760 && e->getHeight() == 420, "panneau replie : retour a 760 x 420");
    e->setAdvanced (true);
    e->setSize (1140, 918);
    bool inside = true, overlap = false; auto* content = e->getChildComponent (0);
    juce::Array<juce::Component*> kids; for (auto* c : content->getChildren()) if (c->isVisible() && dynamic_cast<juce::TooltipWindow*> (c) == nullptr) kids.add (c);
    for (auto* a : kids) { inside &= content->getLocalBounds().contains (a->getBounds()); for (auto* b : kids) overlap |= a != b && a->getBounds().intersects (b->getBounds()); }
    check (inside && ! overlap && kids.size() == 28, "tous les controles dans la fenetre, aucun chevauchement");

    e->addToDesktop (0); pump (50);
    if (auto* c = findTitled<juce::ComboBox> (*e, "Scale"))
    {
        const int before = content->getNumChildComponents();
        c->showPopup();
        check (content->getNumChildComponents() == before + 1, "la liste des gammes s'ouvre dans la fenetre du plugin");
        juce::PopupMenu::dismissAllActiveMenus(); pump (50);
    }
    if (auto* v = findTitled<ValueBlock> (*e, "Speed"))
    {
        v->mouseDoubleClick (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), {}, {}, 0, 0, 0, 0, 0, v, v, {}, {}, {}, 2, false));
        auto* t = dynamic_cast<juce::TextEditor*> (v->getChildComponent (v->getNumChildComponents() - 1));
        if (t != nullptr) { t->setText ("120"); t->onReturnKey(); }
        pump (50);
        check (t != nullptr && std::abs (value (p, "speed") - 120) < 0.6f, "valeur saisie au clavier apres double-clic");
    }

    testSharing();

    juce::MemoryBlock saved; set (p, "vibDelay", 700); set (p, "formant", -2); p.getStateInformation (saved); e.reset();
    LNtuneProcessor q; q.setPlayConfigDetails (2, 2, fs, 512); q.prepareToPlay (fs, 512); q.setStateInformation (saved.getData(), (int) saved.getSize());
    bool same = true;
    for (auto* a : p.getParameters()) for (auto* b : q.getParameters()) if (a->getParameterIndex() == b->getParameterIndex()) same &= std::abs (a->getValue() - b->getValue()) < 1.0e-5f;
    check (same, "etat complet retrouve apres sauvegarde");
    {
        // Projet enregistre avec une version precedente : les reglages disparus sont ignores, les autres gardes.
        auto old = p.state.copyState();
        for (const char* id : { "humanize", "output", "midi" }) { juce::ValueTree v ("PARAM"); v.setProperty ("id", id, nullptr); v.setProperty ("value", 1.0f, nullptr); old.appendChild (v, nullptr); }
        juce::MemoryBlock b; juce::AudioProcessor::copyXmlToBinary (*old.createXml(), b);
        LNtuneProcessor o; o.setPlayConfigDetails (2, 2, fs, 512); o.prepareToPlay (fs, 512); o.setStateInformation (b.getData(), (int) b.getSize());
        play (o, nullptr, s.x, 0, 48000);
        check (value (o, "vibDelay") == 700 && std::abs (value (o, "formant") + 2) < 0.06f && value (o, "scale") == value (p, "scale"), "ancien projet ouvert sans perte des autres reglages");
    }
    std::unique_ptr<LNtuneEditor> e2 (static_cast<LNtuneEditor*> (q.createEditor()));
    check (e2->isAdvanced() && e2->getWidth() == 1140, "taille et panneau retrouves apres sauvegarde");
    e2.reset();
    q.setStateInformation ("nimporte quoi", 13);
    check (true, "etat invalide ignore sans plantage");

    std::printf ("plugin : %d echec(s)\n", failures);
    return failures == 0 ? 0 : 1;
}

// LNtune - AGPL-3.0-only
#include "PluginEditor.h"

using namespace juce;
using State = AudioProcessorValueTreeState;

namespace {
const char* const noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

/** Do central (note 60) = C3, comme dans Studio Pro, Cubase, Logic et Live. */
String noteName (int midi) { return noteNames[((midi % 12) + 12) % 12] + String ((midi + 120) / 12 - 12); }

StringArray choices (State& s, const char* id)
{
    if (auto* c = dynamic_cast<AudioParameterChoice*> (s.getParameter (id))) return c->choices;
    return {};
}
String latencyLabel (const char* name, double seconds) { return String (name) + " " + String (roundToInt (1000 * seconds)) + " ms"; }
void setParameter (State& s, const String& id, float v)
{
    auto* p = s.getParameter (id);
    const float n = p->convertTo0to1 (v);
    if (std::abs (p->getValue() - n) < 1.0e-6f) return;
    p->beginChangeGesture(); p->setValueNotifyingHost (n); p->endChangeGesture();
}
void focusRing (Graphics& g, const Component& c)
{
    if (! c.hasKeyboardFocus (false)) return;
    g.setColour (theme::dim);
    g.drawRoundedRectangle (c.getLocalBounds().toFloat().reduced (0.75f), theme::radius, 1.5f);
}
} // namespace

//==============================================================================
ValueBlock::ValueBlock (State& s, const String& id, const String& label, const String& tip) : param (*s.getParameter (id))
{
    setSliderStyle (LinearBar);
    setTextBoxStyle (NoTextBox, false, 0, 0);
    setSliderSnapsToMousePosition (false);
    setMouseClickGrabsKeyboardFocus (false);
    setWantsKeyboardFocus (true);
    setTitle (label);
    setTooltip (tip);
    attachment = std::make_unique<State::SliderAttachment> (s, id, *this);
}

String ValueBlock::getTextFromValue (double v) { return param.getText (param.convertTo0to1 ((float) v), 0); }

void ValueBlock::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    Path shape;
    shape.addRoundedRectangle (r, theme::radius);
    g.setColour (theme::field);
    g.fillPath (shape);
    {
        const Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (shape);
        const auto at = (float) valueToProportionOfLength (getValue()) * r.getWidth();
        const auto zero = getMinimum() < 0 ? (float) valueToProportionOfLength (0) * r.getWidth() : 0.0f;
        const auto left = jmin (at, zero), width = jmax (2.0f, std::abs (at - zero));
        g.setColour (theme::fill);
        g.fillRect (jmin (left, r.getWidth() - 2.0f), 0.0f, width, r.getHeight());
    }
    g.setColour (theme::dim);
    g.setFont (theme::font (13));
    g.drawText (getTitle(), 12, 10, getWidth() - 20, 16, Justification::centredLeft, true);
    if (typing == nullptr)
    {
        g.setColour (theme::text);
        g.setFont (theme::font (15));
        g.drawText (getTextFromValue (getValue()), 12, 26, getWidth() - 20, 20, Justification::centredLeft, true);
    }
    focusRing (g, *this);
}

void ValueBlock::mouseDown (const MouseEvent& e)
{
    ignoreDrag = e.mods.isAltDown() || e.mods.isPopupMenu();
    if (e.mods.isAltDown()) setValue (param.convertFrom0to1 (param.getDefaultValue()), sendNotificationSync);
    if (! ignoreDrag) Slider::mouseDown (e);
}
void ValueBlock::mouseDrag (const MouseEvent& e) { if (! ignoreDrag) Slider::mouseDrag (e); }
void ValueBlock::mouseUp (const MouseEvent& e) { if (! ignoreDrag) Slider::mouseUp (e); ignoreDrag = false; }

void ValueBlock::mouseDoubleClick (const MouseEvent&)
{
    typing = std::make_unique<TextEditor>();
    typing->setFont (theme::font (15));
    typing->setBorder ({ 0, 0, 0, 0 });
    typing->setIndents (0, 0);
    typing->setBounds (12, 26, getWidth() - 20, 22);
    typing->setText (getTextFromValue (getValue()), dontSendNotification);
    typing->onReturnKey = [this] { finishTyping (true); };
    typing->onEscapeKey = [this] { finishTyping (false); };
    typing->onFocusLost = [this] { finishTyping (true); };
    addAndMakeVisible (*typing);
    typing->grabKeyboardFocus();
    typing->selectAll();
    repaint();
}

void ValueBlock::finishTyping (bool keep)
{
    if (typing == nullptr) return;
    auto editor = std::move (typing);
    editor->onFocusLost = nullptr;
    // Une saisie sans aucun chiffre laisse la valeur telle quelle.
    if (keep && editor->getText().containsAnyOf ("0123456789"))
        setValue (param.convertFrom0to1 (param.getValueForText (editor->getText())), sendNotificationSync);
    // Le champ est peut-etre en train de nous appeler : il est detruit juste apres.
    MessageManager::callAsync ([e = std::shared_ptr<TextEditor> (editor.release())] {});
    repaint();
}

//==============================================================================
ChoiceBlock::ChoiceBlock (State& s, const String& id, const String& label, const String& tip, const StringArray& items)
{
    setTitle (label);
    setTooltip (tip);
    setMouseClickGrabsKeyboardFocus (false);
    addItemList (items, 1);
    attachment = std::make_unique<State::ComboBoxAttachment> (s, id, *this);
}

//==============================================================================
FlatButton::FlatButton (const String& t, Style s, const String& tip) : Button (t), style (s)
{
    setButtonText (t);
    setTitle (t);
    setTooltip (tip);
    setMouseClickGrabsKeyboardFocus (false);
}

void FlatButton::paintButton (Graphics& g, bool over, bool)
{
    const auto r = getLocalBounds().toFloat();
    const bool on = getToggleState();
    if (style != Style::link && on) { g.setColour (theme::fill); g.fillRoundedRectangle (r, style == Style::segment ? 4.0f : theme::radius); }
    if (style == Style::note && ! on) { g.setColour (theme::line); g.drawRoundedRectangle (r.reduced (0.5f), theme::radius, 1.0f); }
    const auto idle = style == Style::note ? theme::off : theme::dim;
    g.setColour (on || over || style == Style::link ? theme::text : idle);
    g.setFont (theme::font (13));
    g.drawText (getButtonText(), getLocalBounds(), style == Style::link ? Justification::centredLeft : Justification::centred, false);
    focusRing (g, *this);
}

//==============================================================================
void PitchView::add (const LNtuneProcessor::TracePoint* p, int n)
{
    if (n == 0) return;
    if (! history.empty() && p[n - 1].seconds < history.back().seconds) history.clear();    // le moteur est reparti de zero
    for (int i = 0; i < n; ++i) history.push_back ({ p[i] });
    while (! history.empty() && history.front().seconds < history.back().seconds - seconds) history.pop_front();
    hideGlitches();
    fitRange();
    repaint();
}

void PitchView::hideGlitches()
{
    // Un segment s'arrete au silence ou a un saut ; trop court, il n'est ni dessine ni compte dans l'echelle.
    for (size_t i = 0; i < history.size();)
    {
        size_t end = i + 1;
        while (end < history.size() && history[i].voiced && history[end].voiced && std::abs (history[end].sung - history[end - 1].sung) <= 2) ++end;
        const bool shown = history[i].voiced && history[end - 1].seconds - history[i].seconds >= shortest;
        for (; i < end; ++i) history[i].shown = shown;
    }
}

void PitchView::fitRange()
{
    float lo = 1000, hi = -1000;
    for (const auto& p : history)
        if (p.shown) { lo = jmin (lo, p.sung, p.tuned); hi = jmax (hi, p.sung, p.tuned); }
    if (hi < lo) return;
    lo -= 0.8f; hi += 0.8f;
    // La vue ne bouge que si la voix en sort, ou si elle est devenue bien trop large.
    if (lo >= low && hi <= high && (high - low <= 10.5f || hi - lo > high - low - 6)) return;
    const float span = jlimit (10.0f, 40.0f, std::ceil (hi - lo) + 2), middle = std::round ((lo + hi) / 2);
    low = middle - span / 2;
    high = middle + span / 2;
}

void PitchView::paint (Graphics& g)
{
    const auto left = 32.0f, right = (float) getWidth(), top = 8.0f, bottom = (float) getHeight() - 8;
    auto yOf = [&] (float m) { return bottom - (m - low) / (high - low) * (bottom - top); };
    g.setFont (theme::font (13));
    float previous = 1.0e6f;
    for (int m = (int) std::ceil (low); m <= (int) std::floor (high); ++m)
    {
        if (m < 0 || ((notes >> (m % 12)) & 1) == 0) continue;
        const float y = yOf ((float) m);
        g.setColour (theme::line);
        g.fillRect (left, std::round (y), right - left, 1.0f);
        if (previous - y < 15) continue;             // pas d'etiquettes qui se chevauchent
        previous = y;
        g.setColour (theme::dim);
        g.drawText (noteName (m), 0, (int) std::round (y) - 8, 30, 16, Justification::centredLeft, false);
    }

    bool any = false;
    for (const auto& p : history) if (p.shown) { any = true; break; }
    if (! any)
    {
        const auto w = GlyphArrangement::getStringWidthInt (g.getCurrentFont(), hint) + 32;
        const auto box = Rectangle<int> ((int) left, 0, (int) (right - left), getHeight()).withSizeKeepingCentre (w, 24);
        g.setColour (theme::background); g.fillRect (box);
        g.setColour (theme::dim); g.drawText (hint, box, Justification::centred, false);
        return;
    }

    const double end = history.back().seconds;
    auto trace = [&] (float LNtuneProcessor::TracePoint::* value, float gap)
    {
        Path path;
        bool open = false;
        float lastX = 0, lastV = 0;
        for (const auto& p : history)
        {
            if (! p.shown) { open = false; continue; }
            const float v = p.*value, x = right - 3 - (float) ((end - p.seconds) / seconds) * (right - left - 6);
            if (x < left + 2) continue;
            if (! open || std::abs (v - lastV) > gap) path.startNewSubPath (x, yOf (v));
            else if (x - lastX < 0.7f && &p != &history.back()) { continue; }
            else path.lineTo (x, yOf (v));
            open = true; lastX = x; lastV = v;
        }
        return path;
    };
    g.reduceClipRegion ((int) left, 0, getWidth() - (int) left, getHeight());
    g.setColour (theme::sung);
    g.strokePath (trace (&LNtuneProcessor::TracePoint::sung, 2.0f), PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (theme::accent);
    g.strokePath (trace (&LNtuneProcessor::TracePoint::tuned, 0.6f), PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));
}

//==============================================================================
String Readout::describe (float midi)
{
    const int n = roundToInt (midi), c = roundToInt (100 * (midi - (float) n));
    return noteName (n) + " " + (c > 0 ? "+" : "") + String (c);
}

// Assez petit pour que les notes diesees tiennent dans la colonne.
Font Readout::noteFont() { return theme::font (54, theme::Weight::semibold).withExtraKerningFactor (-0.035f); }

void Readout::setNote (bool active, float s, float t)
{
    const auto a = active ? describe (s) : String(), b = active ? describe (t) : String();
    if (a == sungText && b == tunedText) return;
    sungText = a; tunedText = b;
    big = active ? b.upToFirstOccurrenceOf (" ", false, false) : String ("-");
    repaint();
}

void Readout::setLevel (float gain)
{
    const float v = jlimit (0.0f, 1.0f, 1 + Decibels::gainToDecibels (gain, -60.0f) / 60.0f);
    if (std::abs (v - level) < 0.004f) return;
    level = v;
    repaint (0, getHeight() - 6, getWidth(), 6);
}

void Readout::paint (Graphics& g)
{
    const bool active = sungText.isNotEmpty();
    g.setColour (active ? theme::accent : theme::off);
    g.setFont (noteFont());
    g.drawText (big, 0, 0, getWidth(), 56, Justification::centredLeft, false);
    g.setFont (theme::font (13));
    auto row = [&] (const char* name, const String& value, int y)
    {
        g.setColour (theme::dim); g.drawText (name, 0, y, 44, 16, Justification::centredLeft, false);
        g.setColour (theme::text); g.drawText (value, 44, y, getWidth() - 44, 16, Justification::centredLeft, false);
    };
    row ("Sung", sungText, 68);
    row ("Tuned", tunedText, 88);
    g.setColour (theme::dim);
    g.drawText ("Level", 0, getHeight() - 28, getWidth(), 16, Justification::centredLeft, false);
    const Rectangle<float> bar (0, (float) getHeight() - 4, (float) getWidth(), 4);
    g.setColour (theme::field); g.fillRoundedRectangle (bar, 2);
    if (level > 0) { g.setColour (theme::text); g.fillRoundedRectangle (bar.withWidth (jmax (4.0f, level * bar.getWidth())), 2); }
}

//==============================================================================
LNtuneEditor::LNtuneEditor (LNtuneProcessor& p)
    : AudioProcessorEditor (p), processor (p), state (p.state),
      normalLatency (latencyLabel ("Normal", lntune::Engine::normalLatencySeconds), FlatButton::Style::segment, "Most accurate. Best for mixing."),
      lowLatency (latencyLabel ("Low", lntune::Engine::lowLatencySeconds), FlatButton::Style::segment, "Reacts faster. Best for hearing yourself while you record."),
      more ("Advanced", FlatButton::Style::link, {}),
      inputSwitch ("Turn input on", FlatButton::Style::link, "Lets your microphone in. Wear headphones to avoid feedback."),
      audioSettings ("Audio settings", FlatButton::Style::link, "Choose your microphone, your output and the delay."),
      key (state, "key", "Key", "The key of your song.", choices (state, "key")),
      scale (state, "scale", "Scale", "The notes the voice can land on. Chromatic allows all of them.", choices (state, "scale")),
      speed (state, "speed", "Speed", "How fast the voice reaches the right note. 0 ms gives the robot effect."),
      amount (state, "amount", "Amount", "How much of the correction is applied."),
      vibDelay (state, "vibDelay", "Delay", "How long a note is held before the vibrato starts."),
      vibRate (state, "vibRate", "Rate", "How fast the vibrato moves."),
      vibPitch (state, "vibPitch", "Pitch", "How far the vibrato moves the pitch. 100 ct is one semitone."),
      vibVolume (state, "vibVolume", "Volume", "How far the vibrato moves the volume."),
      vibFormant (state, "vibFormant", "Formant", "How far the vibrato moves the tone of the voice."),
      formant (state, "formant", "Formant", "Makes the voice sound deeper or brighter without changing the note."),
      mix (state, "mix", "Mix", "Blend between the original and the tuned voice.")
{
    setLookAndFeel (&look);
    addAndMakeVisible (content);
    for (auto* c : std::initializer_list<Component*> { &normalLatency, &lowLatency, &view, &readout, &key, &scale, &speed, &amount, &more }) content.addAndMakeVisible (c);
    normalLatency.onClick = [this] { setParameter (state, "lowLatency", 0); refresh(); };
    lowLatency.onClick = [this] { setParameter (state, "lowLatency", 1); refresh(); };
    more.onClick = [this] { setAdvanced (! advanced); };
    for (int i = 0; i < 12; ++i)
    {
        notes[(size_t) i] = std::make_unique<FlatButton> (noteNames[i], FlatButton::Style::note, "Allow or skip this note. Changing one switches the scale to Custom.");
        notes[(size_t) i]->onClick = [this, i] { toggleNote (i); };
        content.addChildComponent (*notes[(size_t) i]);
    }
    for (auto* c : std::initializer_list<Component*> { &vibDelay, &vibRate, &vibPitch, &vibVolume, &vibFormant, &formant, &mix }) content.addChildComponent (c);

    content.addChildComponent (inputSwitch);
    content.addChildComponent (audioSettings);

    processor.traceWanted = true;
    setResizable (true, true);
    const int width = jlimit (570, 1520, (int) state.state.getProperty ("uiWidth", baseWidth));
    advanced = ! (bool) state.state.getProperty ("uiAdvanced", false);     // setAdvanced inverse puis met tout en place
    setSize (width, roundToInt (width * contentHeight() / (double) baseWidth));
    setAdvanced (! advanced);
    refresh();
    startTimerHz (60);
}

LNtuneEditor::~LNtuneEditor()
{
    stopTimer();
    processor.traceWanted = false;
    setLookAndFeel (nullptr);
}

void LNtuneEditor::setAdvanced (bool open)
{
    if (open == advanced) return;
    advanced = open;
    state.state.setProperty ("uiAdvanced", open, nullptr);
    more.setButtonText (open ? "Hide advanced" : "Advanced");
    for (auto& n : notes) n->setVisible (open);
    for (auto* c : std::initializer_list<Component*> { &vibDelay, &vibRate, &vibPitch, &vibVolume, &vibFormant, &formant, &mix }) c->setVisible (open);
    // La largeur choisie par l'utilisateur ne doit pas bouger : changer les limites peut redimensionner la fenetre.
    const int width = getWidth();
    const double ratio = baseWidth / (double) contentHeight();
    getConstrainer()->setFixedAspectRatio (ratio);
    setResizeLimits (570, roundToInt (570 / ratio), 1520, roundToInt (1520 / ratio));
    setSize (width, roundToInt (width / ratio));
    resized();
    content.repaint();
}

void LNtuneEditor::resized()
{
    content.setTransform (AffineTransform::scale ((float) getWidth() / (float) baseWidth));
    content.setBounds (0, 0, baseWidth, contentHeight());
    state.state.setProperty ("uiWidth", getWidth(), nullptr);
}

void LNtuneEditor::Content::paint (Graphics& g)
{
    g.setColour (theme::text);
    g.setFont (theme::font (15, theme::Weight::semibold));
    g.drawText ("LNtune", 20, 20, 200, 32, Justification::centredLeft, false);
    g.setColour (theme::field);
    g.fillRoundedRectangle (editor.normalLatency.getBounds().getUnion (editor.lowLatency.getBounds()).toFloat().expanded (3), theme::radius);
    g.setColour (theme::dim);
    g.setFont (theme::font (13));
    g.drawText ("Latency", editor.normalLatency.getX() - 75, 20, 60, 32, Justification::centredRight, false);
    if (editor.advanced)
        for (const auto& [name, y] : { std::pair ("Notes", 430), std::pair ("Vibrato", 488), std::pair ("Voice", 556) })
            g.drawText (name, 20, y, 72, 16, Justification::centredLeft, false);
}

void LNtuneEditor::Content::resized()
{
    auto& e = editor;
    e.lowLatency.setBounds (653, 23, 84, 26);
    e.normalLatency.setBounds (541, 23, 112, 26);
    e.view.setBounds (20, 72, 588, 216);
    e.readout.setBounds (632, 72, 108, 216);
    // Colonnes egales, 8 px d'ecart.
    auto row = [] (std::initializer_list<Component*> items, int x, int y, int h, float gap)
    {
        const float w = ((float) (740 - x) - gap * (float) (items.size() - 1)) / (float) items.size();
        int i = 0;
        for (auto* c : items) { const float l = (float) x + (float) i++ * (w + gap); c->setBounds (Rectangle<float>::leftTopRightBottom (l, (float) y, l + w, (float) (y + h)).toNearestInt()); }
    };
    row ({ &e.key, &e.scale, &e.speed, &e.amount }, 20, 308, 56, 8);
    e.more.setBounds (20, 380, 120, 24);
    for (int i = 0; i < 12; ++i) { const float w = (648.0f - 44) / 12, l = 92 + (float) i * (w + 4); e.notes[(size_t) i]->setBounds (Rectangle<float> (l, 420, w, 36).toNearestInt()); }
    row ({ &e.vibDelay, &e.vibRate, &e.vibPitch, &e.vibVolume, &e.vibFormant }, 92, 468, 56, 8);
    row ({ &e.formant, &e.mix }, 92, 536, 56, 8);
}

void LNtuneEditor::setStandalone (Standalone s)
{
    standalone = std::move (s);
    inputSwitch.onClick = [this] { standalone.setInput (! standalone.inputOn()); updateStandalone(); };
    audioSettings.onClick = [this] { standalone.openSettings(); };
    inputSwitch.setVisible (true);
    audioSettings.setVisible (true);
    updateStandalone();
}

void LNtuneEditor::updateStandalone()
{
    if (! standalone.inputOn) return;
    const bool on = standalone.inputOn();
    inputSwitch.setButtonText (on ? "Turn input off" : "Turn input on");
    view.setHint (! standalone.deviceReady() ? "No sound device. Open Audio settings."
                  : on ? "Sing to see your pitch" : "Put headphones on, then turn the input on");
    int right = 740;
    for (auto* b : { &audioSettings, &inputSwitch })
    {
        const int w = GlyphArrangement::getStringWidthInt (theme::font (13), b->getButtonText()) + 2;
        b->setBounds (right - w, 380, w, 24);
        right -= w + 24;
    }
}

uint16_t LNtuneEditor::activeNotes() const
{
    auto value = [this] (const String& id) { return state.getRawParameterValue (id)->load(); };
    uint16_t custom = 0;
    for (int i = 0; i < 12; ++i) if (value ("note" + String (i)) > 0.5f) custom |= (uint16_t) (1 << i);
    return lntune::scaleMask ((lntune::Scale) (int) value ("scale"), (int) value ("key"), custom);
}

void LNtuneEditor::toggleNote (int index)
{
    // Modifier une note part toujours de ce qui est affiche.
    const auto wanted = (uint16_t) (activeNotes() ^ (1 << index));
    for (int i = 0; i < 12; ++i) setParameter (state, "note" + String (i), (float) ((wanted >> i) & 1));
    setParameter (state, "scale", (float) (int) lntune::Scale::custom);
    refresh();
}

void LNtuneEditor::refresh()
{
    std::array<LNtuneProcessor::TracePoint, 512> fresh;
    for (int n; (n = processor.readTrace (fresh.data(), (int) fresh.size())) > 0;) view.add (fresh.data(), n);

    const auto mask = activeNotes();
    view.setNotes (mask);
    for (int i = 0; i < 12; ++i) notes[(size_t) i]->setToggleState (((mask >> i) & 1) != 0, dontSendNotification);
    const bool low = state.getRawParameterValue ("lowLatency")->load() > 0.5f;
    normalLatency.setToggleState (! low, dontSendNotification);
    lowLatency.setToggleState (low, dontSendNotification);

    level = jmax (processor.inputPeak.exchange (0.0f), level * 0.93f);
    readout.setLevel (level);

    // Le texte change au plus dix fois par seconde, pour rester lisible.
    if (tick++ % 6 != 0) return;
    updateStandalone();
    const auto& h = view.points();
    if (! h.empty() && h.back().shown) { lastVoiced = h.back().seconds; readout.setNote (true, h.back().sung, h.back().tuned); }
    else if (h.empty() || h.back().seconds - lastVoiced > 0.4 || h.back().seconds < lastVoiced) readout.setNote (false, 0, 0);
}

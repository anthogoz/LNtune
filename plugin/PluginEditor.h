// LNtune - AGPL-3.0-only
#pragma once
#include "PluginProcessor.h"
#include "Theme.h"
#include <deque>

/** Reglage numerique : on glisse dans le bloc, double-clic pour saisir une valeur, Alt+clic pour revenir au defaut. */
class ValueBlock final : public juce::Slider
{
public:
    ValueBlock (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& label, const juce::String& tip);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    juce::String getTextFromValue (double) override;
private:
    void finishTyping (bool keep);
    juce::RangedAudioParameter& param;
    std::unique_ptr<juce::TextEditor> typing;
    bool ignoreDrag = false;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

/** Choix dans une liste, meme forme que ValueBlock. */
class ChoiceBlock final : public juce::ComboBox
{
public:
    ChoiceBlock (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& label, const juce::String& tip, const juce::StringArray& items);
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
};

class FlatButton final : public juce::Button
{
public:
    enum class Style { segment, note, link };
    FlatButton (const juce::String& text, Style, const juce::String& tip);
    void paintButton (juce::Graphics&, bool over, bool down) override;
private:
    Style style;
};

/** Hauteur chantee et corrigee des dernieres secondes, sur les notes de la gamme. */
class PitchView final : public juce::Component
{
public:
    static constexpr double seconds = 6.0;
    /** Mesure sur 40 chanteurs : 85 % des segments a la mauvaise octave durent moins, et presque aucune vraie note. */
    static constexpr double shortest = 0.040;
    struct Point : LNtuneProcessor::TracePoint { bool shown = false; };
    void add (const LNtuneProcessor::TracePoint*, int);
    /** Phrase affichee tant qu'aucune voix n'est arrivee. */
    void setHint (const juce::String& h) { if (h != hint) { hint = h; repaint(); } }
    void setNotes (uint16_t mask) { if (mask != notes) { notes = mask; repaint(); } }
    void paint (juce::Graphics&) override;
    const std::deque<Point>& points() const { return history; }
    float lowest() const { return low; }
    float highest() const { return high; }
private:
    void hideGlitches();
    void fitRange();
    std::deque<Point> history;
    uint16_t notes = 0x0fff;
    float low = 59.0f, high = 69.0f;
    juce::String hint { "Sing or play a vocal to see its pitch" };
};

/** Note corrigee en grand, ecarts en cents et niveau d'entree. */
class Readout final : public juce::Component
{
public:
    void setNote (bool active, float sung, float tuned);
    void setLevel (float gain);
    void paint (juce::Graphics&) override;
    static juce::Font noteFont();
    static juce::String describe (float midi);
    juce::String big { "-" }, sungText, tunedText;
private:
    float level = 0;
};

class LNtuneEditor final : public juce::AudioProcessorEditor,
                           private juce::Timer
{
public:
    static constexpr int baseWidth = 760, shortHeight = 420, tallHeight = 612;

    explicit LNtuneEditor (LNtuneProcessor&);
    ~LNtuneEditor() override;
    void paint (juce::Graphics& g) override { g.fillAll (theme::background); }
    void resized() override;
    /** Appele 60 fois par seconde ; public pour les tests. */
    void refresh();
    void setAdvanced (bool);
    bool isAdvanced() const { return advanced; }

    /** Version autonome seulement : ajoute la coupure de l'entree et l'acces a la carte son en bas a droite. */
    struct Standalone
    {
        std::function<bool()> inputOn;
        std::function<void (bool)> setInput;
        std::function<bool()> deviceReady;
        std::function<void()> openSettings;
    };
    void setStandalone (Standalone);

private:
    /** Dessine a taille fixe, puis mis a l'echelle : tout reste proportionnel au redimensionnement. */
    struct Content final : public juce::Component
    {
        explicit Content (LNtuneEditor& e) : editor (e) {}
        void paint (juce::Graphics&) override;
        void resized() override;
        LNtuneEditor& editor;
    };

    void timerCallback() override { refresh(); }
    uint16_t activeNotes() const;
    void toggleNote (int);
    void updateStandalone();
    int contentHeight() const { return advanced ? tallHeight : shortHeight; }

    LNtuneProcessor& processor;
    juce::AudioProcessorValueTreeState& state;
    theme::LookAndFeel look;
    Content content { *this };
    bool advanced = false;

    FlatButton normalLatency, lowLatency, more, inputSwitch, audioSettings;
    PitchView view;
    Readout readout;
    ChoiceBlock key, scale;
    ValueBlock speed, amount;
    std::array<std::unique_ptr<FlatButton>, 12> notes;
    ValueBlock vibDelay, vibRate, vibPitch, vibVolume, vibFormant, formant, mix;
    juce::TooltipWindow tooltips { &content, 600 };

    Standalone standalone;
    double lastVoiced = -1;
    int tick = 0;
    float level = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LNtuneEditor)
};

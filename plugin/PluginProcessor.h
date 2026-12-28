// LNtune - AGPL-3.0-only
#pragma once
#include "lntune/Engine.h"
#include <atomic>
#include <juce_audio_processors/juce_audio_processors.h>

class LNtuneProcessor final : public juce::AudioProcessor,
                              private juce::Timer
{
public:
    LNtuneProcessor();
    ~LNtuneProcessor() override { stopTimer(); }

    void prepareToPlay (double sampleRate, int maximumBlock) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "LNtune"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return state.getParameter ("bypass"); }

    juce::AudioProcessorValueTreeState state;

    // Affichage : le thread audio ecrit, l'interface lit, sans verrou.
    struct TracePoint { double seconds = 0; float sung = 0, tuned = 0; bool voiced = false; };
    int readTrace (TracePoint* dest, int maxPoints) noexcept;
    std::atomic<bool> traceWanted { false };
    std::atomic<float> inputPeak { 0.0f };

private:
    void timerCallback() override { applyLatency(); }
    void applyLatency();
    void pushTrace() noexcept;
    void run (juce::AudioBuffer<float>&, bool bypassed) noexcept;
    lntune::Params readParams (bool bypassed) const noexcept;

    lntune::Engine engine;
    juce::AbstractFifo traceFifo { 4096 };
    std::array<TracePoint, 4096> trace {};
    int64_t traceRead = 0;
    std::atomic<bool> lowLatency { false };   // valeur deja declaree a l'hote

    struct Raw
    {
        std::atomic<float> *key, *scale, *speed, *amount, *formant, *vibDelay, *vibRate, *vibPitch, *vibVolume, *vibFormant,
                           *low, *mix, *bypass;
        std::array<std::atomic<float>*, 12> notes;
    } raw {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LNtuneProcessor)
};

#pragma once

#include <atomic>
#include <juce_audio_processors/juce_audio_processors.h>
#include "DSP/Parameters.h"
#include "DSP/PhaseLockEngine.h"

class PhaseLockSubProcessor : public juce::AudioProcessor,
                              private juce::AsyncUpdater
{
public:
    PhaseLockSubProcessor();
    ~PhaseLockSubProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    PhaseLockSub::PhaseLockEngine& getEngine() noexcept { return engine; }
    const PhaseLockSub::PhaseLockEngine& getEngine() const noexcept { return engine; }

private:
    void handleAsyncUpdate() override;

    juce::AudioProcessorValueTreeState apvts;
    PhaseLockSub::PhaseLockEngine engine;

    std::atomic<float>* crossoverParam = nullptr;
    std::atomic<float>* modeParam      = nullptr;
    std::atomic<float>* lookaheadParam = nullptr;
    std::atomic<float>* slewParam      = nullptr;
    std::atomic<float>* trimParam      = nullptr;
    std::atomic<float>* bypassParam    = nullptr;

    std::atomic<int> pendingLatencySamples { 0 };
    int lastReportedLatency { -1 };
    double currentSampleRate { 48000.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PhaseLockSubProcessor)
};

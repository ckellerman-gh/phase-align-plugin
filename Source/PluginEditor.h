#pragma once

#include <array>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "UI/HelpComponent.h"
#include "UI/LookAndFeel.h"
#include "UI/OscilloscopeComponent.h"
#include "UI/RollingScopeComponent.h"
#include "UI/TelemetryBarComponent.h"

class PhaseLockSubEditor : public juce::AudioProcessorEditor,
                           private juce::Timer
{
public:
    explicit PhaseLockSubEditor(PhaseLockSubProcessor&);
    ~PhaseLockSubEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    enum class ActiveTab
    {
        Analyzer = 0,
        Help     = 1
    };

    void timerCallback() override;
    void setModeIndex(int index);
    void syncModeButtons();
    void setActiveTab(ActiveTab tab);
    void setFrozen(bool shouldFreeze);

    PhaseLockSubProcessor& audioProcessor;
    PhaseLockSub::PhaseLockLookAndFeel lookAndFeel;

    PhaseLockSub::OscilloscopeComponent oscilloscope;
    PhaseLockSub::RollingScopeComponent rollingScope;
    PhaseLockSub::TelemetryBarComponent telemetryBar;
    PhaseLockSub::HelpComponent         helpView;
    PhaseLockSub::ScopeFrame            scopeFrame {};

    ActiveTab activeTab = ActiveTab::Analyzer;
    bool isFrozen       = false;

    juce::TextButton analyzerTabButton { "ANALYZER" };
    juce::TextButton helpTabButton     { "HELP" };
    juce::TextButton freezeButton      { "FREEZE" };

    struct RotaryControl
    {
        juce::Slider slider;
        juce::Label  label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    RotaryControl crossoverCtrl;
    RotaryControl lookaheadCtrl;
    RotaryControl slewCtrl;
    RotaryControl trimCtrl;

    juce::Label modeLabel;
    std::array<juce::TextButton, 3> modeButtons;
    juce::TextButton bypassButton { "BYPASS" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PhaseLockSubEditor)
};

#include "PluginEditor.h"
#include "DSP/Parameters.h"

PhaseLockSubEditor::PhaseLockSubEditor(PhaseLockSubProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    setLookAndFeel(&lookAndFeel);

    addAndMakeVisible(oscilloscope);
    addAndMakeVisible(rollingScope);
    addAndMakeVisible(telemetryBar);
    addChildComponent(helpView);

    analyzerTabButton.setClickingTogglesState(false);
    analyzerTabButton.setColour(juce::TextButton::buttonOnColourId, PhaseLockSub::Palette::accentCyan);
    analyzerTabButton.onClick = [this] { setActiveTab(ActiveTab::Analyzer); };
    addAndMakeVisible(analyzerTabButton);

    helpTabButton.setClickingTogglesState(false);
    helpTabButton.setColour(juce::TextButton::buttonOnColourId, PhaseLockSub::Palette::accentCyan);
    helpTabButton.onClick = [this] { setActiveTab(ActiveTab::Help); };
    addAndMakeVisible(helpTabButton);

    freezeButton.setClickingTogglesState(true);
    freezeButton.setColour(juce::TextButton::buttonOnColourId, PhaseLockSub::Palette::accentAmber);
    freezeButton.onClick = [this] { setFrozen(freezeButton.getToggleState()); };
    addAndMakeVisible(freezeButton);

    auto& apvts = audioProcessor.getAPVTS();

    auto initRotary = [&](RotaryControl& ctrl, const char* paramId, const juce::String& name, const juce::String& suffix)
    {
        ctrl.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        ctrl.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 18);
        ctrl.slider.setTextValueSuffix(suffix);
        addAndMakeVisible(ctrl.slider);

        ctrl.label.setText(name, juce::dontSendNotification);
        ctrl.label.setJustificationType(juce::Justification::centred);
        ctrl.label.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        addAndMakeVisible(ctrl.label);

        ctrl.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, paramId, ctrl.slider);
    };

    initRotary(crossoverCtrl, PhaseLockSub::Params::crossoverId, "CROSSOVER", " Hz");
    initRotary(lookaheadCtrl, PhaseLockSub::Params::lookaheadId, "LOOKAHEAD", " ms");
    initRotary(slewCtrl,      PhaseLockSub::Params::slewId,      "SLEW",      " ms");
    initRotary(trimCtrl,      PhaseLockSub::Params::trimId,      "TRIM",      juce::String::fromUTF8("\xC2\xB0"));

    modeLabel.setText("MODE", juce::dontSendNotification);
    modeLabel.setJustificationType(juce::Justification::centred);
    modeLabel.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    addAndMakeVisible(modeLabel);

    const std::array<const char*, 3> modeNames = { "Latch", "Track", "Manual" };
    for (int i = 0; i < 3; ++i)
    {
        auto& btn = modeButtons[static_cast<size_t>(i)];
        btn.setButtonText(modeNames[static_cast<size_t>(i)]);
        btn.setClickingTogglesState(false);
        btn.setColour(juce::TextButton::buttonOnColourId, PhaseLockSub::Palette::accentCyan);
        btn.onClick = [this, i] { setModeIndex(i); };
        addAndMakeVisible(btn);
    }

    bypassButton.setClickingTogglesState(true);
    bypassButton.setColour(juce::TextButton::buttonOnColourId, PhaseLockSub::Palette::corrRed);
    addAndMakeVisible(bypassButton);
    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvts, PhaseLockSub::Params::bypassId, bypassButton);

    syncModeButtons();
    setActiveTab(ActiveTab::Analyzer);

    setResizable(true, true);
    setResizeLimits(640, 440, 1280, 900);
    setSize(760, 540);

    startTimerHz(30);
}

PhaseLockSubEditor::~PhaseLockSubEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void PhaseLockSubEditor::setActiveTab(ActiveTab tab)
{
    activeTab = tab;
    const bool showAnalyzer = (activeTab == ActiveTab::Analyzer);

    analyzerTabButton.setToggleState(showAnalyzer, juce::dontSendNotification);
    helpTabButton.setToggleState(!showAnalyzer, juce::dontSendNotification);

    oscilloscope.setVisible(showAnalyzer);
    rollingScope.setVisible(showAnalyzer);
    telemetryBar.setVisible(showAnalyzer);
    freezeButton.setVisible(showAnalyzer);
    helpView.setVisible(!showAnalyzer);

    resized();
    repaint();
}

void PhaseLockSubEditor::setFrozen(bool shouldFreeze)
{
    isFrozen = shouldFreeze;
    oscilloscope.setFrozen(isFrozen);
    rollingScope.setFrozen(isFrozen);
}

void PhaseLockSubEditor::setModeIndex(int index)
{
    if (auto* param = audioProcessor.getAPVTS().getParameter(PhaseLockSub::Params::modeId))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(index)));
        param->endChangeGesture();
    }
    syncModeButtons();
}

void PhaseLockSubEditor::syncModeButtons()
{
    int activeIdx = 0;
    if (const auto* raw = audioProcessor.getAPVTS().getRawParameterValue(PhaseLockSub::Params::modeId))
        activeIdx = static_cast<int>(std::lround(raw->load()));

    for (int i = 0; i < 3; ++i)
        modeButtons[static_cast<size_t>(i)].setToggleState(i == activeIdx, juce::dontSendNotification);
}

void PhaseLockSubEditor::timerCallback()
{
    auto& engine = audioProcessor.getEngine();

    // Always drain FIFOs so buffers stay fresh with zero backlog when unfrozen
    PhaseLockSub::ScopeFrame latestFrame {};
    const bool hasNewFrame = engine.getScopeBuffer().pullLatest(latestFrame);
    const int pulledBins   = engine.getRollingScopeBuffer().pullBins([this](const PhaseLockSub::RollingBin& bin)
    {
        if (!isFrozen)
            rollingScope.pushBin(bin);
    });

    if (!isFrozen)
    {
        if (hasNewFrame)
        {
            scopeFrame = latestFrame;
            oscilloscope.setFrame(scopeFrame);
        }
        if (pulledBins > 0)
            rollingScope.finishBatch();
    }

    auto& apvts = audioProcessor.getAPVTS();
    const int modeIdx   = static_cast<int>(std::lround(apvts.getRawParameterValue(PhaseLockSub::Params::modeId)->load()));
    const bool bypassed = apvts.getRawParameterValue(PhaseLockSub::Params::bypassId)->load() >= 0.5f;

    telemetryBar.update(engine.getCorrelation(),
                        engine.getAppliedAngleDeg(),
                        static_cast<PhaseLockSub::TrackingMode>(modeIdx),
                        engine.isGated(),
                        engine.hasSidechain(),
                        bypassed);

    syncModeButtons();
}

void PhaseLockSubEditor::paint(juce::Graphics& g)
{
    g.fillAll(PhaseLockSub::Palette::bgMain);

    // Header text
    auto header = getLocalBounds().reduced(14, 10).removeFromTop(26);
    g.setColour(PhaseLockSub::Palette::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(17.0f, juce::Font::bold)));
    g.drawText("PhaseLockSub", header.removeFromLeft(140), juce::Justification::centredLeft);

    if (getWidth() >= 720)
    {
        g.setColour(PhaseLockSub::Palette::textMuted);
        g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        g.drawText("DYNAMIC LOW-END PHASE ALIGNMENT", header.removeFromLeft(230), juce::Justification::centredLeft);
    }

    // Bottom control strip background panel
    auto bounds = getLocalBounds().reduced(14, 10);
    bounds.removeFromTop(34);
    auto strip = bounds.removeFromBottom(114).toFloat();
    g.setColour(PhaseLockSub::Palette::bgPanel);
    g.fillRoundedRectangle(strip, 6.0f);
    g.setColour(PhaseLockSub::Palette::border);
    g.drawRoundedRectangle(strip.reduced(0.5f), 6.0f, 1.0f);
}

void PhaseLockSubEditor::resized()
{
    auto area = getLocalBounds().reduced(14, 10);

    // Header bar (26 px + 8 px gap)
    auto header = area.removeFromTop(26);
    area.removeFromTop(8);

    helpTabButton.setBounds(header.removeFromRight(66).reduced(2, 1));
    analyzerTabButton.setBounds(header.removeFromRight(80).reduced(2, 1));
    header.removeFromRight(10);
    freezeButton.setBounds(header.removeFromRight(72).reduced(2, 1));

    // Bottom control strip
    auto strip = area.removeFromBottom(114).reduced(10, 8);
    area.removeFromBottom(8);

    if (activeTab == ActiveTab::Help)
    {
        helpView.setBounds(area);
    }
    else
    {
        auto telArea = area.removeFromBottom(42);
        area.removeFromBottom(8);

        const int cycleH = static_cast<int>(static_cast<float>(area.getHeight()) * 0.52f);
        oscilloscope.setBounds(area.removeFromTop(cycleH));
        area.removeFromTop(8);
        rollingScope.setBounds(area);
        telemetryBar.setBounds(telArea);
    }

    // Control strip: 4 rotary knobs on left (~62% width), Mode + Bypass on right
    const int knobsWidth = static_cast<int>(static_cast<float>(strip.getWidth()) * 0.62f);
    auto knobsArea = strip.removeFromLeft(knobsWidth);
    const int knobW = knobsArea.getWidth() / 4;

    auto layoutRotary = [&](RotaryControl& ctrl, juce::Rectangle<int> box)
    {
        ctrl.label.setBounds(box.removeFromTop(16));
        ctrl.slider.setBounds(box);
    };

    layoutRotary(crossoverCtrl, knobsArea.removeFromLeft(knobW));
    layoutRotary(lookaheadCtrl, knobsArea.removeFromLeft(knobW));
    layoutRotary(slewCtrl,      knobsArea.removeFromLeft(knobW));
    layoutRotary(trimCtrl,      knobsArea);

    strip.removeFromLeft(12);

    // Right side: Mode segmented buttons + Bypass button
    auto modeArea = strip.removeFromTop(52);
    modeLabel.setBounds(modeArea.removeFromTop(16));
    modeArea.removeFromTop(4);
    const int segW = modeArea.getWidth() / 3;
    for (int i = 0; i < 3; ++i)
    {
        auto b = (i < 2) ? modeArea.removeFromLeft(segW).reduced(2, 0) : modeArea.reduced(2, 0);
        modeButtons[static_cast<size_t>(i)].setBounds(b);
    }

    strip.removeFromTop(10);
    bypassButton.setBounds(strip.reduced(2, 2));
}

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace PhaseLockSub
{

namespace Palette
{
inline const juce::Colour bgMain       { 0xFF0F1115 };
inline const juce::Colour bgPanel      { 0xFF161A22 };
inline const juce::Colour bgWell       { 0xFF0B0D11 };
inline const juce::Colour border       { 0xFF262C38 };
inline const juce::Colour textPrimary  { 0xFFE5E7EB };
inline const juce::Colour textMuted    { 0xFF9CA3AF };
inline const juce::Colour accentCyan   { 0xFF38BDF8 };
inline const juce::Colour accentAmber  { 0xFFFACC15 };
inline const juce::Colour corrGreen    { 0xFF34D399 };
inline const juce::Colour corrRed      { 0xFFF87171 };
inline const juce::Colour traceGhost   { 0x59E5E7EB }; // ~35% alpha white
} // namespace Palette

class PhaseLockLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PhaseLockLookAndFeel();

    void drawRotarySlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPosProportional,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override;

    void drawButtonBackground(juce::Graphics& g,
                              juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;

    void drawButtonText(juce::Graphics& g,
                        juce::TextButton& button,
                        bool shouldDrawButtonAsHighlighted,
                        bool shouldDrawButtonAsDown) override;
};

} // namespace PhaseLockSub

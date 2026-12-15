#include "LookAndFeel.h"
#include <cmath>

namespace PhaseLockSub
{

PhaseLockLookAndFeel::PhaseLockLookAndFeel()
{
    setColour(juce::Slider::textBoxTextColourId, Palette::textPrimary);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxBackgroundColourId, Palette::bgWell);
    setColour(juce::Label::textColourId, Palette::textMuted);
}

void PhaseLockLookAndFeel::drawRotarySlider(juce::Graphics& g,
                                            int x, int y, int width, int height,
                                            float sliderPosProportional,
                                            float rotaryStartAngle,
                                            float rotaryEndAngle,
                                            juce::Slider& /*slider*/)
{
    const auto bounds  = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                static_cast<float>(width), static_cast<float>(height)).reduced(4.0f);
    const float radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre  = bounds.getCentre();
    const float angle  = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

    // Track arc
    const float arcRadius = radius - 3.0f;
    juce::Path track;
    track.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    g.setColour(Palette::border);
    g.strokePath(track, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Active value arc
    juce::Path valueArc;
    valueArc.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f, rotaryStartAngle, angle, true);
    g.setColour(Palette::accentCyan);
    g.strokePath(valueArc, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Inner dial
    const float dialR = arcRadius - 5.0f;
    g.setColour(Palette::bgPanel);
    g.fillEllipse(centre.x - dialR, centre.y - dialR, dialR * 2.0f, dialR * 2.0f);
    g.setColour(Palette::border);
    g.drawEllipse(centre.x - dialR, centre.y - dialR, dialR * 2.0f, dialR * 2.0f, 1.0f);

    // Pointer tick
    const float innerR = dialR * 0.35f;
    const float outerR = dialR * 0.85f;
    const float sinA   = std::sin(angle);
    const float cosA   = -std::cos(angle);
    g.setColour(Palette::textPrimary);
    g.drawLine(centre.x + innerR * sinA, centre.y + innerR * cosA,
               centre.x + outerR * sinA, centre.y + outerR * cosA, 2.0f);
}

void PhaseLockLookAndFeel::drawButtonBackground(juce::Graphics& g,
                                                juce::Button& button,
                                                const juce::Colour& /*backgroundColour*/,
                                                bool shouldDrawButtonAsHighlighted,
                                                bool /*shouldDrawButtonAsDown*/)
{
    const auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
    const bool isOn   = button.getToggleState();

    juce::Colour fill = Palette::bgWell;
    if (isOn)
        fill = button.findColour(juce::TextButton::buttonOnColourId);
    else if (shouldDrawButtonAsHighlighted)
        fill = Palette::bgPanel.brighter(0.15f);

    g.setColour(fill);
    g.fillRoundedRectangle(bounds, 4.0f);

    g.setColour(isOn ? fill.brighter(0.25f) : Palette::border);
    g.drawRoundedRectangle(bounds, 4.0f, 1.0f);
}

void PhaseLockLookAndFeel::drawButtonText(juce::Graphics& g,
                                          juce::TextButton& button,
                                          bool /*shouldDrawButtonAsHighlighted*/,
                                          bool /*shouldDrawButtonAsDown*/)
{
    const bool isOn = button.getToggleState();
    g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    g.setColour(isOn ? Palette::bgMain : Palette::textPrimary);
    g.drawFittedText(button.getButtonText(), button.getLocalBounds(), juce::Justification::centred, 1);
}

} // namespace PhaseLockSub

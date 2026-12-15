#include "TelemetryBarComponent.h"
#include "LookAndFeel.h"
#include <algorithm>
#include <cmath>

namespace PhaseLockSub
{

void TelemetryBarComponent::update(float newCorrelation,
                                   float newAngleDeg,
                                   TrackingMode newMode,
                                   bool newGated,
                                   bool newHasSidechain,
                                   bool newBypassed)
{
    correlation  = std::clamp(newCorrelation, -1.0f, 1.0f);
    angleDeg     = newAngleDeg;
    mode         = newMode;
    isGated      = newGated;
    hasSidechain = newHasSidechain;
    isBypassed   = newBypassed;
    repaint();
}

void TelemetryBarComponent::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(Palette::bgPanel);
    g.fillRoundedRectangle(bounds, 6.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, 1.0f);

    auto area = bounds.reduced(12.0f, 6.0f);

    // Right section: Angle readout + Status badge
    auto rightBox = area.removeFromRight(220.0f);
    auto badgeBox = rightBox.removeFromRight(74.0f).reduced(0.0f, 4.0f);

    juce::String badgeText = "LOCKED";
    juce::Colour badgeCol  = Palette::corrGreen;
    if (isBypassed)
    {
        badgeText = "BYPASS";
        badgeCol  = Palette::textMuted;
    }
    else if (mode == TrackingMode::Manual)
    {
        badgeText = "MANUAL";
        badgeCol  = Palette::accentCyan;
    }
    else if (!hasSidechain)
    {
        badgeText = "NO SC";
        badgeCol  = Palette::corrRed;
    }
    else if (isGated)
    {
        badgeText = "GATED";
        badgeCol  = Palette::textMuted;
    }
    else if (mode == TrackingMode::Track)
    {
        badgeText = "TRACK";
        badgeCol  = Palette::accentCyan;
    }

    g.setColour(badgeCol.withAlpha(0.18f));
    g.fillRoundedRectangle(badgeBox, 4.0f);
    g.setColour(badgeCol.withAlpha(0.65f));
    g.drawRoundedRectangle(badgeBox, 4.0f, 1.0f);
    g.setColour(badgeCol);
    g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    g.drawText(badgeText, badgeBox, juce::Justification::centred);

    // Angle readout
    const juce::String sign = (angleDeg >= 0.05f) ? "+" : "";
    const juce::String angleStr = sign + juce::String(angleDeg, 1) + juce::String::fromUTF8("\xC2\xB0");
    g.setColour(Palette::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 18.0f, juce::Font::bold)));
    g.drawText(angleStr, rightBox.reduced(4.0f, 0.0f), juce::Justification::centredRight);

    // Left/Center section: Phase Correlation Meter
    g.setColour(Palette::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    auto labelBox = area.removeFromLeft(118.0f);
    g.drawText("CORRELATION", labelBox, juce::Justification::centredLeft);

    auto corrValBox = area.removeFromRight(56.0f);
    const juce::String corrSign = (correlation >= 0.005f) ? "+" : "";
    g.setColour(correlation >= 0.0f ? Palette::corrGreen : Palette::corrRed);
    g.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::bold)));
    g.drawText(corrSign + juce::String(correlation, 2), corrValBox, juce::Justification::centredRight);

    auto meterBox = area.reduced(8.0f, 8.0f);
    g.setColour(Palette::bgWell);
    g.fillRoundedRectangle(meterBox, 3.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(meterBox, 3.0f, 1.0f);

    const float midX = meterBox.getCentreX();
    const float halfW = meterBox.getWidth() * 0.5f;
    if (std::abs(correlation) > 0.005f)
    {
        const float fillW = std::abs(correlation) * halfW;
        const float fillX = (correlation >= 0.0f) ? midX : (midX - fillW);
        g.setColour(correlation >= 0.0f ? Palette::corrGreen : Palette::corrRed);
        g.fillRoundedRectangle(fillX, meterBox.getY() + 1.5f, fillW, meterBox.getHeight() - 3.0f, 2.0f);
    }

    // Center tick
    g.setColour(Palette::textPrimary.withAlpha(0.6f));
    g.drawVerticalLine(static_cast<int>(midX), meterBox.getY(), meterBox.getBottom());
}

} // namespace PhaseLockSub

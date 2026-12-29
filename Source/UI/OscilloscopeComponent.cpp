#include "OscilloscopeComponent.h"
#include "LookAndFeel.h"
#include <algorithm>
#include <cmath>

namespace PhaseLockSub
{

void OscilloscopeComponent::setFrame(const ScopeFrame& newFrame)
{
    frame = newFrame;

    float framePeak = 0.0f;
    for (int i = 0; i < kScopePoints; ++i)
    {
        framePeak = std::max(framePeak, std::abs(frame.preLow[static_cast<size_t>(i)]));
        framePeak = std::max(framePeak, std::abs(frame.postLow[static_cast<size_t>(i)]));
        framePeak = std::max(framePeak, std::abs(frame.composite[static_cast<size_t>(i)]));
    }

    const float targetPeak = std::max(0.25f, framePeak * 1.12f);
    displayPeak += 0.35f * (targetPeak - displayPeak);
    repaint();
}

void OscilloscopeComponent::setFrozen(bool shouldFreeze)
{
    if (frozen != shouldFreeze)
    {
        frozen = shouldFreeze;
        repaint();
    }
}

void OscilloscopeComponent::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    // Panel background & hairline border
    g.setColour(Palette::bgWell);
    g.fillRoundedRectangle(bounds, 6.0f);
    g.setColour(frozen ? Palette::accentAmber.withAlpha(0.65f) : Palette::border);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, frozen ? 1.4f : 1.0f);

    const auto plot = bounds.reduced(8.0f, 8.0f);
    const float midY = plot.getCentreY();
    const float halfH = plot.getHeight() * 0.46f;

    // Subtle vertical time grid
    g.setColour(Palette::border.withAlpha(0.45f));
    for (int i = 1; i < 8; ++i)
    {
        const float gx = plot.getX() + plot.getWidth() * (static_cast<float>(i) / 8.0f);
        g.drawVerticalLine(static_cast<int>(gx), plot.getY(), plot.getBottom());
    }

    // Center zero-line
    g.setColour(Palette::border);
    g.drawHorizontalLine(static_cast<int>(midY), plot.getX(), plot.getRight());

    // Trigger marker at 12.5% (64 / 512)
    const float trigX = plot.getX() + plot.getWidth() * (static_cast<float>(kPreTriggerPoints) / static_cast<float>(kScopePoints - 1));
    g.setColour(frame.kickTriggered ? Palette::accentAmber.withAlpha(0.45f) : Palette::border.withAlpha(0.75f));
    g.drawVerticalLine(static_cast<int>(trigX), plot.getY(), plot.getBottom());

    auto buildPath = [&](const std::array<float, kScopePoints>& data)
    {
        juce::Path p;
        const float invScale = 1.0f / std::max(0.1f, displayPeak);
        for (int i = 0; i < kScopePoints; ++i)
        {
            const float normX = static_cast<float>(i) / static_cast<float>(kScopePoints - 1);
            const float x = plot.getX() + normX * plot.getWidth();
            const float v = std::clamp(data[static_cast<size_t>(i)] * invScale, -1.0f, 1.0f);
            const float y = midY - v * halfH;
            if (i == 0)
                p.startNewSubPath(x, y);
            else
                p.lineTo(x, y);
        }
        return p;
    };

    // 1. Pre-Aligned Main Low (ghosted)
    g.setColour(Palette::traceGhost);
    g.strokePath(buildPath(frame.preLow), juce::PathStrokeType(1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // 2. Post-Aligned Main Low (accent cyan)
    g.setColour(Palette::accentCyan);
    g.strokePath(buildPath(frame.postLow), juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // 3. Composite Kick + Post-Aligned Sub (bright amber highlight)
    g.setColour(Palette::accentAmber);
    g.strokePath(buildPath(frame.composite), juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Top-left title & frozen badge
    const float legY = plot.getY() + 2.0f;
    g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    g.setColour(Palette::textMuted);
    g.drawText("CYCLE SCOPE (48 ms)", static_cast<int>(plot.getX() + 4.0f), static_cast<int>(legY),
               140, 14, juce::Justification::centredLeft);

    if (frozen)
    {
        const juce::Rectangle<float> pill(plot.getX() + 146.0f, legY + 0.5f, 54.0f, 13.0f);
        g.setColour(Palette::accentAmber.withAlpha(0.18f));
        g.fillRoundedRectangle(pill, 3.0f);
        g.setColour(Palette::accentAmber.withAlpha(0.75f));
        g.drawRoundedRectangle(pill, 3.0f, 1.0f);
        g.setColour(Palette::accentAmber);
        g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
        g.drawText("FROZEN", pill, juce::Justification::centred);
    }

    // Top-right legend
    g.setFont(juce::Font(juce::FontOptions(11.0f)));
    float legX = plot.getRight() - 8.0f;

    auto drawLegendItem = [&](const juce::String& label, juce::Colour col)
    {
        const float textW = 86.0f;
        legX -= textW;
        g.setColour(col);
        g.fillRoundedRectangle(legX, legY + 5.0f, 10.0f, 3.0f, 1.5f);
        g.setColour(Palette::textMuted);
        g.drawText(label, static_cast<int>(legX + 14.0f), static_cast<int>(legY),
                   static_cast<int>(textW - 14.0f), 14, juce::Justification::centredLeft);
        legX -= 8.0f;
    };

    drawLegendItem("Kick + Sub", Palette::accentAmber);
    drawLegendItem("Aligned Sub", Palette::accentCyan);
    drawLegendItem("Pre-Sub", Palette::traceGhost.withAlpha(0.7f));
}

} // namespace PhaseLockSub

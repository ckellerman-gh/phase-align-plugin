#include "RollingScopeComponent.h"
#include "LookAndFeel.h"
#include <algorithm>
#include <cmath>

namespace PhaseLockSub
{

void RollingScopeComponent::pushBin(const RollingBin& bin)
{
    history[static_cast<size_t>(writeIndex)] = bin;
    writeIndex = (writeIndex + 1) % kRollingHistoryBins;
}

void RollingScopeComponent::finishBatch()
{
    float peak = 0.0f;
    for (const auto& bin : history)
    {
        peak = std::max(peak, std::max(std::abs(bin.preMin), std::abs(bin.preMax)));
        peak = std::max(peak, std::max(std::abs(bin.postMin), std::abs(bin.postMax)));
        peak = std::max(peak, std::max(std::abs(bin.compMin), std::abs(bin.compMax)));
    }

    const float targetPeak = std::max(0.25f, peak * 1.12f);
    displayPeak += 0.25f * (targetPeak - displayPeak);
    repaint();
}

void RollingScopeComponent::setFrozen(bool shouldFreeze)
{
    if (frozen != shouldFreeze)
    {
        frozen = shouldFreeze;
        repaint();
    }
}

void RollingScopeComponent::reset()
{
    history.fill(RollingBin {});
    writeIndex  = 0;
    displayPeak = 0.25f;
    repaint();
}

void RollingScopeComponent::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    g.setColour(Palette::bgWell);
    g.fillRoundedRectangle(bounds, 6.0f);
    g.setColour(frozen ? Palette::accentAmber.withAlpha(0.65f) : Palette::border);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, frozen ? 1.4f : 1.0f);

    const auto plot   = bounds.reduced(8.0f, 8.0f);
    const float midY  = plot.getCentreY();
    const float halfH = plot.getHeight() * 0.44f;

    // 6 divisions = 0.25 s intervals across 1.5 s
    g.setColour(Palette::border.withAlpha(0.45f));
    for (int i = 1; i < 6; ++i)
    {
        const float gx = plot.getX() + plot.getWidth() * (static_cast<float>(i) / 6.0f);
        g.drawVerticalLine(static_cast<int>(gx), plot.getY(), plot.getBottom());
    }

    // Center zero-line
    g.setColour(Palette::border);
    g.drawHorizontalLine(static_cast<int>(midY), plot.getX(), plot.getRight());

    const float invScale = 1.0f / std::max(0.1f, displayPeak);

    auto binX = [&](int i) -> float
    {
        return plot.getX() + (static_cast<float>(i) / static_cast<float>(kRollingHistoryBins - 1)) * plot.getWidth();
    };

    auto valY = [&](float v) -> float
    {
        const float clamped = std::clamp(v * invScale, -1.0f, 1.0f);
        return midY - clamped * halfH;
    };

    // Kick onset markers across scrolling history
    g.setColour(Palette::accentAmber.withAlpha(0.28f));
    for (int i = 0; i < kRollingHistoryBins; ++i)
    {
        const auto& bin = history[static_cast<size_t>((writeIndex + i) % kRollingHistoryBins)];
        if (bin.kickMarker)
            g.drawVerticalLine(static_cast<int>(binX(i)), plot.getY() + 16.0f, plot.getBottom());
    }

    auto drawEnvelopeTrace = [&](auto getMin, auto getMax, juce::Colour col, float fillAlpha, float strokeAlpha, float strokeWidth)
    {
        juce::Path band;
        juce::Path upper;
        juce::Path lower;

        for (int i = 0; i < kRollingHistoryBins; ++i)
        {
            const auto& bin = history[static_cast<size_t>((writeIndex + i) % kRollingHistoryBins)];
            const float x    = binX(i);
            const float yMax = valY(getMax(bin));
            const float yMin = valY(getMin(bin));

            if (i == 0)
            {
                band.startNewSubPath(x, yMax);
                upper.startNewSubPath(x, yMax);
                lower.startNewSubPath(x, yMin);
            }
            else
            {
                band.lineTo(x, yMax);
                upper.lineTo(x, yMax);
                lower.lineTo(x, yMin);
            }
        }

        for (int i = kRollingHistoryBins - 1; i >= 0; --i)
        {
            const auto& bin = history[static_cast<size_t>((writeIndex + i) % kRollingHistoryBins)];
            band.lineTo(binX(i), valY(getMin(bin)));
        }
        band.closeSubPath();

        g.setColour(col.withAlpha(fillAlpha));
        g.fillPath(band);

        g.setColour(col.withAlpha(strokeAlpha));
        g.strokePath(upper, juce::PathStrokeType(strokeWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.strokePath(lower, juce::PathStrokeType(strokeWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };

    // 1. Pre-Aligned Main Low (ghosted)
    drawEnvelopeTrace([](const RollingBin& b) { return b.preMin; },
                      [](const RollingBin& b) { return b.preMax; },
                      Palette::textPrimary, 0.10f, 0.35f, 1.0f);

    // 2. Post-Aligned Main Low (accent cyan)
    drawEnvelopeTrace([](const RollingBin& b) { return b.postMin; },
                      [](const RollingBin& b) { return b.postMax; },
                      Palette::accentCyan, 0.18f, 0.85f, 1.2f);

    // 3. Composite Kick + Post-Aligned Sub (amber highlight)
    drawEnvelopeTrace([](const RollingBin& b) { return b.compMin; },
                      [](const RollingBin& b) { return b.compMax; },
                      Palette::accentAmber, 0.22f, 0.95f, 1.4f);

    // Top-left title & frozen badge
    const float legY = plot.getY() + 2.0f;
    g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    g.setColour(Palette::textMuted);
    g.drawText("ROLLING SCOPE (1.5 s)", static_cast<int>(plot.getX() + 4.0f), static_cast<int>(legY),
               144, 14, juce::Justification::centredLeft);

    if (frozen)
    {
        const juce::Rectangle<float> pill(plot.getX() + 150.0f, legY + 0.5f, 54.0f, 13.0f);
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

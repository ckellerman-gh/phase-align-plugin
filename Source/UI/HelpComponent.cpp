#include "HelpComponent.h"
#include "LookAndFeel.h"

namespace PhaseLockSub
{

namespace
{
struct HelpEntry
{
    juce::String title;
    juce::String range;
    juce::String description;
};

struct HelpSection
{
    juce::String heading;
    std::vector<HelpEntry> entries;
};

std::vector<HelpSection> buildHelpSections()
{
    return {
        {
            "SIGNAL FLOW & LOGIC PRO ROUTING",
            {
                {
                    "Sidechain Kick Input",
                    "Stereo / Mono Aux",
                    "Route your Kick track into PhaseLockSub's Sidechain input (top-right Sidechain menu in Logic Pro). "
                    "The plugin splits your Bass/Sub track with a 24 dB/oct Linkwitz-Riley crossover, rotates only the sub band "
                    "below Crossover using a 7-stage elliptic Hilbert network, and passes the upper bass through a phase-matched "
                    "all-pass branch so the two bands re-sum flat with zero comb filtering."
                }
            }
        },
        {
            "CONTROLS REFERENCE",
            {
                {
                    "CROSSOVER",
                    "50 - 250 Hz (Default: 120 Hz)",
                    "Sets the 4th-order Linkwitz-Riley (24 dB/oct) split frequency. Frequencies below Crossover are phase-rotated "
                    "to lock with the sidechain kick; frequencies above pass through a phase-matched path without rotation."
                },
                {
                    "LOOKAHEAD",
                    "0 - 15 ms (Default: 8 ms)",
                    "Delays the main audio path while analyzing incoming kick and sub energy ahead of time, allowing phase slewing "
                    "to begin before the transient arrives. Exact integer sample latency is reported to the host (PDC)."
                },
                {
                    "SLEW",
                    "5 - 100 ms (Default: 20 ms)",
                    "Controls how quickly the applied phase angle transitions toward the target angle along the shortest circular path. "
                    "Slower values prevent audible pitch wobble; faster values react more tightly to rapid pitch changes."
                },
                {
                    "TRIM",
                    "-180 deg to +180 deg (Default: 0 deg)",
                    "Manual phase offset. In Latch and Track modes, Trim adds a fine offset on top of the detected alignment angle. "
                    "In Manual mode, Trim sets the exact rotation angle directly."
                },
                {
                    "MODE (Latch / Track / Manual)",
                    "Default: Latch",
                    "Latch: Detects each sidechain kick onset, measures phase error over the 18 ms kick body window, and holds that "
                    "angle steady until the next kick hit (prevents FM pitch-wobble on sustained bass notes).\n"
                    "Track: Continuously tracks phase error for gliding 808s or pitch-bending subs.\n"
                    "Manual: Disables automatic detection and rotates strictly by the Trim parameter."
                },
                {
                    "BYPASS",
                    "Off / On",
                    "Latency-compensated 5 ms crossfade between the processed signal and the delay-matched dry signal for click-free A/B comparison."
                }
            }
        },
        {
            "ANALYZERS, FREEZE & TELEMETRY",
            {
                {
                    "CYCLE SCOPE (48 ms)",
                    "Kick-Triggered",
                    "Triggers on sidechain kick onset (marked by the vertical trigger line at 12.5%) and overlays three traces: "
                    "Pre-Sub (ghosted), Aligned Sub (cyan), and Kick + Sub Sum (amber). Falls back to free-run when no sidechain is present."
                },
                {
                    "ROLLING SCOPE (1.5 s)",
                    "Continuous Envelope",
                    "Scrolls a 1.5-second min/max waveform envelope (2.5 ms/bin) beneath the cycle scope so you can inspect alignment "
                    "stability across multiple beats and kick transients (marked by vertical amber ticks)."
                },
                {
                    "FREEZE",
                    "UI Inspection Toggle",
                    "Freezes both oscilloscopes in place for close visual inspection while audio processing and telemetry continue running."
                },
                {
                    "TELEMETRY BAR",
                    "Correlation / Angle / Status",
                    "Shows live low-band phase correlation (-1.0 red to +1.0 green), the currently applied rotation angle, and status: "
                    "LOCKED (Latch active), TRACK (Track active), MANUAL, GATED (signal below -48 dBFS), NO SC (no sidechain), or BYPASS."
                }
            }
        }
    };
}
} // namespace

class HelpComponent::ContentComponent : public juce::Component
{
public:
    ContentComponent() : sections(buildHelpSections()) {}

    int calculateHeightForWidth(int width) const
    {
        const float cardW = static_cast<float>(std::max(200, width - 16));
        const float innerW = cardW - 24.0f;
        float y = 8.0f;

        for (const auto& sec : sections)
        {
            y += 22.0f; // Section heading
            for (const auto& entry : sec.entries)
            {
                juce::AttributedString as;
                as.setWordWrap(juce::AttributedString::WordWrap::byWord);
                as.setLineSpacing(2.0f);
                as.append(entry.description, juce::Font(juce::FontOptions(12.0f)), Palette::textPrimary);

                juce::TextLayout tl;
                tl.createLayout(as, innerW);
                y += 22.0f + tl.getHeight() + 14.0f;
            }
            y += 6.0f;
        }
        return static_cast<int>(std::ceil(y)) + 8;
    }

    void paint(juce::Graphics& g) override
    {
        const float cardX  = 8.0f;
        const float cardW  = static_cast<float>(std::max(200, getWidth() - 16));
        const float innerW = cardW - 24.0f;
        float y = 8.0f;

        for (const auto& sec : sections)
        {
            g.setColour(Palette::accentCyan);
            g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
            g.drawText(sec.heading, static_cast<int>(cardX + 2.0f), static_cast<int>(y),
                       static_cast<int>(cardW), 18, juce::Justification::centredLeft);
            y += 22.0f;

            for (const auto& entry : sec.entries)
            {
                juce::AttributedString as;
                as.setWordWrap(juce::AttributedString::WordWrap::byWord);
                as.setLineSpacing(2.0f);
                as.append(entry.description, juce::Font(juce::FontOptions(12.0f)), Palette::textMuted);

                juce::TextLayout tl;
                tl.createLayout(as, innerW);

                const float cardH = 22.0f + tl.getHeight() + 10.0f;
                const juce::Rectangle<float> card(cardX, y, cardW, cardH);

                g.setColour(Palette::bgPanel);
                g.fillRoundedRectangle(card, 5.0f);
                g.setColour(Palette::border);
                g.drawRoundedRectangle(card.reduced(0.5f), 5.0f, 1.0f);

                g.setColour(Palette::textPrimary);
                g.setFont(juce::Font(juce::FontOptions(12.5f, juce::Font::bold)));
                g.drawText(entry.title, static_cast<int>(cardX + 12.0f), static_cast<int>(y + 6.0f),
                           static_cast<int>(innerW * 0.55f), 16, juce::Justification::centredLeft);

                g.setColour(Palette::accentAmber.withAlpha(0.9f));
                g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
                g.drawText(entry.range, static_cast<int>(cardX + 12.0f + innerW * 0.55f), static_cast<int>(y + 6.0f),
                           static_cast<int>(innerW * 0.45f), 16, juce::Justification::centredRight);

                tl.draw(g, juce::Rectangle<float>(cardX + 12.0f, y + 24.0f, innerW, tl.getHeight() + 2.0f));

                y += cardH + 4.0f;
            }
            y += 6.0f;
        }
    }

private:
    std::vector<HelpSection> sections;
};

HelpComponent::HelpComponent()
    : content(std::make_unique<ContentComponent>())
{
    viewport.setViewedComponent(content.get(), false);
    viewport.setScrollBarsShown(true, false);
    addAndMakeVisible(viewport);
}

HelpComponent::~HelpComponent() = default;

void HelpComponent::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(Palette::bgWell);
    g.fillRoundedRectangle(bounds, 6.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, 1.0f);
}

void HelpComponent::resized()
{
    auto area = getLocalBounds().reduced(2);
    viewport.setBounds(area);

    const int contentW = std::max(200, area.getWidth() - viewport.getScrollBarThickness());
    const int contentH = content->calculateHeightForWidth(contentW);
    content->setSize(contentW, contentH);
}

} // namespace PhaseLockSub

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../DSP/Parameters.h"

namespace PhaseLockSub
{

class TelemetryBarComponent : public juce::Component
{
public:
    TelemetryBarComponent() = default;

    void update(float newCorrelation,
                float newAngleDeg,
                TrackingMode newMode,
                bool newGated,
                bool newHasSidechain,
                bool newBypassed);

    void paint(juce::Graphics& g) override;

private:
    float correlation = 0.0f;
    float angleDeg    = 0.0f;
    TrackingMode mode = TrackingMode::Latch;
    bool isGated      = true;
    bool hasSidechain = false;
    bool isBypassed   = false;
};

} // namespace PhaseLockSub

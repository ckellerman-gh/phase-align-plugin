#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "ScopeBuffer.h"

namespace PhaseLockSub
{

class OscilloscopeComponent : public juce::Component
{
public:
    OscilloscopeComponent() = default;

    void setFrame(const ScopeFrame& newFrame);
    void setFrozen(bool shouldFreeze);
    void paint(juce::Graphics& g) override;

private:
    ScopeFrame frame {};
    float displayPeak = 0.25f;
    bool frozen = false;
};

} // namespace PhaseLockSub

#pragma once

#include <array>
#include <juce_gui_basics/juce_gui_basics.h>
#include "RollingScopeBuffer.h"

namespace PhaseLockSub
{

class RollingScopeComponent : public juce::Component
{
public:
    RollingScopeComponent() = default;

    void pushBin(const RollingBin& bin);
    void finishBatch();
    void setFrozen(bool shouldFreeze);
    void reset();

    void paint(juce::Graphics& g) override;

private:
    std::array<RollingBin, kRollingHistoryBins> history {};
    int writeIndex    = 0;
    float displayPeak = 0.25f;
    bool frozen       = false;
};

} // namespace PhaseLockSub

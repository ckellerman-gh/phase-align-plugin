#pragma once

#include <memory>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace PhaseLockSub
{

class HelpComponent : public juce::Component
{
public:
    HelpComponent();
    ~HelpComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class ContentComponent;

    juce::Viewport viewport;
    std::unique_ptr<ContentComponent> content;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HelpComponent)
};

} // namespace PhaseLockSub

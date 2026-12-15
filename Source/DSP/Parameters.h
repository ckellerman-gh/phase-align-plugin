#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace PhaseLockSub
{

enum class TrackingMode : int
{
    Latch  = 0,
    Track  = 1,
    Manual = 2
};

namespace Params
{
inline constexpr const char* crossoverId = "crossover";
inline constexpr const char* modeId      = "mode";
inline constexpr const char* lookaheadId = "lookahead";
inline constexpr const char* slewId      = "slew";
inline constexpr const char* trimId      = "trim";
inline constexpr const char* bypassId    = "bypass";
} // namespace Params

inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ Params::crossoverId, 1 },
        "Crossover",
        juce::NormalisableRange<float>(50.0f, 250.0f, 0.1f, 0.5f),
        120.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ Params::modeId, 1 },
        "Mode",
        juce::StringArray{ "Latch", "Track", "Manual" },
        0));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ Params::lookaheadId, 1 },
        "Lookahead",
        juce::NormalisableRange<float>(0.0f, 15.0f, 0.1f, 1.0f),
        8.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ Params::slewId, 1 },
        "Slew",
        juce::NormalisableRange<float>(5.0f, 100.0f, 0.1f, 0.5f),
        20.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ Params::trimId, 1 },
        "Trim",
        juce::NormalisableRange<float>(-180.0f, 180.0f, 0.1f, 1.0f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("deg")));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ Params::bypassId, 1 },
        "Bypass",
        false));

    return { params.begin(), params.end() };
}

} // namespace PhaseLockSub

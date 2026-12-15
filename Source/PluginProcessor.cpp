#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

PhaseLockSubProcessor::PhaseLockSubProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)
                         .withInput("Sidechain", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "Parameters", PhaseLockSub::createParameterLayout())
{
    crossoverParam = apvts.getRawParameterValue(PhaseLockSub::Params::crossoverId);
    modeParam      = apvts.getRawParameterValue(PhaseLockSub::Params::modeId);
    lookaheadParam = apvts.getRawParameterValue(PhaseLockSub::Params::lookaheadId);
    slewParam      = apvts.getRawParameterValue(PhaseLockSub::Params::slewId);
    trimParam      = apvts.getRawParameterValue(PhaseLockSub::Params::trimId);
    bypassParam    = apvts.getRawParameterValue(PhaseLockSub::Params::bypassId);
}

void PhaseLockSubProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    engine.prepare(currentSampleRate, std::max(1, samplesPerBlock));

    const float lookaheadMs = lookaheadParam != nullptr ? lookaheadParam->load() : 8.0f;
    const int latency = static_cast<int>(std::lround(static_cast<double>(lookaheadMs) * 0.001 * currentSampleRate));
    pendingLatencySamples.store(latency, std::memory_order_relaxed);
    lastReportedLatency = latency;
    setLatencySamples(latency);
}

void PhaseLockSubProcessor::releaseResources()
{
    engine.reset();
}

bool PhaseLockSubProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto mainIn  = layouts.getMainInputChannelSet();
    const auto mainOut = layouts.getMainOutputChannelSet();

    if (mainIn != juce::AudioChannelSet::stereo() || mainOut != juce::AudioChannelSet::stereo())
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        const auto& sc = layouts.inputBuses.getReference(1);
        if (sc != juce::AudioChannelSet::disabled()
            && sc != juce::AudioChannelSet::mono()
            && sc != juce::AudioChannelSet::stereo())
        {
            return false;
        }
    }

    return true;
}

void PhaseLockSubProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& /*midiMessages*/)
{
    juce::ScopedNoDenormals noDenormals;

    const auto totalNumInputChannels  = getTotalNumInputChannels();
    const auto totalNumOutputChannels = getTotalNumOutputChannels();

    for (int i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear(i, 0, buffer.getNumSamples());

    const float lookaheadMs = lookaheadParam->load();
    const int desiredLatency = static_cast<int>(std::lround(static_cast<double>(lookaheadMs) * 0.001 * currentSampleRate));
    if (desiredLatency != lastReportedLatency)
    {
        lastReportedLatency = desiredLatency;
        pendingLatencySamples.store(desiredLatency, std::memory_order_release);
        triggerAsyncUpdate();
    }

    auto mainBus = getBusBuffer(buffer, true, 0);
    const bool hasSidechain = getBusCount(true) > 1
                              && getBus(true, 1)->isEnabled()
                              && getChannelCountOfBus(true, 1) > 0;
    juce::AudioBuffer<float> scBus;
    if (hasSidechain)
        scBus = getBusBuffer(buffer, true, 1);

    PhaseLockSub::EngineParams params;
    params.crossoverHz = crossoverParam->load();
    params.mode        = static_cast<PhaseLockSub::TrackingMode>(static_cast<int>(modeParam->load()));
    params.lookaheadMs = lookaheadMs;
    params.slewMs      = slewParam->load();
    params.trimDeg     = trimParam->load();
    params.bypassed    = bypassParam->load() >= 0.5f;

    engine.process(mainBus, hasSidechain ? &scBus : nullptr, params);
}

void PhaseLockSubProcessor::handleAsyncUpdate()
{
    setLatencySamples(pendingLatencySamples.load(std::memory_order_acquire));
}

juce::AudioProcessorParameter* PhaseLockSubProcessor::getBypassParameter() const
{
    return apvts.getParameter(PhaseLockSub::Params::bypassId);
}

void PhaseLockSubProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void PhaseLockSubProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*xmlState));
}

juce::AudioProcessorEditor* PhaseLockSubProcessor::createEditor()
{
    return new PhaseLockSubEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PhaseLockSubProcessor();
}

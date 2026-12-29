#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include "HilbertNetwork.h"
#include "LookaheadDelay.h"
#include "Parameters.h"
#include "PhaseDetector.h"
#include "../UI/ScopeBuffer.h"
#include "../UI/RollingScopeBuffer.h"

namespace PhaseLockSub
{

struct EngineParams
{
    float crossoverHz = 120.0f;
    TrackingMode mode = TrackingMode::Latch;
    float lookaheadMs = 8.0f;
    float slewMs      = 20.0f;
    float trimDeg     = 0.0f;
    bool bypassed     = false;
};

/**
    Core real-time DSP engine for PhaseLockSub.
    100% lock-free and allocation-free inside processBlock().
*/
class PhaseLockEngine
{
public:
    void prepare(double newSampleRate, int maxBlockSize)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;

        juce::dsp::ProcessSpec stereoSpec { sampleRate, static_cast<juce::uint32>(maxBlockSize), 2 };
        juce::dsp::ProcessSpec monoSpec   { sampleRate, static_cast<juce::uint32>(maxBlockSize), 1 };

        mainCrossover.prepare(stereoSpec);
        mainCrossover.setCutoffFrequency(120.0f);

        sidechainLowFilter.prepare(monoSpec);
        sidechainLowFilter.setType(juce::dsp::LinkwitzRileyFilterType::lowpass);
        sidechainLowFilter.setCutoffFrequency(120.0f);

        lookaheadDelay.prepare(sampleRate, 15.0);
        detector.prepare(sampleRate);
        scopeBuffer.prepare(sampleRate);
        rollingScopeBuffer.prepare(sampleRate);

        crossoverSmoothed.reset(sampleRate, 0.02);
        crossoverSmoothed.setCurrentAndTargetValue(120.0f);

        bypassSmoothed.reset(sampleRate, 0.005);
        bypassSmoothed.setCurrentAndTargetValue(0.0f);

        alphaCorr = 1.0 - std::exp(-1.0 / (0.050 * sampleRate)); // 50 ms correlation meter

        reset();
    }

    void reset() noexcept
    {
        mainCrossover.reset();
        sidechainLowFilter.reset();

        for (auto& h : mainLowHilbert)
            h.reset();
        for (auto& m : mainHighMatcher)
            m.reset();
        sidechainHilbert.reset();

        lookaheadDelay.reset();
        detector.reset();
        scopeBuffer.reset();
        rollingScopeBuffer.reset();

        corrNum  = 0.0;
        corrDenK = 0.0;
        corrDenS = 0.0;

        appliedAngleDeg.store(0.0f, std::memory_order_relaxed);
        correlationTelemetry.store(0.0f, std::memory_order_relaxed);
        gatedTelemetry.store(true, std::memory_order_relaxed);
    }

    void process(juce::AudioBuffer<float>& mainBuffer,
                 const juce::AudioBuffer<float>* sidechainBuffer,
                 const EngineParams& params) noexcept
    {
        const int numSamples  = mainBuffer.getNumSamples();
        const int numChannels = juce::jmin(2, mainBuffer.getNumChannels());
        if (numSamples <= 0 || numChannels <= 0)
            return;

        const float clampedXover = juce::jlimit(50.0f, 250.0f, params.crossoverHz);
        crossoverSmoothed.setTargetValue(clampedXover);
        bypassSmoothed.setTargetValue(params.bypassed ? 1.0f : 0.0f);

        const int delaySamples = static_cast<int>(
            std::lround(static_cast<double>(juce::jlimit(0.0f, 15.0f, params.lookaheadMs)) * 0.001 * sampleRate));
        lookaheadDelay.setDelaySamples(delaySamples);

        const double trimRad = static_cast<double>(params.trimDeg) * (PhaseDetector::kPi / 180.0);

        const int scChannels = (sidechainBuffer != nullptr) ? sidechainBuffer->getNumChannels() : 0;
        const bool hasSc = scChannels > 0;
        hasSidechainTelemetry.store(hasSc, std::memory_order_relaxed);

        auto* mainL = mainBuffer.getWritePointer(0);
        auto* mainR = (numChannels > 1) ? mainBuffer.getWritePointer(1) : nullptr;
        const float* scL = hasSc ? sidechainBuffer->getReadPointer(0) : nullptr;
        const float* scR = (hasSc && scChannels > 1) ? sidechainBuffer->getReadPointer(1) : nullptr;

        double lastAngleRad = 0.0;
        bool   lastGated    = true;

        for (int n = 0; n < numSamples; ++n)
        {
            const float xover = crossoverSmoothed.getNextValue();
            if (std::abs(xover - lastXoverHz) > 0.01f)
            {
                mainCrossover.setCutoffFrequency(xover);
                sidechainLowFilter.setCutoffFrequency(xover);
                lastXoverHz = xover;
            }

            // 1. Sidechain mono sum -> LR4 LP -> Hilbert
            float scMono = 0.0f;
            if (hasSc)
                scMono = (scR != nullptr) ? 0.5f * (scL[n] + scR[n]) : scL[n];
            const float scLow = sidechainLowFilter.processSample(0, scMono);
            const auto  scAn  = sidechainHilbert.process(static_cast<double>(scLow));

            // 2. Main L/R -> LR4 LP/HP -> Hilbert & HighMatcher
            const float dryL = mainL[n];
            float lowL = 0.0f, highL = 0.0f;
            mainCrossover.processSample(0, dryL, lowL, highL);
            const auto   subL         = mainLowHilbert[0].process(static_cast<double>(lowL));
            const double highMatchedL = mainHighMatcher[0].process(static_cast<double>(highL));

            float dryR = 0.0f;
            AnalyticSample subR {};
            double highMatchedR = 0.0;
            if (mainR != nullptr)
            {
                dryR = mainR[n];
                float lowR = 0.0f, highR = 0.0f;
                mainCrossover.processSample(1, dryR, lowR, highR);
                subR         = mainLowHilbert[1].process(static_cast<double>(lowR));
                highMatchedR = mainHighMatcher[1].process(static_cast<double>(highR));
            }

            // 3. Undelayed phase error detection & tracking
            const double isMono = (mainR != nullptr) ? 0.5 * (subL.i + subR.i) : subL.i;
            const double qsMono = (mainR != nullptr) ? 0.5 * (subL.q + subR.q) : subL.q;

            const auto det = detector.process(
                scAn.i, scAn.q, isMono, qsMono,
                params.mode, static_cast<double>(params.slewMs), trimRad);

            lastAngleRad = det.angleRad;
            lastGated    = det.isGated;

            // 4. Lookahead delay
            DelayedSample inFrame;
            inFrame.iSubL     = static_cast<float>(subL.i);
            inFrame.qSubL     = static_cast<float>(subL.q);
            inFrame.iSubR     = static_cast<float>(subR.i);
            inFrame.qSubR     = static_cast<float>(subR.q);
            inFrame.highL     = static_cast<float>(highMatchedL);
            inFrame.highR     = static_cast<float>(highMatchedR);
            inFrame.dryL      = dryL;
            inFrame.dryR      = dryR;
            inFrame.iKick     = static_cast<float>(scAn.i);
            inFrame.kickOnset = det.onsetTriggered;

            const DelayedSample d = lookaheadDelay.process(inFrame);

            // 5. Phase rotation & re-sum
            const double cosTheta = std::cos(det.angleRad);
            const double sinTheta = std::sin(det.angleRad);

            const float bypassMix = bypassSmoothed.getNextValue();
            const float wetGain   = 1.0f - bypassMix;

            const double rotLowL = static_cast<double>(d.iSubL) * cosTheta - static_cast<double>(d.qSubL) * sinTheta;
            const float  wetL    = static_cast<float>(rotLowL) + d.highL;
            mainL[n] = wetGain * wetL + bypassMix * d.dryL;

            double rotLowR = rotLowL;
            if (mainR != nullptr)
            {
                rotLowR = static_cast<double>(d.iSubR) * cosTheta - static_cast<double>(d.qSubR) * sinTheta;
                const float wetR = static_cast<float>(rotLowR) + d.highR;
                mainR[n] = wetGain * wetR + bypassMix * d.dryR;
            }

            // 6. Live low-band correlation meter & oscilloscope capture (time-aligned at delayed output)
            const double preLowMono  = (mainR != nullptr) ? 0.5 * (static_cast<double>(d.iSubL) + static_cast<double>(d.iSubR))
                                                          : static_cast<double>(d.iSubL);
            const double postLowMono = (mainR != nullptr) ? 0.5 * (rotLowL + rotLowR) : rotLowL;
            const double ik          = static_cast<double>(d.iKick);
            const double composite   = ik + postLowMono;

            scopeBuffer.pushSample(static_cast<float>(preLowMono),
                                   static_cast<float>(postLowMono),
                                   static_cast<float>(composite),
                                   d.kickOnset);

            rollingScopeBuffer.pushSample(static_cast<float>(preLowMono),
                                          static_cast<float>(postLowMono),
                                          static_cast<float>(composite),
                                          d.kickOnset);

            if (det.isGated || !hasSc)
            {
                corrNum  *= (1.0 - alphaCorr);
                corrDenK *= (1.0 - alphaCorr);
                corrDenS *= (1.0 - alphaCorr);
            }
            else
            {
                corrNum  += alphaCorr * (ik * postLowMono - corrNum);
                corrDenK += alphaCorr * (ik * ik - corrDenK);
                corrDenS += alphaCorr * (postLowMono * postLowMono - corrDenS);
            }
        }

        const double denom = std::sqrt(corrDenK * corrDenS + 1.0e-15);
        const float corr   = (denom > 1.0e-7)
                                 ? static_cast<float>(std::clamp(corrNum / denom, -1.0, 1.0))
                                 : 0.0f;

        appliedAngleDeg.store(static_cast<float>(lastAngleRad * (180.0 / PhaseDetector::kPi)), std::memory_order_relaxed);
        correlationTelemetry.store(corr, std::memory_order_relaxed);
        gatedTelemetry.store(lastGated, std::memory_order_relaxed);
    }

    float getAppliedAngleDeg() const noexcept { return appliedAngleDeg.load(std::memory_order_relaxed); }
    float getCorrelation() const noexcept { return correlationTelemetry.load(std::memory_order_relaxed); }
    bool  isGated() const noexcept { return gatedTelemetry.load(std::memory_order_relaxed); }
    bool  hasSidechain() const noexcept { return hasSidechainTelemetry.load(std::memory_order_relaxed); }
    ScopeBuffer& getScopeBuffer() noexcept { return scopeBuffer; }
    RollingScopeBuffer& getRollingScopeBuffer() noexcept { return rollingScopeBuffer; }

private:
    double sampleRate  = 48000.0;
    float  lastXoverHz = -1.0f;
    double alphaCorr   = 0.0;

    juce::dsp::LinkwitzRileyFilter<float> mainCrossover;
    juce::dsp::LinkwitzRileyFilter<float> sidechainLowFilter;

    std::array<HilbertChannel, 2>      mainLowHilbert;
    std::array<HilbertPhaseMatcher, 2> mainHighMatcher;
    HilbertChannel                     sidechainHilbert;

    LookaheadDelay lookaheadDelay;
    PhaseDetector  detector;
    ScopeBuffer        scopeBuffer;
    RollingScopeBuffer rollingScopeBuffer;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> crossoverSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bypassSmoothed;

    double corrNum  = 0.0;
    double corrDenK = 0.0;
    double corrDenS = 0.0;

    std::atomic<float> appliedAngleDeg       { 0.0f };
    std::atomic<float> correlationTelemetry  { 0.0f };
    std::atomic<bool>  gatedTelemetry        { true };
    std::atomic<bool>  hasSidechainTelemetry { false };
};

} // namespace PhaseLockSub

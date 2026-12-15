#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <juce_core/juce_core.h>

namespace PhaseLockSub
{

inline constexpr int kScopePoints      = 512;
inline constexpr int kPreTriggerPoints = 64;
inline constexpr int kScopeFifoCap     = 4;

struct ScopeFrame
{
    std::array<float, kScopePoints> preLow {};
    std::array<float, kScopePoints> postLow {};
    std::array<float, kScopePoints> composite {};
    bool kickTriggered = false;
};

/**
    Lock-free SPSC ring buffer transferring kick-triggered oscilloscope frames
    from the real-time audio thread to the 30 Hz UI thread.
    Zero heap allocations after prepare().
*/
class ScopeBuffer
{
public:
    void prepare(double newSampleRate) noexcept
    {
        sampleRate  = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        decimFactor = std::max(1, static_cast<int>(std::lround(sampleRate * 0.048 / static_cast<double>(kScopePoints))));
        freeRunSamplesThreshold = static_cast<int>(std::lround(0.250 * sampleRate));
        freeRunTimeoutSamples   = static_cast<int>(std::lround(0.320 * sampleRate));
        reset();
    }

    void reset() noexcept
    {
        fifo.reset();
        decimCounter   = 0;
        preWriteIdx    = 0;
        capturing      = false;
        captureIdx     = 0;
        pendingKick    = false;
        prevPreDecim   = 0.0f;
        samplesSinceTx = 0;
        preRingPre.fill(0.0f);
        preRingPost.fill(0.0f);
        preRingComp.fill(0.0f);
    }

    // Called on the real-time audio thread (100% lock-free & allocation-free)
    void pushSample(float preLow, float postLow, float composite, bool delayedKickOnset) noexcept
    {
        if (delayedKickOnset)
            pendingKick = true;

        ++samplesSinceTx;

        if (++decimCounter < decimFactor)
            return;
        decimCounter = 0;

        if (!capturing)
        {
            preRingPre[static_cast<size_t>(preWriteIdx)]  = preLow;
            preRingPost[static_cast<size_t>(preWriteIdx)] = postLow;
            preRingComp[static_cast<size_t>(preWriteIdx)] = composite;
            preWriteIdx = (preWriteIdx + 1) % kPreTriggerPoints;

            const bool zeroCross = (prevPreDecim <= 0.0f && preLow > 0.0f);
            const bool freeRun   = (samplesSinceTx >= freeRunSamplesThreshold && zeroCross)
                                   || (samplesSinceTx >= freeRunTimeoutSamples);

            if (pendingKick || freeRun)
            {
                const bool wasKick = pendingKick;
                pendingKick    = false;
                samplesSinceTx = 0;
                capturing      = true;

                // Copy pre-trigger history oldest -> newest
                for (int i = 0; i < kPreTriggerPoints; ++i)
                {
                    const size_t src = static_cast<size_t>((preWriteIdx + i) % kPreTriggerPoints);
                    activeFrame.preLow[static_cast<size_t>(i)]    = preRingPre[src];
                    activeFrame.postLow[static_cast<size_t>(i)]   = preRingPost[src];
                    activeFrame.composite[static_cast<size_t>(i)] = preRingComp[src];
                }
                activeFrame.kickTriggered = wasKick;
                captureIdx = kPreTriggerPoints;
            }

            prevPreDecim = preLow;
            return;
        }

        // Capturing post-trigger points
        activeFrame.preLow[static_cast<size_t>(captureIdx)]    = preLow;
        activeFrame.postLow[static_cast<size_t>(captureIdx)]   = postLow;
        activeFrame.composite[static_cast<size_t>(captureIdx)] = composite;
        ++captureIdx;

        if (captureIdx >= kScopePoints)
        {
            capturing = false;
            commitFrame();
        }
        prevPreDecim = preLow;
    }

    // Called on the UI/message thread
    bool pullLatest(ScopeFrame& out) noexcept
    {
        bool gotAny = false;
        while (fifo.getNumReady() > 0)
        {
            const auto scope = fifo.read(1);
            if (scope.blockSize1 > 0)
            {
                out = fifoFrames[static_cast<size_t>(scope.startIndex1)];
                gotAny = true;
            }
        }
        return gotAny;
    }

private:
    void commitFrame() noexcept
    {
        const auto scope = fifo.write(1);
        if (scope.blockSize1 > 0)
            fifoFrames[static_cast<size_t>(scope.startIndex1)] = activeFrame;
    }

    double sampleRate = 48000.0;
    int decimFactor = 5;
    int freeRunSamplesThreshold = 12000;
    int freeRunTimeoutSamples   = 15360;

    int   decimCounter   = 0;
    int   preWriteIdx    = 0;
    bool  capturing      = false;
    int   captureIdx     = 0;
    bool  pendingKick    = false;
    float prevPreDecim   = 0.0f;
    int   samplesSinceTx = 0;

    std::array<float, kPreTriggerPoints> preRingPre {};
    std::array<float, kPreTriggerPoints> preRingPost {};
    std::array<float, kPreTriggerPoints> preRingComp {};

    ScopeFrame activeFrame {};
    std::array<ScopeFrame, kScopeFifoCap> fifoFrames {};
    juce::AbstractFifo fifo { kScopeFifoCap };
};

} // namespace PhaseLockSub

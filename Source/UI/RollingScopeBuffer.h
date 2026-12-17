#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <juce_core/juce_core.h>

namespace PhaseLockSub
{

inline constexpr int kRollingHistoryBins       = 600;
inline constexpr int kRollingFifoCap           = 256;
inline constexpr double kRollingBinDurationSec = 0.0025; // 2.5 ms/bin -> 1.5 s history

struct RollingBin
{
    float preMin     = 0.0f;
    float preMax     = 0.0f;
    float postMin    = 0.0f;
    float postMax    = 0.0f;
    float compMin    = 0.0f;
    float compMax    = 0.0f;
    bool  kickMarker = false;
};

/**
    Lock-free SPSC ring buffer transferring 2.5 ms min/max envelope bins
    from the real-time audio thread to the 30 Hz UI thread for the rolling oscilloscope.
    Zero heap allocations after prepare().
*/
class RollingScopeBuffer
{
public:
    void prepare(double newSampleRate) noexcept
    {
        sampleRate    = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        samplesPerBin = std::max(1, static_cast<int>(std::lround(sampleRate * kRollingBinDurationSec)));
        reset();
    }

    void reset() noexcept
    {
        fifo.reset();
        binCounter = 0;
        curBin     = RollingBin {};
    }

    int getSamplesPerBin() const noexcept { return samplesPerBin; }

    // Called on the real-time audio thread (100% lock-free & allocation-free)
    void pushSample(float preLow, float postLow, float composite, bool delayedKickOnset) noexcept
    {
        if (binCounter == 0)
        {
            curBin.preMin     = preLow;
            curBin.preMax     = preLow;
            curBin.postMin    = postLow;
            curBin.postMax    = postLow;
            curBin.compMin    = composite;
            curBin.compMax    = composite;
            curBin.kickMarker = delayedKickOnset;
        }
        else
        {
            curBin.preMin     = std::min(curBin.preMin, preLow);
            curBin.preMax     = std::max(curBin.preMax, preLow);
            curBin.postMin    = std::min(curBin.postMin, postLow);
            curBin.postMax    = std::max(curBin.postMax, postLow);
            curBin.compMin    = std::min(curBin.compMin, composite);
            curBin.compMax    = std::max(curBin.compMax, composite);
            curBin.kickMarker = curBin.kickMarker || delayedKickOnset;
        }

        if (++binCounter >= samplesPerBin)
        {
            binCounter = 0;
            const auto scope = fifo.write(1);
            if (scope.blockSize1 > 0)
                fifoBins[static_cast<size_t>(scope.startIndex1)] = curBin;
        }
    }

    // Called on the UI/message thread
    template <typename Callback>
    int pullBins(Callback&& onBin) noexcept
    {
        const int numReady = fifo.getNumReady();
        if (numReady <= 0)
            return 0;

        const auto scope = fifo.read(numReady);
        for (int i = 0; i < scope.blockSize1; ++i)
            onBin(fifoBins[static_cast<size_t>(scope.startIndex1 + i)]);
        for (int i = 0; i < scope.blockSize2; ++i)
            onBin(fifoBins[static_cast<size_t>(scope.startIndex2 + i)]);

        return scope.blockSize1 + scope.blockSize2;
    }

private:
    double sampleRate   = 48000.0;
    int samplesPerBin   = 120;
    int binCounter      = 0;
    RollingBin curBin {};

    std::array<RollingBin, kRollingFifoCap> fifoBins {};
    juce::AbstractFifo fifo { kRollingFifoCap };
};

} // namespace PhaseLockSub

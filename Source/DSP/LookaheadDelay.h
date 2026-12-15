#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace PhaseLockSub
{

struct DelayedSample
{
    float iSubL = 0.0f;
    float qSubL = 0.0f;
    float iSubR = 0.0f;
    float qSubR = 0.0f;
    float highL = 0.0f;
    float highR = 0.0f;
    float dryL  = 0.0f;
    float dryR  = 0.0f;
    float iKick = 0.0f;
    bool  kickOnset = false;
};

/**
    Pre-allocated power-of-2 ring buffer delaying the Main audio analytic/matched bands,
    dry pass-through, sidechain I_k reference, and kick onset trigger by 0..15 ms.
    Performs a 64-sample linear crossfade when delaySamples changes to avoid clicks.
*/
class LookaheadDelay
{
public:
    void prepare(double newSampleRate, double maxLookaheadMs = 15.0)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        maxDelaySamples = static_cast<int>(std::ceil(maxLookaheadMs * 0.001 * sampleRate)) + 16;

        int cap = 64;
        while (cap <= maxDelaySamples + 16)
            cap <<= 1;

        buffer.assign(static_cast<size_t>(cap), DelayedSample {});
        mask = static_cast<size_t>(cap - 1);
        reset();
    }

    void reset() noexcept
    {
        std::fill(buffer.begin(), buffer.end(), DelayedSample {});
        writeIdx = 0;
        currentDelay = targetDelay;
        prevDelay = targetDelay;
        fadeRemaining = 0;
    }

    void setDelaySamples(int newDelaySamples) noexcept
    {
        const int clamped = std::clamp(newDelaySamples, 0, maxDelaySamples);
        if (clamped != targetDelay)
        {
            prevDelay = currentDelay;
            targetDelay = clamped;
            if (prevDelay != targetDelay)
                fadeRemaining = kFadeSamples;
            else
                fadeRemaining = 0;
        }
    }

    int getTargetDelaySamples() const noexcept { return targetDelay; }

    DelayedSample process(const DelayedSample& in) noexcept
    {
        buffer[writeIdx] = in;

        DelayedSample out;
        if (fadeRemaining <= 0)
        {
            currentDelay = targetDelay;
            const size_t readIdx = (writeIdx - static_cast<size_t>(currentDelay)) & mask;
            out = buffer[readIdx];
        }
        else
        {
            const size_t idxOld = (writeIdx - static_cast<size_t>(prevDelay)) & mask;
            const size_t idxNew = (writeIdx - static_cast<size_t>(targetDelay)) & mask;
            const DelayedSample& sOld = buffer[idxOld];
            const DelayedSample& sNew = buffer[idxNew];

            const float t = 1.0f - static_cast<float>(fadeRemaining) / static_cast<float>(kFadeSamples);
            const float a = 1.0f - t;

            out.iSubL = a * sOld.iSubL + t * sNew.iSubL;
            out.qSubL = a * sOld.qSubL + t * sNew.qSubL;
            out.iSubR = a * sOld.iSubR + t * sNew.iSubR;
            out.qSubR = a * sOld.qSubR + t * sNew.qSubR;
            out.highL = a * sOld.highL + t * sNew.highL;
            out.highR = a * sOld.highR + t * sNew.highR;
            out.dryL  = a * sOld.dryL  + t * sNew.dryL;
            out.dryR  = a * sOld.dryR  + t * sNew.dryR;
            out.iKick = a * sOld.iKick + t * sNew.iKick;
            out.kickOnset = sNew.kickOnset;

            --fadeRemaining;
            if (fadeRemaining == 0)
                currentDelay = targetDelay;
        }

        writeIdx = (writeIdx + 1) & mask;
        return out;
    }

private:
    static constexpr int kFadeSamples = 64;

    double sampleRate = 48000.0;
    int maxDelaySamples = 1024;
    int targetDelay = 0;
    int currentDelay = 0;
    int prevDelay = 0;
    int fadeRemaining = 0;

    std::vector<DelayedSample> buffer;
    size_t mask = 0;
    size_t writeIdx = 0;
};

} // namespace PhaseLockSub

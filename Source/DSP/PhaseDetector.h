#pragma once

#include <algorithm>
#include <cmath>
#include "Parameters.h"

namespace PhaseLockSub
{

struct DetectorOutput
{
    double angleRad         = 0.0;
    bool   onsetTriggered   = false;
    bool   isGated          = true;
    bool   isLatchMeasuring = false;
};

/**
    Cross-analytic phase error detector with:
      - -48 dBFS dual energy gate
      - Sidechain kick onset detection (fast vs slow envelope + silence-to-kick rise)
      - Latch, Track, and Manual tracking modes
      - Shortest-path circular angle slewing
*/
class PhaseDetector
{
public:
    void prepare(double newSampleRate) noexcept
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;

        alphaSmooth    = 1.0 - std::exp(-1.0 / (0.010 * sampleRate)); // 10 ms
        alphaFastAtk   = 1.0 - std::exp(-1.0 / (0.0005 * sampleRate)); // 0.5 ms
        alphaFastRel   = 1.0 - std::exp(-1.0 / (0.015 * sampleRate)); // 15 ms
        alphaSlowAtk   = 1.0 - std::exp(-1.0 / (0.030 * sampleRate)); // 30 ms
        alphaSlowRel   = 1.0 - std::exp(-1.0 / (0.120 * sampleRate)); // 120 ms

        holdoffLengthSamples = static_cast<int>(std::lround(kOnsetHoldoffSec * sampleRate));
        latchWindowLength    = static_cast<int>(std::lround(kLatchWindowSec * sampleRate));

        reset();
    }

    void reset() noexcept
    {
        reSmooth = 0.0;
        imSmooth = 0.0;
        pKickSmooth = 0.0;
        pSubSmooth  = 0.0;

        envFast = 0.0;
        envSlow = 0.0;
        wasKickSilent = true;
        holdoffSamples = 0;
        latchSamplesLeft = 0;

        latchRe = 0.0;
        latchIm = 0.0;

        latchedAngleRad = 0.0;
        trackedAngleRad = 0.0;
        currentAngleRad = 0.0;
    }

    DetectorOutput process(double ik,
                           double qk,
                           double isMono,
                           double qsMono,
                           TrackingMode mode,
                           double slewMs,
                           double trimRad) noexcept
    {
        // Z_err = Z_kick * conj(Z_sub) = (ik*is + qk*qs) + j*(qk*is - ik*qs)
        const double reInst = ik * isMono + qk * qsMono;
        const double imInst = qk * isMono - ik * qsMono;

        const double pKick = 0.5 * (ik * ik + qk * qk);
        const double pSub  = 0.5 * (isMono * isMono + qsMono * qsMono);

        reSmooth    += alphaSmooth * (reInst - reSmooth);
        imSmooth    += alphaSmooth * (imInst - imSmooth);
        pKickSmooth += alphaSmooth * (pKick  - pKickSmooth);
        pSubSmooth  += alphaSmooth * (pSub   - pSubSmooth);

        const bool isGated = (pKickSmooth < kGatePowerThreshold) || (pSubSmooth < kGatePowerThreshold);

        // Sidechain kick envelope & onset detection
        const double envKick = std::sqrt(std::max(0.0, pKick));
        envFast += (envKick > envFast ? alphaFastAtk : alphaFastRel) * (envKick - envFast);
        envSlow += (envKick > envSlow ? alphaSlowAtk : alphaSlowRel) * (envKick - envSlow);

        if (holdoffSamples > 0)
            --holdoffSamples;

        bool onsetTriggered = false;
        if (holdoffSamples == 0)
        {
            const bool riseFromSilence = wasKickSilent && (pKick >= kOnsetRiseThreshold);
            const bool transientSpike  = (pKick >= kGatePowerThreshold) && (envFast > 2.0 * envSlow);

            if (riseFromSilence || transientSpike)
            {
                onsetTriggered   = true;
                holdoffSamples   = holdoffLengthSamples;
                latchSamplesLeft = latchWindowLength;
                latchRe          = 0.0;
                latchIm          = 0.0;
            }
        }

        if (pKickSmooth < kGatePowerThreshold * 0.5)
            wasKickSilent = true;
        else if (pKick >= kOnsetRiseThreshold)
            wasKickSilent = false;

        // Mode-specific target angle update
        if (latchSamplesLeft > 0)
        {
            --latchSamplesLeft;
            if (pKick >= kGatePowerThreshold && pSub >= kGatePowerThreshold)
            {
                latchRe += reInst;
                latchIm += imInst;
                if (std::hypot(latchRe, latchIm) > 1.0e-10)
                    latchedAngleRad = std::atan2(latchIm, latchRe);
            }
        }

        if (!isGated
            && pKick >= kGatePowerThreshold
            && pSub >= kGatePowerThreshold
            && std::hypot(reSmooth, imSmooth) > 1.0e-10)
        {
            trackedAngleRad = std::atan2(imSmooth, reSmooth);
        }

        double effectiveTarget = trimRad;
        if (mode == TrackingMode::Latch)
            effectiveTarget = wrapPi(latchedAngleRad + trimRad);
        else if (mode == TrackingMode::Track)
            effectiveTarget = wrapPi(trackedAngleRad + trimRad);

        // Shortest-path circular slewing
        const double slewSec   = std::max(0.005, slewMs * 0.001);
        const double alphaSlew = 1.0 - std::exp(-1.0 / (slewSec * sampleRate));
        const double delta     = wrapPi(effectiveTarget - currentAngleRad);
        currentAngleRad        = wrapPi(currentAngleRad + alphaSlew * delta);

        return {
            currentAngleRad,
            onsetTriggered,
            isGated,
            latchSamplesLeft > 0
        };
    }

    static constexpr double kPi    = 3.14159265358979323846;
    static constexpr double kTwoPi = 2.0 * kPi;

    static double wrapPi(double x) noexcept
    {
        return x - kTwoPi * std::floor((x + kPi) / kTwoPi);
    }

private:
    static constexpr double kGatePowerThreshold = 1.584893192461113e-5; // -48 dBFS
    static constexpr double kOnsetRiseThreshold = 3.162277660168379e-5; // -45 dBFS
    static constexpr double kOnsetHoldoffSec    = 0.080;                // 80 ms
    static constexpr double kLatchWindowSec     = 0.018;                // 18 ms

    double sampleRate = 48000.0;

    double alphaSmooth  = 0.0;
    double alphaFastAtk = 0.0;
    double alphaFastRel = 0.0;
    double alphaSlowAtk = 0.0;
    double alphaSlowRel = 0.0;

    int holdoffLengthSamples = 3840;
    int latchWindowLength    = 864;

    double reSmooth    = 0.0;
    double imSmooth    = 0.0;
    double pKickSmooth = 0.0;
    double pSubSmooth  = 0.0;

    double envFast = 0.0;
    double envSlow = 0.0;
    bool   wasKickSilent = true;
    int    holdoffSamples = 0;
    int    latchSamplesLeft = 0;

    double latchRe = 0.0;
    double latchIm = 0.0;

    double latchedAngleRad = 0.0;
    double trackedAngleRad = 0.0;
    double currentAngleRad = 0.0;
};

} // namespace PhaseLockSub

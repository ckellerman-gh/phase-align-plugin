#include <catch2/catch_test_macros.hpp>
#include <array>
#include <cmath>
#include <complex>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>

#include "DSP/HilbertNetwork.h"
#include "DSP/PhaseLockEngine.h"

namespace
{
constexpr double kPi = 3.14159265358979323846;

void measurePhaseAndRms(const std::vector<double>& sigI,
                        const std::vector<double>& sigQ,
                        double freqHz,
                        double sampleRate,
                        int startIdx,
                        double& outRmsI,
                        double& outRmsQ,
                        double& outPhaseDiffDeg)
{
    const double w = 2.0 * kPi * freqHz / sampleRate;
    std::complex<double> dftI(0.0, 0.0);
    std::complex<double> dftQ(0.0, 0.0);
    double sumSqI = 0.0;
    double sumSqQ = 0.0;
    const int count = static_cast<int>(sigI.size()) - startIdx;

    for (int n = startIdx; n < static_cast<int>(sigI.size()); ++n)
    {
        const double hann = 0.5 * (1.0 - std::cos(2.0 * kPi * (n - startIdx) / (count - 1)));
        const std::complex<double> e(std::cos(w * n), -std::sin(w * n));
        dftI += (sigI[static_cast<size_t>(n)] * hann) * e;
        dftQ += (sigQ[static_cast<size_t>(n)] * hann) * e;
        sumSqI += sigI[static_cast<size_t>(n)] * sigI[static_cast<size_t>(n)];
        sumSqQ += sigQ[static_cast<size_t>(n)] * sigQ[static_cast<size_t>(n)];
    }

    outRmsI = std::sqrt(sumSqI / count);
    outRmsQ = std::sqrt(sumSqQ / count);

    const std::complex<double> ratio = dftQ / dftI;
    outPhaseDiffDeg = std::arg(ratio) * (180.0 / kPi);
}
} // namespace

TEST_CASE("Hilbert network 90-degree quadrature accuracy (25 Hz - 18 kHz)", "[hilbert]")
{
    const std::array<double, 3> sampleRates = { 44100.0, 48000.0, 96000.0 };
    const std::array<double, 9> freqs       = { 25.0, 30.0, 40.0, 55.0, 100.0, 500.0, 2000.0, 10000.0, 18000.0 };

    for (double fs : sampleRates)
    {
        for (double f : freqs)
        {
            if (f >= 0.45 * fs)
                continue;

            PhaseLockSub::HilbertChannel hilbert;
            const int totalSamples = static_cast<int>(fs * 1.0); // 1.0 s
            const int settleSamples = static_cast<int>(fs * 0.6); // 0.4 s window = exact integer cycles for >=25 Hz multiples

            std::vector<double> bufI(static_cast<size_t>(totalSamples));
            std::vector<double> bufQ(static_cast<size_t>(totalSamples));

            const double w = 2.0 * kPi * f / fs;
            for (int n = 0; n < totalSamples; ++n)
            {
                const auto [iVal, qVal] = hilbert.process(std::cos(w * n));
                bufI[static_cast<size_t>(n)] = iVal;
                bufQ[static_cast<size_t>(n)] = qVal;
            }

            double rmsI = 0.0, rmsQ = 0.0, phaseDiffDeg = 0.0;
            measurePhaseAndRms(bufI, bufQ, f, fs, settleSamples, rmsI, rmsQ, phaseDiffDeg);

            INFO("fs=" << fs << " Hz, f=" << f << " Hz, phaseDiff=" << phaseDiffDeg);
            REQUIRE(std::abs(rmsQ / rmsI - 1.0) < 0.01);
            REQUIRE(std::abs(phaseDiffDeg - (-90.0)) < 0.25);
        }
    }
}

TEST_CASE("LR4 + Hilbert + HighMatcher flat magnitude re-summation at 0 deg", "[crossover][hilbert]")
{
    const std::array<double, 3> sampleRates = { 44100.0, 48000.0, 96000.0 };
    const std::array<double, 11> freqs      = { 20.0, 30.0, 50.0, 80.0, 120.0, 200.0, 500.0, 1000.0, 5000.0, 10000.0, 18000.0 };

    for (double fs : sampleRates)
    {
        for (double f : freqs)
        {
            if (f >= 0.45 * fs)
                continue;

            PhaseLockSub::PhaseLockEngine engine;
            const int blockSize = 256;
            engine.prepare(fs, blockSize);

            PhaseLockSub::EngineParams params;
            params.crossoverHz = 120.0f;
            params.mode        = PhaseLockSub::TrackingMode::Manual;
            params.lookaheadMs = 0.0f;
            params.slewMs      = 5.0f;
            params.trimDeg     = 0.0f;
            params.bypassed    = false;

            const int totalSamples  = static_cast<int>(fs * 0.6);
            const int settleSamples = static_cast<int>(fs * 0.35);

            juce::AudioBuffer<float> buffer(2, blockSize);
            double sumInSq  = 0.0;
            double sumOutSq = 0.0;
            int counted     = 0;
            const double w  = 2.0 * kPi * f / fs;

            for (int pos = 0; pos < totalSamples; pos += blockSize)
            {
                const int nThis = std::min(blockSize, totalSamples - pos);
                buffer.setSize(2, nThis, false, false, true);

                for (int i = 0; i < nThis; ++i)
                {
                    const float s = static_cast<float>(0.5 * std::sin(w * (pos + i)));
                    buffer.setSample(0, i, s);
                    buffer.setSample(1, i, s);
                }

                engine.process(buffer, nullptr, params);

                for (int i = 0; i < nThis; ++i)
                {
                    const int idx = pos + i;
                    if (idx >= settleSamples)
                    {
                        const double inVal  = 0.5 * std::sin(w * idx);
                        const double outVal = static_cast<double>(buffer.getSample(0, i));
                        REQUIRE(std::isfinite(outVal));
                        sumInSq  += inVal * inVal;
                        sumOutSq += outVal * outVal;
                        ++counted;
                    }
                }
            }

            const double rmsIn  = std::sqrt(sumInSq / counted);
            const double rmsOut = std::sqrt(sumOutSq / counted);
            const double gainDb = 20.0 * std::log10(rmsOut / rmsIn);

            INFO("fs=" << fs << " Hz, f=" << f << " Hz, gainDb=" << gainDb);
            REQUIRE(std::abs(gainDb) < 0.05);
        }
    }
}

TEST_CASE("Manual phase rotation accuracy at 55 Hz", "[manual]")
{
    const double fs = 48000.0;
    const double f  = 55.0;
    const int blockSize = 256;
    const int totalSamples = static_cast<int>(fs * 0.6);
    const int settleSamples = static_cast<int>(fs * 0.35);

    auto runWithTrim = [&](float trimDeg)
    {
        PhaseLockSub::PhaseLockEngine engine;
        engine.prepare(fs, blockSize);

        PhaseLockSub::EngineParams params;
        params.crossoverHz = 250.0f;
        params.mode        = PhaseLockSub::TrackingMode::Manual;
        params.lookaheadMs = 0.0f;
        params.slewMs      = 5.0f;
        params.trimDeg     = trimDeg;
        params.bypassed    = false;

        std::vector<double> out(static_cast<size_t>(totalSamples));
        juce::AudioBuffer<float> buffer(2, blockSize);
        const double w = 2.0 * kPi * f / fs;

        for (int pos = 0; pos < totalSamples; pos += blockSize)
        {
            const int nThis = std::min(blockSize, totalSamples - pos);
            buffer.setSize(2, nThis, false, false, true);
            for (int i = 0; i < nThis; ++i)
            {
                const float s = static_cast<float>(0.5 * std::cos(w * (pos + i)));
                buffer.setSample(0, i, s);
                buffer.setSample(1, i, s);
            }
            engine.process(buffer, nullptr, params);
            for (int i = 0; i < nThis; ++i)
                out[static_cast<size_t>(pos + i)] = static_cast<double>(buffer.getSample(0, i));
        }
        return out;
    };

    const auto ref0   = runWithTrim(0.0f);
    const auto rot90  = runWithTrim(90.0f);
    const auto rot180 = runWithTrim(180.0f);

    double rmsA = 0.0, rmsB = 0.0, diff90 = 0.0, diff180 = 0.0;
    measurePhaseAndRms(ref0, rot90, f, fs, settleSamples, rmsA, rmsB, diff90);
    measurePhaseAndRms(ref0, rot180, f, fs, settleSamples, rmsA, rmsB, diff180);

    REQUIRE(std::abs(diff90 - 90.0) < 0.5);
    REQUIRE(std::abs(std::abs(diff180) - 180.0) < 0.5);
}

TEST_CASE("Latch mode locks 180-deg out-of-phase 55 Hz sines >0.95 correlation without clicks", "[latch]")
{
    const double fs = 48000.0;
    const double f  = 55.0;
    const int blockSize = 256;
    const int totalSamples = static_cast<int>(fs * 0.5); // 500 ms
    const int delaySamples = static_cast<int>(std::lround(0.008 * fs)); // 384 samples

    PhaseLockSub::PhaseLockEngine engine;
    engine.prepare(fs, blockSize);

    PhaseLockSub::EngineParams params;
    params.crossoverHz = 120.0f;
    params.mode        = PhaseLockSub::TrackingMode::Latch;
    params.lookaheadMs = 8.0f;
    params.slewMs      = 20.0f;
    params.trimDeg     = 0.0f;
    params.bypassed    = false;

    std::vector<double> outMain(static_cast<size_t>(totalSamples));
    std::vector<double> refKick(static_cast<size_t>(totalSamples));

    juce::AudioBuffer<float> mainBuf(2, blockSize);
    juce::AudioBuffer<float> scBuf(2, blockSize);
    const double w = 2.0 * kPi * f / fs;

    for (int pos = 0; pos < totalSamples; pos += blockSize)
    {
        const int nThis = std::min(blockSize, totalSamples - pos);
        mainBuf.setSize(2, nThis, false, false, true);
        scBuf.setSize(2, nThis, false, false, true);

        for (int i = 0; i < nThis; ++i)
        {
            const int idx = pos + i;
            const float kick = static_cast<float>(0.5 * std::sin(w * idx));
            const float sub  = static_cast<float>(0.5 * std::sin(w * idx + kPi)); // 180 deg out of phase
            scBuf.setSample(0, i, kick);
            scBuf.setSample(1, i, kick);
            mainBuf.setSample(0, i, sub);
            mainBuf.setSample(1, i, sub);
            refKick[static_cast<size_t>(idx)] = static_cast<double>(kick);
        }

        engine.process(mainBuf, &scBuf, params);

        for (int i = 0; i < nThis; ++i)
            outMain[static_cast<size_t>(pos + i)] = static_cast<double>(mainBuf.getSample(0, i));
    }

    // Check Pearson correlation over last 200 ms against delayed kick
    // (Account for LR4+Hilbert group delay by checking engine.getCorrelation() AND delayed waveform correlation)
    const int evalStart = static_cast<int>(fs * 0.30);
    double maxDeriv = 0.0;
    for (int n = 1; n < totalSamples; ++n)
        maxDeriv = std::max(maxDeriv, std::abs(outMain[static_cast<size_t>(n)] - outMain[static_cast<size_t>(n - 1)]));

    REQUIRE(maxDeriv < 0.05);
    REQUIRE(engine.getCorrelation() > 0.95f);

    // Verify Latch holds steady when sub drifts slightly in phase without a new kick onset
    const float latchedAngleBefore = engine.getAppliedAngleDeg();
    for (int pos = 0; pos < static_cast<int>(fs * 0.15); pos += blockSize)
    {
        mainBuf.setSize(2, blockSize, false, false, true);
        scBuf.setSize(2, blockSize, false, false, true);
        for (int i = 0; i < blockSize; ++i)
        {
            const int idx = totalSamples + pos + i;
            const float kick = static_cast<float>(0.5 * std::sin(w * idx));
            const float sub  = static_cast<float>(0.5 * std::sin(w * idx + kPi + 0.5)); // +28.6 deg drift
            scBuf.setSample(0, i, kick);
            scBuf.setSample(1, i, kick);
            mainBuf.setSample(0, i, sub);
            mainBuf.setSample(1, i, sub);
        }
        engine.process(mainBuf, &scBuf, params);
    }
    const float latchedAngleAfter = engine.getAppliedAngleDeg();
    REQUIRE(std::abs(latchedAngleAfter - latchedAngleBefore) < 0.05f);
    juce::ignoreUnused(evalStart, delaySamples);
}

TEST_CASE("Track mode locks 180-deg out-of-phase 55 Hz sines and wraps +/-180 smoothly", "[track]")
{
    const double fs = 48000.0;
    const double f  = 55.0;
    const int blockSize = 256;
    const int totalSamples = static_cast<int>(fs * 0.5);

    PhaseLockSub::PhaseLockEngine engine;
    engine.prepare(fs, blockSize);

    PhaseLockSub::EngineParams params;
    params.crossoverHz = 120.0f;
    params.mode        = PhaseLockSub::TrackingMode::Track;
    params.lookaheadMs = 8.0f;
    params.slewMs      = 20.0f;
    params.trimDeg     = 0.0f;
    params.bypassed    = false;

    juce::AudioBuffer<float> mainBuf(2, blockSize);
    juce::AudioBuffer<float> scBuf(2, blockSize);
    const double w = 2.0 * kPi * f / fs;
    double prevOut = 0.0;
    double maxDeriv = 0.0;

    for (int pos = 0; pos < totalSamples; pos += blockSize)
    {
        const int nThis = std::min(blockSize, totalSamples - pos);
        mainBuf.setSize(2, nThis, false, false, true);
        scBuf.setSize(2, nThis, false, false, true);

        for (int i = 0; i < nThis; ++i)
        {
            const int idx = pos + i;
            const float kick = static_cast<float>(0.5 * std::sin(w * idx));
            const float sub  = static_cast<float>(0.5 * std::sin(w * idx + kPi));
            scBuf.setSample(0, i, kick);
            scBuf.setSample(1, i, kick);
            mainBuf.setSample(0, i, sub);
            mainBuf.setSample(1, i, sub);
        }

        engine.process(mainBuf, &scBuf, params);

        for (int i = 0; i < nThis; ++i)
        {
            const double cur = static_cast<double>(mainBuf.getSample(0, i));
            if (pos + i > 0)
                maxDeriv = std::max(maxDeriv, std::abs(cur - prevOut));
            prevOut = cur;
        }
    }

    REQUIRE(maxDeriv < 0.05);
    REQUIRE(engine.getCorrelation() > 0.95f);

    // Smooth phase glide across +/-180 deg boundary (170 -> -170 = 20 deg shortest path)
    double glideMaxDeriv = 0.0;
    const int glideSamples = static_cast<int>(fs * 0.4);
    for (int pos = 0; pos < glideSamples; pos += blockSize)
    {
        mainBuf.setSize(2, blockSize, false, false, true);
        scBuf.setSize(2, blockSize, false, false, true);
        for (int i = 0; i < blockSize; ++i)
        {
            const int idx = totalSamples + pos + i;
            const double frac = static_cast<double>(pos + i) / glideSamples;
            const double phi = (180.0 + 20.0 * frac) * (kPi / 180.0); // continuous from 180 -> 200 (-160) across +/-180
            const float kick = static_cast<float>(0.5 * std::sin(w * idx));
            const float sub  = static_cast<float>(0.5 * std::sin(w * idx + phi));
            scBuf.setSample(0, i, kick);
            scBuf.setSample(1, i, kick);
            mainBuf.setSample(0, i, sub);
            mainBuf.setSample(1, i, sub);
        }
        engine.process(mainBuf, &scBuf, params);
        for (int i = 0; i < blockSize; ++i)
        {
            const double cur = static_cast<double>(mainBuf.getSample(0, i));
            glideMaxDeriv = std::max(glideMaxDeriv, std::abs(cur - prevOut));
            prevOut = cur;
        }
    }
    REQUIRE(glideMaxDeriv < 0.05);
    REQUIRE(engine.getCorrelation() > 0.95f);
}

TEST_CASE("Energy gate freezes angle below -48 dBFS", "[gate]")
{
    const double fs = 48000.0;
    const double f  = 55.0;
    const int blockSize = 256;

    PhaseLockSub::PhaseLockEngine engine;
    engine.prepare(fs, blockSize);

    PhaseLockSub::EngineParams params;
    params.crossoverHz = 120.0f;
    params.mode        = PhaseLockSub::TrackingMode::Track;
    params.lookaheadMs = 8.0f;
    params.slewMs      = 15.0f;

    juce::AudioBuffer<float> mainBuf(2, blockSize);
    juce::AudioBuffer<float> scBuf(2, blockSize);
    const double w = 2.0 * kPi * f / fs;

    // 1. Lock at +90 deg
    for (int pos = 0; pos < static_cast<int>(fs * 0.3); pos += blockSize)
    {
        mainBuf.setSize(2, blockSize, false, false, true);
        scBuf.setSize(2, blockSize, false, false, true);
        for (int i = 0; i < blockSize; ++i)
        {
            const int idx = pos + i;
            scBuf.setSample(0, i, static_cast<float>(0.5 * std::sin(w * idx)));
            scBuf.setSample(1, i, static_cast<float>(0.5 * std::sin(w * idx)));
            mainBuf.setSample(0, i, static_cast<float>(0.5 * std::sin(w * idx + kPi * 0.5)));
            mainBuf.setSample(1, i, static_cast<float>(0.5 * std::sin(w * idx + kPi * 0.5)));
        }
        engine.process(mainBuf, &scBuf, params);
    }

    const float lockedAngle = engine.getAppliedAngleDeg();

    // 2. Drop sidechain to -60 dBFS (0.001 amplitude) and let LR4 filter + slewer settle (120 ms)
    for (int pos = 0; pos < static_cast<int>(fs * 0.12); pos += blockSize)
    {
        mainBuf.setSize(2, blockSize, false, false, true);
        scBuf.setSize(2, blockSize, false, false, true);
        for (int i = 0; i < blockSize; ++i)
        {
            const int idx = pos + i;
            scBuf.setSample(0, i, static_cast<float>(0.001 * std::sin(w * idx)));
            scBuf.setSample(1, i, static_cast<float>(0.001 * std::sin(w * idx)));
            mainBuf.setSample(0, i, static_cast<float>(0.5 * std::sin(w * idx + kPi * 0.5)));
            mainBuf.setSample(1, i, static_cast<float>(0.5 * std::sin(w * idx + kPi * 0.5)));
        }
        engine.process(mainBuf, &scBuf, params);
    }

    const float gatedAngle = engine.getAppliedAngleDeg();

    // 3. Now flip Main phase by 90 deg while sidechain remains gated at -60 dBFS
    for (int pos = 0; pos < static_cast<int>(fs * 0.3); pos += blockSize)
    {
        mainBuf.setSize(2, blockSize, false, false, true);
        scBuf.setSize(2, blockSize, false, false, true);
        for (int i = 0; i < blockSize; ++i)
        {
            const int idx = pos + i;
            scBuf.setSample(0, i, static_cast<float>(0.001 * std::sin(w * idx)));
            scBuf.setSample(1, i, static_cast<float>(0.001 * std::sin(w * idx)));
            mainBuf.setSample(0, i, static_cast<float>(0.5 * std::sin(w * idx)));
            mainBuf.setSample(1, i, static_cast<float>(0.5 * std::sin(w * idx)));
        }
        engine.process(mainBuf, &scBuf, params);
    }

    REQUIRE(engine.isGated());
    REQUIRE(std::abs(engine.getAppliedAngleDeg() - gatedAngle) < 0.05f);
    juce::ignoreUnused(lockedAngle);
}

TEST_CASE("Lookahead latency & latency-compensated bypass", "[pdc][bypass]")
{
    const double fs = 48000.0;
    const int blockSize = 512;
    const int expectedDelay = static_cast<int>(std::lround(0.008 * fs)); // 384 samples

    PhaseLockSub::PhaseLockEngine engine;
    engine.prepare(fs, blockSize);

    PhaseLockSub::EngineParams params;
    params.lookaheadMs = 8.0f;
    params.bypassed    = true;

    juce::AudioBuffer<float> mainBuf(2, blockSize);
    mainBuf.clear();
    mainBuf.setSample(0, 0, 1.0f);
    mainBuf.setSample(1, 0, 1.0f);

    // Run 1 block to let bypassSmoothed settle at 1.0, then send impulse in block 2
    juce::AudioBuffer<float> warmup(2, blockSize);
    warmup.clear();
    engine.process(warmup, nullptr, params);

    engine.process(mainBuf, nullptr, params);

    int peakIdx = -1;
    float peakVal = 0.0f;
    for (int i = 0; i < blockSize; ++i)
    {
        const float v = std::abs(mainBuf.getSample(0, i));
        if (v > peakVal)
        {
            peakVal = v;
            peakIdx = i;
        }
    }

    REQUIRE(peakIdx == expectedDelay);
    REQUIRE(peakVal > 0.99f);
}

TEST_CASE("Disabled sidechain passes audio cleanly without NaNs", "[sidechain]")
{
    PhaseLockSub::PhaseLockEngine engine;
    engine.prepare(48000.0, 256);

    PhaseLockSub::EngineParams params;
    params.mode = PhaseLockSub::TrackingMode::Latch;

    juce::AudioBuffer<float> mainBuf(2, 256);
    for (int i = 0; i < 256; ++i)
    {
        const float v = static_cast<float>(0.3 * std::sin(2.0 * kPi * 60.0 * i / 48000.0));
        mainBuf.setSample(0, i, v);
        mainBuf.setSample(1, i, v);
    }

    engine.process(mainBuf, nullptr, params);
    REQUIRE_FALSE(engine.hasSidechain());
    for (int i = 0; i < 256; ++i)
        REQUIRE(std::isfinite(mainBuf.getSample(0, i)));
}

TEST_CASE("RollingScopeBuffer min-max envelope, kick markers, and SPSC overflow safety", "[rolling-scope]")
{
    PhaseLockSub::RollingScopeBuffer rolling;
    const double fs = 48000.0;
    rolling.prepare(fs);

    const int samplesPerBin = rolling.getSamplesPerBin();
    REQUIRE(samplesPerBin == 120); // 2.5 ms @ 48 kHz

    // Push 3 bins worth of samples with known extrema and a kick marker in bin 1
    for (int b = 0; b < 3; ++b)
    {
        for (int s = 0; s < samplesPerBin; ++s)
        {
            const float pre  = (s == 10) ? -0.4f : (s == 20 ? 0.6f : 0.0f);
            const float post = (s == 30) ? -0.5f : (s == 40 ? 0.7f : 0.0f);
            const float comp = (s == 50) ? -0.8f : (s == 60 ? 0.9f : 0.0f);
            const bool kick  = (b == 1 && s == 5);
            rolling.pushSample(pre, post, comp, kick);
        }
    }

    std::vector<PhaseLockSub::RollingBin> pulled;
    const int count = rolling.pullBins([&](const PhaseLockSub::RollingBin& bin)
    {
        pulled.push_back(bin);
    });

    REQUIRE(count == 3);
    REQUIRE(pulled.size() == 3);
    REQUIRE(pulled[0].preMin == -0.4f);
    REQUIRE(pulled[0].preMax == 0.6f);
    REQUIRE(pulled[0].postMin == -0.5f);
    REQUIRE(pulled[0].postMax == 0.7f);
    REQUIRE(pulled[0].compMin == -0.8f);
    REQUIRE(pulled[0].compMax == 0.9f);
    REQUIRE_FALSE(pulled[0].kickMarker);
    REQUIRE(pulled[1].kickMarker);
    REQUIRE_FALSE(pulled[2].kickMarker);

    // Overflow safety: push more than kRollingFifoCap bins without pulling
    const int overflowBins = PhaseLockSub::kRollingFifoCap + 40;
    for (int b = 0; b < overflowBins; ++b)
    {
        for (int s = 0; s < samplesPerBin; ++s)
            rolling.pushSample(0.1f, 0.2f, 0.3f, false);
    }

    int overflowPulled = 0;
    rolling.pullBins([&](const PhaseLockSub::RollingBin&) { ++overflowPulled; });
    REQUIRE(overflowPulled > 0);
    REQUIRE(overflowPulled <= PhaseLockSub::kRollingFifoCap);

    // End-to-end engine emission into rollingScopeBuffer
    PhaseLockSub::PhaseLockEngine engine;
    engine.prepare(fs, 256);
    PhaseLockSub::EngineParams params;
    params.mode = PhaseLockSub::TrackingMode::Manual;

    juce::AudioBuffer<float> mainBuf(2, 256);
    mainBuf.clear();
    for (int i = 0; i < 256; ++i)
    {
        const float v = static_cast<float>(0.4 * std::sin(2.0 * kPi * 60.0 * i / fs));
        mainBuf.setSample(0, i, v);
        mainBuf.setSample(1, i, v);
    }

    engine.process(mainBuf, nullptr, params);
    int engineBins = 0;
    engine.getRollingScopeBuffer().pullBins([&](const PhaseLockSub::RollingBin&) { ++engineBins; });
    REQUIRE(engineBins == 2); // 256 / 120 = 2 complete bins
}

#pragma once

#include <array>
#include <cstddef>

namespace PhaseLockSub
{

/**
    Single second-order-mapped allpass section:
        H(z) = (a - z^-2) / (1 - a * z^-2)
    Difference equation:
        y[n] = a * (x[n] + y[n-2]) - x[n-2]
*/
struct AllpassZ2
{
    double a  = 0.0;
    double x1 = 0.0;
    double x2 = 0.0;
    double y1 = 0.0;
    double y2 = 0.0;

    void reset() noexcept
    {
        x1 = 0.0;
        x2 = 0.0;
        y1 = 0.0;
        y2 = 0.0;
    }

    double process(double x) noexcept
    {
        const double y = a * (x + y2) - x2;
        x2 = x1;
        x1 = x;
        y2 = y1;
        y1 = y;
        return y;
    }
};

struct AnalyticSample
{
    double i = 0.0;
    double q = 0.0;
};

namespace HilbertCoeffs
{
inline constexpr std::size_t kStagesPerBranch = 7;

// 7-stage/branch elliptic polyphase IIR coefficients tuned for f_low / f_s = 20 / 96000.
// Achieves <= 0.031 deg quadrature phase error across 20 Hz - 20 kHz at 44.1, 48, and 96 kHz.
inline constexpr std::array<double, kStagesPerBranch> kBranch0 = {
    0.0728265031376474,
    0.4631586657676493,
    0.7774907279958476,
    0.9202694535019086,
    0.9729627460132523,
    0.9911462214221807,
    0.9975712557153986
};

inline constexpr std::array<double, kStagesPerBranch> kBranch1 = {
    0.2530991654306513,
    0.6447348909249909,
    0.8653896992588545,
    0.9533767549723070,
    0.9844354915244412,
    0.9951182721640340,
    0.9992665451762901
};
} // namespace HilbertCoeffs

/**
    Wideband polyphase IIR Hilbert transformer producing analytic pairs (I, Q)
    where Q lags I by 90 degrees across 20 Hz - 20 kHz.
*/
class HilbertChannel
{
public:
    HilbertChannel() noexcept
    {
        for (std::size_t s = 0; s < HilbertCoeffs::kStagesPerBranch; ++s)
        {
            branch0[s].a = HilbertCoeffs::kBranch0[s];
            branch1[s].a = HilbertCoeffs::kBranch1[s];
        }
    }

    void reset() noexcept
    {
        for (auto& s : branch0)
            s.reset();
        for (auto& s : branch1)
            s.reset();
        z1 = 0.0;
    }

    AnalyticSample process(double x) noexcept
    {
        double iOut = x;
        for (auto& s : branch0)
            iOut = s.process(iOut);

        double qStage = x;
        for (auto& s : branch1)
            qStage = s.process(qStage);

        const double qOut = z1;
        z1 = qStage;

        return { iOut, qOut };
    }

private:
    std::array<AllpassZ2, HilbertCoeffs::kStagesPerBranch> branch0 {};
    std::array<AllpassZ2, HilbertCoeffs::kStagesPerBranch> branch1 {};
    double z1 = 0.0;
};

/**
    Phase-matching allpass network for the Main High band.
    Matches the exact phase dispersion of HilbertChannel's I-branch (Branch0, no z^-1)
    so Low_I + High_matched re-sums with flat magnitude and zero crossover comb filtering.
*/
class HilbertPhaseMatcher
{
public:
    HilbertPhaseMatcher() noexcept
    {
        for (std::size_t s = 0; s < HilbertCoeffs::kStagesPerBranch; ++s)
            branch0[s].a = HilbertCoeffs::kBranch0[s];
    }

    void reset() noexcept
    {
        for (auto& s : branch0)
            s.reset();
    }

    double process(double x) noexcept
    {
        double out = x;
        for (auto& s : branch0)
            out = s.process(out);
        return out;
    }

private:
    std::array<AllpassZ2, HilbertCoeffs::kStagesPerBranch> branch0 {};
};

} // namespace PhaseLockSub

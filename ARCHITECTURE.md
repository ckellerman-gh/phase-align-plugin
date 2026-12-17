# PhaseLockSub Architecture

**PhaseLockSub** is a clean-room, open-source C++20 / JUCE 8 Audio Unit (`aufx`) and Standalone plugin for dynamic low-end phase alignment between a stereo main bass/sub track and an auxiliary sidechain kick input.

---

## 1. File-by-File Map

| Layer | File | Responsibility & Key Types / Symbols |
| --- | --- | --- |
| Build | `CMakeLists.txt` | CMake 3.22+ build configuration, `FetchContent` for JUCE `8.0.12` and Catch2 `v3.8.1`, `PhaseLockSub` (`AU`, `Standalone`) and `PhaseLockSubTests` targets. |
| Docs | `ARCHITECTURE.md` | System architecture, signal flow, Hilbert network & PDC design, threading model, and debugging playbook. |
| Plugin Core | `Source/PluginProcessor.h` / `.cpp` | `PhaseLockSubProcessor`: stereo main + optional stereo/mono sidechain bus layout, `AudioProcessorValueTreeState` (`apvts`), `AsyncUpdater` latency reporting (`setLatencySamples()`), lock-free `processBlock`. |
| Plugin UI | `Source/PluginEditor.h` / `.cpp` | `PhaseLockSubEditor`: resizable dark utility UI (`760x540` default), `ANALYZER`/`HELP` tabs, `FREEZE` toggle, 30 Hz `juce::Timer` polling telemetry, `ScopeBuffer`, and `RollingScopeBuffer`, APVTS attachments. |
| DSP | `Source/DSP/Parameters.h` | `Params` IDs (`crossover`, `mode`, `lookahead`, `slew`, `trim`, `bypass`), `TrackingMode` enum (`Latch`, `Track`, `Manual`), `createParameterLayout()`. |
| DSP | `Source/DSP/HilbertNetwork.h` | `AllpassZ2`, `HilbertChannel`, `HilbertPhaseMatcher`: 7-stage/branch double-precision elliptic polyphase IIR Hilbert transformer (`0.031°` max quadrature error, 20 Hz–20 kHz at 44.1/48/96 kHz). |
| DSP | `Source/DSP/LookaheadDelay.h` | `LookaheadDelay`: pre-allocated power-of-2 ring buffer delaying analytic sub L/R, matched high L/R, dry L/R, kick `I`, and kick onset trigger by `0–15 ms` with click-free tap crossfade. |
| DSP | `Source/DSP/PhaseDetector.h` | `PhaseDetector`: cross-analytic product $Z_k Z_s^*$, energy-weighted Re/Im smoothing, `-48 dBFS` dual energy gate, sidechain onset detector, `Latch`/`Track`/`Manual` state machine, shortest-path circular slewer. |
| DSP | `Source/DSP/PhaseLockEngine.h` | `PhaseLockEngine`: owns LR4 crossovers (`juce::dsp::LinkwitzRileyFilter`), Hilbert networks, `LookaheadDelay`, `PhaseDetector`, correlation meter, and 5 ms dry/wet bypass crossfade. |
| UI | `Source/UI/ScopeBuffer.h` | `ScopeBuffer`, `ScopeFrame`: lock-free `juce::AbstractFifo` ring of 4 fixed-size (`512`-point) kick-triggered oscilloscope snapshots with free-run fallback. |
| UI | `Source/UI/RollingScopeBuffer.h` | `RollingScopeBuffer`, `RollingBin`: lock-free `juce::AbstractFifo` ring of 2.5 ms min/max envelope bins for the 1.5 s rolling oscilloscope. |
| UI | `Source/UI/LookAndFeel.h` / `.cpp` | `PhaseLockLookAndFeel`: dark utility palette, custom rotary knob & segmented button styling. |
| UI | `Source/UI/OscilloscopeComponent.h` / `.cpp` | `OscilloscopeComponent`: renders 48 ms cycle scope (Pre-Aligned Sub, Post-Aligned Sub, Kick + Sub Sum) with trigger marker and freeze state. |
| UI | `Source/UI/RollingScopeComponent.h` / `.cpp` | `RollingScopeComponent`: renders 1.5 s scrolling min/max envelope analyzer beneath the cycle scope with kick onset markers and freeze state. |
| UI | `Source/UI/HelpComponent.h` / `.cpp` | `HelpComponent`: scrollable reference tab breaking down signal flow, controls, modes, analyzers, freeze, and telemetry. |
| UI | `Source/UI/TelemetryBarComponent.h` / `.cpp` | `TelemetryBarComponent`: bipolar low-band phase correlation meter (`-1.0` to `+1.0`), numeric rotation angle readout, and status badge. |
| Tests | `Tests/DspTests.cpp` | Catch2 unit tests verifying flat LR4+Hilbert re-summation, 90° quadrature down to 25–30 Hz, `Latch`/`Track` 180° phase locking (`>0.95` correlation, click-free), `-48 dBFS` energy gate, PDC/bypass, and disabled sidechain safety. |

---

## 2. End-to-End Data & Signal Flow

```
Main Stereo (L, R)
  ├──► LR4 LP (24 dB/oct) ──► Main_Low (L, R) ──► HilbertChannel (I_sL/R, Q_sL/R) ──┐
  │                                                                                   ▼
  ├──► LR4 HP (24 dB/oct) ──► Main_High (L, R) ─► HilbertPhaseMatcher (Branch0) ──► LookaheadDelay (0..15 ms)
  │                                                                                   │
  └──► Dry (L, R) ───────────────────────────────────────────────────────────────────►├──► Bypass Crossfade (5 ms) ──► Main Out (L, R)
                                                                                      │
Sidechain (Disabled / Mono / Stereo → Mono)                                           │
  └──► LR4 LP (24 dB/oct) ──► SC_Low ──► HilbertChannel (I_k, Q_k) ──────────────────►┤ (I_k & delayed kickOnset)
                                              │                                       │
                                              ▼                                       ▼
                                       PhaseDetector (undelayed)               Phase Rotation:
                                    Z_err = Z_k * conj(Z_s)                    y_low = I_s*cos(θ) - Q_s*sin(θ)
                                    Onset + -48 dBFS Gate + Latch/Track        out   = y_low + High_matched
                                    Circular Slew ──► θ(n) ───────────────────►┘
```

### Key DSP Design Choices
1. **7-Stage Elliptic Polyphase IIR Hilbert Network:**
   - Two parallel branches of 7 second-order-mapped allpass sections $H(z) = \frac{a - z^{-2}}{1 - a z^{-2}}$ in double precision, with a trailing $z^{-1}$ on `Branch1` ($Q$).
   - Tuned for $f_{\text{low}}/f_s = 20/96000$, achieving `0.0307°` max quadrature phase error across `20 Hz–20 kHz` at `44.1 kHz`, `48 kHz`, and `96 kHz` with zero FFT latency.
2. **Crossover Phase Alignment:**
   - `Main_High` passes through `HilbertPhaseMatcher` (an exact copy of `Branch0` without $z^{-1}$). At `θ = 0°`, `Low_I` and `High_matched` share identical allpass phase dispersion, so `Low_I + High_matched` re-sums with flat magnitude (`< 0.05 dB` ripple) and zero crossover comb filtering.
3. **Lookahead & PDC Budget:**
   - Detection runs on the *undelayed* `Main_Low` and `SC_Low` analytic signals, while `Main_Low (I, Q)`, `Main_High_matched`, `Dry`, `I_k`, and `kickOnset` pass through `LookaheadDelay` (`0–15 ms`, default `8 ms`).
   - Exact integer `lookaheadSamples = round(lookaheadMs * 0.001 * fs)` is reported to the host via `setLatencySamples()`.
   - `Bypass` crossfades between delayed `Dry` and `Wet` over 5 ms so bypass toggling is both click-free and latency-compensated.

---

## 3. Threading & Concurrency Boundaries

| Execution Context | Owned State | Synchronization |
| --- | --- | --- |
| **Audio Thread (`processBlock`)** | `PhaseLockEngine` (filters, Hilbert states, `LookaheadDelay`, `PhaseDetector`), `ScopeBuffer` producer index | 100% lock-free & allocation-free. Reads APVTS `std::atomic<float>*` parameter values. Writes `std::atomic<float>` / `std::atomic<bool>` telemetry and pushes `ScopeFrame`s via `juce::AbstractFifo`. Requests latency updates via `triggerAsyncUpdate()`. |
| **Message / UI Thread (`PluginEditor`, `AsyncUpdater`)** | JUCE UI components, `APVTS` attachments, `ScopeFrame` display copy | 30 Hz `juce::Timer` pulls latest `ScopeFrame` from `ScopeBuffer::pullLatest()` and reads atomic telemetry. `handleAsyncUpdate()` calls `setLatencySamples()` on the message thread when lookahead changes. |

---

## 4. Self-Debugging Playbook

### Configure, Build, and Test
```bash
# Configure (pass -DFETCHCONTENT_BASE_DIR="$HOME/.cache/cmake-fetchcontent" in sibling worktrees)
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCOPY_PLUGIN_AFTER_BUILD=FALSE

# Build AU, Standalone, and unit tests
cmake --build build --parallel

# Run Catch2 DSP unit tests
ctest --test-dir build --output-on-failure
```

### Standalone & Audio Unit Validation (`auval`)
```bash
# Launch Standalone for quick UI/DSP testing
open build/PhaseLockSub_artefacts/Release/Standalone/PhaseLockSub.app

# Install AU component and validate with auval (type: aufx, subtype: Plsb, manufacturer: Plsa)
cp -R build/PhaseLockSub_artefacts/Release/AU/PhaseLockSub.component ~/Library/Audio/Plug-Ins/Components/
killall -9 AudioComponentRegistrar || true
auval -v aufx Plsb Plsa
```

### Common Failure Modes
- **Sidechain bus disabled or mono:** `processBlock` checks `getBusCount(true) > 1 && getBus(true, 1)->isEnabled() && getChannelCountOfBus(true, 1) > 0` before accessing sidechain channels; otherwise sidechain feeds silence and `hasSidechain` telemetry reports `false`.
- **Stale AU metadata in macOS/Logic Pro:** After rebuilding the `.component`, run `killall -9 AudioComponentRegistrar || true` before `auval`.
- **FetchContent cache in worktrees:** Use `-DFETCHCONTENT_BASE_DIR="$HOME/.cache/cmake-fetchcontent"` and `-DCOPY_PLUGIN_AFTER_BUILD=FALSE` when working in sibling feature worktrees.

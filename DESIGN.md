# Glitch FX — DSP & Architecture Design

## Signal Flow

```text
Stereo Input (dry)
  │
  ├──► [Dry Path] ────────────────────────────────────────────────────────────┐
  │                                                                           │
  ▼                                                                           │
[TimingClock] (Host BPM/PPQ or internal 128 BPM fallback)                     │
  │                                                                           │
  ▼                                                                           │
[1. SliceEngine]          2 / 4 / 8 / 16 / 32 equal bar slices,               │
  │                       reorder + micro-loop freeze, 4 ms cosine crossfade  │
  ▼                                                                           │
[2. StutterEngine]        1/64..1/4 note (sync) or 15..500 ms (free)          │
  │                       1.5 ms loop-edge micro-fade, beat-edge recapture    │
  ▼                                                                           │
[3. GranularPitchEngine]  Up to 16 Hann-windowed grains, -12..+12 semitones,  │
  │                       DENSITY spawn/size scaling, 12-band real-time       │
  │                       formant envelope transfer EQ, equal-power blend     │
  ▼                                                                           │
[4. GateEngine]           16-step rhythmic dropout matrix, 0% full on to      │
  │                       100% full mute, 3 ms attack / 4 ms release          │
  ▼                                                                           │
[5. Dry/Wet + Safety] ◄───────────────────────────────────────────────────────┘
  Equal-power mix: dry * cos(mix * π/2) + wet * sin(mix * π/2)
  Soft-clipper safety: linear inside [-0.92, +0.92], tanh knee above ±0.92
  NaN/Inf sanitization on input and output
  │
  ▼
Stereo Output
```

## GLITCH Macro Scaling Math

Let $M = \text{clamp}(\text{GLITCH}, 0, 1)$.

- **SliceEngine**: For any slice where `sourceSlice[i] != i` or `frozen[i] == 1`, the wet mix smoothly follows $M$ (5 ms one-pole smoothing). Straight identity slices pass through dry. At $M = 0$, the entire stage is transparent.
- **StutterEngine**: Stutter engages over the trailing fraction $M$ of each beat (`beatFrac >= 1.0 - M`) with a 2 ms engage/disengage crossfade scaled by $M$. Each new beat boundary (or after 4 repeats max) recaptures fresh live audio from the continuous ring buffer so chords and transients never stall on stale audio or startup silence.
- **GranularPitchEngine**:
  - Effective shift: $P_{\text{eff}} = P_{\text{user}} \cdot M$ (semitones).
  - Effective granular blend: $W_{\text{grain}} = \text{clamp}(M \cdot (0.30 + 0.70 \cdot \max(|P_{\text{user}}| / 12 \cdot 1.5,\ D)), 0, 1)$, blended via equal-power `cos/sin` crossfade.
  - Grain duration scales from 52 ms (sparse) to 115 ms (dense); spawn interval scales exponentially from 95 ms to 11 ms.
- **GateEngine**: Effective gate depth is $G_{\text{eff}} = G_{\text{user}} \cdot M$. Each of the 16 steps holds a normalized priority threshold $t_i \in [0, 1]$:
  - $G_{\text{eff}} \le 0.001 \implies$ gain = `1.0` (all steps open)
  - $G_{\text{eff}} \ge 0.999 \implies$ gain = `0.0` (all steps muted)
  - Intermediate values smoothly crossfade each step closed over a narrow window around its threshold, producing musical rhythmic dropouts as `GATE` sweeps upward.

## Real-Time Formant Preservation

Rather than using FFT phase vocoding (which introduces frame latency and transient smearing unsuitable for tight EDM stutters), `GranularPitchEngine` performs **zero-latency, zero-allocation formant envelope transfer** in the time domain:

1. **Dual Analysis Filterbank**: 12 log-spaced RBJ bandpass filters ($100\text{ Hz} \dots 10\text{ kHz}$, $Q = 1.65$) analyze both the pre-shift mono sum ($x_{\text{ref}}$) and the pitch-shifted granular mono sum ($x_{\text{shift}}$).
2. **Envelope Tracking**: Asymmetric one-pole RMS followers ($\tau_{\text{att}} = 6\text{ ms}$, $\tau_{\text{rel}} = 28\text{ ms}$) estimate spectral energy per band.
3. **Energy-Normalized Gain Ratio**: Every 32 samples (control rate), each band computes:
   $$\Delta_k = \text{clamp}\!\left(20 \log_{10} \frac{\text{RMS}_{\text{ref},k} \cdot \sqrt{E_{\text{shift}}/E_{\text{ref}}} + \varepsilon}{\text{RMS}_{\text{shift},k} + \varepsilon},\ -11\text{ dB},\ +11\text{ dB}\right)$$
   scaled by `formantAmount = clamp(|pitchSmooth| / 3.0, 0, 1)` and band presence weighting.
4. **Synthesis Peaking EQ Cascade**: 12 matched stereo RBJ peaking EQ filters smoothly interpolate toward $\Delta_k$ and imprint the original signal's formant envelope onto the shifted granular output. At 0 semitones shift, all EQ gains converge to 0 dB (identity bypass).

On a synthetic dual-formant vowel signal (650 Hz / 1900 Hz) shifted up **+12 semitones**, `DspSmokeTest` measures F1/F2 band energy ratio moving from `2.15` (dry) to `2.14` (shifted + formant-preserved).

## Thread Safety & Real-Time Guarantees

- **Zero Audio-Thread Allocations**: All ring buffers, capture buffers, grain slots (fixed array of 16), biquad filter banks, and scratch buffers are pre-allocated in `prepareToPlay`.
- **Lock-Free Pattern Randomization**: `GlitchDSPChain` holds a double-buffered `std::array<PatternSnapshot, 2>`. Clicking **RANDOMIZE** or restoring XML state writes to the inactive slot and publishes the new index with `std::memory_order_release`; the audio thread reads it with `std::memory_order_acquire` — zero mutexes, zero torn reads.
- **Lock-Free UI Telemetry**: Playhead gate step, active slice index/source/freeze state, gate gain, stutter activity, and BPM are published once per block via relaxed `std::atomic` variables and polled by the editor at 30 Hz.
- **Denormal & Safety Protection**: `juce::ScopedNoDenormals` in `processBlock`, explicit tiny-state flushing inside every biquad filter, input/output `std::isfinite` sanitization, and soft-clip output limiting.
- **Pure C++ DSP Core**: Headers under `Source/DSP/` have zero JUCE dependencies and compile cleanly with strict `-Wall -Wextra -Wpedantic -Werror`.

## UI Architecture

- Fixed **820 × 540** dark cyber-console layout built with custom `GlitchLookAndFeel` (`juce::LookAndFeel_V4` subclass).
- Symmetrical **3 — [GLITCH MACRO] — 3** control deck:
  - Left wing (*Time & Rhythm*): `STUTTER`, `GATE`, `SLICE`
  - Centerpiece (*Macro Engine*): Large 216×216 **GLITCH** rotary dial with dual neon arc meter, tick ring, glowing tip indicator, and live readout
  - Right wing (*Grain & Mix*): `PITCH` (bipolar center-zero arc), `DENSITY`, `DRY/WET`
- Header bar with live BPM/SYNC badge, `TEMPO SYNC` LED pill toggle, and `RANDOMIZE` shuffle button.
- Bottom live visualizer deck displaying the 16-step gate dropout matrix and dynamic 2–32 slice order/freeze map with real-time playheads.

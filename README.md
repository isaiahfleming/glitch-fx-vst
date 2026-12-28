# Glitch FX v2.0 — Granular Glitch & Sample-to-Texture VST3 / AU Plugin

**Glitch FX v2.0** is a standalone C++20 / JUCE 8 VST3 (and macOS AU) plugin built for electronic dance music production. It combines a **Sample-to-Texture engine** (morphing smoothly from short rhythmic glitch bursts to lush evolving atmospheric pads) with independent, toggleable granular glitch stages: **Stutter**, **16-Step Gate**, **Rhythmic Slice**, and **Formant-Preserving Granular Pitch**.

## What's New in v2.0.0
- **Independent Per-Effect Toggle Switches**: Dedicated illuminated ON/OFF power pills for **STUTTER**, **GATE**, **SLICE**, **PITCH**, and **TEXTURE** (default: `TEXTURE` + `STUTTER` ON; others OFF) with 5 ms click-free crossfade bypass.
- **Drag-and-Drop Sample Input**: Drag any `WAV`, `AIFF`, `FLAC`, `OGG`, or `MP3` directly onto the plugin UI (or click `LOAD`), switch between `TRACK` and `SAMPLE` source, and audition/drone immediately via `HOLD`, MIDI notes, or host transport.
- **Sample-to-Texture Engine (`TextureEngine.h`)**:
  - **TEXTURE MODE (`GLITCH ◄──► PAD`)**: Continuous 0–100% morph from tight rhythmic Tukey glitch bursts → hybrid overlapping clouds → long evolving Hann atmospheric pads with built-in 2-stage allpass + 4-tap Hadamard FDN diffusion.
  - **TEX LENGTH**: Scales grain duration and atmospheric diffusion decay from ~60 ms bursts to multi-second pads.
  - **TEX DENSITY**: Scales concurrent stereo grain density from 2 sparse droplets up to 24 overlapping grains.
- **Redesigned 960×680 Macro Console UI**: Live waveform & animated grain playhead strip, dimmed bypassed modules, centerpiece **GLITCH** macro dial, and live 30 Hz Gate & Slice visualizers.
- **Cross-Platform CI**: Builds verified Windows 10+ x64 VST3, macOS Universal VST3 + AU (`.component` for Logic Pro), and Linux x86_64 VST3 artifacts via GitHub Actions.

## One-Line Build Commands
### Linux / macOS
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --target GlitchFX_VST3 GlitchFX_DspSmokeTest GlitchFX_Vst3HostTest -j
```
### Windows 10+ x64 (PowerShell)
```powershell
cmake -S . -B build -A x64 -DCMAKE_SYSTEM_VERSION=10.0; cmake --build build --config Release --target GlitchFX_VST3 GlitchFX_DspSmokeTest GlitchFX_Vst3HostTest --parallel
```

## Tests
```bash
./build/GlitchFX_DspSmokeTest
./build/GlitchFX_Vst3HostTest_artefacts/Release/GlitchFX_Vst3HostTest "build/GlitchFX_artefacts/Release/VST3/Glitch FX.vst3"
```

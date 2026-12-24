# Glitch FX

**Glitch FX** is a granular glitch multi-effect audio plugin built with **JUCE 8** and **C++20**, packaged as both a **VST3** plugin and a **Standalone** desktop application. Designed for electronic dance music (EDM) production, it combines bar-synced slicing, beat-repeat stutters, formant-preserving granular pitch shifting, and a 16-step rhythmic dropout gate behind a single centerpiece **GLITCH** macro knob.

## One-Line Build Commands

### Windows 10 / 11 (x86-64 PowerShell, static CRT — zero extra DLLs)

```powershell
cmake -S . -B build -A x64 -DCMAKE_SYSTEM_VERSION=10.0 -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release --target GlitchFX_VST3 GlitchFX_Standalone GlitchFX_DspSmokeTest GlitchFX_Vst3HostTest --parallel
```

Or run the included helper script (builds, checks `dumpbin /exports`, runs both tests, and prints the install command):

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build-windows.ps1
```

Drop directly into your Windows 10 VST3 folder (Administrator PowerShell):

```powershell
Copy-Item -Path "build\GlitchFX_artefacts\Release\VST3\Glitch FX.vst3" -Destination "C:\Program Files\Common Files\VST3" -Recurse -Force
```

### Linux / macOS One-Line CMake Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release --target GlitchFX_VST3 GlitchFX_Standalone GlitchFX_DspSmokeTest GlitchFX_Vst3HostTest --parallel
```

- **macOS Universal Binary (Apple Silicon + Intel)**: add `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`
- **Local JUCE checkout (skip FetchContent download)**: add `-DJUCE_DIR=/path/to/JUCE`
- **Run both verification tests after building**:
  - `./build/GlitchFX_DspSmokeTest`
  - `./build/GlitchFX_Vst3HostTest_artefacts/Release/GlitchFX_Vst3HostTest "build/GlitchFX_artefacts/Release/VST3/Glitch FX.vst3"`

## Platform Targets & Automated CI

| Platform | Target Architecture | How to Get `Glitch FX.vst3` |
|---|---|---|
| **Windows 10+** | `x86_64` (MSVC, static CRT) | Automated via `.github/workflows/build-vst3.yml` (`windows-2022`), `scripts/build-windows.ps1`, or the one-line PowerShell command above |
| **macOS 11+** | Universal (`arm64;x86_64`) | Automated via `.github/workflows/build-vst3.yml` (`macos-14`) or local one-line CMake command |
| **Linux** | `x86_64` | Prebuilt ready-to-drop bundle (`Glitch-FX-Linux-x86_64-VST3.zip`), built & host-tested on Linux, **or** via GitHub Actions CI |

Push this folder to GitHub to trigger **Build Glitch FX VST3** (`.github/workflows/build-vst3.yml`). It compiles on **Windows 10+ x64**, **macOS Universal**, and **Linux x86_64**, checks exported VST3 entry points (`GetPluginFactory`, `InitDll`/`ExitDll` on Windows, `ModuleEntry`/`ModuleExit` on Linux, `bundleEntry`/`bundleExit` on macOS), runs both `GlitchFX_DspSmokeTest` and `GlitchFX_Vst3HostTest`, and uploads ready-to-drop ZIP artifacts (and attaches them to GitHub Releases on `v*` tags).

## Drop-In VST3 Installation Paths

Unzip and copy `Glitch FX.vst3` straight into your DAW's VST3 folder, then rescan plugins:

- **Windows 10 / 11**: `C:\Program Files\Common Files\VST3\`
- **macOS**: `~/Library/Audio/Plug-Ins/VST3/` (user) or `/Library/Audio/Plug-Ins/VST3/` (system)
- **Linux**: `~/.vst3/` (user) or `/usr/lib/vst3/` (system)

## Features & Parameters

| Parameter | Range | Default | Behavior |
|---|---|---|---|
| **GLITCH** (Macro) | 0% – 100% | 50% | Centerpiece macro scaling slice reorder/freeze mix, stutter duty/intensity, granular pitch shift depth, grain wet blend, and gate dropout depth together. |
| **STUTTER** | `1/64` – `1/4` note (Sync ON) / `15 ms` – `500 ms` (Sync OFF) | `1/32` (25%) | Stereo buffer repeat with raised-cosine micro-fade envelopes and automatic beat-boundary recapture. |
| **GATE** | 0% – 100% | 35% | 16-step rhythmic dropout gate sweeping smoothly from full on (0%) through rhythmic dropouts to full mute (100%), with 3 ms / 4 ms click-free smoothing. |
| **SLICE** | `2`, `4`, `8`, `16`, `32` | `8` | Chops the rolling 1-bar stereo buffer into equal slices and reorders/freezes them with raised-cosine crossfading. |
| **PITCH** | `-12` to `+12` semitones | `0.0 st` | Multi-grain stereo pitch shifter with zero-latency real-time 12-band formant preservation. |
| **DENSITY** | 0% – 100% | 50% | Scales grain duration (~52–115 ms), spawn interval (~95–11 ms), overlap, and stereo spread from sparse rhythmic droplets to lush clouds. |
| **DRY/WET** | 0% – 100% | 75% | Equal-power dry/wet mix followed by soft-clipper output safety protection. |
| **TEMPO SYNC** | On / Off | On | Switches timing between DAW host transport BPM/PPQ (128 BPM fallback for standalone) and free-running time mode. |
| **RANDOMIZE** | Button | — | Lock-free randomization of both the 32-slot slice reorder/freeze pattern and the 16-step gate dropout pattern. Saved in plugin state XML. |

## Build Prerequisites

- **CMake** 3.22+ and **Git**
- **C++20 compiler**: Visual Studio 2022 *Desktop development with C++* (Windows 10/11), Xcode Command Line Tools (macOS), or GCC 11+ (Linux)
- **Linux dependencies** (Debian/Ubuntu):
  ```bash
  sudo apt install build-essential cmake ninja-build git pkg-config \
    libasound2-dev libfreetype6-dev libfontconfig1-dev \
    libx11-dev libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev libxrender-dev \
    libgl1-mesa-dev
  ```

## Project Structure

```text
glitch-fx/
├── .github/workflows/build-vst3.yml  # Cross-platform CI (Win 10+ x64, macOS Universal, Linux x86_64)
├── scripts/build-windows.ps1         # Windows 10 x64 build, verify & install PowerShell script
├── CMakeLists.txt
├── README.md
├── DESIGN.md
├── Source/
│   ├── PluginProcessor.h / .cpp      # APVTS parameters, host transport, XML state
│   ├── PluginEditor.h / .cpp         # 820x540 macro-style dark EDM editor
│   ├── DSP/
│   │   ├── TimingClock.h             # Host BPM/PPQ sync + 128 BPM fallback clock
│   │   ├── SliceEngine.h             # Rolling 2/4/8/16/32 slice reorder & freeze
│   │   ├── StutterEngine.h           # 1/64..1/4 beat repeat with micro-fades
│   │   ├── GranularPitchEngine.h     # 16-grain pitch shift + formant filterbank
│   │   ├── GateEngine.h              # 16-step rhythmic gate with smooth envelopes
│   │   └── GlitchDSPChain.h          # Full chain, macro scaling, lock-free patterns
│   └── UI/
│       ├── GlitchLookAndFeel.h / .cpp # Custom LookAndFeel_V4 & live visualizers
└── Tests/
    ├── DspSmokeTest.cpp              # Standalone headless DSP verification suite
    └── Vst3HostTest.cpp              # Real JUCE VST3PluginFormat host-load verifier
```

See [`DESIGN.md`](DESIGN.md) for the DSP chain diagram, macro scaling equations, formant preservation design, and thread-safety guarantees.

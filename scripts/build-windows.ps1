<#
.SYNOPSIS
    Builds Glitch FX VST3 + Standalone for Windows 10+ x86-64 (MSVC Release),
    verifies VST3 exports, runs DSP & real VST3 host-load tests, and prints
    the exact drop-in install command.
.EXAMPLE
    powershell -ExecutionPolicy Bypass -File scripts\build-windows.ps1
#>
param(
    [string]$BuildDir = "build-win64",
    [string]$JuceDir = "",
    [switch]$Install
)

$ErrorActionPreference = "Stop"

Write-Host "=== Configuring Glitch FX (Windows 10+ x86-64 Release, static CRT) ===" -ForegroundColor Cyan
$cmakeArgs = @(
    "-S", ".",
    "-B", $BuildDir,
    "-A", "x64",
    "-DCMAKE_SYSTEM_VERSION=10.0",
    "-DCMAKE_BUILD_TYPE=Release",
    "-DGLITCHFX_BUILD_TESTS=ON",
    '-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded$<$<CONFIG:Debug>:Debug>'
)
if ($JuceDir -ne "") {
    $cmakeArgs += "-DJUCE_DIR=$JuceDir"
}

& cmake @cmakeArgs
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed." }

Write-Host "=== Building GlitchFX_VST3, GlitchFX_Standalone, and Tests ===" -ForegroundColor Cyan
& cmake --build $BuildDir --config Release --target GlitchFX_VST3 GlitchFX_Standalone GlitchFX_DspSmokeTest GlitchFX_Vst3HostTest --parallel
if ($LASTEXITCODE -ne 0) { throw "CMake build failed." }

$vst3Bundle = Join-Path $BuildDir "GlitchFX_artefacts\Release\VST3\Glitch FX.vst3"
$vst3Dll = Join-Path $vst3Bundle "Contents\x86_64-win\Glitch FX.vst3"
$smokeExe = Join-Path $BuildDir "Release\GlitchFX_DspSmokeTest.exe"
$hostExe = Join-Path $BuildDir "GlitchFX_Vst3HostTest_artefacts\Release\GlitchFX_Vst3HostTest.exe"

if (-not (Test-Path $vst3Dll)) { throw "Missing VST3 binary: $vst3Dll" }

Write-Host "=== Running DSP Smoke Test ===" -ForegroundColor Cyan
& $smokeExe
if ($LASTEXITCODE -ne 0) { throw "DSP Smoke Test failed." }

Write-Host "=== Running VST3 Host-Load Test ===" -ForegroundColor Cyan
& $hostExe $vst3Bundle
if ($LASTEXITCODE -ne 0) { throw "VST3 Host-Load Test failed." }

$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
if (Test-Path $vswhere) {
    $dumpbin = & $vswhere -latest -find "VC\Tools\MSVC\**\bin\Hostx64\x64\dumpbin.exe" | Select-Object -First 1
    if ($dumpbin) {
        Write-Host "=== Verifying VST3 Exports (dumpbin /exports) ===" -ForegroundColor Cyan
        $exports = & $dumpbin /exports $vst3Dll
        $exports | Select-String -Pattern "GetPluginFactory|InitDll|ExitDll"
    }
}

$dest = "C:\Program Files\Common Files\VST3"
Write-Host ""
Write-Host "SUCCESS! Ready-to-drop Windows 10 x86-64 VST3 bundle built at:" -ForegroundColor Green
Write-Host "  $vst3Bundle"
Write-Host ""
if ($Install) {
    Write-Host "Installing into $dest (requires Administrator)..." -ForegroundColor Cyan
    Copy-Item -Path $vst3Bundle -Destination $dest -Recurse -Force
    Write-Host "Installed! Rescan VST3 plugins in your DAW." -ForegroundColor Green
} else {
    Write-Host "Run this command in an Administrator PowerShell to drop it straight into your VST3 folder:" -ForegroundColor Yellow
    Write-Host "  Copy-Item -Path '$vst3Bundle' -Destination '$dest' -Recurse -Force"
}

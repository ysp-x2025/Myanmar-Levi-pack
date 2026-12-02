param(
    [string]$BuildRoot = "build",
    [string]$AndroidPlatform = "android-28",
    [string]$NdkHome = "",
    [string]$Generator = "Ninja"
)

$ErrorActionPreference = "Stop"
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = Resolve-Path (Join-Path $scriptDir "..")

function Resolve-NdkHome {
    if (-not [string]::IsNullOrWhiteSpace($NdkHome) -and (Test-Path $NdkHome)) {
        return (Resolve-Path $NdkHome).Path
    }
    if (-not [string]::IsNullOrWhiteSpace($env:ANDROID_HOME)) {
        $preferredNdk = Join-Path $env:ANDROID_HOME "ndk/28.2.13676358"
        if (Test-Path $preferredNdk) {
            return (Resolve-Path $preferredNdk).Path
        }
        $ndkRoot = Join-Path $env:ANDROID_HOME "ndk"
        if (Test-Path $ndkRoot) {
            $candidate = Get-ChildItem -Path $ndkRoot -Directory | Sort-Object Name -Descending | Select-Object -First 1
            if ($candidate) { return $candidate.FullName }
        }
    }
    if (-not [string]::IsNullOrWhiteSpace($env:ANDROID_NDK_HOME) -and (Test-Path $env:ANDROID_NDK_HOME)) {
        return (Resolve-Path $env:ANDROID_NDK_HOME).Path
    }
    throw "Android NDK not found. Set ANDROID_NDK_HOME or ANDROID_HOME."
}

$hostBuildDir = Join-Path $repoRoot "$BuildRoot-host"
cmake -S $repoRoot -B $hostBuildDir -G $Generator -DCMAKE_BUILD_TYPE=Release
cmake --build $hostBuildDir --target levi_generate_config shaping_test font_test config_test
ctest --test-dir $hostBuildDir --output-on-failure

$generatedConfigDir = ((Resolve-Path (Join-Path $hostBuildDir "generated-config")).Path -replace "\\", "/")
$ndk = Resolve-NdkHome
$toolchain = Join-Path $ndk "build/cmake/android.toolchain.cmake"
$androidBuildDir = Join-Path $repoRoot "$BuildRoot-arm64-v8a"

cmake -S $repoRoot -B $androidBuildDir -G $Generator `
    -DCMAKE_BUILD_TYPE=Release `
    -DCMAKE_TOOLCHAIN_FILE="$toolchain" `
    -DANDROID_ABI="arm64-v8a" `
    -DANDROID_PLATFORM="$AndroidPlatform" `
    -DANDROID_STL="c++_shared" `
    -DLEVI_PACKAGE_CONFIG_DIR="$generatedConfigDir"

cmake --build $androidBuildDir --target levi_package

$packFile = Join-Path $androidBuildDir "myanmar_unicode-0.1.0-arm64-v8a.levipack"
python3 (Join-Path $repoRoot "scripts/validate_levipack.py") $packFile

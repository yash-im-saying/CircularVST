param(
    [ValidateSet("Release", "Debug")]
    [string]$Config = "Release",
    [switch]$Clean,
    [switch]$EnableLto
)

$ErrorActionPreference = "Stop"

$vsPath = "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools"
$vcvars = Join-Path $vsPath "VC\Auxiliary\Build\vcvars64.bat"
$cmakeBin = Join-Path $vsPath "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin"
$ninjaBin = Join-Path $vsPath "Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"

if (-not (Test-Path $vcvars)) {
    throw "vcvars64.bat not found at $vcvars"
}

$preset = if ($Config -eq "Release") { "win-x64-ninja-release" } else { "win-x64-ninja-debug" }
$buildDir = if ($Config -eq "Release") { "build/release" } else { "build/debug" }

if ($Clean -and (Test-Path $buildDir)) {
    Remove-Item -Recurse -Force $buildDir
}

# Import vcvars64 environment cleanly into current PowerShell process
$envDump = cmd.exe /s /c "`"$vcvars`" >nul && set"
foreach ($line in $envDump) {
    if ($line -match '^([^=]+)=(.*)$') {
        [System.Environment]::SetEnvironmentVariable($matches[1], $matches[2], "Process")
    }
}
$env:PATH = "$cmakeBin;$ninjaBin;$env:PATH"

$ltoFlag = if ($EnableLto) { "-DCIRCULAR_ENABLE_LTO=ON" } else { "-DCIRCULAR_ENABLE_LTO=OFF" }
cmake --preset $preset $ltoFlag
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

cmake --build $buildDir --parallel
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

ctest --test-dir $buildDir --output-on-failure
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

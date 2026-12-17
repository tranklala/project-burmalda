param(
    [switch]$Clean,
    [switch]$RunTests,
    [string]$BuildDir = "build"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$compiler = "C:/msys64/ucrt64/bin/g++.exe"
$make = "C:/msys64/ucrt64/bin/mingw32-make.exe"

if (-not (Test-Path $compiler)) {
    throw "MinGW g++ not found at $compiler. Install MSYS2/UCRT64 or edit this script."
}
if (-not (Test-Path $make)) {
    throw "mingw32-make not found at $make. Install MSYS2/UCRT64 or edit this script."
}

$buildPath = Join-Path $root $BuildDir
if ($Clean -and (Test-Path $buildPath)) {
    Write-Host "Removing $buildPath"
    Remove-Item -Recurse -Force $buildPath
}

Push-Location $root
try {
    cmake -S . -B $BuildDir -G "MinGW Makefiles" `
        -DCMAKE_CXX_COMPILER=$compiler `
        -DCMAKE_MAKE_PROGRAM=$make `
        -DCMAKE_BUILD_TYPE=Release
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed" }

    cmake --build $BuildDir -j $env:NUMBER_OF_PROCESSORS
    if ($LASTEXITCODE -ne 0) { throw "Build failed" }

    if ($RunTests) {
        ctest --test-dir $BuildDir --output-on-failure
        if ($LASTEXITCODE -ne 0) { throw "Tests failed" }
    }

    Write-Host ""
    Write-Host "Built: $buildPath\bin\gamza_game.exe"
    Write-Host "Run:   $buildPath\bin\gamza_game.exe"
    Write-Host "Tests: $buildPath\bin\gamza_tests.exe"
} finally {
    Pop-Location
}

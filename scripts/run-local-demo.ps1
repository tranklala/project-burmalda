param(
    [int]$Port = 7777,
    [string]$BuildDir = "build"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$bin = Join-Path $root "$BuildDir\bin"
$serverExe = Join-Path $bin "gamza_server.exe"
$gameExe = Join-Path $bin "gamza_game.exe"
if (-not (Test-Path $serverExe) -or -not (Test-Path $gameExe)) {
    throw "Build the project first: scripts/build-windows.ps1"
}

Write-Host "Starting dedicated server on port $Port..."
$server = Start-Process -FilePath $serverExe -ArgumentList @("--port", $Port) `
    -WorkingDirectory $bin -PassThru -WindowStyle Minimized
Start-Sleep -Milliseconds 700

$env:GAMZA_AUTOHOST = "0"
$env:GAMZA_AUTOCONNECT = "1"
$env:GAMZA_SERVER_HOST = "127.0.0.1"
$env:GAMZA_SERVER_PORT = "$Port"
$env:GAMZA_PLAYER_NAME = "MARA"
$clientOne = Start-Process -FilePath $gameExe -WorkingDirectory $bin -PassThru
Start-Sleep -Milliseconds 500
$env:GAMZA_PLAYER_NAME = "SOL"
$clientTwo = Start-Process -FilePath $gameExe -WorkingDirectory $bin -PassThru

Write-Host "Server PID: $($server.Id), clients: $($clientOne.Id), $($clientTwo.Id)"
Write-Host "Two local windows should open. Press Enter to stop all three processes..."
Read-Host | Out-Null

foreach ($process in @($clientOne, $clientTwo, $server)) {
    if ($process -and -not $process.HasExited) {
        Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
    }
}
Write-Host "Stopped."

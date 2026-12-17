param(
    [int]$Port = 7777,
    [string]$BuildDir = "build",
    [switch]$NoServer,
    [switch]$LaunchClient
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$bin = Join-Path $root "$BuildDir\bin"
$serverExe = Join-Path $bin "gamza_server.exe"
$gameExe = Join-Path $bin "gamza_game.exe"

$ngrok = Get-Command ngrok -ErrorAction SilentlyContinue
if (-not $ngrok) {
    Write-Host "ngrok not found." -ForegroundColor Yellow
    Write-Host "Install it first, for example:"
    Write-Host "  winget install ngrok.ngrok"
    Write-Host "  ngrok config add-authtoken <your-token>"
    Write-Host "Then run this script again."
    exit 1
}

if (-not $NoServer -and -not (Test-Path $serverExe)) {
    throw "Server not found: $serverExe. Build the project first."
}

$server = $null
$tunnel = $null
try {
    if (-not $NoServer) {
        Write-Host "Starting dedicated server on 127.0.0.1:$Port ..."
        $server = Start-Process -FilePath $serverExe `
            -ArgumentList @("--port", "$Port", "--bind", "127.0.0.1") `
            -WorkingDirectory $bin -WindowStyle Minimized -PassThru
        Start-Sleep -Milliseconds 700
    } else {
        Write-Host "Using an already running server on port $Port (HOST & PLAY)."
    }

    Write-Host "Opening a public TCP tunnel with ngrok ..."
    $tunnel = Start-Process -FilePath $ngrok.Source `
        -ArgumentList @("tcp", "$Port", "--log=stdout") `
        -WindowStyle Hidden -PassThru

    $publicHost = $null
    $publicPort = $null
    $deadline = (Get-Date).AddSeconds(20)
    while ((Get-Date) -lt $deadline -and -not $publicHost) {
        Start-Sleep -Milliseconds 700
        try {
            $info = Invoke-RestMethod -Uri "http://127.0.0.1:4040/api/tunnels" -TimeoutSec 2
            foreach ($item in @($info.tunnels)) {
                if ($item.proto -eq "tcp" -and $item.public_url) {
                    $uri = [Uri]$item.public_url
                    $publicHost = $uri.Host
                    $publicPort = $uri.Port
                    break
                }
            }
        } catch {
            # The local ngrok API is not ready yet.
        }
    }

    if (-not $publicHost) {
        throw "ngrok did not publish a TCP endpoint. Check its console/auth token."
    }

    Write-Host ""
    Write-Host "============================================================" -ForegroundColor Cyan
    Write-Host " PUBLIC GAME ENDPOINT" -ForegroundColor Cyan
    Write-Host "   HOST ADDRESS : $publicHost"
    Write-Host "   TCP PORT     : $publicPort"
    Write-Host ""
    Write-Host " Give these two values to the second player."
    Write-Host " They must choose JOIN GAME, not HOST & PLAY."
    Write-Host "============================================================" -ForegroundColor Cyan
    Write-Host ""

    $env:GAMZA_SERVER_HOST = "127.0.0.1"
    $env:GAMZA_SERVER_PORT = "$Port"
    if ($LaunchClient) {
        Write-Host "Launching the local client (it will join 127.0.0.1:$Port)..."
        Start-Process -FilePath $gameExe -WorkingDirectory $bin | Out-Null
    } else {
        Write-Host "Run your client and join 127.0.0.1:$Port, or pass -LaunchClient."
    }

    Write-Host ""
    Write-Host "Keep this window open while playing. Press Enter to stop the tunnel..."
    Read-Host | Out-Null
} finally {
    if ($tunnel -and -not $tunnel.HasExited) {
        Stop-Process -Id $tunnel.Id -Force -ErrorAction SilentlyContinue
    }
    if ($server -and -not $server.HasExited) {
        Stop-Process -Id $server.Id -Force -ErrorAction SilentlyContinue
    }
    Write-Host "Stopped."
}

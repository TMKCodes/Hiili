<#
.SYNOPSIS
    Starts a local server and two logged in clients, for trying multiplayer things (trading, building) alone.

.DESCRIPTION
    Uses the build in build\ (run .\run-multiplayer.ps1 -BuildOnly first, or pass -Build). Both clients are
    registered and logged in automatically with the names and password below, so there is no login screen.
    Put the two windows side by side: they spawn at random places, so walk the players together (they trade
    within 10 m; press B).

.EXAMPLE
    .\run-two-clients.ps1
    .\run-two-clients.ps1 -Build
    .\run-two-clients.ps1 -NameA Anna -NameB Ben -ClientArgs '--stats'
#>
param(
    # Build first (runs run-multiplayer.ps1 -BuildOnly).
    [switch]$Build,
    [int]$Port = 7777,
    [string]$NameA = 'Player1',
    [string]$NameB = 'Player2',
    [string]$Password = 'test1234',
    [string[]]$ServerArgs = @(),
    [string[]]$ClientArgs = @()
)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$buildDir = Join-Path $root 'build'
$clientExe = Join-Path $buildDir 'TerraForge.exe'
$serverExe = Join-Path $buildDir 'TerraForgeServer.exe'

# A running client or server locks its .exe (and a server on the same port would clash).
$running = Get-Process -Name 'TerraForge', 'TerraForgeServer' -ErrorAction SilentlyContinue |
    Where-Object { $_.Path -and $_.Path.StartsWith($buildDir, [StringComparison]::OrdinalIgnoreCase) }
foreach ($p in $running) {
    Write-Host "Stopping running $($p.ProcessName) (pid $($p.Id))" -ForegroundColor Yellow
    Stop-Process -Id $p.Id -Force
    $p.WaitForExit(5000) | Out-Null
}

if ($Build) {
    & (Join-Path $root 'run-multiplayer.ps1') -BuildOnly
    if ($LASTEXITCODE -ne 0 -and $null -ne $LASTEXITCODE) { throw "Build failed with exit code $LASTEXITCODE" }
}

foreach ($exe in @($serverExe, $clientExe)) {
    if (-not (Test-Path $exe)) { throw "$exe not found; run with -Build first" }
}

Write-Host "== Starting server on 127.0.0.1:$Port" -ForegroundColor Cyan
$server = Start-Process -FilePath $serverExe -WorkingDirectory $buildDir -PassThru `
    -ArgumentList (@('--bind', '127.0.0.1', '--port', "$Port") + $ServerArgs)
Start-Sleep -Milliseconds 1000
if ($server.HasExited) { throw "TerraForgeServer exited right away (exit code $($server.ExitCode))" }

$clients = @()
foreach ($name in @($NameA, $NameB)) {
    Write-Host "== Starting client $name" -ForegroundColor Cyan
    # --register creates the account the first time; later runs just log in.
    $clients += Start-Process -FilePath $clientExe -WorkingDirectory $buildDir -PassThru `
        -ArgumentList (@('--connect', "127.0.0.1:$Port", '--name', $name, '--password', $Password, '--register') + $ClientArgs)
    # The second one joins after the first is in (the server refuses two logins at the same instant less gracefully).
    Start-Sleep -Milliseconds 1500
}

Write-Host ''
Write-Host "Server pid $($server.Id); clients $($clients.Id -join ', ')" -ForegroundColor Green
Write-Host 'Close the windows to stop, or run: Stop-Process -Name TerraForge,TerraForgeServer' -ForegroundColor Green

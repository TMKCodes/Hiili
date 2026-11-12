<#
.SYNOPSIS
    Runs the bot load test (hiili_loadtest) against a server at the given address.

.DESCRIPTION
    Windows / MinGW. Builds hiili_loadtest (unless -SkipBuild) and runs it from build\ with 1000 bots
    at 20 joins/s for 240 s by default. Start the server on the target with --stats
    (./hiili-server-linux.sh does), then read its [server] lines / server-data/server.log for the
    server half of the result. The accounts are registered on first use (password "loadtest").

.EXAMPLE
    .\run-loadtest.ps1 192.168.1.170
    .\run-loadtest.ps1 192.168.1.170 -SkipBuild
    .\run-loadtest.ps1 127.0.0.1 -Bots 500 -Duration 120
    .\run-loadtest.ps1 192.168.1.170 -Port 7790 -LoadtestArgs '--predict'
#>
param(
    # IP or host name of the server.
    [Parameter(Mandatory = $true, Position = 0)]
    [string]$Ip,
    [int]$Port = 7777,
    [int]$Bots = 1000,
    [double]$JoinRate = 20,
    # Seconds to run; 0 = until Ctrl+C.
    [double]$Duration = 240,
    [string]$Name = 'lt',
    [string]$Password = 'loadtest',
    # Use the existing build\hiili_loadtest.exe without building.
    [switch]$SkipBuild,
    [int]$Jobs = [Environment]::ProcessorCount,
    # Extra arguments for hiili_loadtest, e.g. '--threads','6' or '--predict'.
    [string[]]$LoadtestArgs = @()
)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$buildDir = Join-Path $root 'build'
$exe = Join-Path $buildDir 'hiili_loadtest.exe'

function Read-EnvCmake([string]$name) {
    $envFile = Join-Path $root '.env.cmake'
    if (-not (Test-Path $envFile)) { return $null }
    $m = Select-String -Path $envFile -Pattern ('set\(\s*' + $name + '\s+"([^"]+)"') | Select-Object -First 1
    if ($m) { return $m.Matches[0].Groups[1].Value }
    return $null
}

if (-not $SkipBuild) {
    $mingw = Read-EnvCmake 'MINGW_PATH'
    if ($mingw) { $env:PATH = (Join-Path $mingw 'bin') + ';' + $env:PATH }

    # A running loadtest locks its .exe, so the linker could not replace it.
    Get-Process -Name 'hiili_loadtest' -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -and $_.Path.StartsWith($buildDir, [StringComparison]::OrdinalIgnoreCase) } |
        ForEach-Object { Stop-Process -Id $_.Id -Force; $_.WaitForExit(5000) | Out-Null }

    # Release always: the VS Code CMake extension shares build\ and leaves Debug in its cache otherwise.
    & cmake -S $root -B $buildDir -G 'MinGW Makefiles' -DCMAKE_BUILD_TYPE=Release
    if ($LASTEXITCODE -ne 0) { throw "cmake configure failed with exit code $LASTEXITCODE" }
    & cmake --build $buildDir --target hiili_loadtest -j $Jobs
    if ($LASTEXITCODE -ne 0) { throw "cmake build failed with exit code $LASTEXITCODE" }
}

if (-not (Test-Path $exe)) { throw "$exe not found; run without -SkipBuild first" }
# An old build speaks an older protocol than the server built from the same code (its inputs may not be read at all):
# with -SkipBuild, not run when the code it is built from is newer (a build brings it up to date itself; the server's
# own code is not in it).
if ($SkipBuild) {
    $serverDir = Join-Path $root 'src\Server'
    $newestSource = Get-ChildItem -Path (Join-Path $root 'src'), (Join-Path $root 'tools') -Recurse -Include *.cpp, *.hpp |
        Where-Object { -not $_.FullName.StartsWith($serverDir, [StringComparison]::OrdinalIgnoreCase) } |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($newestSource -and $newestSource.LastWriteTime -gt (Get-Item $exe).LastWriteTime) {
        throw "$exe is older than $($newestSource.FullName): run without -SkipBuild to build it"
    }
}

$arguments = @('--host', $Ip, '--port', "$Port", '--bots', "$Bots", '--join-rate', "$JoinRate",
    '--duration', "$Duration", '--name', $Name, '--password', $Password) + $LoadtestArgs

Write-Host "== $Bots bots -> ${Ip}:$Port, $JoinRate joins/s, $Duration s (Ctrl+C stops)" -ForegroundColor Cyan
Push-Location $buildDir
try { & $exe @arguments } finally { Pop-Location }

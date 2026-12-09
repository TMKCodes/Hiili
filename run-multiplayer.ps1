<#
.SYNOPSIS
    Builds Hiili (client) and HiiliServer, then starts a local server and one client.

.DESCRIPTION
    Windows / MinGW. Reads MINGW_PATH and VULKAN_SDK_PATH from .env.cmake (see docs/build-from-source.md) so that
    mingw32-make, g++ and glslc are found without changing PATH. Compiles the shaders into
    build\shaders, configures and builds build\ with "MinGW Makefiles", then launches everything
    from build\ (shaders, textures and models are loaded relative to the working directory).
    The server opens in its own console window and the client in its own game window, which starts at
    the login screen with the local server filled in (log in or register there).

.EXAMPLE
    .\run-multiplayer.ps1
    .\run-multiplayer.ps1 -SkipBuild
    .\run-multiplayer.ps1 -Bind 127.0.0.1
    .\run-multiplayer.ps1 -ServerArgs '--stats' -ClientArgs '--stats'
#>
param(
    # Start the server and the client from the existing build without building.
    [switch]$SkipBuild,
    # Build only, start nothing.
    [switch]$BuildOnly,
    # Delete build\ first and configure from scratch.
    [switch]$Clean,
    # Address the server listens on: 0.0.0.0 accepts other machines, 127.0.0.1 keeps it local.
    [string]$Bind = '0.0.0.0',
    [int]$Port = 7777,
    [int]$Jobs = [Environment]::ProcessorCount,
    # Always passed to cmake: the VS Code CMake extension shares build\ and leaves Debug in its cache otherwise.
    [ValidateSet('Release', 'RelWithDebInfo', 'Debug')]
    [string]$Config = 'Release',
    # Extra arguments for HiiliServer.exe, e.g. '--stats','--bots','2'.
    [string[]]$ServerArgs = @(),
    # Extra arguments for Hiili.exe, e.g. '--stats' or '--sim-latency','100'.
    [string[]]$ClientArgs = @()
)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$buildDir = Join-Path $root 'build'
$clientExe = Join-Path $buildDir 'Hiili.exe'
$serverExe = Join-Path $buildDir 'HiiliServer.exe'

function Read-EnvCmake([string]$name) {
    $envFile = Join-Path $root '.env.cmake'
    if (-not (Test-Path $envFile)) { return $null }
    $m = Select-String -Path $envFile -Pattern ('set\(\s*' + $name + '\s+"([^"]+)"') | Select-Object -First 1
    if ($m) { return $m.Matches[0].Groups[1].Value }
    return $null
}

function Invoke-Checked([string]$exe, [string[]]$arguments) {
    Write-Host "> $exe $($arguments -join ' ')" -ForegroundColor DarkGray
    & $exe @arguments
    if ($LASTEXITCODE -ne 0) { throw "$exe failed with exit code $LASTEXITCODE" }
}

# A running client or server locks its .exe, so the linker could not replace it.
function Stop-RunningBuilds {
    $running = Get-Process -Name 'Hiili', 'HiiliServer' -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -and $_.Path.StartsWith($buildDir, [StringComparison]::OrdinalIgnoreCase) }
    foreach ($p in $running) {
        Write-Host "Stopping running $($p.ProcessName) (pid $($p.Id))" -ForegroundColor Yellow
        Stop-Process -Id $p.Id -Force
        $p.WaitForExit(5000) | Out-Null
    }
}

if (-not $SkipBuild) {
    $mingw = Read-EnvCmake 'MINGW_PATH'
    if ($mingw) { $env:PATH = (Join-Path $mingw 'bin') + ';' + $env:PATH }

    $vulkanSdk = Read-EnvCmake 'VULKAN_SDK_PATH'
    if (-not $vulkanSdk) { $vulkanSdk = $env:VULKAN_SDK }
    $glslc = $null
    if ($vulkanSdk -and (Test-Path (Join-Path $vulkanSdk 'Bin\glslc.exe'))) {
        $glslc = Join-Path $vulkanSdk 'Bin\glslc.exe'
    } elseif (Get-Command glslc -ErrorAction SilentlyContinue) {
        $glslc = (Get-Command glslc).Source
    } else {
        throw 'glslc not found: set VULKAN_SDK_PATH in .env.cmake or add the Vulkan SDK Bin folder to PATH'
    }

    Stop-RunningBuilds

    if ($Clean -and (Test-Path $buildDir)) {
        Write-Host 'Removing build\' -ForegroundColor Yellow
        Remove-Item -Recurse -Force $buildDir
    }

    Write-Host '== Compiling shaders' -ForegroundColor Cyan
    New-Item -ItemType Directory -Force (Join-Path $buildDir 'shaders') | Out-Null
    Invoke-Checked $glslc @((Join-Path $root 'shaders\shader.vert'), '-o', (Join-Path $buildDir 'shaders\vert.spv'))
    Invoke-Checked $glslc @((Join-Path $root 'shaders\shader.frag'), '-o', (Join-Path $buildDir 'shaders\frag.spv'))
    Invoke-Checked $glslc @((Join-Path $root 'shaders\shadow.vert'), '-o', (Join-Path $buildDir 'shaders\shadow.vert.spv'))
    Invoke-Checked $glslc @((Join-Path $root 'shaders\grass.vert'), '-o', (Join-Path $buildDir 'shaders\grass.vert.spv'))
    Invoke-Checked $glslc @((Join-Path $root 'shaders\grass.frag'), '-o', (Join-Path $buildDir 'shaders\grass.frag.spv'))

    Write-Host '== Configuring' -ForegroundColor Cyan
    Invoke-Checked 'cmake' @('-S', $root, '-B', $buildDir, '-G', 'MinGW Makefiles', "-DCMAKE_BUILD_TYPE=$Config")

    Write-Host '== Building Hiili and HiiliServer' -ForegroundColor Cyan
    Invoke-Checked 'cmake' @('--build', $buildDir, '-j', "$Jobs")
}

if ($BuildOnly) { Write-Host 'Build finished.' -ForegroundColor Green; return }

foreach ($exe in @($serverExe, $clientExe)) {
    if (-not (Test-Path $exe)) { throw "$exe not found; run without -SkipBuild first" }
}
if ($SkipBuild) { Stop-RunningBuilds }

Write-Host "== Starting server on ${Bind}:$Port" -ForegroundColor Cyan
$server = Start-Process -FilePath $serverExe -WorkingDirectory $buildDir -PassThru `
    -ArgumentList (@('--bind', $Bind, '--port', "$Port") + $ServerArgs)

# Give the server a moment to bind its port before the client connects.
Start-Sleep -Milliseconds 1000
if ($server.HasExited) { throw "HiiliServer exited right away (exit code $($server.ExitCode))" }

Write-Host '== Starting the client (log in or register in its window)' -ForegroundColor Cyan
$client = Start-Process -FilePath $clientExe -WorkingDirectory $buildDir -PassThru `
    -ArgumentList (@('--connect', "127.0.0.1:$Port") + $ClientArgs)

Write-Host ''
Write-Host "Server pid $($server.Id); client pid $($client.Id)" -ForegroundColor Green
Write-Host 'Close the windows to stop, or run: Stop-Process -Name Hiili,HiiliServer' -ForegroundColor Green

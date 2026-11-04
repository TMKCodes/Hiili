<#
.SYNOPSIS
    Builds the Hiili client for Windows and packs it into a zip to give to other players.

.DESCRIPTION
    Windows / MinGW, set up as for run-multiplayer.ps1 (MINGW_PATH and VULKAN_SDK_PATH in .env.cmake).
    Builds in build-dist\ (not build\, so a game running from build\ is left alone), compiles the shaders, and
    puts the game with everything it loads into dist\Hiili\:
        Hiili.exe, shaders\*.spv, textures\, models\, README.txt
    then zips that folder to dist\Hiili-<version>-windows.zip.
    The game needs only Windows' own DLLs and vulkan-1.dll, which every graphics driver installs; any other DLL
    the exe turns out to need (a MinGW runtime) is copied in too.

.EXAMPLE
    .\package-windows-client.ps1
    .\package-windows-client.ps1 -Server my.server.net:7777
    .\package-windows-client.ps1 -Clean
#>
param(
    # Filled in on the login screen the first time the game starts (host or host:port).
    [string]$Server = '',
    # Delete build-dist\ first and configure from scratch.
    [switch]$Clean,
    [int]$Jobs = [Environment]::ProcessorCount
)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$buildDir = Join-Path $root 'build-dist'
$distDir = Join-Path $root 'dist'
$packageDir = Join-Path $distDir 'Hiili'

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

# ---- Tools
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

# ---- Version: the project's, and the commit it is built from (+ "-modified" with uncommitted changes)
$version = '0.0.0'
$m = Select-String -Path (Join-Path $root 'CMakeLists.txt') -Pattern 'project\(\S+\s+VERSION\s+([0-9.]+)\)' | Select-Object -First 1
if ($m) { $version = $m.Matches[0].Groups[1].Value }
$commit = (& git -C $root rev-parse --short HEAD 2> $null)
if ($LASTEXITCODE -eq 0 -and $commit) {
    $version += "-$commit"
    $dirty = (& git -C $root status --porcelain --untracked-files=no 2> $null)
    if ($dirty) { $version += '-modified' }
}

# ---- Build
if ($Clean -and (Test-Path $buildDir)) {
    Write-Host 'Removing build-dist\' -ForegroundColor Yellow
    Remove-Item -Recurse -Force $buildDir
}
Write-Host "== Building Hiili $version (release) in build-dist\" -ForegroundColor Cyan
Invoke-Checked 'cmake' @('-S', $root, '-B', $buildDir, '-G', 'MinGW Makefiles', '-DCMAKE_BUILD_TYPE=Release')
Invoke-Checked 'cmake' @('--build', $buildDir, '--target', 'Hiili', '-j', "$Jobs")

# ---- Package folder
Write-Host '== Collecting the game into dist\Hiili' -ForegroundColor Cyan
# A copy of the game running from dist\ locks its exe: stop it (the build in build-dist\ and in build\ are left alone).
$running = Get-Process -Name 'Hiili' -ErrorAction SilentlyContinue |
    Where-Object { $_.Path -and $_.Path.StartsWith($packageDir, [StringComparison]::OrdinalIgnoreCase) }
foreach ($p in $running) {
    Write-Host "Stopping Hiili running from dist\ (pid $($p.Id))" -ForegroundColor Yellow
    Stop-Process -Id $p.Id -Force
    $p.WaitForExit(5000) | Out-Null
}
if (Test-Path $packageDir) {
    try {
        Remove-Item -Recurse -Force $packageDir
    } catch {
        throw "Cannot replace dist\Hiili (is the game or a folder window open there? close it and run again): $($_.Exception.Message)"
    }
}
New-Item -ItemType Directory -Force (Join-Path $packageDir 'shaders') | Out-Null
New-Item -ItemType Directory -Force (Join-Path $packageDir 'textures') | Out-Null
New-Item -ItemType Directory -Force (Join-Path $packageDir 'models') | Out-Null

$exe = Join-Path $packageDir 'Hiili.exe'
Copy-Item (Join-Path $buildDir 'Hiili.exe') $exe
# Smaller without the symbols.
if (Get-Command strip -ErrorAction SilentlyContinue) { & strip $exe }

Invoke-Checked $glslc @((Join-Path $root 'shaders\shader.vert'), '-o', (Join-Path $packageDir 'shaders\vert.spv'))
Invoke-Checked $glslc @((Join-Path $root 'shaders\shader.frag'), '-o', (Join-Path $packageDir 'shaders\frag.spv'))
Invoke-Checked $glslc @((Join-Path $root 'shaders\shadow.vert'), '-o', (Join-Path $packageDir 'shaders\shadow.vert.spv'))
Invoke-Checked $glslc @((Join-Path $root 'shaders\grass.vert'), '-o', (Join-Path $packageDir 'shaders\grass.vert.spv'))
Invoke-Checked $glslc @((Join-Path $root 'shaders\grass.frag'), '-o', (Join-Path $packageDir 'shaders\grass.frag.spv'))
Copy-Item (Join-Path $root 'textures\*') (Join-Path $packageDir 'textures') -Include '*.png', '*.jpg'
Copy-Item (Join-Path $root 'models\*') (Join-Path $packageDir 'models') -Include '*.obj', '*.mtl', '*.gltf', '*.glb', '*.bin'

# DLLs the exe needs that Windows (or the graphics driver: vulkan-1.dll) does not have: copied from MinGW.
if (Get-Command objdump -ErrorAction SilentlyContinue) {
    $system = @('kernel32.dll', 'user32.dll', 'gdi32.dll', 'shell32.dll', 'msvcrt.dll', 'winmm.dll', 'ws2_32.dll',
                'advapi32.dll', 'ole32.dll', 'oleaut32.dll', 'comdlg32.dll', 'imm32.dll', 'version.dll', 'dwmapi.dll',
                'setupapi.dll', 'cfgmgr32.dll', 'hid.dll', 'ntdll.dll', 'vulkan-1.dll', 'winhttp.dll', 'bcrypt.dll', 'bcryptprimitives.dll')
    $needed = & objdump -p $exe | Select-String 'DLL Name:\s*(\S+)' | ForEach-Object { $_.Matches[0].Groups[1].Value }
    foreach ($dll in $needed) {
        if ($system -contains $dll.ToLower() -or $dll -like 'api-ms-win-*') { continue }
        $found = $null
        foreach ($dir in ($env:PATH -split ';')) {
            if ($dir -and (Test-Path (Join-Path $dir $dll))) { $found = Join-Path $dir $dll; break }
        }
        if ($found) {
            Write-Host "Adding $dll" -ForegroundColor Yellow
            Copy-Item $found $packageDir
        } else {
            Write-Warning "Hiili.exe needs $dll, which was not found to include"
        }
    }
}

# The Vulkan loader (Apache-2.0, redistributable) goes next to the exe: the exe links it, so on a PC with no graphics driver
# Windows would stop it before it could say anything. With it here the game starts, and its own check (Client/vulkancheck)
# explains that the driver is missing and offers the driver page. The loader still finds the real driver on the PC.
$loader = Join-Path $env:WINDIR 'System32\vulkan-1.dll'
if (Test-Path $loader) {
    Copy-Item $loader $packageDir
} else {
    Write-Warning 'vulkan-1.dll not found in System32: the package will not start on a PC without a graphics driver'
}

if ($Server) {
    # The login screen starts with this server filled in (the player's own choice is saved over it).
    Set-Content -Path (Join-Path $packageDir 'hiili-login.txt') -Value "server $Server" -Encoding ascii
}

Copy-Item (Join-Path $root 'THIRD-PARTY-NOTICES.txt') $packageDir

$readme = @"
Hiili $version

For ages 13 and up. Creating an account means accepting the Terms of Service; the login screen links to them and to the Privacy Policy.
Health warning: the game has flashing lights (lightning, fire, spells), which can cause seizures in a few people. If you feel unwell, stop playing.
Use a password you use nowhere else.

Requirements: Windows 10 or 11 (64-bit) and a graphics card with Vulkan support (keep its driver up to date).

Start: unzip the whole folder anywhere and run Hiili.exe (keep the shaders, textures and models folders
next to it). On the login screen enter the server (host, or host:port; the default port is 7777), a name and
a password. The first time, tick "Create a new account" to make your account on that server.

Controls
  W A S D        move              Space          jump
  Right mouse    hold to look      Ctrl + wheel   zoom, V first / third person
  1-9 or wheel   pick from the hotbar (hand, building pieces, hammer, shovel, pickaxe, axe, bucket)
  Left mouse     use: place, dig, chop, scoop water
  Right mouse    click: put down / pour (with the shovel, pickaxe or bucket), pick up (hand)
  G              hold to dump a pile; Z / C make it smaller / larger
  Tab            which carried material the shovel and pickaxe put down
  R T Y          turn / pitch / roll a building piece (Shift: back), Backspace: reset
  X or Delete    remove the object you aim at
  M              mute
"@
Set-Content -Path (Join-Path $packageDir 'README.txt') -Value $readme -Encoding utf8

# ---- Zip
$zip = Join-Path $distDir "Hiili-$version-windows.zip"
if (Test-Path $zip) { Remove-Item -Force $zip }
Compress-Archive -Path $packageDir -DestinationPath $zip
$size = [math]::Round((Get-Item $zip).Length / 1MB, 1)
Write-Host "== Done: $zip ($size MB)" -ForegroundColor Green
Write-Host '   Share the zip; players unzip it and run Hiili\Hiili.exe.'

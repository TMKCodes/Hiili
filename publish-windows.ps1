<#
.SYNOPSIS
    Builds, signs and publishes Hiili's Windows client on itch.io. The Windows match of publish-linux.sh.

.DESCRIPTION
    1. Checks out the release commit in a clean clone of its own (%LOCALAPPDATA%\hiili-release\src), so the work tree
       here and its uncommitted changes never reach the package, and the package name carries the commit
       (Hiili-1.8.0-b4766a4-windows.zip). .env.cmake (the MinGW, Vulkan SDK, GLFW and GLM paths) is copied in from here.
    2. Builds the package there with that commit's package-windows-client.ps1, which Authenticode-signs Hiili.exe with
       the "Hiili code signing" certificate and signs the .sha256 with the release key (ssh-keygen asks for its
       passphrase once). Both must be here and be the published ones (packaging\signing\), or nothing is built.
    3. Checks the zip against its .sha256, the .sha256.sig against packaging\signing\allowed_signers, and the
       signature of the Hiili.exe inside the zip against packaging\signing\hiili-codesign.cer.
    4. Pushes the zip with butler to the "windows" channel.
    The zip with its .sha256 and .sha256.sig ends up in dist\ here, for the itch.io archive uploads (each release stays
    downloadable for 10 years: docs\cra\README.md).

    Needs: git, ssh-keygen (the Windows feature "OpenSSH Client"), the build tools of package-windows-client.ps1
    (.env.cmake), and the keys made once with tools\make-signing-keys.ps1: the release key in
    %USERPROFILE%\.hiili-signing\hiili-release (or $env:HIILI_SIGNING_KEY) and the code signing certificate in the
    Windows certificate store (or the thumbprint in $env:HIILI_CODESIGN_CERT).
    butler: found on PATH, in the itch app, or in %LOCALAPPDATA%\hiili-release\butler, else downloaded there. The first
    run logs it in (it opens a browser).

.EXAMPLE
    .\publish-windows.ps1
    .\publish-windows.ps1 b4766a4
    .\publish-windows.ps1 -NoPush
    .\publish-windows.ps1 -Clean -Yes
#>
param(
    # What to release (default: HEAD of this checkout; fetched from origin when it is not here).
    [Parameter(Position = 0)]
    [string]$Commit = '',
    # Build, sign and check, push nothing.
    [switch]$NoPush,
    # Push without asking first.
    [switch]$Yes,
    # The itch.io game.
    [string]$Target = 'tomulo/hiili',
    [string]$Channel = 'windows',
    # Build from scratch (the release clone's build-dist\ is otherwise reused).
    [switch]$Clean,
    [int]$Jobs = [Environment]::ProcessorCount
)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$cache = Join-Path $env:LOCALAPPDATA 'hiili-release'
$src = Join-Path $cache 'src'

function Write-Step([string]$text) { Write-Host "== $text" -ForegroundColor Cyan }
function Write-Good([string]$text) { Write-Host "   $text" -ForegroundColor Green }

function Invoke-Git([string[]]$arguments) {
    & git @arguments
    if ($LASTEXITCODE -ne 0) { throw "git $($arguments -join ' ') failed with exit code $LASTEXITCODE" }
}

# A native command that may write to stderr: in Windows PowerShell 5.1, with $ErrorActionPreference 'Stop', any stderr
# line from it (even redirected) is a terminating error. Its exit code is in $LASTEXITCODE as usual.
function Invoke-Native([scriptblock]$command) {
    $saved = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try { & $command 2> $null } finally { $ErrorActionPreference = $saved }
}

function Confirm-Step([string]$question) {
    if ($Yes) { return $true }
    $answer = Read-Host "$question [y/N]"
    return $answer -match '^[Yy]'
}

# ssh-keygen -Y verify reads the signed file from its standard input; PowerShell's own pipe would change its bytes.
function Test-ReleaseSignature([string]$sum, [string]$signers) {
    $output = [IO.Path]::GetTempFileName()
    try {
        $arguments = "-Y verify -f `"$signers`" -I hiili-release -n hiili-release -s `"$sum.sig`""
        $p = Start-Process -FilePath $script:ssh -ArgumentList $arguments -RedirectStandardInput $sum -NoNewWindow -Wait `
            -PassThru -RedirectStandardOutput $output
        return $p.ExitCode -eq 0
    } finally {
        Remove-Item -Force $output -ErrorAction SilentlyContinue
    }
}

# ---- Tools
if (-not (Get-Command git -ErrorAction SilentlyContinue)) { throw 'git not found' }
$ssh = Get-Command ssh-keygen -ErrorAction SilentlyContinue
if ($ssh) { $ssh = $ssh.Source } else { $ssh = Join-Path $env:WINDIR 'System32\OpenSSH\ssh-keygen.exe' }
if (-not (Test-Path $ssh)) { throw 'ssh-keygen not found: add the Windows feature "OpenSSH Client"' }
$envCmake = Join-Path $root '.env.cmake'
if (-not (Test-Path $envCmake)) { throw "no .env.cmake here: the build needs its MINGW_PATH and VULKAN_SDK_PATH (see run-multiplayer.ps1)" }

# ---- The keys: the release key and the code signing certificate, both the published ones
$key = $env:HIILI_SIGNING_KEY
if (-not $key) { $key = Join-Path $HOME '.hiili-signing\hiili-release' }
if (-not (Test-Path $key)) { throw "no release key at $key (tools\make-signing-keys.ps1, or set HIILI_SIGNING_KEY)" }
$published = (Invoke-Native { git -C $root show HEAD:packaging/signing/allowed_signers })
if ($LASTEXITCODE -eq 0 -and $published -and (Test-Path "$key.pub")) {
    $publishedKey = (($published | Select-Object -First 1).Trim() -split '\s+')[-1]
    $ownKey = ((Get-Content -Raw "$key.pub").Trim() -split '\s+')[1]
    if ($ownKey -ne $publishedKey) {
        throw "$key is not the published release key (packaging\signing\allowed_signers): signatures made with it would fail for players"
    }
    $fingerprint = ((& $ssh -l -E sha256 -f "$key.pub") -split '\s+')[1]
    Write-Good "release key: $fingerprint"
}

if ($env:HIILI_CODESIGN_CERT) {
    $codeCert = Get-Item "Cert:\CurrentUser\My\$($env:HIILI_CODESIGN_CERT)" -ErrorAction SilentlyContinue
} else {
    $codeCert = Get-ChildItem Cert:\CurrentUser\My -CodeSigningCert |
        Where-Object { $_.FriendlyName -eq 'Hiili code signing' -and $_.HasPrivateKey -and $_.NotAfter -gt (Get-Date) } |
        Sort-Object NotAfter -Descending | Select-Object -First 1
}
if (-not $codeCert) { throw 'no "Hiili code signing" certificate in Cert:\CurrentUser\My (tools\make-signing-keys.ps1, or set HIILI_CODESIGN_CERT)' }
$publishedCert = New-Object Security.Cryptography.X509Certificates.X509Certificate2 (Join-Path $root 'packaging\signing\hiili-codesign.cer')
if ($codeCert.Thumbprint -ne $publishedCert.Thumbprint) {
    throw "the code signing certificate $($codeCert.Thumbprint) is not the published one (packaging\signing\hiili-codesign.cer, $($publishedCert.Thumbprint))"
}
Write-Good "code signing certificate: $($codeCert.Thumbprint), valid until $($codeCert.NotAfter.ToString('yyyy-MM-dd'))"

# ---- butler, logged in
$butler = Get-Command butler -ErrorAction SilentlyContinue
if ($butler) {
    $butler = $butler.Source
} else {
    # The itch app keeps one of its own.
    $butler = Get-ChildItem (Join-Path $env:APPDATA 'itch\broth\butler\versions') -Filter butler.exe -Recurse -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty FullName
}
if (-not $butler) {
    $butlerDir = Join-Path $cache 'butler'
    $butler = Join-Path $butlerDir 'butler.exe'
    if (-not (Test-Path $butler)) {
        Write-Step 'Downloading butler'
        New-Item -ItemType Directory -Force $butlerDir | Out-Null
        $zipPath = Join-Path $butlerDir 'butler.zip'
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        Invoke-WebRequest -UseBasicParsing -Uri 'https://broth.itch.zone/butler/windows-amd64/LATEST/archive/default' -OutFile $zipPath
        Expand-Archive -Force -Path $zipPath -DestinationPath $butlerDir
        Remove-Item -Force $zipPath
    }
}
if (-not $NoPush) {
    Write-Step "butler $((Invoke-Native { & $butler -V 2>&1 } | Select-Object -First 1)): checking the login (the first time it opens a browser)"
    & $butler login
    if ($LASTEXITCODE -ne 0) { throw 'butler login failed' }
}

# ---- The release commit, in a clean clone of its own
Write-Step 'Release commit'
$ref = 'HEAD'
if ($Commit) { $ref = $Commit }
$sha = (Invoke-Native { git -C $root rev-parse --verify --quiet "${ref}^{commit}" })
if ($LASTEXITCODE -ne 0 -or -not $sha) {
    Invoke-Git @('-C', $root, 'fetch', '--quiet', 'origin')
    $sha = (Invoke-Native { git -C $root rev-parse --verify --quiet "${ref}^{commit}" })
    if ($LASTEXITCODE -ne 0 -or -not $sha) { throw "no commit '$ref' here or on origin" }
}
New-Item -ItemType Directory -Force $cache | Out-Null
if (-not (Test-Path (Join-Path $src '.git'))) {
    Invoke-Git @('clone', '--quiet', '--no-checkout', $root, $src)
}
Invoke-Git @('-C', $src, 'remote', 'set-url', 'origin', $root)
Invoke-Git @('-C', $src, 'fetch', '--quiet', '--tags', 'origin', '+refs/heads/*:refs/remotes/origin/*', '+refs/remotes/origin/*:refs/remotes/upstream/*')
Invoke-Native { git -C $src cat-file -e "${sha}^{commit}" } | Out-Null
if ($LASTEXITCODE -ne 0) { Invoke-Git @('-C', $src, 'fetch', '--quiet', 'origin', $sha) }
Invoke-Git @('-C', $src, 'checkout', '--quiet', '--force', '--detach', $sha)
if ($Clean) {
    Invoke-Git @('-C', $src, 'clean', '-fdxq')
} else {
    Invoke-Git @('-C', $src, 'clean', '-fdxq', '-e', '/build-dist/')
}
Copy-Item -Force $envCmake (Join-Path $src '.env.cmake')
$m = Select-String -Path (Join-Path $src 'CMakeLists.txt') -Pattern 'project\(\S+\s+VERSION\s+([0-9.]+)\)' | Select-Object -First 1
if (-not $m) { throw "no version in CMakeLists.txt at $sha" }
$version = $m.Matches[0].Groups[1].Value
Write-Good "Hiili $version at $((& git -C $src log -1 --format='%h %s') | ForEach-Object { if ($_.Length -gt 100) { $_.Substring(0, 100) } else { $_ } })"
if (-not (Test-Path (Join-Path $src 'packaging\signing\allowed_signers'))) {
    throw 'that commit has no packaging\signing\allowed_signers: release a commit from 1.8.0 on'
}

# ---- Build (the package script signs Hiili.exe and the .sha256)
Write-Step 'Building the package'
$env:HIILI_SIGNING_KEY = $key
$env:HIILI_CODESIGN_CERT = $codeCert.Thumbprint
$packageArgs = @{ Jobs = $Jobs }
& (Join-Path $src 'package-windows-client.ps1') @packageArgs

# ---- Into dist\ here, checked
$zips = @(Get-ChildItem -Path (Join-Path $src 'dist') -Filter "Hiili-$version-*-windows.zip" -File)
if ($zips.Count -ne 1) { throw "expected one zip in $src\dist, found $($zips.Count)" }
if ($zips[0].Name -like '*-modified-*') { throw 'the build says -modified: the release clone has changes' }
foreach ($suffix in @('.sha256', '.sha256.sig')) {
    if (-not (Test-Path "$($zips[0].FullName)$suffix")) { throw "the package script made no $($zips[0].Name)$suffix" }
}
$distDir = Join-Path $root 'dist'
New-Item -ItemType Directory -Force $distDir | Out-Null
$zip = Join-Path $distDir $zips[0].Name
foreach ($suffix in @('', '.sha256', '.sha256.sig')) {
    Copy-Item -Force "$($zips[0].FullName)$suffix" "$zip$suffix"
}

Write-Step 'Checking'
$line = ([IO.File]::ReadAllText("$zip.sha256")).Trim()
$expected = ($line -split '\s+')[0]
$actual = (Get-FileHash -Algorithm SHA256 $zip).Hash.ToLower()
if ($expected -ne $actual) { throw "$(Split-Path -Leaf $zip) does not match its .sha256" }
if (-not (Test-ReleaseSignature "$zip.sha256" (Join-Path $src 'packaging\signing\allowed_signers'))) {
    throw "$(Split-Path -Leaf $zip).sha256.sig does not verify against packaging\signing\allowed_signers"
}
# The exe as players get it, out of the zip.
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$exeCheck = Join-Path ([IO.Path]::GetTempPath()) "hiili-release-check-$PID.exe"
$archive = [IO.Compression.ZipFile]::OpenRead($zip)
try {
    $entry = $archive.GetEntry('Hiili/Hiili.exe')
    if (-not $entry) { throw "$(Split-Path -Leaf $zip) has no Hiili/Hiili.exe" }
    [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $exeCheck, $true)
} finally {
    $archive.Dispose()
}
try {
    $signature = Get-AuthenticodeSignature -FilePath $exeCheck
    # A self-signed certificate is not trusted by Windows (UnknownError); a changed exe is HashMismatch, an unsigned one NotSigned.
    if (-not $signature.SignerCertificate -or $signature.SignerCertificate.Thumbprint -ne $publishedCert.Thumbprint -or
        @('HashMismatch', 'NotSigned', 'Incompatible', 'NotSupportedFileFormat') -contains "$($signature.Status)") {
        throw "Hiili.exe in the zip is not signed with the published certificate ($($signature.Status): $($signature.StatusMessage))"
    }
    $stamped = 'timestamped'
    if (-not $signature.TimeStamperCertificate) {
        $stamped = 'NOT timestamped'
        Write-Warning 'Hiili.exe has no timestamp: its signature stops being valid when the certificate expires'
    }
} finally {
    Remove-Item -Force $exeCheck -ErrorAction SilentlyContinue
}
$size = [math]::Round((Get-Item $zip).Length / 1MB, 1)
Write-Good "$(Split-Path -Leaf $zip) ($size MB): checksum and signature good, Hiili.exe signed ($stamped)"

# ---- Push
if ($NoPush) {
    Write-Step 'Done, nothing pushed (-NoPush). In dist\:'
    Get-Item "$zip*" | Format-Table -AutoSize Name, Length, LastWriteTime
    return
}
Write-Host ''
Write-Host "  ${Target}:$Channel  <- $(Split-Path -Leaf $zip)"
if (-not (Confirm-Step "Push this to itch.io as version $version?")) {
    Write-Host "Nothing pushed. The package is in $distDir."
    return
}
& $butler push $zip "${Target}:$Channel" --userversion $version
if ($LASTEXITCODE -ne 0) { throw 'butler push failed' }

Write-Step 'Pushed. itch.io processes the build for a minute; its state:'
& $butler status $Target
Write-Host ''
Write-Host 'Left to do by hand on itch.io:'
Write-Host "  - for the 10-year archive, upload these from $distDir as files of their own:"
Write-Host "      $(Split-Path -Leaf $zip) (.sha256, .sha256.sig)"

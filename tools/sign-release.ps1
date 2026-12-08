<#
.SYNOPSIS
    Signs the checksums of Hiili's downloads with the release key (docs/cra/, action A6).

.DESCRIPTION
    Each FILE.sha256 gets FILE.sha256.sig, an SSH signature (Ed25519, namespace "hiili-release") that anyone checks
    with ssh-keygen (in Windows 10 and 11, Linux and macOS) and packaging\signing\allowed_signers. In a Command Prompt:
        ssh-keygen -Y verify -f allowed_signers -I hiili-release -n hiili-release -s FILE.sha256.sig < FILE.sha256
    The Linux match is tools/sign-release.sh. The key is made once with tools\make-signing-keys.ps1.

    The private key is $env:HIILI_SIGNING_KEY, or %USERPROFILE%\.hiili-signing\hiili-release. ssh-keygen asks for its
    passphrase once. Each signature is checked right away against packaging\signing\allowed_signers, the published key,
    so a signature made with any other key fails here instead of on a player's computer.

    Linux packages built where the key is not (a VM, another machine) are signed here afterwards: copy their .tar.gz,
    .AppImage and .sha256 into dist\ and run this.

.EXAMPLE
    .\tools\sign-release.ps1
    .\tools\sign-release.ps1 dist\Hiili-1.6.0-windows.zip.sha256
#>
param(
    # The checksums to sign (default: every dist\*.sha256 that has no .sig newer than itself).
    [string[]]$Path = @(),
    # If there is no key, only warn that the files are unsigned (the packaging script passes this).
    [switch]$IfKey
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$key = $env:HIILI_SIGNING_KEY
if (-not $key) { $key = Join-Path $HOME '.hiili-signing\hiili-release' }
$signers = Join-Path $root 'packaging\signing\allowed_signers'
$namespace = 'hiili-release'

if ($Path.Count -eq 0) {
    $Path = @(Get-ChildItem -Path (Join-Path $root 'dist') -Filter '*.sha256' -File -ErrorAction SilentlyContinue |
        Where-Object { -not (Test-Path "$($_.FullName).sig") -or (Get-Item "$($_.FullName).sig").LastWriteTime -lt $_.LastWriteTime } |
        ForEach-Object { $_.FullName })
    if ($Path.Count -eq 0) {
        Write-Host 'Nothing to sign: every dist\*.sha256 has its .sig.'
        return
    }
}
$Path = @($Path | ForEach-Object { (Resolve-Path $_).Path })

if (-not (Test-Path $key)) {
    $message = "no release signing key at $key (set HIILI_SIGNING_KEY, or make one with tools\make-signing-keys.ps1)"
    if ($IfKey) {
        Write-Warning "${message}: these are NOT signed, do not publish them until tools\sign-release.ps1 has signed them:"
        $Path | ForEach-Object { Write-Warning "   $_" }
        return
    }
    throw $message
}
$ssh = Get-Command ssh-keygen -ErrorAction SilentlyContinue
if ($ssh) { $ssh = $ssh.Source } else { $ssh = Join-Path $env:WINDIR 'System32\OpenSSH\ssh-keygen.exe' }
if (-not (Test-Path $ssh)) { throw 'ssh-keygen not found: add the Windows feature "OpenSSH Client"' }

Write-Host "== Signing $($Path.Count) checksum file(s) with $key" -ForegroundColor Cyan
foreach ($sum in $Path) { Remove-Item -Force "$sum.sig" -ErrorAction SilentlyContinue }
& $ssh -q -Y sign -f $key -n $namespace @Path
if ($LASTEXITCODE -ne 0) { throw "ssh-keygen failed to sign (exit code $LASTEXITCODE)" }

# Checked against the published key. Before it is published (packaging\signing\ not made yet), against the key's own .pub.
$check = $signers
$temporary = $null
$output = [IO.Path]::GetTempFileName()
if (-not (Test-Path $check)) {
    Write-Warning "packaging\signing\allowed_signers is missing: checking against $key.pub instead. Publish the key (tools\make-signing-keys.ps1)."
    $temporary = [IO.Path]::GetTempFileName()
    $public = ((Get-Content -Raw "$key.pub").Trim() -split ' ')[0..1] -join ' '
    [IO.File]::WriteAllText($temporary, "$namespace namespaces=`"$namespace`" $public`n")
    $check = $temporary
}
try {
    foreach ($sum in $Path) {
        # ssh-keygen reads the signed file from its standard input; PowerShell's own pipe would change its bytes.
        $arguments = "-Y verify -f `"$check`" -I $namespace -n $namespace -s `"$sum.sig`""
        $p = Start-Process -FilePath $ssh -ArgumentList $arguments -RedirectStandardInput $sum -NoNewWindow -Wait -PassThru `
            -RedirectStandardOutput $output
        if ($p.ExitCode -ne 0) {
            Remove-Item -Force "$sum.sig" -ErrorAction SilentlyContinue
            throw "The signature of $sum does not match the published key in packaging\signing\: is HIILI_SIGNING_KEY the release key?"
        }
        Write-Host "   signed: $sum.sig"
    }
} finally {
    Remove-Item -Force $output -ErrorAction SilentlyContinue
    if ($temporary) { Remove-Item -Force $temporary -ErrorAction SilentlyContinue }
}

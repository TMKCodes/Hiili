<#
.SYNOPSIS
    Makes Hiili's release signing keys, once (docs/cra/, action A6).

.DESCRIPTION
    Two self-made keys, no certificate authority:
      - an Ed25519 key that signs each download's .sha256 (tools\sign-release.ps1, tools/sign-release.sh). Its private
        half is %USERPROFILE%\.hiili-signing\hiili-release, protected by the passphrase ssh-keygen asks for.
      - a self-signed code signing certificate that signs Hiili.exe (Authenticode, package-windows-client.ps1). Its
        private key stays in the Windows certificate store (Cert:\CurrentUser\My, "Hiili code signing").
    The public halves are written to packaging\signing\, to commit and to publish at
    https://hiili.hoosat.fi/legal/security.html:
        allowed_signers      the Ed25519 public key, in the form ssh-keygen -Y verify reads
        hiili-release.pub    the same as an SSH public key
        hiili-codesign.cer   the certificate
        FINGERPRINTS.txt     the key's fingerprint and the certificate's thumbprint, to compare by eye
    Run it again and it keeps the keys that exist and only writes the public halves again.

    Back up both private halves somewhere offline: the key file, and the certificate with -BackupPfx. A lost key means a
    new one that players must learn to trust again; a stolen one means revoking it on the security page.

.EXAMPLE
    .\tools\make-signing-keys.ps1
    .\tools\make-signing-keys.ps1 -BackupPfx E:\hiili-codesign.pfx
#>
param(
    # The certificate's subject: the name Windows shows as the exe's signer.
    [string]$Subject = 'CN=Toni Lukkaroinen, OU=Hiili, C=FI',
    [int]$Years = 10,
    # Also export the certificate with its private key to this password-protected .pfx (asks for the password).
    [string]$BackupPfx = ''
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$out = Join-Path $root 'packaging\signing'
$key = $env:HIILI_SIGNING_KEY
if (-not $key) { $key = Join-Path $HOME '.hiili-signing\hiili-release' }
$friendly = 'Hiili code signing'
$namespace = 'hiili-release'
New-Item -ItemType Directory -Force $out | Out-Null

# ---- The Ed25519 key for the checksums
$ssh = Get-Command ssh-keygen -ErrorAction SilentlyContinue
if ($ssh) { $ssh = $ssh.Source } else { $ssh = Join-Path $env:WINDIR 'System32\OpenSSH\ssh-keygen.exe' }
if (-not (Test-Path $ssh)) { throw 'ssh-keygen not found: add the Windows feature "OpenSSH Client"' }
if (Test-Path $key) {
    Write-Host "Keeping the release key $key" -ForegroundColor Yellow
} else {
    New-Item -ItemType Directory -Force (Split-Path -Parent $key) | Out-Null
    Write-Host "== Making the release key $key (choose a passphrase; it is asked at every signing)" -ForegroundColor Cyan
    & $ssh -t ed25519 -a 100 -C 'Hiili release signing' -f $key
    if ($LASTEXITCODE -ne 0) { throw "ssh-keygen failed (exit code $LASTEXITCODE)" }
}
$public = ((Get-Content -Raw "$key.pub").Trim() -split ' ')[0..1] -join ' '
[IO.File]::WriteAllText((Join-Path $out 'hiili-release.pub'), "$public Hiili release signing`n")
[IO.File]::WriteAllText((Join-Path $out 'allowed_signers'), "$namespace namespaces=`"$namespace`" $public`n")
$keyFingerprint = (& $ssh -l -E sha256 -f "$key.pub") -join ''

# ---- The code signing certificate for Hiili.exe
$cert = Get-ChildItem Cert:\CurrentUser\My -CodeSigningCert | Where-Object { $_.FriendlyName -eq $friendly -and $_.HasPrivateKey } |
    Sort-Object NotAfter -Descending | Select-Object -First 1
if ($cert) {
    Write-Host "Keeping the code signing certificate $($cert.Thumbprint) ($($cert.Subject), until $($cert.NotAfter.ToString('d.M.yyyy')))" -ForegroundColor Yellow
} else {
    Write-Host "== Making a self-signed code signing certificate for $Subject" -ForegroundColor Cyan
    $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject $Subject -FriendlyName $friendly `
        -CertStoreLocation Cert:\CurrentUser\My -KeyAlgorithm RSA -KeyLength 3072 -HashAlgorithm SHA256 `
        -KeyExportPolicy Exportable -NotAfter (Get-Date).AddYears($Years)
}
Export-Certificate -Cert $cert -FilePath (Join-Path $out 'hiili-codesign.cer') -Type CERT | Out-Null
if ($BackupPfx) {
    $password = Read-Host -AsSecureString "Password for $BackupPfx"
    Export-PfxCertificate -Cert $cert -FilePath $BackupPfx -Password $password | Out-Null
    Write-Host "Backed up the certificate with its key to $BackupPfx" -ForegroundColor Green
}

$fingerprints = @"
Hiili release signing keys. Compare these with https://hiili.hoosat.fi/legal/security.html.

Checksums (each download's .sha256.sig): Ed25519 SSH key
  $keyFingerprint
  $public

Hiili.exe (Authenticode, self-signed): certificate "$($cert.Subject)"
  SHA-1 thumbprint  $($cert.Thumbprint)
  SHA-256           $((Get-FileHash -Algorithm SHA256 (Join-Path $out 'hiili-codesign.cer')).Hash)
  valid             $($cert.NotBefore.ToString('yyyy-MM-dd')) to $($cert.NotAfter.ToString('yyyy-MM-dd'))
"@
[IO.File]::WriteAllText((Join-Path $out 'FINGERPRINTS.txt'), ($fingerprints -replace "`r`n", "`n") + "`n")

Write-Host "== Public halves written to packaging\signing\" -ForegroundColor Green
Write-Host $fingerprints
Write-Host ''
Write-Host 'Next: commit packaging\signing\, put FINGERPRINTS.txt and allowed_signers on the security page of hiili.hoosat.fi,'
Write-Host "and back up $key (and the certificate: -BackupPfx) somewhere offline."

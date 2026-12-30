# Windows PowerShell 5.1+ or PowerShell 7. Requires 7-Zip.
param([switch]$Tests,[string]$Cache)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$deps = Join-Path $root 'build\deps'
if (!$Cache) { $Cache = Join-Path $root 'build' }
New-Item -ItemType Directory -Force $deps, $Cache | Out-Null
$seven = Join-Path $env:ProgramFiles '7-Zip\7z.exe'
if (!(Test-Path $seven)) { $seven = (Get-Command 7z.exe).Source }
$base = 'https://github.com/zhongfly/mpv-winbuild/releases/download/2026-12-29-58b912f0c0'
function Expand-VerifiedPackage([string]$Name,[string]$Expected) {
    $file = Join-Path $Cache $Name
    if (!(Test-Path -LiteralPath $file)) {
        Invoke-WebRequest "$base/$Name" -OutFile $file -UseBasicParsing
    }
    if ((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -ne $Expected) {
        throw "SHA256 mismatch for $Name"
    }
    & $seven x -y "-o$deps" $file
    if ($LASTEXITCODE) { throw "Cannot extract $Name" }
}
Expand-VerifiedPackage 'mpv-dev-lgpl-x86_64-20261229-git-58b912f0c0.7z' '82862d7fe56656b42ee7fcb1645424a489803aef7e033ac8c7a40c4bfe8ecfa0'
if ($Tests) {
    Expand-VerifiedPackage 'ffmpeg-lgpl-x86_64-git-6c81307cf.7z' '6eadd8680d261539a8c7162deec09608d6deb82fa42436402887ba32ffbcb6a9'
}

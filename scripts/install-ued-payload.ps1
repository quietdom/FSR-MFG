# Installs the UED/VVC unlocker payload (xinput1_4.dll) into a LarpCity bin folder.
# Source: https://github.com/Qu34tin/VI-Larp-UED-VVC-Unlocker (installer MIT; payload as-is)
# Usage:
#   .\install-ued-payload.ps1 -GameBin "C:\path\to\Larp\bin" -PayloadDll "C:\path\to\xinput1_4.dll"
#   .\install-ued-payload.ps1 -GameBin "C:\path\to\Larp\bin" -Undo
param(
    [Parameter(Mandatory = $true)][string]$GameBin,
    [string]$PayloadDll,
    [switch]$Undo
)
$ErrorActionPreference = 'Stop'
$target = Join-Path $GameBin 'xinput1_4.dll'
$expected = '9DFEAE0B32A3E39377906707148235792CB167432911CAC60360B05D69533ECF'

if (Get-Process -Name 'larp' -ErrorAction SilentlyContinue) {
    throw 'Game is running. Close it first, then rerun.'
}

if ($Undo) {
    $backups = Get-ChildItem $GameBin -Filter 'xinput1_4.dll.backup-*' -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending
    if (Test-Path $target) { Remove-Item $target -Force }
    if ($backups) {
        Copy-Item $backups[0].FullName $target -Force
        Write-Host "Restored $($backups[0].Name) -> xinput1_4.dll"
    } else {
        Write-Host 'Payload removed (no backup existed).'
    }
    return
}

if (-not $PayloadDll -or -not (Test-Path $PayloadDll)) {
    throw 'Pass -PayloadDll <path to bundled xinput1_4.dll from the unlocker repo/releases>.'
}
$hash = (Get-FileHash $PayloadDll -Algorithm SHA256).Hash
if ($hash -ne $expected) {
    Write-Warning "Payload hash differs from published bundled unlocker ($hash). Continuing anyway."
}
if (Test-Path $target) {
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    Copy-Item $target "$GameBin\xinput1_4.dll.backup-$stamp" -Force
    Write-Host "Backed up existing xinput1_4.dll -> xinput1_4.dll.backup-$stamp"
}
Copy-Item $PayloadDll $target -Force
Write-Host "Installed xinput1_4.dll (sha256 $($hash.Substring(0,16))...) into $GameBin"
Write-Host 'Note: this installs the payload only. The LarpCity larp.exe patch is skipped for unrecognised/custom builds.'

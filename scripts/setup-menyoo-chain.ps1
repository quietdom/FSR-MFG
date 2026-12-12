# Menyoo front-chain setup for LarpCity + OptiScaler.
# Verified order: bin\dxgi.dll = Menyoo (front), bin\OptiScaler.dll = OptiScaler (behind).
# Usage:
#   .\setup-menyoo-chain.ps1 -MenyooDxgi "C:\path\to\menyoo trainer dxgi.dll" -GameBin "C:\path\to\Larp\bin"
#   .\setup-menyoo-chain.ps1 -GameBin "C:\path\to\Larp\bin" -Undo
param(
    [Parameter(Mandatory = $true)][string]$GameBin,
    [string]$MenyooDxgi,
    [switch]$Undo
)
$ErrorActionPreference = 'Stop'

if (Get-Process -Name 'larp' -ErrorAction SilentlyContinue) {
    throw 'Game is running. Close it first, then rerun.'
}
$dxgi = Join-Path $GameBin 'dxgi.dll'
$opti = Join-Path $GameBin 'OptiScaler.dll'

if ($Undo) {
    if (-not (Test-Path $opti)) { throw 'No OptiScaler.dll to restore.' }
    if (Test-Path $dxgi) { Remove-Item $dxgi -Force }
    Move-Item $opti $dxgi -Force
    Write-Host 'Undone: OptiScaler.dll -> dxgi.dll (Menyoo removed).'
    return
}

if (-not $MenyooDxgi -or -not (Test-Path $MenyooDxgi)) {
    throw 'Pass -MenyooDxgi <path to Menyoo trainer dxgi.dll>.'
}
if (-not (Test-Path $dxgi)) { throw "No dxgi.dll in $GameBin - install OptiScaler first." }
if (Test-Path $opti) { throw "OptiScaler.dll already exists in $GameBin - chain already set up (or clean it up first)." }

Move-Item $dxgi $opti -Force
Copy-Item $MenyooDxgi $dxgi -Force
Write-Host 'Chain set: dxgi.dll = Menyoo (front), OptiScaler.dll = OptiScaler (behind).'
Write-Host 'Undo: rerun with -Undo.'

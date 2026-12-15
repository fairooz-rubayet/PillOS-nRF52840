<#
.SYNOPSIS
    Flash PillOS to an nRF52840 board (DK PCA10056, XIAO BLE, ...).

.DESCRIPTION
    Uses pyOCD with a CMSIS-DAP probe (DKs have one onboard; XIAO needs
    an external debug probe for SWD, or use its UF2 bootloader flow
    with a .uf2 built by your tools - PillOS ships .bin/.hex).
    Falls back to printed manual steps when pyOCD is absent.

.EXAMPLE
    .\tools\flash.ps1
#>
param()

$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
$hex  = Join-Path $root "build\PillOS.hex"
$elf  = Join-Path $root "build\PillOS.elf"

if (-not (Test-Path $hex)) {
    Write-Host "[flash] build/PillOS.hex not found - building first..."
    python (Join-Path $root "tools\build.py")
    if ($LASTEXITCODE -ne 0) { exit 1 }
}

$pyocd = Get-Command pyocd -ErrorAction SilentlyContinue
if ($pyocd) {
    Write-Host "[flash] pyOCD erase + flash (bare-metal image at 0x0)..."
    & $pyocd.Source erase --target nrf52840_xxaa --chip
    & $pyocd.Source flash --target nrf52840_xxaa $hex
    Write-Host "[flash] done. Serial console: P0.06 (TX) / P0.08 (RX) -> USB-TTL, 115200 8N1."
    exit 0
}

Write-Host @"
[flash] pyOCD not found (pip install pyocd). Manual options:

DK (PCA10056):  erase all in nRF Connect for Desktop > Programmer, then
  pyocd flash --target nrf52840_xxaa build/PillOS.hex
  (bare-metal PillOS runs at flash 0x0 with NO SoftDevice/MBR)

XIAO BLE Sense: use a CMSIS-DAP/SWD probe as above, or wire:
  P0.06 (TX) -> adapter RX, P0.08 (RX) -> adapter TX, GND -> GND.
"@
exit 1

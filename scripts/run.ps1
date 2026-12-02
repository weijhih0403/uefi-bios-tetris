# Run EDK II Tetris under QEMU + OVMF
$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $PSScriptRoot
$Esp = Join-Path $Root "esp"
$Efi = Join-Path $Esp "EFI\BOOT\BOOTX64.EFI"
$Ovmf = Join-Path $Root "vendor\OVMF.fd"

if (-not (Test-Path $Efi)) {
  Write-Host "BOOTX64.EFI missing; building with EDK II..."
  & (Join-Path $PSScriptRoot "build.ps1")
}

function Find-Qemu {
  $cmd = Get-Command qemu-system-x86_64 -ErrorAction SilentlyContinue
  if ($cmd) { return $cmd.Source }

  $candidates = @(
    "${env:ProgramFiles}\qemu\qemu-system-x86_64.exe",
    "${env:ProgramFiles(x86)}\qemu\qemu-system-x86_64.exe",
    "$env:LOCALAPPDATA\Programs\qemu\qemu-system-x86_64.exe"
  )
  foreach ($c in $candidates) {
    if (Test-Path $c) { return $c }
  }
  return $null
}

$qemu = Find-Qemu
if (-not $qemu) {
  Write-Error "qemu-system-x86_64 not found. Install: winget install SoftwareFreedomConservancy.QEMU"
}

if (-not (Test-Path $Ovmf)) {
  Write-Error "OVMF missing: $Ovmf"
}

# QEMU fat: driver needs forward slashes on some builds
$EspFat = ($Esp -replace "\\", "/")
$espDrive = "fat:rw:$EspFat"

Write-Host "QEMU: $qemu"
Write-Host "OVMF: $Ovmf"
Write-Host "ESP:  $Esp"
Write-Host "Click the QEMU window so it receives keyboard input."

& $qemu `
  -machine q35 `
  -m 256 `
  -net none `
  -drive "if=pflash,format=raw,readonly=on,file=$Ovmf" `
  -drive "format=raw,file=$espDrive"

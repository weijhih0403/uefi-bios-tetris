# Build TetrisPkg with EDK II -> esp/EFI/BOOT/BOOTX64.EFI
$ErrorActionPreference = "Stop"

# EDK II / cmd.exe handle Unicode paths poorly. Prefer ASCII junction if present.
$ScriptRoot = if ($PSScriptRoot) { $PSScriptRoot } else { Split-Path -Parent $MyInvocation.MyCommand.Path }
$RealRoot = Split-Path -Parent $ScriptRoot
$Root = if (Test-Path "C:\uefi-tetris\edk2\edksetup.bat") { "C:\uefi-tetris" } else { $RealRoot }

$Edk2 = Join-Path $Root "edk2"
$EspBoot = Join-Path $Root "esp\EFI\BOOT"
$OutEfi = Join-Path $EspBoot "BOOTX64.EFI"

if (-not (Test-Path (Join-Path $Edk2 "edksetup.bat"))) {
  Write-Error "edk2 not found at $Edk2. Clone tianocore/edk2 first."
}

function Find-VcVars {
  $roots = @(
    "${env:ProgramFiles}\Microsoft Visual Studio\2022\BuildTools",
    "${env:ProgramFiles}\Microsoft Visual Studio\2022\Community",
    "${env:ProgramFiles}\Microsoft Visual Studio\2022\Professional",
    "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools",
    "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\Community"
  )
  foreach ($r in $roots) {
    $p = Join-Path $r "VC\Auxiliary\Build\vcvars64.bat"
    if (Test-Path $p) { return $p }
  }
  return $null
}

$vcvars = Find-VcVars
if (-not $vcvars) {
  Write-Error "VS2022 C++ tools not found. Install Build Tools with VCTools workload."
}

$ToolChain = "VS2022"
$Nasm = (Get-Command nasm -ErrorAction SilentlyContinue).Source
if (-not $Nasm) {
  Write-Error "nasm not found on PATH"
}
$NasmPrefix = Split-Path -Parent $Nasm
if (-not $NasmPrefix.EndsWith("\")) { $NasmPrefix += "\" }

$BuildCmd = @"
@echo off
setlocal EnableExtensions
call "$vcvars"
if errorlevel 1 exit /b 1
cd /d "$Root"
if errorlevel 1 exit /b 1
set WORKSPACE=$Root
set EDK_TOOLS_PATH=$Edk2\BaseTools
set PACKAGES_PATH=$Edk2;$Root
set PYTHON3_ENABLE=TRUE
set PYTHON_COMMAND=py -3
set HOST_ARCH=X64
set NASM_PREFIX=$NasmPrefix
echo WORKSPACE=%WORKSPACE%
echo NASM_PREFIX=%NASM_PREFIX%
REM Prefer X64 BaseTools binaries (GenFw etc.) when present
if exist "%EDK_TOOLS_PATH%\Bin\Win64\GenFw.exe" (
  set "EDK_TOOLS_BIN=%EDK_TOOLS_PATH%\Bin\Win64"
  set "PATH=%EDK_TOOLS_PATH%\Bin\Win64;%PATH%"
)
cd /d "$Edk2"
call edksetup.bat
if errorlevel 1 exit /b 1
if exist "%EDK_TOOLS_PATH%\Bin\Win64\GenFw.exe" (
  set "EDK_TOOLS_BIN=%EDK_TOOLS_PATH%\Bin\Win64"
  set "PATH=%EDK_TOOLS_PATH%\Bin\Win64;%PATH%"
)
cd /d "$Root"
build -a X64 -t $ToolChain -b RELEASE -p TetrisPkg\TetrisPkg.dsc -n %NUMBER_OF_PROCESSORS%
exit /b %ERRORLEVEL%
"@

$CmdFile = Join-Path $env:TEMP "edk2-build-tetris.cmd"
Set-Content -Path $CmdFile -Value $BuildCmd -Encoding ASCII

Write-Host "WORKSPACE: $Root"
Write-Host "Tool chain: $ToolChain"
Write-Host "Running EDK II build..."
& cmd.exe /c $CmdFile
if ($LASTEXITCODE -ne 0) {
  Write-Error "EDK II build failed with exit code $LASTEXITCODE"
}

$Built = Get-ChildItem -Path (Join-Path $Root "Build\TetrisPkg") -Filter "Tetris.efi" -Recurse -ErrorAction SilentlyContinue |
  Where-Object { $_.FullName -match "\\X64\\" } |
  Select-Object -First 1

if (-not $Built) {
  Write-Error "Tetris.efi not found under Build\TetrisPkg"
}

New-Item -ItemType Directory -Force -Path $EspBoot | Out-Null
Copy-Item -Force $Built.FullName $OutEfi
Write-Host ("OK: {0} -> {1} ({2} bytes)" -f $Built.FullName, $OutEfi, (Get-Item $OutEfi).Length)

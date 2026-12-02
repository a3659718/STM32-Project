# Host-side syntax/type check of ALL firmware sources (incl. HAL/FreeRTOS-dependent ones)
# against signature-faithful stub headers. Uses MSVC cl /Zs (parse + type check, no codegen).
#   powershell -ExecutionPolicy Bypass -File tests\syntax\check.ps1
# This does NOT replace an arm-none-eabi-gcc build inside the real CubeMX project.
# Kept ASCII-only: Windows PowerShell 5.1 reads BOM-less scripts as ANSI.
$ErrorActionPreference = 'Stop'
$stub = Split-Path -Parent $MyInvocation.MyCommand.Path
$fw   = (Resolve-Path (Join-Path $stub '..\..\firmware')).Path
$gen  = Join-Path $env:TEMP 'thermoz_syntax'
New-Item -ItemType Directory -Force $gen | Out-Null

# Wrapper headers with the real names, pointing at the stubs
foreach ($h in 'FreeRTOS','task','semphr','queue','stream_buffer','event_groups') {
    Set-Content -Encoding ascii (Join-Path $gen "$h.h") '#include "stub_rtos.h"'
}
Set-Content -Encoding ascii (Join-Path $gen 'main.h') '#include "stub_hal.h"'
Set-Content -Encoding ascii (Join-Path $gen 'usbd_def.h') '#include "stub_usb.h"'
Set-Content -Encoding ascii (Join-Path $gen 'usbd_cdc_if.h') '#include "stub_usb.h"'
Set-Content -Encoding ascii (Join-Path $gen 'force.h') '#define __attribute__(x)'

$dirs = 'config','common','protocol','drivers','control','bsp','services','app'
$incArgs = (@($gen, $stub) + ($dirs | ForEach-Object { "$fw\$_" }) | ForEach-Object { "/I`"$_`"" }) -join ' '
$srcArgs = (Get-ChildItem $fw -Recurse -Filter *.c | ForEach-Object { "`"$($_.FullName)`"" }) -join ' '

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio C++ tools not found' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
# /wd4312: pointer-from-uint32 cast warns only on 64-bit host (target is 32-bit)
cmd /c "`"$vcvars`" >nul 2>nul && cl /nologo /utf-8 /std:c11 /Zs /W4 /WX /wd4200 /wd4312 /FI`"$gen\force.h`" $incArgs $srcArgs"
exit $LASTEXITCODE

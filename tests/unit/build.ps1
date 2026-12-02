# Run pure-logic unit tests on Windows:
#   powershell -ExecutionPolicy Bypass -File tests\unit\build.ps1
# Uses gcc (MSYS2/MinGW) if found, otherwise Visual Studio cl.exe.
# Kept ASCII-only: Windows PowerShell 5.1 reads BOM-less scripts as ANSI.
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$fw   = (Resolve-Path (Join-Path $here '..\..\firmware')).Path
$srcs = @((Join-Path $here 'test_main.c'),
          "$fw\protocol\crc.c", "$fw\protocol\frame.c",
          "$fw\drivers\ad5933_calc.c", "$fw\drivers\dac8551_calc.c",
          "$fw\control\pid.c", "$fw\control\tec_logic.c")
$incs = @($here, "$fw\common", "$fw\protocol", "$fw\drivers", "$fw\control")
$out  = Join-Path $env:TEMP 'thermoz_unit'
New-Item -ItemType Directory -Force $out | Out-Null

if (Get-Command gcc -ErrorAction SilentlyContinue) {
    $incArgs = $incs | ForEach-Object { "-I$_" }
    & gcc -std=c11 -Wall -Wextra -Werror -O1 $incArgs $srcs -lm -o "$out\test_runner.exe"
    if ($LASTEXITCODE -ne 0) { throw 'Compile failed' }
} else {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) { throw 'Neither gcc nor Visual Studio C++ tools found' }
    $vcvars  = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
    $incArgs = ($incs | ForEach-Object { "/I`"$_`"" }) -join ' '
    $srcArgs = ($srcs | ForEach-Object { "`"$_`"" }) -join ' '
    Push-Location $out
    try {
        cmd /c "`"$vcvars`" >nul 2>nul && cl /nologo /utf-8 /std:c11 /W4 /WX /wd4200 $incArgs $srcArgs /Fe:test_runner.exe"
        $rc = $LASTEXITCODE
    } finally {
        Pop-Location
    }
    if ($rc -ne 0) { throw 'Compile failed' }
}

& "$out\test_runner.exe"
exit $LASTEXITCODE

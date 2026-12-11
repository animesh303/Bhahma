<#
.SYNOPSIS
  Build and run the dependency-free //bhahma/components unit tests with MSVC and googletest,
  without GN or a Chromium build (minutes instead of hours).
.DESCRIPTION
  Needs: Visual Studio C++ tools, and chromium/src/third_party/googletest/src (from tools/sync.ps1).
  Output goes to out/quickcheck (gitignored). Exit code is the test binary's exit code.
  The full GN target bhahma_unittests remains the authoritative proof (BUILD-R7).
#>
[CmdletBinding()]
param([string]$Filter = '*')
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$Gtest = Join-Path $Root 'chromium\src\third_party\googletest\src\googletest'
if (-not (Test-Path (Join-Path $Gtest 'src\gtest-all.cc'))) { throw "googletest not found at $Gtest (run tools\sync.ps1 first)" }

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio C++ tools not found' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'

$Out = Join-Path $Root 'out\quickcheck'
New-Item -ItemType Directory -Force $Out | Out-Null

# Shim so test sources can keep Chromium's include path for gtest.
$shimDir = Join-Path $Out 'shim\testing\gtest\include\gtest'
New-Item -ItemType Directory -Force $shimDir | Out-Null
[IO.File]::WriteAllText((Join-Path $shimDir 'gtest.h'), "#include <gtest/gtest.h>`r`n")

$components = Join-Path $Root 'src\bhahma\components'

# Generated headers, as the GN actions produce them (PAL-R3: services.json).
$gen = Join-Path $Out 'gen'
$awsGen = Join-Path $gen 'bhahma\components\aws'
New-Item -ItemType Directory -Force $awsGen | Out-Null
& python (Join-Path $components 'aws\embed_json.py') (Join-Path $components 'aws\resources\services.json') (Join-Path $awsGen 'services_json.h') kServicesJson
if ($LASTEXITCODE -ne 0) { throw "embed_json.py failed ($LASTEXITCODE)" }
$sources = @(Get-ChildItem -Recurse -Path $components -Filter *.cc | ForEach-Object FullName)
$sources += (Join-Path $Gtest 'src\gtest-all.cc')
$sources += (Join-Path $Gtest 'src\gtest_main.cc')

# Include roots: src (for "bhahma/..."), generated headers, the shim (for "testing/gtest/..."), googletest.
$includes = @((Join-Path $Root 'src'), $gen, (Join-Path $Out 'shim'), (Join-Path $Gtest 'include'), $Gtest) | ForEach-Object { "/I`"$_`"" }
$srcList = ($sources | ForEach-Object { "`"$_`"" }) -join ' '
$exe = Join-Path $Out 'bhahma_components_quickcheck.exe'
$cl = "cl /nologo /std:c++20 /EHsc /W4 /WX /wd4100 /permissive- /utf-8 /MP /O1 $($includes -join ' ') $srcList /Fo`"$Out\\`" /Fe`"$exe`""
# gtest itself is not /W4 clean; compile it separately without /WX would complicate this script,
# so silence its known warnings only.
$cl = $cl -replace '/WX', '/WX /wd4389 /wd4996 /wd4127'

$bat = Join-Path $Out 'build.cmd'
[IO.File]::WriteAllText($bat, "@echo off`r`nset `"PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%`"`r`ncall `"$vcvars`" >nul`r`n$cl`r`n")
& cmd /c "`"$bat`""
if ($LASTEXITCODE -ne 0) { throw "compile failed ($LASTEXITCODE)" }

& $exe "--gtest_filter=$Filter"
exit $LASTEXITCODE

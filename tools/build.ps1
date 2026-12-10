<#
.SYNOPSIS
  gn gen + autoninja for a Bhahma config (BUILD-R5).
.EXAMPLE
  tools\build.ps1                         # dev config, target chrome
  tools\build.ps1 -Config release -Target mini_installer
  tools\build.ps1 -Target bhahma_unittests -Jobs 6
#>
[CmdletBinding()]
param(
  [ValidateSet('dev', 'release')][string]$Config = 'dev',
  [string[]]$Target = @('chrome'),
  [int]$Jobs = 10,          # about 1-1.5 GB per clang job; lower to 6 if the pagefile thrashes
  [switch]$GenOnly
)
$ErrorActionPreference = 'Stop'
. (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) 'env.ps1')

if (-not (Test-Path (Join-Path $Src '.git'))) { throw 'chromium/src missing: run tools\sync.ps1 first.' }
$argsFile = Join-Path $Root "tools\args\$Config.gn"
$out = "out\$Config"

Invoke-BhahmaMirror   # src/bhahma -> chromium/src/bhahma (see env.ps1)

Push-Location $Src
try {
  New-Item -ItemType Directory -Force $out | Out-Null
  # Copy args.gn verbatim; gn re-generates only when it changed.
  $dest = Join-Path $out 'args.gn'
  $new = Get-Content -Raw $argsFile
  if (-not (Test-Path $dest) -or (Get-Content -Raw $dest) -ne $new) { [IO.File]::WriteAllText((Join-Path $Src $dest), $new, [Text.Encoding]::ASCII) }
  gn gen $out
  if ($LASTEXITCODE -ne 0) { throw "gn gen failed ($LASTEXITCODE)" }
  if ($GenOnly) { return }
  $sw = [Diagnostics.Stopwatch]::StartNew()
  autoninja -C $out -j $Jobs @Target
  $code = $LASTEXITCODE
  Write-Output ("Build {0} in {1:hh\:mm\:ss} (exit {2})" -f ($(if ($code) { 'FAILED' } else { 'finished' })), $sw.Elapsed, $code)
  exit $code
} finally { Pop-Location }

<#
.SYNOPSIS
  Runs a program (from chromium/src) while holding the Bhahma build lock (see
  Enter-BhahmaBuildLock in env.ps1), so test runs never overlap a build or another test run.
.EXAMPLE
  powershell -File tools\locked.ps1 out\dev\bhahma_unittests.exe --gtest_filter=Aws*
#>
$ErrorActionPreference = 'Stop'
. (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) 'env.ps1')
if ($args.Count -lt 1) { throw 'usage: locked.ps1 <program> [args...]' }
$program = $args[0] -replace '/', '\'
if (-not [IO.Path]::IsPathRooted($program) -and (Test-Path (Join-Path $Src $program))) { $program = Join-Path $Src $program }
$rest = @($args | Select-Object -Skip 1)
$lock = Enter-BhahmaBuildLock
Push-Location $Src
try {
  # Through cmd so native stderr is passed through without PS 5.1 NativeCommandError records.
  $line = '"' + $program + '" ' + (($rest | ForEach-Object { if ($_ -match '\s') { '"' + $_ + '"' } else { $_ } }) -join ' ')
  cmd /c "$line 2>&1"
  $code = $LASTEXITCODE
} finally { Pop-Location; Exit-BhahmaBuildLock $lock }
exit $code

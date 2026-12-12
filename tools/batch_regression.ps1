<#
.SYNOPSIS
  Batch regression (see memory: once per batch): bhahma_unittests, bhahma_browsertests, the
  10-minute idle network check and check_specs, all under one hold of the build lock so no
  build or other test run overlaps (parallel agents share out/<config>).
  Logs go to out\regression\<timestamp>\.
#>
param([string]$Config = 'dev', [int]$IdleMinutes = 10)
$ErrorActionPreference = 'Stop'
$tools = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $tools 'env.ps1')
$logDir = Join-Path $Root ("out\regression\" + (Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Force $logDir | Out-Null
$outDir = Join-Path $Src "out\$Config"
$results = [ordered]@{}
$lock = Enter-BhahmaBuildLock
try {
  foreach ($suite in 'bhahma_unittests', 'bhahma_browsertests') {
    $log = Join-Path $logDir "$suite.log"
    Write-Output "==> $suite"
    cmd /c "`"$outDir\$suite.exe`" --no-sandbox > `"$log`" 2>&1"
    $results[$suite] = $LASTEXITCODE
    Select-String -Path $log -Pattern '^\d+ tests? (failed|crashed|timed out)|^Tests took|tests? failed:|^    \S+\.\S+ \(' | ForEach-Object { $_.Line }
  }
  Write-Output "==> idle network check ($IdleMinutes min)"
  & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $tools 'idle_netcheck.ps1') -Exe "$outDir\chrome.exe" -Minutes $IdleMinutes *> (Join-Path $logDir 'idle_netcheck.log')
  $results['idle_netcheck'] = $LASTEXITCODE
  Get-Content (Join-Path $logDir 'idle_netcheck.log') -Tail 15
} finally { Exit-BhahmaBuildLock $lock }
Write-Output '==> check_specs'
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $tools 'check_specs.ps1') *> (Join-Path $logDir 'check_specs.log')
$results['check_specs'] = $LASTEXITCODE
Get-Content (Join-Path $logDir 'check_specs.log') -Tail 5
Write-Output "==> results (exit codes) in $logDir"
$results.GetEnumerator() | ForEach-Object { Write-Output ("  {0,-22} {1}" -f $_.Key, $_.Value) }
# PKG-R7: tools\release.ps1 gates on this exit code.
if (@($results.Values | Where-Object { $_ -ne 0 }).Count -gt 0) { exit 1 }
exit 0

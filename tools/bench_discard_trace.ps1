<#
.SYNOPSIS
  Discard trace (LEAN-T9 diagnosis): one browser run, sampled every minute.

.DESCRIPTION
  Launches -Exe with a fresh profile and the benchmark URL set, then every
  -IntervalSec records the number of browser processes, renderer processes,
  working set and private bytes to a CSV. Discarded tabs release their
  renderer, so the renderer count shows when (and whether) Memory Saver
  discards. The browser also writes a verbose log for the discard code
  (--vmodule) next to the CSV.

.EXAMPLE
  tools\bench_discard_trace.ps1 -Exe chromium\src\out\release\chrome.exe -DurationSec 2100
#>
param(
  [Parameter(Mandatory)] [string]$Exe,
  [string]$Label = 'bhahma',
  [string]$UrlFile = '',
  [int]$DurationSec = 2100,
  [int]$IntervalSec = 60,
  [string]$OutDir = '',
  [string[]]$ExtraArgs = @(),
  # Written into the fresh user data dir's Local State, as bench_memory.ps1 does.
  # 0 = leave the default.
  [int]$DiscardAfterMinutes = 0
)
$ErrorActionPreference = 'Stop'
if (-not $UrlFile) { $UrlFile = Join-Path $PSScriptRoot 'bench_urls.txt' }
if (-not $OutDir) { $OutDir = Join-Path (Split-Path -Parent $PSScriptRoot) 'out\bench' }
New-Item -ItemType Directory -Force $OutDir | Out-Null
$stamp = (Get-Date).ToString('yyyyMMdd-HHmm')
$csv = Join-Path $OutDir "discard-trace-$Label-$stamp.csv"
$log = Join-Path $OutDir "discard-trace-$Label-$stamp.chrome.log"

$Exe = (Resolve-Path $Exe).Path
$urls = Get-Content $UrlFile | Where-Object { $_ -and -not $_.StartsWith('#') } | ForEach-Object { $_.Trim() }

function Get-BrowserProcesses([string]$exePath, [string]$profileDir) {
  Get-CimInstance Win32_Process -Filter "Name='$(Split-Path -Leaf $exePath)'" |
    Where-Object { $_.ExecutablePath -eq $exePath -and $_.CommandLine -like "*$profileDir*" }
}

$profileDir = Join-Path $env:TEMP "bhahma-trace-$Label-$([guid]::NewGuid().ToString('N').Substring(0,8))"
New-Item -ItemType Directory -Force $profileDir | Out-Null
if ($DiscardAfterMinutes -gt 0) {
  "{`"bhahma`":{`"lean`":{`"discard_after_minutes`":$DiscardAfterMinutes}}}" |
    Out-File -Encoding ascii (Join-Path $profileDir 'Local State')
}
$vmodule = 'page_discarding_helper=2,memory_saver*=2,tab_lifecycle_unit*=2,user_performance_tuning*=2,discard*=2'
$browserArgs = @("--user-data-dir=`"$profileDir`"", '--no-first-run', '--no-default-browser-check',
  '--enable-logging', "--log-file=`"$log`"", '--v=0', "--vmodule=$vmodule") + $ExtraArgs + $urls
'elapsed_s,time,processes,renderers,ws_mb,private_mb' | Out-File -Encoding ascii $csv
Write-Output "[$Label] trace for $DurationSec s, every $IntervalSec s -> $csv"
$main = Start-Process -FilePath $Exe -ArgumentList $browserArgs -PassThru
Write-Output "browser pid $($main.Id)"
$start = Get-Date
try {
  for ($t = $IntervalSec; $t -le $DurationSec; $t += $IntervalSec) {
    $wait = $t - ((Get-Date) - $start).TotalSeconds
    if ($wait -gt 0) { Start-Sleep -Seconds ([int]$wait) }
    $procs = @(Get-BrowserProcesses $Exe $profileDir)
    $renderers = @($procs | Where-Object { $_.CommandLine -like '*--type=renderer*' }).Count
    $ws = 0; $priv = 0
    foreach ($p in $procs) {
      $gp = Get-Process -Id $p.ProcessId -ErrorAction SilentlyContinue
      if ($gp) { $ws += $gp.WorkingSet64; $priv += $gp.PrivateMemorySize64 }
    }
    $row = "$t,$((Get-Date).ToString('s')),$($procs.Count),$renderers,$([math]::Round($ws/1MB)),$([math]::Round($priv/1MB))"
    Add-Content -Path $csv -Value $row -Encoding ascii
    Write-Output ("  {0,5}s: {1} processes, {2} renderers, ws {3} MB, private {4} MB" -f $t, $procs.Count, $renderers, [math]::Round($ws/1MB), [math]::Round($priv/1MB))
  }
} finally {
  if (-not $main.HasExited) { $null = $main.CloseMainWindow() }
  $deadline = (Get-Date).AddSeconds(20)
  while ((Get-Date) -lt $deadline -and @(Get-BrowserProcesses $Exe $profileDir).Count -gt 0) { Start-Sleep -Milliseconds 500 }
  foreach ($p in @(Get-BrowserProcesses $Exe $profileDir)) { try { Stop-Process -Id $p.ProcessId -Force -ErrorAction Stop } catch {} }
  Start-Sleep -Seconds 2
  Remove-Item -Recurse -Force $profileDir -ErrorAction SilentlyContinue
}
Write-Output "DONE: $csv (browser log: $log)"

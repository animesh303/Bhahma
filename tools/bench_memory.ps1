<#
.SYNOPSIS
  Memory benchmark (LEAN-T8, LEAN-R10, PKG-R4).

.DESCRIPTION
  For each run:
    1. Launch -Exe with a fresh temporary profile and open every URL in -UrlFile
       as a tab.
    2. After -FirstSampleSec (default 60 s), sum the working set and private
       bytes of all browser processes started from -Exe for that profile.
    3. Sample again at -SecondSampleSec (default 900 s = 15 min).
    4. Close the browser (graceful, then forced) and delete the profile.
  Writes one CSV row per run to -OutCsv and prints a summary.

  Run it for Bhahma and for stock Chromium at the same tag, with the same URL
  file, and compare the 15-minute medians: LEAN-R10 requires the ratio to be
  <= 0.70.

.EXAMPLE
  tools\bench_memory.ps1 -Exe chromium\src\out\release\chrome.exe -Label bhahma
#>
param(
  [Parameter(Mandatory)] [string]$Exe,
  [string]$Label = 'browser',
  [string]$UrlFile = '',
  [int]$Runs = 3,
  [int]$FirstSampleSec = 60,
  [int]$SecondSampleSec = 900,
  [string]$OutCsv = '',
  # Extra browser switches, for example '--no-sandbox'.
  [string[]]$ExtraArgs = @(),
  # Bhahma discard time in minutes, written into each fresh user data dir before
  # launch (bhahma.lean.discard_after_minutes). 0 = leave the default.
  # LEAN-R10 uses 10 with -SecondSampleSec 900: memory after discarding does
  # not depend on when discarding starts, so a short setting shortens runs.
  [int]$DiscardAfterMinutes = 0
)
$ErrorActionPreference = 'Stop'
if (-not $UrlFile) { $UrlFile = Join-Path $PSScriptRoot 'bench_urls.txt' }
if (-not $OutCsv) { $OutCsv = Join-Path (Split-Path -Parent $PSScriptRoot) "out\bench\memory-$((Get-Date).ToString('yyyyMMdd-HHmmss')).csv" }

$Exe = (Resolve-Path $Exe).Path
$urls = Get-Content $UrlFile | Where-Object { $_ -and -not $_.StartsWith('#') } | ForEach-Object { $_.Trim() }
if (-not $urls) { throw "No URLs in $UrlFile" }
New-Item -ItemType Directory -Force (Split-Path -Parent $OutCsv) | Out-Null

function Get-BrowserProcesses([string]$exePath, [string]$profileDir) {
  # Every process of this browser instance carries the profile path on its
  # command line (renderers and utilities inherit --user-data-dir).
  Get-CimInstance Win32_Process -Filter "Name='$(Split-Path -Leaf $exePath)'" |
    Where-Object { $_.ExecutablePath -eq $exePath -and $_.CommandLine -like "*$profileDir*" }
}

function Measure-Browser([string]$exePath, [string]$profileDir) {
  $procs = @(Get-BrowserProcesses $exePath $profileDir)
  $ws = 0; $priv = 0
  foreach ($p in $procs) {
    $gp = Get-Process -Id $p.ProcessId -ErrorAction SilentlyContinue
    if ($gp) { $ws += $gp.WorkingSet64; $priv += $gp.PrivateMemorySize64 }
  }
  [pscustomobject]@{ Processes = $procs.Count; WorkingSetMB = [math]::Round($ws / 1MB); PrivateMB = [math]::Round($priv / 1MB) }
}

function Stop-Browser([System.Diagnostics.Process]$main, [string]$exePath, [string]$profileDir) {
  if (-not $main.HasExited) { $null = $main.CloseMainWindow() }
  $deadline = (Get-Date).AddSeconds(20)
  while ((Get-Date) -lt $deadline -and @(Get-BrowserProcesses $exePath $profileDir).Count -gt 0) { Start-Sleep -Milliseconds 500 }
  foreach ($p in @(Get-BrowserProcesses $exePath $profileDir)) {
    try { Stop-Process -Id $p.ProcessId -Force -ErrorAction Stop } catch {}
  }
}

if (-not (Test-Path $OutCsv)) {
  'label,run,date,exe,tabs,processes_1,ws_mb_1,private_mb_1,processes_2,ws_mb_2,private_mb_2' | Out-File -Encoding ascii $OutCsv
}

$rows = @()
for ($run = 1; $run -le $Runs; $run++) {
  $profileDir = Join-Path $env:TEMP "bhahma-bench-$Label-$run-$([guid]::NewGuid().ToString('N').Substring(0,8))"
  New-Item -ItemType Directory -Force $profileDir | Out-Null
  if ($DiscardAfterMinutes -gt 0) {
    # A Local State pref (browser-wide), so it goes in the user data dir root.
    "{`"bhahma`":{`"lean`":{`"discard_after_minutes`":$DiscardAfterMinutes}}}" |
      Out-File -Encoding ascii (Join-Path $profileDir 'Local State')
  }
  $browserArgs = @("--user-data-dir=`"$profileDir`"", '--no-first-run', '--no-default-browser-check') + $ExtraArgs + $urls
  Write-Output "[$Label run $run/$Runs] launching $($urls.Count) tabs"
  $main = Start-Process -FilePath $Exe -ArgumentList $browserArgs -PassThru
  $start = Get-Date
  try {
    Start-Sleep -Seconds $FirstSampleSec
    $m1 = Measure-Browser $Exe $profileDir
    Write-Output ("  {0,4}s: {1} processes, working set {2} MB, private {3} MB" -f $FirstSampleSec, $m1.Processes, $m1.WorkingSetMB, $m1.PrivateMB)
    $wait = $SecondSampleSec - ((Get-Date) - $start).TotalSeconds
    if ($wait -gt 0) { Start-Sleep -Seconds ([int]$wait) }
    $m2 = Measure-Browser $Exe $profileDir
    Write-Output ("  {0,4}s: {1} processes, working set {2} MB, private {3} MB" -f $SecondSampleSec, $m2.Processes, $m2.WorkingSetMB, $m2.PrivateMB)
  } finally {
    Stop-Browser $main $Exe $profileDir
    Start-Sleep -Seconds 2
    Remove-Item -Recurse -Force $profileDir -ErrorAction SilentlyContinue
  }
  $row = "$Label,$run,$((Get-Date).ToString('s')),$Exe,$($urls.Count),$($m1.Processes),$($m1.WorkingSetMB),$($m1.PrivateMB),$($m2.Processes),$($m2.WorkingSetMB),$($m2.PrivateMB)"
  Add-Content -Path $OutCsv -Value $row -Encoding ascii
  $rows += $m2.WorkingSetMB
}

$sorted = $rows | Sort-Object
$median = $sorted[[int][math]::Floor(($sorted.Count - 1) / 2)]
Write-Output "RESULT: $Label median working set at $($SecondSampleSec)s = $median MB over $Runs run(s). CSV: $OutCsv"

<#
.SYNOPSIS
  Startup benchmark (PKG-T4, PKG-R4 AC1: cold start no slower than stock Chromium).

.DESCRIPTION
  For each run:
    1. Create a fresh temporary profile and a local page titled "bench-ready".
    2. Launch -Exe with that profile and the page, and time:
         window_ms  launch until the browser's main window exists;
         ready_ms   launch until the window title starts with "bench-ready", that is
                    the page has loaded and the tab title is drawn.
    3. Close the browser (graceful, then forced) and delete the profile.
  Writes one CSV row per run to -OutCsv and prints medians.

  Every run uses a fresh profile, so it includes first-run profile creation
  (the slowest start a user sees). The OS file cache is not flushed (that
  needs admin rights), so runs after the first are file-cache warm; run 1 is
  reported on its own as the coldest sample.

  Run it for Bhahma and for stock defaults on the same release binary, as the
  memory benchmark does:
    tools\bench_startup.ps1 -Exe chromium\src\out\release\chrome.exe -Label bhahma
    tools\bench_startup.ps1 -Exe chromium\src\out\release\chrome.exe -Label stock -ExtraArgs --bhahma-upstream-defaults
  Bhahma passes when its median ready_ms is no more than stock's (within noise).
  Makes no network requests: the page is a local file.
#>
param(
  [Parameter(Mandatory)] [string]$Exe,
  [string]$Label = 'browser',
  [int]$Runs = 10,
  [int]$TimeoutSec = 60,
  [string]$OutCsv = '',
  [string[]]$ExtraArgs = @()
)
$ErrorActionPreference = 'Stop'
if (-not $OutCsv) { $OutCsv = Join-Path (Split-Path -Parent $PSScriptRoot) "out\bench\startup-$((Get-Date).ToString('yyyyMMdd-HHmmss')).csv" }
$Exe = (Resolve-Path $Exe).Path
New-Item -ItemType Directory -Force (Split-Path -Parent $OutCsv) | Out-Null

$pageDir = Join-Path $env:TEMP "bhahma-bench-startup-page"
New-Item -ItemType Directory -Force $pageDir | Out-Null
$page = Join-Path $pageDir 'ready.html'
'<!DOCTYPE html><html><head><meta charset="utf-8"><title>bench-ready</title></head><body>ready</body></html>' |
  Out-File -Encoding ascii $page
$pageUrl = 'file:///' + ($page -replace '\\', '/')

function Get-BrowserProcesses([string]$exePath, [string]$profileDir) {
  Get-CimInstance Win32_Process -Filter "Name='$(Split-Path -Leaf $exePath)'" |
    Where-Object { $_.ExecutablePath -eq $exePath -and $_.CommandLine -like "*$profileDir*" }
}

function Stop-Browser([System.Diagnostics.Process]$main, [string]$exePath, [string]$profileDir) {
  if (-not $main.HasExited) { $null = $main.CloseMainWindow() }
  $deadline = (Get-Date).AddSeconds(20)
  while ((Get-Date) -lt $deadline -and @(Get-BrowserProcesses $exePath $profileDir).Count -gt 0) { Start-Sleep -Milliseconds 300 }
  foreach ($p in @(Get-BrowserProcesses $exePath $profileDir)) {
    try { Stop-Process -Id $p.ProcessId -Force -ErrorAction Stop } catch {}
  }
}

function Get-Median([double[]]$values) {
  $s = $values | Sort-Object
  if ($s.Count -eq 0) { return $null }
  if ($s.Count % 2) { return $s[($s.Count - 1) / 2] }
  return ($s[$s.Count / 2 - 1] + $s[$s.Count / 2]) / 2
}

if (-not (Test-Path $OutCsv)) {
  'label,run,date,exe,window_ms,ready_ms' | Out-File -Encoding ascii $OutCsv
}

$windowTimes = @(); $readyTimes = @(); $failures = 0
for ($run = 1; $run -le $Runs; $run++) {
  $profileDir = Join-Path $env:TEMP "bhahma-bench-start-$Label-$run-$([guid]::NewGuid().ToString('N').Substring(0,8))"
  New-Item -ItemType Directory -Force $profileDir | Out-Null
  $browserArgs = @("--user-data-dir=`"$profileDir`"", '--no-first-run', '--no-default-browser-check') + $ExtraArgs + @($pageUrl)
  $sw = [System.Diagnostics.Stopwatch]::StartNew()
  $main = Start-Process -FilePath $Exe -ArgumentList $browserArgs -PassThru
  $windowMs = $null; $readyMs = $null
  try {
    while ($sw.Elapsed.TotalSeconds -lt $TimeoutSec) {
      $main.Refresh()
      if ($main.HasExited) { break }
      if ($main.MainWindowHandle -ne [IntPtr]::Zero) {
        if ($null -eq $windowMs) { $windowMs = $sw.ElapsedMilliseconds }
        if ($main.MainWindowTitle -like 'bench-ready*') { $readyMs = $sw.ElapsedMilliseconds; break }
      }
      Start-Sleep -Milliseconds 10
    }
  } finally {
    Stop-Browser $main $Exe $profileDir
    Start-Sleep -Seconds 2
    Remove-Item -Recurse -Force $profileDir -ErrorAction SilentlyContinue
  }
  if ($null -eq $readyMs) {
    $failures++
    Write-Output "[$Label run $run/$Runs] FAILED: page title not seen within $TimeoutSec s (window_ms=$windowMs)"
    Add-Content -Path $OutCsv -Value "$Label,$run,$((Get-Date).ToString('s')),$Exe,$windowMs," -Encoding ascii
    continue
  }
  Write-Output ("[{0} run {1}/{2}] window {3} ms, ready {4} ms" -f $Label, $run, $Runs, $windowMs, $readyMs)
  Add-Content -Path $OutCsv -Value "$Label,$run,$((Get-Date).ToString('s')),$Exe,$windowMs,$readyMs" -Encoding ascii
  $windowTimes += $windowMs; $readyTimes += $readyMs
  Start-Sleep -Seconds 3
}
Remove-Item -Recurse -Force $pageDir -ErrorAction SilentlyContinue

if ($readyTimes.Count -eq 0) { Write-Output "RESULT: $Label no successful runs"; exit 1 }
$warmReady = if ($readyTimes.Count -gt 1) { $readyTimes[1..($readyTimes.Count - 1)] } else { $readyTimes }
Write-Output ("RESULT: {0} median window {1} ms, median ready {2} ms (runs 2+: {3} ms; run 1: {4} ms) over {5} run(s), {6} failed. CSV: {7}" -f `
  $Label, (Get-Median $windowTimes), (Get-Median $readyTimes), (Get-Median $warmReady), $readyTimes[0], $readyTimes.Count, $failures, $OutCsv)
if ($failures) { exit 1 }

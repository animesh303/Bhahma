<#
.SYNOPSIS
  Idle network check (LEAN-T5, LEAN-T8, LEAN-R7, LEAN-R11).

.DESCRIPTION
  Launches -Exe with a fresh temporary profile on its new tab page, records a
  NetLog for -Minutes (default 10), closes the browser, and lists every host
  contacted. Hosts not matched by tools\idle_allowlist.txt are reported, and
  the script exits 1 if there are any.

.EXAMPLE
  tools\idle_netcheck.ps1 -Exe chromium\src\out\dev\chrome.exe
#>
param(
  [Parameter(Mandatory)] [string]$Exe,
  [int]$Minutes = 10,
  [string]$Allowlist = '',
  [string]$OutDir = '',
  [string[]]$ExtraArgs = @()
)
$ErrorActionPreference = 'Stop'
if (-not $Allowlist) { $Allowlist = Join-Path $PSScriptRoot 'idle_allowlist.txt' }
if (-not $OutDir) { $OutDir = Join-Path (Split-Path -Parent $PSScriptRoot) 'out\bench' }
$Exe = (Resolve-Path $Exe).Path
New-Item -ItemType Directory -Force $OutDir | Out-Null
$stamp = (Get-Date).ToString('yyyyMMdd-HHmmss')
$netlog = Join-Path $OutDir "idle-netlog-$stamp.json"
$profileDir = Join-Path $env:TEMP "bhahma-idle-$stamp"
New-Item -ItemType Directory -Force $profileDir | Out-Null

function Get-BrowserProcesses {
  Get-CimInstance Win32_Process -Filter "Name='$(Split-Path -Leaf $Exe)'" |
    Where-Object { $_.ExecutablePath -eq $Exe -and $_.CommandLine -like "*$profileDir*" }
}

$browserArgs = @("--user-data-dir=`"$profileDir`"", '--no-first-run', '--no-default-browser-check',
                 "--log-net-log=`"$netlog`"", '--net-log-capture-mode=Default') + $ExtraArgs
Write-Output "Launching $Exe, idle for $Minutes min. NetLog: $netlog"
$main = Start-Process -FilePath $Exe -ArgumentList $browserArgs -PassThru
try {
  Start-Sleep -Seconds ($Minutes * 60)
} finally {
  # A graceful close lets the browser finish writing the NetLog.
  if (-not $main.HasExited) { $null = $main.CloseMainWindow() }
  $deadline = (Get-Date).AddSeconds(30)
  while ((Get-Date) -lt $deadline -and @(Get-BrowserProcesses).Count -gt 0) { Start-Sleep -Milliseconds 500 }
  foreach ($p in @(Get-BrowserProcesses)) { try { Stop-Process -Id $p.ProcessId -Force -ErrorAction Stop } catch {} }
  Start-Sleep -Seconds 2
  Remove-Item -Recurse -Force $profileDir -ErrorAction SilentlyContinue
}

$py = Join-Path $PSScriptRoot 'netlog_hosts.py'
python $py $netlog $Allowlist
exit $LASTEXITCODE

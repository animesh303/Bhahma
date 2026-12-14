<#
.SYNOPSIS
  Collects a performance and environment report from a PC where Bhahma runs poorly.

.DESCRIPTION
  Standalone: copy this one file to the slow PC and run it. Works for the installed
  build and for the portable zip: it finds a portable copy if the script sits in or next
  to the portable folder (or you run it from there); otherwise pass -ExePath
  "...\App\chrome.exe". The portable profile is read from <folder>\UserData. It needs no Bhahma source
  tree and no admin rights. Windows PowerShell 5.1 compatible.

    powershell -ExecutionPolicy Bypass -File collect_diagnostics.ps1

  For the most useful report, start Bhahma first with the tabs you normally use, wait
  a few minutes, then run this. The script also runs a startup test and a page load
  test on real public sites; both open their own temporary Bhahma windows with a
  throwaway profile, so your profile is not used. The page load test needs the network.
  Close other browsers first for cleaner numbers.

  It writes one zip to the Desktop (or -OutDir) and prints its path. Nothing is
  uploaded. Open the zip and read it before you send it.

  Collected: Windows build, CPU, RAM, disk type and free space, GPU and driver,
  security products, power plan, installed Bhahma version, memory and process count of
  running Bhahma processes, a whitelist of Bhahma settings, crash dump file names and
  sizes, recent crash events for the browser, and startup timings,
  and cold-cache page load timings (Bhahma against stock defaults on the same binary)
  next to a raw network baseline, so a slow connection is not blamed on the browser.

  NOT collected: browsing history, cookies, page content, typed text, tab URLs, the
  contents of crash dumps, or anything under ~/.aws. Your user name is replaced by
  <user> in paths.

.PARAMETER ExePath
  chrome.exe of the Bhahma install. Found automatically for the standard install.
.PARAMETER UserDataDir
  Bhahma's User Data folder. Found automatically for the standard install.
.PARAMETER StartupRuns
  Startup runs for each of Bhahma and stock defaults. Default 5. Use 0 to skip.
.PARAMETER PageLoadRounds
  Rounds of the page load test (Bhahma and stock alternate each round). Default 2. 0 skips.
.PARAMETER Urls
  Sites for the page load test, comma separated. Default: 10 well-known public sites.
.PARAMETER TimeoutSec
  Seconds to wait for one page to load. Default 45.
.PARAMETER OutDir
  Folder for the zip. Default: the Desktop.
#>
param(
  [string]$ExePath = '',
  [string]$UserDataDir = '',
  [int]$StartupRuns = 5,
  [int]$PageLoadRounds = 2,
  [int]$TimeoutSec = 45,
  [string[]]$Urls = @(),
  [string]$OutDir = ''
)
$ErrorActionPreference = 'Continue'
$stamp = (Get-Date).ToString('yyyyMMdd-HHmmss')
if (-not $OutDir) { $OutDir = [Environment]::GetFolderPath('Desktop') }
$work = Join-Path $env:TEMP "bhahma-diag-$stamp"
New-Item -ItemType Directory -Force $work | Out-Null
$report = New-Object System.Collections.Generic.List[string]
function Add-Section([string]$title) { $report.Add(''); $report.Add("=== $title ===") }
function Add-Line([string]$line) { $report.Add($line) }
function Redact([string]$s) {
  if ($null -eq $s) { return $s }
  $s.Replace($env:USERNAME, '<user>').Replace($env:USERPROFILE, '%USERPROFILE%')
}
function Try-Do([string]$what, [scriptblock]$block) {
  try { & $block } catch { Add-Line "  ($what failed: $($_.Exception.Message))" }
}

# ---- locate Bhahma ----------------------------------------------------------
# Portable: <root>\App\chrome.exe with the profile in <root>\UserData (bhahma.cmd).
# Installed: %LOCALAPPDATA%\Bhahma\Application\chrome.exe, profile under %LOCALAPPDATA%\Bhahma.
$scriptDir = if ($PSScriptRoot) { $PSScriptRoot } else { (Get-Location).Path }
if (-not $ExePath) {
  $near = @($scriptDir, (Split-Path -Parent $scriptDir), (Get-Location).Path)
  $cands = @()
  foreach ($d in $near) {
    if (-not $d) { continue }
    $cands += (Join-Path $d 'App\chrome.exe')
    $cands += @(Get-ChildItem $d -Directory -Filter '*portable*' -ErrorAction SilentlyContinue | ForEach-Object { Join-Path $_.FullName 'App\chrome.exe' })
  }
  $cands += @(
    (Join-Path $env:LOCALAPPDATA 'Bhahma\Application\chrome.exe'),
    (Join-Path $env:ProgramFiles 'Bhahma\Application\chrome.exe'),
    (Join-Path ${env:ProgramFiles(x86)} 'Bhahma\Application\chrome.exe')
  )
  $ExePath = $cands | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
}
$isPortable = $false
$portableRoot = ''
if ($ExePath) {
  $ExePath = (Resolve-Path $ExePath).Path
  $exeDir = Split-Path -Parent $ExePath
  if ((Split-Path -Leaf $exeDir) -eq 'App' -and (Test-Path (Join-Path (Split-Path -Parent $exeDir) 'bhahma.cmd'))) {
    $isPortable = $true
    $portableRoot = Split-Path -Parent $exeDir
  }
}
if (-not $UserDataDir -and $ExePath) {
  if ($isPortable) {
    $UserDataDir = Join-Path $portableRoot 'UserData'
    if (-not (Test-Path $UserDataDir)) { $UserDataDir = '' }
  } else {
    $root = Join-Path $env:LOCALAPPDATA 'Bhahma'
    $UserDataDir = Get-ChildItem $root -Directory -ErrorAction SilentlyContinue |
      Where-Object { Test-Path (Join-Path $_.FullName 'Local State') } |
      Select-Object -First 1 -ExpandProperty FullName
  }
}

Add-Section 'Report'
Add-Line "Generated: $((Get-Date).ToString('s'))"
Add-Line "Script: collect_diagnostics.ps1, StartupRuns=$StartupRuns"
Add-Line "Bhahma exe: $(Redact $ExePath)"
Add-Line "Mode: $(if ($isPortable) { 'portable' } else { 'installed' })"
Add-Line "User data: $(Redact $UserDataDir)"

# ---- system -----------------------------------------------------------------
Add-Section 'Windows'
Try-Do 'os' {
  $os = Get-CimInstance Win32_OperatingSystem
  Add-Line "  $($os.Caption) build $($os.BuildNumber), $($os.OSArchitecture)"
  Add-Line "  Uptime: $([int]((Get-Date) - $os.LastBootUpTime).TotalHours) h"
  Add-Line "  Free physical memory now: $([int]($os.FreePhysicalMemory / 1024)) MB"
}
Try-Do 'virtualization' {
  $cs = Get-CimInstance Win32_ComputerSystem
  Add-Line "  Model: $($cs.Manufacturer) $($cs.Model)"
  Add-Line "  Hypervisor present: $($cs.HypervisorPresent)"
}

Add-Section 'CPU'
Try-Do 'cpu' {
  Get-CimInstance Win32_Processor | ForEach-Object {
    Add-Line "  $($_.Name.Trim()), $($_.NumberOfCores) cores, $($_.NumberOfLogicalProcessors) threads, $($_.MaxClockSpeed) MHz max"
  }
}

Add-Section 'Memory'
Try-Do 'ram' {
  $cs = Get-CimInstance Win32_ComputerSystem
  Add-Line "  Installed RAM: $([math]::Round($cs.TotalPhysicalMemory / 1GB, 1)) GB"
  Get-CimInstance Win32_PageFileUsage | ForEach-Object {
    Add-Line "  Pagefile: $($_.AllocatedBaseSize) MB allocated, $($_.CurrentUsage) MB in use"
  }
}

Add-Section 'Disks'
Try-Do 'disks' {
  Get-PhysicalDisk | ForEach-Object {
    Add-Line "  $($_.FriendlyName): $($_.MediaType), $($_.BusType), $([math]::Round($_.Size / 1GB)) GB, health $($_.HealthStatus)"
  }
  Get-Volume | Where-Object { $_.DriveLetter } | ForEach-Object {
    Add-Line "  $($_.DriveLetter): $([math]::Round($_.SizeRemaining / 1GB, 1)) GB free of $([math]::Round($_.Size / 1GB, 1)) GB"
  }
}

Add-Section 'GPU'
Try-Do 'gpu' {
  Get-CimInstance Win32_VideoController | ForEach-Object {
    Add-Line "  $($_.Name), driver $($_.DriverVersion) ($($_.DriverDate)), VRAM $([math]::Round($_.AdapterRAM / 1MB)) MB, status $($_.Status)"
  }
}
Add-Line '  For the browser side, ask the user to open bhahma://gpu and send a screenshot of "Graphics Feature Status".'

Add-Section 'Power'
Try-Do 'power' {
  $plan = powercfg /getactivescheme
  Add-Line "  $plan"
  $b = Get-CimInstance Win32_Battery -ErrorAction SilentlyContinue
  if ($b) { Add-Line "  Battery present, charge $($b.EstimatedChargeRemaining)%, status $($b.BatteryStatus)" }
}

Add-Section 'Security products'
Try-Do 'av' {
  Get-CimInstance -Namespace 'root/SecurityCenter2' -ClassName AntiVirusProduct | ForEach-Object {
    Add-Line "  $($_.displayName) (state $($_.productState))"
  }
}
Try-Do 'defender' {
  $mp = Get-MpComputerStatus
  Add-Line "  Defender real-time protection: $($mp.RealTimeProtectionEnabled)"
}
Try-Do 'smartappcontrol' {
  $k = Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\CI\Policy' -ErrorAction Stop
  Add-Line "  Smart App Control (VerifiedAndReputablePolicyState): $($k.VerifiedAndReputablePolicyState)  (0 off, 1 on, 2 evaluation)"
}

# ---- Bhahma install ----------------------------------------------------------
Add-Section 'Bhahma install'
if ($ExePath -and (Test-Path $ExePath)) {
  $fi = Get-Item $ExePath
  Add-Line "  Version: $($fi.VersionInfo.ProductVersion)"
  Add-Line "  chrome.exe size: $([math]::Round($fi.Length / 1MB)) MB, modified $($fi.LastWriteTime.ToString('s'))"
  Try-Do 'signature' {
    $sig = Get-AuthenticodeSignature $ExePath
    Add-Line "  Signature: $($sig.Status)"
  }
  if ($isPortable) {
    Add-Line "  Portable copy at: $(Redact $portableRoot)"
    if (-not (Test-Path (Join-Path $portableRoot 'App\\.sandbox-acl'))) {
      Add-Line '  WARNING: App\\.sandbox-acl is missing. Run bhahma.cmd once first, or renderers may fail to start and every test below will fail.'
    }
  } else {
    Add-Line "  Install is per-user: $($ExePath.StartsWith($env:LOCALAPPDATA))"
  }
  Try-Do 'install location drive' {
    $drv = (Get-Item $ExePath).PSDrive.Name
    Add-Line "  Installed on drive $($drv):"
  }
} else {
  Add-Line '  Bhahma chrome.exe not found. Pass -ExePath.'
}

# ---- running processes -------------------------------------------------------
Add-Section 'Running Bhahma processes right now'
if ($ExePath -and (Test-Path $ExePath)) {
  Try-Do 'processes' {
    $procs = Get-CimInstance Win32_Process -Filter "Name='chrome.exe'" |
      Where-Object { $_.ExecutablePath -eq $ExePath }
    # Skip our own startup-test processes if any are left over (none yet).
    if (-not $procs) {
      Add-Line '  Bhahma is not running. Start it with your usual tabs open and re-run for memory data.'
    } else {
      $byType = @{}
      $ws = 0; $priv = 0
      foreach ($p in $procs) {
        $type = 'browser'
        if ($p.CommandLine -match '--type=([a-z\-]+)') { $type = $Matches[1] }
        if ($p.CommandLine -match '--utility-sub-type=(\S+)') { $type = "utility:$($Matches[1])" }
        if (-not $byType.ContainsKey($type)) { $byType[$type] = @{ n = 0; ws = 0 } }
        $byType[$type].n++
        $byType[$type].ws += [int64]$p.WorkingSetSize
        $ws += [int64]$p.WorkingSetSize
      }
      foreach ($pp in Get-Process -Id ($procs.ProcessId) -ErrorAction SilentlyContinue) { $priv += $pp.PrivateMemorySize64 }
      Add-Line "  Processes: $(@($procs).Count)"
      Add-Line "  Total working set: $([int]($ws / 1MB)) MB, private bytes: $([int]($priv / 1MB)) MB"
      foreach ($k in ($byType.Keys | Sort-Object)) {
        Add-Line ("  {0,-34} {1,3} proc  {2,6} MB" -f $k, $byType[$k].n, [int]($byType[$k].ws / 1MB))
      }
      $cpu = (Get-Counter '\Process(chrome*)\% Processor Time' -SampleInterval 2 -MaxSamples 2 -ErrorAction SilentlyContinue)
      if ($cpu) {
        $sum = ($cpu.CounterSamples | Measure-Object CookedValue -Sum).Sum
        Add-Line "  Combined chrome-named CPU over 4 s: $([math]::Round($sum / [Environment]::ProcessorCount, 1))% of the machine (includes any other Chromium browser)"
      }
    }
  }
}
Add-Section 'Top memory users on the machine (not only Bhahma)'
Try-Do 'top' {
  Get-Process | Group-Object ProcessName |
    ForEach-Object { [pscustomobject]@{ Name = $_.Name; N = $_.Count; MB = [int](($_.Group | Measure-Object WorkingSet64 -Sum).Sum / 1MB) } } |
    Sort-Object MB -Descending | Select-Object -First 12 |
    ForEach-Object { Add-Line ("  {0,-28} {1,3} proc  {2,6} MB" -f $_.Name, $_.N, $_.MB) }
}

# ---- settings (whitelist) -----------------------------------------------------
Add-Section 'Bhahma settings (whitelist only)'
function Get-Path($obj, [string]$path) {
  $cur = $obj
  foreach ($part in $path.Split('.')) {
    if ($null -eq $cur) { return $null }
    $cur = $cur.$part
  }
  $cur
}
if ($UserDataDir) {
  $prefFiles = @(
    @{ name = 'Local State'; path = (Join-Path $UserDataDir 'Local State') },
    @{ name = 'Default\Preferences'; path = (Join-Path $UserDataDir 'Default\Preferences') }
  )
  $keys = @(
    'bhahma.lean', 'bhahma.nav', 'bhahma.aws.enabled', 'bhahma.guardrails',
    'search.suggest_enabled', 'net.network_prediction_options',
    'hardware_acceleration_mode', 'background_mode', 'performance_tuning',
    'browser.enabled_labs_experiments'
  )
  foreach ($pf in $prefFiles) {
    if (-not (Test-Path $pf.path)) { Add-Line "  $($pf.name): not found"; continue }
    Try-Do $pf.name {
      $j = Get-Content $pf.path -Raw | ConvertFrom-Json
      Add-Line "  [$($pf.name)]"
      foreach ($k in $keys) {
        $v = Get-Path $j $k
        if ($null -ne $v) {
          $text = ($v | ConvertTo-Json -Compress -Depth 4)
          Add-Line "    $k = $text"
        }
      }
    }
  }
  Try-Do 'launch flags' {
    $ls = Get-Content (Join-Path $UserDataDir 'Local State') -Raw | ConvertFrom-Json
    if ($ls.browser.enabled_labs_experiments) { Add-Line "  chrome://flags enabled: $($ls.browser.enabled_labs_experiments -join ', ')" }
  }
} else {
  Add-Line '  User data folder not found.'
}

# ---- crashes -----------------------------------------------------------------
Add-Section 'Crash dumps (names and sizes only)'
if ($UserDataDir) {
  Try-Do 'dumps' {
    $dumps = Get-ChildItem $UserDataDir -Recurse -Include *.dmp -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending
    if (-not $dumps) { Add-Line '  none' }
    $dumps | Select-Object -First 15 | ForEach-Object {
      Add-Line "  $($_.LastWriteTime.ToString('s'))  $([int]($_.Length / 1KB)) KB  $(Redact $_.FullName)"
    }
  }
}
Add-Section 'Application crash and hang events for chrome.exe, last 14 days'
Try-Do 'events' {
  $since = (Get-Date).AddDays(-14)
  $ev = Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000, 1002; StartTime = $since } -ErrorAction SilentlyContinue |
    Where-Object { $_.Message -match 'chrome\.exe' }
  if (-not $ev) { Add-Line '  none' }
  $ev | Select-Object -First 15 | ForEach-Object {
    $first = ($_.Message -split "`r?`n" | Select-Object -First 1)
    Add-Line "  $($_.TimeCreated.ToString('s'))  id $($_.Id)  $(Redact $first)"
    $mod = ($_.Message -split "`r?`n" | Where-Object { $_ -match 'Faulting module name|Exception code' }) -join ' | '
    if ($mod) { Add-Line "    $mod" }
  }
}

# ---- startup test -------------------------------------------------------------
Add-Section 'Startup test (fresh temporary profile, local page, no network)'
$csv = New-Object System.Collections.Generic.List[string]
$csv.Add('label,run,window_ms,ready_ms')
function Get-InstanceProcs([string]$exe, [string]$profile) {
  Get-CimInstance Win32_Process -Filter "Name='chrome.exe'" |
    Where-Object { $_.ExecutablePath -eq $exe -and $_.CommandLine -like "*$profile*" }
}
function Measure-Startup([string]$exe, [string]$label, [string[]]$extra, [int]$runs) {
  $pageDir = Join-Path $env:TEMP "bhahma-diag-page-$stamp"
  New-Item -ItemType Directory -Force $pageDir | Out-Null
  $page = Join-Path $pageDir 'ready.html'
  [IO.File]::WriteAllText($page, '<!DOCTYPE html><html><head><meta charset="utf-8"><title>diag-ready</title></head><body>ready</body></html>')
  $url = 'file:///' + ($page -replace '\\', '/')
  $readyList = New-Object System.Collections.Generic.List[double]
  for ($i = 1; $i -le $runs; $i++) {
    $prof = Join-Path $env:TEMP "bhahma-diag-prof-$stamp-$label-$i"
    $args = @("--user-data-dir=`"$prof`"", '--no-first-run', '--no-default-browser-check') + $extra + @($url)
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $main = Start-Process -FilePath $exe -ArgumentList $args -PassThru
    $window = -1; $ready = -1
    while ($sw.Elapsed.TotalSeconds -lt 60) {
      $main.Refresh()
      if ($main.HasExited) { break }
      $title = $main.MainWindowTitle
      if ($window -lt 0 -and $main.MainWindowHandle -ne [IntPtr]::Zero) { $window = $sw.ElapsedMilliseconds }
      if ($title -like 'diag-ready*') { $ready = $sw.ElapsedMilliseconds; break }
      Start-Sleep -Milliseconds 25
    }
    if (-not $main.HasExited) { $null = $main.CloseMainWindow() }
    $deadline = (Get-Date).AddSeconds(15)
    while ((Get-Date) -lt $deadline -and @(Get-InstanceProcs $exe $prof).Count -gt 0) { Start-Sleep -Milliseconds 300 }
    foreach ($p in @(Get-InstanceProcs $exe $prof)) { try { Stop-Process -Id $p.ProcessId -Force -ErrorAction Stop } catch {} }
    Start-Sleep -Milliseconds 500
    Remove-Item $prof -Recurse -Force -ErrorAction SilentlyContinue
    Add-Line ("  {0} run {1}: window {2} ms, ready {3} ms" -f $label, $i, $window, $ready)
    $csv.Add("$label,$i,$window,$ready")
    if ($ready -ge 0) { $readyList.Add($ready) }
  }
  Remove-Item $pageDir -Recurse -Force -ErrorAction SilentlyContinue
  if ($readyList.Count -gt 0) {
    $sorted = $readyList | Sort-Object
    $med = $sorted[[int][math]::Floor(($sorted.Count - 1) / 2)]
    Add-Line ("  {0}: median ready {1} ms over {2} run(s); first run {3} ms" -f $label, $med, $readyList.Count, $readyList[0])
  } else {
    Add-Line "  $label`: no run reached a loaded page"
  }
}
if ($StartupRuns -gt 0 -and $ExePath -and (Test-Path $ExePath)) {
  Add-Line '  Starts its own temporary windows; please do not touch the mouse or keyboard for about a minute.'
  Try-Do 'startup bhahma' { Measure-Startup $ExePath 'bhahma' @() $StartupRuns }
  Try-Do 'startup stock' { Measure-Startup $ExePath 'stock' @('--bhahma-upstream-defaults') $StartupRuns }
  Add-Line '  Reading: if the first run is many seconds and later runs are under 1 s, the cause is first-run scanning by antivirus or a cold disk, not Bhahma code.'
} else {
  Add-Line '  skipped'
}

# ---- page load on real sites ----------------------------------------------------
Add-Section 'Page load on real sites (cold cache, Bhahma vs stock defaults, plus raw network baseline)'
$Urls = @($Urls | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
if ($Urls.Count -eq 0) {
  $Urls = @(
    'https://en.wikipedia.org/wiki/Web_browser',
    'https://developer.mozilla.org/en-US/docs/Web/JavaScript',
    'https://www.bbc.com/news',
    'https://www.reddit.com/',
    'https://github.com/',
    'https://stackoverflow.com/questions',
    'https://www.amazon.com/',
    'https://news.ycombinator.com/',
    'https://www.nytimes.com/',
    'https://www.cnn.com/'
  )
}
$plRows = New-Object System.Collections.Generic.List[object]
if ($PageLoadRounds -gt 0 -and $ExePath -and (Test-Path $ExePath)) {
  Add-Line '  Opens its own temporary windows and loads real public sites; please leave them alone. Needs the network.'
  $prevEap = $ErrorActionPreference
  $ErrorActionPreference = 'Stop'
  try {
    Add-Type -AssemblyName System.Net.Http
    $Rounds = $PageLoadRounds
# ---- raw network baseline (no browser) ------------------------------------------
$baseline = @{}
$client = New-Object System.Net.Http.HttpClient
$client.Timeout = [TimeSpan]::FromSeconds(20)
foreach ($u in $Urls) {
  $h = ([Uri]$u).Host
  if ($baseline.ContainsKey($u)) { continue }
  $dns = -1; $ttfb = -1
  try {
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $null = [Net.Dns]::GetHostAddresses($h)
    $dns = $sw.ElapsedMilliseconds
  } catch {}
  try {
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $req = New-Object System.Net.Http.HttpRequestMessage ([Net.Http.HttpMethod]::Get), $u
    $resp = $client.SendAsync($req, [Net.Http.HttpCompletionOption]::ResponseHeadersRead).GetAwaiter().GetResult()
    $ttfb = $sw.ElapsedMilliseconds
    $resp.Dispose()
  } catch {}
  $baseline[$u] = @{ dns = $dns; ttfb = $ttfb }
}
$client.Dispose()

# ---- minimal Chrome DevTools Protocol client over a WebSocket ---------------------
class Cdp {
  [System.Net.WebSockets.ClientWebSocket]$Ws
  [int]$NextId = 0
  $Pending = $null
  [byte[]]$Buf = (New-Object byte[] 262144)
  [System.Text.StringBuilder]$Partial = (New-Object System.Text.StringBuilder)
  [System.Collections.ArrayList]$Events = (New-Object System.Collections.ArrayList)
  [void] Connect([string]$url) {
    $this.Ws = New-Object System.Net.WebSockets.ClientWebSocket
    $this.Ws.ConnectAsync([Uri]$url, [Threading.CancellationToken]::None).GetAwaiter().GetResult()
  }
  # Returns one decoded JSON message, or $null if none arrived within $ms.
  [object] Recv([int]$ms) {
    if ($null -eq $this.Pending) {
      $seg = New-Object 'System.ArraySegment[byte]' (,$this.Buf)
      $this.Pending = $this.Ws.ReceiveAsync($seg, [Threading.CancellationToken]::None)
    }
    if (-not $this.Pending.Wait($ms)) { return $null }
    $r = $this.Pending.Result
    $this.Pending = $null
    [void]$this.Partial.Append([Text.Encoding]::UTF8.GetString($this.Buf, 0, $r.Count))
    if (-not $r.EndOfMessage) { return $this.Recv($ms) }
    $text = $this.Partial.ToString()
    [void]$this.Partial.Clear()
    return ($text | ConvertFrom-Json)
  }
  [object] Call([string]$method, [hashtable]$params, [int]$timeoutMs) {
    $this.NextId++
    $id = $this.NextId
    $msg = @{ id = $id; method = $method }
    if ($params) { $msg.params = $params }
    $bytes = [Text.Encoding]::UTF8.GetBytes(($msg | ConvertTo-Json -Compress -Depth 8))
    $seg = New-Object 'System.ArraySegment[byte]' (,$bytes)
    $this.Ws.SendAsync($seg, [System.Net.WebSockets.WebSocketMessageType]::Text, $true, [Threading.CancellationToken]::None).GetAwaiter().GetResult()
    $deadline = [DateTime]::UtcNow.AddMilliseconds($timeoutMs)
    while ([DateTime]::UtcNow -lt $deadline) {
      $m = $this.Recv(200)
      if ($null -eq $m) { continue }
      if ($m.PSObject.Properties.Name -contains 'id' -and $m.id -eq $id) { return $m }
      if ($m.PSObject.Properties.Name -contains 'method') { [void]$this.Events.Add($m) }
    }
    return $null
  }
  # Waits for an event named $method; returns $true if seen.
  [bool] WaitEvent([string]$method, [int]$timeoutMs) {
    $deadline = [DateTime]::UtcNow.AddMilliseconds($timeoutMs)
    while ([DateTime]::UtcNow -lt $deadline) {
      foreach ($e in @($this.Events)) { if ($e.method -eq $method) { return $true } ; if ($e.method -eq 'Inspector.targetCrashed') { return $false } }
      $m = $this.Recv(200)
      if ($null -ne $m -and $m.PSObject.Properties.Name -contains 'method') { [void]$this.Events.Add($m) }
    }
    return $false
  }
  [void] Close() { try { $this.Ws.Dispose() } catch {} }
}
$timingJs = @'
(function(){
  var n = performance.getEntriesByType('navigation')[0] || {};
  var f = performance.getEntriesByName('first-contentful-paint')[0];
  return JSON.stringify({
    ttfb: Math.round(n.responseStart || -1),
    dcl: Math.round(n.domContentLoadedEventEnd || -1),
    load: Math.round(n.loadEventEnd || -1),
    fcp: f ? Math.round(f.startTime) : -1,
    kb: Math.round((n.transferSize || 0) / 1024),
    url: location.href.substring(0, 60)
  });
})()
'@

$rows = New-Object System.Collections.Generic.List[object]
$plRows = $rows

function Measure-Browser([string]$label, [string[]]$extra, [int]$round, [int]$port) {
  $prof = Join-Path $env:TEMP "bhahma-pl-$stamp-$label-$round"
  $args = @("--user-data-dir=`"$prof`"", '--no-first-run', '--no-default-browser-check',
            "--remote-debugging-port=$port", '--remote-allow-origins=*') + $extra + @('about:blank')
  $main = Start-Process -FilePath $ExePath -ArgumentList $args -PassThru
  try {
    $up = $false
    for ($i = 0; $i -lt 150; $i++) {
      try { $null = Invoke-RestMethod "http://127.0.0.1:$port/json/version" -TimeoutSec 2; $up = $true; break } catch { Start-Sleep -Milliseconds 200 }
    }
    if (-not $up) { Write-Host "  [$label r$round] debugging port never opened"; return }
    Start-Sleep -Seconds 2
    foreach ($u in $Urls) {
      $tab = Invoke-RestMethod -Method Put -Uri "http://127.0.0.1:$port/json/new?about:blank" -TimeoutSec 10
      $c = New-Object Cdp
      $row = [ordered]@{ label = $label; round = $round; url = $u; ttfb_ms = -1; dcl_ms = -1; load_ms = -1; fcp_ms = -1; wall_ms = -1; kb = 0; status = 'ok' }
      try {
        $c.Connect($tab.webSocketDebuggerUrl)
        $null = $c.Call('Page.enable', $null, 5000)
        $null = $c.Call('Network.enable', $null, 5000)
        $null = $c.Call('Network.clearBrowserCache', $null, 15000)
        $c.Events.Clear()
        $sw = [Diagnostics.Stopwatch]::StartNew()
        $nav = $c.Call('Page.navigate', @{ url = $u }, 15000)
        if ($null -ne $nav -and $nav.result.errorText) {
          $row.status = $nav.result.errorText
        } else {
          $ok = $c.WaitEvent('Page.loadEventFired', $TimeoutSec * 1000)
          $row.wall_ms = $sw.ElapsedMilliseconds
          if (-not $ok) { $row.status = 'timeout-or-crash' }
          Start-Sleep -Milliseconds 700
          $ev = $c.Call('Runtime.evaluate', @{ expression = $timingJs; returnByValue = $true }, 8000)
          if ($ev -and $ev.result.result.value) {
            $t = $ev.result.result.value | ConvertFrom-Json
            $row.ttfb_ms = $t.ttfb; $row.dcl_ms = $t.dcl; $row.load_ms = $t.load; $row.fcp_ms = $t.fcp; $row.kb = $t.kb
          }
        }
      } catch {
        $row.status = 'error: ' + $_.Exception.Message
      } finally {
        $c.Close()
        try { $null = Invoke-RestMethod "http://127.0.0.1:$port/json/close/$($tab.id)" -TimeoutSec 5 } catch {}
      }
      $rows.Add([pscustomobject]$row)
      Write-Host ("  [{0} r{1}] {2,-52} load {3,6} ms  fcp {4,6} ms  {5}" -f $label, $round, $u.Substring(0, [Math]::Min(52, $u.Length)), $row.load_ms, $row.fcp_ms, $row.status)
      Start-Sleep -Milliseconds 500
    }
  } finally {
    if (-not $main.HasExited) { $null = $main.CloseMainWindow() }
    $deadline = (Get-Date).AddSeconds(15)
    while ((Get-Date) -lt $deadline -and @(Get-InstanceProcs $ExePath $prof).Count -gt 0) { Start-Sleep -Milliseconds 300 }
    foreach ($p in @(Get-InstanceProcs $ExePath $prof)) { try { Stop-Process -Id $p.ProcessId -Force -ErrorAction Stop } catch {} }
    Start-Sleep -Milliseconds 800
    Remove-Item $prof -Recurse -Force -ErrorAction SilentlyContinue
  }
}

    Write-Host "Page load: $($Urls.Count) sites, $Rounds round(s)."
    for ($r = 1; $r -le $Rounds; $r++) {
      # Alternate which side goes first so neither always gets the warm-up penalty.
      $order = if ($r % 2 -eq 1) { @('bhahma', 'stock') } else { @('stock', 'bhahma') }
      foreach ($label in $order) {
        $extra = @(); if ($label -eq 'stock') { $extra = @('--bhahma-upstream-defaults') }
        $port = if ($label -eq 'bhahma') { 9340 } else { 9341 }
        Measure-Browser $label $extra $r $port
      }
    }
    function Med($vals) {
      $v = @($vals | Where-Object { $_ -ge 0 } | Sort-Object)
      if ($v.Count -eq 0) { return -1 }
      $v[[int][math]::Floor(($v.Count - 1) / 2)]
    }
    Add-Line "  Median over $Rounds round(s), times in ms. B = Bhahma defaults, S = stock defaults on the same binary."
    Add-Line "  dns and net: DNS lookup and a plain HTTPS request from PowerShell with no browser (the network baseline)."
    Add-Line ('  {0,-44} {1,7} {2,6} {3,7} | {4,7} {5,6} {6,7} | {7,5} {8,6}' -f 'site', 'B load', 'B fcp', 'B ttfb', 'S load', 'S fcp', 'S ttfb', 'dns', 'net')
    $bl = @(); $sl = @()
    foreach ($u in $Urls) {
      $b = $plRows | Where-Object { $_.url -eq $u -and $_.label -eq 'bhahma' }
      $s = $plRows | Where-Object { $_.url -eq $u -and $_.label -eq 'stock' }
      $bLoad = Med ($b.load_ms); $sLoad = Med ($s.load_ms)
      if ($bLoad -ge 0) { $bl += $bLoad }; if ($sLoad -ge 0) { $sl += $sLoad }
      Add-Line ('  {0,-44} {1,7} {2,6} {3,7} | {4,7} {5,6} {6,7} | {7,5} {8,6}' -f $u.Substring(0, [Math]::Min(44, $u.Length)),
        $bLoad, (Med $b.fcp_ms), (Med $b.ttfb_ms), $sLoad, (Med $s.fcp_ms), (Med $s.ttfb_ms), $baseline[$u].dns, $baseline[$u].ttfb)
    }
    if ($bl.Count -gt 0 -and $sl.Count -gt 0) { Add-Line "  Median of per-site load medians: Bhahma $(Med $bl) ms, stock $(Med $sl) ms." }
    $fails = @($plRows | Where-Object { $_.status -ne 'ok' })
    Add-Line "  Loads that failed or timed out: $($fails.Count) of $($plRows.Count)."
    foreach ($f in $fails) { Add-Line "    $($f.label) r$($f.round) $($f.url): $($f.status)" }
    Add-Line '  Reading: if Bhahma and stock are close but both slow, the network, antivirus or the machine is the cause. If ttfb is large while net is small, something delayed the browser request before it left (proxy lookup, DNS, security software).'
  } catch {
    Add-Line "  (page load test failed: $($_.Exception.Message))"
  } finally {
    $ErrorActionPreference = $prevEap
  }
} else {
  Add-Line '  skipped'
}
$plCsv = $plRows | ConvertTo-Csv -NoTypeInformation

# ---- write the zip --------------------------------------------------------------
[IO.File]::WriteAllText((Join-Path $work 'report.txt'), ($report -join "`r`n"))
[IO.File]::WriteAllText((Join-Path $work 'startup.csv'), ($csv -join "`r`n"))
[IO.File]::WriteAllText((Join-Path $work 'pageload.csv'), ($plCsv -join "`r`n"))
$zip = Join-Path $OutDir "bhahma-diagnostics-$env:COMPUTERNAME-$stamp.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory($work, $zip)
Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue
Write-Host ''
Write-Host ($report -join "`r`n")
Write-Host ''
Write-Host "Report zip: $zip"
Write-Host 'Open it and read report.txt before sending it.'

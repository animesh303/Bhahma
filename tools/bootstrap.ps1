<#
.SYNOPSIS
  Check and install build prerequisites (BUILD-R1). Idempotent: safe to run repeatedly.
.DESCRIPTION
  Installs (user scope, no admin): Git, Python 3, depot_tools.
  Checks (reports exact fix, never changes): Visual Studio C++ toolchain + Windows SDK,
  pagefile size, Defender exclusion, free disk space.
  Exit 0 = all prerequisites present (warnings allowed); 1 = something required is missing.
#>
[CmdletBinding()]
param([switch]$NoInstall)
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$DepotTools = Join-Path $Root 'depot_tools'
$ChromiumDir = Join-Path $Root 'chromium'
$missing = 0; $warnings = 0; $changed = 0

function Write-Ok($m)   { Write-Output "[ ok ] $m" }
function Write-Warn($m) { Write-Output "[warn] $m"; $script:warnings++ }
function Write-Miss($m) { Write-Output "[MISS] $m"; $script:missing++ }
function Update-SessionPath {
  $env:Path = [Environment]::GetEnvironmentVariable('Path', 'Machine') + ';' + [Environment]::GetEnvironmentVariable('Path', 'User')
}
function Install-WingetPackage($id) {
  if ($NoInstall) { return $false }
  winget install --id $id -e --source winget --scope user --silent --accept-package-agreements --accept-source-agreements --disable-interactivity | Out-Null
  Update-SessionPath
  $script:changed++
  return ($LASTEXITCODE -eq 0)
}

Update-SessionPath

# --- Git ---------------------------------------------------------------------
if (Get-Command git -ErrorAction SilentlyContinue) { Write-Ok "git: $(git --version)" }
elseif (Install-WingetPackage 'Git.Git') { Write-Ok 'git installed' }
else { Write-Miss 'git. Fix: winget install --id Git.Git -e --source winget --scope user' }

# --- Python ------------------------------------------------------------------
$py = Get-Command python -ErrorAction SilentlyContinue | Where-Object { $_.Source -notlike '*WindowsApps*' } | Select-Object -First 1
if ($py) { Write-Ok "python: $(& $py.Source --version)" }
elseif (Install-WingetPackage 'Python.Python.3.12') { Write-Ok 'python installed' }
else { Write-Miss 'python 3. Fix: winget install --id Python.Python.3.12 -e --source winget --scope user' }

# --- Git settings recommended by Chromium -----------------------------------
if (Get-Command git -ErrorAction SilentlyContinue) {
  $want = @{ 'core.autocrlf' = 'false'; 'core.filemode' = 'false'; 'core.longpaths' = 'true'; 'branch.autosetuprebase' = 'always'; 'core.preloadindex' = 'true'; 'core.fscache' = 'true' }
  foreach ($k in $want.Keys) {
    $cur = git config --global --get $k
    if ($cur -ne $want[$k]) {
      if ($NoInstall) { Write-Warn "git config --global $k should be $($want[$k])" }
      else { git config --global $k $want[$k]; $changed++ }
    }
  }
  Write-Ok 'git global settings (autocrlf=false, longpaths=true, ...)'
}

# --- depot_tools -------------------------------------------------------------
if (Test-Path (Join-Path $DepotTools 'gclient.py')) { Write-Ok "depot_tools: $DepotTools" }
elseif (-not $NoInstall -and (Get-Command git -ErrorAction SilentlyContinue)) {
  git clone --depth 1 https://chromium.googlesource.com/chromium/tools/depot_tools.git $DepotTools
  if ($LASTEXITCODE -eq 0) { Write-Ok 'depot_tools cloned'; $changed++ } else { Write-Miss 'depot_tools clone failed' }
}
else { Write-Miss "depot_tools. Fix: git clone https://chromium.googlesource.com/chromium/tools/depot_tools.git `"$DepotTools`"" }

# --- Visual Studio C++ toolchain + SDK ---------------------------------------
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vsPath = $null
if (Test-Path $vswhere) {
  $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
if ($vsPath) { Write-Ok "Visual Studio C++ tools: $vsPath" }
else {
  Write-Miss 'Visual Studio with C++ desktop tools (needs admin, about 20 GB). Check docs/windows_build_instructions.md in the pinned Chromium tag for the required VS version. Fix (VS 2022 Community):'
  Write-Output '       winget install --id Microsoft.VisualStudio.2022.Community -e --source winget --override "--passive --wait --add Microsoft.VisualStudio.Workload.NativeDesktop --add Microsoft.VisualStudio.Component.VC.ATLMFC --add Microsoft.VisualStudio.Component.VC.Tools.ARM64 --add Microsoft.VisualStudio.Component.VC.MFC.ARM64 --includeRecommended"'
}

# The Windows SDK version is dictated by the pinned Chromium tag (build/vs_toolchain.py).
$vsToolchain = Join-Path $ChromiumDir 'src\build\vs_toolchain.py'
if (Test-Path $vsToolchain) {
  $sdkMatch = Select-String -Path $vsToolchain -Pattern "^SDK_VERSION\s*=\s*'([0-9.]+)'" | Select-Object -First 1
  if ($sdkMatch) {
    $sdkVer = $sdkMatch.Matches[0].Groups[1].Value
    $sdkInclude = Join-Path ${env:ProgramFiles(x86)} "Windows Kits\10\Include\$sdkVer\um"
    if (Test-Path $sdkInclude) { Write-Ok "Windows SDK $sdkVer (required by the pinned Chromium)" }
    else {
      $sdkId = 'Microsoft.WindowsSDK.' + ($sdkVer -replace '\.0$', '')
      Write-Miss "Windows SDK $sdkVer (required by build/vs_toolchain.py). Fix (admin): winget install --id $sdkId -e --source winget --override `"/features + /quiet /norestart`""
    }
  }
} else { Write-Output '[info] Windows SDK version is checked after tools\sync.ps1 (read from the pinned Chromium).' }

$sdkDbg = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\Debuggers\x64\cdb.exe'
if (Test-Path $sdkDbg) { Write-Ok 'Windows SDK Debugging Tools' }
else { Write-Miss 'Windows SDK Debugging Tools. Fix: Settings > Apps > Windows Software Development Kit > Modify > tick "Debugging Tools for Windows"' }

# --- Smart App Control --------------------------------------------------------
# SAC blocks the unsigned helper binaries depot_tools downloads (vpython3, gn, ninja, clang),
# so Chromium cannot sync or build while it is enforced.
$sac = (Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\CI\Policy' -ErrorAction SilentlyContinue).VerifiedAndReputablePolicyState
if ($sac -eq 1) {
  Write-Miss 'Smart App Control is ON and blocks depot_tools binaries (vpython3.exe etc.). Fix: Windows Security > App & browser control > Smart App Control settings > Off. This is your security decision; see docs/building.md.'
} else { Write-Ok "Smart App Control not enforcing (state $sac)" }

# --- Disk, pagefile, Defender (warnings only) --------------------------------
$drive = Get-PSDrive -Name (Split-Path -Qualifier $Root).TrimEnd(':')
$freeGb = [math]::Round($drive.Free / 1GB)
if ($freeGb -ge 120) { Write-Ok "free space on $($drive.Name): $freeGb GB" } else { Write-Warn "only $freeGb GB free on $($drive.Name): (need about 120 GB)" }

$ramGb = [math]::Round((Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory / 1GB)
$pf = Get-CimInstance Win32_PageFileUsage -ErrorAction SilentlyContinue
$pfGb = [math]::Round((($pf | Measure-Object AllocatedBaseSize -Sum).Sum) / 1024)
if ($ramGb -ge 32 -or $pfGb -ge 32) { Write-Ok "RAM $ramGb GB, pagefile $pfGb GB" }
else { Write-Warn "RAM $ramGb GB, pagefile $pfGb GB: set a pagefile of at least 32 GB (System Properties > Advanced > Performance > Virtual memory). See constraint C1." }

# A third-party antivirus with real-time scanning makes Defender exclusions irrelevant.
$otherAv = Get-CimInstance -Namespace root/SecurityCenter2 -ClassName AntiVirusProduct -ErrorAction SilentlyContinue |
  Where-Object { $_.displayName -notmatch 'Defender' -and ('{0:X6}' -f $_.productState).Substring(2, 2) -eq '10' }
foreach ($av in $otherAv) {
  Write-Warn "$($av.displayName) does real-time scanning: exclude $ChromiumDir and $DepotTools in its settings (Defender exclusions do not apply). Without it builds are much slower and git can fail with 'Permission denied'."
}
try {
  $excl = (Get-MpPreference -ErrorAction Stop).ExclusionPath
  if ($excl -and ($excl | Where-Object { $ChromiumDir -like "$_*" })) { Write-Ok "Defender exclusion covers $ChromiumDir" }
  else { Write-Warn "No Defender exclusion for $ChromiumDir (builds 2-3x slower). Fix (admin PowerShell): Add-MpPreference -ExclusionPath `"$ChromiumDir`"" }
} catch { Write-Warn 'Could not read Defender exclusions (needs admin to verify).' }

Write-Output ''
if ($missing) { Write-Output "RESULT: $missing required item(s) missing, $warnings warning(s)."; exit 1 }
if ($changed) { Write-Output "RESULT: prerequisites installed/updated ($changed change(s)), $warnings warning(s). Re-run to confirm." }
else { Write-Output "RESULT: all prerequisites present, $warnings warning(s)." }
exit 0

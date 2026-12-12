<#
.SYNOPSIS
  Packages a built Bhahma (specs/09-packaging-release).

.DESCRIPTION
  -Portable (PKG-T3, PKG-R2): out\package\Bhahma-<version>-portable.zip with
    App\        the browser files
    bhahma.cmd  starts App\chrome.exe with --user-data-dir=%~dp0UserData and
                TEMP/TMP under UserData, so nothing is written to %LOCALAPPDATA%
  -Verify: unzips the portable zip to out\package\verify, starts it for
    -Seconds, stops only the processes it started, and lists every file
    written under %LOCALAPPDATA% while it ran that looks like the browser's.
    Exit code 1 if there is any.
  -Installer (PKG-T2, PKG-R1): builds mini_installer and copies it to
    out\package\release\BhahmaSetup-<version>.exe. Release config only: the
    build takes hours, so it is never started implicitly.
  Release config packages go to out\package\release, dev ones to out\package
  (the dev copy is for local testing and is never published). With release
  config, SHA256SUMS.txt and update.json are written next to the packages
  (PKG-R7, PKG-R8).

.EXAMPLE
  powershell -File tools\package.ps1 -Config dev -Portable -Verify
#>
param(
  [ValidateSet('dev', 'release')] [string]$Config = 'release',
  [switch]$Portable,
  [switch]$Verify,
  [switch]$Installer,
  [int]$Seconds = 30
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$src = Join-Path $root 'chromium\src'
$outDir = Join-Path $src "out\$Config"
$packageDir = Join-Path $root 'out\package'
if ($Config -eq 'release') { $packageDir = Join-Path $packageDir 'release' }
$releasesUrl = 'https://github.com/animesh303/Bhahma/releases'

function Get-BhahmaVersion {
  $values = @{}
  foreach ($file in @((Join-Path $src 'chrome\VERSION'), (Join-Path $root 'src\bhahma\VERSION'))) {
    foreach ($line in Get-Content $file) {
      if ($line -match '^\s*(\w+)\s*=\s*(\d+)\s*$') { $values[$Matches[1]] = $Matches[2] }
    }
  }
  return '{0}.{1}.{2}.{3}' -f $values['MAJOR'], $values['MINOR'], $values['BHAHMA_BUILD'], $values['BHAHMA_PATCH']
}

function Test-ComponentBuild {
  $argsFile = Join-Path $outDir 'args.gn'
  return (Test-Path $argsFile) -and ((Get-Content $argsFile -Raw) -match 'is_component_build\s*=\s*true')
}

# The files mini_installer ships (chrome.release), flattened into one folder:
# chrome.exe finds chrome.dll and the resources next to itself.
function Get-ReleaseFiles {
  $list = Join-Path $src 'chrome\installer\mini_installer\chrome.release'
  $section = ''
  $wanted = @('GENERAL', 'HIDPI', 'FFMPEG')
  $files = @()
  foreach ($line in Get-Content $list) {
    $line = $line.Trim()
    if ($line -eq '' -or $line.StartsWith('#')) { continue }
    if ($line -match '^\[(\w+)\]$') { $section = $Matches[1]; continue }
    if ($wanted -notcontains $section) { continue }
    if ($line -match '^([^:]+):\s*(.*)$') { $files += $Matches[1].Trim() }
  }
  return $files
}

function Copy-BrowserFiles([string]$dest) {
  New-Item -ItemType Directory -Force $dest | Out-Null
  $count = 0
  $patterns = @(Get-ReleaseFiles)
  if (Test-ComponentBuild) { $patterns += '*.dll' }  # dev: every component DLL
  foreach ($pattern in $patterns) {
    $found = @(Get-ChildItem -Path (Join-Path $outDir $pattern) -File -ErrorAction SilentlyContinue)
    foreach ($file in $found) {
      $relative = $file.FullName.Substring($outDir.Length + 1)
      $target = Join-Path $dest $relative
      New-Item -ItemType Directory -Force (Split-Path -Parent $target) | Out-Null
      Copy-Item -LiteralPath $file.FullName -Destination $target -Force
      $count++
    }
  }
  if (-not (Test-Path (Join-Path $dest 'chrome.exe'))) { throw "chrome.exe not found in $outDir" }
  return $count
}

$launcher = @'
@echo off
rem Bhahma portable (PKG-R2): profile, cache and temp files stay next to this
rem file, nothing goes to %LOCALAPPDATA%.
setlocal
set "BHAHMA_HOME=%~dp0"
set "BHAHMA_DATA=%BHAHMA_HOME%UserData"
if not exist "%BHAHMA_DATA%\Temp" mkdir "%BHAHMA_DATA%\Temp"
set "TEMP=%BHAHMA_DATA%\Temp"
set "TMP=%BHAHMA_DATA%\Temp"
rem The sandbox needs ALL APPLICATION PACKAGES and ALL RESTRICTED APPLICATION
rem PACKAGES to read App\; folders unzipped outside the system drive often
rem lack that. Granted once, on the user's own folder (no admin needed).
if not exist "%BHAHMA_HOME%App\.sandbox-acl" (
  icacls "%BHAHMA_HOME%App" /grant "*S-1-15-2-1:(OI)(CI)(RX)" "*S-1-15-2-2:(OI)(CI)(RX)" /T /Q >nul && type nul > "%BHAHMA_HOME%App\.sandbox-acl"
)
start "" "%BHAHMA_HOME%App\chrome.exe" --user-data-dir="%BHAHMA_DATA%" %*
'@

$readme = @'
Bhahma {0} (portable)

Run bhahma.cmd. Your profile is kept in the UserData folder next to it;
delete the whole folder to remove Bhahma. Do not start App\chrome.exe
directly: without bhahma.cmd it uses the normal profile location.
'@

$version = Get-BhahmaVersion
$zip = Join-Path $packageDir "Bhahma-$version-portable.zip"

New-Item -ItemType Directory -Force $packageDir | Out-Null

if ($Portable) {
  $stage = Join-Path $packageDir "Bhahma-$version-portable"
  # Replace the browser files only: a UserData folder from testing the staged
  # copy is kept, and never goes into the zip.
  $stageApp = Join-Path $stage 'App'
  $inUse = @(Get-CimInstance Win32_Process -Filter "Name = 'chrome.exe'" |
      Where-Object { $_.ExecutablePath -and $_.ExecutablePath.StartsWith($stageApp, [StringComparison]::OrdinalIgnoreCase) })
  if ($inUse.Count -gt 0) {
    throw "The staged copy is running ($($inUse.Count) processes from $stageApp). Close it and run again."
  }
  if (Test-Path $stageApp) { Remove-Item -Recurse -Force $stageApp }
  $count = Copy-BrowserFiles (Join-Path $stage 'App')
  Set-Content -Path (Join-Path $stage 'bhahma.cmd') -Value $launcher -Encoding ascii
  Set-Content -Path (Join-Path $stage 'README.txt') -Value ($readme -f $version) -Encoding ascii
  if (Test-Path $zip) { Remove-Item -Force $zip }
  $parts = @('App', 'bhahma.cmd', 'README.txt') | ForEach-Object { Join-Path $stage $_ }
  Compress-Archive -Path $parts -DestinationPath $zip -CompressionLevel Optimal
  $size = [math]::Round((Get-Item $zip).Length / 1MB)
  Write-Host "Portable: $zip ($count files, $size MB)"
}

if ($Verify) {
  if (-not (Test-Path $zip)) { throw "No $zip; run with -Portable first." }
  $verifyDir = Join-Path $packageDir 'verify'
  if (Test-Path $verifyDir) { Remove-Item -Recurse -Force $verifyDir }
  Expand-Archive -Path $zip -DestinationPath $verifyDir
  $appExe = Join-Path $verifyDir 'App\chrome.exe'
  $localAppData = $env:LOCALAPPDATA
  $start = Get-Date
  Start-Sleep -Seconds 1
  & cmd.exe /c (Join-Path $verifyDir 'bhahma.cmd') --no-first-run --no-default-browser-check about:blank
  Start-Sleep -Seconds $Seconds
  # Only the processes started from the unzipped copy.
  $mine = @(Get-CimInstance Win32_Process -Filter "Name = 'chrome.exe'" |
      Where-Object { $_.ExecutablePath -eq $appExe })
  # A browser that already exited (a crash) would pass the check below.
  $exitedEarly = $mine.Count -eq 0
  foreach ($p in $mine) { Stop-Process -Id $p.ProcessId -Force -ErrorAction SilentlyContinue }
  Start-Sleep -Seconds 2
  # Anything the browser could have written: Chromium/Bhahma folders, crash
  # reports, or files under Temp (which bhahma.cmd redirects).
  $suspect = 'Bhahma|Chromium|Crashpad|CrashReports|\\Temp\\(scoped_dir|chrome_|Bhahma)'
  $written = @(Get-ChildItem -Path $localAppData -Recurse -Force -File -ErrorAction SilentlyContinue |
      Where-Object { $_.LastWriteTime -ge $start -and $_.FullName -match $suspect })
  $userData = Join-Path $verifyDir 'UserData'
  Write-Host ("Stopped {0} processes. UserData has {1} files." -f $mine.Count,
      @(Get-ChildItem -Recurse -File $userData -ErrorAction SilentlyContinue).Count)
  if ($written.Count -gt 0) {
    Write-Host "Written under ${localAppData}:"
    $written | ForEach-Object { Write-Host "  $($_.FullName)" }
    exit 1
  }
  if ($exitedEarly) {
    Write-Host "The browser was not running after $Seconds s: it exited or crashed."
    exit 1
  }
  Write-Host "Nothing written under $localAppData."
}

if ($Installer) {
  if ($Config -ne 'release') { throw 'The installer is built from the release config only.' }
  if (-not (Test-Path (Join-Path $outDir 'args.gn'))) {
    throw "No $outDir. A release build takes hours; start it deliberately with tools\build.ps1 -Config release."
  }
  & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'build.ps1') -Config release -Target mini_installer
  if ($LASTEXITCODE -ne 0) { throw 'mini_installer build failed' }
  $setup = Join-Path $packageDir "BhahmaSetup-$version.exe"
  Copy-Item (Join-Path $outDir 'mini_installer.exe') $setup -Force
  Write-Host "Installer: $setup"
}

# PKG-R8: checksums of the release assets, in the format sha256sum -c reads.
# PKG-R7: update.json, the manifest the update check reads (ParseManifest in
# src/bhahma/browser/update/update_notifier.cc).
if ($Config -eq 'release' -and ($Portable -or $Installer)) {
  $assets = @("BhahmaSetup-$version.exe", "Bhahma-$version-portable.zip") |
      Where-Object { Test-Path (Join-Path $packageDir $_) }
  $sums = foreach ($name in $assets) {
    $hash = (Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $packageDir $name)).Hash.ToLowerInvariant()
    "$hash *$name"
  }
  [IO.File]::WriteAllText((Join-Path $packageDir 'SHA256SUMS.txt'), (($sums -join "`n") + "`n"), [Text.Encoding]::ASCII)
  $manifest = [ordered]@{ version = $version; url = "$releasesUrl/tag/v$version" } | ConvertTo-Json -Compress
  [IO.File]::WriteAllText((Join-Path $packageDir 'update.json'), $manifest + "`n", [Text.Encoding]::ASCII)
  Write-Host "Checksums: $(Join-Path $packageDir 'SHA256SUMS.txt') ($($assets.Count) files)"
  Write-Host "Manifest:  $(Join-Path $packageDir 'update.json') $manifest"
}

if (-not ($Portable -or $Verify -or $Installer)) {
  Write-Host 'Nothing to do: pass -Portable, -Verify or -Installer.'
}

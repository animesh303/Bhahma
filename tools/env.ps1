# Dot-source this from other scripts: sets the build environment for the current process only.
$script:Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$script:DepotTools = Join-Path $Root 'depot_tools'
$script:ChromiumDir = Join-Path $Root 'chromium'
$script:Src = Join-Path $ChromiumDir 'src'
$script:Pin = (Get-Content -Raw (Join-Path $Root 'chromium_version.txt')).Trim()

# Mirror src/bhahma into chromium/src/bhahma (BUILD-R3). robocopy /MIR copies only changed
# files and keeps timestamps, so incremental builds stay incremental. Edit src/bhahma only.
function Invoke-BhahmaMirror {
  $from = Join-Path $Root 'src\bhahma'
  $to = Join-Path $Src 'bhahma'
  $existing = Get-Item $to -Force -ErrorAction SilentlyContinue
  if ($existing -and $existing.LinkType) {
    # Old junction/symlink layout: remove only the link, never the target's contents.
    cmd /c rmdir "$to"
  }
  robocopy $from $to /MIR /NJH /NJS /NP /NFL /NDL /R:2 /W:1 | Out-Null
  if ($LASTEXITCODE -ge 8) { throw "robocopy mirror of $from failed ($LASTEXITCODE)" }
  $global:LASTEXITCODE = 0
}

# PKG-R9: Windows installers compare the version in chrome/VERSION. Bhahma releases on one
# Chromium tag would all carry that tag's version, and the installer "repairs" instead of
# upgrading. So the PATCH field also carries the Bhahma release:
#   PATCH = <chromium patch>*100 + BHAHMA_BUILD*10 + BHAHMA_PATCH   (160.0.1.1 on .19 -> 1911)
# Each Windows version field is 16 bits, hence *100 (Chromium patches stay far below 655) and
# BHAHMA_BUILD and BHAHMA_PATCH 0-9 per Chromium major. ChromiumVersion() divides by 100.
function Get-BhahmaVersionInfo {
  $chromium = (Get-Content (Join-Path $Root 'chromium_version.txt') -TotalCount 1).Trim()
  if ($chromium -notmatch '^(\d+)\.(\d+)\.(\d+)\.(\d+)$') { throw "chromium_version.txt: bad tag '$chromium'" }
  $c = @([int]$Matches[1], [int]$Matches[2], [int]$Matches[3], [int]$Matches[4])
  $b = @{}
  foreach ($line in Get-Content (Join-Path $Root 'src\bhahma\VERSION')) {
    if ($line -match '^\s*(BHAHMA_BUILD|BHAHMA_PATCH)\s*=\s*(\d+)\s*$') { $b[$Matches[1]] = [int]$Matches[2] }
  }
  foreach ($k in 'BHAHMA_BUILD', 'BHAHMA_PATCH') {
    if (-not $b.ContainsKey($k)) { throw "src/bhahma/VERSION: $k missing" }
    if ($b[$k] -gt 9) { throw "src/bhahma/VERSION: $k=$($b[$k]) must be 0-9 within one Chromium major (PKG-R9)" }
  }
  if ($c[3] -gt 654) { throw "Chromium patch $($c[3]) does not fit the PKG-R9 encoding" }
  [pscustomobject]@{
    Chromium     = $chromium
    Bhahma       = '{0}.{1}.{2}.{3}' -f $c[0], $c[1], $b['BHAHMA_BUILD'], $b['BHAHMA_PATCH']
    ChromePatch  = $c[3] * 100 + $b['BHAHMA_BUILD'] * 10 + $b['BHAHMA_PATCH']
    Installer    = '{0}.{1}.{2}.{3}' -f $c[0], $c[1], $c[2], ($c[3] * 100 + $b['BHAHMA_BUILD'] * 10 + $b['BHAHMA_PATCH'])
  }
}

# Writes PATCH into chromium/src/chrome/VERSION (only when it differs, so an unchanged version
# does not trigger a rebuild). The pinned tag's other fields are checked, not changed.
function Set-BhahmaChromeVersion {
  $info = Get-BhahmaVersionInfo
  $file = Join-Path $Src 'chrome\VERSION'
  $text = [IO.File]::ReadAllText($file)
  $parts = $info.Chromium.Split('.')
  foreach ($pair in @(@('MAJOR', $parts[0]), @('MINOR', $parts[1]), @('BUILD', $parts[2]))) {
    if ($text -notmatch "(?m)^$($pair[0])=$($pair[1])\r?$") { throw "chrome/VERSION $($pair[0]) does not match chromium_version.txt ($($info.Chromium)): run tools\sync.ps1" }
  }
  $new = [regex]::Replace($text, '(?m)^PATCH=\d+', "PATCH=$($info.ChromePatch)")
  if ($new -ne $text) { [IO.File]::WriteAllText($file, $new, [Text.Encoding]::ASCII) }
  return $info
}

$env:Path = $DepotTools + ';' + [Environment]::GetEnvironmentVariable('Path', 'Machine') + ';' + [Environment]::GetEnvironmentVariable('Path', 'User')
$env:DEPOT_TOOLS_WIN_TOOLCHAIN = '0'   # use the locally installed Visual Studio
# vpython installs packages with uv, which by default trusts only its bundled root CAs.
# Antivirus HTTPS scanning (e.g. Norton Web Shield) re-signs traffic with a root that is
# only in the Windows store, so uv must use the Windows store like git and Windows do.
$env:UV_NATIVE_TLS = '1'

# Python tools (gsutil for GCS deps, requests/urllib in hooks) also use bundled CA lists.
# Give them a bundle = Windows trusted roots + gsutil's own list, regenerated daily, so they
# trust exactly what Windows trusts (including antivirus HTTPS-scanning roots).
$certDir = Join-Path $Root 'out\certs'
$caBundle = Join-Path $certDir 'ca-bundle.pem'
$botoFile = Join-Path $certDir 'bhahma.boto'
if (-not (Test-Path $caBundle) -or (Get-Item $caBundle).LastWriteTime -lt (Get-Date).AddDays(-1)) {
  New-Item -ItemType Directory -Force $certDir | Out-Null
  $sb = New-Object Text.StringBuilder
  $seen = @{}
  foreach ($store in 'Cert:\LocalMachine\Root', 'Cert:\CurrentUser\Root', 'Cert:\LocalMachine\CA') {
    foreach ($cert in (Get-ChildItem $store -ErrorAction SilentlyContinue)) {
      if ($seen.ContainsKey($cert.Thumbprint) -or $cert.NotAfter -lt (Get-Date)) { continue }
      $seen[$cert.Thumbprint] = $true
      [void]$sb.AppendLine("# $($cert.Subject)")
      [void]$sb.AppendLine('-----BEGIN CERTIFICATE-----')
      [void]$sb.AppendLine([Convert]::ToBase64String($cert.RawData, 'InsertLineBreaks'))
      [void]$sb.AppendLine('-----END CERTIFICATE-----')
    }
  }
  $gsutilCerts = Get-ChildItem -Path (Join-Path $DepotTools 'external_bin\gsutil') -Recurse -Filter cacerts.txt -ErrorAction SilentlyContinue | Select-Object -First 1
  if ($gsutilCerts) { [void]$sb.AppendLine([IO.File]::ReadAllText($gsutilCerts.FullName)) }
  [IO.File]::WriteAllText($caBundle, $sb.ToString(), [Text.Encoding]::ASCII)
  [IO.File]::WriteAllText($botoFile, "[Boto]`r`nca_certificates_file = $caBundle`r`n", [Text.Encoding]::ASCII)
}
$env:BOTO_CONFIG = $botoFile
$env:SSL_CERT_FILE = $caBundle
$env:REQUESTS_CA_BUNDLE = $caBundle

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (Test-Path $vswhere) {
  $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
  if ($vs) { $env:vs2022_install = $vs }
}

# Build lock (parallel agents): builds (build.ps1) and test runs (locked.ps1) take this
# machine-wide mutex so only one of them touches chromium/src/bhahma and out/ at a time.
function Enter-BhahmaBuildLock {
  $m = New-Object System.Threading.Mutex($false, 'Global\BhahmaBuildLock')
  $waited = $false
  try {
    if (-not $m.WaitOne(0)) {
      Write-Output '==> waiting for the Bhahma build lock (another build or test run is active)'
      $waited = $true
      [void]$m.WaitOne()
    }
  } catch [System.Threading.AbandonedMutexException] { }   # previous holder died: we own it now
  if ($waited) { Write-Output '==> build lock acquired' }
  return $m
}
function Exit-BhahmaBuildLock($m) {
  if ($m) { try { $m.ReleaseMutex() } catch { }; $m.Dispose() }
}

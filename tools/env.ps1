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

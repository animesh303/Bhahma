<#
.SYNOPSIS
  Fetch/sync Chromium at the pinned tag, mount //bhahma, apply patches (BUILD-R2, BUILD-R3).
.DESCRIPTION
  First run downloads about 30-40 GB of source and takes hours. Re-runs are incremental.
  -SkipPatches  check out and sync only (useful for the vanilla build, BUILD-T9).
#>
[CmdletBinding()]
param([switch]$SkipPatches)
$ErrorActionPreference = 'Stop'
. (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) 'env.ps1')

function Invoke-Checked([string]$what, [scriptblock]$cmd) {
  Write-Output "==> $what"
  & $cmd
  if ($LASTEXITCODE -ne 0) { throw "$what failed (exit $LASTEXITCODE)" }
}

if (-not (Test-Path (Join-Path $DepotTools 'gclient.py'))) { throw 'depot_tools missing: run tools\bootstrap.ps1 first.' }
New-Item -ItemType Directory -Force $ChromiumDir | Out-Null

Push-Location $ChromiumDir
try {
  if (-not (Test-Path (Join-Path $Src '.git'))) {
    Invoke-Checked 'fetch --nohooks --no-history chromium' { fetch --nohooks --no-history chromium }
  }
  # Keep the checkout lean: no NaCl, no PGO profiles.
  $gclientFile = Join-Path $ChromiumDir '.gclient'
  $g = Get-Content -Raw $gclientFile
  if ($g -notmatch 'checkout_pgo_profiles') {
    # .gclient is Python; fetch writes single quotes, so accept either quote style.
    $g = $g -replace "[`"']custom_vars[`"']:\s*\{\s*\}", "'custom_vars': { 'checkout_nacl': False, 'checkout_pgo_profiles': False }"
    if ($g -notmatch 'checkout_pgo_profiles') { throw "Could not set custom_vars in $gclientFile; edit it by hand." }
    Set-Content -Encoding ascii -NoNewline $gclientFile $g
  }

  Push-Location $Src
  try {
    $current = (git describe --tags --exact-match 2>$null)
    if ($current -ne $Pin) {
      Invoke-Checked "git fetch tag $Pin" { git fetch --depth 1 origin "refs/tags/${Pin}:refs/tags/${Pin}" }
      if ((git status --porcelain).Length -gt 0) { throw "chromium/src has local changes; commit them to patches (tools\update_patches.py) or reset before switching tags." }
      Invoke-Checked "git checkout $Pin" { git checkout -q "tags/$Pin" }
    }
  } finally { Pop-Location }

  Invoke-Checked 'gclient sync' { gclient sync -D --no-history --with_branch_heads=false --with_tags=false }
} finally { Pop-Location }

# Mount //bhahma (directory junction; no admin needed).
$mount = Join-Path $Src 'bhahma'
$target = Join-Path $Root 'src\bhahma'
if (-not (Test-Path $mount)) {
  New-Item -ItemType Junction -Path $mount -Target $target | Out-Null
  Write-Output "==> junction $mount -> $target"
}

if (-not $SkipPatches) {
  Invoke-Checked 'apply patches' { python (Join-Path $Root 'tools\apply_patches.py') }
}

$described = git -C $Src describe --tags
Write-Output "OK: chromium/src at $described (pin $Pin)"
if ($described -ne $Pin) { exit 1 }

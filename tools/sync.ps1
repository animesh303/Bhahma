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
    [IO.File]::WriteAllText($gclientFile, $g, [Text.Encoding]::ASCII)
  }

  Push-Location $Src
  try {
    # No stderr redirection here: in PS 5.1 with ErrorActionPreference=Stop, '2>$null' on a native
    # command turns its stderr into a terminating error. 'git tag --points-at' is silent when empty.
    $atPin = @(git tag --points-at HEAD) -contains $Pin
    if (-not $atPin) {
      Invoke-Checked "git fetch tag $Pin" { git fetch --depth 1 origin "refs/tags/${Pin}:refs/tags/${Pin}" }
      if ((git status --porcelain).Length -gt 0) { throw "chromium/src has local changes; commit them to patches (tools\update_patches.py) or reset before switching tags." }
      Invoke-Checked "git checkout $Pin" { git checkout -q "tags/$Pin" }
    }
  } finally { Pop-Location }

  # Retries: antivirus real-time scanning can transiently lock files git just created
  # ("could not write config file .git/config: Permission denied"). gclient resumes, so every
  # attempt makes progress; fewer parallel jobs (--jobs 8) reduces lock contention.
  for ($attempt = 1; ; $attempt++) {
    Write-Output "==> gclient sync (attempt $attempt)"
    gclient sync -D --no-history --jobs 8
    if ($LASTEXITCODE -eq 0) { break }
    if ($attempt -ge 5) { throw "gclient sync failed (exit $LASTEXITCODE) after $attempt attempts" }
    Start-Sleep -Seconds 20
  }
} finally { Pop-Location }

# gclient can report success while a dependency whose fetch kept failing is left as an
# empty repo (git init done, no commits). Builds then fail on missing sources, so check.
Write-Output '==> checking dependency repos for missing commits'
$emptyRepos = Get-ChildItem -Path $Src -Filter .git -Recurse -Depth 6 -Force -Directory -ErrorAction SilentlyContinue |
  ForEach-Object { $_.Parent.FullName } |
  Where-Object { -not (git -C $_ rev-parse --verify -q HEAD) }
if ($emptyRepos) {
  $emptyRepos | ForEach-Object { Write-Output "  EMPTY: $_" }
  throw "Dependency repos with no commits (fetch never completed). Delete them and re-run tools\sync.ps1."
}

# Mount //bhahma as a mirror copy of src/bhahma. Not a junction: siso (Chromium's build
# runner) cannot resolve paths through directory junctions. build.ps1 re-mirrors before
# every build, so always edit D:\Bhahma\src\bhahma, never chromium\src\bhahma.
Invoke-BhahmaMirror
# Keep the mirror out of chromium/src's git status (otherwise the local-changes check
# above would block the next tag switch).
$exclude = Join-Path $Src '.git\info\exclude'
if (-not (Select-String -Path $exclude -Pattern '^/bhahma$' -Quiet)) {
  [IO.File]::AppendAllText($exclude, "/bhahma`n")
}

if (-not $SkipPatches) {
  Invoke-Checked 'apply patches' { python (Join-Path $Root 'tools\apply_patches.py') }
  # Branding is a deterministic transform, not a patch (COMPAT-T1).
  $env:CHROMIUM_BUILD = 'chromium'
  Invoke-Checked 'apply branding' { python (Join-Path $Root 'tools\apply_branding.py') }
}

$described = git -C $Src describe --tags
Write-Output "OK: chromium/src at $described (pin $Pin)"
if ($described -ne $Pin) { exit 1 }

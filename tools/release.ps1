<#
.SYNOPSIS
  Builds, checks and publishes a Bhahma release on GitHub (PKG-R7, PKG-T7).
  The runbook is docs/releasing.md.

.DESCRIPTION
  Default (dry run): checks the release gates, builds the release config,
  packages it, and writes the four assets plus the release text to
  out\release\<version>\. Nothing is tagged, pushed or published; the
  commands -Publish would run are printed.

  Gates, in order (the first failure stops the run, before any build):
    1. On main, clean working tree, in sync with origin/main.
    2. check_specs passes and every TRACKING row is verified (PKG-T7, whose
       proof is the published release, may be in progress).
    3. docs/releases/<version>.md and docs/benchmarks/<version>.md exist.
    4. The batch regression (dev config) passes.
    5. The release build, the installer and the portable zip (-Verify) succeed.

  -Publish: everything above, then tags v<version>, pushes the tag, creates
    the GitHub release with gh (marked latest) and checks that
    releases/latest/download/update.json now returns this version.
  -SkipBuild: reuse out\package\release when its BUILD_COMMIT.txt names HEAD.
  -SkipRegression: dry run only; -Publish never skips a gate.

  -Rebase <tag>: the Chromium update runbook. Pins the new tag in
    chromium_version.txt, bumps src/bhahma/VERSION (same major: BHAHMA_PATCH+1;
    new major: 1.0), resets chromium/src, syncs and applies the patches, builds
    dev and runs the batch regression. Reports patch conflicts. Publishes
    nothing and commits nothing.

.EXAMPLE
  powershell -File tools\release.ps1                  # dry run
  powershell -File tools\release.ps1 -Publish
  powershell -File tools\release.ps1 -Rebase 160.0.8195.42
#>
[CmdletBinding()]
param(
  [switch]$Publish,
  [switch]$SkipBuild,
  [switch]$SkipRegression,
  [string]$Rebase
)
$ErrorActionPreference = 'Stop'
$tools = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $tools 'env.ps1')
$repo = 'animesh303/Bhahma'

function Invoke-Step([string]$what, [scriptblock]$cmd) {
  Write-Output "==> $what"
  & $cmd
  if ($LASTEXITCODE -ne 0) { throw "$what failed (exit $LASTEXITCODE)" }
}

function Invoke-Tool([string]$script, [string[]]$arguments) {
  & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $tools $script) @arguments
}

function Find-Gh {
  $cmd = Get-Command gh -ErrorAction SilentlyContinue
  if ($cmd) { return $cmd.Source }
  $found = Get-ChildItem (Join-Path $env:LOCALAPPDATA 'Microsoft\WinGet\Packages') -Filter gh.exe -Recurse -ErrorAction SilentlyContinue |
      Select-Object -First 1
  if ($found) { return $found.FullName }
  throw 'GitHub CLI not found: winget install --id GitHub.cli -e --source winget, then gh auth login.'
}

# --- Rebase runbook ---------------------------------------------------------
if ($Rebase) {
  if ($Publish) { throw '-Rebase never publishes; release from a separate run after review.' }
  if ($Rebase -notmatch '^(\d+)\.(\d+)\.(\d+)\.(\d+)$') { throw "Not a Chromium tag: $Rebase" }
  $old = Get-BhahmaVersionInfo
  # The tree must hold nothing the patches do not: regenerate them and expect no change.
  Push-Location $Src
  try { Invoke-Step 'regenerate patches from chromium/src' { python (Join-Path $Root 'tools\update_patches.py') } } finally { Pop-Location }
  if ((git -C $Root status --porcelain -- patches).Length -gt 0) {
    throw 'chromium/src has edits not in patches/ (see git diff patches). Commit them first.'
  }
  Write-Output '==> reset chromium/src to the pinned tag (patches, branding, chrome/VERSION are reapplied)'
  git -C $Src reset -q --hard
  git -C $Src clean -q -fd   # untracked files from patches; ignored files (out/, deps, //bhahma) stay
  [IO.File]::WriteAllText((Join-Path $Root 'chromium_version.txt'), "$Rebase`n", [Text.Encoding]::ASCII)
  $versionFile = Join-Path $Root 'src\bhahma\VERSION'
  $text = [IO.File]::ReadAllText($versionFile)
  if ($Rebase.Split('.')[0] -eq $old.Chromium.Split('.')[0]) {
    $patch = [int]([regex]::Match($text, 'BHAHMA_PATCH=(\d+)').Groups[1].Value) + 1
    $text = $text -replace 'BHAHMA_PATCH=\d+', "BHAHMA_PATCH=$patch"
  } else {
    $text = ($text -replace 'BHAHMA_BUILD=\d+', 'BHAHMA_BUILD=1') -replace 'BHAHMA_PATCH=\d+', 'BHAHMA_PATCH=0'
  }
  [IO.File]::WriteAllText($versionFile, $text, [Text.Encoding]::ASCII)
  $new = Get-BhahmaVersionInfo
  Write-Output "==> $($old.Bhahma) on $($old.Chromium) -> $($new.Bhahma) on $($new.Chromium)"
  Invoke-Tool 'sync.ps1' @()
  if ($LASTEXITCODE -ne 0) {
    throw 'sync.ps1 failed. A patch that no longer applies is named above: fix it in chromium/src, run tools\update_patches.py, then tools\sync.ps1.'
  }
  Invoke-Step 'build dev' { Invoke-Tool 'build.ps1' @('-Config', 'dev', '-Target', 'chrome,bhahma_unittests,bhahma_browsertests') }
  Invoke-Step 'batch regression' { Invoke-Tool 'batch_regression.ps1' @() }
  Write-Output "Rebased to $Rebase as Bhahma $($new.Bhahma). Next (docs/releasing.md): review, commit, benchmarks, release notes, then tools\release.ps1."
  exit 0
}

# --- Release ----------------------------------------------------------------
if ($Publish -and $SkipRegression) { throw '-Publish runs every gate; drop -SkipRegression.' }
$info = Get-BhahmaVersionInfo
$v = $info.Bhahma
$tag = "v$v"
Write-Output "==> Bhahma $v on Chromium $($info.Chromium) (installer $($info.Installer)); $(if ($Publish) { 'PUBLISH' } else { 'dry run' })"

# Gate 1: git state.
$branch = (git -C $Root rev-parse --abbrev-ref HEAD).Trim()
if ($branch -ne 'main') { throw "Gate 1: on '$branch', not main." }
if ((git -C $Root status --porcelain).Length -gt 0) { throw 'Gate 1: the working tree has changes; commit or stash them.' }
Invoke-Step 'git fetch origin' { git -C $Root fetch -q origin main --tags }
$head = (git -C $Root rev-parse HEAD).Trim()
if ($head -ne (git -C $Root rev-parse origin/main).Trim()) { throw 'Gate 1: main is not in sync with origin/main; push or pull first.' }
if (git -C $Root tag --list $tag) { throw "Gate 1: tag $tag already exists; bump src/bhahma/VERSION." }

# Gate 2: specs.
Invoke-Step 'check_specs' { Invoke-Tool 'check_specs.ps1' @() }
$open = @(Get-Content (Join-Path $Root 'specs\TRACKING.md') | Where-Object { $_ -match '^\|\s*[A-Z]+-T\d+\s*\|' } |
    Where-Object { ($_ -split '\|')[5].Trim() -ne 'verified' } |
    # PKG-T7's proof is the first published release itself.
    Where-Object { ($_ -split '\|')[1].Trim() -ne 'PKG-T7' })
if ($open.Count -gt 0) {
  $open | ForEach-Object { Write-Output "  not verified: $((($_ -split '\|')[1]).Trim())" }
  throw "Gate 2: $($open.Count) TRACKING rows are not verified."
}

# Gate 3: release documents.
$notes = Join-Path $Root "docs\releases\$v.md"
$bench = Join-Path $Root "docs\benchmarks\$v.md"
foreach ($doc in $notes, $bench) { if (-not (Test-Path $doc)) { throw "Gate 3: $doc is missing." } }

# Gate 4: batch regression.
if ($SkipRegression) { Write-Output '==> batch regression SKIPPED (dry run)' }
else { Invoke-Step 'batch regression (dev)' { Invoke-Tool 'batch_regression.ps1' @() } }

# Gate 5: release build and packages.
$packageDir = Join-Path $Root 'out\package\release'
$commitFile = Join-Path $packageDir 'BUILD_COMMIT.txt'
if ($SkipBuild) {
  if (-not (Test-Path $commitFile) -or (Get-Content $commitFile -TotalCount 1).Trim() -ne $head) {
    throw "Gate 5: -SkipBuild, but $packageDir was not built from HEAD $head."
  }
  Write-Output "==> reusing packages built from $head"
} else {
  Invoke-Step 'release build' { Invoke-Tool 'build.ps1' @('-Config', 'release', '-Target', 'chrome') }
  Invoke-Step 'installer' { Invoke-Tool 'package.ps1' @('-Config', 'release', '-Installer') }
  Invoke-Step 'portable zip and verify' { Invoke-Tool 'package.ps1' @('-Config', 'release', '-Portable', '-Verify') }
  [IO.File]::WriteAllText($commitFile, "$head`n", [Text.Encoding]::ASCII)
}

# Stage the assets.
$stage = Join-Path $Root "out\release\$v"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force $stage | Out-Null
$assets = @("BhahmaSetup-$v.exe", "Bhahma-$v-portable.zip", 'SHA256SUMS.txt', 'update.json')
foreach ($name in $assets) {
  $file = Join-Path $packageDir $name
  if (-not (Test-Path $file)) { throw "Gate 5: $file is missing." }
  Copy-Item $file $stage
}
Copy-Item $notes (Join-Path $stage 'notes.md')
# The checksums must match the staged files (PKG-R8).
foreach ($line in Get-Content (Join-Path $stage 'SHA256SUMS.txt')) {
  $hash, $name = $line -split ' \*', 2
  $actual = (Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $stage $name)).Hash.ToLowerInvariant()
  if ($actual -ne $hash) { throw "SHA256SUMS.txt does not match $name" }
}
$manifest = Get-Content (Join-Path $stage 'update.json') -Raw | ConvertFrom-Json
if ($manifest.version -ne $v) { throw "update.json says $($manifest.version), not $v" }
Write-Output "==> staged in ${stage}:"
Get-ChildItem $stage | ForEach-Object { Write-Output ("  {0,-36} {1,8:N0} KB" -f $_.Name, ($_.Length / 1KB)) }

$assetPaths = $assets | ForEach-Object { Join-Path $stage $_ }
$ghArgs = @('release', 'create', $tag) + $assetPaths + @('--repo', $repo, '--title', "Bhahma $v", '--notes-file', (Join-Path $stage 'notes.md'), '--latest', '--verify-tag')
if (-not $Publish) {
  Write-Output 'Dry run: nothing published. -Publish would run:'
  Write-Output "  git tag -a $tag -m `"Bhahma $v`" $head"
  Write-Output "  git push origin $tag"
  Write-Output "  gh $($ghArgs -join ' ')"
  exit 0
}

# Publish.
$gh = Find-Gh
& $gh auth status
if ($LASTEXITCODE -ne 0) { throw 'gh is not logged in: run gh auth login.' }
Invoke-Step "tag $tag" { git -C $Root tag -a $tag -m "Bhahma $v" $head }
Invoke-Step "push $tag" { git -C $Root push origin $tag }
Invoke-Step "gh release create $tag" { & $gh @ghArgs }
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$latest = "https://github.com/$repo/releases/latest/download/update.json"
$check = $null
for ($i = 0; $i -lt 10 -and -not $check; $i++) {
  try { $check = Invoke-RestMethod -Uri $latest -UseBasicParsing } catch { Start-Sleep -Seconds 15 }
}
if (-not $check -or $check.version -ne $v) { throw "$latest returns '$($check.version)', not $v" }
Write-Output "Published Bhahma ${v}: https://github.com/$repo/releases/tag/$tag ($latest -> $($check.version))"

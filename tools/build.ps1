<#
.SYNOPSIS
  gn gen + autoninja for a Bhahma config (BUILD-R5).
.EXAMPLE
  tools\build.ps1                         # dev config, target chrome
  tools\build.ps1 -Config release -Target mini_installer
  tools\build.ps1 -Target bhahma_unittests -Jobs 6
#>
[CmdletBinding()]
param(
  [ValidateSet('dev', 'release')][string]$Config = 'dev',
  [string[]]$Target = @('chrome'),
  [int]$Jobs = 6,           # autoninja maps -j to siso -local_jobs. 10 thrashed a 16 GB machine
                            # (each Python codegen step is 2-3 processes of ~190 MB); 6 fits.
  [int]$Retries = 20,       # resumes after transient file-lock failures only (see below)
  [switch]$GenOnly
)
$ErrorActionPreference = 'Stop'
. (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) 'env.ps1')

if (-not (Test-Path (Join-Path $Src '.git'))) { throw 'chromium/src missing: run tools\sync.ps1 first.' }
$argsFile = Join-Path $Root "tools\args\$Config.gn"
$out = "out\$Config"

# One build or test run at a time: parallel agents share chromium/src and out/<config>, and two
# links of chrome do not fit in 16 GB. tools\locked.ps1 takes the same lock for test runs.
$lock = Enter-BhahmaBuildLock
Invoke-BhahmaMirror   # src/bhahma -> chromium/src/bhahma (see env.ps1)
$version = Set-BhahmaChromeVersion   # chrome/VERSION PATCH carries the Bhahma release (PKG-R9)
Write-Output "==> Bhahma $($version.Bhahma) on Chromium $($version.Chromium) (installer version $($version.Installer))"

Push-Location $Src
try {
  New-Item -ItemType Directory -Force $out | Out-Null
  # Copy args.gn verbatim; gn re-generates only when it changed.
  $dest = Join-Path $out 'args.gn'
  $new = Get-Content -Raw $argsFile
  if (-not (Test-Path $dest) -or (Get-Content -Raw $dest) -ne $new) { [IO.File]::WriteAllText((Join-Path $Src $dest), $new, [Text.Encoding]::ASCII) }
  gn gen $out
  if ($LASTEXITCODE -ne 0) { throw "gn gen failed ($LASTEXITCODE)" }
  if ($GenOnly) { return }
  # Retries: on this machine antivirus real-time scanning can briefly lock a freshly written
  # output ("WinError 32 ... being used by another process"). siso resumes where it stopped,
  # so retry, but only when the failure log shows a file-lock error; real errors fail fast.
  $transient = 'WinError 32|being used by another process|Permission denied|Access is denied'
  $attemptLog = Join-Path $Src "$out\bhahma_build_attempt.log"
  $sw = [Diagnostics.Stopwatch]::StartNew()
  for ($attempt = 1; ; $attempt++) {
    Write-Output "==> autoninja $($Target -join ' ') (attempt $attempt)"
    # Through cmd so native stderr goes to the file without PS 5.1 NativeCommandError.
    cmd /c "autoninja -C $out -j $Jobs $($Target -join ' ') > `"$attemptLog`" 2>&1"
    $code = $LASTEXITCODE
    Get-Content $attemptLog
    if ($code -eq 0) { break }
    $isTransient = Select-String -Path $attemptLog -Pattern $transient -Quiet
    if (-not $isTransient -or $attempt -ge $Retries) { break }
    Write-Output "==> transient file-lock failure; retrying in 15 s"
    Start-Sleep -Seconds 15
  }
  Write-Output ("Build {0} in {1:hh\:mm\:ss} after {2} attempt(s) (exit {3})" -f ($(if ($code) { 'FAILED' } else { 'finished' })), $sw.Elapsed, $attempt, $code)
  $script:exitCode = $code
} finally { Pop-Location; Exit-BhahmaBuildLock $lock }
exit $script:exitCode

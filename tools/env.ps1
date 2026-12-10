# Dot-source this from other scripts: sets the build environment for the current process only.
$script:Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$script:DepotTools = Join-Path $Root 'depot_tools'
$script:ChromiumDir = Join-Path $Root 'chromium'
$script:Src = Join-Path $ChromiumDir 'src'
$script:Pin = (Get-Content -Raw (Join-Path $Root 'chromium_version.txt')).Trim()

$env:Path = $DepotTools + ';' + [Environment]::GetEnvironmentVariable('Path', 'Machine') + ';' + [Environment]::GetEnvironmentVariable('Path', 'User')
$env:DEPOT_TOOLS_WIN_TOOLCHAIN = '0'   # use the locally installed Visual Studio

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (Test-Path $vswhere) {
  $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
  if ($vs) { $env:vs2022_install = $vs }
}

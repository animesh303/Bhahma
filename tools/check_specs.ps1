<#
.SYNOPSIS
  Spec traceability check (BUILD-R8).
.DESCRIPTION
  Validates specs/**/requirements.md, specs/**/tasks.md and specs/TRACKING.md:
    1. Every requirement ID is satisfied by at least one TRACKING row.
    2. TRACKING rows and tasks.md entries match one-to-one.
    3. TRACKING "Satisfies" equals the tasks.md "Satisfies" line for that task.
    4. Every referenced requirement ID exists.
    5. Status is valid; verified rows have Evidence; blocked rows have Notes.
  Exits 0 if clean, 1 if any check fails. Prints a per-milestone summary.
#>
[CmdletBinding()]
param(
  [string]$SpecsDir
)
$ErrorActionPreference = 'Stop'
if (-not $SpecsDir) { $SpecsDir = Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path | Split-Path -Parent) 'specs' }
$errors = New-Object System.Collections.Generic.List[string]
$validStatus = @('todo', 'in-progress', 'blocked', 'done', 'verified')

function Get-IdList([string]$text) {
  if (-not $text) { return @() }
  return @([regex]::Matches($text, '[A-Z]+-[RT]\d+') | ForEach-Object { $_.Value } | Sort-Object -Unique)
}

# --- Requirements -----------------------------------------------------------
$requirements = @{}
Get-ChildItem -Path $SpecsDir -Recurse -Filter 'requirements.md' | ForEach-Object {
  $file = $_.FullName
  foreach ($m in [regex]::Matches((Get-Content -Raw -Encoding UTF8 $file), '(?m)^###\s+([A-Z]+-R\d+)\b')) {
    $id = $m.Groups[1].Value
    if ($requirements.ContainsKey($id)) { $errors.Add("Duplicate requirement $id in $file") }
    else { $requirements[$id] = $file }
  }
}

# --- Tasks (tasks.md) -------------------------------------------------------
$tasks = @{}   # id -> array of requirement IDs
Get-ChildItem -Path $SpecsDir -Recurse -Filter 'tasks.md' | ForEach-Object {
  $file = $_.FullName
  $current = $null
  foreach ($line in (Get-Content -Encoding UTF8 $file)) {
    if ($line -match '^###\s+([A-Z]+-T\d+)\b') {
      $current = $Matches[1]
      if ($tasks.ContainsKey($current)) { $errors.Add("Duplicate task $current in $file") }
      $tasks[$current] = @()
    }
    elseif ($current -and $line -match '^\s*-\s*Satisfies:\s*(.+)$') {
      $tasks[$current] = Get-IdList $Matches[1]
    }
  }
}
foreach ($t in $tasks.Keys) {
  if ($tasks[$t].Count -eq 0) { $errors.Add("Task $t in tasks.md has no 'Satisfies:' line") }
}

# --- TRACKING.md ------------------------------------------------------------
$trackingPath = Join-Path $SpecsDir 'TRACKING.md'
$rows = @{}
foreach ($line in (Get-Content -Encoding UTF8 $trackingPath)) {
  if ($line -notmatch '^\|\s*([A-Z]+-T\d+)\s*\|') { continue }
  $cells = $line.Trim().Trim('|').Split('|') | ForEach-Object { $_.Trim() }
  if ($cells.Count -lt 7) { $errors.Add("TRACKING row has too few columns: $line"); continue }
  $row = [pscustomobject]@{
    Task = $cells[0]; Title = $cells[1]; Satisfies = (Get-IdList $cells[2]); Milestone = $cells[3]
    Status = $cells[4]; Evidence = $cells[5]; Notes = $cells[6]
  }
  if ($rows.ContainsKey($row.Task)) { $errors.Add("Duplicate TRACKING row $($row.Task)") }
  $rows[$row.Task] = $row
}

# --- Checks -----------------------------------------------------------------
foreach ($t in $rows.Keys) {
  $r = $rows[$t]
  if (-not $tasks.ContainsKey($t)) { $errors.Add("TRACKING row $t has no entry in any tasks.md") }
  elseif ((@($tasks[$t]) -join ',') -ne (@($r.Satisfies) -join ',')) {
    $errors.Add("$t Satisfies mismatch: TRACKING=[$($r.Satisfies -join ', ')] tasks.md=[$($tasks[$t] -join ', ')]")
  }
  foreach ($req in $r.Satisfies) {
    if (-not $requirements.ContainsKey($req)) { $errors.Add("$t references unknown requirement $req") }
  }
  if ($validStatus -notcontains $r.Status) { $errors.Add("$t has invalid status '$($r.Status)'") }
  if ($r.Status -eq 'verified' -and -not $r.Evidence) { $errors.Add("$t is verified but has no Evidence") }
  if ($r.Status -eq 'blocked' -and -not $r.Notes) { $errors.Add("$t is blocked but Notes give no reason") }
}
foreach ($t in $tasks.Keys) {
  if (-not $rows.ContainsKey($t)) { $errors.Add("Task $t (tasks.md) is missing from TRACKING.md") }
}
$covered = @{}
foreach ($r in $rows.Values) { foreach ($req in $r.Satisfies) { $covered[$req] = $true } }
foreach ($req in ($requirements.Keys | Sort-Object)) {
  if (-not $covered.ContainsKey($req)) { $errors.Add("Requirement $req is not satisfied by any TRACKING row") }
}

# --- Summary ----------------------------------------------------------------
Write-Output ("Requirements: {0}   Tasks: {1}   TRACKING rows: {2}" -f $requirements.Count, $tasks.Count, $rows.Count)
$rows.Values | Group-Object Milestone | Sort-Object Name | ForEach-Object {
  $g = $_.Group
  $line = "  {0}: {1} tasks" -f $_.Name, $g.Count
  foreach ($s in $validStatus) {
    $n = @($g | Where-Object { $_.Status -eq $s }).Count
    if ($n) { $line += ", $n $s" }
  }
  Write-Output $line
}

if ($errors.Count) {
  Write-Output ""
  Write-Output "FAILED: $($errors.Count) problem(s)"
  $errors | ForEach-Object { Write-Output "  - $_" }
  exit 1
}
Write-Output "OK: specs are traceable."
exit 0

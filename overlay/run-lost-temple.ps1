# Launch PathOverlay + Lost Temple. No MPQ in git — runtime is outside the repo.
# Usage: from repo root  .\overlay\run-lost-temple.ps1
#        or double-click overlay\run-lost-temple.cmd
#
#   --scenario 8to12   24 dragoons at the 8 o'clock start
#   --squads 1..8      with --scenario or --compare: this many squads of
#                      twelve dragoons (default 2), in control groups 1 to 8
#   --mode 0|1         lock this window to one follow mode (0 original, 1 flow)
#   --compare          two windows side by side, the same game in both:
#                      left = original, right = flow. What you click in the
#                      window that has the focus is done in the other too.
#   --auto             with --scenario or --compare: the dragoons are sent to
#                      the 12 o'clock start by themselves, and the result is
#                      written on the screen
#   --reclick all|stuck[:seconds]
#                      with --auto: keep giving the same order again, every 2
#                      seconds if not said, to everyone still on the way or to
#                      those that are stuck. With --compare only the original
#                      window does it; flow is told once.
#   The panel at the top left counts the repeated orders, yours too.
#
#   .\run-lost-temple.cmd --compare
#   .\run-lost-temple.cmd --compare --auto
#   .\run-lost-temple.cmd --compare --auto --squads 8
#   .\run-lost-temple.cmd --compare --auto --squads 8 --reclick stuck:1

$ErrorActionPreference = "Stop"

# Parent shells often keep leftover env from earlier runs. A leftover
# BW_PATHING_REACH_TEST=1 turns a normal launch into a headless run that
# leaves the game at once.
foreach ($k in @(
    "BW_PATHING_MIRROR",
    "BW_PATHING_FOLLOW_MODE",
    "BW_PATHING_SCENARIO",
    "BW_PATHING_REACH_TEST",
    "BW_PATHING_REACH_OUT",
    "BW_PATHING_SQUADS",
    "BW_PATHING_RECLICK"
  )) {
  Remove-Item "Env:$k" -ErrorAction SilentlyContinue
}

$scenario = $null
$mode = $null
$compare = $false
$auto = $false
$squads = $null
$reclick = $null
$forward = @()
for ($i = 0; $i -lt $args.Count; $i++) {
  if ($args[$i] -eq "--scenario" -and ($i + 1) -lt $args.Count) {
    $scenario = [string]$args[$i + 1]
    $i++
    continue
  }
  if ($args[$i] -eq "--mode" -and ($i + 1) -lt $args.Count) {
    $mode = [string]$args[$i + 1]
    if ($mode -ne "0" -and $mode -ne "1") {
      throw "mode is 0 (original) or 1 (flow), got $mode"
    }
    $i++
    continue
  }
  if ($args[$i] -eq "--squads" -and ($i + 1) -lt $args.Count) {
    $squads = [string]$args[$i + 1]
    if ($squads -notmatch '^[1-8]$') {
      throw "squads is 1 to 8, got $squads"
    }
    $i++
    continue
  }
  if ($args[$i] -eq "--reclick" -and ($i + 1) -lt $args.Count) {
    $v = [string]$args[$i + 1]
    if ($v -notmatch '^(all|stuck)(?::(\d+(?:\.\d+)?))?$') {
      throw "reclick is all or stuck, with :seconds if wanted, got $v"
    }
    $who = $Matches[1]
    $sec = if ($Matches[2]) { [double]::Parse($Matches[2], [Globalization.CultureInfo]::InvariantCulture) } else { 2 }
    $reclick = "{0}:{1}" -f $who, [Math]::Max(1, [int][Math]::Round($sec * 24))
    $i++
    continue
  }
  if ($args[$i] -eq "--compare") {
    $compare = $true
    continue
  }
  if ($args[$i] -eq "--auto") {
    $auto = $true
    continue
  }
  $forward += $args[$i]
}
if ($compare -and -not $scenario) {
  $scenario = "8to12"
}
if ($auto -and -not $scenario) {
  throw "--auto needs --scenario 8to12 or --compare"
}
if ($reclick -and -not $auto) {
  throw "--reclick needs --auto"
}
if ($squads -and -not $scenario) {
  throw "--squads needs --scenario 8to12 or --compare"
}
if ($scenario) {
  Write-Host "scenario $scenario"
}

$overlayDir = $PSScriptRoot
$repo = Split-Path $overlayDir -Parent
$run = if ($env:BWAPI_RUN) { $env:BWAPI_RUN } else { Join-Path $repo "bwapi-run" }
$bin = Join-Path $repo "bwapi\build\bin"
$mingw = "C:\msys64\mingw64\bin"
$example = Join-Path $overlayDir "bwapi-overlay.ini.example"

if (-not (Test-Path $run)) {
  throw "Runtime folder missing: $run  (set BWAPI_RUN if it lives elsewhere)"
}
if (-not (Test-Path (Join-Path $run "StarDat.mpq"))) {
  throw "MPQ not found in $run (need StarDat.mpq, BrooDat.mpq, Patch_rt.mpq)"
}
if (-not (Test-Path (Join-Path $bin "BWAPILauncher.exe"))) {
  throw "Build missing: $bin\BWAPILauncher.exe  — cmake --build bwapi/build first"
}

function Copy-InstanceFiles([string]$destDir) {
  New-Item -ItemType Directory -Force -Path (Join-Path $destDir "ai") | Out-Null
  foreach ($name in @("BWAPILauncher.exe", "libBWAPI.dll", "libOpenBWData.dll", "PathOverlay.dll")) {
    $src = Join-Path $bin $name
    if (-not (Test-Path $src)) { throw "Missing $src" }
    Copy-Item $src (Join-Path $destDir $name) -Force
  }
  Copy-Item (Join-Path $bin "PathOverlay.dll") (Join-Path $destDir "ai\PathOverlay.dll") -Force
}

function New-InstanceIni([string]$destDir, [bool]$noEnemy) {
  $ini = Join-Path $destDir "bwapi-overlay.ini"
  Copy-Item $example $ini -Force
  $aiPath = (Join-Path $destDir "ai\PathOverlay.dll")
  $txt = Get-Content -Raw $ini
  $txt = $txt -replace "ai\s*=\s*.+", ("ai = " + $aiPath)
  if ($noEnemy) {
    $txt = $txt -replace "enemy_count\s*=\s*\d+", "enemy_count = 0"
  }
  Set-Content -Path $ini -Value $txt -NoNewline
  return $ini
}

$env:PATH = "$mingw;C:\msys64\usr\bin;" + $env:PATH
$env:OPENBW_MPQ_PATH = $run
$env:OPENBW_MPQ_LIST_FILE = Join-Path $run "Starcraft BW.txt"
$env:OPENBW_MPQ_BASES = "BrooDat.mpq,StarDat.mpq"
$env:OPENBW_MPQ_PATCHES = "Patch_rt.mpq"

$noEnemy = [bool]$scenario

function Start-ChildGame([string]$exe, [hashtable]$extraEnv) {
  # Start-Process uses ShellExecute by default, which drops $env: so the
  # second window never got COMPARE/WATCH/INI and looked dead.
  $psi = New-Object System.Diagnostics.ProcessStartInfo
  $psi.FileName = $exe
  $psi.WorkingDirectory = $run
  $psi.UseShellExecute = $false
  $psi.CreateNoWindow = $false
  if ($forward.Count -gt 0) {
    $psi.Arguments = ($forward -join " ")
  }
  foreach ($de in [System.Environment]::GetEnvironmentVariables().GetEnumerator()) {
    $psi.EnvironmentVariables[$de.Key] = [string]$de.Value
  }
  foreach ($k in $extraEnv.Keys) {
    $psi.EnvironmentVariables[$k] = [string]$extraEnv[$k]
  }
  $p = New-Object System.Diagnostics.Process
  $p.StartInfo = $psi
  if (-not $p.Start()) {
    throw "failed to start $exe"
  }
  return $p
}

function Start-GameInstance([string]$label, [string]$lockMode, [int]$index, [int]$total, [bool]$foreground) {
  $stamp = if ($total -gt 1) { "{0}-{1}-{2}" -f $label, $PID, $index } else { "{0}-{1}" -f $label, $PID }
  $inst = Join-Path $run ("instances\" + $stamp)
  Copy-InstanceFiles $inst
  $ini = New-InstanceIni $inst $noEnemy
  $childEnv = @{
    BWAPI_CONFIG_INI = $ini
    OPENBW_MPQ_PATH = $run
    OPENBW_MPQ_LIST_FILE = Join-Path $run "Starcraft BW.txt"
    OPENBW_MPQ_BASES = "BrooDat.mpq,StarDat.mpq"
    OPENBW_MPQ_PATCHES = "Patch_rt.mpq"
    SDL_VIDEO_WINDOW_POS = ("{0},40" -f (40 + $index * 840))
  }
  if ($lockMode) {
    $childEnv["BW_PATHING_FOLLOW_MODE"] = $lockMode
    Write-Host ("{0}: follow mode {1} (locked)" -f $label, $lockMode)
  }
  if ($total -gt 1) {
    $childEnv["BW_PATHING_MIRROR"] = "1"
    if (-not $squads) { $squads = "2" }
  }
  if ($squads) { $childEnv["BW_PATHING_SQUADS"] = $squads }
  if ($scenario) { $childEnv["BW_PATHING_SCENARIO"] = $scenario }
  if ($auto) { $childEnv["BW_PATHING_REACH_TEST"] = "watch" }
  # (empty is not set: a window started before may have left its own)
  $childEnv["BW_PATHING_RECLICK"] = if ($reclick -and ($total -eq 1 -or $lockMode -eq "0")) { $reclick } else { "" }
  foreach ($k in $childEnv.Keys) {
    Set-Item -Path ("Env:" + $k) -Value $childEnv[$k]
  }
  $exe = Join-Path $inst "BWAPILauncher.exe"
  Write-Host "cwd  $run"
  Write-Host "ini  $ini"
  Write-Host "exe  $exe"
  Write-Host "Starting $label ..."
  if ($foreground) {
    Set-Location $run
    & $exe @forward
    return $LASTEXITCODE
  }
  return Start-ChildGame $exe $childEnv
}

Set-Location $run

if ($compare) {
  $procs = @()
  $procs += Start-GameInstance "original" "0" 0 2 $false
  $procs += Start-GameInstance "flow" "1" 1 2 $false
  Write-Host "opened 2 windows: left original, right flow. Close them when done."
  $procs | Wait-Process
  exit 0
}

$code = Start-GameInstance "play" $mode 0 1 $true
exit $code

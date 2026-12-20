# Launch PathOverlay + Lost Temple. No MPQ in git — runtime is outside the repo.
# Usage: from repo root  .\overlay\run-lost-temple.ps1
#        or double-click overlay\run-lost-temple.cmd
# Compare (watch, window stays open):
#   .\run-lost-temple.cmd --cell A --watch
# Two windows side by side. A is the original path, B is the navmesh path.
#   .\run-lost-temple.cmd --cell A,B --watch

$ErrorActionPreference = "Stop"

# Parent shells often keep leftover compare/follow env from earlier runs.
# That turns a normal launch into a headless harness that leaveGame()s immediately.
foreach ($k in @(
    "BW_PATHING_COMPARE",
    "BW_PATHING_COMPARE_WATCH",
    "BW_PATHING_COMPARE_CELL",
    "BW_PATHING_COMPARE_OUT",
    "BW_PATHING_COMPARE_SCENARIO",
    "BW_PATHING_MIRROR",
    "BW_PATHING_FOLLOW_MODE",
    "BW_PATHING_SCENARIO"
  )) {
  Remove-Item "Env:$k" -ErrorAction SilentlyContinue
}

$scenario = $null
$cells = @()
$watch = $false
$forward = @()
for ($i = 0; $i -lt $args.Count; $i++) {
  if ($args[$i] -eq "--scenario" -and ($i + 1) -lt $args.Count) {
    $scenario = [string]$args[$i + 1]
    $i++
    continue
  }
  if ($args[$i] -eq "--cell" -and ($i + 1) -lt $args.Count) {
    foreach ($part in ([string]$args[$i + 1] -split ",")) {
      $c = $part.Trim().ToUpper()
      if ($c -and $c -ne "A" -and $c -ne "B") {
        throw "cell is A or B only, got $c"
      }
      if ($c) { $cells += $c }
    }
    $i++
    continue
  }
  if ($args[$i] -eq "--watch") {
    $watch = $true
    continue
  }
  $forward += $args[$i]
}
if ($cells.Count -ge 2) {
  $watch = $true
}
if ($watch -and $cells.Count -eq 0) {
  $cells = @("A")
}

if ($scenario) {
  $env:BW_PATHING_SCENARIO = $scenario
  Write-Host "scenario $scenario"
} else {
  Remove-Item Env:BW_PATHING_SCENARIO -ErrorAction SilentlyContinue
}
if ($cells.Count -gt 0) {
  $env:BW_PATHING_COMPARE = "1"
  Write-Host ("compare cell " + ($cells -join ","))
}
if ($watch) {
  $env:BW_PATHING_COMPARE = "1"
  $env:BW_PATHING_COMPARE_WATCH = "1"
  Write-Host "compare watch (window stays open, normal speed)"
} else {
  Remove-Item Env:BW_PATHING_COMPARE_WATCH -ErrorAction SilentlyContinue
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

$noEnemy = [bool]($scenario -or $cells.Count -gt 0 -or $watch)
$outDir = Join-Path $repo "overlay\compare-out"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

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

function Start-GameInstance([string]$label, [int]$index, [int]$total, [bool]$foreground) {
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
  if ($label -eq "A" -or $label -eq "B") {
    $childEnv["BW_PATHING_COMPARE"] = "1"
    $childEnv["BW_PATHING_COMPARE_CELL"] = $label
    $childEnv["BW_PATHING_COMPARE_OUT"] = Join-Path $outDir ("s1-{0}.json" -f $label)
    if ($watch) { $childEnv["BW_PATHING_COMPARE_WATCH"] = "1" }
    if ($label -eq "B") {
      $childEnv["BW_PATHING_FOLLOW_MODE"] = "1"
      Write-Host "cell B path=navmesh (locked)"
    }
  }
  if ($total -gt 1) { $childEnv["BW_PATHING_MIRROR"] = "1" }
  if ($scenario) { $childEnv["BW_PATHING_SCENARIO"] = $scenario }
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

if ($cells.Count -ge 2) {
  $procs = @()
  for ($i = 0; $i -lt $cells.Count; $i++) {
    $procs += Start-GameInstance $cells[$i] $i $cells.Count $false
  }
  Write-Host ("opened {0} windows. Close them when done." -f $procs.Count)
  $procs | Wait-Process
  exit 0
}

$label = if ($cells.Count -eq 1) { $cells[0] } else { "play" }
$code = Start-GameInstance $label 0 1 $true
exit $code

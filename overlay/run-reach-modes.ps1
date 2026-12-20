# Headless-ish reach check: one process per follow mode, fail on gum-stuck (tiny jitter box).
# Does not wait forever: FollowReachTimeoutFrames inside the game, plus this script's process cap.
$ErrorActionPreference = "Stop"
$repo = Split-Path $PSScriptRoot -Parent
$run = if ($env:BWAPI_RUN) { $env:BWAPI_RUN } else { Join-Path $repo "bwapi-run" }
$outDir = Join-Path $repo "overlay\reach-out"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

$modes = @(0, 1, 2, 3, 4, 5, 6, 7, 8)
if ($args.Count -gt 0) { $modes = $args | ForEach-Object { [int]$_ } }

$env:PATH = "C:\msys64\mingw64\bin;C:\msys64\usr\bin;" + $env:PATH
$env:SDL_VIDEODRIVER = "dummy"
$env:BW_PATHING_SCENARIO = "8to12"
$env:BW_PATHING_REACH_TEST = "1"

$fail = 0
foreach ($m in $modes) {
  $out = Join-Path $outDir ("mode-{0}.txt" -f $m)
  $env:BW_PATHING_FOLLOW_MODE = "$m"
  $env:BW_PATHING_REACH_OUT = $out
  if (Test-Path $out) { Remove-Item $out -Force }
  Write-Host "=== mode $m ==="
  $p = Start-Process -FilePath (Join-Path $repo "overlay\run-lost-temple.cmd") -ArgumentList "--scenario","8to12" -PassThru -WorkingDirectory $repo
  $ok = $p.WaitForExit(45000)
  if (-not $ok) {
    Write-Host "mode $m: process timeout, killing"
    Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
    Get-Process BWAPILauncher, PathOverlay -ErrorAction SilentlyContinue | Stop-Process -Force
    $fail++
    "status=process_timeout mode=$m" | Set-Content $out
    continue
  }
  if (Test-Path $out) {
    Get-Content $out | Write-Host
    $line = Get-Content $out -Raw
    if ($line -notmatch "status=arrived") { $fail++ }
  } else {
    Write-Host "mode $m: no result file"
    $fail++
  }
}
Write-Host "reach failures: $fail"
exit $fail

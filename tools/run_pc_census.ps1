# mua-nx (2026-12-14): the memory predictor's recording session (docs/memory-predictor.md in the base, "Making a game's
# rules", step 4). Runs app/out/pc-census/renut.exe (a -DRENUT_MISS_CENSUS=ON build) visible, with the optimised copies
# off (--banjo_cpu_enhancements=false: the copies are not recorded), on the usual game folder and saves.
#   powershell -ExecutionPolicy Bypass -File tools/run_pc_census.ps1          start the game
#   powershell -ExecutionPolicy Bypass -File tools/run_pc_census.ps1 -Record  take one recording (at a busy place)
# A recording: logs\miss_trace_N.bin (about 432 MB) in app/out/pc-census, N = 1, 2, 3 in the order taken. Take all three
# in ONE run of the game (each run numbers the code's lines anew).
param([switch]$Record, [string]$Game = "C:/MUA-nx/game_gold")
$root = Split-Path -Parent $PSScriptRoot
$dir = Join-Path $root "app\out\pc-census"
$logs = Join-Path $dir "logs"
if ($Record) {
    $go = Join-Path $logs "miss_trace.go"
    if (Test-Path $go) { Write-Output "A recording is still being taken: wait until it is done."; exit 1 }
    $before = @(Get-ChildItem $logs -Filter "miss_trace_*.bin" -ErrorAction SilentlyContinue).Count
    New-Item -ItemType File -Force $go | Out-Null
    Write-Output "Asked. Stay where you are (the game picks it up within about 30 seconds)..."
    # (miss_census.cpp deletes the request when the recording starts, and writes the file when it is full)
    $t = 0
    while ((Test-Path $go) -and $t -lt 120) { Start-Sleep -Seconds 1; $t++ }
    if (Test-Path $go) { Remove-Item $go; Write-Output "The game did not pick it up in 2 minutes: tell Claude."; exit 1 }
    Write-Output "Recording... keep playing here, in this area."
    $t = 0
    while ($t -lt 900) {
        $after = @(Get-ChildItem $logs -Filter "miss_trace_*.bin" -ErrorAction SilentlyContinue)
        if ($after.Count -gt $before) {
            Start-Sleep -Seconds 3  # (the file is written in one go; let it finish)
            $new = $after | Sort-Object LastWriteTime | Select-Object -Last 1
            $new.Refresh()
            Write-Output ("Recording {0} of 3 done: {1} ({2:N0} MB). You can move on." -f $after.Count, $new.Name, ($new.Length / 1MB))
            exit 0
        }
        Start-Sleep -Seconds 2; $t += 2
    }
    Write-Output "No recording file after 15 minutes: tell Claude."
    exit 1
}
New-Item -ItemType Directory -Force $logs | Out-Null
$args = @("--banjo_cpu_enhancements=false", "--fullscreen=false", "--game_data_root=$Game",
          "--user_data_root=$root/out/pc_user_switchsave")  # (the Switch save copied for the PC: muasave1)
Start-Process -FilePath (Join-Path $dir "renut.exe") -ArgumentList $args -WorkingDirectory $dir
Write-Output "Started. It runs at a few frames a second: that is expected."

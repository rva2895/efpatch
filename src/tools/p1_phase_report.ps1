# p1_phase_report.ps1 — aggregate the [P1-AUTO] demo runs from gb-render-timing.log.
#
# The P1 auto mode (/p1 auto N) flips MT/seq every N rendertiming windows and
# stamps each completed window with "[RT]   p1 phase: MT|seq". Every stamped
# window is a pure-phase sample, so the whole demo reduces to two populations:
#
#   Usage:  powershell -File p1_phase_report.ps1 [-Log <path>] [-Tail <windows>] [-Stage "stage8"]
#
#   -Log   gb-render-timing.log next to the game exe (default: auto-detect
#          C:\Games\Star Wars Galactic Battlegrounds\Game)
#   -Tail  only aggregate the last N stamped windows (0 = all; useful to skip
#          menu/lobby windows at the start of an old log)
#   -Stage substring of the stage rows to report per-frame (default "stage8"
#          reports every stage8 row; e.g. "stage8 spec" for one row)
#
# Output: per phase — windows, frames, mean/median/min/max frame avg, and the
# per-frame milliseconds of each matching stage row. Compare the MT vs seq
# columns; the frame-avg delta is the deliverable.
param(
    [string]$Log = "",
    [int]$Tail = 0,
    [string]$Stage = "stage8"
)

if (-not $Log) {
    $Log = "C:\Games\Star Wars Galactic Battlegrounds\Game\gb-render-timing.log"
}
if (-not (Test-Path $Log)) { Write-Error "log not found: $Log"; exit 1 }

$windows = New-Object System.Collections.ArrayList
$cur = $null
foreach ($line in [System.IO.File]::ReadLines($Log)) {
    if ($line -match "timing window: (\d+) frames, avg ([\d.]+) ms, max ([\d.]+) ms") {
        if ($cur) { [void]$windows.Add($cur) }
        $cur = [ordered]@{
            frames = [int]$matches[1]; frameAvg = [double]$matches[2]; frameMax = [double]$matches[3]
            phase = ''; stages = @{}
        }
        continue
    }
    if (-not $cur) { continue }
    if ($line -match "p1 phase: (MTF|MT|seq)") { $cur.phase = $matches[1]; continue }
    if ($line -match "^\[RT\]\s+(.+?)\s+([\d.]+) ms") {
        $label = $matches[1].Trim()
        if ($label -like "*$Stage*") {
            if ($line -match "([\d.]+) ms.*?([\d]+) calls, avg\s+([\d.]+) us") {
                $cur.stages[$label] = @{
                    ms = [double]$matches[1]
                    calls = [int]$matches[2]
                    avgUs = [double]$matches[3]
                }
            }
        }
        continue
    }
    if ($line -match "derived:") { [void]$windows.Add($cur); $cur = $null }
}
if ($cur) { [void]$windows.Add($cur) }

# keep only pure-phase stamped windows (pre-P1-auto history has no stamp)
$stamped = @($windows | Where-Object { $_.phase })
if ($Tail -gt 0 -and $stamped.Count -gt $Tail) { $stamped = $stamped[-$Tail..-1] }
if ($stamped.Count -eq 0) {
    Write-Host "no phase-stamped windows found (arm /p1 auto first; old log history is skipped)"
    exit 0
}

function Median([double[]]$v) {
    $s = $v | Sort-Object
    $n = $s.Count
    if ($n -eq 0) { return 0 }
    if ($n % 2) { return $s[[int](($n - 1) / 2)] }
    return ($s[$n / 2 - 1] + $s[$n / 2]) / 2
}
$inv = [Globalization.CultureInfo]::InvariantCulture
function F3([double]$x) { $x.ToString("0.000", $script:inv) }
function F2([double]$x) { $x.ToString("0.00", $script:inv) }
function F0([double]$x) { $x.ToString("0", $script:inv) }

foreach ($phase in @('seq', 'MT', 'MTF')) {
    $sel = @($stamped | Where-Object { $_.phase -eq $phase })
    if ($sel.Count -eq 0) { continue }
    $frameVals = [double[]]($sel | ForEach-Object { $_.frameAvg })
    $frameSum = ($frameVals | Measure-Object -Sum).Sum
    $framesSum = ($sel | ForEach-Object { $_.frames } | Measure-Object -Sum).Sum
    Write-Host ("=== phase {0}: {1} windows, {2} frames ===" -f $phase.ToUpper(), $sel.Count, (F0 $framesSum))
    Write-Host ("  frame avg: mean {0} ms, median {1}, min {2}, max {3} (per-window means)" -f `
        (F3 ($frameSum / $sel.Count)), (F3 (Median $frameVals)), (F3 ($frameVals | Measure-Object -Minimum).Minimum), (F3 ($frameVals | Measure-Object -Maximum).Maximum))
    $labels = $sel | ForEach-Object { $_.stages.Keys } | Sort-Object -Unique
    foreach ($label in $labels) {
        # per-frame milliseconds of this stage = sum(ms)/sum(frames) over the phase's windows
        $msSum = 0.0; $callSum = 0
        $have = $true
        foreach ($w in $sel) {
            if (-not $w.stages.ContainsKey($label)) { $have = $false; break }
            $msSum += $w.stages[$label].ms
            $callSum += $w.stages[$label].calls
        }
        if (-not $have) { continue }
        $avgUs = 0.0
        if ($callSum -gt 0) {
            $avgUs = ($sel | ForEach-Object { if ($_.stages[$label].calls) { $_.stages[$label].ms * 1000.0 / $_.stages[$label].calls } } |
                Measure-Object -Average).Average
        }
        Write-Host ("  {0}: {1} ms/frame, {2} calls/window, avg {3} us/call" -f `
            $label, (F3 ($msSum / $framesSum)), (F0 ($callSum / $sel.Count)), (F2 $avgUs))
    }
}

# direct paired comparison over the trailing alternation (last 2K windows)
Write-Host "=== frame-avg delta (MT minus seq), per phase pair order in log ==="
$prev = $null
foreach ($w in $stamped) {
    if ($prev -and $prev.phase -ne $w.phase) {
        $d = $w.frameAvg - $prev.frameAvg
        Write-Host ("  {0}->{1}: {2} ms" -f $prev.phase.ToUpper(), $w.phase.ToUpper(), (F3 $d))
    }
    $prev = $w
}
Write-Host ""
Write-Host "(windows aggregated: $($stamped.Count); unstamped pre-auto history skipped)"

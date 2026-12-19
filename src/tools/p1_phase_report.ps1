# p1_phase_report.ps1 - aggregate the [P1-AUTO] demo runs from gb-render-timing.log.
#
# The P1 auto mode (/p1 auto N) flips MT/seq every N rendertiming windows and
# stamps each completed window with "[RT]   p1 phase: MT|seq". Every stamped
# window is a pure-phase sample, so the whole demo reduces to two populations:
#
#   Usage:  powershell -File p1_phase_report.ps1 [-Log <path>] [-Tail <windows>]
#                       [-Stage "stage8"] [-Group p1|compose]
#
#   -Log   gb-render-timing.log next to the game exe (default: auto-detect
#          C:\Games\Star Wars Galactic Battlegrounds\Game)
#   -Tail  only aggregate the last N stamped windows (0 = all; useful to skip
#          menu/lobby windows at the start of an old log)
#   -Stage substring of the stage rows to report per-frame (default "stage8"
#          reports every stage8 row; e.g. "stage8 spec" for one row)
#   -Group p1 (default) groups by the "[RT]   p1 phase:" stamp (seq/MT/MTF);
#          compose groups by the "[RT]   compose phase:" stamp (on/off) -
#          the [COMPOSE-AUTO] knob (/compose auto N): compose gate flipping
#          with P1 MT FIXED, so the frame-avg delta between the on/off
#          populations is the compose saving alone; pool groups by the
#          "[RT]   pool phase:" stamp (w2..w8) - the [POOL-AUTO] knob
#          (/pool auto N): active-worker-count sweep with everything else
#          FIXED, so each stage row's ms/frame per count directly ranks
#          worker counts (band-split scaling: stage8 MT, compose, zoom
#          present); cm groups by the "[RT]   cm phase:" stamp (on/off) -
#          the [CM-AUTO] knob (/clipmask auto N): the clipmask MT gate (parallel
#          compares + row-band mask build) flipping with P1 MT FIXED; present
#          groups by the "[RT]   present phase:" stamp (on/off) - the
#          [PRESENT-AUTO] knob (/present auto N): the async-present worker
#          (DDraw Blt off the main thread) flipping with everything else FIXED
#
# Output: per group - windows, frames, mean/median/min/max frame avg, and the
# per-frame milliseconds of each matching stage row. Compare the two group
# columns; the frame-avg delta is the deliverable.
param(
    [string]$Log = "",
    [int]$Tail = 0,
    [string]$Stage = "stage8",
    [string]$Group = "p1"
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
            phase = ''; composePhase = ''; stages = @{}
            poolPhase = ''
            cmPhase = ''
        }
        continue
    }
    if (-not $cur) { continue }
    if ($line -match "p1 phase: (MTF|MT|seq)") { $cur.phase = $matches[1]; continue }
    if ($line -match "compose phase: (\S+)") { $cur.composePhase = $matches[1]; continue }
    if ($line -match "pool phase: (\S+)") { $cur.poolPhase = $matches[1]; continue }
    if ($line -match "cm phase: (\S+)") { $cur.cmPhase = $matches[1]; continue }
    if ($line -match "present phase: (\S+)") { $cur.presentPhase = $matches[1]; continue }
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

# grouping: p1 stamps (default), compose stamps (-Group compose), pool
# stamps (-Group pool), or cm stamps (-Group cm)
$useCompose = ($Group -eq "compose")
$usePool = ($Group -eq "pool")
$useCm = ($Group -eq "cm")
$usePresent = ($Group -eq "present")
$stampProp = if ($useCompose) { "composePhase" } elseif ($usePool) { "poolPhase" } elseif ($useCm) { "cmPhase" } elseif ($usePresent) { "presentPhase" } else { "phase" }
$keys = if ($useCompose) { @("on", "off") } elseif ($usePool) { @("w2", "w3", "w4", "w5", "w6", "w7", "w8", "w9", "w10", "w11", "w12") } elseif ($useCm) { @("on", "off") } elseif ($usePresent) { @("on", "off") } else { @("seq", "MT", "MTF") }

# keep only pure-phase stamped windows (pre-auto history has no stamp)
$stamped = @($windows | Where-Object { $_.$stampProp })
if ($Tail -gt 0 -and $stamped.Count -gt $Tail) { $stamped = $stamped[-$Tail..-1] }
if ($stamped.Count -eq 0) {
    Write-Host ("no stamped windows found (arm {0} first; old log history is skipped)" -f `
        ($(if ($useCompose) { "/compose auto" } elseif ($usePool) { "/pool auto" } elseif ($useCm) { "/clipmask auto" } elseif ($usePresent) { "/present auto" } else { "/p1 auto" })))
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

foreach ($g in $keys) {
    $sel = @($stamped | Where-Object { $_.$stampProp -eq $g })
    if ($sel.Count -eq 0) { continue }
    $frameVals = [double[]]($sel | ForEach-Object { $_.frameAvg })
    $frameSum = ($frameVals | Measure-Object -Sum).Sum
    $framesSum = ($sel | ForEach-Object { $_.frames } | Measure-Object -Sum).Sum
    Write-Host ("=== group {0}: {1} windows, {2} frames ===" -f $g.ToUpper(), $sel.Count, (F0 $framesSum))
    Write-Host ("  frame avg: mean {0} ms, median {1}, min {2}, max {3} (per-window means)" -f `
        (F3 ($frameSum / $sel.Count)), (F3 (Median $frameVals)), (F3 ($frameVals | Measure-Object -Minimum).Minimum), (F3 ($frameVals | Measure-Object -Maximum).Maximum))
    $fpw = ($sel | ForEach-Object { $_.frames } | Measure-Object -Average).Average
    if ($fpw -gt 0) { Write-Host ("  fps: {0:F1} (mean frames/window)" -f $fpw) }
    $labels = $sel | ForEach-Object { $_.stages.Keys } | Sort-Object -Unique
    foreach ($label in $labels) {
        # per-frame milliseconds of this stage = sum(ms)/sum(frames) over the
        # windows WHERE THE ROW IS PRESENT - intermittent stages (particles in
        # battle windows, pick rows) must not be hidden by an all-or-nothing
        # requirement; coverage is reported so the scope is honest
        $msSum = 0.0; $callSum = 0; $covFrames = 0; $covWindows = 0
        foreach ($w in $sel) {
            if (-not $w.stages.ContainsKey($label)) { continue }
            $msSum += $w.stages[$label].ms
            $callSum += $w.stages[$label].calls
            $covFrames += $w.frames
            $covWindows++
        }
        if ($covWindows -eq 0) { continue }
        $avgUs = 0.0
        if ($callSum -gt 0) {
            $avgUs = ($sel | ForEach-Object { if ($_.stages[$label].calls) { $_.stages[$label].ms * 1000.0 / $_.stages[$label].calls } } |
                Measure-Object -Average).Average
        }
        $covTag = if ($covWindows -eq $sel.Count) { "" } else { " (in $covWindows/$($sel.Count) windows)" }
        Write-Host ("  {0}: {1} ms/frame{2}, {3} calls/window, avg {4} us/call" -f `
            $label, (F3 ($msSum / $covFrames)), $covTag, (F0 ($callSum / $covWindows)), (F2 $avgUs))
    }
}

# direct paired comparison over the trailing alternation: every group
# switch is a scene-continuous sample, so the mean switch delta per
# direction (and the net = the group effect, +/- SE) is the tightest
# frame-level estimator available - much stronger than the population
# frame-avg means when scenes drift between groups.
Write-Host ("=== frame-avg delta per group switch, in log order ===")
$prev = $null
$dAtoB = New-Object System.Collections.ArrayList
$dBtoA = New-Object System.Collections.ArrayList
foreach ($w in $stamped) {
    if ($prev -and $prev.$stampProp -ne $w.$stampProp) {
        $d = $w.frameAvg - $prev.frameAvg
        Write-Host ("  {0}->{1}: {2} ms" -f $prev.$stampProp.ToUpper(), $w.$stampProp.ToUpper(), (F3 $d))
        if ($prev.$stampProp -eq $keys[0]) { [void]$dAtoB.Add($d) } else { [void]$dBtoA.Add($d) }
    }
    $prev = $w
}
function SwitchStats([double[]]$a, [string]$label) {
    if ($a.Count -eq 0) { return }
    $m = ($a | Measure-Object -Average).Average
    $sd = [math]::Sqrt((($a | ForEach-Object { ($_ - $m) * ($_ - $m) } | Measure-Object -Sum).Sum) / $a.Count)
    $se = $sd / [math]::Sqrt($a.Count)
    Write-Host ("  {0}: n={1}, mean {2} ms +/- {3} (SE)" -f $label, $a.Count, (F3 $m), (F3 $se))
}
if ($dAtoB.Count -gt 0 -and $dBtoA.Count -gt 0) {
    SwitchStats ([double[]]$dAtoB) ([string]$keys[0] + "->" + $keys[1])
    SwitchStats ([double[]]$dBtoA) ([string]$keys[1] + "->" + $keys[0])
    $mA = ($dAtoB | Measure-Object -Average).Average
    $mB = ($dBtoA | Measure-Object -Average).Average
    $seNet = [math]::Sqrt(
        ((($dAtoB | ForEach-Object { ($_ - $mA) * ($_ - $mA) } | Measure-Object -Sum).Sum / $dAtoB.Count) / $dAtoB.Count) +
        ((($dBtoA | ForEach-Object { ($_ - $mB) * ($_ - $mB) } | Measure-Object -Sum).Sum / $dBtoA.Count) / $dBtoA.Count)) / 2
    Write-Host ("  net {0} effect: {1} ms/frame +/- {2} (SE) - the group's frame-level saving" -f `
        $keys[0], (F3 (($mB - $mA) / 2)), (F3 $seNet))
}
Write-Host ""
Write-Host "(windows aggregated: $($stamped.Count); unstamped pre-auto history skipped)"

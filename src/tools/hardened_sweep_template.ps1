$ErrorActionPreference = 'Stop'
# hardened_sweep_template.ps1 - THE SAFETY HARNESS for every tree-writing
# sweep (DECOMP_CPP_MIGRATION.md sec 17.2; owner-directed 2026-12-04, after
# the 232-file null-line near-loss from an inline one-liner).
#
# THE SAFETY TEMPLATE (mandatory for every tree-writing script):
#   1. COMPILE-THEN-RUN: every regex via [regex]::new() BEFORE any file is
#      read - a bad pattern aborts at construction.
#   2. TWO-PHASE ALL-THEN-NOTHING: phase A transforms EVERY file in memory;
#      phase B validates EVERY file (null-line guard, line-count invariant);
#      phase C writes ONLY if every file validated. Any failure = ZERO
#      writes.
#   3. NULL-SAFE GUARDS: `if ($null -ne $new -and $new -cne $orig)` - a
#      null result aborts the file, never writes.
#   4. PER-FILE BACKUP before overwrite (the temp mirror).
#   5. EXPLICIT ABORT: a .NET exception inside the loop does NOT terminate
#      under $ErrorActionPreference='Stop' - count the failures and return
#      the failure verdict; the caller throws on $false.
#
# THE SCRIPTBLOCK CONTRACT: each pass scriptblock receives (string[] lines)
# and sets $script:retLines (the new string[]) + $script:retChanged (int);
# the logs go through Write-Host (the host stream - NEVER the output
# stream, which is the return channel). The keyed passes resolve their
# sites through $script:curPath.
# THE USAGE: copy this file, replace the example pass (the token swap) with
# the new sweep's passes; the harness (Transform-Tree) does the two-phase
# validate/backup/write machinery. THE PROTOCOL (sec 17.3): the
# tree-modifying sweeps run through the checked-in scripts, never inline
# one-liners.
#
# THE WORKED EXAMPLE PASS below = the foundation-migration token swap
# (the _idb -> clean-name rename), kept as the reference shape.

$root = 'C:\Users\Vasya\source\repos\efpatch\cheatdll'
$backup = "$env:TEMP\opencode\sweep_backup"
New-Item -ItemType Directory -Force -Path $backup | Out-Null

# ---- phase 0: compile every pattern UP FRONT ----
$reSwap        = [regex]::new('\b(\w+)_idb\b')
$reSkip        = [regex]::new('static_assert|declval')
$exprPart      = '[A-Za-z_][\w\.\[\]\->]*(?:\([^()]*\))*'
$castPart      = '(?:\([A-Za-z_][\w\s:<>\*]*?\*\s*\)\s*)?'
$reVfptr1      = [regex]::new("(?<E>$exprPart)->vfptr->(?<mn>\w+)\(\s*($castPart\s*)?(?<E2>$exprPart)\s*\)")
$reVfptr2      = [regex]::new("(?<E>$exprPart)->vfptr->(?<mn>\w+)\(\s*($castPart\s*)?(?<E2>$exprPart)\s*,")
$reMember      = [regex]::new("([\w\.\[\]\->]+)->master_obj->(tasks|gbg_work_rate_2|drop_site|backup_drop_site)\b")
$reMemberInit  = [regex]::new('=\s*([\w\.\[\]\->]+)->master_obj\b(?!\->)')
$reMemberG     = [regex]::new('(?<!\))([\w\.\[\]\->]+)->master_obj->(tasks|gbg_work_rate_2|drop_site|backup_drop_site)\b')
$reAlreadyCast = [regex]::new('RGE_Master_Action_Object\*\)[\w\.\[\]\->]*->master_obj->')
$reBmotion     = [regex]::new('=\s*(this_->mPathUnit->master_obj);')
$reTribeLocal  = [regex]::new('^\s*RGE_Static_Object\* target = \(RGE_Static_Object\*\)target;')
$reEu167       = [regex]::new('unit->master_obj->get_sprite2\( \(RGE_Static_Object\*\)unit\)')
Write-Host 'phase 0: all patterns compiled OK'

$script:retLines = $null
$script:retChanged = 0
$script:curPath = $null

function Transform-Tree([scriptblock]$fn, [string]$label, [switch]$LineCountInvariant) {
    $script:retLines = $null; $script:retChanged = 0
    $plan = @()
    $bad = 0
    foreach ($f in (Get-ChildItem $root -Recurse -Include *.cpp,*.h | Where-Object { $_.FullName -notmatch '\\idb\\' })) {
        $lines = [System.IO.File]::ReadAllLines($f.FullName)
        $script:curPath = $f.FullName
        $script:retLines = $null; $script:retChanged = 0
        try { & $fn $lines } catch {
            Write-Host "  EXCEPTION in $($f.Name): $($_.Exception.Message)"; $bad++; continue
        }
        $newLines = $script:retLines; $changed = $script:retChanged
        if ($null -eq $newLines) { Write-Host "  NULL result in $($f.Name)"; $bad++; continue }
        if ($newLines -contains $null) { Write-Host "  NULL LINES in $($f.Name)"; $bad++; continue }
        if ($LineCountInvariant -and $newLines.Count -ne $lines.Count) {
            Write-Host "  LINE-COUNT VIOLATION in $($f.Name)"; $bad++; continue
        }
        if ($changed -gt 0) { $plan += [pscustomobject]@{ Path = $f.FullName; Lines = $newLines; Changed = $changed } }
    }
    if ($bad -gt 0) { Write-Host "$label ABORTED: $bad file(s) failed validation - ZERO writes"; return $false }
    $written = 0; $total = 0
    foreach ($p in $plan) {
        Copy-Item $p.Path (Join-Path $backup ($p.Path -replace '[\\:]', '_')) -Force
        [IO.File]::WriteAllLines($p.Path, $p.Lines)
        $written++; $total += $p.Changed
    }
    Write-Host "$label : $written file(s) written, $total line(s) changed"
    return $true
}

# ---- 1. the token swap ----
$ok1 = Transform-Tree {
    param($lines)
    $out = New-Object System.Collections.Generic.List[string]
    $changed = 0
    foreach ($l in $lines) {
        if ($reSkip.IsMatch($l) -or -not $reSwap.IsMatch($l)) { $out.Add($l); continue }
        $out.Add($reSwap.Replace($l, '$1')); $changed++
    }
    $script:retLines = $out.ToArray(); $script:retChanged = $changed
} '1. token swap' -LineCountInvariant
if (-not $ok1) { throw 'sweep 1 failed - stopping' }


# collision_scan.ps1 - THE MECHANICAL WRITER-TARGET SCAN (the template
# step-3b tool, owner-directed 2026-12-03 after the set_terrain missed-
# collision round: the BD14-era inline one-liner scans failed silently -
# the scripted tool runs ONLY, never the inline one-liners).
#
# WHAT IT DOES:
#   1. Parses the OWNED inventory from every setHook/setHookCall target in
#      src/engine (the uncommented lines; the installer files themselves -
#      never the session notes).
#   2. Resolves every owned target address to its [proc, endp) extent via
#      the battlegrounds_x2.lst proc/endp pairs (the resolution = by the
#      ENTRY ADDRESS, not the name - the trampoline/escalation naming never
#      matters).
#   3. Extracts EVERY hex literal from EVERY patch-writer call site repo-wide
#      (the Layer-1 names + reloc + WriteProcessMemory + g_pVoobly->Write/
#      WriteJump + FUNCTION_HOOK), uncommented lines only.
#   4. Range-tests every literal against every owned range and classifies:
#      SELF     = the range's own installer hook line (benign);
#      CITATION = the hex sits in a trailing // comment (the bake-citation
#                 noise);
#      PATCH    = a live writer target inside an owned range = THE
#                 ACTIONABLE HIT (the bake owed or the retirement owed).
#
# THE VERDICT: exit 0 = zero PATCH hits; exit 1 = the actionable hits
# present (the per-hit table printed with the owning replacement name).
#
# Usage:
#   .\collision_scan.ps1 -RepoRoot <the repo root> [-Lst <the .lst path>]
#       [-ShowSelf] [-ShowCitations]
#
#   -RepoRoot      the repository root (the parent of cheatdll).
#   -Lst           the battlegrounds_x2.lst path (the default = the idb
#                  folder).
#   -ShowSelf      also print the SELF rows (the default = count only).
#   -ShowCitations also print the CITATION rows (the default = count only).

param(
    [Parameter(Mandatory)][string]$RepoRoot,
    [string]$Lst,
    [switch]$ShowSelf,
    [switch]$ShowCitations
)
$ErrorActionPreference = 'Stop'

$engineDir = Join-Path $RepoRoot 'cheatdll\src\engine'
if (-not (Test-Path $engineDir)) { throw "the engine tree not found: $engineDir" }
if (-not $Lst) { $Lst = Join-Path $RepoRoot 'cheatdll\src\idb\battlegrounds_x2.lst' }
if (-not (Test-Path $Lst)) { throw "the .lst not found: $Lst" }

# ---- the standing dispositions (the owner-ruled / documented classes) ----
# The file: <file> <0xaddress> <class-tag> [; the note]. A PATCH hit whose
# (writer file + in-range hex) matches a row prints as DISPOSITIONED.
$dispFile = Join-Path $PSScriptRoot 'collision_dispositions.txt'
$dispositions = @{}
if (Test-Path $dispFile) {
    Get-Content $dispFile | ForEach-Object {
        $t = $_.Trim()
        if ($t -match '^([A-Za-z_0-9.]+)\s+(0[xX][0-9A-Fa-f]+)\s+(\S+)') {
            $key = '{0}|{1}' -f $Matches[1], ([Convert]::ToInt64($Matches[2], 16))
            $dispositions[$key] = $Matches[3]
        }
    }
}
"disposition rows: $($dispositions.Count)"

# ---- 1. the owned inventory (the installer targets from src/engine) ----
$owned = @{}   # addr -> { names, file, line }
Get-ChildItem $engineDir -Recurse -Include *.cpp | ForEach-Object {
    $f = $_.FullName
    $lines = Get-Content $f
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -match '^\s*//') { continue }
        if ($lines[$i] -match 'setHook(?:Call)?\s*\(\s*\(void\s*\*\s*\)\s*0[xX]([0-9A-Fa-f]{6,8})\s*,\s*([A-Za-z_0-9$]+)\s*\)') {
            $addr = [Convert]::ToInt64($Matches[1], 16)
            if (-not $owned.ContainsKey($addr)) {
                $owned[$addr] = @{ names = @(); file = $f; line = $i + 1 }
            }
            $owned[$addr].names += $Matches[2]
        }
    }
}
"owned installer targets: $($owned.Count)"

# ---- 2. the .lst proc extents (one pass; keyed by the START address) ----
$procByStart = @{}
$current = $null
$lstLines = Get-Content $Lst
for ($i = 0; $i -lt $lstLines.Count; $i++) {
    $line = $lstLines[$i]
    if ($null -eq $current) {
        if ($line -match '^\.text:([0-9A-Fa-f]{8})\s+(\S+)\s+proc\s+near') {
            $current = @{
                addr = [Convert]::ToInt64($Matches[1], 16)
                name = $Matches[2]
                line = $i + 1
            }
        }
    }
    elseif ($line -match '^\.text:([0-9A-Fa-f]{8})\s+\S+\s+endp') {
        $endAddr = [Convert]::ToInt64($Matches[1], 16)
        $current.end = $endAddr
        $current.endLine = $i + 1
        $procByStart[$current.addr] = $current
        $current = $null
    }
}
".lst procs parsed: $($procByStart.Count)"

$ranges = @{}   # addr -> the range record
$unresolved = @()
foreach ($addr in $owned.Keys) {
    if ($procByStart.ContainsKey($addr)) {
        $p = $procByStart[$addr]
        $ranges[$addr] = @{
            start = $addr; end = $p.end
            name = $p.name
            srcFile = $owned[$addr].file; srcLine = $owned[$addr].line
            hookNames = $owned[$addr].names -join '/'
        }
    }
    else {
        $unresolved += "0x{0:X8} ({1}) - no .lst proc starts at this address" -f $addr, ($owned[$addr].names -join '/')
    }
}
"owned ranges resolved: $($ranges.Count); unresolved: $($unresolved.Count)"
$unresolved | ForEach-Object { "  UNRESOLVED: $_" }

# ---- 3. the writer scan over the whole cheatdll tree ----
$writerPattern = 'setHook\s*\(|setHookCall\s*\(|writeByte\s*\(|writeWord\s*\(|writeDword\s*\(|writeByteF\s*\(|writeDwordF\s*\(|writeData\s*\(|write_nop_seq\s*\(|writeNops\s*\(|reloc\s*\(|WriteProcessMemory\s*\(|g_pVoobly->Write|FUNCTION_HOOK\s*\('
$hexPattern = '0[xX][0-9A-Fa-f]{6,8}'
$files = Get-ChildItem (Join-Path $RepoRoot 'cheatdll') -Recurse -Include *.cpp, *.h

$patchHits = @()
$selfCount = 0
$citationCount = 0
$disposedCount = 0
$gatedCount = 0
$literalsTotal = 0
$writerLines = 0

foreach ($f in $files) {
    $lines = Get-Content $f.FullName
    for ($i = 0; $i -lt $lines.Count; $i++) {
        $text = $lines[$i]
        if ($text -match '^\s*//') { continue }
        if ($text -notmatch $writerPattern) { continue }
        $writerLines++
        $slashIdx = $text.IndexOf('//')
        $ms = [regex]::Matches($text, $hexPattern)
        foreach ($m in $ms) {
            $v = [Convert]::ToInt64($m.Value.Substring(2), 16)
            $literalsTotal++
            foreach ($addr in $ranges.Keys) {
                $r = $ranges[$addr]
                if ($v -ge $r.start -and $v -lt $r.end) {
                    $record = "0x{0:X8}..0x{1:X8} [{2}] <- {3}:{4}: {5}" -f `
                        $r.start, $r.end, $r.name, (Split-Path $f.Name -Leaf), ($i + 1), $text.Trim()
                    $leaf = Split-Path $f.Name -Leaf
                    $dispKey = '{0}|{1}' -f $leaf, $v
                    if ($f.FullName -eq $r.srcFile -and ($i + 1) -eq $r.srcLine) {
                        $selfCount++
                        if ($ShowSelf) { "  SELF     $record" }
                    }
                    elseif ($owned.ContainsKey($v)) {
                        $selfCount++
                        if ($ShowSelf) { "  SELF-ENT $record [the literal = an owned entry address - the re-point/reference to our hooked entry, transparent under the E9s]" }
                    }
                    elseif ($dispositions.ContainsKey($dispKey)) {
                        $disposedCount++
                        if ($ShowCitations) { "  DISPOSED $record [$($dispositions[$dispKey])]" }
                    }
                    elseif ($text -match 'if\s*\(\s*g_orig') {
                        $gatedCount++
                        if ($ShowCitations) { "  GATED    $record [the sec-14 leg-gated interior site - the ORIG leg installs, the bake carries]" }
                    }
                    elseif ($slashIdx -ge 0 -and $m.Index -gt $slashIdx) {
                        $citationCount++
                        if ($ShowCitations) { "  CITATION $record" }
                    }
                    else {
                        $patchHits += $record
                    }
                    break   # a literal matches at most one owned range
                }
            }
        }
    }
}

"writer lines scanned: $writerLines; hex literals: $literalsTotal"
"SELF hook lines: $selfCount; CITATION mentions: $citationCount; DISPOSITIONED: $disposedCount; GATED (the leg-gated interiors): $gatedCount"
"PATCH hits (the actionable): $($patchHits.Count)"
if ($patchHits.Count -gt 0) {
    $patchHits | ForEach-Object { "  PATCH    $_" }
    exit 1
}
exit 0

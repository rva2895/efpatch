# store_read_width_diff.ps1 - the (offset, width) PAIR multiset diff
# per DECOMP_TEMPLATE.md STORE-AND-READ WIDTH VERIFICATION (2026-11-28).
# Extracts every [reg+disp] memory reference with its access width from
# both the .lst original and the /Fa compiled listing, normalizes the
# offsets to decimal, and diffs the (offset, width) multisets.
# A width mismatch at a matching offset = the desync (the offset-only
# diff masks it). Per the Gather update_new round: the invented __int16
# locals for the int-typed targetID/target2ID produced 16-bit loads
# where the original reads 32-bit dwords — invisible to the
# offset-only diff.
#
# Usage:
#   .\store_read_width_diff.ps1 -Lst <battlegrounds_x2.lst> -AsmNew <compiled.fa> `
#       -AsmOrig <baseline.fa> -Proc <The_Proc_Name> [-LstStart <line>] [-LstEnd <line>]
#
# -Lst:    the battlegrounds_x2.lst path
# -AsmNew: the /Fa listing of the WRITTEN code (the compiled replacement)
# -AsmOrig: the /Fa listing of the ORIGINAL code (the pre-conversion baseline,
#           compiled from the git HEAD or the pre-conversion worktree)
# -Proc:   the mangled or unmangled PROC name to extract from both /Fa listings
# -LstStart/-LstEnd: the .lst line range for the original proc (1-based, inclusive)
#          (if omitted, the script finds the proc near by name match)
#
# The output: the per-(offset, width) multiset diff (the original extra =
# negative, the mine extra = positive), sorted by |delta| descending.
# Exit 0 = the multisets identical (the width-verified pass).
# Exit 1 = the mismatches found (the desync suspects).

param(
    [Parameter(Mandatory)][string]$Lst,
    [Parameter(Mandatory)][string]$AsmNew,
    [Parameter(Mandatory)][string]$AsmOrig,
    [Parameter(Mandatory)][string]$Proc,
    [int]$LstStart = 0,
    [int]$LstEnd = 0
)
$ErrorActionPreference = 'Stop'

# ---- the width extraction from an asm line ----
# The .lst: `mov eax, [esi+18h]` = dword; `mov ax, [esi+18h]` = word;
#           `mov bl, [esi+18h]` = byte; movzx/movsx = the SOURCE width
# The /Fa:  `mov eax, DWORD PTR [ebx+44]` = dword; `movzx eax, WORD PTR [ebx+24]` = word
function Get-AccessWidth([string]$line) {
    # the .lst form: no explicit size prefix = infer from the register
    # eax/ecx/edx/ebx/esi/edi/ebp = dword; ax/cx/dx/bx/si/di/bp = word;
    # al/cl/dl/bl/ah/ch/dh/bh = byte
    # the explicit forms: dword ptr / word ptr / byte ptr
    if ($line -match '(?i)dword\s+ptr') { return 4 }
    if ($line -match '(?i)word\s+ptr') { return 2 }
    if ($line -match '(?i)byte\s+ptr') { return 1 }
    # the x87/qword forms (no ptr prefix in some .lst renders)
    if ($line -match '(?i)qword') { return 8 }
    # the .lst register-inferred form: `mov eax, [esi+18h]` / `mov cl, [eax+1BCh]`
    # the destination register after `mov ` = the access width
    if ($line -match '\s(movzx|movsx)\s+(\w+),\s*(\w+)\s+word') { return 2 }
    if ($line -match '\s(movzx|movsx)\s+(\w+),\s*(\w+)\s+byte') { return 1 }
    if ($line -match '\s(movzx|movsx)\s+(e\w\w),') { return 4 }
    if ($line -match '\s(movzx|movsx)\s+(\w\w),') { return 2 }
    if ($line -match '\sfld\s+dword') { return 4 }
    if ($line -match '\sfld\s+qword') { return 8 }
    if ($line -match '\sfild\s+word') { return 2 }
    if ($line -match '\sfild\s+dword') { return 4 }
    if ($line -match '\sfld\s+st') { return 0 }  # the register-only, skip
    # cmp/test REG, [mem] and cmp/test [mem], REG: the mem operand's width = REG's
    # (the canAttackUnit class: `cmp BYTE PTR [ebx+13], 0` caught by the ptr
    # check above; `cmp eax, [ecx+18h]` / `cmp ax, [edx+18h]` land here)
    if ($line -match '\s(cmp|test)\s+(e[a-z]{2}x?),\s*\[') { return 4 }
    if ($line -match '\s(cmp|test)\s+([a-d][xh]|[s d]i|[sd]i|bp),\s*\[') { if ($Matches[2] -match '^[a-d][lh]$') { return 1 } else { return 2 } }
    if ($line -match '\s(cmp|test)\s+\[,\s*(e[a-z]{2}x?)') { return 4 }
    # the cmp/test mem-FIRST forms: `cmp [eax+9E0h], ebp` (no ptr prefix) -
    # the width = the register operand (the Gather quick_build class)
    if ($line -match '\s(cmp|test)\s*\[.*,\s*(e[a-z]{2})\s*,?\s*') { return 4 }
    if ($line -match '\s(cmp|test)\s*\[.*,\s*([a-d][xhl]|[sd][il])\s*,?\s*') { if ($Matches[2] -match '^[a-d][lh]$') { return 1 } else { return 2 } }
    # the mem-FIRST store/register forms: `mov [esi+5Eh], al` / `mov [eax+edx*4], ecx`
    # the width = the SOURCE register
    if ($line -match '\smov\s*\[.*,\s*(e[a-z]{2})\s*$') { return 4 }
    if ($line -match '\smov\s*\[.*,\s*([a-d][xhl]|[sd][il])\s*$') {
        $r = $Matches[1]
        if ($r -match '^[a-d][lh]$') { return 1 }
        return 2
    }
    # the generic mov: infer from the destination register
    if ($line -match '\smov\s+(e[a-z]{2})\s*,\s*\[') { return 4 }
    if ($line -match '\smov\s+([a-z]{2})\s*,\s*\[') {
        $r = $Matches[1]
        if ($r -match '^[a-d][lh]$') { return 1 }   # al/ah/bl/bh/cl/ch/dl/dh
        if ($r -match '^[a-d]x$|^s[ij]$|^d[ij]$|^bp$') { return 2 }
        return 4
    }
    return 0  # not a width-extractable reference
}

# ---- extract the (offset, width) multiset from a set of lines ----
function Get-OffWidthMultiset([string[]]$lines, [string]$label) {
    $m = @{}
    foreach ($l in $lines) {
        # skip the non-instruction lines; the whitelist extended per the
        # canAttackUnit round: cmp/test (the count-read class), the x87
        # store/compare forms (fst/fstp/fistp/fadd/fsub/fmul/fdiv + the P
        # forms), the SSE scalar forms (movss/mulss/addss/subss/divss/
        # sqrtss), push/call through [mem] (the vtbl-slot dispatches), the
        # integer arith on memory (add/sub/and/or/xor/inc/dec)
        if ($l -notmatch '\[e[a-z]{2}') { continue }
        if ($l -notmatch '\s(mov|movzx|movsx|movsxd|cmp|test|add|sub|and|or|xor|inc|dec|push|call|fld|fst|fstp|fistp|fild|fcom|fcomp|fadd|fsub|fmul|fdiv|fiadd|fisub|fimul|fidiv|faddp|fsubp|fmulp|fdivp|fsubr|fdivr|comiss|comisd|ucomiss|ucomisd|movss|movsd|mulss|mulsd|addss|addsd|subss|subsd|divss|divsd|sqrtss|sqrtsd)\s') { continue }
        # the esp-relative scratch ([esp+NN]/[esp+NN+var]): excluded per the
        # store-and-read rule (the frame scratch, not the object body)
        if ($l -match '\[esp') { continue }
        # the scaled-index forms: [eax+ebx*4] - the registers dropped, the
        # key = the scale (the Object_List-walk class)
        foreach ($mm in [regex]::Matches($l, '\[e[a-z]{2}\+e[a-z]{2}\*(2|4|8)\]')) {
            $w = Get-AccessWidth $l
            if ($w -le 0) { continue }
            $k = "IDX*$($mm.Groups[1].Value)($($w)B)"
            $m[$k] = 1 + [int]$m[$k]
        }
        # the base+index+disp forms: [esi+ecx+0Dh] / [eax+ebx*4+24] - the
        # DISP is the object-body offset (the index = the stride multiplier),
        # keyed like the flat form so it joins the constant-folded /Fa reads
        foreach ($mm in [regex]::Matches($l, '\[e[a-z]{2}\+e[a-z]{2}\*(2|4|8)\+(0x[0-9A-Fa-f]+|[0-9A-Fa-f]+h?)\]|\[e[a-z]{2}\+e[a-z]{2}\+(0x[0-9A-Fa-f]+|[0-9A-Fa-f]+h?)\]')) {
            $raw = if ($mm.Groups[2].Value -ne '') { $mm.Groups[2].Value } else { $mm.Groups[3].Value }
            $dec = if ($raw -match 'h$') { [Convert]::ToInt32($raw.TrimEnd('h'), 16) }
                   elseif ($raw -match '^0x') { [Convert]::ToInt32($raw.Substring(2), 16) }
                   else { [int]$raw }
            if ($dec -lt 2) { continue }
            $w = Get-AccessWidth $l
            if ($w -le 0) { continue }
            $k = "0x{0:X}({1}B)" -f $dec, $w
            $m[$k] = 1 + [int]$m[$k]
        }
        # extract ALL [reg+disp] with the width
        # the .lst: [esi+18h] / [eax+1BCh] / [edx+8Ch] - hex with 'h'
        # the /Fa:  [ebx+44] - decimal
        foreach ($mm in [regex]::Matches($l, '\[e[a-z]{2}\+(0x[0-9A-Fa-f]+|[0-9A-Fa-f]+h?)\]')) {
            $raw = $mm.Groups[1].Value
            $dec = if ($raw -match 'h$') { [Convert]::ToInt32($raw.TrimEnd('h'), 16) }
                   elseif ($raw -match '^0x') { [Convert]::ToInt32($raw.Substring(2), 16) }
                   else { [int]$raw }
            # skip the small offsets that = the esp-relative locals (the scratch)
            if ($dec -lt 2) { continue }
            $w = Get-AccessWidth $l
            if ($w -le 0) { continue }
            $k = "0x{0:X}({1}B)" -f $dec, $w
            $m[$k] = 1 + [int]$m[$k]
        }
    }
    return $m
}

# ---- the .lst original range ----
$ll = [IO.File]::ReadAllLines($Lst)
if ($LstStart -gt 0 -and $LstEnd -gt 0) {
    $origLines = $ll[($LstStart - 1)..($LstEnd - 1)]
} else {
    # auto-find: the proc name match
    $procRe = [regex]('^\.text:[0-9A-F]{8}\s+\S*' + [regex]::Escape($Proc.Split('@')[0].Split('__')[-1]) + '.*proc')
    $start = -1; $end = -1
    for ($i = 0; $i -lt $ll.Length; $i++) {
        if ($start -lt 0 -and $procRe.Match($ll[$i]).Success) { $start = $i }
        elseif ($start -ge 0 -and $ll[$i] -match 'endp') { $end = $i; break }
    }
    if ($start -lt 0 -or $end -lt 0) { Write-Error "the proc '$Proc' not found in the .lst"; exit 2 }
    $origLines = $ll[$start..$end]
}
"the .lst original lines: $($origLines.Count)"

# ---- the /Fa listings: extract the PROC ranges ----
function Get-ProcRange([string[]]$lines, [string]$procName) {
    # the mangled-PROC line only: starts with '?', contains the name, and
    # the PROC token as a WORD (the case-SENSITIVE anchor - the pre-fix
    # unanchored form matched the PUBLIC lines of the proc-named functions
    # (processRetryableOrder etc.) and landed on the wrong range)
    $procRe = [regex]('^\?' + [regex]::Escape($procName) + '.*\bPROC\b')
    $s = -1; $e = -1
    for ($i = 0; $i -lt $lines.Length; $i++) {
        if ($s -lt 0 -and $procRe.Match($lines[$i]).Success) { $s = $i }
        elseif ($s -ge 0 -and $lines[$i] -match 'ENDP') { $e = $i; break }
    }
    if ($s -lt 0 -or $e -lt 0) { Write-Error "the PROC '$procName' not found in the listing"; exit 2 }
    return $lines[$s..$e]
}
$alNew = [IO.File]::ReadAllLines($AsmNew)
$alOrig = [IO.File]::ReadAllLines($AsmOrig)
$faNew = Get-ProcRange $alNew $Proc
$faOrig = Get-ProcRange $alOrig $Proc
"the /Fa: new $($faNew.Count) lines, orig $($faOrig.Count) lines"

# ---- the multisets ----
$mOrigLst = Get-OffWidthMultiset $origLines 'the .lst original'
$mFaOrig = Get-OffWidthMultiset $faOrig 'the /Fa baseline'
$mFaNew = Get-OffWidthMultiset $faNew 'the /Fa new'

"the .lst (offset,width): $($mOrigLst.Count) distinct"
"the /Fa orig (offset,width): $($mFaOrig.Count) distinct"
"the /Fa new (offset,width): $($mFaNew.Count) distinct"

# ---- diff 1: the .lst original vs the /Fa baseline (the compile fidelity) ----
# The classification (the tuner semantics, 2026-11-30):
#   CRITICAL  = the same offset accessed at DIFFERENT widths (the invented-
#               truncation class; the Gather targetID/i16 case)
#   SUSPICIOUS= the offset present on ONE side only (the wrong-field class;
#               the canAttackUnit ObjectDeleteLock@15 vs TileObject_Count@13
#               case: two one-sided offsets, the exact signature)
#   BENIGN-CSE= the count delta at a matching (offset,width) - a pure load
#               the compiler deduplicated (the canAttackUnit world_x/y
#               fld-twice vs xmm2-reuse case)
function Parse-Key([string]$k) {
    if ($k -match '^0x([0-9A-F]+)\((\d+)B\)$') { return [pscustomobject]@{ off = [Convert]::ToInt32($Matches[1], 16); w = [int]$Matches[2] } }
    return $null
}
function Diff-Multisets($mA, $mB, [string]$labelA, [string]$labelB) {
    $crit = 0; $sus = 0; $benign = 0; $details = @()
    # rebuild: offset -> width -> [countA, countB]
    $table = @{}
    foreach ($k in ($mA.Keys + $mB.Keys | Sort-Object -Unique)) {
        $p = Parse-Key $k
        if ($null -eq $p) { continue }
        if (-not $table.ContainsKey($p.off)) { $table[$p.off] = @{} }
        if (-not $table[$p.off].ContainsKey($p.w)) { $table[$p.off][$p.w] = @(0, 0) }
        $pair = $table[$p.off][$p.w]
        $cA = 0; $cB = 0
        if ($mA[$k]) { $cA = [int]$mA[$k] }
        if ($mB[$k]) { $cB = [int]$mB[$k] }
        $pair[0] += $cA
        $pair[1] += $cB
        $table[$p.off][$p.w] = $pair
    }
    foreach ($off in ($table.Keys | Sort-Object)) {
        $widthsA = @($table[$off].Keys | Where-Object { $table[$off][$_][0] -gt 0 })
        $widthsB = @($table[$off].Keys | Where-Object { $table[$off][$_][1] -gt 0 })
        $wMatch = (($widthsA | Sort-Object) -join ',') -eq (($widthsB | Sort-Object) -join ',')
        if (-not $wMatch) {
            if ($widthsA.Count -eq 0 -or $widthsB.Count -eq 0) {
                # the offset present on ONE side only = the wrong-field /
                # lost-access class (the canAttackUnit +13-vs-+15 signature)
                $sus++
                $wa = if ($widthsA.Count) { ($widthsA | Sort-Object) -join '/' } else { '-' }
                $wb = if ($widthsB.Count) { ($widthsB | Sort-Object) -join '/' } else { '-' }
                $details += "  SUSPICIOUS 0x{0:X}: {1}={{{2}}} vs {3}={{{4}}}" -f $off, $labelA, $wa, $labelB, $wb
            }
            else {
                # the same offset at different widths = the truncation class
                $crit++
                $wa = if ($widthsA.Count) { ($widthsA | Sort-Object) -join '/' } else { '-' }
                $wb = if ($widthsB.Count) { ($widthsB | Sort-Object) -join '/' } else { '-' }
                $details += "  CRITICAL 0x{0:X}: widths {1}={{{2}}} vs {3}={{{4}}}" -f $off, $labelA, $wa, $labelB, $wb
            }
            continue
        }
        $countDelta = $false
        foreach ($w in $widthsA) {
            $pair = $table[$off][$w]
            if ($pair[0] -ne $pair[1]) { $countDelta = $true }
        }
        if ($countDelta) {
            $benign++
            foreach ($w in $widthsA) { $pair = $table[$off][$w]; if ($pair[0] -ne $pair[1]) { $details += "  benign-CSE 0x{0:X}({1}B): {2}={3} vs {4}={5}" -f $off, $w, $labelA, $pair[0], $labelB, $pair[1] } }
        }
    }
    return [pscustomobject]@{ crit = $crit; sus = $sus; benign = $benign; details = $details }
}
"=== DIFF 1: the .lst original vs the /Fa baseline (the compile-fidelity check) ==="
$r1 = Diff-Multisets $mOrigLst $mFaOrig 'lst' 'fa_orig'
$r1.details
"DIFF 1: critical=$($r1.crit) suspicious=$($r1.sus) benign-CSE=$($r1.benign)"

# ---- diff 2: the /Fa baseline vs the /Fa new (the conversion-fidelity check) ----
"=== DIFF 2: the /Fa baseline vs the /Fa new (the conversion-fidelity check) ==="
$r2 = Diff-Multisets $mFaOrig $mFaNew 'fa_orig' 'fa_new'
$r2.details
"DIFF 2: critical=$($r2.crit) suspicious=$($r2.sus) benign-CSE=$($r2.benign)"

if ($r1.crit -gt 0 -or $r2.crit -gt 0 -or $r1.sus -gt 0 -or $r2.sus -gt 0) { exit 1 }
"WIDTH-VERIFIED PASS"


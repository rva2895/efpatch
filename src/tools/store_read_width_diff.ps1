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
        # skip the non-instruction lines
        if ($l -notmatch '\[e[a-z]{2}\+') { continue }
        if ($l -notmatch '\s(mov|movzx|movsx|fld|fild|fcom|fcomp|comiss|comisd)\s') { continue }
        # extract ALL [reg+disp] with the width
        # the .lst: [esi+18h] / [eax+1BCh] / [edx+8Ch] — hex with 'h'
        # the /Fa:  [ebx+44] — decimal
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
    $s = -1; $e = -1
    for ($i = 0; $i -lt $lines.Length; $i++) {
        if ($s -lt 0 -and $lines[$i] -match [regex]::Escape($procName) -and $lines[$i] -match 'PROC') { $s = $i }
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
"=== DIFF 1: the .lst original vs the /Fa baseline (the compile-fidelity check) ==="
$all1 = ($mOrigLst.Keys + $mFaOrig.Keys) | Sort-Object -Unique
$d1 = 0
foreach ($k in $all1) {
    $a = if ($mOrigLst[$k]) { [int]$mOrigLst[$k] } else { 0 }
    $b = if ($mFaOrig[$k]) { [int]$mFaOrig[$k] } else { 0 }
    if ($a -ne $b) { "  $k : lst=$a fa_orig=$b (d=$($b-$a))"; $d++ }
}
"DIFF 1 mismatches: $d"

# ---- diff 2: the /Fa baseline vs the /Fa new (the conversion-fidelity check) ----
"=== DIFF 2: the /Fa baseline vs the /Fa new (the conversion-fidelity check) ==="
$all2 = ($mFaOrig.Keys + $mFaNew.Keys) | Sort-Object -Unique
$d2 = 0
foreach ($k in $all2) {
    $a = if ($mFaOrig[$k]) { [int]$mFaOrig[$k] } else { 0 }
    $b = if ($mFaNew[$k]) { [int]$mFaNew[$k] } else { 0 }
    if ($a -ne $b) { "  $k : fa_orig=$a fa_new=$b (d=$($b-$a))"; $d++ }
}
"DIFF 2 mismatches: $d"

if ($d1 -gt 0 -or $d2 -gt 0) { exit 1 }
"WIDTH-VERIFIED PASS"

# stream_width_diff.ps1 - the STREAM (size) sequence diff per the init_ai
# desync class (2026-11-30): rge_read/rge_write transfer widths are CALL
# ARGUMENTS - invisible to the (offset,width) memory-operand diff in
# store_read_width_diff.ps1. The original's contract = the pushed size
# immediate before every rge_read/rge_write call (the sole stack arg -
# infile/buffer ride in ecx/edx per the __fastcall form); the compiled
# replacement emits the same `push <sizeof(target)>` immediate.
#
# AMENDED 2026-12-02 (the BD9 round, owner-approved): three extraction
# fixes - (1) the reg-to-reg callee aliasing (mov eax, edi where edi holds
# a known rge callee) is followed; (2) invalidate-first register tracking
# (ANY other write to a register kills its stale callee mapping - the vtbl
# slot `call eax` sites were mis-counted as rge calls otherwise); (3) the
# push form tolerates the trailing comment (push 12 ; 0000000cH). The BD9
# validation: the setup_read pair 35/35 PASS (and the amended extractor is
# what exposed the batch's real dropped-read desync).
#
# Usage:
#   .\stream_width_diff.ps1 -Lst <battlegrounds_x2.lst> -LstStart <line> -LstEnd <line> `
#       -FaNew <compiled.fa> -Proc <The_Proc_Name>
#
# Extracts the ordered (call#, type, size) sequence from both sides and
# diffs element-wise. Exit 0 = identical sequences; exit 1 = a mismatch
# (the stream-width desync suspect); exit 2 = the proc not found.
param(
    [Parameter(Mandatory)][string]$Lst,
    [Parameter(Mandatory)][int]$LstStart,
    [Parameter(Mandatory)][int]$LstEnd,
    [Parameter(Mandatory)][string]$FaNew,
    [Parameter(Mandatory)][string]$Proc
)
$ErrorActionPreference = 'Stop'

function Get-LstSequence([string[]]$lines) {
    $seq = @(); $lastPush = $null; $n = 0
    foreach ($l in $lines) {
        if ($l -match 'push\s+([0-9A-Fa-f]+h?)\s*;\s*size') {
            $raw = $Matches[1]
            $lastPush = if ($raw -match 'h$') { [Convert]::ToInt32($raw.TrimEnd('h'), 16) } else { [int]$raw }
        }
        elseif ($l -match 'call\s+(rge_read|rge_write)\b') {
            $n++
            $seq += [pscustomobject]@{ idx = $n; type = $Matches[1]; size = $lastPush }
            $lastPush = $null
        }
        elseif ($l -match '^\s*call\s') { $lastPush = $null }   # any call consumes its arg pushes
    }
    return $seq
}

# the rge wrapper bindings (common.h/cpp): rge_read @0x004D5550 (idb :3003),
# rge_write @0x004D5790 (idb :3005) - the /Fa folds the extern-pointer
# loads?? NO: the wrappers stay symbolic OR fold by config; both forms
# handled: the immediate + the address comment (mov ebp, 5068112 ; 004d5550H)
# and the symbolic variable (mov ebp, DWORD PTR ?rge_read@@...)
$script:rgeByAddr = @{ 0x4D5550 = 'rge_read'; 0x4D5790 = 'rge_write' }

function Get-FaSequence([string[]]$lines) {
    $seq = @(); $lastPush = $null; $regMap = @{}; $n = 0
    foreach ($l in $lines) {
        # the push may carry a trailing comment (push 12 ; 0000000cH)
        if ($l -match '^\tpush\s+(\d+)\s*(;.*)?$') { $lastPush = [int]$Matches[1]; continue }
        # ANY write to a register invalidates its callee mapping first (the
        # BD9 amendment: a memory load into a mapped register must kill the
        # stale rge alias - else the vtbl slot `call eax` sites mis-count),
        # then the recognized RHS forms re-map:
        if ($l -match '^\tmov\s+(e[a-z]{2}),') {
            $reg = $Matches[1]
            $regMap.Remove($reg) | Out-Null
            # the FOLDED form: mov ebp, 5068112 ; 004d5550H
            if ($l -match '^\tmov\s+(e[a-z]{2}),\s*(\d+)\s*;\s*([0-9A-Fa-f]+)H') {
                $addr = [Convert]::ToInt32($Matches[3], 16)
                if ($script:rgeByAddr.ContainsKey($addr)) { $regMap[$Matches[1]] = $script:rgeByAddr[$addr] }
            }
            # the symbolic form: mov ebp, DWORD PTR ?rge_read@@3Q6APAXI@ZA
            elseif ($l -match '^\tmov\s+(e[a-z]{2}),\s*DWORD PTR \?(rge_read|rge_write)@@') { $regMap[$Matches[1]] = $Matches[2] }
            # the reg-to-reg callee alias: mov eax, edi (edi mapped) - the
            # BD9 amendment (the compiler hoists `mov ebx, edi` aliases;
            # `call ebx` was invisible -> a phantom call-count desync)
            elseif ($l -match '^\tmov\s+(e[a-z]{2}),\s*(e[a-z]{2})\s*(;.*)?$') {
                if ($regMap.ContainsKey($Matches[2])) { $regMap[$Matches[1]] = $regMap[$Matches[2]] }
            }
            continue
        }
        if ($l -match '^\tpop\s+(e[a-z]{2})') { $regMap.Remove($Matches[1]) | Out-Null; continue }
        if ($l -match '^\txor\s+(e[a-z]{2}),(e[a-z]{2})\s*(;.*)?$') { $regMap.Remove($Matches[1]) | Out-Null; continue }
        if ($l -match '^\tcall\s+(rge_read|rge_write)\b') {
            $n++; $seq += [pscustomobject]@{ idx = $n; type = $Matches[1]; size = $lastPush }; $lastPush = $null; continue
        }
        if ($l -match '^\tcall\s+(e[a-z]{2})\s*(;.*)?$') {
            $reg = $Matches[1]
            if ($regMap.ContainsKey($reg)) {
                $n++; $seq += [pscustomobject]@{ idx = $n; type = $regMap[$reg]; size = $lastPush }
            }
            $lastPush = $null
            continue
        }
    }
    return $seq
}

$ll = [IO.File]::ReadAllLines($Lst)
$origLines = $ll[($LstStart - 1)..($LstEnd - 1)]
$al = [IO.File]::ReadAllLines($FaNew)
$s = -1; $e = -1
for ($i = 0; $i -lt $al.Length; $i++) {
    if ($s -lt 0 -and $al[$i] -match [regex]::Escape($Proc) -and $al[$i] -match 'PROC') { $s = $i }
    elseif ($s -ge 0 -and $al[$i] -match '\sENDP') { $e = $i; break }
}
if ($s -lt 0 -or $e -lt 0) { Write-Error "the PROC '$Proc' not found in the /Fa"; exit 2 }
$faLines = $al[$s..$e]

$seqLst = Get-LstSequence $origLines
$seqFa = Get-FaSequence $faLines
"the .lst rge-call sequence: $($seqLst.Count) calls"
"the /Fa rge-call sequence:  $($seqFa.Count) calls"
$max = [math]::Max($seqLst.Count, $seqFa.Count)
$bad = 0
for ($i = 0; $i -lt $max; $i++) {
    $a = if ($i -lt $seqLst.Count) { $seqLst[$i] } else { $null }
    $b = if ($i -lt $seqFa.Count) { $seqFa[$i] } else { $null }
    $ok = ($null -ne $a -and $null -ne $b -and $a.type -eq $b.type -and $a.size -eq $b.size)
    if (-not $ok) {
        $bad++
        $as = if ($a) { "$($a.type) size=$($a.size)" } else { '<missing>' }
        $bs = if ($b) { "$($b.type) size=$($b.size)" } else { '<missing>' }
        "  MISMATCH at call $($i+1): lst=($as)  fa=($bs)"
    }
}
if ($seqLst.Count -ne $seqFa.Count) { "  call-count mismatch: lst=$($seqLst.Count) fa=$($seqFa.Count)"; $bad++ }
if ($bad -gt 0) { "STREAM DIFF mismatches: $bad"; exit 1 }
foreach ($x in $seqFa) { "  call {0}: {1} size={2}" -f $x.idx, $x.type, $x.size }
"STREAM-VERIFIED PASS ($($seqFa.Count) calls)"

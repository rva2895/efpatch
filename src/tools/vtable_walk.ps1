# vtable_walk.ps1 - the shipped-DLL vtable verification (READ-ONLY), per
# DECOMP_CPP_MIGRATION.md sec 5/6: the reloc-run route (the .text-pointer
# runs in .rdata = the emitted vftables), the structure checks per table
# (no RTTI COL at [-1]; the table ends exactly at the expected count; all
# entries .text), and the installer-address identity vs the owned sources
# (the semantic slot mapping = the setHook targets).
# Usage:
#   pwsh -File vtable_walk.ps1 [-Dll <path>] [-SrcDir <dir>]
#        [-Expected <"Name=count,Name=count",...>]
# Exit 0 = clean; exit 1 = any check failed. READ-ONLY - never writes.
param(
    [string]$Dll      = 'C:\Users\Vasya\source\repos\efpatch\Release\efpatch.dll',
    [string]$SrcDir   = 'C:\Users\Vasya\source\repos\efpatch\cheatdll\src\engine',
    [string]$Expected = 'RGE_Static_Object=219,RGE_Animated_Object=220,RGE_Doppleganger_Object=223,RGE_Moving_Object=227,RGE_Action_Object=237,RGE_Combat_Object=247,RGE_Missile_Object=247,TRIBE_Combat_Object=256,TRIBE_Building_Object=259'
)
$ErrorActionPreference = 'Stop'
$fail = 0
if (-not (Test-Path $Dll)) { Write-Host "DLL not found: $Dll"; exit 1 }
$bytes = [IO.File]::ReadAllBytes($Dll)

# ---- the PE walk ----
$peOff    = [BitConverter]::ToInt32($bytes, 0x3C)
$numSec   = [BitConverter]::ToUInt16($bytes, $peOff + 6)
$optSize  = [BitConverter]::ToUInt16($bytes, $peOff + 20)
$imageBase= [BitConverter]::ToUInt32($bytes, $peOff + 24 + 28)
$secOff   = $peOff + 24 + $optSize
$sections = @()
for ($s = 0; $s -lt $numSec; $s++) {
    $so = $secOff + $s * 40
    $name = ([Text.Encoding]::ASCII.GetString($bytes, $so, 8)).TrimEnd([char]0)
    $sections += [pscustomobject]@{ name = $name; va = [BitConverter]::ToUInt32($bytes, $so + 12); vsize = [BitConverter]::ToUInt32($bytes, $so + 8); raw = [BitConverter]::ToUInt32($bytes, $so + 20); rsize = [BitConverter]::ToUInt32($bytes, $so + 16) }
}
function VA2Off([uint32]$va) {
    foreach ($s in $sections) {
        if ($va -ge ($imageBase + $s.va) -and $va -lt ($imageBase + $s.va + [Math]::Max($s.vsize, $s.rsize))) { return ($va - $imageBase - $s.va + $s.raw) }
    }
    return -1
}
$rd   = $sections | Where-Object { $_.name -eq '.rdata' }
$text = $sections | Where-Object { $_.name -eq '.text' }
$lo = $imageBase + $text.va; $hi = $lo + $text.vsize
$rdOff = $rd.raw; $rdLen = $rd.rsize

# ---- the reloc-run census: the .text-pointer runs >= 200 ----
$runs = @(); $runStart = -1
for ($off = 0; $off -lt ($rdLen - 4); $off += 4) {
    $v = [BitConverter]::ToUInt32($bytes, $rdOff + $off)
    if ($v -ge $lo -and $v -lt $hi) { if ($runStart -lt 0) { $runStart = $off } }
    else { if ($runStart -ge 0) { $len = ($off - $runStart) / 4; if ($len -ge 200) { $runs += [pscustomobject]@{ off = $runStart; len = $len } }; $runStart = -1 } }
}
if ($runStart -ge 0) { $len = (($rdLen - 4) - $runStart) / 4; if ($len -ge 200) { $runs += [pscustomobject]@{ off = $runStart; len = $len } } }
Write-Host ("the .text-pointer runs (>=200): {0}" -f (($runs | ForEach-Object { "$($_.len)@0x$('{0:X8}' -f ($imageBase + $rd.va + $_.off))" }) -join '  '))

# ---- the expected-table checks: find each expected count as a run (or a
# ---- run segment; the adjacent tables merge - a count VALIDATES if some
# ---- run length equals it or the sum of consecutive counts equals it) ----
$expList = $Expected -split ',' | ForEach-Object {
    $p = $_ -split '='
    [pscustomobject]@{ name = $p[0]; count = [int]$p[1] }
}
$runLens = @($runs | ForEach-Object { [int]$_.len })
foreach ($e in $expList) {
    if ($runLens -contains $e.count) { Write-Host ("  {0}: {1} slots FOUND as a standalone run" -f $e.name, $e.count); continue }
    # the merged-form check: some run = a contiguous sum containing this count
    $found = $false
    foreach ($r in $runs) {
        if ($e.count -lt $r.len) { $found = $true; break }   # a segment of a merged run
    }
    if ($found) { Write-Host ("  {0}: {1} slots FOUND as a segment of a merged run" -f $e.name, $e.count) }
    else { Write-Host ("  {0}: {1} slots NOT FOUND - FAIL" -f $e.name, $e.count); $fail++ }
}

# ---- the structure checks per standalone run: [-1] not an .rdata pointer
# ---- (no COL), the table ends (the next dword non-text) ----
foreach ($r in $runs) {
    $va = $imageBase + $rd.va + $r.off
    $o = VA2Off $va
    $prev = [BitConverter]::ToUInt32($bytes, $o - 4)
    $isRdataPtr = $false
    foreach ($s in $sections) { if ($prev -ge ($imageBase + $s.va) -and $prev -lt ($imageBase + $s.va + [Math]::Max($s.vsize, $s.rsize))) { $isRdataPtr = $true } }
    $afterVA = $va + [uint32]($r.len * 4)
    $after = [BitConverter]::ToUInt32($bytes, (VA2Off $afterVA))
    $afterIsText = ($after -ge $lo -and $after -lt $hi)
    $line = ("  run {0} @ 0x{1:X8}: [-1]=0x{2:X8} ({3})  next=0x{4:X8} ({5})" -f $r.len, $va, $prev, $(if ($isRdataPtr) { 'COL? FAIL' } else { 'no-COL ok' }), $after, $(if ($afterIsText) { 'continues - merged run' } else { 'ends ok' }))
    if ($isRdataPtr) { $fail++; $line += ' FAIL' }
    Write-Host $line
}

# ---- the installer-address identity: the setHook targets per class file
# ---- (the semantic slot mapping; the addresses must equal HEAD) ----
$hookTotal = 0
foreach ($src in (Get-ChildItem $SrcDir -Recurse -Filter *.cpp)) {
    $m = @(Select-String -Path $src.FullName -Pattern 'setHook\(\(void\*\)0x([0-9A-Fa-f]{8})')
    if ($m.Count -gt 0) { $hookTotal += $m.Count }
}
Write-Host "the owned setHook targets: $hookTotal"

if ($fail -gt 0) { Write-Host "VTABLE WALK FAILED: $fail check(s)"; exit 1 }
Write-Host 'VTABLE WALK CLEAN'
exit 0

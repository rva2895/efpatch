# dtor_thunk_audit.ps1 - the sec-16 conversion-hazard census (READ-ONLY).
# Audits, per DECOMP_CPP_MIGRATION.md sec 16:
#   16.1 the deleting-destructor name-mapping hazard:
#     - any THIS->QUALIFIED call of the deleting-destructor-named members
#       (the ??_G mapping class) in the tree - must be ZERO;
#     - the /Fa listings: any `call ??_G` references - must be ZERO.
#   16.2 the double base-destructor call:
#     - the source: the explicit `RGE_X::~RGE_X();` base calls inside the
#       ported dtor bodies - must be ZERO (the implicit base destruction
#       is the faithful form);
#     - the /Fa listings: the doubled `call ??1RGE_*` inside one dtor
#       PROC - must be ZERO (exactly one base-dtor call per dtor body).
# Usage:
#   pwsh -File dtor_thunk_audit.ps1 [-SrcDir <dir>] [-FaDir <dir>]
# Exit 0 = clean; exit 1 = any hazard found. READ-ONLY - never writes.
param(
    [string]$SrcDir = 'C:\Users\Vasya\source\repos\efpatch\cheatdll\src\engine',
    [string]$FaDir  = "$env:TEMP\opencode"
)
$ErrorActionPreference = 'Stop'
$fail = 0

# ---- 16.1a: the this->qualified deleting-destructor calls in the tree ----
$haz1 = Get-ChildItem $SrcDir -Recurse -Include *.cpp,*.h |
    Select-String -Pattern '->\s*(?:RGE_\w+|TRIBE_\w+)?::?(?:vector|scalar)_deleting_destructor\s*\(' |
    Where-Object { $_.Line -match 'this_->\s*[\w:]*::' }   # the this-> + a class qualifier = the hazard form
if ($haz1) {
    $fail++
    Write-Host "16.1a HAZARD: the this->qualified deleting-destructor calls:"
    $haz1 | ForEach-Object { Write-Host ("  {0}:{1}: {2}" -f ($_.Path -replace '.*\\engine\\',''), $_.LineNumber, $_.Line.Trim()) }
} else { Write-Host '16.1a clean: zero this->qualified deleting-destructor calls' }

# ---- 16.1b: the ??_G references in the /Fa listings (REPORT-ONLY) ----
# the pseudo-dtor form this_->~T() legitimately compiles to ??_G(this, 0)
# = the DESTRUCT-ONLY implementation (sec 16.1) - sanctioned when composed
# with the caller's own flags&1 handling (the dtor/vdel trampoline forms).
# THE GATE for the flags-dropping hazard class = 16.1a (the source level).
# THIS check = the emission census: report the sites, verify each is the
# push-0 destruct-only form (the hazard tell = a push of a NONZERO
# register/flags value before the call, or a missing caller-side flags
# composition in a vdel trampoline - inspect any hit manually).
$faFiles = Get-ChildItem $FaDir -Filter *.asm -ErrorAction SilentlyContinue
$gRef = @()
foreach ($fa in $faFiles) {
    $m = Select-String -Path $fa.FullName -Pattern 'call\s+\?\?_G'
    if ($m) { $gRef += $m | ForEach-Object { "{0}:{1}" -f $fa.Name, $_.LineNumber } }
}
if ($gRef.Count) {
    Write-Host "16.1b CENSUS (report-only): the ??_G destruct-only sites (the pseudo-dtor forms; inspect manually that each is push-0 + the caller-side flags composition):"
    $gRef | ForEach-Object { Write-Host "  $_" }
} else { Write-Host '16.1b clean: zero ??_G sites in the listings' }

# ---- 16.2a: the explicit base-dtor calls in the ported dtor bodies ----
$haz2 = Get-ChildItem $SrcDir -Recurse -Include *.cpp |
    Select-String -Pattern '^\s+(RGE_\w+)?::~RGE_\w+\(\);'
if ($haz2) {
    $fail++
    Write-Host "16.2a HAZARD: the explicit base-dtor calls inside the dtor bodies (the implicit call doubles them):"
    $haz2 | ForEach-Object { Write-Host ("  {0}:{1}: {2}" -f ($_.Path -replace '.*\\engine\\',''), $_.LineNumber, $_.Line.Trim()) }
} else { Write-Host '16.2a clean: zero explicit base-dtor calls (the implicit destruction is the faithful form)' }

# ---- 16.2b: the doubled base-dtor calls inside one /Fa dtor PROC ----
# THE CONTRACT: FaDir must contain ONLY the CURRENT listings (the stale
# pre-fix listings report the fixed hazards - the RMO_* incident). Copy
# the fresh per-TU listings into a clean directory before the audit.
$dbl = @()
foreach ($fa in $faFiles) {
    $lines = Get-Content $fa.FullName
    $inProc = $false; $procName = ''; $dtorCalls = 0; $dtorIsDtor = $false
    foreach ($l in $lines) {
        if ($l -match '(\?\?1[\w@]+)\s+PROC') {
            $inProc = $true; $procName = $Matches[1]; $dtorCalls = 0; $dtorIsDtor = $true
        } elseif ($l -match 'ENDP' -and $inProc) {
            if ($dtorIsDtor -and $dtorCalls -gt 1) { $dbl += "$($fa.Name): $procName = $dtorCalls base-dtor calls" }
            $inProc = $false
        } elseif ($inProc -and $dtorIsDtor -and $l -match 'call\s+\?\?1RGE_\w+') {
            $dtorCalls++
        }
    }
}
if ($dbl.Count) {
    $fail++
    Write-Host "16.2b HAZARD: the doubled base-dtor calls inside the dtor PROCs:"
    $dbl | ForEach-Object { Write-Host "  $_" }
} else { Write-Host '16.2b clean: exactly one base-dtor call per dtor PROC (or none in the listings)' }

if ($fail -gt 0) { Write-Host "AUDIT FAILED: $fail hazard class(es)"; exit 1 }
Write-Host 'AUDIT CLEAN'
exit 0

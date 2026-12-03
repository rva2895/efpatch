param(
    [Parameter(Mandatory = $true)]
    [string]$Names,
    [string]$Path = 'C:\Users\Vasya\source\repos\efpatch\cheatdll\src\idb\idb_types.h'
)
# inject_conversion_guards.ps1 - wraps each converted struct's definition in
# idb_types.h with the CONVERSION GUARD (the amended DECOMP_CPP_MIGRATION.md
# sec 3b, owner-approved 2026-12-04):
#     #ifdef X_CONVERTED
#     struct X_idb
#     #else
#     struct X
#     #endif
#     { ... };
# The twin X_idb exists ONLY when the guard macro is defined (the stdafx path)
# and serves ONLY the 15.7 type-identity asserts; without the macro (a decode
# TU including idb_types.h alone) the struct keeps its real name.
# REGEN RITUAL: re-run this script after every IDB regeneration (the guards
# are project text in a regenerated file); idempotent per struct.
$ErrorActionPreference = 'Stop'
$nameList = @($Names -split '[,\s]+' | Where-Object { $_ })
$lines = [System.IO.File]::ReadAllLines($Path)
$changed = 0
foreach ($name in $nameList) {
    $found = $false
    for ($i = 0; $i -lt $lines.Count - 1; $i++) {
        if ($lines[$i] -ne "struct $name") { continue }
        # idempotency: the guard already present? (the guard's #else branch line
        # also matches 'struct X' - check BEFORE the '{' requirement)
        $already = $false
        for ($j = [Math]::Max(0, $i - 4); $j -lt $i; $j++) {
            if ($lines[$j] -match "#ifdef\s+$($name)_CONVERTED") { $already = $true; break }
        }
        if ($already) { $found = $true; break }
        if ($lines[$i + 1] -ne '{') { Write-Warning "${name}: 'struct $name' not followed by '{' - skipped"; break }
        # insert: the guard block BEFORE the 'struct X' line
        $ins = [System.Collections.Generic.List[string]]::new()
        $ins.Add("#ifdef $name`_CONVERTED")
        $ins.Add("struct ${name}_idb")
        $ins.Add('#else')
        $ins.Add("struct $name")
        $ins.Add('#endif')
        $lines[$i] = ($ins -join "`r`n")
        $found = $true
        $changed++
        break
    }
    if (-not $found) { Write-Warning "${name}: definition not found in idb_types.h" }
}
[IO.File]::WriteAllText($Path, ($lines -join "`r`n") + "`r`n")
# ---- pass 2: the forward declarations (the C4099 keyword-mixing fix) ----
$lines = [System.IO.File]::ReadAllLines($Path)
$changed2 = 0
foreach ($name in $nameList) {
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -ne "struct $name;") { continue }
        # idempotency
        if ($i -gt 0 -and $lines[$i - 1] -match "#else") {
            if ($i -gt 1 -and $lines[$i - 2] -match "#ifdef $name`_CONVERTED") { break }
        }
        $ins = [System.Collections.Generic.List[string]]::new()
        $ins.Add("#ifdef $name`_CONVERTED")
        $ins.Add("class $name;")
        $ins.Add('#else')
        $ins.Add("struct $name;")
        $ins.Add('#endif')
        $lines[$i] = ($ins -join "`r`n")
        $changed2++
        break
    }
}
[IO.File]::WriteAllText($Path, ($lines -join "`r`n") + "`r`n")
"guards applied: $changed / $($nameList.Count)   fwd-decls wrapped: $changed2"

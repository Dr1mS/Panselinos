# Pansélinos - GroundPatch : vérification du déterminisme sous MSVC (Windows).
# Compile le banc deux fois (/fp:precise, puis /fp:fast + AVX2 comme Unreal),
# lance chacun deux fois et compare toutes les lignes HASH.
# Usage (PowerShell, depuis n'importe où) : .\tools\groundpatch\check_determinism_msvc.ps1
# NON TESTÉ dans le cloud (pas de MSVC) : à lancer une fois sur le PC.
$ErrorActionPreference = "Stop"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Build = Join-Path $env:TEMP "gp_msvc"
$Results = @{}
foreach ($Variant in @(@{Name="precise"; Fast="OFF"}, @{Name="fpfast_avx2"; Fast="ON"})) {
    $Dir = Join-Path $Build $Variant.Name
    cmake -S $Here -B $Dir -DGP_FAST_FP=$($Variant.Fast) | Out-Null
    cmake --build $Dir --config Release | Out-Null
    $Exe = Join-Path $Dir "Release\groundpatch_bench.exe"
    foreach ($Run in 1..2) {
        $Out = & $Exe --runs 2
        $Hash = ($Out | Select-String "^HASH") -join "`n"
        $Key = "$($Variant.Name)#$Run"
        $Results[$Key] = $Hash
        $Fails = ($Out | Select-String "^TEST.*ECHEC").Count
        Write-Host "$Key : $Fails test(s) en echec"
    }
}
$Ref = $Results["precise#1"]
$Ok = $true
foreach ($Key in $Results.Keys) {
    if ($Results[$Key] -ne $Ref) { Write-Host "DIFFERENT : $Key"; $Ok = $false }
}
Write-Host ""
Write-Host ($Ref -split "`n" | Select-String "apollo11")
Write-Host "Reference Linux (gcc/clang) : HASH apollo11_seed42=a3bfe66b8ad94e25"
if ($Ok) { Write-Host "OK : hash identique pour toutes les variantes MSVC" } else { Write-Host "ECHEC : hash different"; exit 1 }

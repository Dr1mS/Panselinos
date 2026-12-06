# Pansélinos - coop à 8 joueurs sur 2 hôtes (Proposition) : tests sous MSVC, en /fp:precise puis en /fp:fast /arch:AVX2,
# sans exceptions ni RTTI comme Unreal. Les deux doivent afficher « EMPREINTE zones=7e1a1e70934cc1b0 » et « OK ».
#   powershell -ExecutionPolicy Bypass -File tools/zones/check_msvc.ps1
$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$Src = Join-Path $Root "tools\zones"
foreach ($Fast in @("OFF", "ON")) {
    $Build = Join-Path $Root "build\zones-msvc-fast$Fast"
    cmake -S $Src -B $Build -DPAN_FAST_FP=$Fast | Out-Null
    cmake --build $Build --config Release
    if ($LASTEXITCODE -ne 0) { throw "compilation en échec (PAN_FAST_FP=$Fast)" }
    Write-Host "== MSVC, PAN_FAST_FP=$Fast"
    & (Join-Path $Build "Release\test_zones.exe")
    if ($LASTEXITCODE -ne 0) { throw "tests en échec (PAN_FAST_FP=$Fast)" }
    & (Join-Path $Build "Release\sim_zones.exe")
    if ($LASTEXITCODE -ne 0) { throw "scénarios en échec (PAN_FAST_FP=$Fast)" }
}

# Pansélinos - lot E0-19 (carte et globe) : tests sous MSVC, en /fp:precise puis en /fp:fast /arch:AVX2,
# sans exceptions ni RTTI comme Unreal. Les deux doivent afficher « EMPREINTE carte=97a5984462b1eea3 »,
# puis « EMPREINTE fin_ere0=dd14d89a420ad5a7 » et « OK » pour le scénario.
#   powershell -ExecutionPolicy Bypass -File tools/map/check_msvc.ps1
$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$Src = Join-Path $Root "tools\map"
foreach ($Fast in @("OFF", "ON")) {
    $Build = Join-Path $Root "build\map-msvc-fast$Fast"
    cmake -S $Src -B $Build -DPAN_FAST_FP=$Fast | Out-Null
    cmake --build $Build --config Release
    if ($LASTEXITCODE -ne 0) { throw "compilation en échec (PAN_FAST_FP=$Fast)" }
    Write-Host "== MSVC, PAN_FAST_FP=$Fast"
    & (Join-Path $Build "Release\test_map.exe")
    if ($LASTEXITCODE -ne 0) { throw "tests en échec (PAN_FAST_FP=$Fast)" }
    & (Join-Path $Build "Release\carte_scenario.exe") --verifier
    if ($LASTEXITCODE -ne 0) { throw "scénario en échec (PAN_FAST_FP=$Fast)" }
}

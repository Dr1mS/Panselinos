# Pansélinos - lot E0-3 (outils, réserve, dépôt) : test sous MSVC, en /fp:precise puis en /fp:fast /arch:AVX2.
# Les deux doivent afficher « empreinte outils 2c9bcd048cfa9ea2 » et « OK ».
#   powershell -ExecutionPolicy Bypass -File tools/cleaningtools/check_msvc.ps1
$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$Src = Join-Path $Root "tools\cleaningtools"
foreach ($Fast in @("OFF", "ON")) {
    $Build = Join-Path $Root "build\cleaningtools-msvc-fast$Fast"
    cmake -S $Src -B $Build -DPAN_FAST_FP=$Fast | Out-Null
    cmake --build $Build --config Release
    if ($LASTEXITCODE -ne 0) { throw "compilation en échec (PAN_FAST_FP=$Fast)" }
    Write-Host "== MSVC, PAN_FAST_FP=$Fast"
    & (Join-Path $Build "Release\test_cleaningtools.exe")
    if ($LASTEXITCODE -ne 0) { throw "tests en échec (PAN_FAST_FP=$Fast)" }
}

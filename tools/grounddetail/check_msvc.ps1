# Pansélinos - lot « sol proche » : tests sous MSVC, en /fp:precise puis en /fp:fast /arch:AVX2.
# Les deux doivent afficher les mêmes lignes « EMPREINTE grounddetail ... » que g++ et clang
# (empreintes_reference.json) et « OK ».
#   powershell -ExecutionPolicy Bypass -File tools/grounddetail/check_msvc.ps1
$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$Src = Join-Path $Root "tools\grounddetail"
foreach ($Fast in @("OFF", "ON")) {
    $Build = Join-Path $Root "build\grounddetail-msvc-fast$Fast"
    cmake -S $Src -B $Build -DPAN_FAST_FP=$Fast | Out-Null
    cmake --build $Build --config Release
    if ($LASTEXITCODE -ne 0) { throw "compilation en échec (PAN_FAST_FP=$Fast)" }
    Write-Host "== MSVC, PAN_FAST_FP=$Fast"
    & (Join-Path $Build "Release\test_grounddetail.exe")
    if ($LASTEXITCODE -ne 0) { throw "tests en échec (PAN_FAST_FP=$Fast)" }
}

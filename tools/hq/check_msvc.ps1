# Pansélinos - lot E0-18 (QG évolutif) : test sous MSVC, en /fp:precise puis en /fp:fast /arch:AVX2.
# Les deux doivent afficher « EMPREINTE etat=d5a3c6b300039807 », « EMPREINTE evenements=6e15e176fb7f5b38 » et « OK ».
#   powershell -ExecutionPolicy Bypass -File tools/hq/check_msvc.ps1
$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$Src = Join-Path $Root "tools\hq"
foreach ($Fast in @("OFF", "ON")) {
    $Build = Join-Path $Root "build\hq-msvc-fast$Fast"
    cmake -S $Src -B $Build -DPAN_FAST_FP=$Fast | Out-Null
    cmake --build $Build --config Release
    if ($LASTEXITCODE -ne 0) { throw "compilation en échec (PAN_FAST_FP=$Fast)" }
    Write-Host "== MSVC, PAN_FAST_FP=$Fast"
    & (Join-Path $Build "Release\test_hq.exe")
    if ($LASTEXITCODE -ne 0) { throw "tests en échec (PAN_FAST_FP=$Fast)" }
}

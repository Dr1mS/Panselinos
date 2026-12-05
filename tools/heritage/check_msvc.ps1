# Pansélinos - lot E0-8 : test sous MSVC, en /fp:precise puis en /fp:fast /arch:AVX2.
# Les deux doivent afficher « empreinte densité e7eb4c7bc7984166 », « empreinte catalogue
# b956f21959e667bd » (valeurs de g++ 13 et clang 18, avec et sans fast-math) et « OK ».
#   powershell -ExecutionPolicy Bypass -File tools/heritage/check_msvc.ps1
$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$Src = Join-Path $Root "tools\heritage"
foreach ($Fast in @("OFF", "ON")) {
    $Build = Join-Path $Root "build\heritage-msvc-fast$Fast"
    cmake -S $Src -B $Build -DPAN_FAST_FP=$Fast | Out-Null
    cmake --build $Build --config Release
    if ($LASTEXITCODE -ne 0) { throw "compilation en échec (PAN_FAST_FP=$Fast)" }
    Write-Host "== MSVC, PAN_FAST_FP=$Fast"
    ctest --test-dir $Build -C Release --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw "tests en échec (PAN_FAST_FP=$Fast)" }
    & (Join-Path $Build "Release\test_heritage.exe") | Select-String -Pattern "empreinte|^OK|ECHEC"
}

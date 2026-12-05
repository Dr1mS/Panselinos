# Pansélinos - lot E0-1 (propreté) : tests sous MSVC, en /fp:precise puis en /fp:fast /arch:AVX2.
# Les deux doivent afficher « empreinte propreté 06e18d3855e0051d » et « OK »
# (même empreinte que g++ et clang), puis les mesures du banc.
#   powershell -ExecutionPolicy Bypass -File tools/cleanliness/check_msvc.ps1
$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$Src = Join-Path $Root "tools\cleanliness"
foreach ($Fast in @("OFF", "ON")) {
    $Build = Join-Path $Root "build\cleanliness-msvc-fast$Fast"
    cmake -S $Src -B $Build -DPAN_FAST_FP=$Fast | Out-Null
    cmake --build $Build --config Release
    if ($LASTEXITCODE -ne 0) { throw "compilation en échec (PAN_FAST_FP=$Fast)" }
    Write-Host "== MSVC, PAN_FAST_FP=$Fast"
    & (Join-Path $Build "Release\test_cleanliness.exe")
    if ($LASTEXITCODE -ne 0) { throw "tests en échec (PAN_FAST_FP=$Fast)" }
    & (Join-Path $Build "Release\bench_cleanliness.exe")
    if ($LASTEXITCODE -ne 0) { throw "banc en échec (PAN_FAST_FP=$Fast)" }
}

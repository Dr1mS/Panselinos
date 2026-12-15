# Pansélinos - lot E0-10 (coop) : tests sous MSVC, en /fp:precise puis en /fp:fast /arch:AVX2,
# sans exceptions ni RTTI comme Unreal. Les deux doivent afficher « EMPREINTE coop=45045cc4029f9d58 »,
# « EMPREINTE coop_carte=b1da43ca587142a4 » et « OK ».
#   powershell -ExecutionPolicy Bypass -File tools/coop/check_msvc.ps1
$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$Src = Join-Path $Root "tools\coop"
foreach ($Fast in @("OFF", "ON")) {
    $Build = Join-Path $Root "build\coop-msvc-fast$Fast"
    cmake -S $Src -B $Build -DPAN_FAST_FP=$Fast | Out-Null
    cmake --build $Build --config Release
    if ($LASTEXITCODE -ne 0) { throw "compilation en échec (PAN_FAST_FP=$Fast)" }
    Write-Host "== MSVC, PAN_FAST_FP=$Fast"
    & (Join-Path $Build "Release\test_coop.exe")
    if ($LASTEXITCODE -ne 0) { throw "tests en échec (PAN_FAST_FP=$Fast)" }
    & (Join-Path $Build "Release\sim_coop.exe")
    if ($LASTEXITCODE -ne 0) { throw "scénarios en échec (PAN_FAST_FP=$Fast)" }
    & (Join-Path $Build "Release\sim_carte_coop.exe")
    if ($LASTEXITCODE -ne 0) { throw "carte partagée en échec (PAN_FAST_FP=$Fast)" }
}

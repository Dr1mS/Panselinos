# Pansélinos - lot E0-13 (menu de test) : tests sous MSVC, en /fp:precise puis en /fp:fast /arch:AVX2,
# sans exceptions ni RTTI comme Unreal. Les deux doivent afficher « EMPREINTE devmenu_hote=dc8674f180e4568f »,
# « EMPREINTE devmenu_reglages=b2e8aca50cdb4882 », « EMPREINTE devmenu_coop=... » et « OK ».
# devmenu_coop suit les règles de la coop : 50638bdc2c96fbab sur main, 7f690d6dc16f329b avec la PR 15 (integ/cleanfeel).
#   powershell -ExecutionPolicy Bypass -File tools/devmenu/check_msvc.ps1
$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$Src = Join-Path $Root "tools\devmenu"
foreach ($Fast in @("OFF", "ON")) {
    $Build = Join-Path $Root "build\devmenu-msvc-fast$Fast"
    cmake -S $Src -B $Build -DPAN_FAST_FP=$Fast | Out-Null
    cmake --build $Build --config Release
    if ($LASTEXITCODE -ne 0) { throw "compilation en échec (PAN_FAST_FP=$Fast)" }
    Write-Host "== MSVC, PAN_FAST_FP=$Fast"
    & (Join-Path $Build "Release\test_devmenu.exe")
    if ($LASTEXITCODE -ne 0) { throw "tests en échec (PAN_FAST_FP=$Fast)" }
    & (Join-Path $Build "Release\test_devmenu_reglages.exe")
    if ($LASTEXITCODE -ne 0) { throw "tests des réglages en échec (PAN_FAST_FP=$Fast)" }
    & (Join-Path $Build "Release\test_devmenu_coop.exe")
    if ($LASTEXITCODE -ne 0) { throw "tests coop en échec (PAN_FAST_FP=$Fast)" }
}

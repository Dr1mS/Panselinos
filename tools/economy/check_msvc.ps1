# Pansélinos - lot E0-4 : tests de l'économie sous MSVC (sans exceptions ni RTTI,
# comme Unreal). Doit afficher « empreinte économie 20ee6d3d10b15038 » et « OK ».
#   powershell -ExecutionPolicy Bypass -File tools/economy/check_msvc.ps1
$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$Build = Join-Path $Root "build\economy-msvc"
cmake -S (Join-Path $Root "tools\economy") -B $Build | Out-Null
cmake --build $Build --config Release
if ($LASTEXITCODE -ne 0) { throw "compilation en échec" }
ctest --test-dir $Build -C Release --output-on-failure
if ($LASTEXITCODE -ne 0) { throw "tests en échec" }
& (Join-Path $Build "Release\test_economy.exe")

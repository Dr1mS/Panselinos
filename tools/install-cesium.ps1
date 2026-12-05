# Télécharge Cesium for Unreal (build UE 5.8) depuis les releases officielles GitHub
# et l'installe dans PanselinosPOC/Plugins/CesiumForUnreal.
param(
    [string]$Version = "2.32.0",
    [string]$UeMinor = "58"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$pluginDir = Join-Path $root "PanselinosPOC\Plugins\CesiumForUnreal"
$zipName = "CesiumForUnreal-$UeMinor-v$Version.zip"
$url = "https://github.com/CesiumGS/cesium-unreal/releases/download/v$Version/$zipName"
$tmp = Join-Path $env:TEMP "cesium-$Version"
$zip = Join-Path $tmp $zipName

New-Item -ItemType Directory -Force $tmp | Out-Null
if (-not (Test-Path $zip)) {
    Write-Host "Téléchargement de $url"
    Invoke-WebRequest -Uri $url -OutFile $zip
}

$extract = Join-Path $tmp "extract"
if (Test-Path $extract) { Remove-Item -Recurse -Force $extract }
Expand-Archive -Path $zip -DestinationPath $extract

# L'archive contient un dossier CesiumForUnreal à la racine.
$src = Get-ChildItem $extract -Directory | Where-Object { Test-Path (Join-Path $_.FullName "CesiumForUnreal.uplugin") } | Select-Object -First 1
if (-not $src) { $src = Get-Item $extract }
if (-not (Test-Path (Join-Path $src.FullName "CesiumForUnreal.uplugin"))) { throw "CesiumForUnreal.uplugin introuvable dans l'archive" }

if (Test-Path $pluginDir) { Remove-Item -Recurse -Force $pluginDir }
Move-Item $src.FullName $pluginDir
Write-Host "Cesium for Unreal v$Version installé dans $pluginDir"

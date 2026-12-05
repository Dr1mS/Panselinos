# Ouvre l'éditeur UE 5.8 sur le projet du POC.
# Passe par la jonction C:\Dev\Panselinos : le compilateur MSVC échoue sur les chemins
# avec accent (« Pansélinos »), il faut donc toujours ouvrir et compiler depuis ce chemin.
$ErrorActionPreference = "Stop"
$link = "C:\Dev\Panselinos"
if (-not (Test-Path $link)) {
    New-Item -ItemType Directory -Force "C:\Dev" | Out-Null
    New-Item -ItemType Junction -Path $link -Target (Split-Path -Parent $PSScriptRoot) | Out-Null
}
$editor = "C:\Users\adri7\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
Start-Process $editor -ArgumentList "`"$link\PanselinosPOC\PanselinosPOC.uproject`""

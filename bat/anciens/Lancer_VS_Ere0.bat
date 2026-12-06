@echo off
rem Tranche verticale de l'ère 0 (E0-12) : Base Tranquillité, dépôt, P.É.N.É.L.O.P.E., visière (Tab).
rem Passe par la jonction C:\Dev\Panselinos : le chemin avec accent casse la compilation.
if not exist "C:\Dev\Panselinos" mklink /J "C:\Dev\Panselinos" "%~dp0..\.."
start "" "C:\Users\adri7\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "C:\Dev\Panselinos\PanselinosPOC\PanselinosPOC.uproject" /Game/Maps/VS_Ere0 -game -windowed -ResX=1920 -ResY=1080 -nosplash -log=VS_Ere0.log %*

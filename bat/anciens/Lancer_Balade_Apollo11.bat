@echo off
rem Balade Pansélinos sur le site d'Apollo 11 (version de développement, sans packaging).
rem Passe par la jonction C:\Dev\Panselinos : le chemin avec accent casse la compilation.
if not exist "C:\Dev\Panselinos" mklink /J "C:\Dev\Panselinos" "%~dp0..\.."
start "" "C:\Users\adri7\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "C:\Dev\Panselinos\PanselinosPOC\PanselinosPOC.uproject" /Game/Maps/Apollo11_Balade -game -windowed -ResX=1920 -ResY=1080 -nosplash -log=Balade.log %*

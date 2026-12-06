@echo off
rem Pansélinos : lance toujours la dernière version à essayer (tranche de l'ère 0, VS_Ere0).
rem Clic gauche maintenu : la brosse suit le curseur, balaie librement. Tab : visière. F7 : menu de test.
rem Options : -ProfondeurNettoyage=1 (creusé de 1 cm au lieu de 3), -PanFeelNoRelief (sans le relief).
rem Sol proche : -PanSansEmpreintes (sans empreintes de pas), -PanSansPierres (sans cailloux ni blocs).
rem Les anciens lanceurs sont dans bat\anciens.
rem Passe par la jonction C:\Dev\Panselinos : le chemin avec accent casse la compilation.
if not exist "C:\Dev\Panselinos" mklink /J "C:\Dev\Panselinos" "%~dp0."
start "" "C:\Users\adri7\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "C:\Dev\Panselinos\PanselinosPOC\PanselinosPOC.uproject" /Game/Maps/VS_Ere0 -game -windowed -ResX=1920 -ResY=1080 -nosplash -log=Jouer.log %*

@echo off
rem Essai du creusé du nettoyage (PR 15) sur la tranche de l'ère 0.
rem Clic gauche maintenu : la brosse à dents frotte le même rang 4 fois ; chaque passage
rem enlève un quart du centimètre de poussière, les m² comptent au 4e.
rem Pour comparer sans le relief : ajouter -PanFeelNoRelief à la ligne de commande.
rem Passe par la jonction C:\Dev\Panselinos : le chemin avec accent casse la compilation.
if not exist "C:\Dev\Panselinos" mklink /J "C:\Dev\Panselinos" "%~dp0."
start "" "C:\Users\adri7\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "C:\Dev\Panselinos\PanselinosPOC\PanselinosPOC.uproject" /Game/Maps/VS_Ere0 -game -windowed -ResX=1920 -ResY=1080 -nosplash -log=Essai_Creuse.log %*

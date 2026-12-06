@echo off
rem Essai du nettoyage (PR 15) sur la tranche de l'ère 0.
rem La brosse va là où tu vises (l'anneau au sol) ; clic gauche maintenu et bouge la souris pour frotter,
rem à l'arrêt comme en marchant. Chaque passage enlève un quart du centimètre de poussière ; le fond
rem devient blanc-gris à mesure, et les m² comptent quand le centimètre entier est enlevé.
rem Options : -ProfondeurNettoyage=1 (creusé de 1 cm ; 3 cm par défaut), -PanFeelNoRelief (sans le relief, pour comparer).
rem Passe par la jonction C:\Dev\Panselinos : le chemin avec accent casse la compilation.
if not exist "C:\Dev\Panselinos" mklink /J "C:\Dev\Panselinos" "%~dp0..\.."
start "" "C:\Users\adri7\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "C:\Dev\Panselinos\PanselinosPOC\PanselinosPOC.uproject" /Game/Maps/VS_Ere0 -game -windowed -ResX=1920 -ResY=1080 -nosplash -log=Essai_Creuse.log %*

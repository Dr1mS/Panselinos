@echo off
rem Même essai que Essayer_Creuse.bat, avec un creusé de 3 cm au lieu de 1 cm (affichage seulement).
call "%~dp0Essayer_Creuse.bat" -ProfondeurNettoyage=3 %*

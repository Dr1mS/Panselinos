@echo off
rem Même essai que Essayer_Creuse.bat (creusé de 3 cm par défaut), avec un creusé de 1 cm pour comparer (affichage seulement).
call "%~dp0Essayer_Creuse.bat" -ProfondeurNettoyage=1 %*

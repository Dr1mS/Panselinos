# Pansélinos - CI sur le PC (lot E0-11) : ce que GitHub Actions ne peut pas faire.
#
#   powershell -ExecutionPolicy Bypass -File tools\ci\pc\build_pc.ps1                 # tout
#   powershell -ExecutionPolicy Bypass -File tools\ci\pc\build_pc.ps1 -Etapes msvc    # une étape
#   powershell -ExecutionPolicy Bypass -File tools\ci\pc\build_pc.ps1 -Etapes package,tests
#   (avec -File, « package,tests » arrive en une seule chaîne : le script la découpe lui-même)
#
# Étapes (dans l'ordre) :
#   msvc      tests C++ hors moteur avec MSVC, en /fp:precise puis en /fp:fast /arch:AVX2 comme
#             Unreal, et comparaison des empreintes avec les références Linux (déterminisme MSVC) ;
#   package   build Windows packagé (BuildCookRun), chronométré : gate J0 du GDD, moins de 60 min ;
#   tests     tests d'automatisation Unreal sans rendu (-nullrhi), filtre « Panselinos. » par défaut.
#
# Tout ce qui est produit va hors du dépôt, dans -Sortie (C:\Dev\PanselinosCI par défaut) :
# le build packagé contient l'asset du jeton Cesium ion, il ne se distribue pas, et les journaux
# d'Unreal peuvent contenir des URL Cesium avec le jeton. Le script cherche les secrets dans les
# journaux (tools/ci/check_secrets.py) avant d'écrire le rapport ; ne jamais copier un journal
# dans le dépôt ni dans un fil sans ce contrôle.
#
# Non testé dans le cloud (pas de Windows ni d'Unreal) : à valider par le fil POC au premier passage.
param(
    [string[]]$Etapes = @("msvc", "package", "tests"),
    [string]$UERoot = "C:\Users\adri7\Epic Games\UE_5.8",
    [string]$Jonction = "C:\Dev\Panselinos",
    [string]$Sortie = "C:\Dev\PanselinosCI",
    [string]$FiltreTests = "Panselinos.",  # « Pan » attrapait aussi des tests du moteur (« Panel »…)
    [int]$MinutesMaxPackage = 60
)
$ErrorActionPreference = "Stop"

# Avec « powershell -File », « -Etapes package,tests » n'est pas un tableau mais la chaîne « package,tests » :
# on découpe sur les virgules, points-virgules et espaces, et on refuse une étape inconnue.
$EtapesConnues = @("msvc", "package", "tests")
$Etapes = @($Etapes | ForEach-Object { $_ -split '[,;\s]+' } | Where-Object { $_ } | ForEach-Object { $_.Trim().ToLowerInvariant() })
$Inconnues = @($Etapes | Where-Object { $EtapesConnues -notcontains $_ })
if ($Inconnues.Count -gt 0 -or $Etapes.Count -eq 0) {
    Write-Host "ÉCHEC : étape(s) inconnue(s) ou aucune étape : « $($Inconnues -join ', ') ». Étapes possibles : $($EtapesConnues -join ', ')."
    exit 2
}
$EtapesLancees = 0

$Depot = Resolve-Path (Join-Path $PSScriptRoot "..\..\..")
$Horodatage = Get-Date -Format "yyyyMMdd-HHmmss"
$Dossier = Join-Path $Sortie $Horodatage
New-Item -ItemType Directory -Force $Dossier | Out-Null
$Rapport = New-Object System.Collections.Generic.List[string]
$Rapport.Add("# CI sur le PC, $Horodatage")
$Rapport.Add("")
$Echecs = 0

# MSVC échoue sur les chemins accentués (« Pansélinos ») : on passe par la jonction, comme open-editor.ps1.
if (-not (Test-Path $Jonction)) {
    New-Item -ItemType Directory -Force (Split-Path -Parent $Jonction) | Out-Null
    New-Item -ItemType Junction -Path $Jonction -Target $Depot | Out-Null
}
$Projet = Join-Path $Jonction "PanselinosPOC\PanselinosPOC.uproject"
$Python = (Get-Command python -ErrorAction SilentlyContinue)
if (-not $Python) { $Python = (Get-Command py -ErrorAction SilentlyContinue) }

function Ligne([string]$Texte) { Write-Host $Texte; $Rapport.Add($Texte) }

# Python en UTF-8 : sinon la console Windows (cp1252) fait échouer les scripts qui affichent « ∝ », « ² »…
$env:PYTHONUTF8 = "1"

# cmake, cl et ctest viennent de l'environnement Visual Studio 2022 (celui d'Unreal 5.8) s'il n'est pas déjà chargé.
if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    $VsWhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    # Le générateur « Visual Studio 17 2022 » de cmake trouve MSVC seul : il suffit de mettre cmake et ctest
    # dans le PATH (installation VS 2022 qui a le composant CMake).
    foreach ($Vs in (& $VsWhere -version "[17.0,18.0)" -products * -requires Microsoft.VisualStudio.Component.VC.CMake.Project -property installationPath)) {
        $CMakeBin = Join-Path $Vs "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin"
        if (Test-Path (Join-Path $CMakeBin "cmake.exe")) { $env:PATH = $CMakeBin + ";" + $env:PATH; break }
    }
}

if ($Etapes -contains "msvc") {
    $EtapesLancees++
    $Empreintes = @()
    foreach ($Fast in @("OFF", "ON")) {
        $Build = Join-Path $Dossier "cmake-msvc-fast$Fast"
        cmake -S (Join-Path $Jonction "tools") -B $Build -DPAN_FAST_FP=$Fast | Out-Null
        cmake --build $Build --config Release
        if ($LASTEXITCODE -ne 0) { Ligne "- ÉCHEC : compilation MSVC (PAN_FAST_FP=$Fast)"; $Echecs++; continue }
        ctest --test-dir $Build -C Release --output-on-failure --timeout 300
        if ($LASTEXITCODE -ne 0) { Ligne "- ÉCHEC : tests MSVC (PAN_FAST_FP=$Fast)"; $Echecs++ }
        else { Ligne "- OK : tests MSVC (PAN_FAST_FP=$Fast)" }
        if ($Python) {
            $Json = Join-Path $Dossier "empreintes-msvc-fast$Fast.json"
            & $Python.Source -I (Join-Path $Jonction "tools\ci\check_empreintes.py") collecte `
                (Join-Path $Build "Testing\Temporary\LastTest.log") --config "msvc-fast$Fast" --sortie $Json
            $Empreintes += $Json
        }
    }
    if ($Python -and $Empreintes.Count -gt 0) {
        & $Python.Source -I (Join-Path $Jonction "tools\ci\check_empreintes.py") compare @Empreintes
        if ($LASTEXITCODE -ne 0) { Ligne "- ÉCHEC : empreintes MSVC différentes des références Linux"; $Echecs++ }
        else { Ligne "- OK : empreintes MSVC identiques aux références Linux" }
    } elseif (-not $Python) {
        Ligne "- SAUTÉ : comparaison des empreintes (Python introuvable)"
    }
}

if ($Etapes -contains "package") {
    $EtapesLancees++
    $UAT = Join-Path $UERoot "Engine\Build\BatchFiles\RunUAT.bat"
    $Archive = Join-Path $Dossier "package"
    $Journal = Join-Path $Dossier "package.log"
    $Debut = Get-Date
    & $UAT BuildCookRun "-project=$Projet" -noP4 -platform=Win64 -clientconfig=Development `
        -build -cook -stage -pak -archive "-archivedirectory=$Archive" -unattended -utf8output *> $Journal
    $Code = $LASTEXITCODE
    $Minutes = [math]::Round(((Get-Date) - $Debut).TotalMinutes, 1)
    if ($Code -ne 0) { Ligne "- ÉCHEC : build packagé (code $Code, $Minutes min, journal $Journal)"; $Echecs++ }
    elseif ($Minutes -gt $MinutesMaxPackage) { Ligne "- ÉCHEC : build packagé en $Minutes min (gate J0 : moins de $MinutesMaxPackage min)"; $Echecs++ }
    else { Ligne "- OK : build packagé en $Minutes min (gate J0 : moins de $MinutesMaxPackage min), dans $Archive" }
    Ligne "  Ce build contient le jeton Cesium ion : ne pas le distribuer."
}

if ($Etapes -contains "tests") {
    $EtapesLancees++
    $Editeur = Join-Path $UERoot "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
    $Export = Join-Path $Dossier "automation"
    $Journal = Join-Path $Dossier "automation.log"
    & $Editeur $Projet "-ExecCmds=Automation RunTests $FiltreTests;Quit" -unattended -nullrhi -nosplash -nosound `
        "-ReportExportPath=$Export" "-abslog=$Journal" -TestExit="Automation Test Queue Empty" | Out-Null
    $Index = Join-Path $Export "index.json"
    if (Test-Path $Index) {
        $R = Get-Content $Index -Raw -Encoding UTF8 | ConvertFrom-Json
        $Total = $R.succeeded + $R.succeededWithWarnings + $R.failed + $R.notRun
        if ($Total -eq 0) { Ligne "- ÉCHEC : aucun test d'automatisation « $FiltreTests » trouvé (gate J0 : 1 test unitaire et 1 test headless)"; $Echecs++ }
        elseif ($R.failed -gt 0) { Ligne "- ÉCHEC : tests d'automatisation, $($R.failed) en échec sur $Total"; $Echecs++ }
        else { Ligne "- OK : tests d'automatisation, $($R.succeeded + $R.succeededWithWarnings) sur $Total" }
    } else {
        Ligne "- ÉCHEC : pas de rapport d'automatisation (journal $Journal)"; $Echecs++
    }
}

# Les journaux d'Unreal peuvent contenir le jeton Cesium (URL des tuiles) : on vérifie avant tout partage.
$Journaux = @(Get-ChildItem -Path $Dossier -Recurse -Include *.log, *.txt -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName })
if ($Python -and $Journaux.Count -gt 0) {
    & $Python.Source -I (Join-Path $Jonction "tools\ci\check_secrets.py") --fichiers @Journaux | Out-Null
    if ($LASTEXITCODE -ne 0) { Ligne "- ATTENTION : un journal contient un secret possible : ne partager aucun journal de $Dossier" }
    else { Ligne "- OK : aucun secret dans les $($Journaux.Count) journaux" }
}

if ($EtapesLancees -eq 0) { Ligne "- ÉCHEC : aucune étape n'a tourné (paramètre -Etapes : $($Etapes -join ', '))"; $Echecs++ }

Ligne ""
Ligne $(if ($Echecs -eq 0) { "**Tout est vert.**" } else { "**$Echecs échec(s).**" })
$Fichier = Join-Path $Dossier "rapport.md"
[System.IO.File]::WriteAllLines($Fichier, $Rapport, (New-Object System.Text.UTF8Encoding($false)))
Write-Host "Rapport : $Fichier"
exit $(if ($Echecs -eq 0) { 0 } else { 1 })

# Lot E0-6 : P.É.N.É.L.O.P.E. et objectifs

*Vertical slice de l'ère 0, lot E0-6 (5 décembre 2026). Branche `lot/e0-6-penelope`, partie des contrats v1 du lot E0-0. Repris le 15 décembre 2026 par le lot E0-23 (textes et voix du hub) : voir la section « Hub (lot E0-23) ».*

**Objectif jouable** : le joueur sait toujours quoi faire maintenant, et l'IA d'entreprise commente ses progrès avec le ton du GDD (§1.4). Leçon de MoonScape : les joueurs ne savaient pas quoi faire, donc le guidage est clair et sobre (une chaîne d'objectifs courte, une seule ligne à la fois, des relances seulement quand l'équipe ne progresse plus).

Ce qui vient du GDD v0.10 : le ton et les trois exemples de lignes repris tels quels (§1.4 : accueil, premier m², Apollo 11), la règle patrimoine (§2.3), les jalons de l'ère 0 (§3.5), « aucun gag dans un rayon de 50 m d'un site » et la radio avec bips hommage aux communications Apollo (§6). Tout le reste est une **Proposition**, marquée `"statut": "proposition"` dans les données.

## Ce que fait le lot

- **Chaîne d'objectifs** (Proposition : les contrats du siège servent de tutoriel, sans tutoriel séparé) : 9 contrats, du premier m² au déblocage de l'autolaveuse (fin de la slice). Chacun a une condition de fin vérifiable et un marqueur (un point du monde ou l'écran de la Matrice). L'hôte fait autorité sur la chaîne (GDD §4.1) ; les conditions ne lisent que des faits que l'hôte connaît (événements de portée Host, surface de l'équipe). Un contrat déjà rempli quand il commence (balayette achetée en avance, par exemple) se termine tout de suite, sans annonce.
- **Lignes de P.É.N.É.L.O.P.E.** : 65 lignes en français (3 du GDD, 62 propositions), dont 20 pour le hub (lot E0-23). Sous-titre (E0-7), voix synthétique générée par E0-9 depuis les mêmes lignes, bips radio.
- **Sélecteur** (sur chaque machine, pour son joueur) :
  - une seule ligne à la fois, **au moins 20 s entre deux débuts de ligne**, 1 s de silence après chaque ligne ;
  - file par priorité (objectif, aide, commentaire, ambiance), puis ordre d'arrivée ; une ligne périmée est abandonnée (45 s pour une aide ou un commentaire) ; une annonce d'objectif reste valable tant que son objectif est courant ;
  - **aucune ligne humoristique dans le rayon calme de 50 m** d'un site : une telle ligne ne commence qu'au-delà de 50 m + 30 m de marge, et elle est coupée si le joueur entre dans les 50 m pendant qu'elle passe ; les lignes liées au patrimoine (approche à moins de 80 m, site_proche, scan, outil coupé dans une zone) doivent être sobres, sinon le chargement échoue ;
  - relance d'un objectif (2 au plus) seulement si l'équipe ne progresse plus vers lui depuis 2 à 7 min ;
  - ligne d'ambiance quand la radio est muette depuis 5 min ;
  - variantes groupées (ventes, achats, réserve pleine) pour ne pas répéter la même phrase.
- **Radio** : `bip_radio` Ref 1 et `penelope` (Value = durée en ms, Ref = LineId) au début de la ligne, `bip_radio` Ref 2 à la fin. Un Ref 2 avant la fin prévue est une coupure : E0-9 coupe la voix (convenu avec E0-9).

## Fichiers

| Fichier | Rôle |
|---|---|
| `PanselinosPOC/Data/Narrative/ere0.json` | **Source** : réglages, chaîne d'objectifs, lignes (texte, forme dite, ton, déclencheurs) |
| `PanselinosPOC/Data/Narrative/textes_fr.csv` | Table de chaînes Unreal (écrite par `export.py`), prête pour l'anglais |
| `Public/Narrative/PanNarrativeData.h`, `Private/Narrative/PanNarrativeData.cpp` | Lecture et validation des données |
| `Public/Narrative/PanNarrativeDirector.h`, `Private/Narrative/PanNarrativeDirector.cpp` | Chaîne d'objectifs et sélecteur (C++17 pur) |
| `Private/Narrative/PanNarrativeJson.*` | Lecteur JSON minimal, sans exceptions |
| `Public/Narrative/PanNarrativeComponent.h`, `Private/Narrative/PanNarrativeComponent.cpp` | Colle Unreal mince (**non compilée dans le cloud**) |
| `tools/narrative/` | Tests, journal de 2 h, scripts, cette page, `INTEGRATION.md`, `relecture_lignes.md` |

`Public/` et `Private/` désignent `PanselinosPOC/Source/PanselinosPOC/Public/` et `.../Private/`.

## Tester

```
cmake -S tools/narrative -B build/narrative -DCMAKE_BUILD_TYPE=Release
cmake --build build/narrative
ctest --test-dir build/narrative --output-on-failure
```

Quatre tests :

1. `narrative_unitaires` : lecteur JSON, validation des données (une ligne humoristique liée à un site, un objectif sans marqueur ou sur un événement local, un écart sous 20 s sont refusés), file et priorités, une fois / réarmement / à qui, rayon calme et coupure, chaîne hôte et client, cascade, sauvegarde et reprise, relances, ambiance, durées de voix.
2. `narrative_journal_2h` : rejoue `journaux/session_2h_4j.journal` (2 h à 4 joueurs, synthétique) avec un hôte et un client, et vérifie : jamais deux lignes à moins de 20 s ni en même temps ; aucune ligne humoristique pendant que le joueur est à moins de 50 m du site (distance recalculée indépendamment) ; les 9 objectifs se terminent dans l'ordre ; chaque objectif commencé est annoncé ; hôte et client disent exactement les mêmes lignes ; la suite est identique à `journaux/session_2h_4j.attendu`.
3. `narrative_export_a_jour` : la table de chaînes et la fiche de relecture sont à jour avec `ere0.json`.
4. `narrative_journal_a_jour` : le journal est à jour avec `make_journal.py`.

Vérifié le 5 décembre 2026 avec g++ 13 et clang 18, en C++17 et en C++20 comme Unreal 5 (`-DPAN_CXX_STANDARD=20`), avertissements stricts en erreur, sans exceptions ni RTTI, et sous AddressSanitizer et UndefinedBehaviorSanitizer. Avec les vraies durées de voix d'E0-9 (`voix_penelope.json` de la PR #6, de 3,7 à 14,3 s), le journal de 2 h passe aussi les critères ; un cinquième test, `narrative_journal_2h_voix`, s'ajoute tout seul quand ce fichier est dans l'arbre.

Après une modification de `ere0.json` :

```
python3 -I tools/narrative/export.py
./build/narrative/rejoue_journal PanselinosPOC/Data/Narrative/ere0.json tools/narrative/journaux/session_2h_4j.journal --ecrire tools/narrative/journaux/session_2h_4j.attendu
```

puis relire le diff de `session_2h_4j.attendu` : c'est la suite des lignes qu'un joueur entend pendant 2 h.

## Forme de `ere0.json`

- `format` : 1. `reglages` : écarts, durées de validité, marge d'humour, estimation des durées (70 ms par caractère, sans fichier de voix).
- `objectifs` (dans l'ordre de la chaîne) : `cle` (`obj_...`), `statut`, `titre`, `condition` (`{"type": "surface_equipe", "m2": N}` ou `{"type": "evenement", "evenement": nom, "ref": clé, "nombre": N}`), `marqueur` (`{"ancre": clé}` ou `{"ecran": "matrice"}`), `relance` (`delai_s`, `max`).
- `lignes` : `cle` (`pen_...`, LineId = KeyToId(cle)), `statut`, `ton` (`sobre` ou `humour`), `priorite`, `une_fois`, `rearmement_s`, `duree_file_s`, `groupe`, `texte` (sous-titre), `texte_dit` (forme dite, si elle diffère), `quand` : liste de déclencheurs `{"evenement": nom, "ref", "valeur", "valeur_min", "qui": "equipe" | "moi" | "autres"}`, `{"relance": [objectifs]}`, `{"approche_site": clé, "rayon_m": N}` ou `{"silence": true}`.
- Les noms d'événements sont ceux de `kGameEventInfos` (contrat 6). `ref` est une clé lisible : outil (`balayette`), machine (`autolaveuse`), produit (`poussiere_brute`), ou une clé de site, d'objet, de nœud de Matrice ou d'objectif (KeyToId). Un champ inconnu fait échouer le chargement (sauf ceux qui commencent par `_`).
- La voix (E0-9) lit `cle`, `texte`, `texte_dit` et `ton` de chaque ligne ; les objectifs n'ont pas de champ `texte` et ne sont pas dits.

## Hub (lot E0-23)

Le hub de l'ère 0 (vente par fusée payée à la livraison sur Terre, trémie et silo, achats au mur d'équipement, capsules de la station, QG qui grandit) change ce que P.É.N.É.L.O.P.E. doit dire. Source : plan du hub (validé par Adrien le 15 décembre 2026), GDD v0.11 §3.9, lots E0-16 à E0-21. Tout est **Proposition**, à relire dans `relecture_lignes.md`.

- **Objectifs 2 et 3 réécrits** : « Videz votre réserve dans la trémie du QG », « Achetez la balayette au mur d'équipement ». Les conditions ne changent pas (`depot_vide` est toujours émis par la trémie, `outil_debloque` à l'achat).
- **Lignes réécrites** : trémie au lieu du dépôt (contrat 2, réserve pleine, relances), mur d'équipement au lieu de la visière (contrats 3 et 5, relance d'achat), livraison par capsule (outils commandés), sillon **clair** derrière l'outil (sol nettoyé blanc-gris, décidé le 15 décembre), rapports de débit recalés sur `Data/Balance/ere0.json` (balayette 12,5 fois la brosse, balai-brosse presque 2,5 fois la balayette, aspirateur 50 brosses).
- **14 répliques d'E0-21** fusionnées (`hub_ere0.json` supprimé) : fusée pleine, décollage (jour et nuit), livraison sur Terre, silo engorgé, fusées débloquées, capsule posée, auréole et grondement. La réplique de la capsule « en approche » est devenue « posée » : à l'achat, la ligne de l'outil passe d'abord et l'écart de 20 s la faisait toujours arriver après l'atterrissage.
- **6 répliques du QG** (proposées par E0-18) : emplacement à nettoyer (et sa forme courte), préfabriqué, Base, dépôt avancé, agence complète.
- **Ventes** : avec le hub, `vente` et `fusee_livree` arrivent ensemble à la livraison. Les six variantes forment un seul groupe `livraison`, déclenché par `fusee_livree` : une livraison n'est commentée qu'une fois. En mode sans silo (vente au dépôt), les ventes ne sont plus commentées (`pen_depot_premier` reste).
- **Conditions d'état** (nouveaux champs d'une ligne, vérifiés à la mise en file, et au moment de parler pour l'ambiance) :
  - `"si"` / `"sauf"` : une clé de drapeau ou une liste de clés (a-z, 0-9, _) qui doivent être levées / baissées. Les drapeaux sont posés par la colle avec `NarrativeDirector::SetFlag` (un drapeau jamais posé est baissé). Seul drapeau utilisé : `nuit_pas_de_tir` (voir `INTEGRATION.md`).
  - `"apres": { "evenement": nom, "nombre": N }` : la ligne attend que N événements de ce type aient été reçus (comptés avant l'événement en cours).
- **Journal de 2 h** : `make_journal.py` simule désormais le hub (vidages dans la trémie, silo, fusées de 250 g à 40 kg, vente à la livraison 90 s après le décollage, capsules, modules du QG, dépôt avancé). Ses heures restent celles d'une partie de 2 h ; l'ère 0 dure environ 1 h depuis la PR 22 (à rejouer avec un journal d'une heure quand le simulateur en fournira un).
- **Voix** : les lignes nouvelles ou changées sont revoisées par `python3 -I tools/audio/regenerer.py` (SVOX Pico, lot E0-9) ; « QG » est dit « Q G » (`art/audio/voix/prononciation.json`).

## Ce que le lot attend des autres

| Lot | Attendu | Sans lui |
|---|---|---|
| E0-12 | Le bus d'événements, `session_debut`, l'horloge de l'hôte, la pose du composant et les ancres `chantier` et `depot` | Le composant se branche sur un bus local ; marqueurs absents |
| E0-1 | `premier_m2`, `palier_surface`, `passage_refuse` ; la surface de l'équipe (cm²) à chaque image, par sa vue | Les objectifs de surface avancent seulement aux paliers |
| E0-3 | `reserve_pleine`, `depot_vide` | Pas de rappel « réserve pleine » ; contrat 2 bloqué |
| E0-4 | `vente`, `achat`, `achat_refuse`, `outil_debloque`, `machine_debloquee` (Ref 1 = autolaveuse) | Contrats 3, 5, 8 et 9 bloqués |
| E0-8 | Sites (`IHeritageQuery::GetSites`, clé `base_tranquillite`), `site_proche` / `site_quitte`, `scan` | Pas de rayon calme par position ; contrat 6 bloqué |
| E0-9 | `Data/Audio/voix_penelope.json` (`lignes` → clé → `duree_ms`) ; joue les bips, la voix, et coupe sur un Ref 2 en avance | Durées estimées depuis le texte |
| E0-7 | Lit `INarrativeView` (ou `GetObjective` / `GetSubtitle`) et `GetCurrentObjectiveDef()` pour l'unité et le type de marqueur | - |
| E0-10 | Transporte `objectif_debut` / `objectif_fin` de l'hôte vers les clients, et `ChainSave` à l'arrivée d'un joueur | Les clients restent sans objectif |

## Décisions prises dans ce lot (réversibles, à relire)

1. Les **contrats du siège** servent de tutoriel (réponse par défaut à la question ouverte du document de gameplay), sans prime en Crédits dans la slice : une prime demanderait de toucher à l'économie (E0-4) et à l'équilibrage (E0-5).
2. La chaîne est **commune à l'équipe** (un objectif pour tous, tenu par l'hôte) ; les consignes personnelles (réserve pleine, outil coupé) passent par des lignes.
3. La ligne d'Apollo 11 du GDD (« Ne nettoyez PAS les empreintes… »), humoristique, se dit à **300 m** du site, hors du rayon calme ; dans les 50 m, P.É.N.É.L.O.P.E. reste factuelle (« Ici, le 20 juillet 1969, Neil Armstrong et Buzz Aldrin ont posé le module lunaire Eagle »).
4. Marge de **30 m** autour du rayon calme pour commencer une ligne humoristique, et **coupure** si le joueur entre dans les 50 m pendant la ligne.
5. Seuils de surface des contrats (1, 100, 1 000 m²) pris sur les jalons du GDD (§3.5) ; à recaler avec le simulateur E0-5.
6. P.É.N.É.L.O.P.E. émet elle-même les bips (contrat 6) ; E0-9 les joue.

## Questions ouvertes

- **Relecture des lignes par Adrien** : `relecture_lignes.md` (critère du lot : aucune marque réelle, humour toujours dirigé vers l'entreprise).
- Faut-il une prime en Crédits Albédo par contrat (GDD §3.6 : « contrats du siège ») ? Si oui, plus tard, avec E0-4 et E0-5.
- Le `Data/` à la racine du projet n'est pas encore empaqueté dans un build (point commun à E0-3, E0-4, E0-5 et E0-6, voir `INTEGRATION.md`).

# Équilibrage de l'ère 0 : rapport du simulateur

*Fichier généré par `tools/progsim` (lot E0-5). Ne pas le modifier à la main : changer `PanselinosPOC/Data/Balance/ere0.json` ou `tools/progsim/profils.json`, puis lancer `python3 -I tools/progsim/regenerer_rapport.py`. Les choix et leurs raisons sont dans [README.md](README.md).*

- Données : `PanselinosPOC/Data/Balance/ere0.json` ; bots et scénarios : `tools/progsim/profils.json`.
- 20 parties par scénario (graines 1 à 20), pas de 100 ms, entiers seulement. Empreinte de l'étude : `ead5ccc980d0c2c4` (identique sur toute machine pour les mêmes données).
- Durées : médiane, puis plus courte et plus longue des 20 parties.

## Verdict

**Tous les critères du lot sont tenus.**

| Critère | Seuil | Mesure | |
|---|---|---|---|
| Premier m², 4 appliqués | entre 1 et 5 min (GDD §3.5 : 5 min au plus ; plus tôt depuis le 15 décembre) | 1 min 42 s à 1 min 59 s (médiane 1 min 47 s) | OK |
| Parking de 10³ m², 4 appliqués | entre 8 et 20 min (Proposition du 15 décembre ; GDD §3.5 : 1 h, à recaler) | 11 min 54 s à 12 min 36 s (médiane 12 min 04 s) | OK |
| Autolaveuse achetée, 4 appliqués | entre 55 et 65 min (cible ~1 h décidée le 15 décembre, ± 5 min) | 59 min 01 s à 1h02 (médiane 1h00) | OK |
| Autolaveuse achetée, 4 flâneurs | entre 40 et 180 min (GDD §8.2 : 1 à 3 h ; plancher à 40 min, cible de 1 h décidée le 15 décembre) | 1h27 à 1h34 (médiane 1h32) | OK |
| Autolaveuse achetée, 4 optimiseurs | entre 40 et 180 min (GDD §8.2 : 1 à 3 h ; plancher à 40 min, cible de 1 h décidée le 15 décembre) | 44 min 52 s à 47 min 22 s (médiane 46 min 04 s) | OK |
| Autolaveuse achetée, équipe mixte de 4 | entre 40 et 180 min (GDD §8.2 : 1 à 3 h ; plancher à 40 min, cible de 1 h décidée le 15 décembre) | 58 min 27 s à 1h02 (médiane 59 min 57 s) | OK |
| Plus long intervalle sans déblocage, 4 appliqués | 45 min au plus (GDD §3.5, règle 1) | au pire 23 min 30 s (médiane 20 min 47 s) | OK |
| Plus long intervalle sans déblocage, 4 flâneurs | 45 min au plus (GDD §3.5, règle 1) | au pire 34 min 04 s (médiane 31 min 19 s) | OK |
| Plus long intervalle sans déblocage, 4 optimiseurs | 45 min au plus (GDD §3.5, règle 1) | au pire 18 min 41 s (médiane 18 min 05 s) | OK |
| Plus long intervalle sans déblocage, équipe mixte de 4 | 45 min au plus (GDD §3.5, règle 1) | au pire 24 min 34 s (médiane 23 min 12 s) | OK |
| Un bot qui attend progresse moins que tout bot actif (3 appliqués + 1 attentiste) | m² de l'attentiste < m² de chaque actif, toutes graines (GDD §3.5, règle 5) | attentiste 0 m², actif le moins avancé 8713 m² | OK |
| Les améliorations facultatives se remboursent (appliqués contre économes) | autolaveuse plus tôt en achetant tout que les seuls prérequis, à chaque graine (Proposition, règle 5) | économes : 1h05 à 1h08 (médiane 1h07) ; avance des appliqués au pire 4 min 33 s | OK |

## Tous les scénarios

Les scénarios à 1, 2 et 8 joueurs sont rapportés sans seuil (découpage). « Marche » : part du temps actif passée à marcher entre le front et le dépôt (seuil du document de gameplay : moins de 20 %).

| Scénario | Premier m² | Parking 10³ m² | Autolaveuse | Plus long intervalle (pire) | Marche | Débit nominal final | Surface à la fin |
|---|---|---|---|---|---|---|---|
| 4 appliqués | 1 min 47 s (1 min 42 s à 1 min 59 s) | 12 min 04 s (11 min 54 s à 12 min 36 s) | 1h00 (59 min 01 s à 1h02) | 23 min 30 s | 15 % | 21.87 m²/s | 27 670 m² |
| 4 flâneurs | 3 min 20 s (3 min 15 s à 3 min 31 s) | 19 min 57 s (19 min 20 s à 21 min 36 s) | 1h32 (1h27 à 1h34) | 34 min 04 s | 12 % | 18.74 m²/s | 27 213 m² |
| 4 optimiseurs | 1 min 00 s (0 min 55 s à 1 min 13 s) | 9 min 17 s (9 min 06 s à 9 min 40 s) | 46 min 04 s (44 min 52 s à 47 min 22 s) | 18 min 41 s | 15 % | 21.87 m²/s | 26 903 m² |
| équipe mixte de 4 | 1 min 14 s (1 min 02 s à 1 min 32 s) | 12 min 23 s (12 min 00 s à 12 min 49 s) | 59 min 57 s (58 min 27 s à 1h02) | 24 min 34 s | 16 % | 21.09 m²/s | 26 179 m² |
| 4 économes | 1 min 47 s (1 min 42 s à 1 min 59 s) | 13 min 05 s (12 min 57 s à 13 min 36 s) | 1h07 (1h05 à 1h08) | 40 min 05 s | 23 % | 14.00 m²/s | 21 015 m² |
| 3 appliqués et 1 attentiste | 1 min 50 s (1 min 42 s à 2 min 03 s) | 15 min 13 s (14 min 57 s à 15 min 44 s) | 1h19 (1h17 à 1h22) | 31 min 19 s | 15 % | 16.40 m²/s | 28 413 m² |
| 1 appliqué seul | 2 min 02 s (1 min 51 s à 2 min 20 s) | 42 min 57 s (41 min 50 s à 44 min 51 s) | 3h27 (3h22 à 3h36) | 1h26 | 15 % | 5.47 m²/s | 26 035 m² |
| 2 appliqués | 1 min 53 s (1 min 45 s à 2 min 09 s) | 21 min 17 s (20 min 45 s à 22 min 05 s) | 1h49 (1h46 à 1h53) | 46 min 26 s | 15 % | 10.93 m²/s | 26 409 m² |
| 8 appliqués | 1 min 42 s (1 min 38 s à 1 min 51 s) | 7 min 25 s (7 min 21 s à 7 min 35 s) | 36 min 06 s (35 min 12 s à 36 min 46 s) | 10 min 52 s | 18 % | 43.74 m²/s | 30 263 m² |

## Partie de référence : 4 joueurs appliqués, graine 1

Premier m² à 1 min 45 s, parking à 12 min 02 s, autolaveuse à 59 min 01 s. Courbe minute par minute : [ere0_reference.csv](ere0_reference.csv).

| Heure | Achat | Effet | Coût | Écart avec l'achat précédent |
|---|---|---|---|---|
| 4 min 13 s | `balayette` | débloque balayette | 150 CA | 4 min 13 s |
| 6 min 15 s | `balayette_bac` | balayette : réserve ×2.00 | 400 CA | 2 min 02 s |
| 13 min 40 s | `balai_brosse` | débloque balai-brosse | 9 000 CA | 7 min 24 s |
| 16 min 10 s | `balai_sac` | balai-brosse : réserve ×2.00 | 3 500 CA | 2 min 30 s |
| 19 min 02 s | `balai_large` | balai-brosse : largeur ×1.50 | 5 000 CA | 2 min 52 s |
| 27 min 35 s | `aspirateur_dorsal` | débloque aspirateur dorsal | 35 000 CA | 8 min 33 s |
| 28 min 39 s | `aspirateur_cyclone` | aspirateur dorsal : réserve ×2.00 | 8 000 CA | 1 min 03 s |
| 32 min 01 s | `filtres_apollo` | aspirateur dorsal : réserve ×1.50 | 6 000 CA + 1 DP | 3 min 21 s |
| 36 min 23 s | `aspirateur_suceur_1` | aspirateur dorsal : largeur ×1.25 | 12 000 CA | 4 min 22 s |
| 39 min 07 s | `aspirateur_suceur_2` | aspirateur dorsal : largeur ×1.25 | 18 000 CA | 2 min 44 s |
| 59 min 01 s | `autolaveuse` | débloque l'autolaveuse (fin de la slice) | 160 000 CA + 1 000 PC | 19 min 54 s |

| Minute | Surface d'équipe | Débit nominal d'équipe | Distance front-dépôt | Crédits en caisse | Points de Certification |
|---|---|---|---|---|---|
| 0 | 0 m² | 0.00 m²/s | 25 m | 0 | 0 |
| 10 | 738 m² | 3.50 m²/s | 40 m | 4 490 | 72 |
| 20 | 3 112 m² | 12.60 m²/s | 56 m | 1 390 | 304 |
| 30 | 7 180 m² | 13.65 m²/s | 72 m | 2 390 | 710 |
| 40 | 12 623 m² | 21.87 m²/s | 88 m | 6 390 | 1 250 |
| 50 | 20 387 m² | 21.87 m²/s | 105 m | 78 390 | 2 023 |

## Débit de l'équipe en fin d'ère 0 et cible de 10 m²/s du GDD

Le GDD (§3.4.2) vise ~10 m²/s pour l'équipe en ère 0 ; 4 aspirateurs sans amélioration font 14.0 m²/s à leur vitesse de tête (au GDD §3.4.1 : 3,2 m²/s ; depuis le 15 décembre 2026, la tête nettoie en pleine largeur jusqu'à la marche).

- Débit nominal (largeur × vitesse des outils tenus, Matrice comprise) au moment de l'achat de l'autolaveuse : **21.87 m²/s** (médiane), soit 219 % de la cible.
- Débit réellement tenu sur les 10 dernières minutes (efficacité des joueurs, marche au dépôt) : **11.97 m²/s**.
- Surface nettoyée par l'équipe à l'achat de l'autolaveuse : **27 670 m²** à 1h00. Le GDD (§3.5) place le stade de 10⁴ m² à 3 h, en ère 1 : voir la section « Écart avec le jalon du stade » du README.

## Matrice de l'ère 0

| Nœud | Coût | Prérequis | Effet | Chemin de l'autolaveuse |
|---|---|---|---|---|
| `balayette` | 150 CA | aucun | débloque balayette | oui |
| `balayette_bac` | 400 CA | `balayette` | balayette : réserve ×2.00 | facultatif |
| `balai_brosse` | 9 000 CA | `balayette` | débloque balai-brosse | oui |
| `balai_large` | 5 000 CA | `balai_brosse` | balai-brosse : largeur ×1.50 | facultatif |
| `balai_sac` | 3 500 CA | `balai_brosse` | balai-brosse : réserve ×2.00 | facultatif |
| `aspirateur_dorsal` | 35 000 CA | `balai_brosse` | débloque aspirateur dorsal | oui |
| `aspirateur_suceur_1` | 12 000 CA | `aspirateur_dorsal` | aspirateur dorsal : largeur ×1.25 | facultatif |
| `aspirateur_suceur_2` | 18 000 CA | `aspirateur_suceur_1` | aspirateur dorsal : largeur ×1.25 | facultatif |
| `aspirateur_cyclone` | 8 000 CA | `aspirateur_dorsal` | aspirateur dorsal : réserve ×2.00 | facultatif |
| `filtres_apollo` | 6 000 CA + 1 DP | `aspirateur_dorsal` | aspirateur dorsal : réserve ×1.50 | facultatif |
| `autolaveuse` | 160 000 CA + 1 000 PC | `aspirateur_dorsal` | débloque l'autolaveuse (fin de la slice) | oui |

CA : Crédits Albédo ; PC : Points de Certification (1 point pour 10 m² nettoyés) ; DP : Dossiers Patrimoine (1 par scan).

## Outils de base

| Outil | Largeur | Vitesse de tête | Débit | Réserve | Surface pour la remplir |
|---|---|---|---|---|---|
| brosse à dents | 2 cm | 350 cm/s | 0.070 m²/s | 300 g | 3.0 m² |
| balayette | 25 cm | 350 cm/s | 0.875 m²/s | 6 000 g | 60.0 m² |
| balai-brosse | 60 cm | 350 cm/s | 2.100 m²/s | 20 000 g | 200.0 m² |
| aspirateur dorsal | 100 cm | 350 cm/s | 3.500 m²/s | 40 000 g | 400.0 m² |

Poussière : 100 g/m² ; prix de la poussière brute : 100 CA/kg, soit 10.0 CA par m² nettoyé.

## Bots

| Profil | Accueil | Efficacité | Marche | Allure en nettoyant | Flânerie | Scan d'Apollo 11 | Achats |
|---|---|---|---|---|---|---|---|
| appliqué | 1 min 30 s | 70 % | 3.0 m/s | 3.5 m/s au plus | non | après 25 min 00 s | le moins cher d'abord |
| attentiste | ne joue pas | | | | | | |
| appliqué économe | 1 min 30 s | 70 % | 3.0 m/s | 3.5 m/s au plus | non | après 25 min 00 s | prérequis de l'autolaveuse seulement |
| flâneur | 3 min 00 s | 60 % | 2.5 m/s | 3.0 m/s au plus | 2 min 00 s toutes les 15 min 00 s | après 10 min 00 s | le moins cher d'abord |
| optimiseur | 0 min 45 s | 85 % | 5.0 m/s | 9.0 m/s au plus | non | après 1h00 | meilleur gain par Crédit, épargne |

Monde : premier coin nettoyé à 25 m du dépôt, 5 s au dépôt, Apollo 11 à 300 m du dépôt, certification toutes les 10 s ; aléa par graine : efficacité ± 5 %, accueil + 0 à 30 s.

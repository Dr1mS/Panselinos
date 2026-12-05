# Équilibrage de l'ère 0 : rapport du simulateur

*Fichier généré par `tools/progsim` (lot E0-5). Ne pas le modifier à la main : changer `PanselinosPOC/Data/Balance/ere0.json` ou `tools/progsim/profils.json`, puis lancer `python3 -I tools/progsim/regenerer_rapport.py`. Les choix et leurs raisons sont dans [README.md](README.md).*

- Données : `PanselinosPOC/Data/Balance/ere0.json` ; bots et scénarios : `tools/progsim/profils.json`.
- 20 parties par scénario (graines 1 à 20), pas de 100 ms, entiers seulement. Empreinte de l'étude : `0503717a6bf45cc0` (identique sur toute machine pour les mêmes données).
- Durées : médiane, puis plus courte et plus longue des 20 parties.

## Verdict

**Tous les critères du lot sont tenus.**

| Critère | Seuil | Mesure | |
|---|---|---|---|
| Premier m², 4 appliqués | entre 4 et 6 min (GDD §3.5 : 5 min) | 4 min 37 s à 4 min 58 s (médiane 4 min 42 s) | OK |
| Parking de 10³ m², 4 appliqués | entre 45 et 75 min (GDD §3.5 : 1 h) | 53 min 04 s à 55 min 40 s (médiane 53 min 44 s) | OK |
| Autolaveuse achetée, 4 appliqués | entre 110 et 130 min (cible 2 h du découpage, ± 10 min) | 2h01 à 2h06 (médiane 2h02) | OK |
| Autolaveuse achetée, 4 flâneurs | entre 60 et 180 min (gate VS, GDD §8.2 : 1 à 3 h) | 2h39 à 2h47 (médiane 2h43) | OK |
| Autolaveuse achetée, 4 optimiseurs | entre 60 et 180 min (gate VS, GDD §8.2 : 1 à 3 h) | 1h29 à 1h32 (médiane 1h30) | OK |
| Autolaveuse achetée, équipe mixte de 4 | entre 60 et 180 min (gate VS, GDD §8.2 : 1 à 3 h) | 1h59 à 2h06 (médiane 2h02) | OK |
| Plus long intervalle sans déblocage, 4 appliqués | 45 min au plus (GDD §3.5, règle 1) | au pire 20 min 25 s (médiane 19 min 51 s) | OK |
| Plus long intervalle sans déblocage, 4 flâneurs | 45 min au plus (GDD §3.5, règle 1) | au pire 27 min 30 s (médiane 25 min 42 s) | OK |
| Plus long intervalle sans déblocage, 4 optimiseurs | 45 min au plus (GDD §3.5, règle 1) | au pire 20 min 54 s (médiane 19 min 03 s) | OK |
| Plus long intervalle sans déblocage, équipe mixte de 4 | 45 min au plus (GDD §3.5, règle 1) | au pire 20 min 37 s (médiane 18 min 47 s) | OK |
| Un bot qui attend progresse moins que tout bot actif (3 appliqués + 1 attentiste) | m² de l'attentiste < m² de chaque actif, toutes graines (GDD §3.5, règle 5) | attentiste 0 m², actif le moins avancé 4220 m² | OK |
| Les améliorations facultatives se remboursent (appliqués contre économes) | autolaveuse plus tôt en achetant tout que les seuls prérequis, à chaque graine (Proposition, règle 5) | économes : 2h42 à 2h49 (médiane 2h44) ; avance des appliqués au pire 40 min 33 s | OK |

## Tous les scénarios

Les scénarios à 1, 2 et 8 joueurs sont rapportés sans seuil (découpage). « Marche » : part du temps actif passée à marcher entre le front et le dépôt (seuil du document de gameplay : moins de 20 %).

| Scénario | Premier m² | Parking 10³ m² | Autolaveuse | Plus long intervalle (pire) | Marche | Débit nominal final | Surface à la fin |
|---|---|---|---|---|---|---|---|
| 4 appliqués | 4 min 42 s (4 min 37 s à 4 min 58 s) | 53 min 44 s (53 min 04 s à 55 min 40 s) | 2h02 (2h01 à 2h06) | 20 min 25 s | 16 % | 10.80 m²/s | 13 362 m² |
| 4 flâneurs | 7 min 09 s (6 min 39 s à 8 min 11 s) | 1h12 (1h10 à 1h14) | 2h43 (2h39 à 2h47) | 27 min 30 s | 14 % | 10.80 m²/s | 13 340 m² |
| 4 optimiseurs | 3 min 25 s (3 min 21 s à 3 min 40 s) | 42 min 23 s (41 min 44 s à 43 min 35 s) | 1h30 (1h29 à 1h32) | 20 min 54 s | 15 % | 10.80 m²/s | 12 631 m² |
| équipe mixte de 4 | 4 min 46 s (4 min 38 s à 5 min 07 s) | 52 min 57 s (52 min 06 s à 54 min 38 s) | 2h02 (1h59 à 2h06) | 20 min 37 s | 14 % | 10.80 m²/s | 13 295 m² |
| 4 économes | 4 min 42 s (4 min 37 s à 4 min 58 s) | 1h09 (1h08 à 1h11) | 2h44 (2h42 à 2h49) | 1h32 | 18 % | 3.20 m²/s | 10 085 m² |
| 3 appliqués et 1 attentiste | 5 min 43 s (5 min 34 s à 5 min 59 s) | 1h09 (1h07 à 1h11) | 2h39 (2h35 à 2h43) | 26 min 50 s | 15 % | 8.10 m²/s | 13 107 m² |
| 1 appliqué seul | 14 min 26 s (13 min 44 s à 15 min 09 s) | 3h04 (2h59 à 3h12) | 7h19 (7h07 à 7h37) | 1h19 | 16 % | 2.70 m²/s | 12 851 m² |
| 2 appliqués | 8 min 07 s (7 min 48 s à 8 min 28 s) | 1h38 (1h35 à 1h41) | 3h50 (3h41 à 3h57) | 39 min 41 s | 16 % | 5.40 m²/s | 12 953 m² |
| 8 appliqués | 3 min 14 s (3 min 10 s à 3 min 21 s) | 31 min 18 s (30 min 59 s à 31 min 43 s) | 1h09 (1h08 à 1h10) | 11 min 05 s | 15 % | 21.60 m²/s | 14 045 m² |

## Partie de référence : 4 joueurs appliqués, graine 1

Premier m² à 4 min 41 s, parking à 53 min 41 s, autolaveuse à 2h01. Courbe minute par minute : [ere0_reference.csv](ere0_reference.csv).

| Heure | Achat | Effet | Coût | Écart avec l'achat précédent |
|---|---|---|---|---|
| 6 min 55 s | `balayette` | débloque balayette | 15 CA | 6 min 55 s |
| 14 min 12 s | `balayette_poils_1` | balayette : vitesse de tête ×1.50 | 150 CA | 7 min 17 s |
| 16 min 21 s | `balayette_poils_2` | balayette : vitesse de tête ×1.50 | 225 CA | 2 min 08 s |
| 20 min 40 s | `balayette_bac` | balayette : réserve ×2.00 | 600 CA | 4 min 18 s |
| 40 min 40 s | `balai_brosse` | débloque balai-brosse | 2 800 CA | 20 min 00 s |
| 47 min 01 s | `balai_sac` | balai-brosse : réserve ×2.00 | 2 000 CA | 6 min 21 s |
| 52 min 27 s | `balai_large` | balai-brosse : largeur ×1.50 | 2 500 CA | 5 min 26 s |
| 1h06 | `aspirateur_dorsal` | débloque aspirateur dorsal | 9 000 CA | 13 min 47 s |
| 1h11 | `filtres_apollo` | aspirateur dorsal : réserve ×1.50 | 3 000 CA + 1 DP | 4 min 45 s |
| 1h17 | `aspirateur_cyclone` | aspirateur dorsal : réserve ×2.00 | 7 000 CA | 6 min 23 s |
| 1h25 | `aspirateur_suceur_1` | aspirateur dorsal : largeur ×1.50 | 10 000 CA | 7 min 39 s |
| 1h35 | `aspirateur_suceur_2` | aspirateur dorsal : largeur ×1.50 | 15 000 CA | 10 min 43 s |
| 1h42 | `aspirateur_turbine` | aspirateur dorsal : vitesse de tête ×1.50 | 16 000 CA | 6 min 34 s |
| 2h01 | `autolaveuse` | débloque l'autolaveuse (fin de la slice) | 60 000 CA + 1 000 PC | 19 min 16 s |

| Minute | Surface d'équipe | Débit nominal d'équipe | Distance front-dépôt | Crédits en caisse | Points de Certification |
|---|---|---|---|---|---|
| 0 | 0 m² | 0.00 m²/s | 25 m | 0 | 0 |
| 10 | 7 m² | 0.06 m²/s | 26 m | 51 | 0 |
| 20 | 101 m² | 0.45 m²/s | 30 m | 538 | 9 |
| 30 | 243 m² | 0.45 m²/s | 33 m | 1 188 | 24 |
| 40 | 398 m² | 0.45 m²/s | 36 m | 2 788 | 39 |
| 50 | 797 m² | 1.20 m²/s | 40 m | 1 388 | 79 |
| 60 | 1 400 m² | 1.80 m²/s | 46 m | 4 288 | 139 |
| 70 | 2 106 m² | 3.20 m²/s | 50 m | 2 688 | 208 |
| 80 | 3 300 m² | 3.20 m²/s | 57 m | 688 | 327 |
| 90 | 4 797 m² | 4.80 m²/s | 64 m | 5 088 | 476 |
| 100 | 6 749 m² | 7.20 m²/s | 71 m | 14 088 | 672 |
| 110 | 9 666 m² | 10.80 m²/s | 80 m | 26 888 | 962 |
| 120 | 12 821 m² | 10.80 m²/s | 88 m | 55 688 | 1 274 |

## Débit de l'équipe en fin d'ère 0 et cible de 10 m²/s du GDD

Le GDD (§3.4.2) vise ~10 m²/s pour l'équipe en ère 0 ; 4 aspirateurs sans amélioration font 3,2 m²/s. Réponse par défaut validée : la Matrice comble l'écart.

- Débit nominal (largeur × vitesse des outils tenus, Matrice comprise) au moment de l'achat de l'autolaveuse : **10.80 m²/s** (médiane), soit 108 % de la cible.
- Débit réellement tenu sur les 10 dernières minutes (efficacité des joueurs, marche au dépôt) : **5.05 m²/s**.
- Surface nettoyée par l'équipe à l'achat de l'autolaveuse : **13 362 m²** à 2h02. Le GDD (§3.5) place le stade de 10⁴ m² à 3 h, en ère 1 : voir la section « Écart avec le jalon du stade » du README.

## Matrice de l'ère 0

| Nœud | Coût | Prérequis | Effet | Chemin de l'autolaveuse |
|---|---|---|---|---|
| `balayette` | 15 CA | aucun | débloque balayette | oui |
| `balayette_poils_1` | 150 CA | `balayette` | balayette : vitesse de tête ×1.50 | facultatif |
| `balayette_poils_2` | 225 CA | `balayette_poils_1` | balayette : vitesse de tête ×1.50 | facultatif |
| `balayette_bac` | 600 CA | `balayette` | balayette : réserve ×2.00 | facultatif |
| `balai_brosse` | 2 800 CA | `balayette` | débloque balai-brosse | oui |
| `balai_large` | 2 500 CA | `balai_brosse` | balai-brosse : largeur ×1.50 | facultatif |
| `balai_sac` | 2 000 CA | `balai_brosse` | balai-brosse : réserve ×2.00 | facultatif |
| `aspirateur_dorsal` | 9 000 CA | `balai_brosse` | débloque aspirateur dorsal | oui |
| `aspirateur_suceur_1` | 10 000 CA | `aspirateur_dorsal` | aspirateur dorsal : largeur ×1.50 | facultatif |
| `aspirateur_suceur_2` | 15 000 CA | `aspirateur_suceur_1` | aspirateur dorsal : largeur ×1.50 | facultatif |
| `aspirateur_turbine` | 16 000 CA | `aspirateur_dorsal` | aspirateur dorsal : vitesse de tête ×1.50 | facultatif |
| `aspirateur_cyclone` | 7 000 CA | `aspirateur_dorsal` | aspirateur dorsal : réserve ×2.00 | facultatif |
| `filtres_apollo` | 3 000 CA + 1 DP | `aspirateur_dorsal` | aspirateur dorsal : réserve ×1.50 | facultatif |
| `autolaveuse` | 60 000 CA + 1 000 PC | `aspirateur_dorsal` | débloque l'autolaveuse (fin de la slice) | oui |

CA : Crédits Albédo ; PC : Points de Certification (1 point pour 10 m² nettoyés) ; DP : Dossiers Patrimoine (1 par scan).

## Outils de base

| Outil | Largeur | Vitesse de tête | Débit | Réserve | Surface pour la remplir |
|---|---|---|---|---|---|
| brosse à dents | 2 cm | 10 cm/s | 0.002 m²/s | 40 g | 0.4 m² |
| balayette | 25 cm | 20 cm/s | 0.050 m²/s | 500 g | 5.0 m² |
| balai-brosse | 60 cm | 50 cm/s | 0.300 m²/s | 3 000 g | 30.0 m² |
| aspirateur dorsal | 100 cm | 80 cm/s | 0.800 m²/s | 8 000 g | 80.0 m² |

Poussière : 100 g/m² ; prix de la poussière brute : 100 CA/kg, soit 10.0 CA par m² nettoyé.

## Bots

| Profil | Accueil | Efficacité | Marche | Flânerie | Scan d'Apollo 11 | Achats |
|---|---|---|---|---|---|---|
| appliqué | 1 min 30 s | 70 % | 3.0 m/s | non | après 25 min 00 s | le moins cher d'abord |
| attentiste | ne joue pas | | | | | |
| appliqué économe | 1 min 30 s | 70 % | 3.0 m/s | non | après 25 min 00 s | prérequis de l'autolaveuse seulement |
| flâneur | 3 min 00 s | 60 % | 2.5 m/s | 2 min 00 s toutes les 15 min 00 s | après 10 min 00 s | le moins cher d'abord |
| optimiseur | 0 min 45 s | 85 % | 5.0 m/s | non | après 1h00 | meilleur gain par Crédit, épargne |

Monde : premier coin nettoyé à 25 m du dépôt, 5 s au dépôt, Apollo 11 à 300 m du dépôt, certification toutes les 10 s ; aléa par graine : efficacité ± 5 %, accueil + 0 à 30 s.

# Équilibrage de l'ère 0 : rapport du simulateur

*Fichier généré par `tools/progsim` (lot E0-5). Ne pas le modifier à la main : changer `PanselinosPOC/Data/Balance/ere0.json` ou `tools/progsim/profils.json`, puis lancer `python3 -I tools/progsim/regenerer_rapport.py`. Les choix et leurs raisons sont dans [README.md](README.md).*

- Données : `PanselinosPOC/Data/Balance/ere0.json` ; bots et scénarios : `tools/progsim/profils.json` ; fusées (lot E0-16) : `PanselinosPOC/Data/Launch/ere0.json`.
- 20 parties par scénario (graines 1 à 20), pas de 100 ms, entiers seulement. Empreinte de l'étude : `5ed4b97fbb23a4c4` (identique sur toute machine pour les mêmes données).
- Durées : médiane, puis plus courte et plus longue des 20 parties.

## Verdict

**Tous les critères du lot sont tenus.**

| Critère | Seuil | Mesure | |
|---|---|---|---|
| Premier m², 4 appliqués | entre 1 et 5 min (GDD §3.5 : 5 min au plus ; plus tôt depuis le 15 décembre) | 1 min 42 s à 1 min 59 s (médiane 1 min 47 s) | OK |
| Parking de 10³ m², 4 appliqués | entre 8 et 20 min (Proposition du 15 décembre ; GDD §3.5 : 1 h, à recaler) | 13 min 14 s à 15 min 04 s (médiane 13 min 35 s) | OK |
| Autolaveuse achetée, 4 appliqués | entre 55 et 65 min (cible ~1 h décidée le 15 décembre, ± 5 min) | 1h00 à 1h04 (médiane 1h02) | OK |
| Autolaveuse achetée, 4 flâneurs | entre 40 et 180 min (GDD §8.2 : 1 à 3 h ; plancher à 40 min, cible de 1 h décidée le 15 décembre) | 1h26 à 1h32 (médiane 1h29) | OK |
| Autolaveuse achetée, 4 optimiseurs | entre 40 et 180 min (GDD §8.2 : 1 à 3 h ; plancher à 40 min, cible de 1 h décidée le 15 décembre) | 43 min 37 s à 46 min 49 s (médiane 45 min 23 s) | OK |
| Autolaveuse achetée, équipe mixte de 4 | entre 40 et 180 min (GDD §8.2 : 1 à 3 h ; plancher à 40 min, cible de 1 h décidée le 15 décembre) | 57 min 46 s à 1h02 (médiane 59 min 43 s) | OK |
| Plus long intervalle sans déblocage, 4 appliqués | 45 min au plus (GDD §3.5, règle 1) | au pire 19 min 20 s (médiane 16 min 39 s) | OK |
| Plus long intervalle sans déblocage, 4 flâneurs | 45 min au plus (GDD §3.5, règle 1) | au pire 28 min 03 s (médiane 23 min 59 s) | OK |
| Plus long intervalle sans déblocage, 4 optimiseurs | 45 min au plus (GDD §3.5, règle 1) | au pire 16 min 20 s (médiane 15 min 05 s) | OK |
| Plus long intervalle sans déblocage, équipe mixte de 4 | 45 min au plus (GDD §3.5, règle 1) | au pire 18 min 42 s (médiane 17 min 43 s) | OK |
| Premiers Crédits du joueur seul (1 appliqué, vente par fusée) | 6 min au plus (plan du hub, réponse n° 4 : environ 5 min) | 4 min 20 s à 4 min 53 s (médiane 4 min 33 s) | OK |
| Un bot qui attend progresse moins que tout bot actif (3 appliqués + 1 attentiste) | m² de l'attentiste < m² de chaque actif, toutes graines (GDD §3.5, règle 5) | attentiste 0 m², actif le moins avancé 8282 m² | OK |
| Les améliorations facultatives se remboursent (appliqués contre économes) | autolaveuse plus tôt, en médiane, en achetant tout que les seuls prérequis (Proposition, règle 5 ; par graine avant le hub) | appliqués 1h02, économes 1h04 (médianes) ; appliqués devant à 19 graines sur 20 | OK |

## Tous les scénarios

Les scénarios à 1, 2 et 8 joueurs sont rapportés sans seuil (découpage). « Marche » : part du temps actif passée à marcher entre le front et le dépôt (seuil du document de gameplay : moins de 20 %).

| Scénario | Premier m² | Parking 10³ m² | Autolaveuse | Plus long intervalle (pire) | Marche | Débit nominal final | Surface à la fin |
|---|---|---|---|---|---|---|---|
| 4 appliqués | 1 min 47 s (1 min 42 s à 1 min 59 s) | 13 min 35 s (13 min 14 s à 15 min 04 s) | 1h02 (1h00 à 1h04) | 19 min 20 s | 16 % | 21.87 m²/s | 28 684 m² |
| 4 flâneurs | 3 min 20 s (3 min 15 s à 3 min 31 s) | 20 min 53 s (19 min 39 s à 22 min 50 s) | 1h29 (1h26 à 1h32) | 28 min 03 s | 12 % | 18.74 m²/s | 27 668 m² |
| 4 optimiseurs | 1 min 00 s (0 min 55 s à 1 min 13 s) | 11 min 12 s (10 min 54 s à 11 min 32 s) | 45 min 23 s (43 min 37 s à 46 min 49 s) | 16 min 20 s | 20 % | 21.87 m²/s | 23 812 m² |
| équipe mixte de 4 | 1 min 14 s (1 min 02 s à 1 min 32 s) | 13 min 47 s (13 min 06 s à 14 min 28 s) | 59 min 43 s (57 min 46 s à 1h02) | 18 min 42 s | 17 % | 21.09 m²/s | 26 395 m² |
| 4 économes | 1 min 47 s (1 min 42 s à 1 min 59 s) | 15 min 02 s (14 min 34 s à 15 min 43 s) | 1h04 (1h03 à 1h06) | 32 min 20 s | 23 % | 14.00 m²/s | 19 064 m² |
| 4 collectionneurs | 1 min 47 s (1 min 42 s à 1 min 59 s) | 13 min 35 s (13 min 14 s à 15 min 04 s) | 1h08 (1h07 à 1h12) | 16 min 19 s | 15 % | 24.05 m²/s | 36 193 m² |
| 3 appliqués et 1 attentiste | 1 min 50 s (1 min 42 s à 2 min 03 s) | 16 min 31 s (16 min 04 s à 17 min 02 s) | 1h15 (1h13 à 1h17) | 23 min 29 s | 15 % | 16.40 m²/s | 27 220 m² |
| 1 appliqué seul | 2 min 02 s (1 min 51 s à 2 min 20 s) | 40 min 45 s (39 min 40 s à 42 min 10 s) | 3h12 (3h03 à 3h18) | 1h05 | 14 % | 5.47 m²/s | 25 046 m² |
| 2 appliqués | 1 min 53 s (1 min 45 s à 2 min 09 s) | 21 min 48 s (21 min 21 s à 22 min 44 s) | 1h43 (1h40 à 1h47) | 32 min 10 s | 14 % | 10.93 m²/s | 25 497 m² |
| 8 appliqués | 1 min 42 s (1 min 38 s à 1 min 51 s) | 10 min 00 s (9 min 53 s à 10 min 11 s) | 42 min 11 s (40 min 47 s à 43 min 33 s) | 13 min 08 s | 19 % | 43.74 m²/s | 35 483 m² |

## Hub : fusées et silo

Depuis le 15 décembre 2026 (décision d'Adrien), vider au dépôt ne vend plus : la poussière va au silo, une fusée part quand elle est pleine et l'équipe est payée à son arrivée sur Terre. Le simulateur joue le vrai pas de tir du lot E0-16 et le vrai dépôt du lot E0-3 en mode silo, avec `PanselinosPOC/Data/Launch/ere0.json` : cycle de 15 s au plus court (préparation 9 s, remplissage 3 s, compte à rebours 3 s), vol de 90 s.

| Fusée | Charge | Valeur | Débit maximal du pas de tir | Nœud de la Matrice |
|---|---|---|---|---|
| `fusee_colis` | 250 g | 25 CA | 17 g/s | au départ |
| `fusee_navette_cargo` | 10 000 g | 1000 CA | 667 g/s | `fusee_navette_cargo`, 150 CA |
| `fusee_cargo` | 25 000 g | 2500 CA | 1667 g/s | `fusee_cargo`, 2 000 CA |
| `fusee_gros_porteur` | 40 000 g | 4000 CA | 2667 g/s | `fusee_gros_porteur`, 8 000 CA |

Fusée en service : la plus grosse débloquée que le silo remplit déjà, sinon le Colis. « Silo engorgé » : au moins 2 fois la plus grosse fusée débloquée en attente (P.É.N.É.L.O.P.E. invite alors à acheter la suivante, et les bots le font). Un bot dont l'achat voulu vient d'être payé rentre au QG s'il a rempli la moitié de sa réserve (Proposition).

| Scénario | Premier vidage | Premiers Crédits | Fusées par minute | Silo engorgé (total) | Silo au plus haut | Plus long intervalle entre deux paiements (pire) | Pas encore payé à la fin |
|---|---|---|---|---|---|---|---|
| 4 appliqués | 2 min 48 s (2 min 43 s à 3 min 06 s) | 4 min 24 s (4 min 19 s à 4 min 42 s) | 3.8 | 16 min 18 s | 283 kg | 6 min 55 s | 240 kg |
| 4 flâneurs | 4 min 43 s (4 min 36 s à 5 min 01 s) | 6 min 19 s (6 min 12 s à 6 min 37 s) | 3.4 | 12 min 10 s | 280 kg | 10 min 06 s | 142 kg |
| 4 optimiseurs | 1 min 49 s (1 min 44 s à 2 min 07 s) | 3 min 25 s (3 min 20 s à 3 min 43 s) | 3.9 | 7 min 55 s | 138 kg | 1 min 16 s | 173 kg |
| équipe mixte de 4 | 1 min 58 s (1 min 45 s à 2 min 17 s) | 3 min 34 s (3 min 21 s à 3 min 53 s) | 3.8 | 10 min 14 s | 213 kg | 1 min 31 s | 140 kg |
| 4 économes | 2 min 48 s (2 min 43 s à 3 min 06 s) | 4 min 24 s (4 min 19 s à 4 min 42 s) | 3.7 | 3 min 43 s | 101 kg | 2 min 07 s | 73 kg |
| 4 collectionneurs | 2 min 48 s (2 min 43 s à 3 min 06 s) | 4 min 24 s (4 min 19 s à 4 min 42 s) | 3.7 | 19 min 17 s | 364 kg | 6 min 55 s | 194 kg |
| 3 appliqués et 1 attentiste | 2 min 50 s (2 min 43 s à 3 min 08 s) | 4 min 26 s (4 min 19 s à 4 min 44 s) | 3.5 | 12 min 52 s | 244 kg | 6 min 43 s | 161 kg |
| 1 appliqué seul | 2 min 57 s (2 min 44 s à 3 min 17 s) | 4 min 33 s (4 min 20 s à 4 min 53 s) | 3.0 | 8 min 56 s | 120 kg | 7 min 22 s | 120 kg |
| 2 appliqués | 2 min 55 s (2 min 44 s à 3 min 13 s) | 4 min 31 s (4 min 20 s à 4 min 49 s) | 3.4 | 9 min 43 s | 129 kg | 6 min 59 s | 90 kg |
| 8 appliqués | 2 min 48 s (2 min 43 s à 2 min 58 s) | 4 min 24 s (4 min 19 s à 4 min 34 s) | 3.9 | 25 min 15 s | 719 kg | 2 min 44 s | 743 kg |

Médianes des 20 parties, sauf mention. « Pas encore payé à la fin » : silo, fusée sur le pas de tir et fusées en vol au moment de l'achat de l'autolaveuse (ou de la limite de durée).

## Partie de référence : 4 joueurs appliqués, graine 1

Premier m² à 1 min 45 s, parking à 13 min 28 s, autolaveuse à 1h00. Courbe minute par minute : [ere0_reference.csv](ere0_reference.csv).

| Heure | Achat | Effet | Coût | Écart avec l'achat précédent |
|---|---|---|---|---|
| 5 min 56 s | `balayette` | débloque balayette | 110 CA | 5 min 56 s |
| 7 min 42 s | `fusee_navette_cargo` | débloque la fusée fusee_navette_cargo (hub) | 150 CA | 1 min 46 s |
| 9 min 33 s | `balayette_bac` | balayette : réserve ×2.00 | 150 CA | 1 min 50 s |
| 11 min 19 s | `ressorts_mollet` | ? : largeur ×1.25 | 250 CA | 1 min 45 s |
| 11 min 19 s | `balises_equipe` | ? : largeur ×1.00 | 300 CA | 0 min 00 s |
| 11 min 19 s | `semelles_crantees` | ? : largeur ×1.15 | 400 CA | 0 min 00 s |
| 11 min 19 s | `guide_de_bande` | ? : largeur ×1.00 | 500 CA | 0 min 00 s |
| 11 min 19 s | `couleurs_equipe` | ? : largeur ×1.00 | 500 CA | 0 min 00 s |
| 11 min 47 s | `balayette_frange` | balayette : largeur ×1.40 | 700 CA | 0 min 28 s |
| 16 min 44 s | `balai_brosse` | débloque balai-brosse | 6 800 CA | 4 min 56 s |
| 16 min 58 s | `lampe_frontale` | ? : largeur ×1.00 | 800 CA | 0 min 13 s |
| 18 min 44 s | `tuyau_vidage` | ? : largeur ×3.00 | 1 200 CA | 1 min 46 s |
| 20 min 27 s | `amortisseurs` | ? : largeur ×1.00 | 1 200 CA | 1 min 43 s |
| 20 min 27 s | `balai_sac` | balai-brosse : réserve ×2.00 | 1 300 CA | 0 min 00 s |
| 23 min 14 s | `fusee_cargo` | débloque la fusée fusee_cargo (hub) | 2 000 CA | 2 min 46 s |
| 23 min 14 s | `detecteur_epaves` | ? : largeur ×1.00 | 2 000 CA | 0 min 00 s |
| 23 min 14 s | `detecteur_oublis` | ? : largeur ×1.00 | 2 500 CA | 0 min 00 s |
| 23 min 14 s | `bottes_ressort` | ? : largeur ×1.15 | 3 000 CA | 0 min 00 s |
| 25 min 43 s | `balai_large` | balai-brosse : largeur ×1.50 | 3 800 CA | 2 min 29 s |
| 32 min 04 s | `aspirateur_dorsal` | débloque aspirateur dorsal | 26 000 CA | 6 min 21 s |
| 34 min 16 s | `filtres_apollo` | aspirateur dorsal : réserve ×1.50 | 2 250 CA + 1 DP | 2 min 12 s |
| 36 min 47 s | `aspirateur_cyclone` | aspirateur dorsal : réserve ×2.00 | 3 000 CA | 2 min 31 s |
| 36 min 47 s | `longue_detente` | ? : largeur ×1.25 | 5 000 CA | 0 min 00 s |
| 36 min 47 s | `fusee_gros_porteur` | débloque la fusée fusee_gros_porteur (hub) | 8 000 CA | 0 min 00 s |
| 41 min 17 s | `aspirateur_suceur_1` | aspirateur dorsal : largeur ×1.25 | 9 000 CA | 4 min 29 s |
| 43 min 32 s | `servo_genoux` | ? : largeur ×1.09 | 10 000 CA | 2 min 15 s |
| 45 min 01 s | `aspirateur_suceur_2` | aspirateur dorsal : largeur ×1.25 | 13 500 CA | 1 min 28 s |
| 1h00 | `autolaveuse` | débloque l'autolaveuse (fin de la slice) | 130 000 CA + 1 000 PC | 15 min 06 s |

| Minute | Surface d'équipe | Débit nominal d'équipe | Distance front-dépôt | Crédits en caisse | Points de Certification |
|---|---|---|---|---|---|
| 0 | 0 m² | 0.00 m²/s | 25 m | 0 | 0 |
| 10 | 431 m² | 3.50 m²/s | 36 m | 65 | 40 |
| 20 | 2 427 m² | 8.40 m²/s | 52 m | 3 215 | 236 |
| 30 | 5 800 m² | 12.60 m²/s | 67 m | 13 990 | 570 |
| 40 | 10 987 m² | 14.00 m²/s | 84 m | 18 690 | 1 087 |
| 50 | 18 727 m² | 21.87 m²/s | 102 m | 33 840 | 1 860 |
| 60 | 27 149 m² | 21.87 m²/s | 117 m | 130 240 | 2 714 |

## Débit de l'équipe en fin d'ère 0 et cible de 10 m²/s du GDD

Le GDD (§3.4.2) vise ~10 m²/s pour l'équipe en ère 0 ; 4 aspirateurs sans amélioration font 14.0 m²/s à leur vitesse de tête (au GDD §3.4.1 : 3,2 m²/s ; depuis le 15 décembre 2026, la tête nettoie en pleine largeur jusqu'à la marche).

- Débit nominal (largeur × vitesse des outils tenus, Matrice comprise) au moment de l'achat de l'autolaveuse : **21.87 m²/s** (médiane), soit 219 % de la cible.
- Débit réellement tenu sur les 10 dernières minutes (efficacité des joueurs, marche au dépôt) : **14.10 m²/s**.
- Surface nettoyée par l'équipe à l'achat de l'autolaveuse : **28 684 m²** à 1h02. Le GDD (§3.5) place le stade de 10⁴ m² à 3 h, en ère 1 : voir la section « Écart avec le jalon du stade » du README.

## Matrice de l'ère 0

| Nœud | Coût | Prérequis | Effet | Chemin de l'autolaveuse |
|---|---|---|---|---|
| `balayette` | 110 CA | aucun | débloque balayette | oui |
| `balayette_bac` | 150 CA | `balayette` | balayette : réserve ×2.00 | facultatif |
| `balai_brosse` | 6 800 CA | `balayette` | débloque balai-brosse | oui |
| `balai_large` | 3 800 CA | `balai_brosse` | balai-brosse : largeur ×1.50 | facultatif |
| `balai_sac` | 1 300 CA | `balai_brosse` | balai-brosse : réserve ×2.00 | facultatif |
| `aspirateur_dorsal` | 26 000 CA | `balai_brosse` | débloque aspirateur dorsal | oui |
| `aspirateur_suceur_1` | 9 000 CA | `aspirateur_dorsal` | aspirateur dorsal : largeur ×1.25 | facultatif |
| `aspirateur_suceur_2` | 13 500 CA | `aspirateur_suceur_1` | aspirateur dorsal : largeur ×1.25 | facultatif |
| `aspirateur_cyclone` | 3 000 CA | `aspirateur_dorsal` | aspirateur dorsal : réserve ×2.00 | facultatif |
| `filtres_apollo` | 2 250 CA + 1 DP | `aspirateur_dorsal` | aspirateur dorsal : réserve ×1.50 | facultatif |
| `fusee_navette_cargo` | 150 CA | `balayette` | débloque la fusée fusee_navette_cargo (hub) | facultatif |
| `fusee_cargo` | 2 000 CA | `balai_brosse`, `fusee_navette_cargo` | débloque la fusée fusee_cargo (hub) | facultatif |
| `fusee_gros_porteur` | 8 000 CA | `aspirateur_dorsal`, `fusee_cargo` | débloque la fusée fusee_gros_porteur (hub) | facultatif |
| `balayette_frange` | 700 CA | `balayette` | balayette : largeur ×1.40 | facultatif |
| `tuyau_vidage` | 1 200 CA | `balai_brosse` | ? : largeur ×3.00 | facultatif |
| `semelles_crantees` | 400 CA | `balayette` | ? : largeur ×1.15 | facultatif |
| `bottes_ressort` | 3 000 CA | `semelles_crantees`, `balai_brosse` | ? : largeur ×1.15 | facultatif |
| `servo_genoux` | 10 000 CA | `bottes_ressort`, `aspirateur_dorsal` | ? : largeur ×1.09 | facultatif |
| `ressorts_mollet` | 250 CA | `balayette` | ? : largeur ×1.25 | facultatif |
| `amortisseurs` | 1 200 CA | `ressorts_mollet`, `balai_brosse` | ? : largeur ×1.00 | facultatif |
| `longue_detente` | 5 000 CA | `amortisseurs`, `aspirateur_dorsal` | ? : largeur ×1.25 | facultatif |
| `guide_de_bande` | 500 CA | `balayette` | ? : largeur ×1.00 | facultatif |
| `balises_equipe` | 300 CA | `balayette` | ? : largeur ×1.00 | facultatif |
| `detecteur_oublis` | 2 500 CA | `guide_de_bande`, `balai_brosse` | ? : largeur ×1.00 | facultatif |
| `detecteur_epaves` | 2 000 CA | `balai_brosse` | ? : largeur ×1.00 | facultatif |
| `couleurs_equipe` | 500 CA | `balayette` | ? : largeur ×1.00 | facultatif |
| `lampe_frontale` | 800 CA | `balai_brosse` | ? : largeur ×1.00 | facultatif |
| `sacoche_ventrale` | 18 000 CA | `aspirateur_dorsal` | brosse à dents : réserve ×1.50 ; balayette : réserve ×1.50 ; balai-brosse : réserve ×1.50 ; aspirateur dorsal : réserve ×1.50 | facultatif |
| `cartographe` | 20 000 CA | `detecteur_epaves`, `aspirateur_dorsal` | ? : largeur ×1.00 | facultatif |
| `gants_precision` | 30 000 CA | `aspirateur_dorsal` | brosse à dents : largeur ×1.10 ; balayette : largeur ×1.10 ; balai-brosse : largeur ×1.10 ; aspirateur dorsal : largeur ×1.10 | facultatif |
| `autolaveuse` | 130 000 CA + 1 000 PC | `aspirateur_dorsal` | débloque l'autolaveuse (fin de la slice) | oui |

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
| collectionneur | 1 min 30 s | 70 % | 3.0 m/s | 3.5 m/s au plus | non | après 25 min 00 s | le moins cher d'abord |
| appliqué économe | 1 min 30 s | 70 % | 3.0 m/s | 3.5 m/s au plus | non | après 25 min 00 s | prérequis de l'autolaveuse seulement |
| flâneur | 3 min 00 s | 60 % | 2.5 m/s | 3.0 m/s au plus | 2 min 00 s toutes les 15 min 00 s | après 10 min 00 s | le moins cher d'abord |
| optimiseur | 0 min 45 s | 85 % | 5.0 m/s | 9.0 m/s au plus | non | après 1h00 | meilleur gain par Crédit, épargne |

Monde : premier coin nettoyé à 25 m du dépôt, 5 s au dépôt, Apollo 11 à 300 m du dépôt, certification toutes les 10 s ; aléa par graine : efficacité ± 5 %, accueil + 0 à 30 s.

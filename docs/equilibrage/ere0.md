# Équilibrage de l'ère 0 : rapport du simulateur

*Fichier généré par `tools/progsim` (lot E0-5). Ne pas le modifier à la main : changer `PanselinosPOC/Data/Balance/ere0.json` ou `tools/progsim/profils.json`, puis lancer `python3 -I tools/progsim/regenerer_rapport.py`. Les choix et leurs raisons sont dans [README.md](README.md).*

- Données : `PanselinosPOC/Data/Balance/ere0.json` ; bots et scénarios : `tools/progsim/profils.json` ; fusées (lot E0-16) : `PanselinosPOC/Data/Launch/ere0.json`.
- 20 parties par scénario (graines 1 à 20), pas de 100 ms, entiers seulement. Empreinte de l'étude : `04901cf71c3c5ffc` (identique sur toute machine pour les mêmes données).
- Durées : médiane, puis plus courte et plus longue des 20 parties.

## Verdict

**Tous les critères du lot sont tenus.**

| Critère | Seuil | Mesure | |
|---|---|---|---|
| Premier m², 4 appliqués | entre 1 et 5 min (GDD §3.5 : 5 min au plus ; plus tôt depuis le 15 décembre) | 1 min 42 s à 1 min 59 s (médiane 1 min 47 s) | OK |
| Parking de 10³ m², 4 appliqués | entre 8 et 20 min (Proposition du 15 décembre ; GDD §3.5 : 1 h, à recaler) | 13 min 54 s à 15 min 00 s (médiane 14 min 23 s) | OK |
| Autolaveuse achetée, 4 appliqués | entre 55 et 65 min (cible ~1 h décidée le 15 décembre, ± 5 min) | 57 min 06 s à 1h03 (médiane 59 min 21 s) | OK |
| Autolaveuse achetée, 4 flâneurs | entre 40 et 180 min (GDD §8.2 : 1 à 3 h ; plancher à 40 min, cible de 1 h décidée le 15 décembre) | 1h23 à 1h30 (médiane 1h27) | OK |
| Autolaveuse achetée, 4 optimiseurs | entre 40 et 180 min (GDD §8.2 : 1 à 3 h ; plancher à 40 min, cible de 1 h décidée le 15 décembre) | 46 min 02 s à 48 min 07 s (médiane 47 min 04 s) | OK |
| Autolaveuse achetée, équipe mixte de 4 | entre 40 et 180 min (GDD §8.2 : 1 à 3 h ; plancher à 40 min, cible de 1 h décidée le 15 décembre) | 56 min 26 s à 1h00 (médiane 58 min 24 s) | OK |
| Plus long intervalle sans déblocage, 4 appliqués | 45 min au plus (GDD §3.5, règle 1) | au pire 20 min 53 s (médiane 19 min 26 s) | OK |
| Plus long intervalle sans déblocage, 4 flâneurs | 45 min au plus (GDD §3.5, règle 1) | au pire 30 min 52 s (médiane 27 min 10 s) | OK |
| Plus long intervalle sans déblocage, 4 optimiseurs | 45 min au plus (GDD §3.5, règle 1) | au pire 17 min 40 s (médiane 16 min 16 s) | OK |
| Plus long intervalle sans déblocage, équipe mixte de 4 | 45 min au plus (GDD §3.5, règle 1) | au pire 22 min 05 s (médiane 20 min 23 s) | OK |
| Premiers Crédits du joueur seul (1 appliqué, vente par fusée) | 6 min au plus (plan du hub, réponse n° 4 : environ 5 min) | 4 min 20 s à 4 min 53 s (médiane 4 min 33 s) | OK |
| Un bot qui attend progresse moins que tout bot actif (3 appliqués + 1 attentiste) | m² de l'attentiste < m² de chaque actif, toutes graines (GDD §3.5, règle 5) | attentiste 0 m², actif le moins avancé 7580 m² | OK |
| Les améliorations facultatives se remboursent (appliqués contre économes) | autolaveuse plus tôt, en médiane, en achetant tout que les seuls prérequis (Proposition, règle 5 ; par graine avant le hub) | appliqués 59 min 21 s, économes 1h06 (médianes) ; appliqués devant à 20 graines sur 20 | OK |

## Tous les scénarios

Les scénarios à 1, 2 et 8 joueurs sont rapportés sans seuil (découpage). « Marche » : part du temps actif passée à marcher entre le front et le dépôt (seuil du document de gameplay : moins de 20 %).

| Scénario | Premier m² | Parking 10³ m² | Autolaveuse | Plus long intervalle (pire) | Marche | Débit nominal final | Surface à la fin |
|---|---|---|---|---|---|---|---|
| 4 appliqués | 1 min 47 s (1 min 42 s à 1 min 59 s) | 14 min 23 s (13 min 54 s à 15 min 00 s) | 59 min 21 s (57 min 06 s à 1h03) | 20 min 53 s | 15 % | 21.87 m²/s | 26 379 m² |
| 4 flâneurs | 3 min 20 s (3 min 15 s à 3 min 31 s) | 21 min 42 s (20 min 33 s à 23 min 28 s) | 1h27 (1h23 à 1h30) | 30 min 52 s | 11 % | 18.74 m²/s | 25 921 m² |
| 4 optimiseurs | 1 min 00 s (0 min 55 s à 1 min 13 s) | 11 min 26 s (11 min 10 s à 11 min 48 s) | 47 min 04 s (46 min 02 s à 48 min 07 s) | 17 min 40 s | 15 % | 21.87 m²/s | 25 461 m² |
| équipe mixte de 4 | 1 min 14 s (1 min 02 s à 1 min 32 s) | 14 min 24 s (13 min 43 s à 15 min 04 s) | 58 min 24 s (56 min 26 s à 1h00) | 22 min 05 s | 16 % | 21.09 m²/s | 24 603 m² |
| 4 économes | 1 min 47 s (1 min 42 s à 1 min 59 s) | 15 min 02 s (14 min 34 s à 15 min 43 s) | 1h06 (1h04 à 1h07) | 33 min 36 s | 23 % | 14.00 m²/s | 19 797 m² |
| 3 appliqués et 1 attentiste | 1 min 50 s (1 min 42 s à 2 min 03 s) | 17 min 14 s (16 min 48 s à 17 min 53 s) | 1h12 (1h10 à 1h17) | 28 min 45 s | 13 % | 16.40 m²/s | 24 629 m² |
| 1 appliqué seul | 2 min 02 s (1 min 51 s à 2 min 20 s) | 43 min 55 s (42 min 48 s à 45 min 04 s) | 3h01 (2h57 à 3h07) | 1h12 | 13 % | 5.47 m²/s | 22 506 m² |
| 2 appliqués | 1 min 53 s (1 min 45 s à 2 min 09 s) | 23 min 33 s (22 min 43 s à 25 min 02 s) | 1h40 (1h36 à 1h45) | 39 min 40 s | 13 % | 10.93 m²/s | 23 993 m² |
| 8 appliqués | 1 min 42 s (1 min 38 s à 1 min 51 s) | 9 min 58 s (9 min 51 s à 10 min 09 s) | 40 min 28 s (39 min 40 s à 41 min 04 s) | 10 min 55 s | 17 % | 43.74 m²/s | 31 892 m² |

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
| 4 appliqués | 2 min 48 s (2 min 43 s à 3 min 06 s) | 4 min 24 s (4 min 19 s à 4 min 42 s) | 3.6 | 14 min 24 s | 324 kg | 7 min 16 s | 228 kg |
| 4 flâneurs | 4 min 43 s (4 min 36 s à 5 min 01 s) | 6 min 19 s (6 min 12 s à 6 min 37 s) | 3.2 | 11 min 01 s | 279 kg | 10 min 10 s | 203 kg |
| 4 optimiseurs | 1 min 49 s (1 min 44 s à 2 min 07 s) | 3 min 25 s (3 min 20 s à 3 min 43 s) | 3.8 | 15 min 56 s | 281 kg | 2 min 09 s | 205 kg |
| équipe mixte de 4 | 1 min 58 s (1 min 45 s à 2 min 17 s) | 3 min 34 s (3 min 21 s à 3 min 53 s) | 3.7 | 9 min 44 s | 208 kg | 2 min 37 s | 160 kg |
| 4 économes | 2 min 48 s (2 min 43 s à 3 min 06 s) | 4 min 24 s (4 min 19 s à 4 min 42 s) | 3.7 | 3 min 43 s | 101 kg | 2 min 07 s | 70 kg |
| 3 appliqués et 1 attentiste | 2 min 50 s (2 min 43 s à 3 min 08 s) | 4 min 26 s (4 min 19 s à 4 min 44 s) | 3.5 | 9 min 38 s | 243 kg | 7 min 43 s | 121 kg |
| 1 appliqué seul | 2 min 57 s (2 min 44 s à 3 min 17 s) | 4 min 33 s (4 min 20 s à 4 min 53 s) | 3.1 | 8 min 00 s | 120 kg | 6 min 52 s | 67 kg |
| 2 appliqués | 2 min 55 s (2 min 44 s à 3 min 13 s) | 4 min 31 s (4 min 20 s à 4 min 49 s) | 3.3 | 9 min 20 s | 189 kg | 7 min 25 s | 104 kg |
| 8 appliqués | 2 min 48 s (2 min 43 s à 2 min 58 s) | 4 min 24 s (4 min 19 s à 4 min 34 s) | 3.9 | 22 min 15 s | 562 kg | 2 min 15 s | 665 kg |

Médianes des 20 parties, sauf mention. « Pas encore payé à la fin » : silo, fusée sur le pas de tir et fusées en vol au moment de l'achat de l'autolaveuse (ou de la limite de durée).

## Partie de référence : 4 joueurs appliqués, graine 1

Premier m² à 1 min 45 s, parking à 14 min 16 s, autolaveuse à 58 min 52 s. Courbe minute par minute : [ere0_reference.csv](ere0_reference.csv).

| Heure | Achat | Effet | Coût | Écart avec l'achat précédent |
|---|---|---|---|---|
| 5 min 56 s | `balayette` | débloque balayette | 110 CA | 5 min 56 s |
| 7 min 42 s | `fusee_navette_cargo` | débloque la fusée fusee_navette_cargo (hub) | 150 CA | 1 min 46 s |
| 9 min 33 s | `balayette_bac` | balayette : réserve ×2.00 ; balayette : réserve ×1.25 | 150 CA | 1 min 50 s |
| 15 min 35 s | `balai_brosse` | débloque balai-brosse | 6 800 CA | 6 min 02 s |
| 17 min 55 s | `fusee_cargo` | débloque la fusée fusee_cargo (hub) | 2 000 CA | 2 min 19 s |
| 19 min 41 s | `balai_sac` | balai-brosse : réserve ×2.00 ; balai-brosse : réserve ×1.25 | 1 300 CA | 1 min 45 s |
| 24 min 38 s | `balai_large` | balai-brosse : largeur ×1.50 | 3 800 CA | 4 min 56 s |
| 30 min 35 s | `aspirateur_dorsal` | débloque aspirateur dorsal | 26 000 CA | 5 min 57 s |
| 30 min 35 s | `aspirateur_cyclone` | aspirateur dorsal : réserve ×2.00 ; aspirateur dorsal : réserve ×1.20 | 3 000 CA | 0 min 00 s |
| 31 min 36 s | `fusee_gros_porteur` | débloque la fusée fusee_gros_porteur (hub) | 8 000 CA | 1 min 00 s |
| 34 min 07 s | `filtres_apollo` | aspirateur dorsal : réserve ×1.50 ; aspirateur dorsal : réserve ×1.20 | 2 250 CA + 1 DP | 2 min 31 s |
| 36 min 34 s | `aspirateur_suceur_1` | aspirateur dorsal : largeur ×1.25 | 9 000 CA | 2 min 26 s |
| 39 min 20 s | `aspirateur_suceur_2` | aspirateur dorsal : largeur ×1.25 | 13 500 CA | 2 min 46 s |
| 58 min 51 s | `autolaveuse` | débloque l'autolaveuse (fin de la slice) | 140 000 CA + 1 000 PC | 19 min 31 s |

| Minute | Surface d'équipe | Débit nominal d'équipe | Distance front-dépôt | Crédits en caisse | Points de Certification |
|---|---|---|---|---|---|
| 0 | 0 m² | 0.00 m²/s | 25 m | 0 | 0 |
| 10 | 434 m² | 3.50 m²/s | 36 m | 65 | 40 |
| 20 | 2 226 m² | 8.40 m²/s | 51 m | 2 990 | 221 |
| 30 | 5 855 m² | 12.60 m²/s | 68 m | 25 515 | 578 |
| 40 | 11 112 m² | 21.87 m²/s | 84 m | 8 715 | 1 095 |
| 50 | 19 044 m² | 21.87 m²/s | 102 m | 64 665 | 1 889 |

## Débit de l'équipe en fin d'ère 0 et cible de 10 m²/s du GDD

Le GDD (§3.4.2) vise ~10 m²/s pour l'équipe en ère 0 ; 4 aspirateurs sans amélioration font 14.0 m²/s à leur vitesse de tête (au GDD §3.4.1 : 3,2 m²/s ; depuis le 15 décembre 2026, la tête nettoie en pleine largeur jusqu'à la marche).

- Débit nominal (largeur × vitesse des outils tenus, Matrice comprise) au moment de l'achat de l'autolaveuse : **21.87 m²/s** (médiane), soit 219 % de la cible.
- Débit réellement tenu sur les 10 dernières minutes (efficacité des joueurs, marche au dépôt) : **12.48 m²/s**.
- Surface nettoyée par l'équipe à l'achat de l'autolaveuse : **26 379 m²** à 59 min 21 s. Le GDD (§3.5) place le stade de 10⁴ m² à 3 h, en ère 1 : voir la section « Écart avec le jalon du stade » du README.

## Matrice de l'ère 0

| Nœud | Coût | Prérequis | Effet | Chemin de l'autolaveuse |
|---|---|---|---|---|
| `balayette` | 110 CA | aucun | débloque balayette | oui |
| `balayette_bac` | 150 CA | `balayette` | balayette : réserve ×2.00 ; balayette : réserve ×1.25 | facultatif |
| `balai_brosse` | 6 800 CA | `balayette` | débloque balai-brosse | oui |
| `balai_large` | 3 800 CA | `balai_brosse` | balai-brosse : largeur ×1.50 | facultatif |
| `balai_sac` | 1 300 CA | `balai_brosse` | balai-brosse : réserve ×2.00 ; balai-brosse : réserve ×1.25 | facultatif |
| `aspirateur_dorsal` | 26 000 CA | `balai_brosse` | débloque aspirateur dorsal | oui |
| `aspirateur_suceur_1` | 9 000 CA | `aspirateur_dorsal` | aspirateur dorsal : largeur ×1.25 | facultatif |
| `aspirateur_suceur_2` | 13 500 CA | `aspirateur_suceur_1` | aspirateur dorsal : largeur ×1.25 | facultatif |
| `aspirateur_cyclone` | 3 000 CA | `aspirateur_dorsal` | aspirateur dorsal : réserve ×2.00 ; aspirateur dorsal : réserve ×1.20 | facultatif |
| `filtres_apollo` | 2 250 CA + 1 DP | `aspirateur_dorsal` | aspirateur dorsal : réserve ×1.50 ; aspirateur dorsal : réserve ×1.20 | facultatif |
| `fusee_navette_cargo` | 150 CA | `balayette` | débloque la fusée fusee_navette_cargo (hub) | facultatif |
| `fusee_cargo` | 2 000 CA | `balai_brosse`, `fusee_navette_cargo` | débloque la fusée fusee_cargo (hub) | facultatif |
| `fusee_gros_porteur` | 8 000 CA | `aspirateur_dorsal`, `fusee_cargo` | débloque la fusée fusee_gros_porteur (hub) | facultatif |
| `autolaveuse` | 140 000 CA + 1 000 PC | `aspirateur_dorsal` | débloque l'autolaveuse (fin de la slice) | oui |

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

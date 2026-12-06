# Critère 7 du POC : 60 i/s en 1440p à 4 joueurs (6 décembre 2026)

Banc réseau, scénario V (`tools/net/run_net4.sh V`, carte VS_Ere0), sur la machine de développement
(RTX 4070 Ti), avec les quatre instances du jeu sur le même PC.

- Hôte A : 2560 × 1440 (`r.SetRes 2560x1440w`, `t.MaxFPS 0`, `r.VSync 0`), hors écran (`-RenderOffscreen`).
  Il attend les trois autres joueurs, se tourne vers eux (regard à -10°, horizon dans le champ), laisse
  10 s se poser, puis mesure 60 s de trames.
- Clients B, C, D : 320 × 180, `t.MaxFPS 30` ; ils frottent sans fin à la brosse (même geste que le
  scénario F), 3 m l'un de l'autre, hors de la zone patrimoniale.

Le GPU est partagé par les quatre instances : c'est un cas plus dur que celui d'un joueur seul sur sa
machine.

## Résultat

| Mesure (hôte, 13 158 trames en 60 s) | Valeur |
|---|---|
| Images par seconde, moyenne | 219,3 i/s (4,56 ms) |
| 1 % le plus lent | 141,1 i/s (7,09 ms) |
| GPU | 4,27 ms |
| Fil de jeu | 1,85 ms |
| Fil de rendu | 4,53 ms |

Les quatre joueurs étaient placés (« Placement » dans chaque journal), aucun plantage. Le critère
(60 i/s) est tenu avec une marge de plus de 3 fois en moyenne et plus de 2 fois sur le 1 % le plus lent.

Cette mesure est antérieure aux empreintes de pas (PR 17, chantier 2) ; leur coût est mesuré à part
(scénario E).

Fichiers : `net_V_{A,B,C,D}.csv` (trames et événements), `perf_vue.png` (vue de l'hôte pendant la mesure).

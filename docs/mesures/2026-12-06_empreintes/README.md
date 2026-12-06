# Empreintes de pas en jeu (PR 17, chantier 2) : essai et coût (6 décembre 2026)

Banc réseau, scénario E (`-PanNetScenario=E`, carte VS_Ere0), hors écran :

- A (hôte, 1920 × 1080) marche 7 s à 1,2 m/s sans brosser, se retourne, capture la trace
  (`empreintes.png`), puis brosse 8 s l'empreinte la plus proche à plus de 1,6 m devant lui
  (`-PanEmpreintesBrosse=8`), capture encore (`empreintes_brossees.png`).
- B (client) se tient 4 m au nord et journalise ce qu'il a reçu.

Lancement à deux : l'hôte avec `-PanNetHold=45` (il attend que le client soit là), le client 20 s plus tard.

## Résultat

| | Hôte A | Client B |
|---|---|---|
| Empreintes gardées | 14 | 12 |
| Décalques affichés | 14 | 12 |
| Passages vus par le magasin d'empreintes | 102 | 102 |
| TickFootprints, moyenne | 0,005 ms | 0,001 ms |
| TickFootprints, maximum | 0,19 ms | 5,4 ms (une fois : chargement de M_Empreinte et création des décalques) |

- Les 2 empreintes d'écart sont celles de la réception de l'hôte au sol, posées avant que le client
  ne se connecte : les empreintes déjà au sol ne sont pas encore envoyées à l'arrivée d'un joueur
  (ExportTile / ImportTile du magasin, à brancher sur l'envoi des tuiles du masque). Les comptes des
  deux côtés concordent pour le reste (12, dont les 2 de la réception de B) ; le contenu lui-même n'a
  pas été comparé empreinte par empreinte.
- Effacement : là où la brosse a creusé, l'empreinte disparaît tout de suite au rendu (M_Empreinte lit
  le creusé instantané et la fenêtre proche du masque). Le magasin ne l'efface qu'une fois 90 % de la
  semelle entièrement propre (4 passages de brosse à dents partout) : en 8 s de brosse à dents
  (2 cm de large, 10 cm/s), aucune empreinte n'est effacée du magasin, comme attendu.
- Coût avec la trace seule (10 à 14 empreintes) : négligeable.

## Arrivée en cours de partie (après la PR 17 mise à jour, 9b11faf)

Chaque TileData est suivi, sur le même canal, d'un message FootprintTile (79) : la tuile puis
`FootprintStore::ExportTile`. Le client fait `ImportTile` après la tuile du masque et `ReleaseTile` sur
TileRelease ; l'hôte n'envoie une empreinte qu'aux joueurs qui tiennent sa tuile (`C.Held`). Essai : le
client arrive après la marche de l'hôte ; il reçoit 239 tuiles et a les mêmes 14 empreintes que l'hôte,
même empreinte des tuiles proches (TileHash combinés : 4e64c8f7aab0ca7e des deux côtés).

## Sous charge : 3 000 empreintes à moins de 20 m

`-PanEmpreintesCharge=3000` pose 3 000 empreintes au hasard (graine fixe) autour de l'hôte avant la
marche ; 1440p (`-ResX=2560 -ResY=1440`, `t.MaxFPS 0`), un seul joueur.

| | sans empreintes (`-PanSansEmpreintes`) | trace seule | 3 000 empreintes de charge |
|---|---|---|---|
| Décalques affichés | 0 | 10 | 400 (plafond) |
| GPU, immobile face à la trace | 1,65 ms | 1,65 ms | 1,67 ms |
| TickFootprints, moyenne | 0 | 0,003 ms | 0,004 ms |
| TickFootprints, maximum (après la 1re seconde) | 0 | 0,08 ms | 0,82 ms |

Le maximum est la reconstruction des décalques, à chaque nouveau pas ou tous les 3 m : tri des
empreintes proches sur leur position remontée au rayon des pieds, puis trace au sol des 400 retenues
seulement, gardée en cache par empreinte. La toute première mise en place (chargement du matériau,
création des 400 composants) coûte une fois de 3 à 5 ms.

## Corrections faites pendant l'essai

- Les tuiles du masque sont posées sur la sphère de référence : le centre d'une empreinte s'y trouvait
  à près de 600 m du sol. Il est remonté au rayon des pieds du joueur, puis posé au sol par une trace
  courte.
- Repère du décalque : UV x le long du Z local, y le long du Y local (DeferredDecal.usf). Le décalque
  est orienté par MakeFromXZ(-Haut, Avant), taille 10 × 9 × 19 cm ; la composante y de la normale du
  matériau a changé de signe.

Fichiers : `net_E_A.txt`, `net_E_B.txt` (lignes du banc), captures dans
`docs/captures/2026-12-06_sol_proche/`.

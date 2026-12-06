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
  (ExportTile / ImportTile du magasin, à brancher sur l'envoi des tuiles du masque). Les 12 autres,
  dont les 2 de la réception de B, sont les mêmes des deux côtés.
- Effacement : là où la brosse a creusé, l'empreinte disparaît tout de suite au rendu (M_Empreinte lit
  le creusé instantané et la fenêtre proche du masque). Le magasin ne l'efface qu'une fois 90 % de la
  semelle entièrement propre (4 passages de brosse à dents partout) : en 8 s de brosse à dents
  (2 cm de large, 10 cm/s), aucune empreinte n'est effacée du magasin, comme attendu.
- Coût : négligeable devant la trame (4,6 ms à 4 joueurs en 1440p, critère 7).

## Corrections faites pendant l'essai

- Les tuiles du masque sont posées sur la sphère de référence : le centre d'une empreinte s'y trouvait
  à près de 600 m du sol. Il est remonté au rayon des pieds du joueur, puis posé au sol par une trace
  courte.
- Repère du décalque : UV x le long du Z local, y le long du Y local (DeferredDecal.usf). Le décalque
  est orienté par MakeFromXZ(-Haut, Avant), taille 10 × 9 × 19 cm ; la composante y de la normale du
  matériau a changé de signe.

Fichiers : `net_E_A.txt`, `net_E_B.txt` (lignes du banc), captures dans
`docs/captures/2026-12-06_sol_proche/`.

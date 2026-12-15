# Lot E0-9 : son de l'ère 0

**Ce que fait le lot.** On entend ses pas, son outil, son casque, la radio et la caisse du dépôt, et rien qui viendrait de l'air (silence lunaire, GDD v0.10 §6). P.É.N.É.L.O.P.E. parle avec une voix synthétique générée hors ligne, passée dans un filtre radio et encadrée des bips Quindar des communications Apollo (décision d'Adrien du 5 décembre 2026).

**Branche.** `lot/e0-9-son`, partie de `claude/project-thread-krksq5` (contrats E0-0 v1), vers `main` par PR. Le fil POC intègre en vague 3.

**Dossiers du lot.** `Source/PanselinosPOC/Public/Audio/`, `Source/PanselinosPOC/Private/Audio/`, `art/audio/`, `tools/audio/`, et `PanselinosPOC/Data/Audio/` (table des voix, lue par E0-6 et par le composant ; ce dossier complète la carte des lots sur le modèle `Data/<lot>/`). Aucun fichier réservé n'est touché.

## Ce qu'on entend

| Canal | Sons | D'où ils viennent |
|---|---|---|
| Contact (corps et combinaison, coupé à 1,2 kHz) | pas sur le régolithe (6 variantes) et sur le métal (4), atterrissage après un saut (2), les 4 outils en boucle, caisse du dépôt | synthèse par script |
| Casque | respiration (plus forte quand on travaille), ventilation, 8 bips : outil équipé, réserve pleine, vente, achat, refus, objectif, jalon, scan | synthèse par script |
| Radio | bips Quindar (2 525 Hz à l'ouverture, 2 475 Hz à la fermeture, 250 ms), voix de P.É.N.É.L.O.P.E. | synthèse par script ; voix Piper fr-siwis-medium |

Rien n'est placé dans le monde : tout est joué en 2D, dans la combinaison du joueur local. L'outil ou les pas d'un autre joueur ne s'entendent pas. Les nouvelles d'équipe (achat, jalon, objectif atteint) sonnent dans le casque de chacun.

La liste complète, avec licence, sonie et empreinte de chaque fichier, est dans [art/audio/manifest.json](../../art/audio/manifest.json) ; les licences sont expliquées dans [art/audio/README.md](../../art/audio/README.md).

## Voix de P.É.N.É.L.O.P.E.

- **Moteur : Piper, voix fr_FR-siwis-medium** (choisi par Adrien le 15 décembre 2026 après un comparatif d'écoute ; remplace SVOX Pico, mal compris derrière l'ancien filtre). `piper-tts` 1.9.1 (GPL-3.0, outil hors jeu) ; voix SIWIS sous CC BY 4.0, **crédit obligatoire au générique** (texte dans art/audio/README.md). La voix est téléchargée une fois dans `tools/audio/.voix_piper/` (ignoré par git, ou dossier donné par `PAN_PIPER_DIR`) avec `python -I tools/audio/make_voice.py --telecharger-voix`, contrôle SHA-256 compris. Débit réglé par `length_scale` selon le ton (humour 1.0, défaut 1.03, sobre 1.08).
- **Repli** : `ENGINE_KIND = "pico"` dans `make_voice.py` remet SVOX Pico (`apt install libttspico-utils`).
- **Lignes** : `PanselinosPOC/Data/Narrative/*.json` (E0-6). Tout objet avec `"cle"` et `"texte"` est une ligne ; `"texte_dit"` prime pour la prononciation ; `"ton"` (`humour` ou `sobre`) règle un peu le débit et la hauteur ; `"voix": false` exclut une ligne. Format convenu avec E0-6 le 5 décembre 2026. Les 45 lignes livrées viennent de `ere0.json` de E0-6 (branche `lot/e0-6-penelope`, commit 49a5575), générées avec `--narratif` pour ne pas copier le fichier de E0-6 dans cette branche. Sans lignes de E0-6, le script retombe sur les 6 exemples du GDD §1.4 (`art/audio/voix/lignes_gdd.json`).
- **Prononciation** : `art/audio/voix/prononciation.json` (sigles, « P.É.N.É.L.O.P.E. » dit « Pénélope »), puis des règles : nombres en toutes lettres, unités (« 1 m² » → « un mètre carré »), mots en capitales d'insistance, écriture inclusive dite en toutes lettres (« collaborateur·rice » → « collaborateur ou collaboratrice », **Proposition** : ça sonne comme une note RH).
- **Filtre radio (version 2, « radio légère »)** : bande 200 Hz à 4,5 kHz (ordre 3), présence +2 dB vers 2,5 kHz, saturation très douce, souffle à -48 dB qui s'ouvre 120 ms avant la voix et se ferme 150 ms après. Déterministe : la même ligne donne le même fichier.
- **Table des durées** : `PanselinosPOC/Data/Audio/voix_penelope.json`. Pour chaque clé : `id` (= `KeyToId(cle)`), `duree_ms` (du début du bip d'ouverture au moment où E0-6 émet `bip_radio` Ref 2, soit 250 + 50 + voix + 50 ms), `voix_ms`, `fichier`, `texte_dit`, `empreinte_texte`.

## Radio : protocole avec E0-6

E0-6 émet `bip_radio` Ref 1 et `penelope` au même instant, puis `bip_radio` Ref 2 à la fin prévue (`TimeMs + Value`). Le son joue le bip d'ouverture, la voix 300 ms après, et le bip de fermeture à la réception de Ref 2. Ref 2 en avance sur la fin de la voix est une coupure (le joueur entre dans les 50 m d'un site pendant une ligne humoristique) : la voix s'arrête en 30 ms et le bip de fermeture part. Filets de sécurité : `penelope` sans Ref 1 ouvre le canal ; sans Ref 2, le canal se ferme seul 1,5 s après la voix ; une ligne sans voix générée garde ses bips et son rythme. Pendant la radio, le casque est atténué de 6 dB.

## Comment régénérer et tester

```
pip install -r tools/audio/requirements.txt   # numpy, scipy, piper-tts
python -I tools/audio/make_voice.py --telecharger-voix   # voix Piper, une fois
python -I tools/audio/regenerer.py       # sons + voix des lignes changées + manifeste
python -I tools/audio/check_audio.py     # critères du lot

cmake -S tools/audio -B build/audio -DCMAKE_BUILD_TYPE=Release
cmake --build build/audio
ctest --test-dir build/audio --output-on-failure
```

Quand E0-6 change ses lignes, `python -I tools/audio/regenerer.py` (ou `--narratif <chemin de ere0.json>` avant intégration) refait seulement les voix dont le texte a changé et supprime celles des lignes retirées. `python -I tools/audio/make_voice.py --verifier` dit, sans moteur, si chaque ligne a sa voix à jour (pour la CI de E0-11). Dans cette branche seule, où `Data/Narrative/` n'existe pas encore, il vérifie seulement la cohérence de la table et des fichiers ; la vérification complète reprend après intégration.

Trois tests CTest : `son_coeur` (directeur de son et pas, C++17 sans Unreal, g++ et clang avec les avertissements d'Unreal en erreur), `son_outils` (sonie BS.1770-4 contre la norme, nombres, prononciation, filtres, déterminisme), `son_livraison` (critères ci-dessous sur les fichiers livrés).

Maquette d'écoute de 40 s (pas, brosse, dépôt, bips, P.É.N.É.L.O.P.E.) : `python -I tools/audio/demo_mix.py build/son_demo.wav`.

## Critères du lot et mesures

| Critère (fiche E0-9) | Comment c'est tenu | Mesure |
|---|---|---|
| 0 son aérien | trois canaux seulement dans la banque C++ ; tout est joué en 2D ; aucun son d'un autre joueur ; contacts sans aigus | `check_audio.py` : 74/74 fichiers sur contact, casque ou radio, contacts < 1 % d'énergie au-dessus de 2 kHz ; `test_audio_core` |
| Chaque fichier a sa licence | `art/audio/manifest.json`, licences à usage commercial | 74/74 |
| < 50 ms entre l'appui et le son de l'outil | ordre émis dans la même trame que `outil_debut`, fondu d'entrée de 10 ms, sons préchargés, fichiers sans blanc initial | blanc initial < 1 ms ; à mesurer sur le PC en vague 3 (tampon audio d'Unreal compris) |
| Niveaux à ±1 dB d'une référence | sonie BS.1770-4 par catégorie, référence : voix radio à -20 LUFS | écart max < 0,01 dB |
| Chaque ligne de E0-6 parlée, une seule commande | `regenerer.py`, incrémental ; `make_voice.py --verifier` | 45/45 lignes de E0-6 (5,6 s de génération pour tout) |
| < 30 Mo de sons (Proposition) | 24 kHz pour les effets, 16 kHz pour la voix | 13,4 Mo ; ~0,26 Mo par ligne (8,2 s en moyenne), soit de la place pour ~60 lignes de plus |

## Ce que le lot attend des autres

- **E0-6** : prévenir quand `ere0.json` change, pour régénérer. E0-6 lit `duree_ms` dans `Data/Audio/voix_penelope.json` et émet Ref 2 à début + `duree_ms`.
- **E0-12 (fil POC)** : poser le composant sur le personnage et l'abonner au bus ; importer les sons (voir [INTEGRATION.md](INTEGRATION.md)).
- **E0-10** : donner au composant l'identifiant stable du joueur local (`SetLocalPlayerId`) ; en partie seule, rien à faire.
- **E0-11** : ajouter `tools/audio/` au CMake racine et à `proprietaires.json` (dossiers ci-dessus) ; en CI, Piper n'est utile que pour régénérer, `--verifier` suffit pour contrôler.

## Propositions et décisions prises par le lot

Ce que le GDD ne dit pas, décidé ici, réversible :

- Sonie par catégorie (voix -20, atterrissage -24, dépôt -25, bips et Quindar -26, pas -27, outils -28, respiration -38, ventilation -42 LUFS), à régler à l'oreille sur le PC.
- Les nouvelles d'équipe sonnent chez tous ; les événements personnels seulement chez le joueur concerné.
- La respiration monte quand on travaille (de 70 % à 100 % en 2 s) et redescend en 4 s.
- Sol métallique = acteur ou composant étiqueté `Pan.Surface.Metal` (plateforme du dépôt) ; tout le reste est du régolithe.
- Foulée de 1,1 m ; saut : silence en l'air, atterrissage à l'arrivée.
- Le bip de refus ne sonne que pour la zone interdite (outil coupé près d'un site), au plus toutes les 2 s.
- Écriture inclusive dite en doublet « ou » (singulier) et « et » (pluriel).
- Mention conseillée au générique pour la voix (voir art/audio/README.md).

Hors slice : chat vocal par portée radio, vibrations d'une machine sous les pieds, musique qui « s'industrialise », option « sons arcade » (GDD §6).

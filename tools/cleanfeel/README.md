# Ressenti du nettoyage : le régolithe creusé

Fil « Rendre le nettoyage satisfaisant » (6 décembre 2026). Demande d'Adrien : quand on nettoie, voir une vraie différence, le régolithe **creusé** là où il a été enlevé, pas seulement un masque plus sombre ; c'est la mécanique principale, elle doit être la plus satisfaisante possible.

Proposition détaillée (coûts, réseau, maquettes) : https://claude.ai/artifact/6AwkshhESCdwx9dwaDNnfu. Tout ce qui n'est pas dans le GDD v0.10 est marqué **Proposition**.

## Décisions d'Adrien (6 décembre 2026)

1. **Profondeur : 1 cm** pour la couche entière, puis **3 cm** après l'essai (« je préfère 3 cm pour le visuel », 6 décembre au soir). Purement visuel.
2. **Elle dépend de l'outil** : la brosse à dents doit repasser plusieurs fois au même endroit pour enlever le centimètre ; les autres outils l'enlèvent d'un coup.
3. **Aussi en jeu** : chaque passage de brosse ramasse 1/4 de la poussière. D'abord les m² ne comptaient qu'une fois le centimètre entier enlevé ; le soir, Adrien a corrigé : « faut pas que 1/4 ne rapporte 0 m² » : **chaque passage rapporte 1/4 de son aire**, et on garde 4 passages même en marchant.
4. **Garder le débit du GDD** : la brosse frotte 4 fois chaque endroit à 40 cm/s (voir Choix).

Après l'essai sur son PC (6 décembre, 17 h) :

5. **La zone nettoyée est sous le curseur**, pas en rangs automatiques, et **ça marche en marchant** : `HeadMode::FollowAim` d'E0-3.
6. **Le sol nettoyé devient « blanc-gris »** : la texture sale disparaît, le fond est uniforme et plus clair que le sol autour (avant : plus sombre, texture visible au fond).
7. **3 cm gardés** après essai ; toujours réglable au lancement (`-ProfondeurNettoyage=1`) ou en jeu (`pan.Nettoyage.ProfondeurCm 1`).
8. **Le clic ne doit pas « ancrer »** : on garde le clic et on balaie la caméra dans tous les sens, plus vite mais moins précisément. La tête colle au curseur ; un geste plus rapide que l'outil donne un trait plus fin (même aire par seconde que le GDD).

Après le 2e essai (6 décembre, 17 h 45) : « creuser n'est toujours pas satisfaisant, c'est pas instantané et pas hyper fluide comme feeling, manquerait peut-être un objet 3D au lieu du cercle de range de l'outil ».

9. **Instantané** : le passage en cours est creusé dès la trame du geste (brouillon `TraceLayer::SetDraft`, jamais envoyé), et la fenêtre n'est refaite que là où les tuiles ont changé, à chaque trame (plus de cadence de 20 Hz ni d'à-coups de 6 à 7 ms). Mesures dans `INTEGRATION.md` §2 quinquies.
10. **Outil en 3D** sous le curseur au lieu du cercle (**Proposition** pour les formes) : `ToolModel` (`Private/CleanFeel/PanCleanFeelTool.cpp`) pose une tête de la largeur réelle de l'outil, en travers du mouvement, poils couchés selon la vitesse, levée de 3 cm quand on ne frotte pas, manche vers le joueur. Brosse à dents 14 × 20 mm (poils), balayette 25 cm, balai-poussoir 50 cm, aspirateur (buse et tube). Formes simples (cubes et cylindres du moteur) en attendant de vrais modèles. Rendus : `outil_brosse.png`, `outil_balayette.png`.

Limite connue : le masque a des texels de 4 cm, donc le sillon d'une brosse à dents de 2 cm paraît plus large que la brosse (au moins un texel, bord adouci).

## Ce que fait ce dossier

| Fichier | Contenu | Unreal ? |
|---|---|---|
| `Public/CleanFeel/PanCleanFeel.h`, `Private/CleanFeel/PanCleanFeelTrace.cpp` | Couche des sillons (outil + sens de chaque passage, 16 bits par texel de 4 cm, mêmes tuiles que le masque), prédiction locale de ses passages (posée, confirmée, refusée, expirée), fenêtre RGBA8 du creusé (`FeelWindow`) | non |
| `Private/CleanFeel/PanCleanFeelTool.cpp` | Pose de l'outil en 3D (`ToolModel`) : pièces (boîtes, cylindres) en repère lune-fixe | non |
| `Private/CleanFeel/PanCleanFeelDust.cpp` | Grains balistiques (`DustSim`) et son de contact (`ContactFeel`) | non |
| `Shaders/CleanFeel/CleanFeel.ush` | Shader du creusé : bord irrégulier, normale de la paroi, ombre de la paroi vers le soleil, parallaxe de près, sillons, rides « pelouse tondue », éclats du fond | GPU |
| `Public/Private/CleanFeel/PanCleanFeelSubsystem.*` | Colle : sous-système de monde (fenêtre vers `T_CleanFeel` + `MPC_Lune.CleanFeel*` à chaque trame, brouillon du passage en cours, outil en 3D, grains en instances, sorties du son) | **oui** |
| `tools/cleanfeel/cleanfeel_integrate.py` | Branchement du shader dans `M_Regolith`, texture, matériau des grains (appelé par `tools/regolith_integrate.py`) | **oui** |
| `tools/cleanfeel/test_cleanfeel.cpp`, `apercu_cleanfeel.cpp`, `hlsl_cale.h` | Tests, et rendu hors moteur qui exécute `CleanFeel.ush` compilé en C++ | - |

Le centimètre lui-même est dans le masque d'E0-1 (couche entamée, `tools/cleanliness/test_passages.cpp`) et la brosse qui repasse dans la tête d'E0-3 (`ToolHeadParams::PassesPerRow`).

## Choix

- **La seule vérité reste le masque** (E0-1). La couche entamée y est un compteur de quarts (0..3) par sous-échantillon, dans une table creuse par tuile : identique chez tous les joueurs, dans les empreintes, les instantanés et les sauvegardes. Sans couche entamée (tous les outils en couche entière), les octets et les empreintes d'E0-1 sont inchangés (`0614e9f316d6e76c`). Réseau : **0 octet de plus** par passage.
- **Remplacé le 15 décembre 2026** : Adrien est revenu à une brosse qui enlève toute la couche en un passage (`layer_quarters_per_pass: 4` dans `ere0.json`), et tous les outils ont 3,5 m/s de tête (pleine largeur à la marche ; voir `docs/equilibrage/README.md`). Le code de la couche entamée reste, inutilisé par les données de l'ère 0. Ce qui suit est l'historique.
- **Brosse : 4 passages par rang, 4 fois plus vite (décidé par Adrien le 6 décembre : garder le débit du GDD)**. La tête de la brosse frotte 4 fois chaque rang (aller, retour, aller, retour) à 40 cm/s avant d'avancer ; `head_speed_mm_s` reste 100 dans `ere0.json` (le débit du GDD, 2 cm × 10 cm/s = 0,002 m²/s, reste la valeur affichée et simulée) et seul `layer_quarters_per_pass: 1` s'ajoute. Mesuré : 0,1200 m² en 60 s, comme avant (`TestChain`) ; la lecture « 4 fois plus lente » aurait donné 0,03 m².
- **Le creux n'existe que dans l'éclairage** : le maillage ne bouge pas. Le shader déduit le relief de la fenêtre (part enlevée, profondeur) : normale de la paroi, ombre portée sur le fond (15 cm de long à 11° de soleil pour 3 cm de paroi), parallaxe à moins de 10 m. Relief coupé au-delà de 25 m (seul l'assombrissement d'E0-2 reste).
- **Bord irrégulier fixé au monde** : bruit de 2,5 cm et 1 cm, périodique de 6,4 m et 2,56 m, autour d'une origine posée sur un réseau de 2 048 m : un bord déjà creusé ne se déforme jamais.
- **Sillons** (Proposition) : pas de 2 mm pour la brosse, 4 mm balayette, 5 mm balai, 1 cm (presque lisses) aspirateur, dans le sens du dernier passage ; estompés quand ils deviennent plus fins que le pixel. Deux rangs de sens opposés renvoient la lumière différemment (« pelouse tondue »).
- **Fond tassé** (Proposition) : les poils tassent le grain, le fond est plus lisse que le sol autour ; éclats rares (verres d'impact) qui brillent face au soleil.
- **Prédiction** : son propre passage creuse le sol tout de suite (profondeur d'un passage : 1/4 de cm pour la brosse) ; il est confirmé par l'hôte, ou retiré s'il est refusé ou sans réponse après 2 s.
- **Grains** (Proposition) : un grain visible par motte, 60 par gramme pour la brosse, 30 balayette, 12 balai, 6 aspirateur ; vol parabolique pur (g = 1,62 m/s², aucune traînée : la signature de la Lune). Brosse : chiquenaudes vers l'arrière ; balayette : gerbe devant ; balai : nappe rasante ; aspirateur : les grains sautent dans la buse (électricité statique). 1 500 grains au plus. Curseur « poussière plus visible » du GDD §6 (`Visibility`).
- **Son de contact** (Proposition) : deux couches mêlées selon la part sale sous la tête (crissement granuleux / frottement lisse), tics de réserve, bip à chaque m² entier, vibration. On entend où il reste de la saleté sans regarder.

## Tête collée au curseur (`HeadMode::FollowAim`, E0-3)

- La tête est au point visé (`ToolHeadInput::Aim`, le tracé du curseur au sol), sans retard : on frotte en bougeant la souris, en marchant, ou en balayant la caméra aussi vite qu'on veut. Immobile, elle ne produit rien.
- **Pleine largeur à toute vitesse** (décision d'Adrien du 15 décembre 2026, `FollowFast::FullWidth`, défaut). Constat : « le grand balai ne nettoie pas toujours à sa taille, surtout quand on se déplace ». Cause : le trait s'amincissait dès que le geste dépassait la vitesse de l'outil ; en marchant à 3,5 m/s, le balai-brosse (60 cm, 0,5 m/s) ne laissait que 8,5 cm. Désormais le trait garde toujours la largeur de l'outil ; plus vite que l'outil (`HeadSpeedMmPerS × PassesPerRow`, même plafond que l'hôte), la tête traîne derrière le curseur à la vitesse de l'outil, et au-delà de `LeashMm` (1 m, Proposition) elle est tirée sans frotter. Débit en jeu = largeur × min(vitesse du geste, vitesse de l'outil) : `head_speed_mm_s` de `Data/Balance/` devient la vitesse de geste à pleine largeur, relevée au niveau de la marche par le fil « Raccourcir l'ère 0 ». L'ancien trait aminci reste disponible (`FollowFast::Thin`).
- **Virages sans dents de scie** (même correctif) : deux passages enchaînés sont des rectangles ; quand le geste tourne de θ, le coin extérieur restait sale (au total un disque de la largeur de l'outil par tour complet : 94,4 % d'un cercle de 1,5 m au balai-brosse). Chaque passage repart maintenant en arrière de (largeur / 2) × |sin θ| sur le sens du précédent, jusqu'à 15 % de longueur en plus (sous la tolérance de 25 % de E0-1) : 99,4 à 99,9 % de l'anneau à 30, 60 et 144 i/s. Tests : `TestFollowFullWidth`.
- E0-1 juge maintenant le débit, pas la vitesse : `largeur × longueur / durée <= largeur de l'outil × plafond de vitesse` (tolérance 25 %), et toujours `largeur <= largeur de l'outil`. À pleine largeur, c'est l'ancienne règle.
- Un passage est un segment droit : il part dès qu'il dure 100 ms, ou dès que le geste tourne de plus de 12° (`BendDeg`), pour que le trait suive la courbe. Un saut du curseur de plus de 1,5 m en une trame (`JumpLiftMm`) ou un curseur à plus de 3,5 m des pieds (`FollowReachMm`, à la place de la portée des rangs : debout, le curseur touche le sol entre 1 et 3 m) lève la tête.
- Mesuré (`TestFollow`) : curseur immobile, 0 passage ; brosse frottée 6 s en va-et-vient sur 20 cm (jusqu'à 63 cm/s), trait de 12 à 20 mm, 0 refusé ; balayette en marchant à 15 cm/s, 0,371 m² en 10 s (plafond 0,375), à 60 cm/s, trait de 83 mm continu, 0,492 m² (plafond 0,500) ; caméra balayée sur un arc de 70 cm (jusqu'à 14 m/s), 0 refusé, débit au plus 1,00 fois celui de l'outil, 11 à 42 passages par seconde.
- `HeadMode::Pattern` (rangs automatiques) reste le défaut du cœur : la colle choisit `FollowAim`.

## Sol nettoyé « blanc-gris »

Dans la fenêtre de 64 m, `CleanFeelRecolor` remplace la couleur du régolithe par un fond uniforme (albédo 0,22, contre ~0,12 pour le sol sale) qui ne garde que 15 % de la texture d'origine (Proposition, réglable : `FloorAlbedo`, `FloorTexture`). La couche entamée (brosse pas encore repassée 4 fois) reste plus grise : le fond n'est pleinement blanc-gris que quand le centimètre entier est enlevé (chaque quart a déjà rapporté sa part des m²).

Au-delà de 32 m, c'est le masque d'E0-2 qui colore (`Regolith_CleanDarken = 0,35`, sol plus sombre). Pour que le sol nettoyé soit aussi plus clair au loin, il faut un changement dans `Shaders/Regolith/Regolith.ush` (fichier du fil POC) : `saturate(P.CleanDarken)` -> `clamp(P.CleanDarken, -1.0, 1.0)` à la ligne qui applique `CleanDarken`, et `Regolith_CleanDarken = -0,8` dans `regolith_integrate.py`. Voir INTEGRATION.md.

## Profondeur réglable

La profondeur est purement visuelle : le débit, les m², la poussière (100 g/m²) et les quarts de la brosse n'en dépendent pas. `pan.Nettoyage.ProfondeurCm` (0 à 10, défaut 3) est envoyée à `MPC_Lune.CleanFeelDepthCm` par le sous-système ; `-ProfondeurNettoyage=1` la règle au lancement. L'ombre de la paroi s'allonge avec (15 cm à 11° de soleil pour 3 cm). Rendu hors moteur : `apercu_cleanfeel <dossier> --profondeur 1`.

## Écarts au réel

100 g/m² de poussière (E0-5) font en vrai ~0,07 mm de régolithe ; 3 cm sont donc 400 fois trop profonds. C'est assumé, comme le sol nettoyé plus sombre : c'est ce qui rend le geste lisible.

## Tester

```
cmake -S tools/cleanfeel -B build/cleanfeel -DCMAKE_BUILD_TYPE=Release
cmake --build build/cleanfeel
ctest --test-dir build/cleanfeel --output-on-failure
build/cleanfeel/apercu_cleanfeel <dossier>     # 5 images PPM : creusé et outil en 3D
```

Passe avec g++ (C++17), clang en C++20 et clang en fast-math (via `tools/CMakeLists.txt`).

| Vérifié | Test | Résultat |
|---|---|---|
| Prédiction : posée, deux passages en vol, confirmée, refusée (texel effacé), expirée | `TestPrediction` | OK |
| Sale / propre sous la tête d'après le masque | `TestPrediction` | 14 texels sales sur sol vierge, 0 sur sol propre |
| Fenêtre : bord, profondeur d'un passage de brosse (64/255), paroi gardée au bord, prédiction, effacement, cache = fenêtre neuve | `TestWindow` | OK |
| Grains : retombée au sol, portée ≤ 1,2 m, vol ≤ 1,1 s, aspirateur dans la buse, plafond, curseur | `TestDust` | OK |
| Son : sale -> propre en < 0,3 s, tics, bip du m² | `TestContact` | OK |
| Chaîne tête d'outil -> masque : débit du GDD gardé avec 4 passages | `TestChain` | 0,1200 m² en 60 s (d'origine : 0,1200) |
| Fenêtre par morceaux = fenêtre refaite en entier, à chaque trame d'un geste | `TestIncrementalWindow` | 0 texel différent |
| Délai curseur -> creux visible | `TestLatency` | 0 ms (avant : 14 à 69 ms en moyenne, 144 au pire) |
| Tête collée au curseur : frotté, en marchant, caméra balayée à 1 et 4 Hz, saut, hors de portée | `TestFollow` | OK, débit du GDD tenu |
| Sans clic, la tête survole le curseur | `TestHover` | OK |
| Outil en 3D : largeur en travers, pied au sol, poils couchés, levé de 3 cm relâché, manche vers le joueur | `TestToolModel` | OK |
| Le shader compile en C++ et rend | `cleanfeel_shader_cpp` | 5 images |

Le shader n'a pas été compilé par un compilateur HLSL (pas de dxc dans le cloud) : il est écrit dans le sous-ensemble commun HLSL / C++ et exécuté par l'aperçu ; la compilation dans Unreal est à faire par le fil POC.

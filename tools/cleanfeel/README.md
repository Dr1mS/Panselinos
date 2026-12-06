# Ressenti du nettoyage : le régolithe creusé

Fil « Rendre le nettoyage satisfaisant » (6 décembre 2026). Demande d'Adrien : quand on nettoie, voir une vraie différence, le régolithe **creusé** là où il a été enlevé, pas seulement un masque plus sombre ; c'est la mécanique principale, elle doit être la plus satisfaisante possible.

Proposition détaillée (coûts, réseau, maquettes) : https://claude.ai/artifact/6AwkshhESCdwx9dwaDNnfu. Tout ce qui n'est pas dans le GDD v0.10 est marqué **Proposition**.

## Décisions d'Adrien (6 décembre 2026)

1. **Profondeur : 1 cm** pour la couche entière.
2. **Elle dépend de l'outil** : la brosse à dents doit repasser plusieurs fois au même endroit pour enlever le centimètre ; les autres outils l'enlèvent d'un coup.
3. **Aussi en jeu** : chaque passage de brosse ramasse 1/4 de la poussière. D'abord les m² ne comptaient qu'une fois le centimètre entier enlevé ; le soir, Adrien a corrigé : « faut pas que 1/4 ne rapporte 0 m² » : **chaque passage rapporte 1/4 de son aire**, et on garde 4 passages même en marchant.
4. **Garder le débit du GDD** : la brosse frotte 4 fois chaque endroit à 40 cm/s (voir Choix).

Après l'essai sur son PC (6 décembre, 17 h) :

5. **La zone nettoyée est sous le curseur**, pas en rangs automatiques, et **ça marche en marchant** : `HeadMode::FollowAim` d'E0-3.
6. **Le sol nettoyé devient « blanc-gris »** : la texture sale disparaît, le fond est uniforme et plus clair que le sol autour (avant : plus sombre, texture visible au fond).
7. **Essai à 3 cm** demandé (pas encore décidé) : profondeur réglable au lancement, `-ProfondeurNettoyage=3`, ou en jeu `pan.Nettoyage.ProfondeurCm 3`.

## Ce que fait ce dossier

| Fichier | Contenu | Unreal ? |
|---|---|---|
| `Public/CleanFeel/PanCleanFeel.h`, `Private/CleanFeel/PanCleanFeelTrace.cpp` | Couche des sillons (outil + sens de chaque passage, 16 bits par texel de 4 cm, mêmes tuiles que le masque), prédiction locale de ses passages (posée, confirmée, refusée, expirée), fenêtre RGBA8 du creusé (`FeelWindow`) | non |
| `Private/CleanFeel/PanCleanFeelDust.cpp` | Grains balistiques (`DustSim`) et son de contact (`ContactFeel`) | non |
| `Shaders/CleanFeel/CleanFeel.ush` | Shader du creusé : bord irrégulier, normale de la paroi, ombre de la paroi vers le soleil, parallaxe de près, sillons, rides « pelouse tondue », éclats du fond | GPU |
| `Public/Private/CleanFeel/PanCleanFeelSubsystem.*` | Colle : sous-système de monde (fenêtre vers `T_CleanFeel` + `MPC_Lune.CleanFeel*`, grains en instances, sorties du son) | **oui** |
| `tools/cleanfeel/cleanfeel_integrate.py` | Branchement du shader dans `M_Regolith`, texture, matériau des grains (appelé par `tools/regolith_integrate.py`) | **oui** |
| `tools/cleanfeel/test_cleanfeel.cpp`, `apercu_cleanfeel.cpp`, `hlsl_cale.h` | Tests, et rendu hors moteur qui exécute `CleanFeel.ush` compilé en C++ | - |

Le centimètre lui-même est dans le masque d'E0-1 (couche entamée, `tools/cleanliness/test_passages.cpp`) et la brosse qui repasse dans la tête d'E0-3 (`ToolHeadParams::PassesPerRow`).

## Choix

- **La seule vérité reste le masque** (E0-1). La couche entamée y est un compteur de quarts (0..3) par sous-échantillon, dans une table creuse par tuile : identique chez tous les joueurs, dans les empreintes, les instantanés et les sauvegardes. Sans couche entamée (tous les outils en couche entière), les octets et les empreintes d'E0-1 sont inchangés (`0614e9f316d6e76c`). Réseau : **0 octet de plus** par passage.
- **Brosse : 4 passages par rang, 4 fois plus vite (décidé par Adrien le 6 décembre : garder le débit du GDD)**. La tête de la brosse frotte 4 fois chaque rang (aller, retour, aller, retour) à 40 cm/s avant d'avancer ; `head_speed_mm_s` reste 100 dans `ere0.json` (le débit du GDD, 2 cm × 10 cm/s = 0,002 m²/s, reste la valeur affichée et simulée) et seul `layer_quarters_per_pass: 1` s'ajoute. Mesuré : 0,1200 m² en 60 s, comme avant (`TestChain`) ; la lecture « 4 fois plus lente » aurait donné 0,03 m².
- **Le creux n'existe que dans l'éclairage** : le maillage ne bouge pas. Le shader déduit le relief de la fenêtre (part enlevée, profondeur) : normale de la paroi, ombre portée sur le fond (5 cm de long à 11° de soleil pour 1 cm de paroi), parallaxe à moins de 10 m. Relief coupé au-delà de 25 m (seul l'assombrissement d'E0-2 reste).
- **Bord irrégulier fixé au monde** : bruit de 2,5 cm et 1 cm, périodique de 6,4 m et 2,56 m, autour d'une origine posée sur un réseau de 2 048 m : un bord déjà creusé ne se déforme jamais.
- **Sillons** (Proposition) : pas de 2 mm pour la brosse, 4 mm balayette, 5 mm balai, 1 cm (presque lisses) aspirateur, dans le sens du dernier passage ; estompés quand ils deviennent plus fins que le pixel. Deux rangs de sens opposés renvoient la lumière différemment (« pelouse tondue »).
- **Fond tassé** (Proposition) : les poils tassent le grain, le fond est plus lisse que le sol autour ; éclats rares (verres d'impact) qui brillent face au soleil.
- **Prédiction** : son propre passage creuse le sol tout de suite (profondeur d'un passage : 1/4 de cm pour la brosse) ; il est confirmé par l'hôte, ou retiré s'il est refusé ou sans réponse après 2 s.
- **Grains** (Proposition) : un grain visible par motte, 60 par gramme pour la brosse, 30 balayette, 12 balai, 6 aspirateur ; vol parabolique pur (g = 1,62 m/s², aucune traînée : la signature de la Lune). Brosse : chiquenaudes vers l'arrière ; balayette : gerbe devant ; balai : nappe rasante ; aspirateur : les grains sautent dans la buse (électricité statique). 1 500 grains au plus. Curseur « poussière plus visible » du GDD §6 (`Visibility`).
- **Son de contact** (Proposition) : deux couches mêlées selon la part sale sous la tête (crissement granuleux / frottement lisse), tics de réserve, bip à chaque m² entier, vibration. On entend où il reste de la saleté sans regarder.

## Tête qui suit le curseur (`HeadMode::FollowAim`, E0-3)

- La tête est posée au point visé (`ToolHeadInput::Aim`, le tracé du curseur au sol) et le suit à la vitesse de l'outil au plus (brosse : 40 cm/s, puisqu'elle va 4 fois plus vite pour garder le débit). Elle nettoie tout ce qu'elle parcourt, par passages de 100 ms au plus ; immobile, elle ne produit rien.
- En marchant, la tête suit le curseur qui avance avec le joueur : on nettoie une bande derrière soi. Si le joueur va plus vite que l'outil (balayette 15 cm/s, brosse 40 cm/s), la tête prend du retard ; au-delà de 30 cm (`LiftLagMm`, Proposition), elle se lève et se repose au curseur sans nettoyer l'entre-deux : la trace devient pointillée. C'est le plafond de débit du GDD (largeur × vitesse), pas un bug.
- Mesuré (`TestFollow`) : curseur immobile, 0 passage ; brosse frottée 6 s en va-et-vient sur 20 cm, 59 passages de 4 cm au plus, 0 refusé, 0,0038 m² comptés (centimètre entier enlevé) ; balayette en marchant à 15 cm/s, 0,373 m² en 10 s (plafond 0,375) ; à 60 cm/s, 0,488 m² (plafond 0,500), en pointillé.
- `HeadMode::Pattern` (rangs automatiques) reste le défaut du cœur pour ne changer aucune empreinte : la colle choisit `FollowAim`.

## Sol nettoyé « blanc-gris »

Dans la fenêtre de 64 m, `CleanFeelRecolor` remplace la couleur du régolithe par un fond uniforme (albédo 0,22, contre ~0,12 pour le sol sale) qui ne garde que 15 % de la texture d'origine (Proposition, réglable : `FloorAlbedo`, `FloorTexture`). La couche entamée (brosse pas encore repassée 4 fois) reste plus grise : le fond n'est pleinement blanc-gris que quand le centimètre entier est enlevé (chaque quart a déjà rapporté sa part des m²).

Au-delà de 32 m, c'est le masque d'E0-2 qui colore (`Regolith_CleanDarken = 0,35`, sol plus sombre). Pour que le sol nettoyé soit aussi plus clair au loin, il faut un changement dans `Shaders/Regolith/Regolith.ush` (fichier du fil POC) : `saturate(P.CleanDarken)` -> `clamp(P.CleanDarken, -1.0, 1.0)` à la ligne qui applique `CleanDarken`, et `Regolith_CleanDarken = -0,8` dans `regolith_integrate.py`. Voir INTEGRATION.md.

## Profondeur réglable

La profondeur est purement visuelle : le débit, les m², la poussière (100 g/m²) et les quarts de la brosse n'en dépendent pas. `pan.Nettoyage.ProfondeurCm` (0 à 10, défaut 1) est envoyée à `MPC_Lune.CleanFeelDepthCm` par le sous-système ; `-ProfondeurNettoyage=3` la règle au lancement. L'ombre de la paroi s'allonge avec (15 cm à 11° de soleil pour 3 cm). Rendu hors moteur : `apercu_cleanfeel <dossier> --profondeur 3`.

## Écarts au réel

100 g/m² de poussière (E0-5) font en vrai ~0,07 mm de régolithe ; 1 cm est donc 140 fois trop profond. C'est assumé, comme le sol nettoyé plus sombre : c'est ce qui rend le geste lisible.

## Tester

```
cmake -S tools/cleanfeel -B build/cleanfeel -DCMAKE_BUILD_TYPE=Release
cmake --build build/cleanfeel
ctest --test-dir build/cleanfeel --output-on-failure
build/cleanfeel/apercu_cleanfeel <dossier>     # 3 images PPM du creusé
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
| Le shader compile en C++ et rend | `cleanfeel_shader_cpp` | 3 images |

Le shader n'a pas été compilé par un compilateur HLSL (pas de dxc dans le cloud) : il est écrit dans le sous-ensemble commun HLSL / C++ et exécuté par l'aperçu ; la compilation dans Unreal est à faire par le fil POC.

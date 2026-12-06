# Ressenti du nettoyage : le régolithe creusé

Fil « Rendre le nettoyage satisfaisant » (6 décembre 2026). Demande d'Adrien : quand on nettoie, voir une vraie différence, le régolithe **creusé** là où il a été enlevé, pas seulement un masque plus sombre ; c'est la mécanique principale, elle doit être la plus satisfaisante possible.

Proposition détaillée (coûts, réseau, maquettes) : https://claude.ai/artifact/6AwkshhESCdwx9dwaDNnfu. Tout ce qui n'est pas dans le GDD v0.10 est marqué **Proposition**.

## Décisions d'Adrien (6 décembre 2026)

1. **Profondeur : 1 cm** pour la couche entière.
2. **Elle dépend de l'outil** : la brosse à dents doit repasser plusieurs fois au même endroit pour enlever le centimètre ; les autres outils l'enlèvent d'un coup.
3. **Aussi en jeu** : chaque passage de brosse ramasse 1/4 de la poussière ; les m² ne comptent qu'une fois le centimètre entier enlevé.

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

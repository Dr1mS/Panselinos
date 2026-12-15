# Pansélinos — Game Design Document (v0.11, décembre 2026)

*Projet d'Adrien « Dr1mS » (Annecy). Jeu coopératif de nettoyage de la Lune à l'échelle 1:1, sous Unreal Engine 5, construit par une équipe d'agents Claude Code.*

*v0.11 (15 décembre 2026) : intègre les décisions prises par Adrien pendant la slice de l'ère 0 : ère 0 d'environ 1 h pour une équipe normale de 4 (§3.5, gate VS du §8.2) ; brosse à dents qui enlève toute la couche en un passage et outils qui nettoient toute leur largeur à toute vitesse (§3.4.1) ; sol nettoyé blanc-gris, lisse, sans petits cailloux (§2.5, §6) ; hub de l'ère 0 : vente par fusée payée à la réception sur Terre, quatre tailles de fusée, silo, QG d'atterrissage puis dépôts avancés posés par les joueurs, carte, % de la Lune, casiers (§3.2, §3.4.2, §3.6, nouveau §3.9) ; Matrice de l'ère 0 : améliorations nombreuses et partagées, réserves à moitié prix, bottes et saut améliorables, écart assumé aux déplacements (§3.4.4, §3.9). Le 100 % reste la fin du jeu (§3.5, règle 7, déjà en v0.10). Cinq incohérences restent ouvertes, listées dans les Caveats. Ce qui n'est pas tranché est marqué **Proposition**.*

*v0.10 (5 décembre 2026) : intègre les décisions prises par Adrien pendant le POC « Lune 1:1 » : origine du monde commune et déplacement décidé par le client (§2.4, §4.1), fin du jeu au 100 % (§3.5), déplacements des joueurs (§3.4.4), station Albédo (§3.8), écarts de direction artistique (§6), crédits Cesium ion (§7.3) ; porte les petits cratères procéduraux à 1–120 m de diamètre (§2.5). Ce qui n'est pas tranché est marqué **Proposition**.*

Pansélinos est faisable si l'on accepte trois décisions structurantes : (1) « nettoyer » modifie une **couche de surface** (masque de poussière), pas la géométrie, ce qui permet d'utiliser un terrain lunaire réel statique et streamé ; (2) l'automatisation est **simulée en agrégé** (fronts de nettoyage et flux logistiques calculés par cellule de ~1 km²), jamais robot par robot au-delà de la bulle des joueurs ; (3) le réseau multi-hôtes par zones est un **système à construire soi-même** au-dessus des listen servers d'UE5, à dé-risquer dès le premier mois.

## TL;DR

- **Le 100 % est atteignable mathématiquement** : la Lune fait ~37,9 millions de km² ; pour la nettoyer en ~400 heures de jeu, la flotte finale doit traiter ~26 km²/s, soit ~10 ordres de grandeur au-dessus d'une brosse à dents (~0,002 m²/s). La progression est donc une échelle de 6 « ères » qui multiplient chacune le débit, avec une simulation agrégée à coût CPU constant — exactement là où Moon Sweepers s'effondre (FPS à 10 avec ~300 robots, selon des avis Steam).
- **La vraie Lune est disponible gratuitement** : les modèles numériques de terrain LRO/LOLA (118 m global, 59 m entre 60°S et 60°N avec Kaguya, jusqu'à 5 m aux pôles) sont dans le domaine public via le PDS/USGS ; Cesium for Unreal (Apache 2.0) sait déjà afficher une Lune entière dans UE5, mais le service Cesium ion est payant en usage commercial — d'où la recommandation d'auto-héberger des tuiles produites depuis les données NASA brutes, et d'ajouter le détail fin par génération procédurale (PCG, Nanite).
- **Le multijoueur à ~100 joueurs est le risque n° 1** : UE5 ne propose ni multi-hôtes ni « server meshing » natif (Iris est encore marqué expérimental dans la documentation 5.7, la réplication Mass via Iris n'est pas prête), et même Star Citizen n'a livré que le meshing statique (jusqu'à 700 joueurs stables selon la lettre de fin d'année 2025 du président de CIG) en travaillant encore sur le dynamique en 2026. Il faut prototyper le découpage spatial (2 puis 4 hôtes, frontières à hystérésis, migration de zone) avant toute production de contenu.

---

## 1. Vision, piliers, public cible, ton

### 1.1 Pitch

> « Le Groupe Albédo a remporté l'appel d'offres. Il ne reste plus qu'à nettoyer la Lune. Toute la Lune. Votre kit de bienvenue contient une brosse à dents. »

Pansélinos est un jeu coopératif incrémental et d'automatisation : de quelques joueurs à une centaine, on nettoie la Lune réelle, cratère par cratère, à l'échelle 1:1, de la brosse à dents jusqu'à des essaims de machines planétaires, jusqu'au **100 % réel** de la surface.

### 1.2 Piliers (ordre de priorité)

| # | Pilier | Ce que ça implique | À éviter |
|---|---|---|---|
| 1 | **L'automatisation brille** | Chaque ère ajoute une nouvelle *couche* d'automatisation, pas juste un robot plus rapide | J.O.O.N.A.S. comme seul robot final |
| 2 | **La progression ne s'essouffle jamais** | Déblocage significatif toutes les 20–45 min au début, 1–3 h en fin de partie | « Fun 6 heures, puis attente » |
| 3 | **La vraie Lune, belle et lisible** | Relief réel, sites historiques réels, lumière rasante, Terre dans le ciel | Monde plat répétitif |
| 4 | **Coop à grande échelle** | 1 → ~100 joueurs + viewers, rôles différenciés | Plafond de 16 joueurs |
| 5 | **Réaliste en base, cynique en surface** | Physique, données et objets crédibles ; l'humour vient de l'entreprise | Gags qui cassent l'immersion |

### 1.3 Public cible

- **Cœur** : joueurs de Factorio, Satisfactory, Dyson Sphere Program, Shapez, jeux incrémentaux et « simulateurs de travail » (PowerWash Simulator) qui *aiment* les objectifs démesurés.
- **Secondaire** : groupes d'amis, communautés de streamers (mode viewers, §5), passionnés d'espace et d'Apollo.
- **Non-cible assumée** : qui veut « finir » en 10 heures. La page Steam le dit clairement.

### 1.4 Ton et entreprise fictive

**Le Groupe Albédo — Nettoyage Sidéral Intégral S.A.** (la Lune est sombre — albédo géométrique de 0,12 selon la fiche NASA NSSDC, contre 0,434 pour la Terre : l'entreprise s'est engagée contractuellement à la rendre « plus blanche » ; l'Indice d'Albédo Corporate est un KPI affiché au QG.)

- **Slogan** : « Nous rendons la Lune à sa blancheur d'origine.\* » — *\*Blancheur d'origine non garantie. La Lune n'a jamais été blanche.*
- **Valeurs** : Propreté, Productivité, Positivité, Pénalités.
- **Votre poste** : « Technicien·ne de Surface Extra-Atmosphérique, Grade 0 ». Le PDG n'apparaît qu'en hologramme pré-enregistré, depuis un yacht.
- **IA de l'entreprise : P.É.N.É.L.O.P.E.** (*Programme d'Entretien Numérique Et de Logistique Orbitale Pour l'Entreprise*), clin d'œil à Pénélope qui défait sa tapisserie : les micrométéorites redéposent un peu de poussière, « excellent pour la récurrence du chiffre d'affaires ».

**Exemples de lignes** (RH passive-agressive, jamais méchante) :

- *Accueil* : « Bienvenue sur la Lune, collaborateur·rice ! Votre brosse à dents vous est prêtée à titre gracieux. Sa perte sera retenue sur un salaire que vous ne percevez pas encore. »
- *Premier m²* : « Un mètre carré. Plus que 37 899 999 999 999. Je suis fière de vous, dans les limites prévues par la grille d'évaluation. »
- *Nuit lunaire* : « La nuit lunaire dure environ 14 jours terrestres. La direction vous rappelle que l'obscurité n'est pas un motif d'absence. »
- *Apollo 11* : « Patrimoine historique détecté. Ne nettoyez PAS les empreintes. La direction juridique a été très claire, et très chère. »
- *Robot coincé* : « L'unité B-7 signale une pente de 31°. Elle a été placée en arrêt maladie. Son remplaçant arrive par la prochaine fusée, facturée à votre équipe. »
- *1 %* : « Félicitations ! 1 % de la Lune. À ce rythme, il vous faudra environ… je préfère ne pas vous démotiver. Voici un badge. »

**Règles d'écriture** : aucune marque réelle ; agences publiques et missions historiques citées factuellement et avec respect — l'humour vise l'entreprise fictive, jamais les astronautes.

---

## 2. La Lune 1:1

### 2.1 Chiffres de base

| Grandeur | Valeur | Conséquence de design |
|---|---|---|
| Rayon moyen | 1 737,4 km (rayon moyen volumétrique, fiche NASA NSSDC ; rayon de référence des cartes LOLA/SLDEM : 1 737 400 m) | Circonférence ~10 917 km |
| Surface | ≈ 37,9 millions de km² (4πR²) | 100 % = 3,79 × 10¹³ m² |
| Gravité | 1,62 m/s² (fiche NASA NSSDC) | Véhicules qui décollent sur les bosses (défaut cité dans Moon Sweepers)\[1\] : suspensions et « mode adhérence » |
| Jour synodique | 29,53 jours terrestres (fiche NASA NSSDC) | ~14,75 jours de jour puis de nuit |
| Vitesse du terminateur à l'équateur | ≈ 15,4 km/h en temps réel | Base de la « course au terminateur » |
| Délai Terre–Lune | ≈ 1,3 s | Latence des « ordres du siège » |
| Face cachée | Jamais visible de la Terre | Pas de Terre dans le ciel, relais de communication obligatoires |

### 2.2 Données réelles utilisables

| Jeu de données | Résolution | Couverture | Licence | Usage |
|---|---|---|---|---|
| **LRO LOLA LDEM 118 m** (256 pixels/degré) | 118,45 m/pixel à l'équateur | Globale | Domaine public (fiche USGS Astrogeology : « Access Constraints: public domain »)\[2\] | Socle global, distances, carte stratégique |
| **SLDEM2015** (LOLA + caméra Terrain de Kaguya/SELENE) | 512 pixels/degré, ~59 m, précision verticale ~3–4 m | 60°S–60°N | Domaine public (PDS/USGS)\[3\]\[4\] | Terrain jouable principal |
| **LOLA polaires** | 60 m → jusqu'à 5 m au-delà de 87,5° | Pôles\[5\] | PDS (NASA) | Pôles (fin de partie) |
| **DTM stéréo LROC NAC** | ~2–5 m, tuiles locales\[6\] | Sites ciblés | NASA/ASU via PDS (vérifier crédits) | Sites historiques |
| **Chang'e-2 DEM** | 20 m global (utilisé par un simulateur publié sur arXiv)\[6\] | Globale | À clarifier auprès de la CNSA — **pas d'usage sans clarification** | Option future |
| **Cesium Moon Terrain** | Fusion LOLA/Kaguya 59 m, LOLA 60→5 m aux pôles\[5\] | Globale | Plugin Apache 2.0 ; Cesium ion gratuit **uniquement non commercial**, commercial dès 149 $/mois\[7\]\[8\] | Prototype ; en production, tuiles auto-hébergées |

Point clé : la **résolution réelle s'arrête à ~59 m** sur l'essentiel de la Lune. Tout ce que le joueur voit à pied — cailloux, petits cratères, régolithe — doit être **généré** (§2.5) : le relief réel donne la silhouette, le procédural donne la matière.

### 2.3 Sites historiques et objets réellement documentés

**Imagerie orbitale.** Les images LROC montrent aux sites Apollo les étages de descente, les rovers, les expériences et même les traces de pas.\[9\]\[10\] En orbite basse (jusqu'à ~21 km) en 2011, LRO a photographié avec une netteté inédite Apollo 12, 14 et 17, où les traces sont distinctes.\[11\] En 2012, Mark Robinson (responsable de LROC) a conclu : « From the LROC images it is now certain that the American flags are still standing and casting shadows at all of the sites, except Apollo 11. »\[9\]\[12\] Le drapeau d'Apollo 11 a été renversé par le souffle du moteur au décollage, comme l'avait rapporté Buzz Aldrin.\[13\] Les couleurs ont probablement été blanchies par les UV (hypothèse non vérifiable depuis l'orbite).\[14\]

**Déchets humains.** Les six missions Apollo ont laissé **96 sacs de déchets humains**, selon des chiffres attribués au *Catalogue of Manmade Material on the Moon* de la NASA et repris par NBC News.\[15\]\[16\]\[17\] Pour Apollo 11, ce catalogue liste notamment un sac à vomi, deux collecteurs d'urine et un « defecation collection device », à côté du sismomètre et d'un disque commémoratif portant des messages de 73 pays.\[15\]\[18\] Le total de matériel humain sur la Lune dépasse **187 400 kg** selon une compilation encyclopédique, une autre donnant 218 829 kg (écart lié au périmètre)\[19\]\[20\] ; le jeu retiendra « plus de 180 tonnes ».\[17\]

**Plus gros objets** : cinq troisièmes étages S-IVB de Saturn V écrasés volontairement — les objets humains les plus lourds sur la Lune —,\[19\] des étages d'ascension de LM, et de nombreuses sondes écrasées (Luna, Lunar Orbiter, Surveyor 2, Beresheet et Vikram en 2019, Hakuto-R M1 en 2023 et M2 « Resilience » en 2025).\[21\]\[22\]\[23\]

| Site | Année | Objets réels à placer | Rôle en jeu |
|---|---|---|---|
| Luna 2 (impact) | 1959 | Premier objet humain à toucher la Lune\[24\] | Premier « Dossier Patrimoine » |
| Apollo 11, Mare Tranquillitatis | 1969 | Étage de descente, drapeau couché, sismomètre, rétroréflecteur, disque, sacs, traces | Départ narratif (« Base Tranquillité ») |
| Apollo 12 | 1969 | Sonde Surveyor 3 proche, ALSEP, traces | « Fouille d'une sonde plus ancienne » |
| Apollo 14, Fra Mauro | 1971 | Chariot MET, balles de golf d'Alan Shepard, « javelot » improvisé | Jalon humoristique\[16\]\[25\] |
| Apollo 15, Hadley | 1971 | Premier rover (LRV), *Fallen Astronaut*, rétroréflecteur | Déblocage du premier véhicule\[17\] |
| Apollo 16, Descartes | 1972 | LRV, photo de famille de Charlie Duke\[26\] | Jalon émotionnel |
| Apollo 17, Taurus-Littrow | 1972 | LRV, drapeau debout, dernières traces humaines\[10\]\[12\] | Déblocage de la flotte |
| Lunokhod 1 et 2 | 1970, 1973 | Rovers soviétiques et traces | Jalon « robots autonomes » |
| Chang'e 3 et 4 (face cachée) | 2013, 2019 | Atterrisseurs, rovers Yutu | Jalon « face cachée » |
| Chang'e 5 et 6 | 2020, 2024 | Étages de descente | Mi-partie |
| Chandrayaan-3 (pôle Sud) | 2023 | Vikram/Pragyan | Jalon « pôle Sud » |

**Règle « patrimoine »** : ces sites se *préservent* (la NASA a publié en juillet 2011, mis à jour en octobre 2011, ses *Recommendations to Space-Faring Entities: How to Protect and Preserve the Historic and Scientific Value of U.S. Government Lunar Artifacts*, que le Congrès américain cite nommément dans le *One Small Step to Protect Human Heritage in Space Act* voté en 2020). Traces et objets historiques sont **non nettoyables** : on balise, on scanne (codex), on nettoie *autour* ; un site balisé compte comme surface traitée. Les débris de sondes écrasées non patrimoniales sont ramassables. Les positions doivent venir des cartes de traverse NASA/LROC ; les objets à localisation « inconnue » sont placés de façon plausible et signalés « position estimée ».

### 2.4 Représenter une sphère de 1 737 km dans UE5

**Le moteur (UE 5.8, sorti le 17 juin 2026, dernière version majeure prévue d'UE5 ; UE6 annoncé pour 2027).**\[27\]\[28\]\[29\]

- **Large World Coordinates** : transformations en double précision, WORLD_MAX par défaut de 88 millions de km — la Lune tient largement.\[30\]\[31\] Mais des développeurs rapportent des vibrations de sommets en vue à la première personne loin de l'origine.\[32\] **Décision (v0.10, 5 décembre 2026)** : une **origine fixe commune** à toute la Lune, à toutes les zones et à tous les hôtes, sans rebasage. Le POC mesure moins de 0,5 mm de tremblement à 1 m de la caméra, à l'origine comme aux antipodes, car UE 5.8 calcule en doubles et rend par rapport à la caméra (mesuré sur maillages statiques). Reste à confirmer sur les personnages animés, les effets et la physique aux antipodes (test R8 du document d'architecture réseau). **Repli** : origine locale par zone (rebasing), seulement si R8 échoue.
- **World Partition** : streaming par grille pensé pour des mondes plats ; utile pour les acteurs, pas pour la sphère. Un fil du forum Epic documente des erreurs de packaging quand des objets sortent des limites LWC.\[33\]
- **Landscape** : champ de hauteur plat, inadapté. **Mesh Terrain** (expérimental en 5.8, terrain 3D par maillage compatible PCG)\[34\]\[35\] : à surveiller, pas sur le chemin critique.
- **Gravité radiale** : à gérer côté personnage et véhicules (direction de gravité personnalisée du Character Movement depuis 5.4, à valider en prototype).

| Option | Pour | Contre | Verdict |
|---|---|---|---|
| **A. Cesium for Unreal + tuiles 3D auto-hébergées** (depuis LOLA/SLDEM) | Ellipsoïde IAU2015_Moon supporté (plugin ≥ 2.7) ; streaming LOD ; déjà utilisé pour un simulateur NASA (Buendea) ; gratuit\[36\]\[37\]\[38\] | Pipeline de tuilage à construire ; compatibilité UE 5.8 à vérifier | **Recommandé** |
| **B. Voxel Plugin 2 (nœud « planète »)** | Planète depuis 6 cartes de hauteur ; Mars à l'échelle réelle démontrée ; Nanite à l'exécution\[39\]\[40\] | « Can be buggy » ; documenté pour 5.6/5.7\[41\]\[42\] | **Plan B** |
| **C. Géométrie maison** (cube-sphère + quadtree) | Contrôle total | Le plus long pour un débutant UE5 | Dernier recours |
| **D. Cesium ion (service)** | Le plus rapide | Payant en commercial, dépendance réseau\[7\]\[43\] | Prototype seulement |

**Structure de données de jeu** : une **cube-sphère hiérarchique**. Au niveau 11, 6 × 4¹¹ ≈ 25 millions de cellules de ~1,5 km² ; au niveau 12, ~100 millions de ~0,38 km². Chaque cellule stocke un **taux de propreté** (1 octet → ~25–100 Mo) et quelques attributs (pente, éclairement, ressources, patrimoine). Le détail fin (traces d'outils) n'existe que dans un **masque haute résolution** (~2–5 cm/texel) autour des joueurs, « fondu » dans la cellule quand ils s'éloignent.

### 2.5 Générer le détail au-delà des données réelles

1. **59 m → 5 m** : bruit fractal contraint (le relief réel fixe la basse fréquence) et adoucissement des cratères selon l'âge.
2. **Petits cratères (1–120 m de diamètre**, décision du 5 décembre 2026, au lieu de 1–60 m) : population procédurale en loi de puissance, modulée par l'âge géologique (mers = moins de cratères), semis déterministe identique sur tous les PC (indispensable au réseau).
3. **Blocs** : PCG + Nanite, plus denses autour des cratères frais ; assets photogrammétriques de l'auteur.
4. **Régolithe** : matériau à couches (poussière / sol compacté / traces), effet d'opposition (plus brillant soleil dans le dos).
5. **La poussière** est la *couche de jeu* : nettoyer révèle un sol **blanc-gris, lisse**, débarrassé des petits cailloux de décor (décision du 15 décembre 2026, remplace « plus sombre »), lisible à 1 m comme depuis l'orbite.

### 2.6 Éclairage et cycle jour/nuit

- **Soleil dur** : une lumière directionnelle intense, ciel noir, ombres adoucies par le sol et le « clair de Terre », plus un léger débouchage adopté pour la lisibilité (§6). Lumen allégé (5.8, vise 60 fps) ; MegaLights (production en 5.8)\[28\]\[34\] pour les projecteurs de nuit.
- **La Terre** est fixe dans le ciel d'un lieu donné : repère de navigation ; absente sur la face cachée, ce qui crée un « ailleurs ».
- **Terminateur** : ombres immenses, la Lune y est la plus belle ; le jeu pousse à y être souvent.
- **Compression du temps** réglable par le créateur. **Défaut : ×60** → cycle complet en ~11,8 h réelles ; le terminateur avance alors à ~925 km/h à l'équateur : visible, rattrapable en véhicule rapide.
- **La nuit** : pas de solaire (stockage, centrales, câbles vers la face éclairée), températures, phares. C'est la saison de la logistique, pas une pause. Les pôles (pics de lumière quasi permanente, ombres éternelles) sont la destination de fin de partie.

---

## 3. Gameplay

### 3.1 Ce que la presse et les joueurs disent de Moon Sweepers

**Faits** : sorti le 23 octobre 2026 sur Steam (Windows), par DragDrop Games (équipe finlandaise de deux personnes selon des sites de fans), sous Unity, à 8,99 $, coop jusqu'à 16 joueurs.\[44\]\[45\]\[46\]\[47\]\[48\] Une semaine après la sortie, le studio annonçait 600 000 joueurs et un pic d'environ 70 000 simultanés\[49\] ; le patch 1.0.3 a rendu les améliorations partagées en coop, le 1.0.4 a retravaillé J.O.O.N.A.S.\[50\] ; la mise à jour 1.1, prévue en décembre 2026, promet « new production machines », « better automation » et « expanded progression », et le studio évoque l'après-100 % (« Spoiler alert: more work »).\[51\]\[52\] Avis Steam : 78 % positifs sur 1 362 au 27 octobre (Gamemeca) ; 75 % sur 434 avis en français.\[48\]\[53\]

**Salué** : la progression intuitive « des brosses à dents aux véhicules et à l'automatisation », la joie de nettoyer ensemble (Gamemeca), la musique apaisante, le plaisir visuel du sol propre, l'humour de l'équipage à brosses à dents.\[48\]\[50\]

| Reproche | Source | Réponse de Pansélinos |
|---|---|---|
| « Fun for 6 hours, then a waiting game with virtually zero progression » | Avis Steam le plus utile (27,5 h)\[1\] | Six ères, déblocages mesurés par simulateur (gate P2) |
| Améliorations épuisées avant 1 % de la zone | Gamemeca\[48\] | Courbes calibrées sur le 100 % |
| 3 robots, J.O.O.N.A.S. à 20 000 $ sans palier, « nothing is exponential » | Avis Steam\[1\] | Arbre d'automatisation à couches |
| 12 terminaux de vente par avant-poste, pas de puits à poussière | Avis Steam\[1\] | Aucun plafond arbitraire, puits internes |
| Pas de blueprints ni d'indicateurs d'entrée/sortie | Avis Steam\[1\] | Blueprints dès l'ère 2 |
| « struggling to reach 10FPS » avec ~300 J.O.O.N.A.S. à 18,2 % ; ~30 FPS sur RTX 4090 en fin de partie | Avis Steam\[1\] | Simulation agrégée (§3.4.3) |
| Véhicules qui décollent, pas de téléporteurs, une seule balise | Avis Steam\[1\] | Physique lunaire réglée, transport (rover, navette entre dépôts, vol : §3.4.4), carte riche |
| Monde hexagonal plat (~160 000 secteurs selon des joueurs, non officiel) | Site de fans\[54\] | Lune réelle 1:1 |

### 3.2 Boucle de base

- **Micro (secondes)** : je nettoie → la poussière remplit ma réserve → feedback immédiat (sol, compteur de m²).
- **Courte (minutes)** : je dépose au QG ou à un dépôt avancé → silo → la fusée part pour la Terre quand elle est pleine → vente en **Crédits Albédo (CA)**, payée à la réception → achats dans la **Matrice de Productivité** (arbre partagé tenu par le créateur) (§3.9).
- **Longue (heures)** : je construis une chaîne collecte → transport → transformation → expédition, je l'automatise, je la copie (blueprints) → croissance exponentielle → nouvelle ère.
- **Méta (dizaines d'heures)** : Dossiers Patrimoine, réseau d'énergie et de communications, face cachée, pôles, 100 %.

### 3.3 Ce que « nettoyer » veut dire

| Couche | Réalité | En jeu | Ressource |
|---|---|---|---|
| **Poussière fine** | Abrasive et électrostatique, problème connu des missions Apollo | Couche principale | Poussière brute → raffinée (oxygène, métaux, verre, briques) |
| **Débris** | Blocs autour des cratères frais | Ramasser/broyer | Agrégats |
| **Déchets humains** | Sacs, équipements, étages, sondes | Objets uniques (hors patrimoine) | Composants rares, primes du « Musée d'entreprise » |
| **Patrimoine** | Apollo, Luna, Chang'e… | Baliser et scanner, jamais effacer | Déblocages narratifs et technologiques |

**Redéposition** très légère (micrométéorites, éjecta des machines), **plafonnée et désactivable** : le 100 % est un instantané « certifié » quand la dernière cellule dépasse 99,5 %.

### 3.4 Outils, machines et automatisation

#### 3.4.1 Outils et véhicules (ères 0–2)

| Outil / véhicule | Largeur × vitesse | Débit (m²/s) | Temps pour 1 km² |
|---|---|---|---|
| Brosse à dents (fournie) | 2 cm × 10 cm/s | 0,002 | ~16 ans |
| Balayette | 25 cm × 20 cm/s | 0,05 | ~8 mois |
| Balai-brosse industriel | 60 cm × 0,5 m/s | 0,3 | ~5 semaines |
| Aspirateur dorsal | 1 m × 0,8 m/s | 0,8 | ~2 semaines |
| Autolaveuse à conducteur | 1,5 m × 2 m/s | 3 | ~4 jours |
| Rover-balayeur (rétro-ingénierie du LRV) | 3 m × 4 m/s | 12 | ~23 h |
| Moissonneuse à régolithe | 12 m × 6 m/s | 72 | ~3,9 h |
| Méga-racleuse articulée | 40 m × 8 m/s | 320 | ~52 min |

**Outils à main de l'ère 0 (décision du 15 décembre 2026)** : chaque outil nettoie **toute sa largeur à toute vitesse**, même en marchant ; la **brosse à dents enlève toute la couche en un seul passage**. Les vitesses du tableau sont celles du geste de référence ; en jeu, la tête de l'outil suit le geste jusqu'à l'allure de marche (**Proposition** : 3,5 m/s pour les quatre outils, réglée par l'équilibrage), soit au plus ~0,07 m²/s pour la brosse à dents et ~3,5 m²/s pour l'aspirateur dorsal. Une équipe de 4 tient ainsi ~12 m²/s en fin d'ère 0 (simulateur).

#### 3.4.2 Automatisation — là où le jeu doit briller

| Ère | Couche (verbe du joueur) | Unités typiques | Débit total visé | Nouveaux systèmes |
|---|---|---|---|---|
| 0 — Manuel | Nettoyer | Brosse → aspirateur | ~10 m²/s (équipe) | QG, dépôts avancés, fusées et silo, Matrice (§3.9) |
| 1 — Véhicule | Conduire | Autolaveuse, rover | ~10² m²/s | Solaire, batteries, routes |
| 2 — Machines | Construire | Moissonneuse, racleuse, robots suiveurs | ~10³ m²/s | Convoyeurs, compacteurs, **blueprints** |
| 3 — Flottes | Programmer | Robots autonomes spécialisés (éclaireur, balayeur, transporteur, réparateur), essaims de drones | ~10⁵ m²/s | **Ordres de zone**, priorités, recharge, réparations |
| 4 — Réseau | Planifier | Avant-postes autoréplicants, trains de régolithe, catapultes électromagnétiques | ~10⁶ m²/s | Réseau d'énergie planétaire, relais, **logique conditionnelle** |
| 5 — Planétaire | Gouverner | Fronts de nettoyage continentaux, essaims, cartographie orbitale | ~3 × 10⁷ m²/s | Directives globales (depuis la station Albédo, §3.8), pôles |

**Inspirations** : Factorio (ratios, blueprints, réseau logistique), Satisfactory (construction à la première personne sous UE5 ; plus de 5,5 millions d'exemplaires vendus au 24 décembre 2023 selon Coffee Stain Studios), Dyson Sphere Program (passage à l'échelle planétaire), jeux incrémentaux (paliers multiplicatifs), Shapez (lisibilité des flux).

#### 3.4.3 Simulation : détaillée près des joueurs, agrégée ailleurs

- **Bulle de détail** (~1–2 km autour de chaque joueur) : machines visibles, navigation réelle ; plafond par zone (ex. 300 machines en détail, le reste en « fantômes » animés sans logique).
- **Hors bulle** : chaque cellule reçoit des **flux** (machines assignées × débit × facteurs de pente, énergie, nuit), mis à jour tous les 1–10 s. Coût proportionnel aux cellules *actives*, pas aux robots : 10 000 robots sur une cellule coûtent autant qu'un seul.
- **Logistique** : graphe de nœuds (dépôts, usines) et d'arêtes (routes, convoyeurs, trains) résolu comme un problème de flux avec tampons.
- **Cohérence** : en entrant dans une cellule, la bulle est matérialisée depuis l'état agrégé (positions déterministes), sans saut visible.

#### 3.4.4 Déplacements des joueurs

Les moyens de transport des joueurs sont distincts des outils et véhicules qui nettoient (§3.4.1) : ils servent à aller travailler, pas à nettoyer. Leur portée grandit avec les ères, comme celle du front.

**Écart assumé (décision du 15 décembre 2026)** : la marche et le saut s'améliorent un peu dès l'ère 0, dans la Matrice (§3.9). La vitesse à pied ne vient que des **bottes**, ×1,45 au plus, et seulement hors nettoyage (en nettoyant, c'est l'outil qui fixe l'allure) ; le **saut** monte à 4,4 m au plus, pour laisser sa place au jetpack de l'ère 1.

| Moyen | Quand | Rôle | Statut |
|---|---|---|---|
| À pied, première personne, bonds lunaires | Dès l'ère 0 | Travailler au contact du sol ; bottes (×1,45 au plus hors nettoyage) et saut (4,4 m au plus) améliorables | Décidé |
| **Rover de transport** | Ère 1 | Relier dépôts et front, transporter l'équipe ; il va vite mais ne nettoie pas | Décidé (distinct des véhicules qui nettoient) |
| **Navette automatique entre dépôts** | Ère 1 | Voyage rapide entre dépôts reliés par route, justifié par la logistique | Décidé : **pas de téléporteur** |
| **Jetpack** | Vers le milieu de l'ère 1 | Avant-goût du vol : poussées de quelques secondes (franchir un rebord, récupérer une capsule) | Décidé ; heure et autonomie à fixer |
| **Sauteur à fusée** | Milieu de partie (**Proposition** : ère 3) | Premier vrai vol, balistique : ouvrir un front sans route, repérer d'en haut | Décidé (vol = récompense de milieu de partie) |
| Navette orbitale | Ère 5 | Monter à la station Albédo (§3.8), redescendre sur n'importe quel front | **Proposition** |

**Équipement du joueur (décidé par Adrien le 15 décembre 2026).** La Matrice de l'ère 0 vend aussi de l'équipement personnel, partagé par toute l'équipe sauf les couleurs de combinaison : bottes, saut, visière, combinaison. Les joueurs n'ont pas à tout acheter pendant l'ère 0 ; ils choisissent selon leur besoin, le reste se garde pour l'ère 1. Garde-fous, pour que les transports ci-dessus restent le vrai saut de vitesse :
- **Vitesse à pied par les bottes seulement**, plafond **×1,45** (marche 3,5 → ~5,1 m/s), et **hors nettoyage** : l'outil garde son allure quand on nettoie. Aucune autre amélioration ne touche la vitesse à pied.
- **Saut plafonné à ~4,4 m** (2,8 m au départ) : le jetpack de l'ère 1 garde son intérêt.
- **Proposition** : un rover de transport d'au moins ~25 m/s, pour rester nettement devant un joueur équipé.
Détail des 17 nœuds et mesures au simulateur : `docs/equilibrage/ere0.md` et `PanselinosPOC/Data/Balance/ere0.json`.

### 3.5 Progression : ordres de grandeur et courbes

- Surface : 3,79 × 10¹³ m². Objectif : **300–600 h** de jeu de groupe (cible 400 h).
- Débit moyen sur 400 h (1,44 × 10⁶ s) : ≈ **2,6 × 10⁷ m²/s ≈ 26 km²/s**.
- La croissance étant exponentielle (×10 toutes les ~50 h en moyenne), la flotte finale doit atteindre ~**3 × 10⁷ m²/s**, et ~90 % de la Lune est nettoyée dans les ~60 dernières heures.
- Brosse à dents → fin : 0,002 → 3 × 10⁷, soit **~10¹⁰**.
- **L'ère 0 dure ~1 h pour une équipe normale de 4** (décision du 15 décembre 2026) : premier véhicule (autolaveuse) vers 1 h ; au simulateur, une équipe qui optimise y arrive vers 47 min, une équipe qui flâne vers 1 h 30.

| Jalon | Surface cumulée | Équivalent | Temps cible (4 joueurs) | Ère |
|---|---|---|---|---|
| Premier m² | 1 m² | Un paillasson | 5 min | 0 |
| Parking | 10³ m² | Parking de supermarché | ~12 min (simulateur) | 0 |
| Stade | 10⁴ m² | Terrain de football | ~40 min (simulateur) | 0 |
| 1 km² | 10⁶ m² | Un quartier | 10 h | 2 |
| Lac d'Annecy | ~27 km² | Clin d'œil local | 25 h | 2→3 |
| Base Tranquillité | 10³ km² | Région locale | 60 h | 3 |
| 1 % | 3,8 × 10⁵ km² | ~ l'Allemagne | 150 h | 4 |
| 10 % | 3,8 × 10⁶ km² | ~ l'Union européenne | 280 h | 4→5 |
| 100 % | 3,79 × 10⁷ km² | La Lune | ~400 h | 5 |

**Règles anti-essoufflement (vérifiées par simulateur, gate P2)** :

1. **Intervalle maximal sans déblocage significatif** : 45 min jusqu'à 50 h ; 2 h jusqu'à 200 h ; 3 h ensuite.
2. **Chaque ère change le verbe** du joueur ; une ère qui n'ajoute que des chiffres est refusée.
3. **Trois monnaies** : Crédits Albédo (économie), Points de Certification (surface, débloquent les ères), Dossiers Patrimoine (découverte, technologies et lore).
4. **Coûts ×1,15–×1,5 par palier, gains ×2–×10 par technologie**, multiplicateurs composés (outil × énergie × logistique × logiciel).
5. **Attendre n'est jamais la meilleure stratégie** : si le simulateur le montre, on ajoute un levier actif.
6. **Hors ligne plafonné** : rattrapage de 8 h maximum à 50 % d'efficacité.
7. **Le 100 % certifié est la fin du jeu** (~400 h) : ni prestige qui efface la Lune, ni contenu après (décision du 5 décembre 2026).

### 3.6 Économie

- **Ventes** : poussière brute, compactée, produits raffinés aux prix croissants ; **contrats** du siège ; primes du **Musée d'entreprise**. En ère 0, on vend par **fusée vers la Terre**, payée à la réception (§3.9).
- **Aucun plafond arbitraire** : les expéditions sont limitées par la logistique (lanceurs, énergie), et un **puits à poussière** existe toujours (construction, briques, remblais).
- **Économie globale unique** tenue par le PC du créateur ; les zones envoient des deltas agrégés.

### 3.7 Contraintes lunaires (jamais punitives)

| Contrainte | Effet |
|---|---|
| Pente | Ralentissement au-delà de ~15°, glissade au-delà de ~30° ; robots « grimpeurs » plus tard |
| Nuit lunaire | Pas de solaire : batteries, centrales, câbles |
| Communications | Face visible : liaison Terre (~1,3 s) ; face cachée : relais obligatoires (comme Chang'e 4 et son satellite relais) ; hors couverture, autonomie réduite |
| Poussière abrasive | Usure → maintenance, robots réparateurs (coût, jamais destruction) |
| Températures | Malus d'efficacité léger |

### 3.8 La station Albédo en orbite

Décidé le 5 décembre 2026 : une **station du Groupe Albédo en orbite basse**, visible dans le ciel depuis le sol, avec laquelle les interactions grandissent d'ère en ère. En ère 5, on la **visite à pied** et elle devient le **poste de commandement des directives globales** (§3.4.2). Elle donne un objet à regarder dans le ciel noir, à côté de la Terre fixe (§2.6), et un fil rouge du début à la fin.

- **Ce qu'on voit (calcul)** : à ~100 km d'altitude, un objet fait le tour de la Lune en ~2 h ; la station passe donc dans le ciel environ toutes les deux heures et reste éclairée par le Soleil pendant la nuit lunaire. **Proposition** : passages annoncés sur la visière, station qui grossit au fil de la partie.
- **Interactions par ère (Proposition)** : ère 0, les achats de la Matrice descendent en capsule ; ère 1, un contrat (§3.6) à chaque passage ; ère 2, prime pour une livraison faite pendant le passage ; ère 3, le sauteur monte assez haut pour la voir de près ; ère 4, les catapultes électromagnétiques l'agrandissent module par module, visiblement depuis le sol ; ère 5, la navette s'y amarre.
- **Directives globales (Proposition)** : données à pied dans la salle de commandement, devant le globe ; le détail de l'écran est dans le document de gameplay v0.2.
- **Réseau (Proposition)** : la station est tenue par la Vérité (§4.1), elle n'appartient à aucune zone.

### 3.9 Le hub de l'ère 0 : QG, dépôts, fusées, Matrice

Décidé le 15 décembre 2026, avec un critère : rendre ce monde vide vivant par le passage des joueurs. Le hub est l'endroit où l'on vend et où l'on s'améliore.

- **Vente par fusée** : la poussière déposée remplit un **silo** ; une fusée part vers la Terre **quand elle est pleine**, et l'équipe est **payée quand la Terre reçoit la livraison**, pas au dépôt. **Quatre tailles de fusée** (**Proposition** : Colis 250 g dès le départ, puis Navette-cargo 10 kg, Cargo 25 kg et Gros-porteur 40 kg débloquées dans la Matrice, soit environ 2 min de travail d'un joueur seul chacune ; vol de 90 s).
- **Pas de QG fixes** : quelques bases posées d'avance ne suffisent pas à une Lune 1:1. L'équipe monte son **QG d'atterrissage**, qui grandit avec les capsules de la station (§3.8) ; les joueurs posent ensuite des **dépôts avancés** qui suivent le front. **Proposition** : second QG en ère 1, avant-postes autoréplicants en ère 4 (§3.4.2), station Albédo comme QG global en ère 5.
- **Casiers** : chaque joueur a un casier dans son QG d'attache ; 16 casiers par QG, plus 16 par vestiaire, pour tenir les très grandes parties.
- **Carte** : sur M ou « , », avec les zones propres ; elle affiche le **% de la Lune avec tous ses zéros** (un parking de 1 000 m² ≈ 0,000 000 003 %).
- **Matrice de l'ère 0** : **beaucoup d'améliorations** (outils, bottes, saut, visière, combinaison), achetées au mur du QG. Elles ne sont **pas toutes achetables en ère 0** : l'équipe choisit selon ses besoins, le reste sert en ère 1. Elles sont **partagées par toute l'équipe, sauf les couleurs de combinaison**. Les améliorations de réserve coûtent **moitié prix** : elles font gagner de la place, pas du débit. Bottes et saut : voir l'écart assumé du §3.4.4.

---

## 4. Multijoueur P2P multi-hôtes (~100 joueurs et plus)

### 4.1 Architecture retenue

- **Hôte créateur = « Vérité »** : sauvegarde, économie globale, Matrice, carte globale de propreté, autorité de découpage.
- **Hôtes de zone** : chacun simule un ensemble de cellules de la cube-sphère ; les joueurs se connectent à l'hôte de leur zone, plus, en lecture, aux hôtes voisins dans leur rayon d'intérêt. Les hôtes envoient à la Vérité des deltas (Δpropreté, Δressources, événements) toutes les 1–5 s ; en cas de conflit, la Vérité gagne.
- **Origine fixe commune à toutes les zones** (§2.4) : un joueur qui change d'hôte garde les mêmes coordonnées, rien à traduire à la frontière. Le « haut » (normale à la sphère) et la gravité sont recalculés sur chaque machine à partir de la position. Échanges entre zones et vers la Vérité en coordonnées sphériques double précision. Repli sur une origine par zone seulement si le test R8 échoue.
- **Déplacement décidé par le client** : chaque joueur fait autorité sur son propre déplacement ; l'hôte de zone accepte sa position et ne vérifie que la vraisemblance (vitesse, sauts de position). Raison : Cesium charge un terrain différent sur chaque machine, et un hôte n'a pas le sol sous ses joueurs éloignés. L'hôte de zone garde l'autorité sur la propreté, les machines et les objets. On part du principe que les joueurs invités ne trichent pas ; **l'anti-triche est reporté** à plus tard si besoin.

| Niveau | Qui | Droits | Exemple |
|---|---|---|---|
| Créateur (Vérité) | Celui qui crée la partie | Tout ; peut héberger une zone | Adrien |
| Hôtes de confiance | Choisis nommément par le créateur | Simulent une zone, migrent | Deux streamers (ex. Laink et Terracid) + deux amis fiables |
| Joueurs | Invités | Jouer, construire selon permissions | Amis des streamers |
| Viewers | Spectateurs Twitch | Commandes de haut niveau sur ouvriers agrégés (§5) | Le chat |

### 4.2 Capacité d'hébergement : bench + mesure continue

- **Bench au lancement (~30 s, écran-titre)** : CPU (simulation de référence : zone de 25 joueurs + 300 machines), mémoire, réseau (débits, gigue, perte).
- **Mesure continue** : bande passante montante réelle, perte, temps de trame serveur, déconnexions par heure → **score d'hôte** (0–100) publié à la Vérité.
- **Ordre de grandeur (estimation à mesurer en prototype)** : ~40 octets × 20 Hz ≈ 6,4 kbit/s par joueur observé ; zone de 25 joueurs se voyant tous : ≈ **3,8 Mbit/s montants**, réductibles de 50–70 % par quantification et intérêt spatial. Une fibre grand public suffit ; une ADSL (~1 Mbit/s montant) n'héberge qu'en secours.
- Un score sous le seuil pendant 60 s entraîne réduction de zone ou migration.

### 4.3 Frontières, points chauds, migration

- **Frontières à chevauchement et hystérésis** : bande de recouvrement (ex. 500 m) ; un joueur ne change d'hôte qu'après avoir franchi le bord opposé de la bande. Les entités de la bande sont répliquées par les deux hôtes, mais l'autorité appartient à un seul (bail d'autorité numéroté).
- **Points chauds** : si une zone dépasse son budget, la Vérité déplace progressivement des cellules du bord vers le voisin le moins chargé, jamais au travers d'un joueur en interaction. Dernier recours inspiré de la **dilatation du temps** d'EVE Online, qui ralentit un système surchargé plutôt que de perdre des commandes, avec un plancher fixé par CCP (« no slower than 10% of normal time », CCP Veritas, 2011) : ralentir la simulation agrégée des machines d'une zone, jamais le mouvement des joueurs.
- **Hôte qui part** : départ propre → transfert d'état (quelques Mo) vers l'hôte de secours ; crash → la Vérité réattribue la zone au voisin de meilleur score depuis le dernier delta (perte ≤ 1–5 s), reconnexion automatique visée < 10 s ; à défaut, le créateur absorbe la zone en mode dégradé.
- **Créateur qui part** : pause « sauvegarde » de toutes les zones ; option avancée : délégation temporaire de la Vérité.

### 4.4 Ce qu'offre UE5, et ce qu'il faudra construire

| Brique | État (fin 2026) | Usage |
|---|---|---|
| Réplication classique | Mûre, par défaut | Intra-zone |
| **Iris** | Opt-in, encore **Experimental** dans la doc 5.7 (utilisé par Fortnite)\[55\]\[56\] | À évaluer ; pas sur le chemin critique |
| Replication Graph | Disponible | Intérêt spatial intra-zone |
| Mass Entity | Réplication Mass via Iris « pas prête pour la production » selon Epic (forum, 2026)\[57\] | Répliquer l'état agrégé, pas les robots |
| Listen server | Natif : un hôte autoritaire par session | Chaque hôte de zone = un listen server |
| **Steam Sockets / Steam Datagram Relay** | Les listen servers P2P passent toujours par le réseau de relais Steam (IP masquées, anti-DDoS)\[58\]\[59\] | Transport recommandé sur Steam |
| **EOS P2P** | Traversée de NAT, relais automatique en cas d'échec\[60\] | Alternative |
| Multi-hôtes / server meshing | **Inexistant nativement** | **À construire** : service de Vérité, protocole inter-hôtes, transfert de joueurs entre listen servers sans chargement, baux d'autorité, migration |

**Précédents** :
- **Star Citizen** : meshing *statique* en production depuis l'alpha 4.0 ; selon la lettre de fin d'année 2025 du président de CIG, il a permis de réduire les déconnexions « by over 57% » et d'atteindre « stable concurrent play up to 700 players » ; le *dynamique* restait en 2026 « quasi-dynamique » et instable (un test interne a réclamé 200 serveurs). Leçon : **commencer statique**.
- **EVE Online** : dégrader par la lenteur plutôt que par la perte.\[61\]
- **SpatialOS (Improbable)** : simulation distribuée générique très ambitieuse dont l'offre jeux n'a pas trouvé son modèle ; leçon : faire un découpage *spécifique* (cellules sur une sphère, peu d'interactions entre zones).
- **PlanetSide 2** : batailles massives sur continents ; l'intérêt spatial compte plus que le nombre brut de joueurs.

**Plus facile que ces précédents** : coopératif, peu d'interactions physiques entre zones, état majoritairement scalaire par cellule, hôtes de confiance. **Toujours dur** : transfert de joueurs et de véhicules entre listen servers, cohérence économique, connexions domestiques. **Risques clés** : transfert visible (parade : pré-connexion à l'hôte voisin), duplication d'objets (baux numérotés, transactions idempotentes journalisées à la Vérité), triche d'hôte (contrôles de vraisemblance des débits).

---

## 5. Mode « Twitch Plays » : les viewers ouvriers

### 5.1 Principe

Les viewers deviennent des **« Intérimaires »** : ouvriers légers **simulés en agrégé** par l'hôte de la zone du streamer, pilotés par des **commandes de haut niveau** à faible fréquence : `!rejoindre`, `!nettoyer [secteur]`, `!livrer`, `!suivre [joueur]`, `!réparer`, `!vote [option]`. Les ordres de groupe passent par **votes** (inspirés du mode « Démocratie » de Twitch Plays Pokémon). Quelques centaines d'Intérimaires visibles près de la caméra (instancing), au-delà une « nuée ». 1 000 viewers ≈ une petite flotte de l'ère 2, production **plafonnée** (option du créateur).

### 5.2 API Twitch actuelles (novembre 2026)

| Brique | État | Usage |
|---|---|---|
| **EventSub (WebSocket)** | Remplace PubSub ; `wss://eventsub.wss.twitch.tv/ws` ; 300 abonnements actifs max par connexion, `max_total_cost` de 10, 3 connexions avec abonnements par jeton utilisateur ; **pas de rejeu des événements perdus**\[62\]\[63\]\[64\] | Chat, récompenses, Bits côté PC du streamer |
| **Points de chaîne** | Rachat automatique « V2 » sorti de bêta en 2026 ; depuis le 13 mai 2026 (« Monetization for All »), Points de chaîne, Bits et abonnements ouverts à tous les streamers éligibles\[65\]\[66\]\[67\] | « Embaucher un Intérimaire » |
| **Bits / Power-ups personnalisés** | API et EventSub « custom Power-up » en disponibilité générale depuis le 19 mai 2026\[66\]\[68\] | Effets cosmétiques et boosts plafonnés |
| **Extensions** | Règles strictes : pas d'items échangeables contre de l'argent, Bits non présentés comme « don » ou « achat », pas de paris ni de loot boxes payantes, effets prédéfinis (pas de champ libre)\[69\] | Carte cliquable, votes |

**Choix** : V1 = **bot de chat + EventSub WebSocket** sur le PC du streamer (aucune validation Twitch requise) ; V2 = **extension** (carte cliquable) une fois le mode validé.

### 5.3 Précédents

- **Twitch Plays Pokémon** (12 février 2014) : un bot exécutait les commandes du chat ; Pokémon Rouge terminé en ~16 jours ; selon Twitch, 1 165 140 participants ont saisi des commandes, avec un pic de 121 000 viewers simultanés et plus de 122 millions de commandes (TechCrunch, 2 mars 2014). Leçon : l'anarchie bloque les puzzles → le système **Anarchie/Démocratie** (majorité qualifiée) a débloqué la partie.\[70\]\[71\]
- **Crowd Control (Warp World)** : effets déclenchés par les viewers dans plus de 200 jeux intégrés, pièces à 100 pour 1 $, partage 80/20 en faveur du streamer ; plugins Unity et **Unreal** gratuits.\[72\]\[73\]\[74\]\[75\] Une étude de cas de l'éditeur (chiffres marketing) affirme que ses utilisateurs ont streamé un jeu récent plus longtemps en moyenne (3,0 h) que les créateurs organiques (1,7 h).\[73\] Option : intégrer Crowd Control en plus du mode natif.

### 5.4 Anti-abus

- 1 Intérimaire par compte, cooldown par commande (~10 s), plafond de production par zone, file d'attente.
- Âge minimal du compte, option « suiveur depuis X minutes », événements « suspicious user » d'EventSub.\[64\]
- Streamer : « licencier » (kick), « grève générale » (gel), Démocratie forcée.
- Aucun viewer ne peut détruire une construction ni effacer du progrès.
- Conformité Twitch : effets prédéfinis, aucune valeur monétaire, aucun hasard payant.\[69\]

---

## 6. Direction artistique et son

- **Réalisme sobre, fidèle aux photos Apollo** (décision du 5 décembre 2026) : gris réels (la Lune n'est pas blanche), contrastes violents, ciel noir, étoiles visibles seulement dans l'ombre profonde et la nuit. Les photos de surface Apollo servent de référence pour juger le rendu.
- **Lisibilité propre/sale** = premier signal du jeu : sol nettoyé blanc-gris et lisse, sillons d'outils, « marée » propre sur la carte orbitale.
- **Écarts au réel adoptés** : (1) **ombres légèrement débouchées** (en vrai presque noires, on y perdrait outils et coéquipiers ; contraste conservé) ; (2) **propre/sale renforcé** (sol nettoyé **blanc-gris, lisse, sans les petits cailloux de décor**, bien plus net que la physique ne le donnerait, via le masque de propreté ; décision du 15 décembre 2026, remplace « nettement plus sombre »).
- **Autres écarts au réel = curseurs fixés par le créateur de la partie**, identiques pour tous les joueurs, 0 = réel. Liste (**Proposition**) : couleurs du sol accentuées (mers et hautes terres), poussière soulevée plus visible, plus de cratères frais et de blocs autour des points d'intérêt (touche les collisions, donc forcément commun à tous), Terre plus grande et étoiles plus visibles.
- **Immersion sans contrainte** : interface diégétique légère (visière, montre), aucune gestion d'oxygène punitive.
- **Sites historiques** : musées en plein air, lumière soignée, aucun gag dans un rayon de 50 m.
- **Machines** : industrielles crédibles, logos Albédo, usure due à la poussière.
- **Silence lunaire** : aucun son aérien. On entend les **contacts** (pas, outils, vibrations d'une machine sur laquelle on se tient, filtrés en basses fréquences), l'**intérieur du casque** (respiration, ventilation, bips) et la **radio** (chat vocal spatialisé par portée radio avec grain, P.É.N.É.L.O.P.E., bips hommage aux communications Apollo).
- **Musique** ambient calme qui « s'industrialise » avec les ères ; option « sons arcade » pour l'accessibilité.

---

## 7. Technique UE5

### 7.1 Version

**Cible : UE 5.8** (17 juin 2026, dernière version majeure prévue d'UE5). Apports utiles : Lumen allégé pour 60 fps, MegaLights en production, précaching PSO amélioré, Mesh Terrain expérimental, et un **plugin MCP expérimental** qui permet de connecter des modèles comme Claude directement aux projets UE\[28\]\[76\] — exploitable par l'équipe d'agents. Condition au jalon J0 : vérifier la compatibilité 5.8 de Cesium for Unreal et de Voxel Plugin 2 ; sinon rester en 5.7 jusqu'à l'early access. Pas de migration UE6 avant l'early access.

### 7.2 Architecture (modules C++)

| Module | Rôle |
|---|---|
| `PanCore` | Coordonnées sphériques double précision, cube-sphère, sérialisation |
| `PanTerrain` | Cesium (ou Voxel), repère commun (§2.4), procédural, masque de propreté |
| `PanSim` | Simulation agrégée, flux logistiques, énergie, nuit (testable hors moteur) |
| `PanGameplay` | Outils, véhicules, machines, construction, blueprints |
| `PanEconomy` | Matrice, monnaies, contrats (testable hors moteur) |
| `PanNet` | Vérité, hôtes de zone, baux d'autorité, migration, bench |
| `PanTwitch` | EventSub, commandes, Intérimaires |
| `PanUI` / `PanNarrative` | Interface, P.É.N.É.L.O.P.E., Dossiers Patrimoine |

`PanSim` et `PanEconomy` en C++ pur permettent des tests unitaires rapides et un simulateur de progression accéléré ×10 000 : c'est ce qui rend la validation automatisable par des agents.

### 7.3 Pipeline et outils

- **Terrain** : script Python/GDAL : PDS → reprojection → tuiles cube-sphère → 3D Tiles (ou heightmaps pour Voxel) → hébergement statique ou embarqué.
- **Crédits Cesium ion** : tant que le terrain vient de Cesium ion, ses conditions imposent d'afficher le logo et les crédits. Décision : les rendre **discrets**, dans un **menu Crédits** si les conditions le permettent, sinon sous la forme la plus discrète autorisée à l'écran. Les tuiles auto-hébergées (§2.4, option A) lèvent l'obligation.
- **Sites historiques** : modèles 3D publiés par la NASA (licence et crédit au cas par cas), positions issues des cartes de traverse.
- **Assets de l'auteur** : audit de licences commerciales et compatibilité Nanite au J0.
- **CI** : build packagé nocturne, tests unitaires, fonctionnels headless et de performance, captures de référence, rapports.

### 7.4 Performance et configuration

| | Minimale (1080p, 30–45 fps) | Recommandée (1440p, 60 fps) |
|---|---|---|
| CPU | 6 cœurs (2019+) | 8 cœurs |
| RAM | 16 Go | 32 Go (hôte de zone) |
| GPU | Classe GTX 1660 Super / RX 5600 XT (à confirmer) | Classe RTX 3060 Ti / RX 6700 XT |
| Stockage | SSD, ~40 Go | SSD NVMe |
| Réseau (hôte) | 10 Mbit/s montants stables | 50 Mbit/s+ |

À titre de comparaison, Moon Sweepers demande au minimum 8 Go de RAM et une GTX 1650 / RX 570\[77\] ; Pansélinos sera plus exigeant et doit l'afficher. **Budget de trame (16,6 ms)** : rendu ≤ 10 ms, simulation de bulle ≤ 3 ms, simulation agrégée et réseau ≤ 2 ms (thread séparé). **Gate de non-régression** : 60 fps à 18 %, 50 % et 100 % de propreté simulée avec 10 000 machines assignées.

### 7.5 Risques pour un débutant UE5

| Risque | Parade |
|---|---|
| Réseau UE (réplication, RPC, propriété) | Prototype N1 avant tout contenu ; tests multi-clients automatisés |
| Précision des grands mondes | Origine commune mesurée au POC (§2.4) ; test R8 sur l'animé, repli sur le rebasing par zone s'il échoue |
| Plugins tiers dépendants des versions | Couche `PanTerrain`, plan B documenté |
| Logique complexe en Blueprints | Systèmes en C++, Blueprints pour le contenu |
| Compilation de shaders, packaging World Partition | Cache partagé, PSO precaching, build packagé dès J0 |

---

## 8. Production pour une équipe d'agents 

### 8.1 Rôles

**Chef** (découpe, arbitrage selon les piliers, registre des risques) ; **Terrain** ; **Simulation/Économie** ; **Réseau** ; **Gameplay** ; **Tech-Art/Son** ; **QA/Perf** (CI, profils, alertes) ; **Narration/UI**. Chaque rôle livre des artefacts vérifiables (tests, captures, rapports). Adrien valide chaque gate et joue chaque build de jalon.

### 8.2 Jalons et gates

| Jalon | Contenu | Gate (tout doit être vrai) |
|---|---|---|
| **J0 — Fondations** (2–3 sem.) | Projet UE 5.8/5.7, modules, CI, plugin MCP, audit des assets et licences | Build Windows packagé par la CI en < 60 min ; 1 test unitaire et 1 test headless passent ; version moteur figée, compatibilité Cesium documentée |
| **T1 — Risque Terrain 1:1** (4–6 sem.) | Lune entière (LOLA 118 m + SLDEM 59 m) auto-hébergée, gravité radiale, rebasing, marche et rover sur 10 km | Vol orbite → sol sans saut ni chargement visible ; erreur < 1 mm à 1 m de la caméra en 1 000 points aléatoires ; ≥ 60 fps en 1440p (classe RTX 3060 Ti) ; collisions correctes sur 10 km ; étage d'Apollo 11 à ± 10 m des coordonnées publiées |
| **P2 — Risque Progression** (3–4 sem., parallèle) | Simulateur hors moteur avec bots joueurs | 100 % en 300–600 h simulées pour 3 profils ; aucun intervalle sans déblocage au-delà des seuils §3.5 ; aucune phase où attendre domine ; 10 000 machines en < 2 ms par pas |
| **N1 — Risque Réseau** (6–8 sem.) | Vérité + 2 puis 4 hôtes (Steam Sockets), 32 bots, hystérésis, migration | 1 000 franchissements automatisés à pied et en véhicule : écart < 20 cm, coupure < 100 ms ; 0 duplication ; crash d'hôte → zone reprise en < 10 s avec ≤ 5 s perdues ; le bench classe correctement 3 profils de connexion |
| **VS — Vertical slice** (8–10 sem.) | Mare Tranquillitatis 50 × 50 km, ères 0→2, Base Tranquillité, P.É.N.É.L.O.P.E., son, 8 joueurs sur 2 hôtes | 10 testeurs externes en session de 2 h : ≥ 7/10 veulent continuer ; premier véhicule vers 1 h pour une équipe normale de 4, jamais avant 40 min au simulateur (§3.5) ; 0 crash bloquant sur 20 sessions |
| **A — Alpha** (3–4 mois) | Ères 0→4, sites Apollo + Luna 2 + Lunokhod, face visible, nuit, énergie, 32 joueurs sur 4 hôtes, Twitch V1 | Playtest 32 joueurs 3 h sans incident réseau majeur ; ≥ 200 viewers réels ou simulés ; perf stable à 10 000 machines ; simulateur ≤ 450 h pour 100 % |
| **B — Bêta fermée** (2–3 mois) | Ère 5, face cachée, pôles, redécoupage dynamique, 100 joueurs sur 6–8 hôtes, extension Twitch V2 | 100 joueurs + viewers 2 h, déconnexions < 5 % ; sauvegarde 0→100 % (accélérée) sans corruption |
| **EA — Early access Steam** | Contenu jusqu'au 100 %, FR/EN, config minimale validée | Toutes les gates au vert sur build de release ; crash < 1 % des sessions de bêta ; 3 parties de bêta au-delà de 10 % |

### 8.3 Risques majeurs

| Risque | Réduction précoce |
|---|---|
| Multi-hôtes trop complexe | N1 avant tout contenu ; repli : 1 hôte + 32 joueurs + viewers agrégés (déjà au-delà de Moon Sweepers) |
| Terrain 1:1 non performant | T1 avec deux options (Cesium / Voxel), choix sur mesures |
| Progression creuse en milieu de partie | P2 rejoué en CI à chaque changement d'équilibrage |
| Licences de données/assets | Audit J0, domaine public ou licences commerciales vérifiées |
| Fonctionnalités UE expérimentales | Aucune sur le chemin critique de l'EA |
| Moon Sweepers 1.1 (décembre 2026)\[51\] | Se différencier sur ce qu'il ne peut pas faire : Lune réelle, ~100 joueurs, viewers |

---

## 9. Modèle commercial et différenciation

- **Early access à 14,99–19,99 €**, sans microtransactions de gameplay ; au-dessus de Moon Sweepers (8,99 $) pour l'échelle et la durée de vie, sous les jeux d'usine établis. Early access de 12–18 mois, feuille de route publique alignée sur les ères. Annexes acceptables : bande-son, cosmétiques « uniformes Albédo » ; jamais de vente de progression.
- **Moteur marketing** : le mode viewers et les grandes parties multi-streamers ; démo Steam Next Fest de 2 h.
- **Signal de marché** : Moon Sweepers a montré l'appétit pour le concept (600 000 joueurs en une semaine selon le studio), Satisfactory celui de l'automatisation longue durée.\[51\]\[78\]

| | Moon Sweepers (2026) | Pansélinos |
|---|---|---|
| Monde | Lune stylisée, grille hexagonale | Lune réelle 1:1 (LOLA/Kaguya), sites historiques réels |
| Joueurs | 1–16 | 1 → ~100 + viewers |
| Automatisation | 3 robots, J.O.O.N.A.S. comme plafond | 6 ères, couches de contrôle, logistique planétaire |
| Fin de partie | Attente, effondrement des performances | Simulation agrégée, 100 % en ~400 h |
| Ton | Comédie de « job simulator » | Réalisme + satire corporate |
| Moteur | Unity | Unreal Engine 5 |

---

## Caveats

- **Moon Sweepers évolue** : la 1.1 de décembre 2026 vise justement plus d'automatisation et de progression ; ce GDD compare à l'état d'octobre–novembre 2026. Certains chiffres (secteurs, taille de l'équipe) viennent de sites de fans.
- **Les estimations réseau et de débit sont des hypothèses de conception**, à remplacer par les mesures de T1, P2 et N1.
- **La compatibilité Cesium/Voxel avec UE 5.8** n'est pas vérifiée : gate de J0.
- **Les masses d'objets humains sur la Lune divergent selon les sources** ; les positions doivent venir des cartes NASA/LROC.
- **Données Chang'e et modèles 3D NASA** : conditions d'usage à vérifier au cas par cas.
- **Les règles Twitch changent souvent** (Monetization for All, Power-ups personnalisés, fin de PubSub en 2026) : revalider avant la bêta.
- **Incohérences ouvertes de la v0.11 (à trancher)** : (1) le TL;DR et le §3.5 gardent la brosse à dents à ~0,002 m²/s et un écart brosse → fin de ~10¹⁰, alors qu'avec la tête à 3,5 m/s (§3.4.1) elle peut monter à ~0,07 m²/s (écart ~4 × 10⁸) ; (2) la colonne « Temps pour 1 km² » du §3.4.1 repose sur les vitesses de geste, trop lentes pour les outils de l'ère 0 ; (3) l'autolaveuse (3 m²/s) est plus lente qu'un aspirateur dorsal à la marche (3,5 m²/s, ~5,5 avec ses améliorations) ; **Proposition** non tranchée : autolaveuse 1,5 m × 7,5 m/s, rover-balayeur 3 m × 8 m/s ; (4) les jalons du §3.5 après le stade, et le premier m² en 5 min, n'ont pas été remesurés depuis l'ère 0 d'une heure ; (5) les règles du creusé décidées le 6 décembre (couche de 1 cm, 3 cm visibles, outil qui suit le curseur) ne sont pas encore écrites dans le GDD.

## Sources

1. [Steam Community :: Moon Sweepers](https://steamcommunity.com/app/5335510/reviews/?browsefilter=toprated)
2. [Astropedia - Moon LRO LOLA DEM 118m](https://astrogeology.usgs.gov/search/map/moon_lro_lola_dem_118m)
3. [LRO LOLA and Kaguya Terrain Camera DEM Merge 60N60S 512ppd](https://www.usgs.gov/media/images/lro-lola-and-kaguya-terrain-camera-dem-merge-60n60s-512ppd)
4. [Astropedia - Moon LRO LOLA - SELENE Kaguya TC DEM Merge 60N60S 59m](https://astrogeology.usgs.gov/search/map/moon_lro_lola_selene_kaguya_tc_dem_merge_60n60s_59m)
5. [Cesium Moon](https://cesium.com/platform/cesium-ion/content/cesium-moon/)
6. [High performance Lunar landing simulations](https://arxiv.org/pdf/2409.11450)
7. [Unreal FAQ](https://cesium.com/learn/unreal/unreal-faq/)
8. [Cesium ion vs Global Mapper: Maps compared (2026) - Softwr](https://www.softwr.com/compare/cesium-ion-vs-global-mapper)
9. [Apollo Moon Landing Flags Still Standing, Photos Reveal](https://www.space.com/16798-american-flags-moon-apollo-photos.html)
10. [Flags from Apollo moon landing still standing, photos reveal](https://foxnews.com/science/flags-from-apollo-moon-landing-still-standing-photos-reveal.amp)
11. [Lunar orbiter captures sharpest ever views of Apollo moon landing sites](https://www.collectspace.com/news/news-090711a.html)
12. [Question Answered!](https://lroc.im-ldi.com/images/537)
13. [Flags still standing at several Apollo landing sites on the moon](https://phys.org/news/2012-07-flags-apollo-sites-moon.html)
14. [Beyond a shadow of a doubt: US flags still standing at Apollo moon landing sites](https://www.collectspace.com/news/news-072912a-us-flags-standing-apollo-moon-landing-sites.html)
15. [Apollo 11: Eleven things you never knew about NASA's landmark moon mission](https://www.nbcnews.com/mach/amp/ncna1027531)
16. [Cosmic golf balls, 96 bags of poop: What Apollo astronauts left on moon](https://www.detroitnews.com/story/news/nation/2019/07/08/apollo-astronauts-moon-trash/39665887/)
17. [Man-Made Objects Still on the Moon: Apollo Artifacts & More](https://unanswered.io/guide/what-man-made-equipment-left-on-moon)
18. [11 things you never knew about Apollo 11](https://www.euronews.com/2019/07/14/apollo-11-eleven-things-you-never-knew-about-nasa-s-ncna1027531)
19. [List of artificial objects on the Moon](https://en.wikipedia.org/wiki/List_of_artificial_objects_on_the_Moon)
20. [List of artificial objects on extraterrestrial surfaces](https://en.wikipedia.org/wiki/List_of_artificial_objects_on_extraterrestrial_surfaces)
21. [Man made objects on the Moon](https://spaceartefacts.com/human-objects-on-the-moon)
22. [Astronomy:List of artificial objects on the Moon - HandWiki](https://handwiki.org/wiki/Astronomy:List_of_artificial_objects_on_the_Moon)
23. [Hakuto-R Mission 2](https://en.wikipedia.org/wiki/Hakuto-R_Mission_2)
24. [List of lunar probes](https://en.wikipedia.org/wiki/List_of_lunar_probes)
25. [Manmade Moon trash: China's wayward rocket joins poop, a javelin, and more](https://www.inverse.com/science/moon-space-trash/amp)
26. [What Happened To The Flags And Objects That Were Left On The Moon?](https://www.iflscience.com/what-happened-to-the-flags-and-objects-that-were-left-on-the-moon-75289)
27. [Unreal Engine](https://en.wikipedia.org/wiki/Unreal_Engine)
28. [State of Unreal 2026: Top news from the show - Unreal Engine](https://www.unrealengine.com/news/state-of-unreal-2026-top-news-from-the-show)
29. [Unreal Engine 5](https://en.wikipedia.org/wiki/Unreal_Engine_5)
30. [Large World Coordinates in Unreal Engine 5](https://dev.epicgames.com/documentation/en-us/unreal-engine/large-world-coordinates-in-unreal-engine-5)
31. [Large World Coordinates on GPU - Unreal Engine Public Roadmap](https://portal.productboard.com/epicgames/1-unreal-engine-public-roadmap/c/1253-large-world-coordinates-on-gpu)
32. [LWC (Large World Coordinates) do not work for First Person Shooters/Driving games. Wobbly rendering artefacts UE5 only (UE4 works fine) - World Creation - Epic Developer Community Forums](https://forums.unrealengine.com/t/lwc-large-world-coordinates-do-not-work-for-first-person-shooters-driving-games-wobbly-rendering-artefacts-ue5-only-ue4-works-fine/652748)
33. [UE5.7 Packaging Error: "World Partition reached the current limit of large world coordinates" after upgrading from UE5.3 - Platform & Builds - Epic Developer Community Forums](https://forums.unrealengine.com/t/ue5-7-packaging-error-world-partition-reached-the-current-limit-of-large-world-coordinates-after-upgrading-from-ue5-3/2706350)
34. [Unreal Engine 5.8 Released & Fully Detailed](https://www.dsogaming.com/news/unreal-engine-5-8-released-fully-detailed/)
35. [Unreal Engine 5.8 Preview rolls in](https://digitalproduction.com/2026/05/14/unreal-engine-5-8-preview-rolls-in/)
36. [Buendea Supports NASA Advanced Operations Concepts Lab with Cesium Moon Terrain](https://cesium.com/blog/2025/04/08/buendea-supports-nasa-with-cesium-moon-terrain/)
37. [Recreate the moon in UE5 with Cesium’s free moon terrain data](https://www.cgchannel.com/2024/08/create-a-cg-moon-in-ue5-with-the-free-cesium-moon-terrain-data/)
38. [Cesium for Unreal: Cesium Moon and Cesium Mars in Cesium for Unreal](https://cesium.com/learn/unreal/unreal-cesium-moon-terrain/)
39. [Check Out New Teaser For Voxel Plugin 2 For UE5](https://80.lv/articles/voxel-plugin-2-for-ue5-lets-you-use-any-mesh-to-shape-terrain)
40. [A Life-Size Recreation of Mars Made in UE5 With Voxel Plugin 2.0](https://80.lv/articles/a-life-size-recreation-of-mars-made-in-ue5-with-voxel-plugin-2-0)
41. [Voxel Plugin 2 Documentation](https://docs.voxelplugin.com/2.0p6/)
42. [Voxel Plugin 2 Documentation](https://docs.voxelplugin.com/)
43. [Are CesiumJS commercial uses paid? - CesiumJS - Cesium Community](https://community.cesium.com/t/are-cesiumjs-commercial-uses-paid/21212)
44. [Moon Sweepers Windows game - ModDB](https://www.moddb.com/games/moon-sweepers)
45. [What Is Moon Sweepers? A 16-Player Moon Cleaning Game](https://moonsweepers.org/game/)
46. [Moon Sweepers: Clean the Moon Together](https://moonsweepers.com/)
47. [Moon Sweepers Game: Play Online](https://moonsweepers.games/)
48. [\[Today's steam\] Moon Sweepers, a new game about gathering strength to clean the moon - Gamemeca](https://www.gamemeca.com/en/view.php?gid=1782439)
49. [Moon Sweepers hits 600,000 players: Update 1.1 in December](https://moonsweepersdb.com/updates/600000-players-and-update-1-1/)
50. [Moon Sweepers Review: 77% Mostly Positive, Worth It?](https://moonsweepers.com/review/)
51. [Steam :: Moon Sweepers :: 600,000](https://steamcommunity.com/games/5335510/announcements/detail/680765564125185957)
52. [Moon Sweepers Sells 600,000 Copies, December Update Planned](https://goranked.gg/en/news/moon-sweepers-sells-600000-copies-december-update-planned/)
53. [Économisez 15 % sur Moon Sweepers sur Steam](https://store.steampowered.com/app/5335510/Moon_Sweepers/?l=french)
54. [Clean the Moon means Moon Sweepers](https://cleanthemoon.online/)
55. [Iris Replication in Unreal Engine: Should You Opt In? (2026)](https://www.strayspark.studio/blog/iris-replication-unreal-engine-opt-in-2026)
56. [Iris - Prism ◈ Unreal Engine Knowledge Base](https://jdot274.github.io/Prism-KB/networking/iris/)
57. [MassAI Replication State in 5.7 and future roadmap? - Multiplayer & Networking - Epic Developer Community Forums](https://forums.unrealengine.com/t/massai-replication-state-in-5-7-and-future-roadmap/2684012)
58. [GameNetworkingSockets/README\_P2P.md at master · ValveSoftware/GameNetworkingSockets · GitHub](https://github.com/ValveSoftware/GameNetworkingSockets/blob/master/README_P2P.md)
59. [Using Steam Sockets in Unreal Engine](https://dev.epicgames.com/documentation/en-us/unreal-engine/using-steam-sockets-in-unreal-engine)
60. [Question about networking ports and EOS - Multiplayer & Networking - Epic Developer Community Forums](https://forums.unrealengine.com/t/question-about-networking-ports-and-eos/598259)
61. [EVE's anti-lag Time Dilation concept explained - Engadget](https://www.engadget.com/2011-04-22-eves-anti-lag-time-dilation-concept-explained.html)
62. [Handling WebSocket Events](https://dev.twitch.tv/docs/eventsub/handling-websocket-events)
63. [EventSub - API Reference](https://dev.twitch.tv/docs/api/reference/eventsub/)
64. [Legacy PubSub to EventSub Migration Guide](https://dev.twitch.tv/docs/pubsub/)
65. [Twitch's V2 Channel Points API Is Live - Here's What Streamers Actually Need to Know - StreamChat AI](https://streamchatai.com/blog/twitchs-v2-channel-points-api-is-live-heres-what-streamers-actually-need-to-know)
66. [Documentation Changelog](https://dev.twitch.tv/docs/change-log/)
67. [Twitch Gave Every Streamer Channel Points. Now What? - BetterStreams](https://betterstreams.tv/blog/channel-points-without-affiliate)
68. [Twitch Developers update 2026‑05‑19 · Issue #104 · Yoyoyopo5/TwitchySharp · GitHub](https://github.com/Yoyoyopo5/TwitchySharp/issues/104)
69. [Extensions Guidelines & Policies](https://dev.twitch.tv/docs/extensions/guidelines-and-policies/)
70. [Twitch Plays Pokemon: Thousands of users simultaneously play ‘Pokemon Red’ in video game social experiment](https://mastmedia.plu.edu/2014/twitch-plays-pokemon-thousands-of-users-simultaneously-play-pokemon-red-in-video-game-social-experiment/)
71. [Twitch Plays Pok%C3%A9mon](https://en.wikipedia.org/wiki/Twitch_Plays_Pok%C3%A9mon)
72. [Crowd Control](https://developer.crowdcontrol.live/)
73. [Adding Chat Interactions to your Game](https://crowdcontrol.live/developers)
74. [FAQs - Learn More About Crowd Control](https://translate.google.com/translate?u=https%3A%2F%2Fcrowdcontrol.live%2Ffaqs%2F&hl=pt&sl=en&tl=pt&client=srp)
75. [Every Crowd Control Feature \[As of June 2026\]](https://crowdcontrol.live/blog/every-crowd-control-feature-as-of-june-2026)
76. [Unreal Engine 5.8: What's New and What It Means for You](https://ludusengine.com/blog/unreal-engine-5-8-whats-new)
77. [What is the real Moon Sweepers?](https://moonsweepers.app/en/game)
78. [Satisfactory](https://en.wikipedia.org/wiki/Satisfactory)

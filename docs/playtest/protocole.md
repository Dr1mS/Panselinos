# Protocole de playtest de la slice de l'ère 0 (lot E0-11)

*Proposition du 5 décembre 2026, d'après le GDD v0.10 (§3.5 jalons et règles, §8.2 gate VS), le document de gameplay v0.2 et la gate du découpage de la slice. Seuils à caler au premier playtest.*

Une session dure 2 h à 4 joueurs sur un seul hôte, de la brosse à dents jusqu'au déblocage de l'autolaveuse. Chaque machine écrit un journal ; le rapport en tire les mesures de la gate, et un questionnaire recueille le reste.

## Ce que la gate mesure

| Critère | Seuil | Source | Mesuré par |
|---|---|---|---|
| Premier m², à 4 joueurs | 5 min ou moins | GDD §3.5 | journal de l'hôte |
| Parking de 10³ m² | entre 45 et 75 min (cible 1 h) | GDD §3.5, critère de E0-5 | journal de l'hôte |
| Autolaveuse débloquée | entre 1 h et 3 h | GDD §8.2 (gate VS) | journal de l'hôte |
| Plus long intervalle sans déblocage | 45 min au plus | GDD §3.5, règle 1 | journal de l'hôte |
| Temps à se déplacer sans action | moins de 20 % | document de gameplay | journal de chaque joueur |
| Touches distinctes | 8 au plus | document de gameplay | journal de chaque joueur |
| Un testeur nouveau dit quoi faire | en moins de 5 s | document de gameplay | observateur, questionnaire |
| Testeurs qui veulent continuer | au moins 7 sur 10 | GDD §8.2 (gate VS) | questionnaire |
| Crash bloquant | 0 sur 5 sessions (la gate VS du GDD en demande 0 sur 20) | Proposition du découpage | questionnaire, journal sans ligne de fin |
| Images par seconde, 4 joueurs qui nettoient | mesurées, comparées à 60 en 1440p sur une RTX 3060 Ti | GDD §8.2 | journal de chaque joueur |

Un déblocage est un achat de la Matrice, un outil ou une machine débloqués (**Proposition** : le GDD dit « déblocage significatif » sans le définir).

## Avant la session

1. Le fil POC fournit le build de la slice (carte VS_Ere0) ; noter son numéro ou son commit.
2. Vérifier que la télémétrie est active : ne pas passer `-PanNoTelemetry`. Le mode de jeu de la slice (E0-12) ouvre le journal au lancement de la partie.
3. Un observateur par session, qui n'aide pas les joueurs. Il note l'heure de début, les crashs, les moments de confusion.
4. Au moins un testeur nouveau (qui n'a jamais vu le jeu) par session.

## Pendant la session

- Ne rien expliquer au-delà de « vous travaillez pour le Groupe Albédo, nettoyez la Lune ».
- **Question des 5 s.** À trois moments (vers 2 min, 30 min et 1 h 30), l'observateur demande au testeur nouveau : « Qu'est-ce que tu dois faire, là maintenant ? » et chronomètre jusqu'à une réponse juste. Il note le pire des trois temps.
- Un crash qui oblige à relancer la partie est un crash bloquant : le noter avec l'heure.
- Arrêter à l'autolaveuse débloquée, ou à 2 h 30 au plus tard.

## Après la session

1. Le questionnaire (`questionnaire.md`), chacun seul, avant d'en parler entre testeurs.
2. Récupérer le journal de chaque machine : `PanselinosPOC/Saved/Telemetry/session_<date>_<pid>.jsonl`. Le journal ne contient ni nom, ni chemin, ni jeton.
3. Rapport de la session :

   ```
   python -I tools/playtest/rapport_session.py hote.jsonl client1.jsonl client2.jsonl client3.jsonl --json session1.json --md session1.md
   ```

4. Après toutes les sessions, la gate :

   ```
   python -I tools/playtest/gate_vs.py --rapports session1.json session2.json ... --questionnaire reponses.csv --md gate.md
   ```

5. Les temps mesurés retournent au simulateur de progression (E0-5), qui recale `Data/Balance/` sans toucher au code.

Les rapports et réponses vont dans `docs/playtest/sessions/<date>/` (sans les journaux bruts si un testeur ne le souhaite pas).

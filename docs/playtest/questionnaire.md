# Questionnaire de fin de session (lot E0-11)

*Proposition. Chaque testeur répond seul, juste après la session, avant d'en parler. Les réponses vont dans un CSV (modèle : `reponses_modele.csv`), une ligne par testeur et par session ; seul un prénom ou un code de testeur y figure.*

## Questions

1. **Voulez-vous continuer à jouer ?** Oui ou non. *(gate VS du GDD §8.2 : au moins 7 testeurs sur 10)*
2. Si oui, qu'est-ce qui vous donne envie de continuer ? Si non, à quel moment avez-vous décroché ?
3. À quel moment vous êtes-vous senti perdu, sans savoir quoi faire ?
4. Qu'avez-vous débloqué qui vous a fait plaisir ? Y a-t-il eu une attente trop longue avant un déblocage ?
5. Le nettoyage se voyait-il assez ? Le sol nettoyé, le compteur de m² ?
6. Les touches : y en avait-il trop, ou une que vous n'avez pas comprise ?
7. P.É.N.É.L.O.P.E. : drôle, agaçante, utile, ou rien de tout ça ?
8. Un mot pour décrire la session.

## Colonnes du CSV

| Colonne | Contenu |
|---|---|
| `session` | clé de session, la même que dans le journal (en-tête, champ `session`) |
| `testeur` | prénom ou code |
| `nouveau` | `oui` si le testeur n'avait jamais vu le jeu |
| `dit_quoi_faire_s` | pire temps de la question des 5 s, en secondes (testeurs nouveaux seulement) |
| `continuer` | réponse à la question 1, `oui` ou `non` |
| `crash_bloquant` | `oui` si un crash a obligé à relancer pendant sa session |
| `commentaire` | résumé des questions 2 à 8, entre guillemets |

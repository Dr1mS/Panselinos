"""Pansélinos, lot E0-17 : équilibrage du hub de l'ère 0.

    python -I tools/progsim/verifier_hub.py [--racine <dépôt>]

Vérifie, sur les données seules :
1. les coûts du dépôt avancé et du vestiaire de Data/Hq/qg_ere0.json (lus par
   le QG, lot E0-18) sont ceux de Data/Balance/hub_ere0.json ;
2. chaque emplacement de module du QG (et le disque d'un dépôt avancé) se
   nettoie en min_s à max_s secondes par un joueur seul et appliqué, avec
   l'outil de hub_ere0.json, à la part de propreté exigée par le QG ;
3. les fusées de Data/Launch/ere0.json ont chacune un nœud dans la Matrice
   (sauf la première) et ce nœud ne coûte pas de Dossier Patrimoine.
Affiche le tableau des temps. Code de sortie 0 si tout va bien.
"""
import json
import math
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]


def lire(racine, rel):
    with open(racine / rel, encoding="utf-8") as f:
        return json.load(f)


def main(argv):
    racine = ROOT
    if len(argv) == 3 and argv[1] == "--racine":
        racine = pathlib.Path(argv[2])
    bal = lire(racine, "PanselinosPOC/Data/Balance/ere0.json")
    hub = lire(racine, "PanselinosPOC/Data/Balance/hub_ere0.json")
    qg = lire(racine, "PanselinosPOC/Data/Hq/qg_ere0.json")
    fusees = lire(racine, "PanselinosPOC/Data/Launch/ere0.json")
    erreurs = []

    # 1. Coûts repris par le QG.
    if qg["depot_avance"]["cout"] != hub["depot_avance"]["cout"]:
        erreurs.append("Data/Hq/qg_ere0.json : depot_avance.cout %s au lieu de %s (Data/Balance/hub_ere0.json)" % (qg["depot_avance"]["cout"], hub["depot_avance"]["cout"]))
    if qg["casiers"]["cout_vestiaire"] != hub["vestiaire"]["cout"]:
        erreurs.append("Data/Hq/qg_ere0.json : casiers.cout_vestiaire %s au lieu de %s (Data/Balance/hub_ere0.json)" % (qg["casiers"]["cout_vestiaire"], hub["vestiaire"]["cout"]))

    # 2. Temps de nettoyage des emplacements.
    n = hub["nettoyage_emplacements"]
    outils = {t["key"]: t for t in bal["tools"]}
    seuil = qg["construction"]["proprete_min_permil"] / 1000.0
    lignes = []
    cibles = [(e["cle"], e["module"], e["rayon_cm"], seuil) for e in qg["emplacements"] if not e.get("initial")]
    cibles.append(("depot_avance", "depot_avance", qg["depot_avance"]["rayon_cm"], qg["depot_avance"]["proprete_min_permil"] / 1000.0))
    for cle, module, rayon_cm, part in cibles:
        nom_outil = n["outils"].get(module)
        if nom_outil not in outils:
            erreurs.append("emplacement %s : aucun outil connu pour le module %s dans hub_ere0.json" % (cle, module))
            continue
        o = outils[nom_outil]
        debit = o["width_mm"] / 1000.0 * min(o["head_speed_mm_s"], n["allure_mm_s"]) / 1000.0 * n["efficacite_permil"] / 1000.0  # m²/s
        surface = math.pi * (rayon_cm / 100.0) ** 2 * part
        duree = surface / debit
        lignes.append((cle, nom_outil, surface, duree))
        if not (n["min_s"] <= duree <= n["max_s"]):
            erreurs.append("emplacement %s : %.0f s à %s, hors de %d à %d s" % (cle, duree, nom_outil, n["min_s"], n["max_s"]))
    print("%-16s %-18s %10s %8s" % ("emplacement", "outil", "surface", "temps"))
    for cle, o, s, d in lignes:
        print("%-16s %-18s %8.1f m² %6.0f s" % (cle, o, s, d))

    # 3. Fusées et Matrice.
    noeuds = {}
    for nd in bal["matrix"]:
        for e in nd["effects"]:
            if e["kind"] == "unlock_machine":
                noeuds[e["machine"]] = nd
    for i, r in enumerate(fusees["rockets"]):
        if i == 0:
            continue
        nd = noeuds.get(r.get("machine"))
        if nd is None:
            erreurs.append("fusée %s : aucun nœud de la Matrice ne la débloque" % r["key"])
        elif nd["cost"].get("heritage", 0) > 0:
            erreurs.append("fusée %s : coûte un Dossier Patrimoine" % r["key"])

    for e in erreurs:
        print("ECHEC", e)
    print("OK" if not erreurs else "%d ECHEC(S)" % len(erreurs))
    return 0 if not erreurs else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))

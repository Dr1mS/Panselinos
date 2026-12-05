"""Pansélinos - gate de la slice de l'ère 0 sur plusieurs sessions de playtest (lot E0-11).

    python -I tools/playtest/gate_vs.py --rapports r1.json r2.json ... --questionnaire reponses.csv [--md gate.md]

Les rapports sont ceux de rapport_session.py --json (un par session). Le
questionnaire est le CSV de docs/playtest/questionnaire.md, une ligne par
testeur et par session :

    session,testeur,nouveau,dit_quoi_faire_s,continuer,crash_bloquant,commentaire

Seuils : ceux du découpage de la slice (Proposition, à caler) : premier m² en
5 min ou moins, 10³ m² entre 45 et 75 min, autolaveuse entre 1 h et 3 h, aucun
intervalle de plus de 45 min sans déblocage, moins de 20 % du temps à se
déplacer sans action, 8 touches au plus, un testeur nouveau dit quoi faire en
moins de 5 s, au moins 7 testeurs sur 10 veulent continuer, 0 crash bloquant.
Code de sortie : 0 si la gate passe, 1 sinon, 2 si une entrée manque.
"""
import argparse
import csv
import json
import pathlib
import statistics
import sys

OUI = {"oui", "o", "yes", "y", "1", "vrai", "true"}


def lire_questionnaire(path):
    with open(path, encoding="utf-8", newline="") as f:
        rows = [r for r in csv.DictReader(f) if any((v or "").strip() for v in r.values())]
    return rows


def oui(v):
    return (v or "").strip().lower() in OUI


def evaluer(rapports, reponses):
    eq = [r["equipe"] for r in rapports]
    js = [p for r in rapports for p in r["joueurs"]]
    lignes = []

    def ligne(critere, valeur, seuil, ok):
        lignes.append((critere, valeur, seuil, "non mesuré" if ok is None else ("OK" if ok else "ÉCHEC")))

    def toutes(cle, test):
        vals = [e[cle] for e in eq]
        if any(v is None for v in vals) or not vals:
            return vals, False if vals else None
        return vals, all(test(v) for v in vals)

    v, ok = toutes("premier_m2_s", lambda x: x <= 300)
    ligne("Premier m² (chaque session)", v, "5 min ou moins", ok)
    v, ok = toutes("parking_s", lambda x: 2700 <= x <= 4500)
    ligne("Parking de 10³ m²", v, "entre 45 et 75 min", ok)
    v, ok = toutes("autolaveuse_s", lambda x: 3600 <= x <= 10800)
    ligne("Autolaveuse débloquée", v, "entre 1 h et 3 h", ok)
    v, ok = toutes("plus_long_sans_deblocage_s", lambda x: x <= 2700)
    ligne("Plus long intervalle sans déblocage", v, "45 min au plus", ok)

    parts = [p["part_deplacement_sans_action"] for p in js if p["part_deplacement_sans_action"] is not None]
    ligne("Déplacement sans action (pire joueur)", max(parts) if parts else None, "moins de 20 %",
          (max(parts) < 0.20) if parts else None)
    touches = [p["touches_distinctes"] for p in js]
    ligne("Touches distinctes (pire joueur)", max(touches) if touches else None, "8 au plus",
          (max(touches) <= 8) if touches else None)
    ips = [p["ips_moyen"] for p in js if p["ips_moyen"] is not None]
    ligne("Images par seconde (moyenne la plus basse)", min(ips) if ips else None, "60 en 1440p, RTX 3060 Ti (mesure)",
          None if not ips else min(ips) >= 60)

    nouveaux = [float(r["dit_quoi_faire_s"]) for r in reponses if oui(r.get("nouveau")) and (r.get("dit_quoi_faire_s") or "").strip()]
    ligne("Un testeur nouveau dit quoi faire (médiane, s)", statistics.median(nouveaux) if nouveaux else None,
          "moins de 5 s", (statistics.median(nouveaux) < 5) if nouveaux else None)
    cont = [oui(r.get("continuer")) for r in reponses]
    ligne("Testeurs qui veulent continuer", "%d sur %d" % (sum(cont), len(cont)) if cont else None,
          "au moins 7 sur 10", (sum(cont) / len(cont) >= 0.7) if cont else None)
    crashs = sum(1 for r in reponses if oui(r.get("crash_bloquant"))) + sum(1 for e in eq if not e.get("fin_ecrite"))
    ligne("Crash bloquant (questionnaire ou journal sans fin)", crashs, "0", crashs == 0)
    return lignes


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--rapports", nargs="+", required=True)
    ap.add_argument("--questionnaire", required=True)
    ap.add_argument("--md")
    args = ap.parse_args(argv)
    try:
        rapports = [json.loads(pathlib.Path(p).read_text("utf-8")) for p in args.rapports]
        reponses = lire_questionnaire(args.questionnaire)
    except (OSError, ValueError) as e:
        print("ECHEC : %s" % e)
        return 2
    lignes = evaluer(rapports, reponses)
    out = ["# Gate de la slice de l'ère 0 : %d session(s), %d réponse(s)" % (len(rapports), len(reponses)), "",
           "| Critère | Valeur | Seuil | Verdict |", "|---|---|---|---|"]
    out += ["| %s | %s | %s | %s |" % l for l in lignes]
    passe = all(l[3] == "OK" for l in lignes)
    out += ["", "**Gate : %s.**" % ("passe" if passe else "ne passe pas (voir les lignes en ÉCHEC ou non mesurées)")]
    md = "\n".join(out) + "\n"
    sys.stdout.write(md)
    if args.md:
        pathlib.Path(args.md).write_text(md, "utf-8")
    return 0 if passe else 1


if __name__ == "__main__":
    sys.exit(main())

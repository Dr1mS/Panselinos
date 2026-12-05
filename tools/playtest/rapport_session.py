"""Pansélinos - rapport de session de playtest (lot E0-11).

    python -I tools/playtest/rapport_session.py journal1.jsonl [journal2.jsonl ...] [--json sortie.json] [--md sortie.md]

Lit les journaux d'une même partie (un par machine, écrits par la télémétrie
dans <Projet>/Saved/Telemetry/) et calcule les mesures de la gate de la slice
de l'ère 0 (docs/playtest/protocole.md) :

- équipe (journal de l'hôte, sinon le premier journal) : temps au premier m²,
  à 10³ m², à l'autolaveuse ; plus long intervalle sans déblocage ;
- chaque joueur (son propre journal) : part du temps passé à se déplacer sans
  action, touches distinctes, images par seconde.

Un déblocage est un achat de la Matrice, un outil débloqué ou une machine
débloquée ; ceux qui tombent à moins de 5 s les uns des autres comptent pour un
(Proposition E0-11). L'intervalle court du début de la session jusqu'à
l'autolaveuse, ou jusqu'à la fin si elle n'est pas débloquée.

Les temps sont en temps réel depuis le début de la session sur la machine
(« tr ») : c'est le temps que les testeurs ont joué.
"""
import argparse
import json
import pathlib
import sys

# Seuils de la gate (découpage de la slice, GDD §3.5 et §8.2, document de gameplay). Proposition à caler.
SEUILS = {
    "premier_m2_s": (None, 5 * 60),
    "parking_s": (45 * 60, 75 * 60),
    "autolaveuse_s": (60 * 60, 3 * 3600),
    "plus_long_sans_deblocage_s": (None, 45 * 60),
    "part_deplacement_sans_action": (None, 0.20),
    "touches_distinctes": (None, 8),
    "ips_moyen": (60, None),
}
DEBLOCAGES = {"achat", "outil_debloque", "machine_debloquee"}
REGROUPEMENT_MS = 5000
PARKING_CM2 = 1000 * 10000
AUTOLAVEUSE = 1  # MachineId::RideOnScrubber (PanTools.h)


class Journal:
    def __init__(self, path):
        self.path = str(path)
        self.lignes = []
        self.erreurs = 0
        with open(path, encoding="utf-8") as f:
            for raw in f:
                raw = raw.strip()
                if not raw:
                    continue
                try:
                    self.lignes.append(json.loads(raw))
                except json.JSONDecodeError:
                    self.erreurs += 1  # ligne tronquée par un plantage
        self.entete = next((l for l in self.lignes if l.get("ev") == "entete"), {})
        self.fin = next((l for l in reversed(self.lignes) if l.get("ev") == "fin"), None)
        self.duree_ms = max((l.get("tr", 0) for l in self.lignes), default=0)

    @property
    def hote(self):
        return bool(self.entete.get("hote"))

    @property
    def joueur(self):
        return self.entete.get("joueur_local", 0)

    def evenements(self, *noms):
        return [l for l in self.lignes if l.get("ev") in noms]

    def premier(self, pred):
        for l in self.lignes:
            if pred(l):
                return l.get("tr")
        return None

    def activite(self):
        if self.fin:
            return self.fin.get("activite", {})
        last = [l for l in self.lignes if l.get("ev") == "activite"]
        return last[-1].get("activite", {}) if last else {}

    def touches(self):
        if self.fin:
            return sorted(self.fin.get("touches", {}))
        return sorted({l.get("nom") for l in self.evenements("touche")})


def secondes(ms):
    return None if ms is None else round(ms / 1000.0, 1)


def mesures_equipe(j):
    premier = j.premier(lambda l: l.get("ev") == "premier_m2" or
                        (l.get("ev") == "palier_surface" and l.get("v", 0) >= 10000))
    parking = j.premier(lambda l: l.get("ev") in ("palier_surface", "premier_m2") and l.get("v", 0) >= PARKING_CM2)
    autolaveuse = j.premier(lambda l: l.get("ev") == "machine_debloquee" and l.get("r") == AUTOLAVEUSE)

    instants = sorted(l.get("tr", 0) for l in j.evenements(*DEBLOCAGES))
    groupes = []
    for t in instants:
        if not groupes or t - groupes[-1] > REGROUPEMENT_MS:
            groupes.append(t)
    fin = autolaveuse if autolaveuse is not None else j.duree_ms
    bornes = [0] + [t for t in groupes if t <= fin] + [fin]
    ecarts = [(b - a, a, b) for a, b in zip(bornes, bornes[1:])]
    pire = max(ecarts) if ecarts else (0, 0, 0)
    return {
        "journal": j.path,
        "session": j.entete.get("session"),
        "joueurs_au_depart": j.entete.get("joueurs"),
        "duree_s": secondes(j.duree_ms),
        "premier_m2_s": secondes(premier),
        "parking_s": secondes(parking),
        "autolaveuse_s": secondes(autolaveuse),
        "deblocages": len(groupes),
        "plus_long_sans_deblocage_s": secondes(pire[0]),
        "plus_long_sans_deblocage_de_a_s": [secondes(pire[1]), secondes(pire[2])],
        "lignes_illisibles": j.erreurs,
        "fin_ecrite": j.fin is not None,
    }


def mesures_joueur(j):
    a = j.activite()
    joue = a.get("action_ms", 0) + a.get("deplacement_sans_action_ms", 0) + a.get("immobile_sans_action_ms", 0)
    images_ms = a.get("images_ms", 0)
    return {
        "journal": j.path,
        "joueur": j.joueur,
        "hote": j.hote,
        "joue_s": secondes(joue),
        "part_deplacement_sans_action": round(a.get("deplacement_sans_action_ms", 0) / joue, 4) if joue else None,
        "part_action": round(a.get("action_ms", 0) / joue, 4) if joue else None,
        "absent_s": secondes(a.get("absent_ms", 0)),
        "touches_distinctes": len(j.touches()),
        "touches": j.touches(),
        "ips_moyen": round(a.get("images", 0) * 1000.0 / images_ms, 1) if images_ms else None,
        "ips_min": a.get("ips_min") if images_ms else None,
        "part_sous_60_ips": round(a.get("sous_60_ips_ms", 0) / images_ms, 4) if images_ms else None,
        "fin_ecrite": j.fin is not None,
    }


def verdict(cle, valeur):
    if cle not in SEUILS or valeur is None:
        return "non mesuré" if valeur is None else ""
    bas, haut = SEUILS[cle]
    ok = (bas is None or valeur >= bas) and (haut is None or valeur <= haut)
    return "OK" if ok else "hors seuil"


def rapport(chemins):
    journaux = [Journal(p) for p in chemins]
    if not journaux:
        raise ValueError("aucun journal")
    sessions = {j.entete.get("session") for j in journaux}
    hote = next((j for j in journaux if j.hote), journaux[0])
    equipe = mesures_equipe(hote)
    joueurs = [mesures_joueur(j) for j in journaux]
    return {
        "format": 1,
        "sessions": sorted(s for s in sessions if s is not None),
        "plusieurs_sessions": len(sessions) > 1,
        "equipe": equipe,
        "joueurs": joueurs,
        "verdicts": {
            **{k: verdict(k, equipe.get(k)) for k in ("premier_m2_s", "parking_s", "autolaveuse_s", "plus_long_sans_deblocage_s")},
            **{"joueur_%s_%s" % (p["joueur"], k): verdict(k, p.get(k)) for p in joueurs
               for k in ("part_deplacement_sans_action", "touches_distinctes", "ips_moyen")},
        },
    }


def minutes(s):
    if s is None:
        return "non atteint"
    return "%d min %02d s" % (int(s) // 60, int(s) % 60)


def pct(x):
    return "-" if x is None else ("%.1f %%" % (100 * x)).replace(".", ",")


def nombre(x):
    return "-" if x is None else str(x).replace(".", ",")


def markdown(r):
    e = r["equipe"]
    v = r["verdicts"]
    out = ["# Rapport de session : %s" % ", ".join(r["sessions"] or ["?"]), ""]
    if r["plusieurs_sessions"]:
        out += ["**Attention : les journaux viennent de plusieurs sessions.**", ""]
    if not e["fin_ecrite"]:
        out += ["**Le journal de l'hôte n'a pas de ligne de fin : plantage ou arrêt forcé ?**", ""]
    out += ["Durée : %s, %s joueurs au départ, %d déblocages." % (minutes(e["duree_s"]), e["joueurs_au_depart"], e["deblocages"]), "",
            "| Mesure d'équipe | Valeur | Seuil | Verdict |", "|---|---|---|---|",
            "| Premier m² | %s | 5 min ou moins | %s |" % (minutes(e["premier_m2_s"]), v["premier_m2_s"]),
            "| Parking de 10³ m² | %s | entre 45 et 75 min | %s |" % (minutes(e["parking_s"]), v["parking_s"]),
            "| Autolaveuse débloquée | %s | entre 1 h et 3 h | %s |" % (minutes(e["autolaveuse_s"]), v["autolaveuse_s"]),
            "| Plus long intervalle sans déblocage | %s (de %s à %s) | 45 min au plus | %s |" % (
                minutes(e["plus_long_sans_deblocage_s"]), minutes(e["plus_long_sans_deblocage_de_a_s"][0]),
                minutes(e["plus_long_sans_deblocage_de_a_s"][1]), v["plus_long_sans_deblocage_s"]),
            "", "| Joueur | Joué | Déplacement sans action (< 20 %) | Touches (8 au plus) | Ips moyen / min | Sous 60 ips |",
            "|---|---|---|---|---|---|"]
    for p in r["joueurs"]:
        part = pct(p["part_deplacement_sans_action"])
        sous60 = pct(p["part_sous_60_ips"])
        ips = "-" if p["ips_moyen"] is None else "%s / %s" % (nombre(p["ips_moyen"]), p["ips_min"])
        out.append("| %s%s | %s | %s (%s) | %d (%s) | %s | %s |" % (
            p["joueur"], " (hôte)" if p["hote"] else "", minutes(p["joue_s"]), part,
            v["joueur_%s_part_deplacement_sans_action" % p["joueur"]], p["touches_distinctes"],
            ", ".join(p["touches"]), ips, sous60))
    out += ["", "Les réponses au questionnaire (« voulez-vous continuer ? ») se notent à part : docs/playtest/questionnaire.md."]
    return "\n".join(out) + "\n"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("journaux", nargs="+")
    ap.add_argument("--json")
    ap.add_argument("--md")
    args = ap.parse_args(argv)
    r = rapport(args.journaux)
    md = markdown(r)
    sys.stdout.write(md)
    if args.json:
        pathlib.Path(args.json).write_text(json.dumps(r, indent=2, ensure_ascii=False) + "\n", "utf-8")
    if args.md:
        pathlib.Path(args.md).write_text(md, "utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())

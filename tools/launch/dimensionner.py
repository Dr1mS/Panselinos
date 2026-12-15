"""Pansélinos - lot E0-16 : charges des fusées depuis l'équilibrage des outils.

    python -I tools/launch/dimensionner.py [ere0.json] [--verifier fusees.json] [--ecrire fusees.json]

Règle du plan du hub (Proposition) : une fusée se remplit en environ 2 minutes
de travail d'un joueur seul avec l'outil du moment, au débit nominal
(largeur × vitesse de tête × densité de poussière). La charge est arrondie à
la valeur la plus proche (en rapport) de la série 1 - 2 - 2,5 - 4 - 5 × 10^n.
La première fusée (le Colis) ne dépasse pas une réserve de l'outil de départ :
le joueur seul la remplit d'un seul vidage et il est payé au premier retour
au dépôt (réponse par défaut n° 4 du plan).

Outils dans l'ordre du fichier : le premier débloqué au départ donne le Colis,
les suivants la Navette-cargo, le Cargo et le Gros-porteur.

--verifier : code de sortie 1 si les charges de fusees.json diffèrent.
--ecrire : remplace les charges de fusees.json (le reste ne change pas).
"""
import json
import math
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SERIE = (1.0, 2.0, 2.5, 4.0, 5.0)
FUSEES = ("fusee_colis", "fusee_navette_cargo", "fusee_cargo", "fusee_gros_porteur")
TRAVAIL_S = 120


def valeurs_serie(lo, hi):
    out = []
    for e in range(int(math.floor(math.log10(max(lo, 1)))) - 1, int(math.ceil(math.log10(hi))) + 2):
        for m in SERIE:
            v = m * 10 ** e
            if v >= 1 and abs(v - round(v)) < 1e-9:
                out.append(int(round(v)))
    return sorted(set(out))


def arrondi_serie(g):
    vals = valeurs_serie(1, max(g, 1) * 10)
    return min(vals, key=lambda v: (abs(math.log(v / g)), v))


def plus_grand_sous(g):
    vals = [v for v in valeurs_serie(1, max(g, 1) * 10) if v <= g]
    return vals[-1] if vals else 1


def dimensionner(balance):
    densite = balance["dust"]["surface_density_g_per_m2"]
    outils = balance["tools"]
    if len(outils) != len(FUSEES):
        raise SystemExit("4 outils attendus, %d trouvés" % len(outils))
    lignes = []
    for i, (outil, fusee) in enumerate(zip(outils, FUSEES)):
        debit = outil["width_mm"] * outil["head_speed_mm_s"] * densite / 1e6  # g/s
        brut = debit * TRAVAIL_S
        charge = arrondi_serie(brut)
        plafond = None
        if i == 0:
            plafond = plus_grand_sous(outil["reserve_capacity_g"])
            charge = min(charge, plafond)
        lignes.append({
            "fusee": fusee, "outil": outil["key"], "debit_g_s": debit,
            "deux_minutes_g": brut, "reserve_g": outil["reserve_capacity_g"],
            "plafond_g": plafond, "charge_g": charge,
        })
    return lignes


def afficher(lignes):
    print("%-22s %-18s %10s %12s %10s %10s" % ("fusée", "outil", "g/s", "2 min (g)", "réserve", "charge"))
    for l in lignes:
        print("%-22s %-18s %10.2f %12.0f %10d %10d%s" % (
            l["fusee"], l["outil"], l["debit_g_s"], l["deux_minutes_g"], l["reserve_g"], l["charge_g"],
            "  (≤ une réserve)" if l["plafond_g"] is not None and l["charge_g"] == l["plafond_g"] and l["plafond_g"] < arrondi_serie(l["deux_minutes_g"]) else ""))


def main(argv):
    args = argv[1:]
    verifier = ecrire = None
    pos = []
    while args:
        a = args.pop(0)
        if a == "--verifier":
            verifier = pathlib.Path(args.pop(0))
        elif a == "--ecrire":
            ecrire = pathlib.Path(args.pop(0))
        elif a in ("-h", "--help"):
            print(__doc__)
            return 0
        else:
            pos.append(a)
    source = pathlib.Path(pos[0]) if pos else ROOT / "PanselinosPOC/Data/Balance/ere0.json"
    lignes = dimensionner(json.loads(source.read_text(encoding="utf-8")))
    afficher(lignes)
    voulu = {l["fusee"]: l["charge_g"] for l in lignes}

    if verifier:
        data = json.loads(verifier.read_text(encoding="utf-8"))
        actuel = {r["key"]: r["payload_g"] for r in data["rockets"]}
        ecarts = ["%s : %s g au lieu de %d g" % (k, actuel.get(k), v) for k, v in voulu.items() if actuel.get(k) != v]
        if ecarts:
            print("ÉCART avec %s :\n  %s" % (verifier, "\n  ".join(ecarts)))
            return 1
        print("OK : %s suit la règle des 2 minutes" % verifier)
    if ecrire:
        texte = ecrire.read_text(encoding="utf-8")
        for k, v in voulu.items():
            texte, n = re.subn(r'("key": "%s"[^}]*"payload_g": )\d+' % re.escape(k), r"\g<1>%d" % v, texte)
            if n != 1:
                raise SystemExit("fusée %s introuvable dans %s" % (k, ecrire))
        ecrire.write_text(texte, encoding="utf-8")
        print("écrit : %s" % ecrire)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

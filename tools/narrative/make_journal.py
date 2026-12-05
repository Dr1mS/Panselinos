#!/usr/bin/env python3
# Pansélinos - P.É.N.É.L.O.P.E. et objectifs (lot E0-6)
#
# Écrit un journal de session synthétique de 2 h à 4 joueurs, vu du joueur 1
# (l'hôte), pour rejouer le directeur du récit hors moteur :
#
#   python3 -I tools/narrative/make_journal.py tools/narrative/journaux/session_2h_4j.journal
#   python3 -I tools/narrative/make_journal.py --verifier tools/narrative/journaux/session_2h_4j.journal
#
# Le scénario suit les jalons du GDD v0.10 (§3.5, 4 joueurs) : premier m² vers
# 5 min, parking de 10³ m² vers 1 h, autolaveuse achetable vers 2 h. Les heures
# d'achat sont des hypothèses (le vrai rythme viendra du simulateur E0-5 et du
# playtest). Déterministe : même fichier à chaque exécution.
#
# Format (une ligne par enregistrement, « # » = commentaire) :
#   <temps_ms> _site <clé> <lat°> <lon°> <rayon calme m>
#   <temps_ms> _ancre <clé> <lat°> <lon°>
#   <temps_ms> _pos <lat°> <lon°>              position du joueur local
#   <temps_ms> _cm2 <cm² de l'équipe>           compteur d'équipe (vue de E0-1)
#   <temps_ms> <événement> <joueur> <valeur> <ref>
# où <événement> est un nom de kGameEventInfos et <ref> un entier ou « @clé »
# (KeyToId(clé)).

import math
import random
import sys

MOON_R = 1737400.0
# Module lunaire d'Apollo 11 (LROC, Robinson et al.) : 0,67416° N, 23,47314° E.
LM_LAT, LM_LON = 0.67416, 23.47314
DEG_PER_M_LAT = 180.0 / (math.pi * MOON_R)
DEG_PER_M_LON = DEG_PER_M_LAT / math.cos(math.radians(LM_LAT))

TOOL = {"brosse_a_dents": 1, "balayette": 2, "balai_brosse": 3, "aspirateur_dorsal": 4}

# Chantier à 600 m à l'est du module lunaire, dépôt à 450 m (hypothèses de mise en scène).
CHANTIER = (600.0, 0.0)
DEPOT = (450.0, -40.0)


def latlon(east, north):
    return LM_LAT + north * DEG_PER_M_LAT, LM_LON + east * DEG_PER_M_LON


# Débit de l'équipe (m²/s) par phase : brosses, balayettes, balais-brosses, aspirateurs.
PHASES = [(0, 0.0035), (720, 0.12), (1900, 0.5), (4300, 1.5)]
END_S = 7260


def team_m2(t):
    area = 0.0
    for i, (start, rate) in enumerate(PHASES):
        stop = PHASES[i + 1][0] if i + 1 < len(PHASES) else END_S
        if t <= start:
            break
        area += rate * (min(t, stop) - start)
    return area


def time_of_m2(target):
    lo, hi = 0.0, float(END_S)
    for _ in range(60):
        mid = (lo + hi) / 2
        if team_m2(mid) >= target:
            hi = mid
        else:
            lo = mid
    return hi


def build():
    rng = random.Random(20261205)
    records = []

    def rec(t_s, text):
        records.append((int(round(t_s * 1000)), len(records), text))

    def ev(t_s, name, player=0, value=0, ref=0):
        rec(t_s, f"{name} {player} {value} {ref}")

    rec(0, "_site base_tranquillite %.7f %.7f 50" % (LM_LAT, LM_LON))
    rec(0, "_ancre chantier %.7f %.7f" % latlon(*CHANTIER))
    rec(0, "_ancre depot %.7f %.7f" % latlon(*DEPOT))

    # Arrivées.
    ev(0, "session_debut", 0, 0, 20261205)
    for i, t in enumerate([0.2, 4, 9, 15]):
        ev(t, "joueur_arrive", i + 1, i + 1, 0)

    # Compteur d'équipe toutes les 5 s, jalons de surface (E0-1).
    for t in range(0, END_S + 1, 5):
        rec(t, "_cm2 %d" % int(team_m2(t) * 10000))
    ev(time_of_m2(1), "premier_m2", 0, 10000, 0)
    for palier in (10, 100, 1000, 10000):
        t = time_of_m2(palier)
        if t < END_S:
            ev(t, "palier_surface", 0, palier * 10000, palier)

    # Joueur 1 : position, avec un trajet vers la Base Tranquillité pour le scan.
    def walk(t0, start, end, speed):
        dist = math.hypot(end[0] - start[0], end[1] - start[1])
        steps = max(1, int(dist / speed))
        for k in range(steps + 1):
            f = k / steps
            p = (start[0] + (end[0] - start[0]) * f, start[1] + (end[1] - start[1]) * f)
            rec(t0 + k, "_pos %.7f %.7f" % latlon(*p))
        return t0 + steps

    t = 0
    pos = CHANTIER
    trip_out = 2000
    while t < trip_out:
        pos = (CHANTIER[0] + rng.uniform(-120, 120), CHANTIER[1] + rng.uniform(-120, 120))
        rec(t, "_pos %.7f %.7f" % latlon(*pos))
        t += 10
    # Vers le module lunaire, arrêt à 30 m (dans le rayon calme de 50 m).
    near = (30.0, 0.0)
    t = walk(trip_out, pos, near, 1.2)
    t_in = trip_out + (math.hypot(pos[0] - 50.0, pos[1]) / 1.2)
    ev(t_in, "site_proche", 1, 0, "@base_tranquillite")
    ev(t + 15, "passage_refuse", 1, 7, TOOL["balai_brosse"])
    ev(t + 45, "scan", 1, 1, "@eagle_etage_descente")
    t_back = t + 120
    t_end = walk(t_back, near, CHANTIER, 1.2)
    ev(t_back + 20 / 1.2, "site_quitte", 1, 0, "@base_tranquillite")
    t = t_end
    while t <= END_S:
        pos = (CHANTIER[0] + rng.uniform(-150, 150), CHANTIER[1] + rng.uniform(-150, 150))
        rec(t, "_pos %.7f %.7f" % latlon(*pos))
        t += 10

    # Dépôts et ventes de l'équipe.
    ev(430, "depot_vide", 2, 180, 0)
    ev(430.05, "vente", 2, 2, 1)
    ev(560, "reserve_pleine", 1, 500, TOOL["brosse_a_dents"])
    ev(600, "achat_refuse", 1, 2, "@balayette")
    ev(640, "depot_vide", 1, 500, 0)
    ev(640.05, "vente", 1, 5, 1)
    tools_of = {0: "brosse_a_dents", 720: "balayette", 1900: "balai_brosse", 4300: "aspirateur_dorsal"}
    t = 700
    k = 0
    while t < END_S - 60:
        player = 2 + (k % 3)
        ev(t, "depot_vide", player, 2000 + 100 * k, 0)
        ev(t + 0.05, "vente", player, 20 + k, 1)
        t += 150 + (k * 37) % 60
        k += 1
    for t in (1100, 1700, 3300, 4000, 5000, 6000, 6800):
        tool = [v for s, v in sorted(tools_of.items()) if s <= t][-1]
        ev(t, "reserve_pleine", 1, 2000, TOOL[tool])
        ev(t + 60, "depot_vide", 1, 2000, 0)
        ev(t + 60.05, "vente", 1, 25, 1)

    # Achats de la Matrice (clés du fichier d'exemple de E0-0 ; hypothèses).
    def buy(t, player, node, tool=None, machine=None):
        ev(t, "achat", player, 50, "@" + node)
        if tool:
            ev(t + 0.05, "outil_debloque", 0, 0, TOOL[tool])
            ev(t + 3 + player, "outil_equipe", 1, 0, TOOL[tool])
        if machine:
            ev(t + 0.05, "machine_debloquee", 0, 0, machine)

    buy(720, 3, "balayette", tool="balayette")
    buy(1300, 2, "balayette_large")
    buy(1900, 4, "balai_brosse", tool="balai_brosse")
    buy(2700, 3, "sac_renforce")
    buy(4300, 1, "aspirateur_dorsal", tool="aspirateur_dorsal")
    buy(5600, 2, "turbine_aspirateur")
    buy(7100, 1, "autolaveuse", machine=1)

    # Un joueur part puis revient.
    ev(4500, "joueur_part", 4, 3, 0)
    ev(4800, "joueur_arrive", 4, 4, 0)

    records.sort()
    out = ["# Journal synthétique de 2 h à 4 joueurs, vu du joueur 1 (hôte).",
           "# Écrit par tools/narrative/make_journal.py : ne pas modifier à la main."]
    out += [f"{t_ms} {text}" for t_ms, _, text in records]
    return "\n".join(out) + "\n"


if __name__ == "__main__":
    args = sys.argv[1:]
    check = args[:1] == ["--verifier"]
    if check:
        args = args[1:]
    if len(args) != 1:
        sys.exit("usage : make_journal.py [--verifier] <fichier.journal>")
    text = build()
    if check:
        with open(args[0], encoding="utf-8") as f:
            if f.read() != text:
                sys.exit("journal pas à jour : relancer make_journal.py " + args[0])
        print("journal à jour")
    else:
        with open(args[0], "w", encoding="utf-8", newline="\n") as f:
            f.write(text)

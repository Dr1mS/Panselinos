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
# 5 min, parking de 10³ m² vers 1 h, autolaveuse achetable vers 2 h ; depuis le
# lot E0-23, avec le hub (trémie, silo, fusées payées à la livraison, capsules,
# QG). Les heures d'achat sont des hypothèses (le vrai rythme viendra du simulateur E0-5 et du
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

    # Vidages dans la trémie du QG (hub, lot E0-23) : la poussière attend au silo,
    # une fusée part quand elle est pleine, et la vente a lieu à la livraison sur
    # Terre (lot E0-16 : préparation 9 s, remplissage 3 s au moins, compte à
    # rebours 3 s, vol 90 s). Charges et heures d'achat : hypothèses de mise en scène.
    depots = []

    def depot(t, player, grams):
        ev(t, "depot_vide", player, grams, 0)
        depots.append((t, grams))

    depot(430, 2, 180)
    ev(560, "reserve_pleine", 1, 500, TOOL["brosse_a_dents"])
    ev(600, "achat_refuse", 1, 2, "@balayette")
    depot(640, 1, 500)
    tools_of = {0: "brosse_a_dents", 720: "balayette", 1900: "balai_brosse", 4300: "aspirateur_dorsal"}
    t = 700
    k = 0
    while t < END_S - 60:
        player = 2 + (k % 3)
        depot(t, player, 2000 + 100 * k)
        t += 150 + (k * 37) % 60
        k += 1
    for t in (1100, 1700, 3300, 4000, 5000, 6000, 6800):
        tool = [v for s, v in sorted(tools_of.items()) if s <= t][-1]
        ev(t, "reserve_pleine", 1, 2000, TOOL[tool])
        depot(t + 60, 1, 2000)

    # Achats au mur d'équipement (clés du fichier d'exemple de E0-0 ; hypothèses).
    # Un outil ou une machine descend en capsule de la station (E0-18 : 20 s).
    capsules = [0]

    def capsule(t, player, node):
        capsules[0] += 1
        n = capsules[0]
        ev(t + 0.1, "capsule_descend", player, int(round((t + 20.1) * 1000)), n)
        ev(t + 20.1, "capsule_posee", player, 0, n)
        ev(t + 20.1, "livraison", player, 0, "@" + node)

    def buy(t, player, node, tool=None, machine=None):
        ev(t, "achat", player, 50, "@" + node)
        if tool:
            ev(t + 0.05, "outil_debloque", 0, 0, TOOL[tool])
            ev(t + 23 + player, "outil_equipe", 1, 0, TOOL[tool])
        if machine:
            ev(t + 0.05, "machine_debloquee", 0, 0, machine)
        if tool or machine:
            capsule(t, player, node)

    ROCKETS = {0: 250, 2: 10000, 3: 25000, 4: 40000}  # MachineId -> charge (g) ; 0 = Colis
    ROCKET_KEY = {0: "fusee_colis", 2: "fusee_navette_cargo", 3: "fusee_cargo", 4: "fusee_gros_porteur"}
    unlocked = [(0, 0)]  # (heure, MachineId)

    buy(720, 3, "balayette", tool="balayette")
    buy(1000, 2, "fusee_navette_cargo", machine=2)
    unlocked.append((1000.05, 2))
    buy(1300, 2, "balayette_large")
    buy(1900, 4, "balai_brosse", tool="balai_brosse")
    buy(2300, 1, "fusee_cargo", machine=3)
    unlocked.append((2300.05, 3))
    buy(2700, 3, "sac_renforce")
    buy(4300, 1, "aspirateur_dorsal", tool="aspirateur_dorsal")
    buy(4600, 3, "fusee_gros_porteur", machine=4)
    unlocked.append((4600.05, 4))
    buy(5600, 2, "turbine_aspirateur")
    buy(7100, 1, "autolaveuse", machine=1)

    # QG (E0-18) : les coques deviennent des modules, sur un emplacement propre.
    def module(t_capsule, player, slot, stage=None):
        ev(t_capsule + 20.2, "emplacement_a_nettoyer", player, 300, "@" + slot)
        ev(t_capsule + 80, "module_construit", player, stage or 3, "@" + slot)
        if stage:
            ev(t_capsule + 80, "qg_etape", 0, stage, 1)

    module(720, 3, "hall", stage=2)
    module(1900, 4, "salle_du_globe", stage=3)
    module(4300, 1, "atelier")
    module(7100, 1, "garage", stage=4)
    ev(3200, "balise_posee", 2, 1, 1)
    ev(3220.1, "depot_avance_ouvert", 2, 1, 1)

    # Pas de tir : choix de la fusée quand on la dresse (E0-17), vente à la livraison.
    def unlocked_at(t):
        return sorted(ROCKETS[m] for at, m in unlocked if at <= t)

    depots.sort()
    stock, i_dep, engorged = 0, 0, False
    ready = 9.0
    while True:
        while i_dep < len(depots) and depots[i_dep][0] <= ready:
            stock += depots[i_dep][1]
            i_dep += 1
        caps = unlocked_at(ready)
        fitting = [c for c in caps if c <= stock]
        cap = fitting[-1] if fitting else caps[0]
        t_full = ready + 3
        while stock < cap and i_dep < len(depots):
            t_full = max(t_full, depots[i_dep][0])
            stock += depots[i_dep][1]
            i_dep += 1
        if stock < cap or t_full + 96 > END_S:
            break
        stock -= cap
        largest = unlocked_at(t_full)[-1]
        if stock >= 2 * largest and not engorged:
            engorged = True
            biggest = [m for at, m in unlocked if at <= t_full and ROCKETS[m] == largest][0]
            ev(t_full + 0.01, "silo_engorge", 0, stock, "@" + ROCKET_KEY[biggest])
        elif stock < largest:
            engorged = False
        key = "@" + ROCKET_KEY[[m for m, c in ROCKETS.items() if c == cap][0]]
        ev(t_full, "fusee_pleine", 0, cap, key)
        ev(t_full + 3, "fusee_decolle", 0, cap, key)
        ev(t_full + 93, "vente", 0, cap * 100 // 1000, 1)
        ev(t_full + 93.01, "fusee_livree", 0, cap * 100 // 1000, cap)
        ready = t_full + 3 + 9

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

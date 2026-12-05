"""Analyse du banc réseau phase A : compare ce que chaque machine voit de chaque joueur.

  python tools/net/analyse_net.py <scénario> [dossier des mesures]

Pour chaque joueur, la référence est la machine qui le pilote (est_moi = 1). Les positions vues
par l'autre machine sont comparées à la référence interpolée au même instant (horloge commune du
PC), puis au même instant décalé de la latence apparente (meilleur recalage), en séparant repos et
mouvement. Sorties : résumé à l'écran et <scénario>_analyse.csv.
"""
import bisect
import csv
import math
import os
import sys

SC = sys.argv[1]
DIR = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(__file__), "..", "..", "PanselinosPOC", "Saved", "Measurements")


def load(role):
    rows = []
    with open(os.path.join(DIR, "net_%s_%s.csv" % (SC, role)), encoding="utf-8", errors="ignore") as f:
        for r in csv.DictReader(line.replace(chr(0), "") for line in f):
            if r.get("phase") == "evenement" or not r.get("x_m") or not r.get("utc_ms", "").isdigit():
                continue
            rows.append(r)
    return rows


def interp(track, t):
    ts = [p[0] for p in track]
    i = bisect.bisect_left(ts, t)
    if i <= 0 or i >= len(ts):
        return None
    t0, a = track[i - 1]
    t1, b = track[i]
    if t1 - t0 > 1000:
        return None
    k = (t - t0) / (t1 - t0)
    return tuple(a[j] + (b[j] - a[j]) * k for j in range(3))


def stats(values):
    if not values:
        return "aucune donnée"
    v = sorted(values)
    return "n=%d médiane %.2f cm, p95 %.2f cm, max %.2f cm" % (len(v), v[len(v) // 2], v[int(len(v) * 0.95)], v[-1])


data = {"A": load("A"), "B": load("B")}
owners = {}
tracks = {}
for role, rows in data.items():
    for r in rows:
        pid = r["joueur"]
        if r["est_moi"] == "1":
            owners[pid] = role
        tracks.setdefault((role, pid), []).append((int(r["utc_ms"]), (float(r["x_m"]), float(r["y_m"]), float(r["z_m"])),
                                                   float(r["vitesse_ms"]), r["phase"], int(r["mode"]), r["au_dessus_sol_m"]))
out = []
for pid, owner in sorted(owners.items()):
    other = "B" if owner == "A" else "A"
    ref = [(t, p) for t, p, *_ in tracks.get((owner, pid), [])]
    seen = tracks.get((other, pid), [])
    if not ref or not seen:
        print("joueur %s (piloté par %s) : jamais vu par %s" % (pid, owner, other))
        continue
    print("joueur %s, piloté par %s, vu par %s (%d échantillons)" % (pid, owner, other, len(seen)))
    best = None
    for lag in range(0, 1001, 25):
        errs = []
        for t, p, v, ph, mode, agl in seen:
            q = interp(ref, t - lag)
            if q:
                errs.append(math.dist(p, q) * 100.0)
        if errs:
            m = sorted(errs)[len(errs) // 2]
            if best is None or m < best[1]:
                best = (lag, m)
    lag = best[0] if best else 0
    rest, moving = [], []
    falls = 0
    for t, p, v, ph, mode, agl in seen:
        q = interp(ref, t - lag)
        if not q:
            continue
        e = math.dist(p, q) * 100.0
        (moving if v > 0.5 or ph == "marche" else rest).append(e)
        out.append((pid, owner, other, t, lag, v, ph, e))
    for t, p, v, ph, mode, agl in tracks[(owner, pid)]:
        if agl and float(agl) < -0.5:
            falls += 1
    print("  retard apparent %d ms" % lag)
    print("  au repos      : " + stats(rest))
    print("  en mouvement  : " + stats(moving))
    print("  échantillons du pilote sous son propre sol (> 50 cm) : %d" % falls)

for role, rows in data.items():
    bw = [(int(r["octets_recus_s"]), int(r["octets_envoyes_s"])) for r in rows if r["octets_recus_s"]]
    if bw:
        rin = sorted(b[0] for b in bw)
        rout = sorted(b[1] for b in bw)
        print("%s : reçu médiane %.1f Ko/s, max %.1f Ko/s ; envoyé médiane %.1f Ko/s, max %.1f Ko/s" % (
            role, rin[len(rin) // 2] / 1024, rin[-1] / 1024, rout[len(rout) // 2] / 1024, rout[-1] / 1024))

with open(os.path.join(DIR, "%s_analyse.csv" % SC), "w", newline="", encoding="utf-8") as f:
    w = csv.writer(f)
    w.writerow(["joueur", "pilote", "vu_par", "utc_ms", "retard_ms", "vitesse_ms", "phase", "ecart_cm"])
    w.writerows(out)

# R3 : grille de sol vue par chaque machine.
grids = {}
for role in ("A", "B"):
    path = os.path.join(DIR, "net_%s_%s_sol.csv" % (SC, role))
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            for r in csv.DictReader(f):
                grids.setdefault(role, {})[(r["i"], r["j"])] = float(r["sol_h_m"]) if r["sol_h_m"] else None
if "A" in grids and "B" in grids:
    diffs, miss = [], 0
    for k, hb in grids["B"].items():
        ha = grids["A"].get(k)
        if ha is None or hb is None:
            miss += 1
        else:
            diffs.append(abs(ha - hb) * 100.0)
    print("R3 sol sous B : %d points comparés, %d sans sol chez une machine ; écart %s" % (len(diffs), miss, stats(diffs)))

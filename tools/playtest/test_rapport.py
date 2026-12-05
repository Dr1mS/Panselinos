"""Pansélinos - test du rapport de session (lot E0-11).

    python -I tools/playtest/test_rapport.py <session_synthetique.jsonl>

Le journal synthétique est écrit par test_telemetry (C++, le vrai cœur de la
télémétrie) : ce test vérifie donc la chaîne entière, du SessionRecorder au
rapport. Il ajoute un journal de client tronqué, écrit ici.
"""
import json
import pathlib
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import gate_vs  # noqa: E402
import rapport_session as rs  # noqa: E402

FAILS = []


def check(cond, label):
    print("%s %s" % ("ok   " if cond else "ECHEC", label))
    if not cond:
        FAILS.append(label)


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    synth = argv[1]
    with tempfile.TemporaryDirectory() as tmp:
        client = pathlib.Path(tmp) / "client.jsonl"
        lines = [
            {"tr": 0, "ev": "entete", "format": 1, "session": "synthetique-2h", "joueur_local": 3, "hote": False, "joueurs": 4},
            {"tr": 100, "ev": "touche", "nom": "W", "distinctes": 1},
            {"tr": 200, "ev": "touche", "nom": "E", "distinctes": 2},
            {"tr": 60000, "ev": "activite", "activite": {"action_ms": 30000, "deplacement_sans_action_ms": 18000,
                                                         "immobile_sans_action_ms": 12000, "absent_ms": 0}},
        ]
        client.write_text("\n".join(json.dumps(l) for l in lines) + '\n{"tr":61000,"ev":"ach', "utf-8")

        r = rs.rapport([synth, str(client)])
        e = r["equipe"]
        check(e["journal"] == synth, "l'équipe est mesurée sur le journal de l'hôte")
        check(e["premier_m2_s"] == 300, "premier m² à 300 s (%s)" % e["premier_m2_s"])
        check(e["parking_s"] == 3000, "10³ m² à 3 000 s (%s)" % e["parking_s"])
        check(e["autolaveuse_s"] == 7000, "autolaveuse à 7 000 s (%s)" % e["autolaveuse_s"])
        check(e["deblocages"] == 4, "4 déblocages, achats et déblocages simultanés regroupés (%s)" % e["deblocages"])
        check(e["plus_long_sans_deblocage_s"] == 2400, "plus long intervalle 2 400 s (%s)" % e["plus_long_sans_deblocage_s"])
        check(e["plus_long_sans_deblocage_de_a_s"] == [2400, 4800], "de 2 400 à 4 800 s")
        check(e["fin_ecrite"], "le journal de l'hôte a sa ligne de fin")
        check(not r["plusieurs_sessions"], "une seule session")

        hote, cl = r["joueurs"]
        check(hote["joue_s"] == 7200, "hôte : 7 200 s jouées")
        check(abs(hote["part_deplacement_sans_action"] - 960 / 7200) < 1e-4, "hôte : 13,3 %% sans action (%s)" % hote["part_deplacement_sans_action"])
        check(hote["touches_distinctes"] == 7, "hôte : 7 touches distinctes")
        check(hote["ips_moyen"] == 61.4 and hote["ips_min"] == 50, "hôte : 61,4 ips de moyenne, 50 au minimum")
        check(abs(hote["part_sous_60_ips"] - 0.05) < 1e-4, "hôte : 5 %% du temps sous 60 ips")
        check(cl["joueur"] == 3 and not cl["fin_ecrite"], "client : journal tronqué reconnu")
        check(cl["part_deplacement_sans_action"] == 0.3, "client : 30 %% sans action, d'après la dernière ligne d'activité")
        check(cl["touches"] == ["E", "W"], "client : touches lues dans les lignes « touche »")
        check(cl["ips_moyen"] is None, "client : pas d'images mesurées")

        v = r["verdicts"]
        check(v["premier_m2_s"] == "OK" and v["parking_s"] == "OK" and v["autolaveuse_s"] == "OK", "verdicts des jalons")
        check(v["plus_long_sans_deblocage_s"] == "OK", "verdict de l'intervalle")
        check(v["joueur_3_part_deplacement_sans_action"] == "hors seuil", "client hors seuil de 20 %")
        check(v["joueur_3_ips_moyen"] == "non mesuré", "ips non mesurés")

        md = rs.markdown(r)
        check("| Premier m² | 5 min 00 s | 5 min ou moins | OK |" in md, "rapport Markdown")

        autre = pathlib.Path(tmp) / "autre.jsonl"
        autre.write_text(json.dumps({"tr": 0, "ev": "entete", "session": "autre", "hote": False}) + "\n", "utf-8")
        check(rs.rapport([synth, str(autre)])["plusieurs_sessions"], "journaux de deux sessions signalés")

        rs.main([synth, str(client), "--json", str(pathlib.Path(tmp) / "r.json"), "--md", str(pathlib.Path(tmp) / "r.md")])
        check(json.loads((pathlib.Path(tmp) / "r.json").read_text("utf-8"))["equipe"]["deblocages"] == 4, "sortie JSON")

        # Gate sur deux sessions : la synthétique (hôte seul) et un questionnaire de 10 testeurs.
        q = pathlib.Path(tmp) / "q.csv"
        rows = ["session,testeur,nouveau,dit_quoi_faire_s,continuer,crash_bloquant,commentaire"]
        rows += ["synthetique-2h,T%d,%s,%s,%s,non," % (i, "oui" if i < 4 else "non", 3 + i % 3 if i < 4 else "",
                                                       "oui" if i < 7 else "non") for i in range(10)]
        q.write_text("\n".join(rows) + "\n", "utf-8")
        seul = rs.rapport([synth])
        lignes = gate_vs.evaluer([seul, seul], gate_vs.lire_questionnaire(q))
        verdicts = {l[0]: l[3] for l in lignes}
        check(all(v == "OK" for v in verdicts.values()), "gate : tout passe (%s)" % [k for k, v in verdicts.items() if v != "OK"])
        rows[1] = rows[1].replace(",oui,non,", ",non,oui,")
        q.write_text("\n".join(rows) + "\n", "utf-8")
        verdicts = {l[0]: l[3] for l in gate_vs.evaluer([seul], gate_vs.lire_questionnaire(q))}
        check(verdicts["Testeurs qui veulent continuer"] == "ÉCHEC", "gate : 6 sur 10 ne suffit pas")
        check(verdicts["Crash bloquant (questionnaire ou journal sans fin)"] == "ÉCHEC", "gate : un crash bloquant")
        check(gate_vs.main(["--rapports", str(pathlib.Path(tmp) / "r.json"), "--questionnaire", str(q)]) == 1, "gate : code de sortie 1")

    print("OK" if not FAILS else "%d ECHEC(S)" % len(FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

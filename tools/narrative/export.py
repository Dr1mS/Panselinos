#!/usr/bin/env python3
# Pansélinos - P.É.N.É.L.O.P.E. et objectifs (lot E0-6)
#
# Écrit, à partir de PanselinosPOC/Data/Narrative/ere0.json (la source) :
#  - PanselinosPOC/Data/Narrative/textes_fr.csv : table de chaînes Unreal
#    (Key,SourceString ; titres d'objectifs et sous-titres), prête pour l'anglais ;
#  - tools/narrative/relecture_lignes.md : fiche de relecture des lignes pour Adrien.
#
#   python3 -I tools/narrative/export.py             (écrit)
#   python3 -I tools/narrative/export.py --verifier  (échoue si un fichier n'est pas à jour)
#
# La voix (lot E0-9) lit directement ere0.json : champs "cle", "texte", "texte_dit", "ton".

import csv
import io
import json
import os
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
SOURCE = os.path.join(ROOT, "PanselinosPOC", "Data", "Narrative", "ere0.json")
CSV_OUT = os.path.join(ROOT, "PanselinosPOC", "Data", "Narrative", "textes_fr.csv")
MD_OUT = os.path.join(ROOT, "tools", "narrative", "relecture_lignes.md")


def describe_trigger(t):
    if "evenement" in t:
        parts = [t["evenement"]]
        if "ref" in t:
            parts.append(f"ref {t['ref']}")
        if "valeur" in t:
            parts.append(f"valeur {t['valeur']}")
        if "valeur_min" in t:
            parts.append(f"valeur ≥ {t['valeur_min']}")
        if t.get("qui", "equipe") != "equipe":
            parts.append(f"({t['qui']})")
        return " ".join(parts)
    if "relance" in t:
        return "relance de " + ", ".join(t["relance"])
    if "approche_site" in t:
        return f"à {t['rayon_m']} m de {t['approche_site']}"
    if "silence" in t:
        return "radio muette depuis 5 min"
    return "?"


def build(data):
    rows = [("Key", "SourceString")]
    for o in data["objectifs"]:
        rows.append((o["cle"], o["titre"]))
    for line in data["lignes"]:
        rows.append((line["cle"], line["texte"]))
    buf = io.StringIO()
    writer = csv.writer(buf, quoting=csv.QUOTE_ALL, lineterminator="\n")
    writer.writerows(rows)
    csv_text = "﻿" + buf.getvalue()  # BOM UTF-8 : Unreal lit le fichier sans ambiguïté

    md = ["# Relecture des lignes de P.É.N.É.L.O.P.E. (ère 0)", "",
          "*Fiche écrite par `tools/narrative/export.py` à partir de `PanselinosPOC/Data/Narrative/ere0.json` : "
          "ne pas modifier à la main. Pour changer une ligne, modifier ere0.json puis relancer le script.*", "",
          "Règles du GDD (§1.4, §6) : RH passive-agressive, jamais méchante ; aucune marque réelle ; "
          "l'humour vise l'entreprise fictive, jamais les astronautes ni les agences ; aucun gag à moins de 50 m d'un site historique. "
          "« GDD » = ligne reprise telle quelle du GDD ; « Proposition » = nouvelle ligne, à valider.", "",
          "## Chaîne d'objectifs (contrats du siège)", "",
          "| # | Clé | Titre sur la visière | Fin | Marqueur |", "|---|---|---|---|---|"]
    for i, o in enumerate(data["objectifs"], 1):
        c = o["condition"]
        if c["type"] == "surface_equipe":
            fin = f"{c['m2']} m² nettoyé{'s' if c['m2'] > 1 else ''} par l'équipe"
        else:
            fin = c["evenement"] + (f" {c['ref']}" if "ref" in c else "") + (f" × {c['nombre']}" if c.get("nombre", 1) != 1 else "")
        m = o["marqueur"]
        marker = m.get("ancre") or ("écran " + m.get("ecran", "?"))
        md.append(f"| {i} | `{o['cle']}` | {o['titre']} | {fin} | {marker} |")
    md += ["", "## Lignes", "",
           "| Clé | Statut | Ton | Priorité | Quand | Texte |", "|---|---|---|---|---|---|"]
    for line in data["lignes"]:
        quand = " ; ".join(describe_trigger(t) for t in line["quand"])
        flags = []
        if line.get("une_fois"):
            flags.append("une fois")
        if line.get("rearmement_s"):
            flags.append(f"au plus 1 fois / {line['rearmement_s']} s")
        for champ, mot in (("si", "si"), ("sauf", "sauf")):
            valeur = line.get(champ)
            if valeur:
                flags.append(mot + " " + ", ".join(valeur if isinstance(valeur, list) else [valeur]))
        if "apres" in line:
            a = line["apres"]
            flags.append(f"après {a.get('nombre', 1)} × {a['evenement']}")
        if flags:
            quand += " (" + ", ".join(flags) + ")"
        statut = "GDD" if line["statut"] == "gdd" else "Proposition"
        texte = line["texte"].replace("|", "\\|")
        if line.get("texte_dit"):
            dit = line["texte_dit"].replace("|", "\\|")
            texte += f"<br>*Dit :* {dit}"
        md.append(f"| `{line['cle']}` | {statut} | {line['ton']} | {line['priorite']} | {quand} | {texte} |")
    md_text = "\n".join(md) + "\n"
    return csv_text, md_text


def main():
    check = sys.argv[1:] == ["--verifier"]
    with open(SOURCE, encoding="utf-8") as f:
        data = json.load(f)
    outputs = dict(zip((CSV_OUT, MD_OUT), build(data)))
    stale = []
    for path, text in outputs.items():
        if check:
            try:
                with open(path, encoding="utf-8", newline="") as f:
                    if f.read() != text:
                        stale.append(path)
            except FileNotFoundError:
                stale.append(path)
        else:
            with open(path, "w", encoding="utf-8", newline="") as f:
                f.write(text)
    if stale:
        sys.exit("pas à jour (relancer tools/narrative/export.py) : " + ", ".join(os.path.relpath(p, ROOT) for p in stale))
    print("table de chaînes et fiche de relecture à jour" if check else "écrit : " + ", ".join(os.path.relpath(p, ROOT) for p in outputs))


if __name__ == "__main__":
    main()

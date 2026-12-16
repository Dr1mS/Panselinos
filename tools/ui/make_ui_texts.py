#!/usr/bin/env python3
# Pansélinos - Visière (lot E0-7)
# Table de chaînes de la visière : tools/ui/textes_fr.csv -> Private/UI/PanVisorTexts.inl
#
# Le CSV a le format des tables de chaînes Unreal ("Key","SourceString") : il
# pourra être importé tel quel le jour où l'on traduit. En attendant, il est
# compilé dans le module (aucun fichier à empaqueter, aucun dossier Data/ à
# posséder) : la visière s'affiche même si Data/ manque.
#
#   python3 -I tools/ui/make_ui_texts.py           écrit le .inl
#   python3 -I tools/ui/make_ui_texts.py --check   échoue si le .inl n'est pas à jour
#
# Contrôles : clés uniques et en minuscules (règle 5 des contrats), marques
# {0}, {1}... contiguës, aucune clé vide, BOM UTF-8 accepté.
import csv
import pathlib
import re
import sys

ICI = pathlib.Path(__file__).resolve().parent
RACINE = ICI.parent.parent
SOURCE = ICI / "textes_fr.csv"
SORTIE = RACINE / "PanselinosPOC/Source/PanselinosPOC/Private/UI/PanVisorTexts.inl"

CLE = re.compile(r"^[_a-z0-9]+(\.[_a-z0-9]+)*$")
MARQUE = re.compile(r"\{(\d+)\}")


def echappe(texte: str) -> str:
    """Littéral C++ en ASCII : octets UTF-8 non ASCII en octal (3 chiffres, sans piège de \\x gourmand)."""
    sortie = []
    for octet in texte.encode("utf-8"):
        c = chr(octet)
        if c == "\\":
            sortie.append("\\\\")
        elif c == '"':
            sortie.append('\\"')
        elif 0x20 <= octet < 0x7F:
            # Un chiffre juste après un échappement octal : MSVC lève C4125 (erreur dans Unreal),
            # on coupe le littéral (« \227" "1 ») pour que le chiffre ne colle pas à l'échappement.
            if c.isdigit() and sortie and sortie[-1].startswith("\\") and len(sortie[-1]) == 4:
                sortie.append('" "')
            sortie.append(c)
        else:
            sortie.append("\\%03o" % octet)
    return '"' + "".join(sortie) + '"'


def lit(chemin: pathlib.Path):
    with open(chemin, encoding="utf-8-sig", newline="") as f:
        lignes = list(csv.reader(f))
    if not lignes or lignes[0] != ["Key", "SourceString"]:
        raise SystemExit(f"{chemin} : l'en-tête doit être \"Key\",\"SourceString\"")
    vues = set()
    entrees = []
    for n, ligne in enumerate(lignes[1:], start=2):
        if len(ligne) != 2:
            raise SystemExit(f"{chemin}:{n} : deux colonnes attendues")
        cle, texte = ligne
        if not CLE.match(cle):
            raise SystemExit(f"{chemin}:{n} : clé invalide « {cle} »")
        if cle in vues:
            raise SystemExit(f"{chemin}:{n} : clé en double « {cle} »")
        if texte == "":
            raise SystemExit(f"{chemin}:{n} : texte vide pour « {cle} »")
        marques = sorted({int(m) for m in MARQUE.findall(texte)})
        if marques != list(range(len(marques))):
            raise SystemExit(f"{chemin}:{n} : marques non contiguës dans « {cle} » : {marques}")
        vues.add(cle)
        entrees.append((cle, texte))
    return entrees


def produit(entrees) -> str:
    lignes = [
        "// Pansélinos - Visière (lot E0-7)",
        "// GÉNÉRÉ par tools/ui/make_ui_texts.py depuis tools/ui/textes_fr.csv : ne pas modifier à la main.",
        "// Table de chaînes française de la visière (clé, texte UTF-8).",
        "",
        "static const Pan::Visor::Detail::TextEntry kVisorTextsFr[] = {",
    ]
    for cle, texte in entrees:
        lignes.append(f"\t{{ {echappe(cle)}, {echappe(texte)} }},")
    lignes.append("};")
    lignes.append("")
    return "\n".join(lignes)


def main() -> int:
    verifie = "--check" in sys.argv[1:]
    contenu = produit(lit(SOURCE))
    if verifie:
        actuel = SORTIE.read_text(encoding="utf-8") if SORTIE.exists() else ""
        if actuel != contenu:
            print(f"{SORTIE.relative_to(RACINE)} n'est pas à jour : lancer python3 -I tools/ui/make_ui_texts.py")
            return 1
        print("Table de chaînes de la visière à jour.")
        return 0
    SORTIE.parent.mkdir(parents=True, exist_ok=True)
    SORTIE.write_text(contenu, encoding="utf-8", newline="\n")
    print(f"Écrit {SORTIE.relative_to(RACINE)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

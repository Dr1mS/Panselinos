"""Pansélinos - CI (E0-11) : une branche de lot n'écrit que dans ses dossiers.

    python -I tools/ci/check_proprietaires.py [--branche NOM] [--tete REV]
    python -I tools/ci/check_proprietaires.py --verifier-carte

La carte est tools/ci/proprietaires.json. Les fichiers contrôlés sont ceux des
commits propres à la branche : les commits de --tete qui ne sont ni sur main
ni sur integ/* (branches du fil POC). Un commit hérité de la branche d'un autre
lot (E0-11 part de la branche de E0-0) est écarté s'il ne touche que les
dossiers de ce lot. Les commits de fusion sont ignorés : seuls les commits
ordinaires portent des modifications.

Code de sortie : 0 si tout va bien, 1 si un fichier sort des dossiers du lot,
2 si la carte est invalide ou si git échoue.
"""
import argparse
import fnmatch
import json
import os
import pathlib
import re
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
POC = "POC"
LOT_BRANCH = re.compile(r"^lot/e0-(\d+)(?:-|$)", re.IGNORECASE)


class Carte:
    """La carte des lots : qui possède quel chemin, quelle branche est à qui."""

    def __init__(self, data):
        self.data = data
        root = data.get("module_racine", "PanselinosPOC/Source/PanselinosPOC").rstrip("/")
        self.prefixes = []  # (chemin, lot, est_un_dossier)
        self.lots = data["lots"]
        for lot, info in self.lots.items():
            for mod in info.get("modules", []):
                for side in ("Public", "Private"):
                    self.prefixes.append(("%s/%s/%s/" % (root, side, mod), lot, True))
            for path in info.get("dossiers", []):
                self.prefixes.append((path, lot, path.endswith("/")))
        self.poc_branches = data.get("poc", {}).get("branches", [])

    @classmethod
    def charger(cls, path=None):
        with open(path or HERE / "proprietaires.json", encoding="utf-8") as f:
            return cls(json.load(f))

    def erreurs(self):
        """Contrôle de la carte : deux lots ne partagent jamais un chemin."""
        errs = []
        for i, (a, la, da) in enumerate(self.prefixes):
            if a.startswith("/") or ".." in a.split("/"):
                errs.append("chemin invalide pour %s : %s" % (la, a))
            for b, lb, db in self.prefixes[i + 1:]:
                if la == lb:
                    continue
                if a == b or (da and b.startswith(a)) or (db and a.startswith(b)):
                    errs.append("chemin partagé : %s (%s) et %s (%s)" % (a, la, b, lb))
        for lot in self.lots:
            if not re.fullmatch(r"E0-\d+", lot):
                errs.append("nom de lot inattendu : %s" % lot)
        return errs

    def proprietaire(self, path):
        """Lot qui possède ce chemin, ou POC s'il n'appartient à aucun lot."""
        best, best_len = POC, -1
        for prefix, lot, is_dir in self.prefixes:
            if (is_dir and path.startswith(prefix)) or (not is_dir and path == prefix):
                if len(prefix) > best_len:
                    best, best_len = lot, len(prefix)
        return best

    def lot_de_branche(self, branch):
        """Lot d'une branche, POC, ou None si la branche n'est rattachée à rien."""
        for pattern in self.poc_branches:
            if fnmatch.fnmatchcase(branch, pattern):
                return POC
        for lot, info in self.lots.items():
            for pattern in info.get("branches", []):
                if fnmatch.fnmatchcase(branch, pattern):
                    return lot
        m = LOT_BRANCH.match(branch)
        if m:
            lot = "E0-%d" % int(m.group(1))
            if lot in self.lots:
                return lot
        return None

    def juger(self, branch, files):
        """Renvoie (lot, fichiers fautifs, message)."""
        lot = self.lot_de_branche(branch)
        owners = {f: self.proprietaire(f) for f in files}
        if lot == POC:
            return lot, [], "branche du fil POC : tout est permis (%d fichiers)" % len(files)
        if lot is None:
            distinct = sorted(set(owners.values()))
            if len(distinct) <= 1:
                who = distinct[0] if distinct else "personne"
                return None, [], "branche rattachée à aucun lot ; ses %d fichiers appartiennent à %s" % (len(files), who)
            bad = sorted(files)
            return None, bad, ("branche rattachée à aucun lot qui touche plusieurs propriétaires (%s) : "
                               "nommez-la lot/e0-<N>-<nom> ou ajoutez-la à tools/ci/proprietaires.json" % ", ".join(distinct))
        bad = sorted(f for f, o in owners.items() if o != lot)
        nom = self.lots[lot].get("nom", "")
        if bad:
            return lot, bad, "le lot %s (%s) écrit hors de ses dossiers" % (lot, nom)
        return lot, [], "le lot %s (%s) reste dans ses dossiers (%d fichiers)" % (lot, nom, len(files))


def git(*args, cwd=ROOT):
    proc = subprocess.run(["git", *args], cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if proc.returncode != 0:
        raise RuntimeError("git %s : %s" % (" ".join(args), proc.stderr.strip()))
    return proc.stdout


def _refs(cwd):
    out = git("for-each-ref", "--format=%(refname)", "refs/remotes/", "refs/heads/", cwd=cwd)
    for ref in out.split():
        if not ref.endswith("/HEAD"):
            yield ref, re.sub(r"^refs/(remotes/[^/]+|heads)/", "", ref)


def refs_poc(carte, branch, cwd=ROOT):
    """Branches du fil POC (main, integ/*...) autres que la branche contrôlée : leur historique est acquis."""
    return [ref for ref, name in _refs(cwd) if name != branch and carte.lot_de_branche(name) == POC]


def commits_propres(carte, branch, head="HEAD", cwd=ROOT):
    """[(commit, [fichiers])] des commits ordinaires de head absents des branches du fil POC."""
    args = ["log", "--no-merges", "--format=%x01%H", "--name-only", "--no-renames", head]
    excl = refs_poc(carte, branch, cwd)
    if excl:
        args += ["--not"] + excl
    commits = []
    for block in git(*args, cwd=cwd).split("\x01")[1:]:
        lines = [l.strip() for l in block.splitlines() if l.strip()]
        commits.append((lines[0], lines[1:]))
    return commits


def fichiers_propres(carte, branch, head="HEAD", cwd=ROOT):
    """Fichiers modifiés (ajoutés, changés, supprimés) par les commits propres à la branche.

    Un commit hérité d'une autre branche de lot (E0-11 part de la branche de E0-0) est écarté
    s'il ne touche que les dossiers de ce lot : c'est le travail de ce lot, contrôlé sur sa
    propre branche. Un commit qui touche un dossier qui n'est pas celui du lot d'origine reste
    imputé à la branche contrôlée."""
    lot = carte.lot_de_branche(branch)
    poc = refs_poc(carte, branch, cwd)
    autres = {}  # lot -> commits atteignables depuis ses branches
    for ref, name in _refs(cwd):
        other = carte.lot_de_branche(name)
        if name == branch or other in (None, POC, lot):
            continue
        out = git("rev-list", ref, *(["--not"] + poc if poc else []), cwd=cwd)
        autres.setdefault(other, set()).update(out.split())
    files = set()
    for commit, paths in commits_propres(carte, branch, head, cwd):
        herite = any(commit in reach and all(carte.proprietaire(p) == other for p in paths)
                     for other, reach in autres.items())
        if not herite:
            files.update(paths)
    return sorted(files)


def branche_courante(cwd=ROOT):
    env = os.environ.get("GITHUB_REF_NAME")
    if env and os.environ.get("GITHUB_REF_TYPE", "branch") == "branch":
        return env
    return git("rev-parse", "--abbrev-ref", "HEAD", cwd=cwd).strip()


def resume(lines):
    path = os.environ.get("GITHUB_STEP_SUMMARY")
    if path:
        with open(path, "a", encoding="utf-8") as f:
            f.write("\n".join(lines) + "\n")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--branche")
    ap.add_argument("--tete", default="HEAD")
    ap.add_argument("--carte")
    ap.add_argument("--depot", default=str(ROOT))
    ap.add_argument("--verifier-carte", action="store_true")
    args = ap.parse_args(argv)

    carte = Carte.charger(args.carte)
    errs = carte.erreurs()
    for e in errs:
        print("ECHEC carte : " + e)
    if errs:
        return 2
    if args.verifier_carte:
        print("OK carte : %d lots, %d chemins, aucun partagé" % (len(carte.lots), len(carte.prefixes)))
        return 0

    try:
        branch = args.branche or branche_courante(args.depot)
        files = fichiers_propres(carte, branch, args.tete, args.depot)
    except RuntimeError as e:
        print("ECHEC git : %s" % e)
        return 2

    lot, bad, msg = carte.juger(branch, files)
    print("Branche %s : %s" % (branch, msg))
    lines = ["### Propriété des dossiers", "", "Branche `%s` : %s." % (branch, msg)]
    if bad:
        for f in bad:
            owner = carte.proprietaire(f)
            print("::error file=%s::%s appartient à %s, pas à %s" % (f, f, owner, lot or "cette branche"))
        lines += [""] + ["- `%s` (propriétaire : %s)" % (f, carte.proprietaire(f)) for f in bad]
        lines += ["", "Un lot qui a besoin d'un fichier d'un autre écrit sa demande dans son INTEGRATION.md."]
    resume(lines)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

"""Pansélinos - CI (E0-11) : aucun secret dans le dépôt, à commencer par le jeton Cesium ion.

    python -I tools/ci/check_secrets.py [--branche NOM] [--tete REV]   # commits propres + arbre
    python -I tools/ci/check_secrets.py --arbre-seul                    # fichiers suivis seulement
    python -I tools/ci/check_secrets.py --fichiers a.txt b.ini          # fichiers donnés

Deux passes :
1. Les lignes ajoutées par chaque commit absent de main et d'integ/* : un jeton
   ajouté puis retiré reste dans l'historique, il doit faire échouer la CI.
2. Tous les fichiers suivis de l'arbre de --tete.

Un fichier suivi sous Content/CesiumSettings/CesiumIonServers/ échoue aussi :
c'est l'asset où le plugin Cesium range le jeton (un .uasset en LFS, illisible ici).

Les valeurs trouvées ne sont jamais affichées en entier : seuls les 6 premiers
caractères et la longueur, pour qu'un journal de CI ne republie pas le secret.
Code de sortie : 0 si rien n'est trouvé, 1 sinon, 2 si git échoue.
"""
import argparse
import os
import pathlib
import re
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import check_proprietaires as cp  # noqa: E402

# Jetons Cesium ion : des JWT (en-tête et charge utile en JSON base64url, qui commencent par « eyJ »).
MOTIFS = [
    ("jeton Cesium ion (JWT)", re.compile(r"eyJ[A-Za-z0-9_-]{10,}\.eyJ[A-Za-z0-9_-]{10,}\.[A-Za-z0-9_-]{20,}")),
    ("jeton Cesium ion (affectation)", re.compile(
        r"(?i)(?:ion_?access_?token|default_?ion_?access_?token|cesium_?ion_?token|cesium_?token)"
        r"[\"']?\s*[:=]\s*[\"']?([A-Za-z0-9_.\-]{20,})")),
    ("jeton GitHub", re.compile(r"\b(?:gh[pousr]_[A-Za-z0-9]{36,}|github_pat_[A-Za-z0-9_]{50,})")),
    ("clé Anthropic", re.compile(r"\bsk-ant-[A-Za-z0-9_\-]{20,}")),
    ("clé AWS", re.compile(r"\bAKIA[0-9A-Z]{16}\b")),
    ("clé privée", re.compile(r"-----BEGIN (?:RSA |EC |OPENSSH |DSA |PGP |ENCRYPTED )?PRIVATE KEY-----")),
]

CHEMINS_INTERDITS = [
    ("asset du jeton Cesium ion", re.compile(r"(^|/)Content/CesiumSettings/CesiumIonServers/")),
    ("cache de requêtes Cesium", re.compile(r"(^|/)cesium-request-cache\.sqlite")),
    ("fichier .env", re.compile(r"(^|/)\.env(\.[^/]*)?$")),
]

TAILLE_MAX = 5 * 1024 * 1024


def masquer(value):
    return "%s… (%d caractères)" % (value[:6], len(value))


def chercher_ligne(line):
    """Liste de (nature, valeur masquée) trouvées dans une ligne."""
    found = []
    for kind, rx in MOTIFS:
        for m in rx.finditer(line):
            value = m.group(1) if m.groups() and m.group(1) else m.group(0)
            found.append((kind, masquer(value)))
    return found


def chercher_chemin(path):
    return [kind for kind, rx in CHEMINS_INTERDITS if rx.search(path)]


class Rapport:
    def __init__(self):
        self.trouves = []  # (où, nature, valeur masquée)

    def ajouter(self, where, kind, shown, path=None, line=None):
        self.trouves.append((where, kind, shown))
        loc = "file=%s" % path if path else ""
        if path and line:
            loc += ",line=%d" % line
        print("::error %s::%s : %s %s" % (loc, where, kind, shown))


def scanner_texte(rapport, text, label, path):
    for n, line in enumerate(text.splitlines(), 1):
        for kind, shown in chercher_ligne(line):
            rapport.ajouter("%s:%d" % (label, n), kind, shown, path, n)


def scanner_commits(rapport, carte, branch, head, cwd):
    excl = cp.refs_poc(carte, branch, cwd)
    args = ["log", "--no-merges", "-p", "-U0", "--no-color", "--no-ext-diff", "--no-renames",
            "--format=commit %H", head]
    if excl:
        args += ["--not"] + excl
    out = cp.git(*args, cwd=cwd)
    commit, path, n_commits = "?", None, 0
    for raw in out.splitlines():
        if raw.startswith("commit "):
            commit, n_commits = raw[7:19], n_commits + 1
        elif raw.startswith("+++ "):
            path = raw[6:] if raw.startswith("+++ b/") else None
            if path:
                for kind in chercher_chemin(path):
                    rapport.ajouter("commit %s, %s" % (commit, path), kind, "(chemin interdit)", path)
        elif raw.startswith("+") and path:
            for kind, shown in chercher_ligne(raw[1:]):
                rapport.ajouter("commit %s, %s" % (commit, path), kind, shown, path)
    return n_commits


def scanner_arbre(rapport, head, cwd):
    files = cp.git("ls-tree", "-r", "--name-only", "-z", head, cwd=cwd).split("\0")
    n = 0
    for path in filter(None, files):
        for kind in chercher_chemin(path):
            rapport.ajouter(path, kind, "(chemin interdit)", path)
        try:
            blob = subprocess.run(["git", "cat-file", "-p", "%s:%s" % (head, path)], cwd=cwd,
                                  stdout=subprocess.PIPE, stderr=subprocess.DEVNULL).stdout
        except OSError:
            continue
        if len(blob) > TAILLE_MAX or b"\0" in blob[:8192]:
            continue
        n += 1
        scanner_texte(rapport, blob.decode("utf-8", "replace"), path, path)
    return n


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--branche")
    ap.add_argument("--tete", default="HEAD")
    ap.add_argument("--depot", default=str(ROOT))
    ap.add_argument("--arbre-seul", action="store_true")
    ap.add_argument("--fichiers", nargs="*")
    args = ap.parse_args(argv)

    rapport = Rapport()
    if args.fichiers is not None:
        for f in args.fichiers:
            for kind in chercher_chemin(f.replace(os.sep, "/")):
                rapport.ajouter(f, kind, "(chemin interdit)", f)
            scanner_texte(rapport, pathlib.Path(f).read_text("utf-8", "replace"), f, f)
        print("%d fichier(s) lu(s)" % len(args.fichiers))
    else:
        try:
            if not args.arbre_seul:
                carte = cp.Carte.charger()
                branch = args.branche or cp.branche_courante(args.depot)
                n = scanner_commits(rapport, carte, branch, args.tete, args.depot)
                print("Branche %s : %d commit(s) propre(s) lus" % (branch, n))
            n = scanner_arbre(rapport, args.tete, args.depot)
            print("Arbre %s : %d fichier(s) texte lus" % (args.tete, n))
        except RuntimeError as e:
            print("ECHEC git : %s" % e)
            return 2

    if rapport.trouves:
        print("ECHEC : %d secret(s) possible(s). Retirer le secret ne suffit pas s'il est dans un commit : "
              "réécrire la branche avant de la fusionner, et révoquer le jeton (Cesium ion > Access Tokens)."
              % len(rapport.trouves))
        cp.resume(["### Secrets", "", "%d secret(s) possible(s) trouvé(s) : voir le journal du job." % len(rapport.trouves)])
        return 1
    print("OK : aucun secret trouvé")
    return 0


if __name__ == "__main__":
    sys.exit(main())

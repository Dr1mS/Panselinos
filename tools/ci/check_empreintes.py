"""Pansélinos - CI (E0-11) : empreintes de déterminisme, identiques partout.

    python -I tools/ci/check_empreintes.py collecte <build>/Testing/Temporary/LastTest.log \
        --config gcc --sortie empreintes-gcc.json
    python -I tools/ci/check_empreintes.py compare empreintes-*.json

« collecte » lit la sortie de chaque test CTest et en tire les empreintes :
  EMPREINTE <nom>=<hex>          format conseillé aux lots
  HASH <nom>=<hex>               format du banc du lot B
  empreinte géométrie <hex>      format du test des contrats (E0-0)
La clé d'une empreinte est « <test>/<nom> ».

« compare » vérifie que chaque clé a la même valeur dans toutes les
configurations (g++, clang, clang en fast-math...), puis qu'elle vaut la
référence si une référence existe : tools/ci/empreintes_reference.json pour les
lots déjà livrés, et tools/<lot>/empreintes_reference.json que chaque lot peut
ajouter dans son dossier ({"<test>/<nom>": "<hex>"}).

Code de sortie : 0 si tout concorde, 1 sinon.
"""
import argparse
import glob
import json
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import check_proprietaires as cp  # noqa: E402

FORMATS = [
    re.compile(r"^EMPREINTE ([\w.\-/]+)=([0-9a-fA-F]{8,})\s*$"),
    re.compile(r"^HASH ([\w.\-/]+)=([0-9a-fA-F]{8,})\s*$"),
]
CONTRATS = re.compile(r"empreinte g[ée]om[ée]trie ([0-9a-fA-F]{16})")
TEST_START = re.compile(r"^\d+/\d+ Test: (.+?)\s*$")


def lire_sorties(log_text):
    """{nom du test: sortie} depuis LastTest.log de CTest."""
    outputs, name, buf, inside = {}, None, [], False
    for line in log_text.splitlines():
        m = TEST_START.match(line)
        if m:
            name, buf, inside = m.group(1), [], False
            continue
        if name and line.startswith("Output:"):
            inside = True
            continue
        if inside and line.startswith("<end of output>"):
            outputs[name] = "\n".join(l for l in buf if not set(l) <= {"-"} or not l)
            inside = False
            continue
        if inside:
            buf.append(line)
    return outputs


def extraire(outputs):
    prints = {}
    for test, out in outputs.items():
        for line in out.splitlines():
            for rx in FORMATS:
                m = rx.match(line.strip())
                if m:
                    prints["%s/%s" % (test, m.group(1))] = m.group(2).lower()
            m = CONTRATS.search(line)
            if m:
                prints["%s/geometrie" % test] = m.group(1).lower()
    return prints


def references():
    refs = {}
    files = [HERE / "empreintes_reference.json"] + sorted(
        pathlib.Path(p) for p in glob.glob(str(ROOT / "tools" / "*" / "empreintes_reference.json"))
        if pathlib.Path(p).parent != HERE)
    for f in files:
        if not f.exists():
            continue
        data = json.loads(f.read_text("utf-8"))
        for key, value in data.items():
            if key.startswith("_"):
                continue
            if key in refs and refs[key][0] != value.lower():
                raise ValueError("référence %s en double et différente (%s)" % (key, f))
            refs[key] = (value.lower(), str(f.relative_to(ROOT)))
    return refs


def comparer(par_config, refs):
    """Renvoie (lignes du rapport, nombre d'échecs)."""
    keys = sorted(set().union(*[set(v) for v in par_config.values()]) | set(refs))
    configs = sorted(par_config)
    lines = ["| Empreinte | " + " | ".join(configs) + " | Référence | |", "|---" * (len(configs) + 3) + "|"]
    fails = 0
    for key in keys:
        values = {c: par_config[c].get(key) for c in configs}
        present = {v for v in values.values() if v}
        ref = refs.get(key, (None, None))[0]
        if not present:
            verdict = "absente (lot exclu ou test sauté)"
        elif len(present) > 1:
            verdict, fails = "ECHEC : diffère selon le compilateur", fails + 1
        elif ref and ref not in present:
            verdict, fails = "ECHEC : diffère de la référence", fails + 1
        elif None in values.values():
            verdict = "OK (absente d'une configuration)"
        else:
            verdict = "OK"
        lines.append("| `%s` | %s | %s | %s |" % (
            key, " | ".join("`%s`" % values[c] if values[c] else "-" for c in configs), "`%s`" % ref if ref else "-", verdict))
        if verdict.startswith("ECHEC"):
            print("::error::empreinte %s : %s (%s ; référence %s)" % (
                key, verdict, ", ".join("%s=%s" % (c, values[c]) for c in configs), ref or "aucune"))
    return lines, fails


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    a = sub.add_parser("collecte")
    a.add_argument("log")
    a.add_argument("--config", required=True)
    a.add_argument("--sortie", required=True)
    b = sub.add_parser("compare")
    b.add_argument("fichiers", nargs="+")
    args = ap.parse_args(argv)

    if args.cmd == "collecte":
        text = pathlib.Path(args.log).read_text("utf-8", "replace")
        prints = extraire(lire_sorties(text))
        pathlib.Path(args.sortie).write_text(json.dumps({"config": args.config, "empreintes": prints},
                                                        indent=2, sort_keys=True) + "\n", "utf-8")
        for k, v in sorted(prints.items()):
            print("%s %s=%s" % (args.config, k, v))
        print("%d empreinte(s) collectée(s)" % len(prints))
        return 0

    par_config = {}
    for f in args.fichiers:
        data = json.loads(pathlib.Path(f).read_text("utf-8"))
        par_config[data["config"]] = data["empreintes"]
    lines, fails = comparer(par_config, references())
    print("\n".join(lines))
    cp.resume(["### Empreintes de déterminisme", ""] + lines)
    if fails:
        print("ECHEC : %d empreinte(s) incohérente(s)" % fails)
        return 1
    print("OK : %d empreinte(s), %d configuration(s)" % (len(lines) - 2, len(par_config)))
    return 0


if __name__ == "__main__":
    sys.exit(main())

"""Pansélinos - CI (E0-11) : lance le banc du patch de sol (lot B).

    python -I tools/ci/run_bench.py <groundpatch_bench> [arguments du banc]

Le banc écrit des lignes « TEST <nom> OK|ECHEC|info ... » et « HASH nom=hex ».
Un échec fait échouer ce test, sauf les tests de temps (« TEST temps ... ») :
sur un exécuteur partagé de GitHub, la durée d'un patch varie du simple au
double. Ils sont signalés, sans échec. Les hash restent comparés par
check_empreintes.py.
"""
import re
import subprocess
import sys

LINE = re.compile(r"^TEST (.*?)\s{2,}(OK|ECHEC|info)\b")


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    proc = subprocess.run(argv[1:], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    sys.stdout.write(proc.stdout)
    failures, timing = [], []
    for line in proc.stdout.splitlines():
        m = LINE.match(line)
        if m and m.group(2) == "ECHEC":
            (timing if m.group(1).startswith("temps") else failures).append(m.group(1).strip())
    for name in timing:
        print("AVERTISSEMENT temps hors cible sur cette machine (non bloquant) : " + name)
    if failures:
        print("ECHEC : " + ", ".join(failures))
        return 1
    if proc.returncode not in (0, 1) or (proc.returncode == 1 and not timing):
        print("ECHEC : le banc s'est arrêté avec le code %d" % proc.returncode)
        return 1
    if "HASH " not in proc.stdout:
        print("ECHEC : aucune ligne HASH")
        return 1
    print("OK")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

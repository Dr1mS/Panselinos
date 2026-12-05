"""Pansélinos - CI (E0-11) : montre les tests CTest en échec dans l'interface de GitHub.

    python -I -B tools/ci/annoter_echecs.py <dossier de build>

Écrit une annotation ::error par test en échec, avec la fin de sa sortie, et
un résumé dans la page du job : on voit la cause sans ouvrir le journal brut.
"""
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import check_empreintes as ce  # noqa: E402
import check_proprietaires as cp  # noqa: E402


def echapper(text):
    return text.replace("%", "%25").replace("\r", "").replace("\n", "%0A")


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    tmp = pathlib.Path(argv[1]) / "Testing" / "Temporary"
    failed_log = tmp / "LastTestsFailed.log"
    if not failed_log.exists():
        print("Aucun test en échec.")
        return 0
    names = [l.split(":", 1)[1].strip() for l in failed_log.read_text("utf-8", "replace").splitlines() if ":" in l]
    outputs = ce.lire_sorties((tmp / "LastTest.log").read_text("utf-8", "replace")) if (tmp / "LastTest.log").exists() else {}
    lines = ["### Tests en échec", ""]
    for name in names:
        tail = "\n".join(outputs.get(name, "(pas de sortie)").splitlines()[-25:])
        print("::error title=Test %s en échec::%s" % (name, echapper(tail)))
        lines += ["**%s**" % name, "", "```", tail, "```", ""]
    cp.resume(lines)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

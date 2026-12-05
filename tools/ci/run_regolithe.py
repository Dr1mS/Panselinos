"""Pansélinos - CI (E0-11) : lance le test du régolithe (lot A) sans son aléa de chronométrage.

    python -B tools/ci/run_regolithe.py

tools/regolith/test_regolith.py compare deux manifest.json pour vérifier le
déterminisme, mais le manifeste contient aussi la durée de génération
(« build_seconds », arrondie au dixième) : sur un exécuteur chargé, deux runs
diffèrent de 0,1 s et le test échoue alors que les textures sont identiques.
Ce lanceur fige l'horloge de make_textures (durée toujours 0), puis lance le
test tel quel. Correctif durable demandé au fil POC dans tools/ci/INTEGRATION.md.
"""
import pathlib
import runpy
import sys
import time

REG = pathlib.Path(__file__).resolve().parents[1] / "regolith"


class HorlogeFigee:
    """time de la bibliothèque standard, sauf time() qui renvoie toujours 0."""

    def __getattr__(self, name):
        return getattr(time, name)

    @staticmethod
    def time():
        return 0.0


def main():
    sys.path.insert(0, str(REG))
    import make_textures  # noqa: E402  (même module que celui qu'importe le test)
    make_textures.time = HorlogeFigee()
    sys.argv = [str(REG / "test_regolith.py")]
    runpy.run_path(str(REG / "test_regolith.py"), run_name="__main__")
    return 0


if __name__ == "__main__":
    sys.exit(main())

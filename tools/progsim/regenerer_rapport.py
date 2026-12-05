"""Pansélinos, lot E0-5 : régénère docs/equilibrage/ere0.md et ere0_reference.csv.

    python3 -I tools/progsim/regenerer_rapport.py

Configure et compile tools/progsim dans build/progsim (CMake, Release), puis
lance le simulateur avec --ecrire. Code de sortie 1 si un critère du lot n'est
pas tenu (le rapport est écrit quand même, avec les lignes ÉCHEC).
"""
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
BUILD = ROOT / "build" / "progsim"


def run(cmd):
    print("+", " ".join(str(c) for c in cmd), flush=True)
    return subprocess.run([str(c) for c in cmd], cwd=ROOT).returncode


def main():
    if run(["cmake", "-S", ROOT / "tools" / "progsim", "-B", BUILD, "-DCMAKE_BUILD_TYPE=Release"]) != 0:
        return 2
    if run(["cmake", "--build", BUILD, "--config", "Release", "--target", "progsim"]) != 0:
        return 2
    exe = BUILD / "progsim"
    for candidate in (BUILD / "Release" / "progsim.exe", BUILD / "progsim.exe"):
        if candidate.exists():
            exe = candidate
    return run([exe, "--ecrire", "--verifier"])


if __name__ == "__main__":
    sys.exit(main())

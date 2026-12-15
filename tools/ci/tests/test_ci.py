"""Tests des scripts de la CI (lot E0-11), dans des dépôts git jetables.

    python -I -m unittest discover -s tools/ci/tests -t tools/ci -v
"""
import json
import os
import pathlib
import subprocess
import sys
import tempfile
import unittest

CI = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(CI))
import check_empreintes as ce  # noqa: E402
import check_proprietaires as cp  # noqa: E402
import check_secrets as cs  # noqa: E402

M = "PanselinosPOC/Source/PanselinosPOC"


def faux_jeton_cesium():
    # Fabriqué à l'exécution : le dépôt ne contient aucun texte qui ressemble à un jeton.
    import base64
    b64 = lambda d: base64.urlsafe_b64encode(json.dumps(d).encode()).decode().rstrip("=")  # noqa: E731
    return "%s.%s.%s" % (b64({"alg": "HS256", "typ": "JWT"}), b64({"jti": "0" * 36, "id": 123456}), "s" * 43)


class Depot:
    """Dépôt git jetable avec un main et des branches, sans réseau."""

    def __init__(self, tmp):
        self.dir = pathlib.Path(tmp)
        self.git("init", "-q", "-b", "main")
        self.git("config", "user.email", "ci@example.invalid")
        self.git("config", "user.name", "ci")
        self.git("config", "commit.gpgsign", "false")
        self.ecrire("README.md", "racine\n")
        self.commit("racine")

    def git(self, *args):
        return subprocess.run(["git", *args], cwd=self.dir, check=True, stdout=subprocess.PIPE, text=True).stdout

    def ecrire(self, path, text):
        p = self.dir / path
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text, "utf-8")
        self.git("add", path)

    def supprimer(self, path):
        self.git("rm", "-q", path)

    def commit(self, msg):
        self.git("commit", "-q", "-m", msg)

    def branche(self, name, base="main"):
        self.git("checkout", "-q", "-b", name, base)


class TestCarte(unittest.TestCase):
    def setUp(self):
        self.carte = cp.Carte.charger()

    def test_carte_du_depot_valide(self):
        self.assertEqual(self.carte.erreurs(), [])
        # E0-0 à E0-11 et E0-13 à E0-15 au moins (E0-12 est le fil POC) ; les lots suivants
        # (E0-16, E0-18, E0-19...) s'ajoutent sans retoucher ce test, pour que leurs PR ne se gênent pas.
        lots = set(self.carte.lots)
        self.assertTrue({"E0-%d" % i for i in range(16) if i != 12} <= lots, sorted(lots))

    def test_proprietaires(self):
        c = self.carte
        self.assertEqual(c.proprietaire(M + "/Public/Contracts/PanContracts.h"), "E0-0")
        self.assertEqual(c.proprietaire(M + "/Private/Contracts/PanContractsGeometry.cpp"), "E0-0")
        self.assertEqual(c.proprietaire("tools/contracts/check_balance.py"), "E0-0")
        self.assertEqual(c.proprietaire("docs/contrats/ere0.md"), "E0-0")
        self.assertEqual(c.proprietaire(M + "/Private/Cleanliness/Mask.cpp"), "E0-1")
        self.assertEqual(c.proprietaire(M + "/Public/Depot/PanDepot.h"), "E0-3")
        self.assertEqual(c.proprietaire("PanselinosPOC/Data/Balance/ere0.json"), "E0-5")
        self.assertEqual(c.proprietaire("tools/CMakeLists.txt"), "E0-11")
        self.assertEqual(c.proprietaire(M + "/Private/Coop/PanCoop.cpp"), "E0-10")
        self.assertEqual(c.proprietaire("tools/coop/CMakeLists.txt"), "E0-10")
        self.assertEqual(c.proprietaire(M + "/Public/DevMenu/PanDevMenu.h"), "E0-13")
        self.assertEqual(c.proprietaire("PanselinosPOC/Shaders/CleanFeel/CleanFeel.ush"), "E0-14")
        self.assertEqual(c.proprietaire(M + "/Private/GroundDetail/PanGroundDetail.cpp"), "E0-15")
        self.assertEqual(c.proprietaire("PanselinosPOC/Shaders/GroundDetail/GroundDetail.ush"), "E0-15")
        self.assertEqual(c.proprietaire("PanselinosPOC/Shaders/Regolith/Regolith.ush"), cp.POC)
        self.assertEqual(c.proprietaire(".github/workflows/ci.yml"), "E0-11")
        self.assertEqual(c.proprietaire("tools/ui_integrate.py"), "E0-7")
        self.assertEqual(c.proprietaire("tools/ui_integrate.pyc"), cp.POC)  # un fichier n'est pas un préfixe
        self.assertEqual(c.proprietaire(M + "/Public/PanGameMode.h"), cp.POC)
        self.assertEqual(c.proprietaire(M + "/PanselinosPOC.Build.cs"), cp.POC)
        self.assertEqual(c.proprietaire(M + "/Private/GroundPatch/PanDetMath.cpp"), cp.POC)
        self.assertEqual(c.proprietaire(M + "/Public/ContractsExtra/X.h"), cp.POC)  # pas un préfixe de dossier
        self.assertEqual(c.proprietaire("PanselinosPOC/Config/DefaultEngine.ini"), cp.POC)

    def test_branches(self):
        c = self.carte
        self.assertEqual(c.lot_de_branche("lot/e0-11-ci"), "E0-11")
        self.assertEqual(c.lot_de_branche("lot/e0-1-proprete"), "E0-1")
        self.assertEqual(c.lot_de_branche("lot/e0-10"), "E0-10")
        self.assertEqual(c.lot_de_branche("lot/e0-99-x"), None)
        self.assertEqual(c.lot_de_branche("claude/project-thread-krksq5"), "E0-0")
        self.assertEqual(c.lot_de_branche("claude/project-thread-2fdd6o"), "E0-3")
        self.assertEqual(c.lot_de_branche("claude/project-thread-gu3nd2"), "E0-10")
        self.assertEqual(c.lot_de_branche("claude/project-thread-eh28he"), "E0-13")
        self.assertEqual(c.lot_de_branche("claude/project-thread-xdbzqp"), "E0-14")
        self.assertEqual(c.lot_de_branche("claude/project-thread-lj1mw3"), "E0-15")
        self.assertEqual(c.lot_de_branche("main"), cp.POC)
        self.assertEqual(c.lot_de_branche("integ/e0-vague1"), cp.POC)
        self.assertEqual(c.lot_de_branche("lot/regolithe"), None)

    def test_chemin_partage_refuse(self):
        data = json.loads((CI / "proprietaires.json").read_text("utf-8"))
        data["lots"]["E0-1"]["dossiers"].append("tools/contracts/sous/")
        self.assertTrue(any("partagé" in e for e in cp.Carte(data).erreurs()))

    def test_jugement(self):
        c = self.carte
        lot, bad, _ = c.juger("lot/e0-1-proprete", [M + "/Public/Cleanliness/A.h", "tools/cleanliness/CMakeLists.txt"])
        self.assertEqual((lot, bad), ("E0-1", []))
        lot, bad, _ = c.juger("lot/e0-1-proprete", [M + "/Public/Cleanliness/A.h", M + "/Public/Contracts/PanTools.h"])
        self.assertEqual(bad, [M + "/Public/Contracts/PanTools.h"])
        _, bad, _ = c.juger("main", [M + "/Public/Contracts/PanTools.h", "README.md"])
        self.assertEqual(bad, [])
        _, bad, _ = c.juger("bidouille", ["tools/cleanliness/a.cpp"])
        self.assertEqual(bad, [])
        _, bad, _ = c.juger("bidouille", ["tools/cleanliness/a.cpp", "README.md"])
        self.assertEqual(len(bad), 2)


class TestProprieteGit(unittest.TestCase):
    def test_branche_partie_d_un_autre_lot(self):
        """E0-11 part de la branche de E0-0 : les commits de E0-0 ne lui sont pas reprochés."""
        carte = cp.Carte.charger()
        with tempfile.TemporaryDirectory() as tmp:
            d = Depot(tmp)
            d.branche("claude/project-thread-krksq5")
            d.ecrire(M + "/Public/Contracts/PanContracts.h", "// v1\n")
            d.commit("E0-0")
            d.branche("lot/e0-11-ci", "claude/project-thread-krksq5")
            d.ecrire("tools/ci/x.py", "pass\n")
            d.commit("E0-11")
            self.assertEqual(cp.fichiers_propres(carte, "lot/e0-11-ci", cwd=d.dir), ["tools/ci/x.py"])
            # La branche de E0-0 reste contrôlée sur ses propres commits, même si E0-11 en part.
            self.assertEqual(cp.fichiers_propres(carte, "claude/project-thread-krksq5", "claude/project-thread-krksq5", cwd=d.dir),
                             [M + "/Public/Contracts/PanContracts.h"])
            self.assertEqual(cp.main(["--branche", "lot/e0-11-ci", "--depot", str(d.dir)]), 0)

            # Une modification des contrats par E0-11 échoue, une suppression aussi.
            d.ecrire(M + "/Public/Contracts/PanContracts.h", "// v2\n")
            d.commit("E0-11 touche aux contrats")
            self.assertEqual(cp.main(["--branche", "lot/e0-11-ci", "--depot", str(d.dir)]), 1)
            d.git("reset", "-q", "--hard", "HEAD~1")
            d.supprimer("README.md")
            d.commit("E0-11 supprime un fichier du POC")
            self.assertEqual(cp.main(["--branche", "lot/e0-11-ci", "--depot", str(d.dir)]), 1)

    def test_fusion_de_main_ignoree(self):
        carte = cp.Carte.charger()
        with tempfile.TemporaryDirectory() as tmp:
            d = Depot(tmp)
            d.branche("lot/e0-4-economie")
            d.ecrire("tools/economy/a.cpp", "int a;\n")
            d.commit("E0-4")
            d.git("checkout", "-q", "main")
            d.ecrire("README.md", "racine v2\n")
            d.commit("POC")
            d.git("checkout", "-q", "lot/e0-4-economie")
            d.git("merge", "-q", "--no-edit", "main")
            self.assertEqual(cp.fichiers_propres(carte, "lot/e0-4-economie", cwd=d.dir), ["tools/economy/a.cpp"])


class TestSecrets(unittest.TestCase):
    def test_motifs(self):
        jeton = faux_jeton_cesium()
        self.assertTrue(cs.chercher_ligne('IonAccessToken="%s"' % jeton))
        self.assertTrue(cs.chercher_ligne("token: " + jeton))
        self.assertTrue(cs.chercher_ligne("DefaultIon" + "AccessToken=" + "abcdefghijklmnopqrstuvwxyz0123"))
        self.assertTrue(cs.chercher_ligne("gh" + "p_" + "a" * 36))
        self.assertTrue(cs.chercher_ligne("-----BEGIN " + "OPENSSH PRIVATE KEY-----"))
        self.assertFalse(cs.chercher_ligne("Le jeton Cesium ne doit jamais être versionné."))
        self.assertFalse(cs.chercher_ligne("IonAccessToken=   # à remplir sur le PC"))
        self.assertTrue(cs.chercher_chemin("PanselinosPOC/Content/CesiumSettings/CesiumIonServers/CesiumIonSaaS.uasset"))
        self.assertFalse(cs.chercher_chemin("PanselinosPOC/Content/Maps/Apollo11_Balade.umap"))

    def test_valeur_jamais_affichee(self):
        jeton = faux_jeton_cesium()
        for _, shown in cs.chercher_ligne("t=" + jeton):
            self.assertNotIn(jeton[10:], shown)
            self.assertLess(len(shown), 40)

    def test_jeton_dans_un_commit_fait_echouer(self):
        """Critère du lot : un faux jeton Cesium dans un commit fait échouer la CI, même retiré ensuite."""
        with tempfile.TemporaryDirectory() as tmp:
            d = Depot(tmp)
            d.branche("lot/e0-3-outils")
            d.ecrire("tools/cleaningtools/a.cpp", "int a;\n")
            d.commit("propre")
            self.assertEqual(cs.main(["--branche", "lot/e0-3-outils", "--depot", str(d.dir)]), 0)
            d.ecrire("tools/cleaningtools/conf.ini", "[Cesium]\nIonAccessToken=%s\n" % faux_jeton_cesium())
            d.commit("oups")
            self.assertEqual(cs.main(["--branche", "lot/e0-3-outils", "--depot", str(d.dir)]), 1)
            d.supprimer("tools/cleaningtools/conf.ini")
            d.commit("retiré")
            self.assertEqual(cs.main(["--branche", "lot/e0-3-outils", "--depot", str(d.dir), "--arbre-seul"]), 0)
            self.assertEqual(cs.main(["--branche", "lot/e0-3-outils", "--depot", str(d.dir)]), 1)

    def test_asset_cesium_refuse(self):
        with tempfile.TemporaryDirectory() as tmp:
            d = Depot(tmp)
            d.ecrire("PanselinosPOC/Content/CesiumSettings/CesiumIonServers/CesiumIonSaaS.uasset", "binaire\0")
            d.commit("asset")
            self.assertEqual(cs.main(["--arbre-seul", "--depot", str(d.dir)]), 1)

    def test_depot_actuel_propre(self):
        self.assertEqual(cs.main(["--arbre-seul"]), 0)


class TestEmpreintes(unittest.TestCase):
    LOG = """1/2 Testing: contrats
1/2 Test: contrats
Command: "/b/test_contracts"
Output:
----------------------------------------------------------
contrats v1, 8 en-têtes, empreinte géométrie cee10ebd9036a0cb
OK
<end of output>
Test time =   0.01 sec
2/2 Testing: proprete
2/2 Test: proprete
Output:
----------------------------------------------------------
EMPREINTE masque_apollo11=00112233aabbccdd
HASH patch=0123456789abcdef
<end of output>
"""

    def test_collecte(self):
        prints = ce.extraire(ce.lire_sorties(self.LOG))
        self.assertEqual(prints, {"contrats/geometrie": "cee10ebd9036a0cb",
                                  "proprete/masque_apollo11": "00112233aabbccdd",
                                  "proprete/patch": "0123456789abcdef"})

    def test_comparaison(self):
        refs = {"contrats/geometrie": ("cee10ebd9036a0cb", "x")}
        same = {"contrats/geometrie": "cee10ebd9036a0cb", "p/a": "01"}
        _, fails = ce.comparer({"gcc": same, "clang": dict(same)}, refs)
        self.assertEqual(fails, 0)
        _, fails = ce.comparer({"gcc": same, "clang": dict(same, **{"p/a": "02"})}, refs)
        self.assertEqual(fails, 1)
        bad = dict(same, **{"contrats/geometrie": "0" * 16})
        _, fails = ce.comparer({"gcc": bad, "clang": bad}, refs)
        self.assertEqual(fails, 1)
        _, fails = ce.comparer({"gcc": same, "clang": {"contrats/geometrie": "cee10ebd9036a0cb"}}, refs)
        self.assertEqual(fails, 0)  # absente d'une configuration : signalée, pas bloquante

    def test_references_du_depot(self):
        refs = ce.references()
        self.assertEqual(refs["contrats/geometrie"][0], "cee10ebd9036a0cb")


if __name__ == "__main__":
    unittest.main()

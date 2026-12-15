"""Pansélinos - contrats E0-0 : vérifie un fichier d'équilibrage de l'ère 0.

    python -I tools/contracts/check_balance.py <fichier.json> [<schema.json>] [<PanTools.h>]

Sans arguments optionnels, prend le schéma et l'en-tête du dépôt. Vérifie :
le schéma JSON (si le module jsonschema est installé), les clés d'outils
identiques à ToolKey() de PanTools.h, l'unicité des clés et de leur
KeyToId(), les prérequis existants et sans cycle, et la présence du nœud qui
débloque l'autolaveuse (fin de la slice). Code de sortie 0 si tout va bien.
"""
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]


def key_to_id(key: str) -> int:
    """Même calcul que Pan::Contracts::KeyToId (FNV-1a 32 bits, 0 réservé)."""
    h = 0x811C9DC5
    for b in key.encode("utf-8"):
        h ^= b
        h = (h * 0x01000193) & 0xFFFFFFFF
    return 1 if h == 0 else h


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    data_path = pathlib.Path(argv[1])
    schema_path = pathlib.Path(argv[2]) if len(argv) > 2 else ROOT / "docs/contrats/schemas/balance_ere0.schema.json"
    header_path = pathlib.Path(argv[3]) if len(argv) > 3 else ROOT / "PanselinosPOC/Source/PanselinosPOC/Public/Contracts/PanTools.h"

    data = json.loads(data_path.read_text(encoding="utf-8"))
    schema = json.loads(schema_path.read_text(encoding="utf-8"))
    errors = []

    try:
        import jsonschema  # type: ignore
        validator = jsonschema.Draft202012Validator(schema)
        for err in sorted(validator.iter_errors(data), key=lambda e: list(e.path)):
            errors.append("schéma : %s : %s" % ("/".join(str(p) for p in err.path), err.message))
    except ImportError:
        print("note : module jsonschema absent, seules les vérifications de cohérence sont faites")

    header_keys = re.findall(r'case ToolId::\w+: return "([a-z_]+)";', header_path.read_text(encoding="utf-8"))
    tool_keys = [t.get("key") for t in data.get("tools", [])]
    if sorted(tool_keys) != sorted(header_keys):
        errors.append("outils : %s au lieu de %s (ToolKey de PanTools.h)" % (tool_keys, header_keys))
    if not any(t.get("unlocked_at_start") for t in data.get("tools", [])):
        errors.append("outils : aucun outil disponible au départ (la brosse à dents est fournie, GDD §3.4.1)")

    nodes = {n.get("key"): n for n in data.get("matrix", [])}
    if len(nodes) != len(data.get("matrix", [])):
        errors.append("matrice : clé de nœud en double")
    ids = {}
    for key in list(nodes) + [p.get("key") for p in data.get("products", [])]:
        kid = key_to_id(key)
        if kid in ids and ids[kid] != key:
            errors.append("KeyToId : collision entre %s et %s" % (ids[kid], key))
        ids[kid] = key
    for key, node in nodes.items():
        for req in node.get("requires", []):
            if req not in nodes:
                errors.append("matrice : %s requiert %s, inconnu" % (key, req))

    state = {}

    def visit(key, path):
        if state.get(key) == 2:
            return
        if state.get(key) == 1:
            errors.append("matrice : cycle %s" % " -> ".join(path + [key]))
            return
        state[key] = 1
        for req in nodes[key].get("requires", []):
            if req in nodes:
                visit(req, path + [key])
        state[key] = 2

    for key in nodes:
        visit(key, [])

    if not any(e.get("kind") == "unlock_machine" and e.get("machine") == "autolaveuse"
               for n in nodes.values() for e in n.get("effects", [])):
        errors.append("matrice : aucun nœud ne débloque l'autolaveuse (fin de la slice)")

    # Améliorations du joueur (15 décembre 2026, Contracts/PanPlayer.h) : plafonds
    # du produit de tous les nœuds (GDD §3.4.4), fonction débloquée une seule fois.
    player_path = header_path.parent / "PanPlayer.h"
    caps = {"move_speed": 1450, "jump_height": 1600, "depot_reach": 4000}
    if player_path.exists():
        text = player_path.read_text(encoding="utf-8")
        for stat, name in (("move_speed", "kMaxPlayerMoveSpeed"), ("jump_height", "kMaxPlayerJumpHeight"), ("depot_reach", "kMaxPlayerDepotReach")):
            m = re.search(r"%s = (\d+);" % name, text)
            if m:
                caps[stat] = int(m.group(1))
    product = {k: 1000 for k in caps}
    features = {}
    for key, node in nodes.items():
        for e in node.get("effects", []):
            if e.get("kind") == "player_modifier" and e.get("stat") in product:
                stat = e["stat"]
                product[stat] = product[stat] * int(e.get("factor_permil", 1000)) // 1000
                if product[stat] > caps[stat]:
                    errors.append("matrice : %s porte %s à %d ‰, au-dessus du plafond de %d ‰ (GDD §3.4.4)" % (key, stat, product[stat], caps[stat]))
            if e.get("kind") == "unlock_feature":
                f = e.get("feature")
                if f in features:
                    errors.append("matrice : fonction %s débloquée par %s et %s" % (f, features[f], key))
                features[f] = key

    for e in errors:
        print("ECHEC", e)
    print("OK" if not errors else "%d ECHEC(S)" % len(errors))
    return 0 if not errors else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))

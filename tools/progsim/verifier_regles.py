"""Pansélinos, lot E0-5 : règles d'équilibrage du GDD vérifiables sur les données seules.

    python -I tools/progsim/verifier_regles.py PanselinosPOC/Data/Balance/ere0.json

Complète tools/contracts/check_balance.py (schéma, clés, prérequis) :
1. largeurs de base = GDD §3.4.1 ; vitesse de tête (plafond de la pleine
   largeur) au moins celle du GDD et au moins la marche, 3,5 m/s (décision du
   15 décembre 2026 : toute la largeur, même en marchant) ;
2. paliers d'une même amélioration (même outil, même caractéristique, l'un
   requiert l'autre) : coût ×1,15 à ×1,5 par palier (GDD §3.5, règle 4) ;
3. chaque amélioration multiplie par plus de ×1 et au plus ×10 (règle 4) ;
4. chaque outil après la brosse est débloqué par la Matrice, et l'autolaveuse
   exige l'aspirateur : l'ère 0 passe par les 4 outils (GDD §3.4.1) ;
5. le patrimoine n'est jamais obligatoire : aucun prérequis de l'autolaveuse ne
   coûte de Dossier Patrimoine (Proposition : une équipe qui ignore Apollo 11
   finit quand même la slice).
Code de sortie 0 si tout va bien.
"""
import json
import sys

MARCHE_MM_S = 3500  # MoonCharacter::WalkSpeed
GDD_TOOLS = {  # GDD §3.4.1 : largeur (mm), vitesse (mm/s)
    "brosse_a_dents": (20, 100),
    "balayette": (250, 200),
    "balai_brosse": (600, 500),
    "aspirateur_dorsal": (1000, 800),
}
PALIER_MIN, PALIER_MAX = 1.15, 1.5


def main(argv):
    if len(argv) != 2:
        print(__doc__)
        return 2
    with open(argv[1], encoding="utf-8") as f:
        data = json.load(f)
    errors = []

    for t in data["tools"]:
        ref = GDD_TOOLS.get(t["key"])
        if ref and t["width_mm"] != ref[0]:
            errors.append("outil %s : %d mm de large au lieu de %d (GDD §3.4.1)" % (t["key"], t["width_mm"], ref[0]))
        if ref and t["head_speed_mm_s"] < max(ref[1], MARCHE_MM_S):
            errors.append("outil %s : tête à %d mm/s, sous la marche ou le GDD (%d mm/s) : il laisserait des trous en marchant" % (t["key"], t["head_speed_mm_s"], max(ref[1], MARCHE_MM_S)))

    nodes = {n["key"]: n for n in data["matrix"]}

    def modifiers(node):
        return {(e["tool"], e["stat"]) for e in node["effects"] if e["kind"] == "tool_modifier"}

    for key, node in nodes.items():
        for e in node["effects"]:
            if e["kind"] == "tool_modifier" and not (1000 < e["factor_permil"] <= 10000):
                errors.append("%s : multiplicateur %d‰ hors de ]×1, ×10]" % (key, e["factor_permil"]))
        for req in node["requires"]:
            shared = modifiers(node) & modifiers(nodes[req])
            if shared:
                a = nodes[req]["cost"].get("credits", 0)
                b = node["cost"].get("credits", 0)
                ratio = b / a if a else float("inf")
                if not (PALIER_MIN - 1e-9 <= ratio <= PALIER_MAX + 1e-9):
                    errors.append("palier %s -> %s : coût ×%.2f hors de ×%.2f à ×%.2f (GDD §3.5, règle 4)" % (req, key, ratio, PALIER_MIN, PALIER_MAX))

    unlocked = {t["key"] for t in data["tools"] if t["unlocked_at_start"]}
    if unlocked != {"brosse_a_dents"}:
        errors.append("outils au départ : %s au lieu de la seule brosse à dents (GDD §3.4.1)" % sorted(unlocked))

    # Seule l'autolaveuse termine la slice (les fusées du hub, lot E0-17, sont facultatives).
    final = [k for k, n in nodes.items() if any(e["kind"] == "unlock_machine" and e.get("machine") == "autolaveuse" for e in n["effects"])]
    required = set()
    stack = list(final)
    while stack:
        k = stack.pop()
        if k in required:
            continue
        required.add(k)
        stack.extend(nodes[k]["requires"])
    tools_on_path = {e["tool"] for k in required for e in nodes[k]["effects"] if e["kind"] == "unlock_tool"}
    for tool in ("balayette", "balai_brosse", "aspirateur_dorsal"):
        if tool not in tools_on_path:
            errors.append("l'autolaveuse ne passe pas par %s" % tool)
    for k in sorted(required):
        if nodes[k]["cost"].get("heritage", 0) > 0:
            errors.append("%s est un prérequis de l'autolaveuse et coûte un Dossier Patrimoine" % k)

    for e in errors:
        print("ECHEC", e)
    print("OK" if not errors else "%d ECHEC(S)" % len(errors))
    return 0 if not errors else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))

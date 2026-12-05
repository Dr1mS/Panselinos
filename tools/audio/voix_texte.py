"""Pansélinos, lot E0-9 : du sous-titre au texte parlé de P.É.N.É.L.O.P.E.

Les lignes viennent de E0-6 (PanselinosPOC/Data/Narrative/*.json) : tout objet
qui a "cle" et "texte" est une ligne à dire ; "texte_dit", s'il existe, donne la
forme parlée voulue par E0-6. Le moteur de synthèse lit mal les sigles, les
unités, les grands nombres et l'écriture inclusive : ce module les réécrit
(dictionnaire art/audio/voix/prononciation.json, puis règles ci-dessous).
"""

from __future__ import annotations

import json
import os
import re
import unicodedata

# ---------------------------------------------------------------------------
# Nombres en toutes lettres (français de France, orthographe traditionnelle)
# ---------------------------------------------------------------------------

_UNITS = ["zéro", "un", "deux", "trois", "quatre", "cinq", "six", "sept", "huit", "neuf",
          "dix", "onze", "douze", "treize", "quatorze", "quinze", "seize", "dix-sept",
          "dix-huit", "dix-neuf"]
_TENS = {2: "vingt", 3: "trente", 4: "quarante", 5: "cinquante", 6: "soixante"}


def _below_100(n: int) -> str:
    if n < 20:
        return _UNITS[n]
    t, u = divmod(n, 10)
    if t in (7, 9):
        base = "soixante" if t == 7 else "quatre-vingt"
        rest = 10 + u
        if t == 7 and u == 1:
            return "soixante et onze"
        return f"{base}-{_UNITS[rest]}"
    if t == 8:
        return "quatre-vingts" if u == 0 else f"quatre-vingt-{_UNITS[u]}"
    word = _TENS[t]
    if u == 0:
        return word
    if u == 1:
        return f"{word} et un"
    return f"{word}-{_UNITS[u]}"


def _below_1000(n: int) -> str:
    h, r = divmod(n, 100)
    if h == 0:
        return _below_100(r)
    head = "cent" if h == 1 else f"{_UNITS[h]} cent"
    if r == 0:
        return head + ("s" if h > 1 else "")
    return f"{head} {_below_100(r)}"


_SCALES = [(10 ** 12, "billion", "billions"), (10 ** 9, "milliard", "milliards"), (10 ** 6, "million", "millions")]


def number_to_words(n: int) -> str:
    if n < 0:
        return "moins " + number_to_words(-n)
    if n < 1000:
        return _below_1000(n)
    parts = []
    for value, sing, plur in _SCALES:
        q, n = divmod(n, value)
        if q:
            parts.append(f"{number_to_words(q)} {sing if q == 1 else plur}")
    q, n = divmod(n, 1000)
    if q:
        # « vingt » et « cent » restent invariables devant « mille ».
        parts.append("mille" if q == 1 else f"{re.sub(r'(vingt|cent)s$', r'\1', _below_1000(q))} mille")
    if n:
        parts.append(_below_1000(n))
    return " ".join(parts)


def decimal_to_words(text: str) -> str:
    """« 0,002 » -> « zéro virgule zéro zéro deux » ; « 1,5 » -> « un virgule cinq »."""
    whole, frac = text.split(",")
    lead = len(frac) - len(frac.lstrip("0"))
    words = [number_to_words(int(whole)), "virgule"] + ["zéro"] * lead
    if frac.lstrip("0"):
        words.append(number_to_words(int(frac.lstrip("0"))))
    return " ".join(words)


# ---------------------------------------------------------------------------
# Écriture inclusive : « collaborateur·rice » -> « collaborateur ou collaboratrice »
# (Proposition : la voix dit les deux formes, comme une note RH.)
# ---------------------------------------------------------------------------

_DOT = "[·•.]"
_INCLUSIVE = re.compile(r"\b([A-Za-zÀ-ÿ]+)·([A-Za-zÀ-ÿ]+)(?:·(s))?\b")


def _feminine(base: str, suffix: str) -> str:
    low = base.lower()
    if suffix in ("rice", "trice") and low.endswith("teur"):
        return base[:-4] + "trice"
    if suffix == "euse" and low.endswith("eur"):
        return base[:-3] + "euse"
    if suffix == "ve" and low.endswith("f"):
        return base[:-1] + "ve"
    if suffix == "ère" and low.endswith("er"):
        return base[:-2] + "ère"
    if suffix in ("e", "ne", "le", "te", "se"):
        return base + suffix
    return base + suffix


def expand_inclusive(text: str) -> str:
    def repl(m: re.Match) -> str:
        base, suffix, plural = m.group(1), m.group(2), m.group(3)
        if plural:
            return f"{base}s et {_feminine(base, suffix)}s"
        return f"{base} ou {_feminine(base, suffix)}"
    return _INCLUSIVE.sub(repl, text)


# ---------------------------------------------------------------------------
# Unités, sigles et nombres
# ---------------------------------------------------------------------------

_NUM = r"\d{1,3}(?:[   ]\d{3})+|\d+"


def _num_value(s: str) -> int:
    return int(re.sub(r"[   ]", "", s))


def _plural(n_text: str, sing: str, plur: str) -> str:
    """« 1 m² » au singulier, « 0,5 m² » et « 2 m² » au pluriel (usage courant : pluriel dès 2, et pour les décimaux < 2 on garde le singulier)."""
    if "," in n_text:
        whole = int(n_text.split(",")[0])
        return sing if whole < 2 else plur
    return sing if _num_value(n_text) < 2 else plur


_UNIT_WORDS = [
    # (motif de l'unité, singulier, pluriel) ; l'ordre compte (m²/s avant m²).
    (r"m²/s", "mètre carré par seconde", "mètres carrés par seconde"),
    (r"km²", "kilomètre carré", "kilomètres carrés"),
    (r"cm²", "centimètre carré", "centimètres carrés"),
    (r"m²", "mètre carré", "mètres carrés"),
    (r"km/h", "kilomètre à l'heure", "kilomètres à l'heure"),
    (r"km", "kilomètre", "kilomètres"),
    (r"cm", "centimètre", "centimètres"),
    (r"mm", "millimètre", "millimètres"),
    (r"m/s", "mètre par seconde", "mètres par seconde"),
    (r"m", "mètre", "mètres"),
    (r"kg", "kilogramme", "kilogrammes"),
    (r"g", "gramme", "grammes"),
    (r"h", "heure", "heures"),
    (r"min", "minute", "minutes"),
    (r"s", "seconde", "secondes"),
    (r"%", "pour cent", "pour cent"),
    (r"°", "degré", "degrés"),
]


_FEMININE_UNITS = {"heure", "minute", "seconde"}


def _say_number(n_text: str) -> str:
    if "," in n_text:
        return decimal_to_words(n_text)
    return number_to_words(_num_value(n_text))


def expand_numbers_and_units(text: str) -> str:
    num = rf"({_NUM})(?:,(\d+))?"
    for unit, sing, plur in _UNIT_WORDS:
        pat = re.compile(num + r"[   ]?" + re.escape(unit) + r"(?![A-Za-zÀ-ÿ²/])")

        def repl(m: re.Match, sing=sing, plur=plur) -> str:
            n_text = m.group(1) + ("," + m.group(2) if m.group(2) else "")
            unit_word = _plural(n_text, sing, plur)
            words = _say_number(n_text)
            if sing in _FEMININE_UNITS:
                if words == "un":
                    words = "une"
                elif words.endswith(" et un"):
                    words = words[:-2] + "une"
            return f"{words} {unit_word}"
        text = pat.sub(repl, text)
    # Unités seules après un nombre déjà écrit en lettres (rare) : laissées telles quelles.
    text = re.sub(num, lambda m: _say_number(m.group(1) + ("," + m.group(2) if m.group(2) else "")), text)
    text = text.replace("×", " fois ").replace("²", " carré")
    return text


def apply_dictionary(text: str, dictionary: dict[str, str]) -> str:
    # Les entrées les plus longues d'abord, pour que « P.É.N.É.L.O.P.E. » passe avant « P. ».
    for src in sorted(dictionary, key=len, reverse=True):
        text = text.replace(src, dictionary[src])
    return text


def spoken_text(line: dict, dictionary: dict[str, str]) -> str:
    """Texte envoyé au moteur de synthèse."""
    text = line.get("texte_dit") or line["texte"]
    text = unicodedata.normalize("NFC", text)
    text = apply_dictionary(text, dictionary)
    text = expand_inclusive(text)
    # Mots en capitales pour l'insistance (« Ne nettoyez PAS ») : le moteur les
    # épellerait. Les vrais sigles sont réécrits avant, par le dictionnaire.
    text = re.sub(r"\b[A-ZÀ-Ý]{2,}\b", lambda m: m.group(0).lower(), text)
    text = expand_numbers_and_units(text)
    text = text.replace("…", "...").replace("«", "").replace("»", "")
    text = re.sub(r"\s+", " ", text).strip()
    return text


# ---------------------------------------------------------------------------
# Lecture des lignes de E0-6
# ---------------------------------------------------------------------------


def _walk(node, out: list[dict], source: str) -> None:
    if isinstance(node, dict):
        if isinstance(node.get("cle"), str) and isinstance(node.get("texte"), str):
            if node.get("voix", True) is not False:
                item = dict(node)
                item["_source"] = source
                out.append(item)
        for v in node.values():
            _walk(v, out, source)
    elif isinstance(node, list):
        for v in node:
            _walk(v, out, source)


def load_lines(paths: list[str]) -> list[dict]:
    """Toutes les lignes à dire, triées par clé. Échoue sur une clé en double ou
    une collision de KeyToId (règle 5 des contrats)."""
    from pan_audio import key_to_id

    lines: list[dict] = []
    for p in paths:
        with open(p, encoding="utf-8") as f:
            _walk(json.load(f), lines, os.path.basename(p))
    seen: dict[str, str] = {}
    ids: dict[int, str] = {}
    for ln in lines:
        k = ln["cle"]
        if not re.fullmatch(r"[a-z0-9_]+", k):
            raise ValueError(f"clé de ligne invalide (minuscules, chiffres, _) : {k!r}")
        if k in seen:
            raise ValueError(f"clé de ligne en double : {k} ({seen[k]} et {ln['_source']})")
        seen[k] = ln["_source"]
        i = key_to_id(k)
        if i in ids:
            raise ValueError(f"collision de KeyToId entre {ids[i]} et {k}")
        ids[i] = k
    return sorted(lines, key=lambda ln: ln["cle"])


def narrative_files(root: str) -> list[str]:
    d = os.path.join(root, "PanselinosPOC", "Data", "Narrative")
    if not os.path.isdir(d):
        return []
    return sorted(os.path.join(d, n) for n in os.listdir(d) if n.endswith(".json"))

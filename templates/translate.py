#!/usr/bin/env python3
"""
translate.py - the local translator of xcluster's translated view (display only: what the models read is never changed).
Vendored from the xlate.py pipeline of the language-cost study (2026-12-15): French normalizer, protection of code, paths,
identifiers, numbers and the glossary (placeholders), Markdown-aware segmentation, a local engine (Bergamot, OPUS-MT,
Argos, NLLB), placeholders restored; tables kept as they are. Cached in <mt>/cache.db.
  translate.py check                                         the engines installed (JSON)
  translate.py batch en2fr|fr2en <in.json> <out.json> [engine]  a JSON list of texts -> a JSON list of translations
  translate.py mask en2fr|fr2en <in.json> <out.json>          the same protection for the model engine: texts -> {text, held}
  translate.py unmask en2fr|fr2en <in.json> <out.json>        {held, result, raw} -> the text put back (null: broken)
  translate.py bridge <model dir> [threads]                   the Bergamot engine as a process (its wheel needs Python 3.10)
XCLUSTER_MT_DIR: the folder with models/, venv/ (CTranslate2) and venv310/ (Bergamot). Written out and run by xcluster.
XCLUSTER_GLOSSARY: the glossary (format: templates/glossary.txt), else glossary.txt next to this script.
"""
# pyright: reportMissingImports=false, reportAttributeAccessIssue=false

# ===== Imports =====
import hashlib
import json
import os
import pathlib
import re
import sqlite3
import subprocess
import sys
import unicodedata

# ===== Constants =====
MT = pathlib.Path(os.environ.get("XCLUSTER_MT_DIR", "") or ".").expanduser()
MODELS = MT / "models"
CACHE = MT / "cache.db"
NLLB_CODES = {"fr": "fra_Latn", "en": "eng_Latn"}
THREADS = 2
BRIDGE = pathlib.Path(__file__).resolve()
PYTHON310 = MT / "venv310" / "bin" / "python"
VOCABULARY = pathlib.Path(os.environ.get("XCLUSTER_CONFIG_DIR", str(pathlib.Path.home() / ".config" / "xcluster"))) / "vocabulary.txt"

DEFAULT_ENGINE = "bergamot"
TAG = {"en2fr": " · traduit auto", "fr2en": " · auto-translated"}
VERSION = "g1"  # of the protection: in the keys of the cache
ABBREV_FR = {"pr": "pour", "ds": "dans", "ts": "tous", "tt": "tout", "tte": "toute", "tjr": "toujours",
             "tjrs": "toujours", "bcp": "beaucoup", "qd": "quand", "pq": "pourquoi", "pk": "pourquoi",
             "jsp": "je ne sais pas", "stp": "s'il te plaît", "svp": "s'il vous plaît", "mm": "même", "dc": "donc",
             "cad": "c'est-à-dire", "ect": "etc", "qqch": "quelque chose", "qqn": "quelqu'un", "ya": "il y a",
             "y'a": "il y a", "nn": "non", "fo": "faut", "ct": "c'était", "mtn": "maintenant", "pb": "problème",
             "pbs": "problèmes", "msg": "message", "dispo": "disponible", "maj": "mise à jour", "dl": "télécharger",
             "t'as": "tu as", "t'es": "tu es", "chui": "je suis", "jpp": "je ne peux pas", "auj": "aujourd'hui",
             "nv": "nouveau", "nvl": "nouvelle", "infos": "informations", "info": "information", "cb": "combien",
             "qlq": "quelques", "slt": "salut", "osef": "peu importe", "vrm": "vraiment", "tkt": "ne t'inquiète pas"}
IMPERATIVE = {"fait": "faites", "fais": "faites", "met": "mettez", "mets": "mettez", "verifie": "vérifiez",
              "vérifie": "vérifiez", "corrige": "corrigez", "lance": "lancez", "relance": "relancez", "ajoute": "ajoutez",
              "enleve": "enlevez", "enlève": "enlevez", "supprime": "supprimez", "regarde": "regardez",
              "teste": "testez", "cree": "créez", "crée": "créez", "ecris": "écrivez", "écris": "écrivez",
              "change": "changez", "garde": "gardez", "utilise": "utilisez", "installe": "installez",
              "montre": "montrez", "dis": "dites", "donne": "donnez", "explique": "expliquez", "refais": "refaites",
              "refait": "refaites", "continue": "continuez", "essaie": "essayez", "essaye": "essayez",
              "cherche": "cherchez", "trouve": "trouvez", "lis": "lisez", "envoie": "envoyez", "range": "rangez",
              "nettoie": "nettoyez", "compare": "comparez", "propose": "proposez", "demande": "demandez",
              "renomme": "renommez", "deplace": "déplacez", "déplace": "déplacez", "remet": "remettez",
              "remets": "remettez", "rajoute": "rajoutez", "passe": "passez", "fusionne": "fusionnez",
              "prends": "prenez", "prend": "prenez", "laisse": "laissez", "evite": "évitez", "évite": "évitez"}
CLAUSE = re.compile(r"(^|[\n.!?:;,(]\s*|->\s*|\b(?:et|puis|ou|sinon|alors|aussi|apres|après)\s+)((?:ne |n')?)"
                    r"([A-Za-zéèêàç]+)(?=[\s,'])", re.M)
A_GRAVE = re.compile(r"(?<![\w'])a (?=(?:jour|la|l'|partir|chaque|cause|faire|tester|côté|cote|part|peu|moitié|"
                     r"chaque|nouveau|droite|gauche|chaque|mon|ma|mes|ton|ta|tes|son|sa|ses|votre|vos|leur|leurs)\b)")
PROTECT = re.compile("|".join([
    r"```.*?```",                                    # fenced code
    r"`[^`\n]+`",                                    # inline code
    r"https?://\S+",                                 # URL
    r"[\w.+-]+@[\w-]+\.[\w.]+",                      # email
    r"(?<![\w])::[\w-]+",                            # ::session
    r"(?<!\S)\$[^\W\d_][\w.-]*(?<!\.)",            # $category
    r"(?<![\w/])~?\.?/?[\w.-]+(?:/[\w.*-]+)+/?",      # path
    r"(?<![\w-])--?[a-zA-Z][\w-]*(?:=\S+)?",         # flag
    r"(?<![\w])/[a-z][\w-]+",                        # /command
    r"\b[\w-]+\.(?:py|md|cpp|hpp|h|c|sh|json|toml|txt|pdf|yml|yaml|lua|rs|ts|js|html|css|log|db|jsonl|cfg|ini)\b",
    r"\b[a-z]+(?:_[a-z0-9]+)+\b|\b[a-z]+[A-Z][\w]*\b|\b[A-Z][A-Z0-9]*_[A-Z0-9_]+\b",  # identifiers
    r"\bv?\d+(?:\.\d+){1,3}\b",                      # versions
    r"\b[0-9a-f]{7,40}\b",                           # hashes
    r"\b[sS]\d{1,3}\b",                              # session ids (s34)
    r"(?<![\w%])%[A-Za-z_][\w-]*",                    # %name
    r"XQ\d+",                                        # a text that already holds a mark
]), re.S)
MARK = re.compile(r"^(\s*(?:#{1,6} |[-*+] |\d+[.)] |> )?)(.*)$")
SENTENCE = re.compile(r"(?<=[.!?;])\s+(?=[\"'(\[A-ZÀ-ÖØ-Þ0-9])")
LETTERS = re.compile(r"[A-Za-zÀ-ÿ]")
HOLDER = re.compile(r"(?<![A-Za-z])XQ(\d+)(?![A-Za-z0-9])")  # a mark with a letter glued to it: broken
ELIDED = re.compile(r"(?<![\w'’\"])(?:[ldjnmtsc]|qu|jusqu|lorsqu|puisqu)['’](?=\s|$|[?.!,;:])", re.I)  # "l' " alone
WORD_GROUP = re.compile(r"[^\W\d_]+(?:/[^\W\d_]+)+")
FLAG = re.compile(r"\s*\((f|exact|name|fr2en)\)\s*$")
NAME_AFTER = ("session ", "project ", "category ", "tag ", "provider ", "model ")  # a name that is an ordinary word: only there
ARTICLES = {"le": "la", "un": "une", "du": "de la", "au": "à la"}

# ===== Glossary =====
class Term:
    """An entry of the glossary: kept as it is (no french), or written its own way in French."""

    def __init__(self, source: str, french: str = "", plural: str = "", flags: frozenset[str] = frozenset()) -> None:
        self.source, self.french, self.flags = source, french, flags
        self.plural = plural or (french if french[-1:] in ("s", "x", "z") else french + "s")

    def pattern(self, direction: str) -> tuple[str, str] | None:
        """Its (regex, side) to find in a text of this direction; None: not applied there."""
        if "fr2en" in self.flags and direction != "fr2en":
            return None
        if not self.french:
            return self._regex(self.source, "es|s"), "kept"
        if direction == "en2fr":
            return self._regex(self.source, "es|s"), "fixed"
        if direction != "fr2en":
            return None
        forms = sorted({self.french, self.plural}, key=len, reverse=True)
        return "|".join(self._regex(form, "") for form in forms), "back"

    def _regex(self, word: str, endings: str) -> str:
        if "name" in self.flags or "exact" in self.flags:
            return re.escape(word)
        between = "[- ]?" if "-" in word else "[- ]"
        body = between.join(re.escape(part) for part in re.split(r"[- ]+", word) if part)
        return body + (f"(?:{endings})?" if endings else "")

def parse_glossary(lines: list[str]) -> list[Term]:
    """The entries (the live names, then the longest first); a later line wins ("-term": removed), a live name never over an entry."""
    terms: dict[str, Term] = {}
    for line in lines:
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("-"):
            terms.pop(line[1:].strip().lower(), None)
            continue
        flags = set()
        while found := FLAG.search(line):
            flags.add(found.group(1))
            line = line[:found.start()]
        source, _, value = (part.strip() for part in line.partition("="))
        french, _, plural = (part.strip() for part in value.partition("|"))
        if not source or ("name" in flags and source.lower() in terms):
            continue
        terms[source.lower()] = Term(source, french, plural, frozenset(flags))
    return sorted(terms.values(), key=lambda term: ("name" in term.flags, len(term.source)), reverse=True)  # a name: its context unmasked yet

def glossary() -> list[Term]:
    """The list xcluster wrote (shipped, live names, yours), else the shipped one; then the names of the vocabulary."""
    path = pathlib.Path(os.environ.get("XCLUSTER_GLOSSARY", "") or BRIDGE.parent / "glossary.txt")
    lines = path.read_text(errors="ignore").splitlines() if path.is_file() else []
    if VOCABULARY.is_file():
        for line in VOCABULARY.read_text(errors="ignore").splitlines():
            name = line.split("=", 1)[0].strip()
            if name and not name.startswith("#"):
                lines.append(f"{name} (name)")
    return parse_glossary(lines)

# ===== French normalizer =====
def _plain(word: str) -> str:
    return "".join(c for c in unicodedata.normalize("NFD", word) if unicodedata.category(c) != "Mn")

def _hunspell(words: list[str], lang: str) -> dict[str, list[str]]:
    """Misspelled words -> suggestions (empty dict when hunspell is missing)."""
    if not words:
        return {}
    try:
        proc = subprocess.run(["hunspell", "-d", lang, "-a"], input="\n".join(words) + "\n", capture_output=True,
                              text=True, timeout=20)
    except (OSError, subprocess.TimeoutExpired):
        return {}
    out: dict[str, list[str]] = {}
    for line in proc.stdout.splitlines():
        if line.startswith("&"):
            head, _, tail = line.partition(":")
            out[head.split()[1]] = [s.strip() for s in tail.split(",")]
        elif line.startswith("#"):
            out[line.split()[1]] = []
    return out

def normalize_fr(text: str, keep: list[str]) -> str:
    """The user's French made standard: abbreviations expanded, missing accents put back (hunspell, accents only)."""
    def expand(match: re.Match[str]) -> str:
        word = match.group(0)
        full = ABBREV_FR.get(word.lower())
        return full if full else word
    out = re.sub(r"(?<![\w'/.-])[A-Za-z']+(?![\w'/-])", expand, text)
    out = A_GRAVE.sub("à ", out)
    out = CLAUSE.sub(lambda m: m.group(1) + m.group(2) + IMPERATIVE.get(m.group(3).lower(), m.group(3)), out)
    keep_low = {k.lower() for k in keep}
    words = sorted({w for w in re.findall(r"(?<![\w/.-])[a-zàâçéèêëîïôûùüÿœ]{3,}(?![\w/.-])", out)
                    if w not in keep_low})
    wrong_fr = _hunspell(words, "fr_FR")
    english = _hunspell(list(wrong_fr), "en_US")
    fixes = {}
    for word, suggestions in wrong_fr.items():
        if word not in english:
            continue  # a correct English word (tech jargon): kept
        for suggestion in suggestions:
            if _plain(suggestion).lower() == word and suggestion.lower() != word:
                fixes[word] = suggestion
                break
    if fixes:
        out = re.sub(r"(?<![\w/.-])(" + "|".join(map(re.escape, fixes)) + r")(?![\w/.-])", lambda m: fixes[m.group(1)],
                     out)
    return out

# ===== Protection =====
def protected(span: str) -> bool:
    """A span of PROTECT to keep as is; words joined by slashes (noir/gris/blanc) are text, not a path."""
    return not WORD_GROUP.fullmatch(span)

def _cased(value: str, surface: str) -> str:
    if len(surface) > 1 and surface.isupper():
        return value.upper()
    return value[:1].upper() + value[1:] if surface[:1].isupper() else value

class Masked:
    """A text with its protected spans and glossary terms replaced by XQn marks (put back after translation)."""

    def __init__(self, text: str, direction: str, terms: list[Term]) -> None:
        self.held: list[list[str]] = []  # [as written, as shown, flags: c code and co, t a term, f feminine]
        masked = PROTECT.sub(lambda m: self.hold(m.group(0), m.group(0), "c") if protected(m.group(0)) else m.group(0), text)
        low = re.sub(r"[- ]", "", text.lower())
        for term in terms:
            found = term.pattern(direction)
            if not found:
                continue
            regex, side = found
            first = re.split(r"[- ]+", term.french if side == "back" else term.source)[0].lower()
            if first not in low:
                continue
            masked = self._term(masked, term, regex, side, direction)
        self.text = masked

    def _term(self, text: str, term: Term, regex: str, side: str, direction: str) -> str:
        def hold(match: re.Match[str]) -> str:
            surface = match.group(0)
            value = surface
            if side == "fixed":
                english = re.sub(r"[- ]", "", term.source.lower())
                many = re.sub(r"[- ]", "", surface.lower()) != english and "exact" not in term.flags
                value = _cased(term.plural if many else term.french, surface)
            elif side == "back":
                many = surface.lower() == term.plural.lower() and term.plural != term.french
                value = _cased(term.source + ("s" if many else ""), surface)
            return self.hold(surface, value, "tf" if "f" in term.flags and direction == "en2fr" else "t")

        cased = 0 if term.source != term.source.lower() and side != "back" else re.I
        if "name" in term.flags and re.fullmatch(r"[a-z]+", term.source) and not _hunspell([term.source], "en_US"):
            before = "|".join(f"(?<={word})" for word in NAME_AFTER)
            after = "|".join(word.strip() for word in NAME_AFTER)
            regex = f"(?:{before}){regex}|{regex}(?= (?:{after})\\b)"
        return re.sub(r"(?<![\w-])(?:" + regex + r")(?![\w-])", hold, text, flags=cased)

    def hold(self, surface: str, value: str, flags: str) -> str:
        self.held.append([surface, value, flags])
        return f"XQ{len(self.held) - 1}"

def restore(text: str, held: list[list[str]]) -> str:
    return HOLDER.sub(lambda m: held[int(m.group(1))][1] if int(m.group(1)) < len(held) else m.group(0), text)

def original(text: str, held: list[list[str]]) -> str:
    return HOLDER.sub(lambda m: held[int(m.group(1))][0] if int(m.group(1)) < len(held) else m.group(0), text)

def intact(sentence: str, result: str) -> bool:
    """Every mark of the sentence in the result, once, unchanged."""
    return sorted(HOLDER.findall(result)) == sorted(HOLDER.findall(sentence)) and result.count("XQ") == sentence.count("XQ")

def broken(result: str, sentence: str) -> bool:
    """An elision with nothing to elide ("en l' sont ?"): never French, the engine lost words of the sentence."""
    return bool(ELIDED.search(result)) and not ELIDED.search(sentence)

def agree(text: str, held: list[list[str]]) -> str:
    """The article before a feminine term (the engine only saw a mark: it writes the masculine)."""
    def article(match: re.Match[str]) -> str:
        word, mark, number = match.group(1), match.group(2), int(match.group(3))
        if number >= len(held) or "f" not in held[number][2]:
            return match.group(0)
        low = word.lower()
        if held[number][1][:1].lower() in "aeiouéè" and low in ("le", "la"):
            return _cased("l'", word) + mark
        return _cased(ARTICLES.get(low, low), word) + " " + mark

    return re.sub(r"(?<![\w'])(le|la|un|du|au)\s+(XQ(\d+))", article, text, flags=re.I)

def _word(word: str) -> str:
    return r"(?<![\w-])" + re.escape(word) + r"(?![\w-])"

def repair(result: str, sentence: str, held: list[list[str]], renderings: dict[str, str]) -> str | None:
    """A translation made without marks: each term put right (renderings: how the engine writes one alone).
    None when a span or a term is still missing or changed."""
    needed: dict[tuple[str, str], int] = {}
    for number in HOLDER.findall(sentence):
        surface, value, flags = held[int(number)]
        needed[(surface, value)] = needed.get((surface, value), 0) + 1
    for (surface, value), count in sorted(needed.items(), key=lambda item: len(item[0][0]), reverse=True):
        code = "c" in held[[h[0] for h in held].index(surface)][2]
        for wrong in (surface, renderings.get(surface, "").rstrip(".")):
            if not code and wrong and wrong.lower() != value.lower() and len(re.findall(_word(value), result, re.I)) < count:
                result = re.sub(_word(wrong), lambda _m, v=value: v, result, flags=re.I)
        if code:
            if result.count(value) < count:
                return None
        elif len(re.findall(_word(value), result, re.I)) < count:
            return None
    return result

# ===== Cache =====
def _db() -> sqlite3.Connection:
    CACHE.parent.mkdir(parents=True, exist_ok=True)
    db = sqlite3.connect(CACHE, timeout=60)
    db.execute("CREATE TABLE IF NOT EXISTS seg (key TEXT PRIMARY KEY, out TEXT)")
    return db

# ===== Translator =====
class Translator:
    def __init__(self, direction: str, engine: str = DEFAULT_ENGINE, raw: bool = False, cache: bool = True) -> None:
        src, tgt = direction[:2], direction[3:]
        self.direction, self.raw, self.engine_name = direction, raw, engine
        self.engine = make(engine, src, tgt)
        self.terms = glossary()
        self.db = _db() if cache else None
        self.stats = {"segments": 0, "cached": 0, "fallback": 0, "kept": 0, "said": 0, "broken": 0}

    def _segments(self, segments: list[str]) -> list[str]:
        """Translate plain segments (cache first)."""
        keys = [hashlib.sha1(f"{VERSION}|{self.engine_name}|{self.direction}|{s}".encode()).hexdigest() for s in segments]
        out: list[str | None] = [None] * len(segments)
        if self.db:
            for i, key in enumerate(keys):
                row = self.db.execute("SELECT out FROM seg WHERE key = ?", (key,)).fetchone()
                if row:
                    out[i] = row[0]
                    self.stats["cached"] += 1
        todo = [i for i, value in enumerate(out) if value is None]
        for i, value in zip(todo, self.engine.translate([segments[i] for i in todo])):
            out[i] = value
            if self.db:
                self.db.execute("INSERT OR REPLACE INTO seg VALUES (?, ?)", (keys[i], value))
        if self.db:
            self.db.commit()
        self.stats["segments"] += len(segments)
        return [value or "" for value in out]

    def _line(self, line: str, held: list[list[str]]) -> str:
        """One masked line, sentence by sentence, put back. A sentence that lost, doubled or changed a mark is
        translated again without them and repaired, else kept in its own words: never a broken word; one that came
        out broken: in its own words too."""
        sentences = [s for s in SENTENCE.split(line) if s]
        todo = [s for s in sentences if LETTERS.search(HOLDER.sub("", s))]
        done = dict(zip(todo, self._segments(todo)))
        out = []
        for sentence in sentences:
            said = self._sentence(sentence, done.get(sentence, sentence), held)
            if sentence in done:
                self.stats["said"] += 1
                if self.direction == "en2fr" and broken(said, original(sentence, held)):
                    self.stats["broken"] += 1
                    said = original(sentence, held)
            out.append(said)
        return " ".join(out)

    def _sentence(self, sentence: str, result: str, held: list[list[str]]) -> str:
        """A sentence put back from its translation, repaired when a mark of it did not come out whole."""
        if intact(sentence, result):
            return restore(agree(result, held), held)
        self.stats["fallback"] += 1
        spans = [held[int(n)] for n in HOLDER.findall(sentence)]
        words = sorted({surface for surface, _, flags in spans if "c" not in flags})
        plain, *alone = self._segments([original(sentence, held), *words])
        fixed = repair(plain, sentence, held, dict(zip(words, alone)))
        if fixed is None:
            self.stats["kept"] += 1
            fixed = original(sentence, held)
        return fixed

    def translate(self, text: str) -> str:
        if self.raw:
            lines = text.split("\n")
            todo = [line for line in lines if LETTERS.search(line)]
            done = dict(zip(todo, self._segments(todo)))
            return "\n".join(done.get(line, line) for line in lines)
        if self.direction == "fr2en":
            text = normalize_fr(text, [word for term in self.terms for word in (term.source, term.french, term.plural) if word])
        masked = Masked(text, self.direction, self.terms)
        said, failed = self.stats["said"], self.stats["broken"]
        out_lines = []
        for line in masked.text.split("\n"):
            head, body = MARK.match(line).groups()  # type: ignore[union-attr]
            if not body.lstrip().startswith("|") and LETTERS.search(HOLDER.sub("", body)):
                body = self._line(body, masked.held)
            else:
                body = original(body, masked.held) if body.lstrip().startswith("|") else restore(body, masked.held)
            out_lines.append(head + body)
        if self.stats["broken"] > failed and self.stats["broken"] - failed == self.stats["said"] - said:
            return ""  # nothing of it came out: failed (the model tries when set, else the original stays)
        return "\n".join(out_lines)

# ===== Model engine =====
def mask(direction: str, texts: list[str]) -> list[dict[str, object]]:
    terms = glossary()
    out = []
    for text in texts:
        masked = Masked(text, direction, terms)
        out.append({"text": masked.text, "held": masked.held})
    return out

def unmask(items: list[dict]) -> list[str | None]:
    """The model's translations put back: null when a mark (raw: a term or a span) was lost or changed."""
    out: list[str | None] = []
    for item in items:
        held, result = item["held"], item["result"]
        every = " ".join(f"XQ{i}" for i in range(len(held)))
        if item.get("raw"):
            out.append(repair(result, every, held, {}))
        else:
            out.append(restore(agree(result, held), held) if intact(every, result) else None)
    return out

# ===== Engines =====
class Engine:
    """A CTranslate2 model with its SentencePiece models, for one direction (src -> tgt)."""

    def __init__(self, name: str, src: str, tgt: str, threads: int = THREADS) -> None:
        self.name, self.src, self.tgt = name, src, tgt
        self.family = name.split("-")[0]
        root = self.root()
        model_dir = root / "model" if (root / "model").is_dir() else root
        import ctranslate2  # pyright: ignore[reportMissingImports]
        import sentencepiece  # pyright: ignore[reportMissingImports]
        self.translator = ctranslate2.Translator(str(model_dir), device="cpu", compute_type="int8",
                                                 intra_threads=threads, inter_threads=1)
        if self.family == "opus":
            self.sp_src = sentencepiece.SentencePieceProcessor(model_file=str(root / "source.spm"))
            self.sp_tgt = sentencepiece.SentencePieceProcessor(model_file=str(root / "target.spm"))
        else:
            spm = root / ("sentencepiece.bpe.model" if self.family == "nllb" else "sentencepiece.model")
            self.sp_src = self.sp_tgt = sentencepiece.SentencePieceProcessor(model_file=str(spm))

    def root(self) -> pathlib.Path:
        if self.family == "nllb":
            return MODELS / self.name
        return MODELS / f"{self.name}-{self.src}-{self.tgt}"

    def encode(self, text: str) -> list[str]:
        pieces = self.sp_src.encode(text, out_type=str)
        if self.family == "nllb":
            return [NLLB_CODES[self.src]] + pieces + ["</s>"]
        if self.family == "opus":
            return pieces + ["</s>"]
        return pieces

    def translate(self, segments: list[str], beam: int = 2) -> list[str]:
        if not segments:
            return []
        batch = [self.encode(s) for s in segments]
        prefix = [[NLLB_CODES[self.tgt]] for _ in batch] if self.family == "nllb" else None
        results = self.translator.translate_batch(batch, target_prefix=prefix, beam_size=beam, max_batch_size=16,
                                                  max_decoding_length=512, repetition_penalty=1.1)
        out = []
        for result in results:
            tokens = result.hypotheses[0]
            if self.family == "nllb" and tokens and tokens[0] == NLLB_CODES[self.tgt]:
                tokens = tokens[1:]
            if self.family == "argos":
                out.append("".join(tokens).replace("\u2581", " ").strip())
            else:
                out.append(self.sp_tgt.decode(tokens))
        return out

class BergamotEngine:
    """The Firefox Translations engine through bergamot_bridge.py (its wheel needs Python 3.10)."""

    def __init__(self, src: str, tgt: str, threads: int = THREADS) -> None:
        self.name, self.src, self.tgt = "bergamot", src, tgt
        self.proc = subprocess.Popen([str(PYTHON310), str(BRIDGE), "bridge", str(MODELS / f"bergamot-{src}-{tgt}"), str(threads)],
                                     stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        assert self.proc.stdout and self.proc.stdout.readline().strip() == "ready"

    def translate(self, segments: list[str], beam: int = 1) -> list[str]:
        if not segments:
            return []
        assert self.proc.stdin and self.proc.stdout
        self.proc.stdin.write(json.dumps(segments, ensure_ascii=False) + "\n")
        self.proc.stdin.flush()
        return json.loads(self.proc.stdout.readline())

    def close(self) -> None:
        if self.proc.stdin:
            self.proc.stdin.close()
        self.proc.wait(timeout=30)

def make(name: str, src: str, tgt: str, threads: int = THREADS) -> "Engine | BergamotEngine":
    return BergamotEngine(src, tgt, threads) if name == "bergamot" else Engine(name, src, tgt, threads)

def available() -> list[str]:
    """The engine names whose models are installed (both directions)."""
    names = []
    for name in ("opus-base", "opus-big", "argos"):
        if (MODELS / f"{name}-fr-en").is_dir() and (MODELS / f"{name}-en-fr").is_dir():
            names.append(name)
    if (MODELS / "nllb-600m").is_dir():
        names.append("nllb-600m")
    if PYTHON310.exists() and (MODELS / "bergamot-fr-en").is_dir() and (MODELS / "bergamot-en-fr").is_dir():
        names.append("bergamot")
    return names

# ===== Bergamot bridge =====
def bridge(model_dir: str, threads: int) -> int:
    import bergamot  # the wheel of venv310
    service = bergamot.Service(bergamot.ServiceConfig(numWorkers=threads, logLevel="off"))
    model = service.modelFromConfigPath(model_dir + "/config.yml")
    options = bergamot.ResponseOptions(alignment=False, qualityScores=False, HTML=False)
    sys.stdout.write("ready\n")
    sys.stdout.flush()
    for line in sys.stdin:
        responses = service.translate(model, bergamot.VectorString(json.loads(line)), options)
        sys.stdout.write(json.dumps([r.target.text for r in responses], ensure_ascii=False) + "\n")
        sys.stdout.flush()
    return 0

# ===== Main =====
def main() -> int:
    if len(sys.argv) >= 2 and sys.argv[1] == "check":
        sys.stdout.write(json.dumps({"engines": available(), "mt": str(MT)}) + "\n")
        return 0
    if len(sys.argv) >= 3 and sys.argv[1] == "bridge":
        return bridge(sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else THREADS)
    if len(sys.argv) >= 5 and sys.argv[1] in ("mask", "unmask"):
        items = json.loads(pathlib.Path(sys.argv[3]).read_text())
        done = mask(sys.argv[2], items) if sys.argv[1] == "mask" else unmask(items)
        pathlib.Path(sys.argv[4]).write_text(json.dumps(done, ensure_ascii=False))
        return 0
    if len(sys.argv) >= 5 and sys.argv[1] == "batch":
        direction, source, target = sys.argv[2], sys.argv[3], sys.argv[4]
        engine = sys.argv[5] if len(sys.argv) > 5 else DEFAULT_ENGINE
        texts = json.loads(pathlib.Path(source).read_text())
        translator = Translator(direction, engine)
        out = [translator.translate(text) for text in texts]
        if hasattr(translator.engine, "close"):
            translator.engine.close()  # type: ignore[union-attr]
        pathlib.Path(target).write_text(json.dumps(out, ensure_ascii=False))
        return 0
    sys.stderr.write(__doc__ or "")
    return 2

if __name__ == "__main__":
    sys.exit(main())

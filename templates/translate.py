#!/usr/bin/env python3
"""
translate.py - the local translator of xcluster's translated view (display only: what the models read is never changed).
Vendored from the xlate.py pipeline of the language-cost study (2026-12-15): French normalizer, protection of code, paths,
identifiers, numbers and glossary terms (placeholders), Markdown-aware segmentation, a local engine (Bergamot, OPUS-MT,
Argos, NLLB), placeholders restored; tables kept as they are. Cached in <mt>/cache.db.
  translate.py check                                         the engines installed (JSON)
  translate.py batch en2fr|fr2en <in.json> <out.json> [engine]  a JSON list of texts -> a JSON list of translations
  translate.py bridge <model dir> [threads]                   the Bergamot engine as a process (its wheel needs Python 3.10)
XCLUSTER_MT_DIR: the folder with models/, venv/ (CTranslate2) and venv310/ (Bergamot). Written out and run by xcluster.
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
DEFAULT_ENGINE = "bergamot"
VOCABULARY = pathlib.Path(os.environ.get("XCLUSTER_CONFIG_DIR", str(pathlib.Path.home() / ".config" / "xcluster"))) / "vocabulary.txt"

DEFAULT_ENGINE = "bergamot"
TAG = {"en2fr": " · traduit auto", "fr2en": " · auto-translated"}
KEEP_TERMS = ["Claude Code", "Claude", "Opus", "Sonnet", "Haiku", "Fable", "xcluster", "xstyle", "libutils", "rtk",
              "skill", "skills", "worktree", "commit", "push", "pull request", "PR", "CI", "CD", "venv", "token",
              "tokens", "prompt", "prompts", "build", "debug", "release", "README", "CHANGELOG", "PDF", "Markdown",
              "QCM", "MCP", "API", "GitHub", "CMake", "GTest", "sudo", "dnf", "zsh", "bash", "Python", "C++"]
TERMS = {
    "fr2en": {"session globale": "global session", "sous-session": "sub-session", "sous-sessions": "sub-sessions",
              "dépôt": "repository", "tâche de fond": "background task", "mise à jour": "update"},
    "en2fr": {"global session": "session globale", "sub-session": "sous-session", "sub-sessions": "sous-sessions",
              "background task": "tâche de fond", "repository": "dépôt"},
}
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
]), re.S)
MARK = re.compile(r"^(\s*(?:#{1,6} |[-*+] |\d+[.)] |> )?)(.*)$")
SENTENCE = re.compile(r"(?<=[.!?;])\s+(?=[\"'(\[A-ZÀ-ÖØ-Þ0-9])")
LETTERS = re.compile(r"[A-Za-zÀ-ÿ]")
HOLDER = re.compile(r"XQ(\d+)")
WORD_GROUP = re.compile(r"[^\W\d_]+(?:/[^\W\d_]+)+")

# ===== Glossary =====
def keep_terms() -> list[str]:
    terms = list(KEEP_TERMS)
    if VOCABULARY.exists():
        for line in VOCABULARY.read_text(errors="ignore").splitlines():
            name = line.split("=", 1)[0].strip()
            if name and not name.startswith("#"):
                terms.append(name)
    return sorted(set(terms), key=len, reverse=True)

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

class Masked:
    """A text with its protected spans replaced by XQn placeholders (restored after translation)."""

    def __init__(self, text: str, direction: str, keep: list[str]) -> None:
        self.values: list[str] = []
        masked = PROTECT.sub(lambda m: self.hold(m.group(0)) if protected(m.group(0)) else m.group(0), text)
        for term in keep:
            masked = re.sub(r"(?<![\w-])" + re.escape(term) + r"(?![\w-])", lambda m: self.hold(m.group(0)), masked)
        for source, target in TERMS[direction].items():
            masked = re.sub(r"(?<![\w-])" + re.escape(source) + r"(?![\w-])", lambda _m, t=target: self.hold(t),
                            masked, flags=re.I)
        self.text = masked

    def hold(self, value: str) -> str:
        self.values.append(value)
        return f"XQ{len(self.values) - 1}"

    def restore(self, text: str) -> str:
        return HOLDER.sub(lambda m: self.values[int(m.group(1))] if int(m.group(1)) < len(self.values) else "", text)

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
        self.keep = keep_terms()
        self.db = _db() if cache else None
        self.stats = {"segments": 0, "cached": 0, "fallback": 0, "lost": 0}

    def _segments(self, segments: list[str]) -> list[str]:
        """Translate plain segments (cache first)."""
        keys = [hashlib.sha1(f"{self.engine_name}|{self.direction}|{s}".encode()).hexdigest() for s in segments]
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

    def _line(self, masked: str) -> str:
        """One masked line: sentences translated; a sentence that lost a placeholder is done again by pieces."""
        sentences = [s for s in SENTENCE.split(masked) if s]
        todo = [s for s in sentences if LETTERS.search(HOLDER.sub("", s))]
        done = dict(zip(todo, self._segments(todo)))
        out = []
        for sentence in sentences:
            result = done.get(sentence, sentence)
            if sorted(HOLDER.findall(result)) != sorted(HOLDER.findall(sentence)):
                self.stats["fallback"] += 1
                pieces = re.split(r"(XQ\d+)", sentence)
                plain = [p for p in pieces if p.strip() and not HOLDER.fullmatch(p) and LETTERS.search(p)]
                mapped = dict(zip(plain, self._segments(plain)))
                result = "".join(mapped.get(p, p) if not HOLDER.fullmatch(p) else p for p in pieces)
            out.append(result)
        return " ".join(out)

    def translate(self, text: str) -> str:
        if self.raw:
            lines = text.split("\n")
            todo = [line for line in lines if LETTERS.search(line)]
            done = dict(zip(todo, self._segments(todo)))
            return "\n".join(done.get(line, line) for line in lines)
        if self.direction == "fr2en":
            text = normalize_fr(text, self.keep)
        masked = Masked(text, self.direction, self.keep)
        out_lines = []
        for line in masked.text.split("\n"):
            head, body = MARK.match(line).groups()  # type: ignore[union-attr]
            if body.lstrip().startswith("|"):
                pass  # a row of a table: kept as it is
            elif LETTERS.search(HOLDER.sub("", body)):
                body = self._line(body)
            out_lines.append(head + body)
        result = masked.restore("\n".join(out_lines))
        self.stats["lost"] += sum(value not in result for value in masked.values if value.strip())
        return result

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

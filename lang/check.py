"""Checks the language files (lang/<language>.txt, how they are written: lang/README.md) against the texts in the code.

  python lang/check.py [--src <folder or file> ...] [--lang <folder>] [--more <folder> ...]
      every text a player reads (found in the C++ code by the ways listed at Texts() below) has an entry in every file,
      or it is counted as missing (allowed: the game shows English there); no entry without a text in the code, the same
      places for values in both, no entry twice. Ends with 1 for anything but missing ones.
  ... --missing <language>     prints the missing ones as entries to fill in
  ... --glued                  prints the texts that are only a piece of a sentence (they start or end with a space)
  ... --longest <language>     the texts that got longest against the English

--src: where the code is (default: src beside this folder). --more: further code whose texts may stand in these files
(the games' own settings pages): theirs count as known and as missing too. Stdlib only.
"""
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
TOKEN = re.compile(r'''//[^\n]*|/\*.*?\*/|R"(?P<d>[^()\\\s]*)\((?P<raw>.*?)\)(?P=d)"|(?:u8|L|u|U)?"(?P<s>(?:[^"\\\n]|\\.)*)"'''
                   r'''|'(?:[^'\\\n]|\\.)+'|[A-Za-z_][A-Za-z_0-9]*|\d[\w.']*|\s+|::|->|.''', re.S)
ESCAPES = {"n": 10, "t": 9, "r": 13, "0": 0, '"': 34, "'": 39, "\\": 92, "?": 63}
# printf's places and fmt's.
PLACE = re.compile(r"%(?:%|[-+ #0]*\d*(?:\.\d+)?(?:hh|h|ll|l|z|j|t)?[a-zA-Z])|\{[^{}]*\}")


def literal(body):
    out, i = bytearray(), 0
    while i < len(body):
        c = body[i]
        if c != "\\":
            out += c.encode("utf-8")
            i += 1
        elif body[i + 1] == "x":
            m = re.compile(r"[0-9A-Fa-f]+").match(body, i + 2)
            out.append(int(m.group(0), 16) & 255)
            i = m.end()
        else:
            out.append(ESCAPES.get(body[i + 1], ord(body[i + 1])))
            i += 2
    return out.decode("utf-8", "replace")


# What takes a text in both languages, and how many arguments stand before the English one.
CALLS = {"Tr": 0, "tr": 0, "PostPortalToast": 0, "SettingsPage": 0, "Line": 0, "Pick": 1, "With": 0, "add": 1, "Parts": 1, "tell": 2}


class Str(str):
    line = 0


def tokens(source):
    """The code's tokens without comments; string literals that stand next to each other are one Str."""
    out, line = [], 1
    for m in TOKEN.finditer(source):
        t = m.group(0)
        start, line = line, line + t.count("\n")
        if t.isspace() or t.startswith("//") or t.startswith("/*"):
            continue
        text = m.group("raw") if m.group("raw") is not None else literal(m.group("s")) if m.group("s") is not None else None
        if text is None:
            out.append(t)
        elif out and isinstance(out[-1], Str):
            joined = Str(out[-1] + text)
            joined.line = out[-1].line
            out[-1] = joined
        else:
            s = Str(text)
            s.line = start
            out.append(s)
    return out


def arguments(toks, at):
    """What stands between the bracket at `at` and its end, split at its own commas."""
    depth, args, arg = 0, [], []
    for i in range(at, len(toks)):
        t = toks[i]
        if not isinstance(t, Str):
            if t in "([{":
                depth += 1
                if depth == 1:
                    continue
            elif t in ")]}":
                depth -= 1
                if depth == 0:
                    if arg:
                        args.append(arg)
                    return args
            elif t == "," and depth == 1:
                args.append(arg)
                arg = []
                continue
        arg.append(t)
    return args


def alone(arg):
    return arg[0] if len(arg) == 1 and isinstance(arg[0], Str) else None


def texts(path):
    """(English, German or None, line) of every text for players in one file:
      Tr("en", "de"), Pick(german, "en", "de"), T("en"), and the others of CALLS; Line kName{"en", "de"}, With({"en", "de"}, ..)
      a table = {{.., "en", "de", ..}, ..} behind a comment line `// texts: 2 with 3` (the English column and the German one,
      counted from 0; `// texts: 1, 2` for English ones alone);
      `// texts: "Magic", "Earth"` names texts that come from elsewhere, `// texts: Outcome` a type that works like Line
      Setting name{"cvar", "en", "de", "help en", "help de", {{"value", "en", "de"}, ...}}, SettingsPage, SettingOption
      x.en = "..", x.help_en = "..", with the German in the same way right after it
      kEnglish[] = {...} and kGerman[] = {...}, row by row"""
    source = path.read_text(encoding="utf-8", errors="replace")
    toks, found = tokens(source), []

    def add(en, de=None):
        if en is not None and re.search(r"[^\W\d_]", PLACE.sub("", en)):
            found.append((str(en), None if de is None else str(de), en.line))

    # A setting or an option in a settings page's code: {"cvar", "en", "de", "help en", "help de", ...}, {"value", "en", "de"}.
    def row(args):
        if len(args) >= 3 and all(alone(a) is not None for a in args[:3]):
            add(alone(args[1]), alone(args[2]))
            if len(args) >= 5:
                for s, d in zip([s for s in args[3] if isinstance(s, Str)], [s for s in args[4] if isinstance(s, Str)]):
                    add(s, d)

    i, english, page = 0, None, bool(re.search(r"\bSetting\b", source))
    while i < len(toks):
        t = toks[i]
        nxt = toks[i + 1] if i + 1 < len(toks) else ""
        named = 1 if nxt in ("(", "{") and not isinstance(nxt, Str) else 2
        opens = i + named < len(toks) and not isinstance(toks[i + named], Str) and toks[i + named] in "({"
        if isinstance(t, Str) or not opens:
            pass
        elif t in CALLS and (t != "add" or "run_way_text" in path.name):
            args = arguments(toks, i + named)[CALLS[t]:]
            # With({"en", "de"}, ...): the pair in its own brackets.
            if args and args[0] and args[0][0] == "{" and not isinstance(args[0][0], Str):
                args = arguments(args[0], 0)
            # With(Tr("en", "de"), ..): the inner call is seen by itself.
            if args and args[0] and args[0][0] in CALLS and not isinstance(args[0][0], Str):
                args = []
            # Tr(a ? "x" : "y", a ? "X" : "Y"): each English with its German.
            if len(args) >= 2:
                one, two = ([s for s in a if isinstance(s, Str)] for a in args[:2])
                for k, s in enumerate(one):
                    add(s, two[k] if len(one) == len(two) else None)
        elif t == "T" and named == 1 and nxt == "(":
            args = arguments(toks, i + 1)
            for s in (args[0] if args and "german" not in args[0] else []):
                if isinstance(s, Str):
                    add(s, alone(args[1]) if len(args) > 1 else None)
        if page and t == "{" and not isinstance(t, Str) and isinstance(nxt, Str):
            row(arguments(toks, i))
        if t in ("en", "help_en", "confirm_en") and not isinstance(t, Str) and nxt in ("=", "+") and i and toks[i - 1] == ".":
            j = i + 2 + (nxt == "+")
            while j < len(toks) and (isinstance(toks[j], Str) or toks[j] != ";"):
                if isinstance(toks[j], Str):
                    add(toks[j])
                j += 1
        if t == "kEnglish" and nxt == "[":
            english = arguments(toks, toks.index("{", i))
        elif t == "kGerman" and nxt == "[" and english:
            for en, de in zip(english, arguments(toks, toks.index("{", i))):
                add(alone(en), alone(de))
            english = None
        i += 1
    # Tables of our own rows: the comment says which columns hold the two texts.
    for m in re.finditer(r'// texts: ("[^\n]*")', source):
        for word in tokens(m.group(1)):
            if isinstance(word, Str):
                add(word)
    # `// texts: Name`: Name works as Line does in this file.
    for m in re.finditer(r"// texts: ([A-Za-z]\w*)\s", source):
        for one in re.finditer(r"\b%s \w+(\{[^;]*\});" % m.group(1), source):
            pair = arguments(tokens(one.group(1)), 0)
            add(alone(pair[0]), alone(pair[1]))
    for m in re.finditer(r"// texts: ([\d, ]+?)(?: with (\d+))? *\n", source):
        table = tokens(source[m.end():])
        start = next(k for k, t in enumerate(table) if t == "=" and not isinstance(t, Str)) + 1
        for cells in arguments(table, start):
            args = arguments(cells, 0) if cells and cells[0] == "{" else []
            for column in map(int, m.group(1).split(",")):
                if len(args) > column:
                    german = int(m.group(2)) if m.group(2) else -1
                    add(alone(args[column]), alone(args[german]) if 0 <= german < len(args) else None)
    return found


def places(text):
    return [p for p in PLACE.findall(text) if p != "%%"]


def same_places(english, text):
    """As texts.cpp SamePlaces: "12 % of the picture" may become "12 % de l'image"."""
    one, other = places(english), places(text)
    loose = lambda p: p.startswith("% ")
    return ([p for p in one if not loose(p)] == [p for p in other if not loose(p)]
            and (any(map(loose, one)) or not any(map(loose, other))))


def read_language(path):
    """The entries of a language file: [(where, English, German or None, translation, line)], and what is wrong with it."""
    entries, wrong, where, code = [], [], "", None
    unescape = lambda s: re.sub(r"\\(.)", lambda m: "\n" if m.group(1) == "n" else m.group(1), s)
    en = de = None
    at = 0
    raw = path.read_bytes()
    if raw.startswith(b"\xef\xbb\xbf"):
        raw = raw[3:]
    for n, line in enumerate(raw.decode("utf-8").splitlines(), 1):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("["):
            where = line.strip("[]")
            continue
        m = re.match(r"([a-z]{2}):\s*(.*)$", line)
        if not m:
            wrong.append(f"{path.name}:{n}: not a line of an entry: {line[:60]}")
        elif m.group(1) == "en":
            if en is not None:
                wrong.append(f"{path.name}:{at}: no translation line for: {en[:60]}")
            en, de, at = unescape(m.group(2)), None, n
        elif m.group(1) == "de" and code != "de" and en is not None:
            de = unescape(m.group(2))
        else:
            code = m.group(1)
            if en is None:
                wrong.append(f"{path.name}:{n}: a translation without its English line")
                continue
            entries.append((where, en, de, unescape(m.group(2)), at))
            en = de = None
    return entries, wrong


def sources(paths):
    for p in map(pathlib.Path, paths):
        yield from ([p] if p.is_file() else sorted(q for q in p.rglob("*") if q.suffix in (".cpp", ".h")))


def escape(text):
    return text.replace("\\", "\\\\").replace("\n", "\\n")


def main(argv):
    options = {"--src": [], "--more": [], "--lang": [], "--missing": [], "--longest": []}
    glued, key = False, None
    for a in argv:
        if a == "--glued":
            glued = True
        elif a in options:
            key = a
        elif key:
            options[key].append(a)
        else:
            print(__doc__)
            return 2
    folder = pathlib.Path(options["--lang"][0]) if options["--lang"] else HERE
    whole = {en for path in folder.glob("*.txt") for _, en, _, _, _ in read_language(path)[0]}
    known, order = {}, []  # trimmed English -> {trimmed German or None}
    for path in sources((options["--src"] or [HERE.parent / "src"]) + options["--more"]):
        for en, de, line in texts(path):
            if glued and en != en.strip():
                print(f"{path.name}:{line}: {en!r}")
            # A text of several lines stands in the file as a whole or, as texts.cpp looks it up then, line by line.
            pairs = [(en, de)]
            if "\n" in en.strip() and en.strip() not in whole:
                lines, german = en.split("\n"), (de or "").split("\n")
                pairs = list(zip(lines, german if len(lines) == len(german) else [None] * len(lines)))
            for one, other in pairs:
                one = one.strip()
                if not re.search(r"[^\W\d_]", PLACE.sub("", one)):
                    continue
                if one not in known:
                    known[one] = set()
                    order.append((path.name, one))
                known[one].add(other.strip() if other is not None else None)
    if glued:
        return 0
    bad = 0
    for path in sorted(folder.glob("*.txt")):
        entries, wrong = read_language(path)
        have = {}
        for where, en, de, to, line in entries:
            if (en, de) in have:
                wrong.append(f"{path.name}:{line}: twice: {en[:70]}")
            have[(en, de)] = to
            if en not in known:
                wrong.append(f"{path.name}:{line}: not in the code any more: {en[:70]}")
            elif de is not None and de not in known[en]:
                wrong.append(f"{path.name}:{line}: the code has another German text beside it: {en[:50]} / {de[:50]}")
            if to and not same_places(en, to):
                wrong.append(f"{path.name}:{line}: the places for values differ: {places(en)} and {places(to)}: {en[:60]}")
        done = {en for (en, de), to in have.items() if to}
        missing = [(where, en) for where, en in order if en not in done]
        print(f"{path.name}: {len(known) - len(missing)} of {len(known)} texts, {len(missing)} missing (they stay English)")
        for w in wrong:
            print("  " + w)
        bad += len(wrong)
        if path.stem in options["--longest"]:
            for (en, de), to in sorted(have.items(), key=lambda e: len(e[0][0]) - len(e[1]))[:40]:
                print(f"  {len(en)} -> {len(to)}: {to}")
        if path.stem in options["--missing"]:
            last = None
            for where, en in missing:
                if where != last:
                    print(f"\n[{where}]")
                    last = where
                print("en: " + escape(en))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main(sys.argv[1:]))

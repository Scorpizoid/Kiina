#!/usr/bin/env python3
# make_flashcards.py
# Pick N Chinese words and write KIINA.TSV for the Kiina flashcard app.
#
# Output (UTF-8, tab-separated):   hanzi <TAB> numbered-pinyin <TAB> gloss
# '#' comment lines are ignored by the app.
#
# Needs CC-CEDICT "cedict_ts.u8" (see news2reader.py header for the download).
# Optional: pip install pypinyin   (pinyin for --from words not in CEDICT).
#
# Usage:
#   python make_flashcards.py                     # 10 random 2-4 char words
#   python make_flashcards.py --count 15
#   python make_flashcards.py --from hsk4.txt     # random picks from a word list
#   python make_flashcards.py --any               # skip the quality filter
#   options: --cedict --out --minlen --maxlen --seed --history --source
#
# --from FILE : plain text, one entry per line; the first whitespace/comma/tab
#   field on each line is taken as the hanzi (so HSK CSV/word lists work).
# --history FILE : newline list of hanzi already shown; picks avoid them and the
#   chosen words are appended (so consecutive mornings don't repeat).

import argparse
import datetime
import io
import os
import random
import re
import sys

CEDICT_RE = re.compile(r"^\S+\s+(\S+)\s+\[([^\]]*)\]\s+/(.*)/\s*$")
HAN_RE = re.compile(r"^[㐀-鿿]+$")
SKIP_SENSE = ("surname ", "variant of", "old variant", "erhua variant",
              "see ", "see also", "abbr. for", "also written")
SKIP_SUBSTR = ("(place in", "(county", "(city in", "(prefecture", "(district",
               "CL:", "Taiwan pr.")


def ascii_clean(s):
    for a, b in (("‘", "'"), ("’", "'"), ("“", '"'),
                 ("”", '"'), ("–", "-"), ("—", "-"),
                 ("…", "..."), (" ", " ")):
        s = s.replace(a, b)
    s = "".join(c for c in s if 0x20 <= ord(c) < 0x7f)
    return re.sub(r"\s+", " ", s).strip()


def norm_pinyin(bracket):
    return bracket.replace("u:", "v").replace("U:", "V").lower().strip()


def pick_gloss(glosses):
    """First sense that isn't a surname / cross-reference / measure-word note."""
    senses = [g.strip() for g in glosses.split("/") if g.strip()]
    for g in senses:
        low = g.lower()
        if any(low.startswith(s) for s in SKIP_SENSE):
            continue
        if any(x in g for x in SKIP_SUBSTR):
            continue
        return ascii_clean(g)[:60]
    return ascii_clean(senses[0])[:60] if senses else ""


def fallback_pinyin(word):
    try:
        from pypinyin import lazy_pinyin, Style
        return " ".join(lazy_pinyin(word, style=Style.TONE3,
                                    neutral_tone_with_five=True))
    except Exception:
        return ""


def load_cedict(path):
    entries = []
    by_simp = {}
    with io.open(path, "r", encoding="utf-8") as fh:
        for line in fh:
            if line.startswith("#") or not line.strip():
                continue
            m = CEDICT_RE.match(line)
            if not m:
                continue
            simp, pin, glosses = m.groups()
            pin = norm_pinyin(pin)
            gloss = pick_gloss(glosses)
            entries.append((simp, pin, gloss))
            # keep the first entry, but let a "real" gloss replace a surname one
            old = by_simp.get(simp)
            if old is None or (old[1].lower().startswith("surname")
                               and not gloss.lower().startswith("surname")):
                by_simp[simp] = (pin, gloss)
    return entries, by_simp


def is_good(simp, pin, gloss, minlen, maxlen):
    if not (minlen <= len(simp) <= maxlen):
        return False
    if not HAN_RE.match(simp):
        return False
    if not pin or not gloss:
        return False
    if gloss[0].isupper() and " " not in gloss and len(gloss) > 3:
        return False                        # bare proper noun ("Beijing")
    if any(gloss.lower().startswith(s) for s in SKIP_SENSE):
        return False
    return True


def load_history(path):
    if not path or not os.path.exists(path):
        return set()
    with io.open(path, "r", encoding="utf-8") as fh:
        return set(x.strip() for x in fh if x.strip())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--count", type=int, default=10)
    ap.add_argument("--cedict", default="cedict_ts.u8")
    ap.add_argument("--out", default="KIINA.TSV")
    ap.add_argument("--from", dest="wordlist", default=None)
    ap.add_argument("--random", action="store_true",
                    help="pick from all of CEDICT even if hsk34.txt is present")
    ap.add_argument("--minlen", type=int, default=2)
    ap.add_argument("--maxlen", type=int, default=4)
    ap.add_argument("--any", action="store_true")
    ap.add_argument("--seed", type=int, default=None)
    ap.add_argument("--history", default=None)
    ap.add_argument("--source", default=None)
    args = ap.parse_args()

    if args.seed is not None:
        random.seed(args.seed)

    # default to the bundled HSK 3+4 list if it's there and nothing else was asked
    if not args.wordlist and not args.random:
        here = os.path.join(os.path.dirname(os.path.abspath(__file__)), "hsk34.txt")
        if os.path.exists(here):
            args.wordlist = here
            sys.stderr.write("using %s (pass --random for whole-dictionary picks)\n"
                             % os.path.basename(here))

    try:
        entries, by_simp = load_cedict(args.cedict)
    except IOError:
        raise SystemExit("cannot open %s - download cedict_ts.u8 "
                         "(see news2reader.py header)" % args.cedict)
    if len(entries) < 1000:
        sys.stderr.write("WARNING: CEDICT has only %d entries - is cedict_ts.u8 "
                         "correct?\n" % len(entries))

    hist = load_history(args.history)

    if args.wordlist:
        cands, seen = [], set()
        with io.open(args.wordlist, "r", encoding="utf-8") as fh:
            for line in fh:
                line = line.strip()
                if not line or line.startswith("#"):
                    continue
                w = re.split(r"[\s,]", line, maxsplit=1)[0]
                if HAN_RE.match(w) and w not in seen:
                    seen.add(w)
                    cands.append(w)
        pool = [w for w in cands if w not in hist] or cands
        picks = random.sample(pool, min(args.count, len(pool)))
        rows = []
        for w in picks:
            pin, gloss = by_simp.get(w, ("", ""))
            rows.append((w, pin or fallback_pinyin(w), gloss))
    else:
        pool = entries if args.any else [
            e for e in entries
            if is_good(e[0], e[1], e[2], args.minlen, args.maxlen)]
        pool = [e for e in pool if e[0] not in hist] or pool
        rows = random.sample(pool, min(args.count, len(pool)))

    src = args.source or (os.path.basename(args.wordlist) if args.wordlist else "cedict")
    with io.open(args.out, "w", encoding="utf-8", newline="\n") as out:
        out.write("# generated by make_flashcards.py  %s  (%s)\n"
                  % (datetime.date.today().isoformat(), ascii_clean(str(src)) or "cedict"))
        for simp, pin, gloss in rows:
            out.write("%s\t%s\t%s\n" % (simp, pin, gloss))

    if args.history:
        with io.open(args.history, "a", encoding="utf-8", newline="\n") as h:
            for simp, _pin, _gloss in rows:
                h.write(simp + "\n")

    sys.stderr.write("wrote %s : %d cards\n" % (args.out, len(rows)))


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
# dictfix.py - look up CC-CEDICT entries and print a correction line for
# build_dict.py's --fixes.  Lets you hand-fix wrong tones / glosses entirely
# on the PC: browse the dictionary on the Nokia 9210, note the hanzi (or
# check "Muokattavat sanat"), then run this here - nothing moves off the device.
#
#   python dictfix.py 号                      # by hanzi
#   python dictfix.py haomd                   # by toneless pinyin (prefix)
#   python dictfix.py "day of the month"      # by English substring
#   python dictfix.py 号 --append fixes.tsv   # also append the template line
#
# Then open fixes.tsv, correct the tone digit / gloss on that line, and:
#   python build_dict.py                      # picks up fixes.tsv automatically
#   ... copy KIINA.DIC to the card.

import os
import re
import sys

try:                                    # so Chinese prints on the Windows console
    sys.stdout.reconfigure(encoding="utf-8")
except Exception:
    pass

CEDICT_RE = re.compile(r"^(\S+)\s+(\S+)\s+\[([^\]]*)\]\s+/(.*)/\s*$")
HAN_RE = re.compile(r"[㐀-鿿]")


def main():
    args = list(sys.argv[1:])
    cedict = "cedict_ts.u8"
    append = None
    if "--cedict" in args:
        k = args.index("--cedict"); cedict = args[k + 1]; del args[k:k + 2]
    if "--append" in args:
        k = args.index("--append"); append = args[k + 1]; del args[k:k + 2]
    if not args:
        sys.exit("usage: dictfix.py <hanzi | pinyin | english> [--append fixes.tsv]")

    q = " ".join(args)
    ql = q.lower()
    qkey = re.sub(r"[^a-z]", "", ql)
    mode = ("han" if HAN_RE.search(q)
            else "pinyin" if qkey and " " not in q and qkey == ql
            else "english")

    entries = []
    for line in open(cedict, encoding="utf-8"):
        if line.startswith("#"):
            continue
        m = CEDICT_RE.match(line)
        if not m:
            continue
        trad, simp, pin, gloss = m.groups()
        pnum = pin.replace("u:", "v").replace("U:", "V").lower().strip()
        if mode == "han":
            ok = (q == simp or q == trad)
        elif mode == "pinyin":
            ok = re.sub(r"[^a-z]", "", pnum).startswith(qkey)
        else:
            ok = ql in gloss.lower()
        if ok:
            entries.append((simp, pnum, gloss))

    if not entries:
        print("no %s match for %r" % (mode, q))
        return

    print("matches (%s):" % mode)
    for simp, pnum, gloss in entries[:25]:
        print("  %s   [%s]   %s" % (simp, pnum, gloss.replace("/", " / ")))

    simp, pnum, gloss = entries[0]
    short = "; ".join(g.strip() for g in gloss.split("/")[:2] if g.strip())
    tmpl = "%s\t%s\t%s" % (simp, pnum, short)
    print("\nfixes.tsv line (TAB-separated - correct the tone digit / gloss):")
    print("  " + tmpl)
    if append:
        with open(append, "a", encoding="utf-8", newline="\n") as f:
            f.write(tmpl + "\n")
        print("\nappended to " + append)


if __name__ == "__main__":
    main()

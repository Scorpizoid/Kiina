#!/usr/bin/env python3
# build_dict.py - CC-CEDICT (cedict_ts.u8) -> KIINA.DIC  (format v2)
#
# An on-disk binary dictionary the Nokia 9210 can BINARY-SEARCH without loading
# it into RAM. Two indexes:
#   * pinyin key index  - toneless lowercase pinyin ("zhongguo") -> record
#   * english word index - each gloss word -> a capped list of records
#
# Layout, little-endian, records + posting lists on even offsets (ARM9):
#   header 32 B : "KDIC", u16 ver=2, u16 keyLen=24, u32 count,
#                 u32 idxOff, u32 recOff, u32 engCount, u32 engIdxOff, u32 postOff
#   pinyin idx : count * (keyLen + 4), sorted by key
#                  char key[keyLen] (NUL-padded)   u32 recOff
#   records    : count entries, pinyin-key order, each padded to even length
#                  u16 hanUnits, u16 pinBytes, u16 engBytes
#                  hanzi UTF-16LE | pinyin ASCII | gloss ASCII
#   english idx: engCount * (engKeyLen(20) + 8), sorted by word
#                  char word[20] (NUL-padded)   u32 postOff   u32 postCount
#   postings   : concatenated lists of u32 record offsets (relevance order)
#
# Usage:  python build_dict.py [cedict_ts.u8] [KIINA.DIC] [--fixes FIXME.TSV]
#
# --fixes FIXME.TSV : words you marked on the device ("Merkkaa muokattavaksi")
#   and then corrected on the PC.  For each  simplified<TAB>pinyin<TAB>gloss
#   line, the matching CC-CEDICT entry's pinyin+gloss are replaced (and its
#   search key recomputed from the fixed pinyin); words not in CC-CEDICT are
#   added.  Rebuild and copy KIINA.DIC back to the card.

import collections
import os
import re
import struct
import sys

KEYLEN = 24
ENGKEY = 20
MAX_KEY = 40
MAX_GLOSS = 72
MAX_POST = 120

STOP = set((
    "a an the to of and or in on at for with by as is be it its it's that this "
    "these those from into onto out off up down not no do does did done sth sb "
    "one used ie eg etc via per vs him her his she he you your our their they "
    "was were are am been being have has had will would can could may might"
).split())


def ascii_clean(s):
    s = re.sub(r"\s*CL:\S+", "", s)          # drop measure-word notes
    s = re.sub(r"\|?\[[^\]]*\]", "", s)       # drop [pinyin] / trad|simp refs
    for a, b in (("‘", "'"), ("’", "'"), ("“", '"'),
                 ("”", '"'), ("–", "-"), ("—", "-"),
                 ("…", "..."), (" ", " ")):
        s = s.replace(a, b)
    s = "".join(c for c in s if 32 <= ord(c) < 127)
    s = re.sub(r"\s+", " ", s).strip()
    return s.strip(" ;")


def load_fixes(path):
    """FIXME.TSV -> {simplified: (pinyin, gloss)}  (marked on-device, corrected here)"""
    fixes = {}
    if not path:
        return fixes
    for line in open(path, encoding="utf-8"):
        line = line.rstrip("\r\n")
        if not line or line.startswith("#"):
            continue
        parts = line.split("\t")
        if len(parts) >= 3 and parts[0]:
            fixes[parts[0]] = (parts[1].strip(),
                               ascii_clean(parts[2])[:MAX_GLOSS])
    return fixes


def main():
    args = list(sys.argv[1:])
    fixes_path = None
    if "--fixes" in args:
        k = args.index("--fixes")
        fixes_path = args[k + 1]
        del args[k:k + 2]
    src = args[0] if len(args) > 0 else "cedict_ts.u8"
    out = args[1] if len(args) > 1 else "KIINA.DIC"

    # use a fixes.tsv sitting next to this script unless told otherwise
    if fixes_path is None:
        here = os.path.join(os.path.dirname(os.path.abspath(__file__)), "fixes.tsv")
        if os.path.exists(here):
            fixes_path = here
            sys.stderr.write("using %s\n" % here)
    fixes = load_fixes(fixes_path)
    applied = set()
    rx = re.compile(r"^\S+\s+(\S+)\s+\[([^\]]*)\]\s+/(.*)/\s*$")

    rows = []
    seen = set()
    for line in open(src, encoding="utf-8"):
        if line.startswith("#"):
            continue
        m = rx.match(line)
        if not m:
            continue
        simp, pin, gl = m.groups()
        pin = pin.replace("u:", "v").replace("U:", "V").strip()
        key = re.sub(r"[^a-z]", "", pin.lower())
        if not key or len(key) > MAX_KEY:
            continue
        gloss = ascii_clean("; ".join(s.strip()
                            for s in gl.split("/")[:2] if s.strip()))[:MAX_GLOSS]
        if simp in fixes:
            fpin, fgloss = fixes[simp]
            if fpin:
                pin = fpin
                key = re.sub(r"[^a-z]", "", fpin.lower())   # fixed tones/spelling
            if fgloss:
                gloss = fgloss
            applied.add(simp)
        if not gloss or not key:
            continue
        d = (key, simp)
        if d in seen:
            continue
        seen.add(d)
        rows.append((key, simp, pin, gloss))

    # fixes for words not in CC-CEDICT become new entries
    for simp, (fpin, fgloss) in fixes.items():
        if simp in applied or not fpin:
            continue
        key = re.sub(r"[^a-z]", "", fpin.lower())
        if key and (key, simp) not in seen:
            seen.add((key, simp))
            rows.append((key, simp, fpin, fgloss or "?"))

    rows.sort(key=lambda r: r[0])
    count = len(rows)

    idx_off = 32
    rec_off = idx_off + count * (KEYLEN + 4)

    blobs = []
    offs = []
    pos = rec_off
    for _k, han, pin, gloss in rows:
        hb = han.encode("utf-16-le")
        pb = pin.encode("ascii", "replace")
        eb = gloss.encode("ascii", "replace")
        blob = struct.pack("<HHH", len(hb) // 2, len(pb), len(eb)) + hb + pb + eb
        if len(blob) & 1:
            blob += b"\0"
        offs.append(pos)
        blobs.append(blob)
        pos += len(blob)

    eng_idx_off = pos

    # english inverted index: word -> [(score, gloss_len, rec_off), ...]
    # score 0 = the word is exactly one sense, 1 = gloss begins with the word,
    # 2 = the word just appears somewhere; ties broken by shorter gloss.
    def score_word(w, gl):
        if w in [p.strip() for p in gl.split(";")]:
            return 0
        if re.match(re.escape(w) + r"\b", gl):
            return 1
        return 2

    post = collections.defaultdict(list)
    for ri, (_k, _h, _p, gloss) in enumerate(rows):
        gl = gloss.lower()
        for w in set(re.findall(r"[a-z]+", gl)):
            if 3 <= len(w) <= ENGKEY and w not in STOP:
                post[w].append((score_word(w, gl), len(gloss), offs[ri]))

    engwords = sorted(post)
    eng_count = len(engwords)
    post_off = eng_idx_off + eng_count * (ENGKEY + 8)

    post_blob = bytearray()
    eng_index = []
    for w in engwords:
        lst = sorted(post[w])[:MAX_POST]        # (score, gloss_len, rec_off)
        o = post_off + len(post_blob)
        for _score, _gl, ro in lst:
            post_blob += struct.pack("<I", ro)
        eng_index.append((w, o, len(lst)))

    with open(out, "wb") as f:
        f.write(b"KDIC")
        f.write(struct.pack("<HHIIIIII", 2, KEYLEN, count, idx_off, rec_off,
                            eng_count, eng_idx_off, post_off))
        for (key, _h, _p, _g), o in zip(rows, offs):
            kb = key.encode("ascii")[:KEYLEN]
            f.write(kb + b"\0" * (KEYLEN - len(kb)))
            f.write(struct.pack("<I", o))
        for blob in blobs:
            f.write(blob)
        for w, o, n in eng_index:
            wb = w.encode("ascii")[:ENGKEY]
            f.write(wb + b"\0" * (ENGKEY - len(wb)))
            f.write(struct.pack("<II", o, n))
        f.write(post_blob)

    total = post_off + len(post_blob)
    sys.stderr.write("wrote %s : %d entries, %d english words, %.1f MB\n"
                     % (out, count, eng_count, total / 1048576.0))


if __name__ == "__main__":
    main()

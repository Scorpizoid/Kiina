#!/usr/bin/env python3
# news2reader.py
# Fetch one Chinese news article, segment it into words, attach pinyin + gloss
# from CC-CEDICT, and write ARTICLE.TSV for the Kiina reader on the Nokia 9210.
#
# Output (UTF-8, tab-separated, one token per line, reading order):
#     #title  <TAB> headline
#     #date   <TAB> 2026-08-31
#     #source <TAB> label
#     <hanzi> <TAB> numbered-pinyin <TAB> gloss      ... a word
#     <hanzi> <TAB>                 <TAB>             ... punctuation
#     a line that is just  U+00B6  (¶)               ... paragraph break
#
# Requirements
#   * Python 3.7+ (stdlib only for fetching / RSS / HTML).
#   * CC-CEDICT text file "cedict_ts.u8":
#       https://www.mdbg.net/chinese/dictionary?page=cc-cedict
#     (download the .zip, unzip -> cedict_ts.u8, put it next to this script
#      or pass --cedict PATH)
#   * Recommended:  pip install jieba      (good word segmentation)
#                   pip install pypinyin   (pinyin for words missing from CEDICT)
#     Without jieba a greedy CC-CEDICT longest-match segmenter is used.
#
# Usage
#   python news2reader.py                     # try the built-in feeds, newest item
#   python news2reader.py --feed https://..   # a specific RSS/Atom feed
#   python news2reader.py --url  https://..   # a specific article page
#   python news2reader.py --text file.txt     # a local UTF-8 text file
#   options: --cedict --out --maxchars --source
#
# Run every morning (Windows Task Scheduler, or cron):
#   python C:\...\Kiina\news2reader.py --out E:\ARTICLE.TSV
# then copy ARTICLE.TSV to the 9210 (\System\Apps\Kiina\) and "Reload article".

import argparse
import datetime
import html
import io
import re
import sys
import urllib.request
import xml.etree.ElementTree as ET
from html.parser import HTMLParser
from urllib.parse import quote

# Simplified-Chinese news feeds, tried in order until one yields an article.
DEFAULT_FEEDS = [
    "https://rss.dw.com/rdf/rss-chi-all",              # Deutsche Welle 中文
    "https://feeds.bbci.co.uk/zhongwen/simp/rss.xml",  # BBC 中文
    "https://www.rfi.fr/cn/rss",                       # RFI 中文
    "https://www.zaobao.com/realtime/china/rss.xml",   # 联合早报 中国
]

CJK_RE = re.compile(r"[\u3400-\u9fff]")
CJK_PUNCT = set("，。！？；：、（）《》【】「」『』…—·“”‘’〈〉．")
ASCII_PUNCT = set(",.!?;:()[]{}\"'`-–—/|")
PARA_MARK = "\u00b6"

JUNK_HINTS = ("点击", "訂閱", "订阅", "相关内容", "相關內容", "相关新闻", "更多相关",
              "版权", "版權", "Copyright", "请使用", "請使用", "分享至", "图像来源",
              "圖像來源", "图片来源", "视频加注文字", "跳过", "Skip", "广告")


# ---------------------------------------------------------------------------
# fetching

def fetch(url):
    # feed <link> values sometimes contain raw non-ASCII; percent-encode them
    # without disturbing URL delimiters or existing %XX escapes.
    url = quote(url, safe=":/?#[]@!$&'()*+,;=%~")
    req = urllib.request.Request(url, headers={
        "User-Agent": "Mozilla/5.0 (news2reader)",
        "Accept-Encoding": "identity",
        "Accept-Language": "zh-CN,zh;q=0.9",
    })
    with urllib.request.urlopen(req, timeout=30) as r:
        raw = r.read()
        ctype = r.headers.get("Content-Type", "")
    m = re.search(r"charset=([\w-]+)", ctype, re.I)
    for enc in ([m.group(1)] if m else []) + ["utf-8", "gb18030"]:
        try:
            return raw.decode(enc)
        except (LookupError, UnicodeDecodeError):
            continue
    return raw.decode("utf-8", "replace")


def _local(tag):
    return tag.rsplit("}", 1)[-1]


def first_feed_item(feed_xml):
    """Return (title, link, inline_html) for the newest RSS/RDF/Atom entry, or None."""
    root = ET.fromstring(feed_xml)
    entry = None
    for el in root.iter():
        if _local(el.tag) in ("item", "entry"):
            entry = el
            break
    if entry is None:
        return None

    title = link = inline = ""
    for ch in entry:
        name = _local(ch.tag)
        if name == "title" and ch.text and not title:
            title = ch.text.strip()
        elif name == "link":
            if ch.get("href"):
                link = ch.get("href").strip()
            elif ch.text and ch.text.strip():
                link = ch.text.strip()
        elif name in ("encoded", "content") and ch.text and len(ch.text) > len(inline):
            inline = ch.text
        elif name in ("description", "summary") and ch.text and not inline:
            inline = ch.text
    return title, link, inline


class ParagraphExtractor(HTMLParser):
    """Collect text inside <p> tags, skipping <script>/<style>/<figure>."""
    SKIP = ("script", "style", "noscript", "figure", "figcaption", "aside")

    def __init__(self):
        super().__init__()
        self._p = 0
        self._skip = 0
        self._buf = []
        self.paras = []

    def handle_starttag(self, tag, attrs):
        if tag in self.SKIP:
            self._skip += 1
        elif tag == "p":
            self._p += 1
            self._buf = []
        elif tag == "br" and self._p:
            self._buf.append("\n")

    def handle_endtag(self, tag):
        if tag in self.SKIP and self._skip:
            self._skip -= 1
        elif tag == "p" and self._p:
            self._p -= 1
            t = "".join(self._buf).strip()
            if t:
                self.paras.append(t)
            self._buf = []

    def handle_data(self, data):
        if not self._skip and self._p:
            self._buf.append(data)


def paragraphs_from_html(page_html):
    p = ParagraphExtractor()
    try:
        p.feed(page_html)
    except Exception:
        pass
    return [html.unescape(x) for x in p.paras]


def clean_paragraphs(paras, maxchars):
    """Normalise, drop chrome, cap total length, return a list of paragraphs."""
    out = []
    total = 0
    prev = None
    for para in paras:
        para = re.sub(r"\s+", "", para)
        if len(para) < 12:
            continue
        if len(CJK_RE.findall(para)) < 6:
            continue
        if any(h in para for h in JUNK_HINTS):
            continue
        if para == prev:
            continue
        prev = para
        if total + len(para) > maxchars:
            room = maxchars - total
            cut = para[:room]
            ends = list(re.finditer(r"[。！？…”]", cut))
            if ends:
                cut = cut[:ends[-1].end()]
            if len(CJK_RE.findall(cut)) >= 6:
                out.append(cut)
            break
        out.append(para)
        total += len(para)
    return out


# ---------------------------------------------------------------------------
# CC-CEDICT

def ascii_clean(s):
    s = (s.replace("\u2018", "'").replace("\u2019", "'")
           .replace("\u201c", '"').replace("\u201d", '"')
           .replace("\u2013", "-").replace("\u2014", "-")
           .replace("\u2026", "...").replace("\u00a0", " "))
    s = "".join(c for c in s if 0x20 <= ord(c) < 0x7f)
    return re.sub(r"\s+", " ", s).strip()


def load_cedict(path):
    """simplified -> (numbered_pinyin, short_gloss)"""
    d = {}
    rx = re.compile(r"^\S+\s+(\S+)\s+\[([^\]]*)\]\s+/(.*)/\s*$")
    with io.open(path, "r", encoding="utf-8") as fh:
        for line in fh:
            if line.startswith("#") or not line.strip():
                continue
            m = rx.match(line)
            if not m:
                continue
            simp, pin, glosses = m.groups()
            if simp in d:
                continue
            pin = pin.replace("u:", "v").replace("U:", "V").lower().strip()
            gloss = ascii_clean(glosses.split("/")[0])[:60]
            d[simp] = (pin, gloss)
    return d


# ---------------------------------------------------------------------------
# segmentation + lookup

def get_segmenter(cedict):
    try:
        import jieba
        jieba.setLogLevel(60)
        return lambda para: [t for t in jieba.cut(para) if t.strip()]
    except Exception:
        by_len = {}
        for w in cedict:
            by_len.setdefault(len(w), 1)
        maxlen = max(by_len) if by_len else 1

        def greedy(para):
            out, i, n = [], 0, len(para)
            while i < n:
                hit = None
                for L in range(min(maxlen, n - i), 1, -1):
                    if para[i:i + L] in cedict:
                        hit = para[i:i + L]
                        break
                out.append(hit or para[i])
                i += len(hit) if hit else 1
            return out
        return greedy


def pinyin_for(word, cedict):
    if word in cedict and cedict[word][0]:
        return cedict[word][0]
    parts = [cedict[c][0] for c in word if c in cedict and cedict[c][0]]
    if parts:
        return " ".join(parts)
    try:
        from pypinyin import lazy_pinyin, Style
        return " ".join(lazy_pinyin(word, style=Style.TONE3,
                                    neutral_tone_with_five=True))
    except Exception:
        return ""


def gloss_for(word, cedict):
    if word in cedict and cedict[word][1]:
        return cedict[word][1]
    for c in word:
        if c in cedict and cedict[c][1]:
            return cedict[c][1]
    return ""


# ---------------------------------------------------------------------------

def get_article(args):
    """Return (title, source_label, [paragraphs])."""
    if args.text:
        with io.open(args.text, "r", encoding="utf-8") as fh:
            body = fh.read()
        paras = clean_paragraphs(re.split(r"\n+", body), args.maxchars)
        return (args.title or "(local text)"), (args.source or args.text), paras

    if args.url:
        sys.stderr.write("fetching article %s\n" % args.url)
        paras = clean_paragraphs(paragraphs_from_html(fetch(args.url)), args.maxchars)
        return (args.title or args.url), (args.source or "web"), paras

    feeds = [args.feed] if args.feed else DEFAULT_FEEDS
    for feed in feeds:
        try:
            sys.stderr.write("feed: %s\n" % feed)
            item = first_feed_item(fetch(feed))
            if not item:
                sys.stderr.write("  no items\n")
                continue
            title, link, inline = item
            paras = []
            if link:
                try:
                    paras = clean_paragraphs(
                        paragraphs_from_html(fetch(link)), args.maxchars)
                except Exception as e:
                    sys.stderr.write("  article fetch failed: %s\n" % e)
            if len(CJK_RE.findall("".join(paras))) < 40 and inline:
                sys.stderr.write("  thin scrape; using feed content\n")
                stripped = re.sub(r"<[^>]+>", "\n", html.unescape(inline))
                paras = clean_paragraphs(re.split(r"\n+", stripped), args.maxchars)
            if paras:
                label = args.source or re.sub(r"^https?://(www\.)?", "", feed).split("/")[0]
                return (args.title or title or "(untitled)"), label, paras
            sys.stderr.write("  nothing usable\n")
        except Exception as e:
            sys.stderr.write("  feed failed: %s\n" % e)
    raise SystemExit("no feed produced an article; try --url or --text")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--feed", default=None)
    ap.add_argument("--url", default=None)
    ap.add_argument("--text", default=None)
    ap.add_argument("--title", default=None)
    ap.add_argument("--cedict", default="cedict_ts.u8")
    ap.add_argument("--out", default="ARTICLE.TSV")
    ap.add_argument("--maxchars", type=int, default=1200)
    ap.add_argument("--source", default=None)
    args = ap.parse_args()

    title, source, paras = get_article(args)
    if not paras:
        raise SystemExit("no Chinese text extracted")

    # make the headline the first paragraph so its words are selectable too
    if title and CJK_RE.search(title):
        paras = [title.strip()] + paras

    sys.stderr.write("loading CEDICT %s\n" % args.cedict)
    try:
        cedict = load_cedict(args.cedict)
    except IOError:
        raise SystemExit("cannot open %s - download cedict_ts.u8 (see header) "
                         "or pass --cedict PATH" % args.cedict)
    if len(cedict) < 1000:
        sys.stderr.write("WARNING: CEDICT has only %d entries; readings will be "
                         "poor and (without jieba) text falls back to per-character.\n"
                         % len(cedict))
    segment = get_segmenter(cedict)

    words = puncts = 0
    with io.open(args.out, "w", encoding="utf-8", newline="\n") as out:
        out.write("#title\t%s\n" % title.strip())
        out.write("#date\t%s\n" % datetime.date.today().isoformat())
        out.write("#source\t%s\n" % (ascii_clean(source) or "web"))
        for pi, para in enumerate(paras):
            if pi:
                out.write(PARA_MARK + "\n")
            for tok in segment(para):
                tok = tok.strip()
                if not tok:
                    continue
                if all((c in CJK_PUNCT or c in ASCII_PUNCT) for c in tok):
                    out.write("%s\t\t\n" % tok)
                    puncts += 1
                else:
                    out.write("%s\t%s\t%s\n"
                              % (tok, pinyin_for(tok, cedict), gloss_for(tok, cedict)))
                    words += 1

    sys.stderr.write("wrote %s : %d words, %d punctuation, %d paragraphs\n"
                     % (args.out, words, puncts, len(paras)))


if __name__ == "__main__":
    main()

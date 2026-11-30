#!/usr/bin/env python3
# dicteditor.pyw - Windows GUI for searching CC-CEDICT and maintaining the
# Kiina dictionary corrections (fixes.tsv), then rebuilding KIINA.DIC.
#
# Nothing has to come off the Nokia 9210: browse the dictionary on the device
# (or its "Muokattavat sanat" list), then fix entries here.
#
# Needs only Python 3.7+ (tkinter ships with it).  Put this next to
# cedict_ts.u8 and build_dict.py.  Double-click to run.

import os
import re
import subprocess
import sys
import threading
import tkinter as tk
from tkinter import ttk, messagebox

HERE = os.path.dirname(os.path.abspath(__file__))
CEDICT = os.path.join(HERE, "cedict_ts.u8")
FIXES = os.path.join(HERE, "fixes.tsv")
BUILDER = os.path.join(HERE, "build_dict.py")

CEDICT_RE = re.compile(r"^(\S+)\s+(\S+)\s+\[([^\]]*)\]\s+/(.*)/\s*$")
HAN_RE = re.compile(r"[\u3400-\u9fff]")
CJK_FONT = ("Microsoft YaHei UI", 11)
MAX_ROWS = 250


def norm_pin(pin):
    return pin.replace("u:", "v").replace("U:", "V").lower().strip()


def toneless(s):
    return re.sub(r"[^a-z]", "", s.lower())


def tone_match(rec_pin, q):
    """rec_pin like 'Zhong1 guo2', q like 'hao3' / 'zhongguo' / 'zhongguo2'."""
    rp = [c for c in rec_pin.lower() if c.isalpha() or c in "12345"]
    qi = 0
    for c in rp:
        if qi >= len(q):
            break
        qc = q[qi]
        if c.isdigit() and not qc.isdigit():
            continue            # record tone the query didn't specify
        if qc != c:
            return False
        qi += 1
    return qi == len(q)


def first_senses(gloss, n=2):
    return "; ".join(g.strip() for g in gloss.split("/")[:n] if g.strip())


class App:
    def __init__(self, root):
        self.root = root
        root.title("Kiina - sanakirjan muokkaus")
        root.geometry("980x620")
        self.rows = []          # (simp, pin, gloss_raw, gloss_lower, tlkey)
        self.overrides = {}     # simp -> (pin, gloss)   (insertion-ordered)
        self.shown = []         # rows currently in the results tree
        self._after = None

        self._build_ui()
        self._load_cedict()
        self._load_fixes()
        self.query.focus_set()

    # ---- ui -------------------------------------------------------------
    def _build_ui(self):
        top = ttk.Frame(self.root, padding=8)
        top.pack(fill="x")
        ttk.Label(top, text="Haku:").pack(side="left")
        self.query = ttk.Entry(top, font=CJK_FONT)
        self.query.pack(side="left", fill="x", expand=True, padx=6)
        self.query.bind("<KeyRelease>", self._queue_search)
        self.query.bind("<Return>", lambda e: self._search())
        self.mode = ttk.Combobox(top, width=13, state="readonly",
                                 values=["Automaattinen", "Hanzi", "Pinyin", "Englanti"])
        self.mode.current(0)
        self.mode.pack(side="left")
        self.mode.bind("<<ComboboxSelected>>", lambda e: self._search())

        mid = ttk.Panedwindow(self.root, orient="horizontal")
        mid.pack(fill="both", expand=True, padx=8)

        # results
        left = ttk.Frame(mid)
        cols = ("han", "pin", "gloss")
        self.tree = ttk.Treeview(left, columns=cols, show="headings", height=16)
        for c, w, t in (("han", 90, "Hanzi"), ("pin", 150, "Pinyin"),
                        ("gloss", 430, "Selitys")):
            self.tree.heading(c, text=t)
            self.tree.column(c, width=w, anchor="w")
        self.tree.tag_configure("ovr", background="#e7f0ff")
        sb = ttk.Scrollbar(left, orient="vertical", command=self.tree.yview)
        self.tree.configure(yscrollcommand=sb.set)
        self.tree.pack(side="left", fill="both", expand=True)
        sb.pack(side="left", fill="y")
        self.tree.bind("<<TreeviewSelect>>", self._on_pick)
        try:
            ttk.Style().configure("Treeview", font=CJK_FONT, rowheight=24)
        except tk.TclError:
            pass
        mid.add(left, weight=3)

        # current fixes
        right = ttk.Frame(mid)
        ttk.Label(right, text="Korjaukset (fixes.tsv):").pack(anchor="w")
        self.fixtree = ttk.Treeview(right, columns=("han", "pin", "gloss"),
                                    show="headings", height=16)
        for c, w, t in (("han", 70, "Hanzi"), ("pin", 110, "Pinyin"),
                        ("gloss", 180, "Selitys")):
            self.fixtree.heading(c, text=t)
            self.fixtree.column(c, width=w, anchor="w")
        self.fixtree.pack(fill="both", expand=True)
        self.fixtree.bind("<<TreeviewSelect>>", self._on_pick_fix)
        ttk.Button(right, text="Poista valittu korjaus",
                   command=self._delete_fix).pack(fill="x", pady=(4, 0))
        mid.add(right, weight=2)

        # editor
        ed = ttk.LabelFrame(self.root, text="Muokkaa", padding=8)
        ed.pack(fill="x", padx=8, pady=6)
        ttk.Label(ed, text="Hanzi:").grid(row=0, column=0, sticky="e")
        self.e_han = ttk.Label(ed, text="", font=CJK_FONT, width=12)
        self.e_han.grid(row=0, column=1, sticky="w", padx=6)
        ttk.Label(ed, text="Pinyin:").grid(row=0, column=2, sticky="e")
        self.e_pin = ttk.Entry(ed, font=CJK_FONT, width=24)
        self.e_pin.grid(row=0, column=3, sticky="w", padx=6)
        ttk.Label(ed, text="Selitys:").grid(row=1, column=0, sticky="e", pady=(6, 0))
        self.e_gloss = ttk.Entry(ed, font=CJK_FONT)
        self.e_gloss.grid(row=1, column=1, columnspan=3, sticky="we", padx=6, pady=(6, 0))
        ed.columnconfigure(3, weight=1)
        ttk.Button(ed, text="Tallenna korjaus", command=self._save_fix)\
            .grid(row=0, column=4, rowspan=2, padx=10)

        bot = ttk.Frame(self.root, padding=(8, 0, 8, 8))
        bot.pack(fill="x")
        self.build_btn = ttk.Button(bot, text="Rakenna KIINA.DIC",
                                    command=self._build_dic)
        self.build_btn.pack(side="left")
        self.status = ttk.Label(bot, text="")
        self.status.pack(side="left", padx=12)

    # ---- data --------------------------------------------------------
    def _load_cedict(self):
        if not os.path.exists(CEDICT):
            messagebox.showerror("Kiina", "cedict_ts.u8 ei loydy kansiosta:\n" + HERE)
            self.status.config(text="cedict_ts.u8 puuttuu")
            return
        self.status.config(text="Ladataan CC-CEDICT...")
        self.root.update_idletasks()
        n = 0
        for line in open(CEDICT, encoding="utf-8"):
            if line.startswith("#"):
                continue
            m = CEDICT_RE.match(line)
            if not m:
                continue
            _t, simp, pin, gloss = m.groups()
            pin = norm_pin(pin)
            self.rows.append((simp, pin, gloss, gloss.lower(),
                              re.sub(r"[^a-z]", "", pin)))
            n += 1
        self.status.config(text="%d sanaa ladattu" % n)

    def _load_fixes(self):
        self.overrides.clear()
        if os.path.exists(FIXES):
            for line in open(FIXES, encoding="utf-8"):
                line = line.rstrip("\r\n")
                if not line or line.startswith("#"):
                    continue
                p = line.split("\t")
                if len(p) >= 3 and p[0]:
                    self.overrides[p[0]] = (p[1].strip(), p[2].strip())
        self._refresh_fixlist()

    def _save_fixes_file(self):
        with open(FIXES, "w", encoding="utf-8", newline="\n") as f:
            f.write("# fixes.tsv - Kiina dictionary corrections "
                    "(hanzi<TAB>pinyin<TAB>gloss)\n")
            for simp, (pin, gloss) in self.overrides.items():
                f.write("%s\t%s\t%s\n" % (simp, pin, gloss))

    # ---- search ----------------------------------------------------
    def _queue_search(self, _evt):
        if self._after:
            self.root.after_cancel(self._after)
        self._after = self.root.after(250, self._search)

    def _decide_mode(self, q):
        sel = self.mode.get()
        if sel == "Hanzi":
            return "han"
        if sel == "Pinyin":
            return "pin"
        if sel == "Englanti":
            return "eng"
        if HAN_RE.search(q):
            return "han"
        if q and all(c in "abcdefghijklmnopqrstuvwxyz12345 '" for c in q.lower()):
            return "pin"
        return "eng"

    def _search(self):
        self._after = None
        q = self.query.get().strip()
        self.tree.delete(*self.tree.get_children())
        self.shown = []
        if not q or not self.rows:
            return
        mode = self._decide_mode(q)
        ql = q.lower()
        qkey = re.sub(r"[^a-z0-9]", "", ql)
        qletters = re.sub(r"[^a-z]", "", ql)

        hits = []
        if mode == "han":
            for r in self.rows:
                if r[0] == q:
                    hits.append((0, r))
        elif mode == "pin":
            for r in self.rows:
                if r[4].startswith(qletters) and tone_match(r[1], qkey):
                    hits.append((len(r[1]), r))
        else:
            for r in self.rows:
                gl = r[3]
                if ql in gl:
                    senses = [s.strip() for s in gl.split("/")]
                    score = 0 if ql in senses else (1 if gl.startswith(ql) else 2)
                    hits.append((score * 1000 + len(gl), r))
        hits.sort(key=lambda x: x[0])

        for _s, r in hits[:MAX_ROWS]:
            simp, pin, gloss = r[0], r[1], r[2]
            ovr = self.overrides.get(simp)
            disp_pin, disp_gloss = (ovr if ovr else (pin, first_senses(gloss)))
            iid = self.tree.insert("", "end",
                                   values=(simp, disp_pin, disp_gloss),
                                   tags=("ovr",) if ovr else ())
            self.shown.append((iid, simp, pin, gloss))
        self.status.config(text="%d osumaa" % len(hits))

    # ---- editing --------------------------------------------------
    def _load_editor(self, simp, pin, gloss):
        self.e_han.config(text=simp)
        ovr = self.overrides.get(simp)
        self.e_pin.delete(0, "end")
        self.e_gloss.delete(0, "end")
        if ovr:
            self.e_pin.insert(0, ovr[0])
            self.e_gloss.insert(0, ovr[1])
        else:
            self.e_pin.insert(0, pin)
            self.e_gloss.insert(0, first_senses(gloss))

    def _on_pick(self, _evt):
        sel = self.tree.selection()
        if not sel:
            return
        for iid, simp, pin, gloss in self.shown:
            if iid == sel[0]:
                self._load_editor(simp, pin, gloss)
                return

    def _on_pick_fix(self, _evt):
        sel = self.fixtree.selection()
        if not sel:
            return
        simp = self.fixtree.item(sel[0], "values")[0]
        if simp in self.overrides:
            pin, gloss = self.overrides[simp]
            self._load_editor(simp, pin, gloss)

    def _save_fix(self):
        simp = self.e_han.cget("text").strip()
        pin = self.e_pin.get().strip()
        gloss = self.e_gloss.get().strip()
        if not simp:
            return
        if not pin or not gloss:
            messagebox.showwarning("Kiina", "Pinyin ja selitys eivat voi olla tyhjia.")
            return
        self.overrides.pop(simp, None)
        self.overrides[simp] = (pin, gloss)   # move to end
        self._save_fixes_file()
        self._refresh_fixlist()
        self._search()
        self.status.config(text="Tallennettu: %s" % simp)

    def _delete_fix(self):
        sel = self.fixtree.selection()
        if not sel:
            return
        simp = self.fixtree.item(sel[0], "values")[0]
        if simp in self.overrides:
            del self.overrides[simp]
            self._save_fixes_file()
            self._refresh_fixlist()
            self._search()
            self.status.config(text="Poistettu: %s" % simp)

    def _refresh_fixlist(self):
        self.fixtree.delete(*self.fixtree.get_children())
        for simp, (pin, gloss) in self.overrides.items():
            self.fixtree.insert("", "end", values=(simp, pin, gloss))

    # ---- build ---------------------------------------------------
    def _build_dic(self):
        if not os.path.exists(BUILDER):
            messagebox.showerror("Kiina", "build_dict.py ei loydy.")
            return
        self.build_btn.config(state="disabled")
        self.status.config(text="Rakennetaan KIINA.DIC...")

        def work():
            try:
                r = subprocess.run([sys.executable, BUILDER], cwd=HERE,
                                   capture_output=True, text=True, timeout=600)
                out = (r.stderr or r.stdout or "").strip() or "valmis"
                rc = r.returncode
            except Exception as ex:                       # noqa: BLE001
                out, rc = str(ex), -1
            self.root.after(0, lambda: self._build_done(rc, out))

        threading.Thread(target=work, daemon=True).start()

    def _build_done(self, rc, out):
        self.build_btn.config(state="normal")
        self.status.config(text=out.splitlines()[-1] if out else "valmis")
        if rc == 0:
            messagebox.showinfo("Kiina", out + "\n\nKopioi KIINA.DIC kortille (D:\\).")
        else:
            messagebox.showerror("Kiina", "build_dict.py epaonnistui:\n\n" + out)


def main():
    root = tk.Tk()
    App(root)
    root.mainloop()


if __name__ == "__main__":
    main()

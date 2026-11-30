KIINA - HSK flashcards + Chinese reader for the Nokia 9210 (Series 80 v1.0)
=========================================================================

The app opens on a HOME screen: Prev/Next move the selection, Info opens it.
Return there any time with menu > Home or Backspace.  Modes: Flashcards
(Opettelukortit), Reader (Uutisartikkeli), Dictionary (Sanakirja).

FIXING DICTIONARY ENTRIES
  Spotted a wrong tone or gloss?  In the Reader (on the highlighted word) or
  Sanakirja (on the selected result), menu > "Merkkaa muokattavaksi" appends
  it to D:\FIXME.TSV (hanzi <TAB> current pinyin <TAB> current gloss).
  menu > "Muokattavat sanat" shows the collected list; the "Pyyhi" CBA
  removes the selected line.
  Nothing needs to come off the 9210.  Keep a fixes.tsv next to the scripts
  on the PC; browse the dictionary (or the on-device "Muokattavat sanat"
  list) to see what's wrong, then author each correction on the PC.

  GUI (easiest) - double-click  dicteditor.pyw  (needs cedict_ts.u8 next to
  it; tkinter ships with Python):
      * type in the Haku box - results update as you type
        (auto hanzi / pinyin+tone digits / English; or force it with the
        drop-down)
      * click a result -> its pinyin + gloss load into the Muokkaa fields
      * fix the tone digit / gloss, "Tallenna korjaus" -> writes/updates the
        line in fixes.tsv (one line per hanzi; blue rows already have a fix)
      * the right-hand list is the current fixes.tsv; select + "Poista
        valittu korjaus" to drop one
      * "Rakenna KIINA.DIC" runs build_dict.py; then copy KIINA.DIC to D:\

  CLI alternative -  dictfix.py  prints the current entry and a ready
  TAB-separated line:
      python dictfix.py 号 --append fixes.tsv     # by hanzi
      python dictfix.py haomd                     # by toneless pinyin
      python dictfix.py "day of the month"        # by English
  edit the tone digit / gloss on that line in fixes.tsv, then rebuild:
      python build_dict.py                        # auto-uses fixes.tsv
  Each fix replaces that hanzi's CC-CEDICT entry (search key recomputed from
  the corrected pinyin); words not in CC-CEDICT are added.  Copy KIINA.DIC
  to the card.  (The on-device FIXME.TSV is just your to-fix notepad - it
  never has to leave the phone.)

DICTIONARY (Sanakirja)
  Type and results update as you type:
    * pinyin ("zhongguo"); add tone digits to narrow it ("hao3" -> only hao3,
      "zhongguo2" works too - untyped syllable tones are wildcards)   (PY)
    * or plain English ("teacher", "difficult") -> Chinese             (EN)
  It tries pinyin first; if that finds nothing it falls back to an English
  word search. Up/Down scroll the hits, Backspace deletes / (empty) returns
  home, the Tyhjenna CBA clears the box.
  Reads KIINA.DIC in place - binary-searched on disk, never loaded into RAM.
  Build it once on the PC (needs cedict_ts.u8):
      python build_dict.py cedict_ts.u8 KIINA.DIC
  ~12 MB (v2: pinyin index + English inverted index). Copy it to the card
  ROOT (D:\KIINA.DIC) once; static, not part of the morning routine.

  CBA on Home:        Select   |          |           | Exit
  CBA in Flashcards:  Tarkista | Seuraava | Edellinen | Exit
  CBA in Reader:      Info     |          |           | Exit  (arrows move word by word)
  Backspace returns to Home from Flashcards or Reader.

  Home background: background.bmp (467x200, 24-bit) is compiled into Kiina.mbm
  by the .mmp (START BITMAP block) and blitted, scaled to the Home view.
  Replace background.bmp and rebuild to change it.

FLASHCARDS  (Opettelukortit) - a pinyin recall quiz
  Opening it shows a picker first: "HSK 3/4" (KIINA.TSV), "Tallennetut
  sanat" (SAVED.TSV - words you added from the reader), or "Aiemmat" (every
  card you've ever answered right - see HISTORY below).  Up/Down + Valitse.
  Picking HSK 3/4 or Tallennetut sanat starts the quiz; then only the big
  hanzi is shown - no pinyin.  Type the numbered pinyin
  (tones as digits, e.g. "huan2jing4" or "huan2 jing4"; case and spaces
  don't matter, 0 = neutral tone) and press Tarkista (Info):
    * right  -> "Oikein!", the pinyin + English are shown, and the card is
                removed from the round AND added to Aiemmat (see below) -
                for good, not just for this round.  Any key moves on.
    * wrong  -> "Vaarin - yrita uudelleen" and the correct pinyin ("Oikea:
                ...") so you can memorise it; the card stays and comes back
                later.  Keep going until every card is right ("Kaikki
                kortit oikein!").
  Cards already in Aiemmat are left out the next time a deck is loaded (fresh
  pick, "Lataa kortit", or reopening the picker) - once you know a word it
  stops coming up as a flashcard.  If every card in a file is already known,
  the picker says so ("Kaikki kortit/tallennetut sanat jo opittu (Aiemmat)")
  instead of starting an empty round.
    Left/Right or Up/Down = skip to another card (no penalty)
    Tarkista / Enter = check      Backspace = clear a char / (empty) picker
    + / - = zoom the hanzi
  "Lataa kortit" in the menu reloads the full deck and restarts the round.
  Deck files (UTF-8, tab-separated  hanzi <TAB> pinyin <TAB> gloss; '#'/blank
  lines ignored):
    KIINA.TSV  (HSK 3/4)      D:\ root, then \System\Apps\Kiina\
    SAVED.TSV  (saved words)  D:\SAVED.TSV, appended by the reader's "Lisaa sana"

HISTORY  (Aiemmat - inside Opettelukortit's picker)
  Every card you have EVER answered right in the quiz, forever - answering
  a card correctly appends it here (deduped by hanzi) the moment you get it,
  in addition to dropping it from the current round.  Nothing is ever
  auto-removed, so it builds into a permanent "words I've learned" list -
  and those words stop being asked as flashcards (see FLASHCARDS above).
  Same three columns as Sanakirja: hanzi | pinyin | gloss.  Up/Down scrolls,
  Backspace returns to the Opettelukortit picker (browse only - no quiz here).
  File: D:\AIEMMAT.TSV (fallback \System\Apps\Kiina\), UTF-8 tab-separated -
  same format as the other deck files, so it can be dropped straight into
  make_flashcards.py's --from if you ever want a deck of "things I already
  know" (e.g. for spaced review on a longer interval).

READER
  A Chinese text shown as characters only, one word highlighted. Move the
  highlight word by word; Info reveals that word's pinyin + gloss in the
  footer. The headline is the first paragraph (its words are selectable too);
  the word counter sits bottom-right.
    Left/Right = prev/next word     Up/Down = page scroll
    Info / Enter / Space = show / hide the reading
    "Lisaa sana" (2nd CBA button) = append the highlighted word to
      D:\SAVED.TSV  (deduped) - shows up under Flashcards > Tallennetut sanat
    menu: Reload article
  Article file: ARTICLE.TSV  -  UTF-8, tab-separated, one token per line in
  reading order:
      #title   <TAB> headline           (metadata; kept for reference only -
                                         the headline is also emitted as the
                                         first paragraph of word tokens)
      #date    <TAB> 2026-08-31
      #source  <TAB> label
      <hanzi>  <TAB> pinyin <TAB> gloss   a word
      <hanzi>  <TAB>        <TAB>          punctuation (no pinyin)
      a line containing only U+00B6  =  paragraph break

  File locations, searched in this order:
      D:\KIINA.TSV   D:\ARTICLE.TSV                 (card root - the morning drop)
      C:\System\Apps\Kiina\   D:\System\Apps\Kiina\   Z:\System\Apps\Kiina\
  So: copy the two files to the MMC card's root each morning and use
  menu > "Reload cards" / "Reload article".


BUILDING A DECK
  make_flashcards.py  -  pick N words and write KIINA.TSV (needs cedict_ts.u8):
      python make_flashcards.py                    # 10 words from hsk34.txt
      python make_flashcards.py --count 15
      python make_flashcards.py --random           # 10 random 2-4 char CEDICT words
      python make_flashcards.py --from other.txt   # a different word list
      options: --cedict --out --minlen --maxlen --seed --history --source --any
    hsk34.txt (bundled) = HSK 3.0 (2021) levels 3 + 4, ~1955 words, one per line.
      If it sits next to the script it is used automatically; --random or --from
      overrides it. Swap in any list: one entry per line, first field = hanzi
      (HSK CSVs work too).
    --history FILE : avoids recently-shown words and logs the new picks, so
      consecutive mornings don't repeat.

  csv2tsv.pl  -  convert a downloaded HSK CSV directly:
      perl csv2tsv.pl --han=0 --pin=1 --eng=2 hsk4.csv > KIINA.TSV
    Converts tone-marked pinyin to numbers, ASCII-cleans the gloss, truncates.
    Options: --sep --skip --maxeng --neutral --tone --minhan.  Perl 5.8+.


BUILDING AN ARTICLE  -  news2reader.py  (run on a PC, not the 9210)
  Fetches one Chinese news item, segments it (jieba), attaches pinyin + gloss
  from CC-CEDICT, writes ARTICLE.TSV.

    python news2reader.py                      # try built-in feeds, newest item
    python news2reader.py --feed https://..    # a specific RSS/Atom feed
    python news2reader.py --url  https://..    # a specific article page
    python news2reader.py --text file.txt      # a local plain-text file
    options: --cedict --out --maxchars --source --title

  Built-in feeds tried in order: DW 中文, BBC 中文, RFI 中文, 联合早报.
  It follows the newest item to its page and extracts the body paragraphs
  (junk-filtered, capped at --maxchars, default 1200); if the page scrape is
  thin it falls back to the feed's own content.

  Setup:
    * Python 3.7+.
    * CC-CEDICT: download cedict_ts.u8 from
        https://www.mdbg.net/chinese/dictionary?page=cc-cedict
      (unzip; put cedict_ts.u8 next to the script or pass --cedict PATH)
    * Recommended:  pip install jieba      (good word segmentation)
                    pip install pypinyin   (pinyin for words not in CEDICT)
      Without jieba it falls back to greedy CEDICT longest-match.

MORNING ROUTINE
  One scheduled action (Windows Task Scheduler, or cron). Point --out straight
  at the card reader drive so the files land in the card's ROOT:
      cd C:\...\Kiina
      python make_flashcards.py --history seen.txt --out E:\KIINA.TSV
      python news2reader.py                       --out E:\ARTICLE.TSV
  (E: = whatever letter the MMC card shows up as on the PC.)
  Put the card in the 9210; the app reads D:\KIINA.TSV and D:\ARTICLE.TSV.
  In the app: menu > "Reload cards" and "Reload article" (no restart needed).


BUILD (Windows 2000 VM, 9210 SDK env active)
      bldmake bldfiles          (required after any .mmp change)
      abld build wins udeb
      \epoc32\release\wins\udeb\epoc.exe
  Emulator: also copy the data files where the app looks:
      copy KIINA.TSV   \epoc32\wins\c\system\apps\Kiina\
      copy ARTICLE.TSV \epoc32\wins\c\system\apps\Kiina\

  Device + SIS:
      abld build wins urel      (the package takes Kiina.mbm from this build)
      abld build armi urel
      makesis Kiina.pkg
  NOTE: Kiina.pkg must stay UTF-16LE + BOM + CRLF (like the SDK's Chess.pkg)
  or makesis silently emits a ~100-byte empty SIS. If you edit it as plain
  text, re-save it from PowerShell:
      $p = "$PWD\Kiina.pkg"
      [IO.File]::WriteAllText($p,[IO.File]::ReadAllText($p),[Text.Encoding]::Unicode)


SOURCE FILES
  Kiina_Main / _Application / _Document / _AppUi / _AppView   framework + UI
  Kiina_Deck.cpp      flashcard deck (KIINA.TSV)
  Kiina_Article.cpp   reader text (ARTICLE.TSV)
  Kiina_Dict.cpp      on-disk binary dictionary (KIINA.DIC)
  Kiina_Util.cpp      shared UTF-8 -> UTF-16 decoder
  Kiina.rss / .hrh    menu, CBA, command IDs


NOTES
  * Pinyin is numbered (ma1 ma2 ...) - the CJK strike has no tone diacritics.
  * Hanzi come from the "PublicDomainUnicode" typeface (GNU Unifont, 16px).
    Flashcard mode scales it up (blocky); reader mode uses it 1:1.
  * If no typeface has CJK glyphs the app still runs (boxes for hanzi,
    readings still work). Drop a CJK UNICODE.GDR into \System\Fonts\ or ship
    one as KIICJK.GDR next to the app.

# Kiina

![Kiina's home screen background](docs/home.png)

A Mandarin Chinese study app (HSK 3 / 4) for the **Nokia 9210 Communicator** (Symbian 6.0, Series 80 v1.0), written in native C++. The user interface is in Finnish; word glosses are in English.

## Features

- **Opettelukortit (flashcards):** a pinyin recall quiz. The app shows the characters, you type the pinyin with tone numbers, and it tells you whether you were right. A wrong card shows the correct reading and comes round again.
- **Aiemmat:** every card you have answered correctly is kept in a list and is not asked again.
- **Uutisartikkeli (reader):** a Chinese news article, highlighted word by word, with pinyin and meaning on request. Words can be saved to your own flashcard deck.
- **Sanakirja (dictionary):** CC-CEDICT search as you type, by pinyin (with or without tones) or English. The 12 MB dictionary is binary-searched on the memory card and never loaded into RAM.
- **Corrections:** mark a wrong entry on the phone, fix it on the PC with a small GUI and rebuild the dictionary.

Hanzi are drawn with the CJK bitmap font on the device (the "PublicDomainUnicode" typeface). Pinyin is numbered (`ni3 hao3`) because that font has no tone marks.

## Install

Install `Kiina.sis` from the [latest release](https://github.com/Scorpizoid/Kiina9210/releases), then make the data files below.

## Data files

The repository holds no dictionary or study data. Make them on a PC (Python 3.7+):

1. Download [CC-CEDICT](https://www.mdbg.net/chinese/dictionary?page=cc-cedict) and put `cedict_ts.u8` next to the scripts.
2. `python build_dict.py` makes `KIINA.DIC`.
3. `python make_flashcards.py` makes `KIINA.TSV`, ten words from the HSK 3/4 list.
4. `python news2reader.py` makes `ARTICLE.TSV` from a Chinese news feed (`pip install jieba` for good word segmentation).

Copy the files to the root of the memory card (`D:\`).

## Build

With the Nokia 9210 SDK (Series 80 v1.0), in this folder:

1. `bldmake bldfiles`
2. `abld build wins urel` (also compiles `Kiina.mbm`, which the package takes from this build)
3. `abld build armi urel`
4. `makesis Kiina.pkg`

`readme.txt` describes the keys, the file formats and every script option.

## What's in it

| Path | What |
|---|---|
| `Kiina_AppView.cpp` | All screens: home, flashcards, reader, dictionary, lists |
| `Kiina_Deck.cpp` | Flashcard decks |
| `Kiina_Article.cpp` | Reader text |
| `Kiina_Dict.cpp` | On-disk dictionary search |
| `Kiina.rss`, `Kiina.hrh`, `Kiina.mmp`, `Bld.inf`, `Kiina.pkg` | SDK project and package files |
| `background.bmp`, `appicon_*.bmp`, `kiina_BMPs/`, `Kiina.aif` | Home background and icon |
| `build_dict.py` | CC-CEDICT to `KIINA.DIC` |
| `dicteditor.pyw`, `dictfix.py` | Dictionary corrections (GUI and command line) |
| `make_flashcards.py`, `csv2tsv.pl`, `news2reader.py` | Deck and article makers |
| `hsk34.txt` | HSK 3.0 (2021) level 3 and 4 words |
| `tools/make_release.py` | Packs the source and SIS zips |

## Credits and licences

- Word list `hsk34.txt`: from [krmanik/HSK-3.0](https://github.com/krmanik/HSK-3.0), CC BY-SA 4.0.
- Dictionary data (not included): [CC-CEDICT](https://cc-cedict.org/), CC BY-SA 4.0.
- Code: GPL v2 or later, see `LICENSE`.

Written by Sami Vuori together with Claude (Anthropic).

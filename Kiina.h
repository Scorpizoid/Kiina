// Kiina.h
// HSK flashcards + Chinese reading practice for the Nokia 9210 (Series 80 v1.0)

#ifndef __KIINA_H__
#define __KIINA_H__

#include <e32base.h>
#include <coecntrl.h>
#include <coemain.h>
#include <eikenv.h>
#include <eikappui.h>
#include <eikapp.h>
#include <eikdoc.h>
#include <eikon.hrh>
#include <w32std.h>
#include <gdi.h>
#include <fbs.h>
#include <bitdev.h>
#include <bitstd.h>
#include <f32file.h>

#include <Kiina.rsg>
#include "Kiina.hrh"

// ===========================================================================
// CKiinaDeck - flashcard data:  hanzi <TAB> numbered-pinyin <TAB> gloss
// ===========================================================================
class CKiinaDeck : public CBase
    {
public:
    static CKiinaDeck* NewL();
    ~CKiinaDeck();

    // aExclude, if given, is a deck whose hanzi are skipped while loading (used
    // to keep words already in "Aiemmat" out of a fresh quiz round).
    void LoadL(RFs& aFs, const TDesC& aPath, const CKiinaDeck* aExclude = NULL);

    TInt  Count() const;              // cards actually loaded (post-exclude)
    TInt  RawCount() const;           // cards the file had before excluding any
    TInt  Pos() const;
    TBool Shuffled() const;

    void Move(TInt aDelta);
    void ShuffleL(TInt64 aSeed);
    void ResetOrder();
    void RemoveCurrent();        // drop the current card (quiz: answered right)
    void Current(TPtrC& aHan, TPtrC& aPin, TPtrC& aEng) const;
    void Row(TInt aIndex, TPtrC& aHan, TPtrC& aPin, TPtrC& aEng) const;  // file order

private:
    CKiinaDeck();
    void ConstructL();

    struct TRec
        {
        TInt iHanOff; TInt iHanLen;
        TInt iPinOff; TInt iPinLen;
        TInt iEngOff; TInt iEngLen;
        };

    HBufC16* iText;
    TRec*    iRecs;
    TInt*    iOrder;
    TInt     iCount;
    TInt     iRawCount;
    TInt     iCur;
    TBool    iShuffled;
    };

// ===========================================================================
// CKiinaArticle - reading text: a stream of word tokens in reading order.
//   line "hanzi <TAB> pinyin <TAB> gloss"  = one token (punctuation: empty pin)
//   line "¶"                          = paragraph break
//   line "#key <TAB> value"                = metadata (only "title" is used)
// ===========================================================================
class CKiinaArticle : public CBase
    {
public:
    static CKiinaArticle* NewL();
    ~CKiinaArticle();

    void LoadL(RFs& aFs, const TDesC& aPath);

    TInt  Count() const;
    TBool IsBreak(TInt aIndex) const;
    TBool IsWord(TInt aIndex) const;        // has a pinyin field
    void  Han(TInt aIndex, TPtrC& aOut) const;
    void  Pin(TInt aIndex, TPtrC& aOut) const;
    void  Eng(TInt aIndex, TPtrC& aOut) const;
    void  Title(TPtrC& aOut) const;

    TInt Cur() const;
    void SetCur(TInt aIndex);               // clamps, lands on a real word
    void MoveWord(TInt aDir);               // +/- : next / prev *word* token

private:
    CKiinaArticle();
    void ConstructL();

    enum { EFlagBreak = 1 };
    struct TTok
        {
        TInt iHanOff; TInt iHanLen;
        TInt iPinOff; TInt iPinLen;
        TInt iEngOff; TInt iEngLen;
        TInt iFlags;
        };

    HBufC16* iText;
    TTok*    iToks;
    TInt     iCount;
    TInt     iCur;
    TInt     iTitleOff;
    TInt     iTitleLen;
    };

// ===========================================================================
// CKiinaDict - on-disk binary CC-CEDICT (KIINA.DIC, built by build_dict.py).
//   Binary-searched in place; never fully loaded into RAM. Search key is
//   toneless lowercase pinyin. Results carry hanzi (UTF-16) + pinyin + gloss
//   (both 8-bit ASCII).
// ===========================================================================
class CKiinaDict : public CBase
    {
public:
    static CKiinaDict* NewL();
    ~CKiinaDict();

    void  OpenL(RFs& aFs, const TDesC& aPath);
    TBool IsOpen() const;

    void  SearchL(const TDesC& aQuery);      // pinyin, then English if no hits
    TBool LastWasEnglish() const;
    TInt  Count() const;
    void  Han(TInt aIndex, TPtrC16& aOut) const;
    void  Pin(TInt aIndex, TPtrC8& aOut) const;
    void  Eng(TInt aIndex, TPtrC8& aOut) const;

private:
    CKiinaDict();
    void ConstructL();
    void SearchPinyinL(const TDesC& aQuery);
    void SearchEnglishL(const TDesC& aQuery);
    // read one record into iBlock/iRes; if aToneReq != NULL, keep it only when
    // its numbered pinyin matches that prefix (e.g. "hao3")
    void AppendRecordL(TInt aFileOff, const TDesC8* aToneReq);

    enum { KMaxResults = 40, KBlockMax = 8192, KScanMax = 48, KEngWordScan = 24 };
    struct TRes { TInt iOff; TInt iHanU; TInt iPinB; TInt iEngB; };

    RFile   iFile;
    TBool   iOpen;
    TInt    iCount;
    TInt    iKeyLen;
    TInt    iIdxOff;
    TInt    iRecOff;
    TInt    iFileSize;
    TInt    iEngCount;
    TInt    iEngIdxOff;
    TInt    iPostOff;
    TBool   iHasEng;
    TBool   iLastEng;

    HBufC8*  iBlock;                // record bytes for the current matches
    TRes     iRes[KMaxResults];
    TInt     iResN;
    TBuf8<32> iQTone;              // query with tone digits kept, for filtering
    };

// ===========================================================================
// CKiinaAppView
// ===========================================================================
class CKiinaAppView : public CCoeControl
    {
public:
    static CKiinaAppView* NewL(const TRect& aRect);
    ~CKiinaAppView();

    void Flip();                  // home/pick: activate   cards: check answer   reader: reveal
    void Step(TInt aDelta);       // home/pick: move sel   cards: move card  reader: move word
    void Scroll(TInt aDir);       // reader: page up/down
    void ShuffleL();
    void ResetOrder();
    void SetModeHome();
    void SetModeCardPick();       // choose HSK 3/4 vs saved words
    void SetModeCards();
    void SetModeReader();
    void SetModeDict();
    void SetModeFixList();
    void SetModeHistory();        // "Aiemmat" - every flashcard ever answered right
    void ClearQuery();            // dictionary: wipe the search box
    void AddCurrentWordL();       // reader: append highlighted word to SAVED.TSV
    void MarkWordForEditL();      // reader/dict: add current word to FIXME.TSV
    void FixDeleteSelectedL();    // fix list: remove the selected line
    void ReloadDeck();
    void ReloadArticle();
    void SaveState() const;       // persist the reader word position (on exit)

private:
    CKiinaAppView();
    void ConstructL(const TRect& aRect);
    void FindCjkFontL();
    void LoadDeckFrom(TInt aWhich);          // 0 = HSK 3/4, 1 = saved words
    void CardPickActivate();
    void DrawCardPick(CWindowGc& aGc, const TRect& aRect) const;
    void LoadArticle();
    void UpdateCba();             // swap the CBA button set for the current mode

    void RenderHanziToBitmap(const TDesC& aHan, TInt& aTextW, TInt& aTextH) const;
    void DrawHome(CWindowGc& aGc, const TRect& aRect) const;
    void HomeActivate();
    void DrawCards(CWindowGc& aGc, const TRect& aRect) const;
    void CheckAnswer();          // quiz: grade iCardInput against the current card
    void DrawReader(CWindowGc& aGc, const TRect& aRect) const;
    void DrawDict(CWindowGc& aGc, const TRect& aRect) const;
    void LoadDict();
    TInt DictVisibleRows() const;
    void DrawFixList(CWindowGc& aGc, const TRect& aRect) const;
    void LoadFixList();
    void DrawHistory(CWindowGc& aGc, const TRect& aRect) const;
    void LoadHistory();
    void RecordHistoryL(const TDesC& aHan, const TDesC& aPin, const TDesC& aEng);
    TInt AppendLineToTsvL(const TDesC& aPath, const TDesC8& aNeedle,
                          const TDesC8& aLine, TBool& aDup);
    void RestoreState();
    TInt ReaderYOf(TInt aIndex) const;
    TInt ReaderContentHeight() const;
    void ReaderKeepCursorVisible();

    void Draw(const TRect& aRect) const;
    TKeyResponse OfferKeyEventL(const TKeyEvent& aKeyEvent, TEventCode aType);

private:
    enum TMode { EModeHome, EModeCardPick, EModeCards, EModeReader, EModeDict,
                 EModeFixList, EModeHistory };
    enum TCardResult { ECardNone, ECardRight, ECardWrong };

    CEikonEnv*       iEnv;        // not owned
    CWsScreenDevice* iDev;        // not owned

    CKiinaDeck*      iDeck;       // owned
    CKiinaArticle*   iArt;        // owned
    CKiinaDict*      iDict;       // owned
    CKiinaDeck*      iFixDeck;    // owned - "Muokattavat sanat" list
    CKiinaDeck*      iHistDeck;   // owned - "Aiemmat" list (AIEMMAT.TSV)
    TBuf<128>        iStatus;
    TBuf<40>         iQuery;      // dictionary search text
    TInt             iDictSel;
    TInt             iDictTop;
    TInt             iFixSel;
    TInt             iFixTop;
    TInt             iHistSel;
    TInt             iHistTop;

    const CFont*     iCjk;        // CJK font bound to iHanDev (offscreen)
    TBool            iCjkOwned;
    CGraphicsDevice* iCjkDev;
    const CFont*     iCjkScreen;  // CJK font bound to the screen device (reader)
    TBool            iCjkScreenOwned;
    const CFont*     iUi;         // NormalFont, not owned
    const CFont*     iPinFont;    // TitleFont, not owned

    CFbsBitmap*        iHanBmp;
    CFbsBitmapDevice*  iHanDev;
    CFbsBitGc*         iHanGc;
    CFbsBitmap*        iBgBmp;    // home-screen background (Kiina.mbm), may be NULL

    TMode iMode;
    TInt  iHomeSel;              // selected home-screen row
    TInt  iCardSel;              // selected card-picker row (0 HSK, 1 saved, 2 history)
    TInt  iCardWhich;            // which deck is currently loaded
    TBool iRevealed;
    TBuf<48>    iCardInput;      // quiz: pinyin the user has typed
    TCardResult iCardResult;     // quiz: result of the last check
    TInt  iZoom;
    TInt  iScroll;               // reader pixel scroll

    TBool    iCjkFound;
    TInt     iCjkW;
    TInt     iNumTf;
    TBuf<40> iCjkName;
    };

// ===========================================================================
class CKiinaAppUi : public CEikAppUi
    {
public:
    void ConstructL();
    ~CKiinaAppUi();
private:
    void HandleCommandL(TInt aCommand);
    CKiinaAppView* iView;
    };

class CKiinaDocument : public CEikDocument
    {
public:
    static CKiinaDocument* NewL(CEikApplication& aApp);
    ~CKiinaDocument();
private:
    CKiinaDocument(CEikApplication& aApp);
    void ConstructL();
    CEikAppUi* CreateAppUiL();
    };

class CKiinaApplication : public CEikApplication
    {
private:
    CApaDocument* CreateDocumentL();
    TUid AppDllUid() const;
    };

#endif // __KIINA_H__

// Kiina_AppView.cpp
// Two modes: flashcards (scaled hanzi) and reader (word-by-word lookup).

#include "Kiina.h"
#include "Kiina_Util.h"
#include <e32math.h>
#include <eikbtgpc.h>

_LIT(KGdr0, "C:\\System\\Apps\\Kiina\\KIICJK.GDR");
_LIT(KGdr1, "D:\\System\\Apps\\Kiina\\KIICJK.GDR");
_LIT(KGdr2, "C:\\System\\Fonts\\UNICODE.GDR");
_LIT(KGdr3, "Z:\\System\\Fonts\\UNICODE.GDR");

// D:\ root first - that is where the morning files are dropped (MMC card).
_LIT(KTsv0, "D:\\KIINA.TSV");
_LIT(KTsv1, "C:\\System\\Apps\\Kiina\\KIINA.TSV");
_LIT(KTsv2, "D:\\System\\Apps\\Kiina\\KIINA.TSV");
_LIT(KTsv3, "Z:\\System\\Apps\\Kiina\\KIINA.TSV");

_LIT(KSaved0, "D:\\SAVED.TSV");
_LIT(KSaved1, "C:\\System\\Apps\\Kiina\\SAVED.TSV");

_LIT(KArt0, "D:\\ARTICLE.TSV");
_LIT(KArt1, "C:\\System\\Apps\\Kiina\\ARTICLE.TSV");
_LIT(KArt2, "D:\\System\\Apps\\Kiina\\ARTICLE.TSV");
_LIT(KArt3, "Z:\\System\\Apps\\Kiina\\ARTICLE.TSV");

const TInt KHanBmpW = 288;
const TInt KHanBmpH = 24;

// Home-screen menu. Add a row here and a case in HomeActivate() to extend it.
const TInt KHomeCount = 3;

LOCAL_C void HomeLabel(TInt aIndex, TPtrC& aOut)
    {
    _LIT(K0, "Opettelukortit");
    _LIT(K1, "Uutisartikkeli");
    _LIT(K2, "Sanakirja");
    switch (aIndex)
        {
        case 0:  aOut.Set(K0); break;
        case 1:  aOut.Set(K1); break;
        case 2:  aOut.Set(K2); break;
        default: aOut.Set(KNullDesC); break;
        }
    }

// One-off scaled copy of aSrc at aSize, so later blits can be 1:1 (fast).
// Returns a new owned bitmap, or NULL on any failure (caller keeps the original).
LOCAL_C CFbsBitmap* ScaledCopy(const CFbsBitmap* aSrc, const TSize& aSize,
                               TDisplayMode aMode)
    {
    if (aSize.iWidth <= 0 || aSize.iHeight <= 0)
        return NULL;
    CFbsBitmap* dst = new CFbsBitmap();
    if (!dst)
        return NULL;
    if (dst->Create(aSize, aMode) != KErrNone)
        { delete dst; return NULL; }

    CFbsBitmapDevice* dev = NULL;
    TRAPD(e, dev = CFbsBitmapDevice::NewL(dst));
    if (e != KErrNone || !dev)
        { delete dst; return NULL; }

    CFbsBitGc* bgc = NULL;
    if (dev->CreateContext(bgc) != KErrNone)
        { delete dev; delete dst; return NULL; }

    bgc->DrawBitmap(TRect(TPoint(0, 0), aSize), aSrc);
    delete bgc;
    delete dev;
    return dst;
    }

// Paint the view white and leave the gc ready for solid black text.
LOCAL_C void FillWhite(CWindowGc& aGc, const TRect& aR)
    {
    aGc.SetPenStyle(CGraphicsContext::ENullPen);
    aGc.SetBrushStyle(CGraphicsContext::ESolidBrush);
    aGc.SetBrushColor(KRgbWhite);
    aGc.DrawRect(aR);
    aGc.SetBrushStyle(CGraphicsContext::ENullBrush);
    aGc.SetPenStyle(CGraphicsContext::ESolidPen);
    aGc.SetPenColor(KRgbBlack);
    }

// Greedy word wrap, each line centred in [aLeft, aLeft+aWidth). Advances aY.
LOCAL_C void DrawCentredWrapped(CWindowGc& aGc, const CFont* aFont,
                               TInt aLeft, TInt aWidth, TInt& aY, const TDesC& aText)
    {
    aGc.UseFont(aFont);
    const TInt lh = aFont->HeightInPixels() + 2;
    const TInt n = aText.Length();
    TInt pos = 0;

    while (pos < n)
        {
        while (pos < n && aText[pos] == ' ')
            pos++;
        if (pos >= n)
            break;

        TInt end = pos;
        TInt scan = pos;
        while (scan < n)
            {
            TInt ws = scan;
            while (ws < n && aText[ws] == ' ')
                ws++;
            TInt we = ws;
            while (we < n && aText[we] != ' ')
                we++;
            if (we == ws)
                break;
            TPtrC trial = aText.Mid(pos, we - pos);
            if (aFont->TextWidthInPixels(trial) <= aWidth || end == pos)
                { end = we; scan = we; }
            else
                break;
            }

        TPtrC line = aText.Mid(pos, end - pos);
        TInt lw = aFont->TextWidthInPixels(line);
        aGc.DrawText(line, TPoint(aLeft + (aWidth - lw) / 2, aY));
        aY += lh;
        pos = end;
        }
    }

// Numbered-pinyin normaliser for the flashcard quiz: lowercase, keep only
// a-z and tone digits 1-5 (0 == neutral tone 5), drop spaces / apostrophes /
// separators. So "Ni3 hao3", "ni3hao3" and "NI3 HAO3" all compare equal.
LOCAL_C void NormPinyin(const TDesC& aIn, TDes& aOut)
    {
    aOut.Zero();
    const TInt cap = aOut.MaxLength();
    for (TInt i = 0; i < aIn.Length() && aOut.Length() < cap; i++)
        {
        TInt c = aIn[i];
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
        if (c == '0')
            c = '5';
        if ((c >= 'a' && c <= 'z') || (c >= '1' && c <= '5'))
            aOut.Append((TText) c);
        }
    }

LOCAL_C TBool PinyinAnswerOk(const TDesC& aAnswer, const TDesC& aCorrect)
    {
    TBuf<96> a;
    TBuf<96> b;
    NormPinyin(aAnswer, a);
    NormPinyin(aCorrect, b);
    return (a.Length() > 0 && a.Compare(b) == 0);
    }

// ---------------------------------------------------------------------------

CKiinaAppView* CKiinaAppView::NewL(const TRect& aRect)
    {
    CKiinaAppView* self = new(ELeave) CKiinaAppView();
    CleanupStack::PushL(self);
    self->ConstructL(aRect);
    CleanupStack::Pop();
    return self;
    }

CKiinaAppView::CKiinaAppView()
    : iEnv(NULL), iDev(NULL), iDeck(NULL), iArt(NULL), iDict(NULL), iFixDeck(NULL),
      iHistDeck(NULL),
      iDictSel(0), iDictTop(0), iFixSel(0), iFixTop(0), iHistSel(0), iHistTop(0),
      iCjk(NULL), iCjkOwned(EFalse), iCjkDev(NULL),
      iCjkScreen(NULL), iCjkScreenOwned(EFalse), iUi(NULL), iPinFont(NULL),
      iHanBmp(NULL), iHanDev(NULL), iHanGc(NULL), iBgBmp(NULL),
      iMode(EModeHome), iHomeSel(0), iCardSel(0), iCardWhich(0),
      iRevealed(EFalse), iCardResult(ECardNone), iZoom(2), iScroll(0),
      iCjkFound(EFalse), iCjkW(0), iNumTf(0)
    {
    }

CKiinaAppView::~CKiinaAppView()
    {
    if (iCjkScreenOwned && iCjkScreen && iCjkScreen != iCjk)
        iDev->ReleaseFont((CFont*)iCjkScreen);
    if (iCjkOwned && iCjkDev && iCjk)
        iCjkDev->ReleaseFont((CFont*)iCjk);
    delete iHanGc;
    delete iHanDev;
    delete iHanBmp;
    delete iBgBmp;
    delete iDeck;
    delete iArt;
    delete iDict;
    delete iFixDeck;
    delete iHistDeck;
    }

void CKiinaAppView::ConstructL(const TRect& aRect)
    {
    CreateWindowL();
    SetRect(aRect);

    iEnv = CEikonEnv::Static();
    iDev = iEnv->ScreenDevice();
    iUi  = iEnv->NormalFont();
    iPinFont = iEnv->TitleFont();

    iHanBmp = new(ELeave) CFbsBitmap();
    TInt bmpErr = iHanBmp->Create(TSize(KHanBmpW, KHanBmpH), iDev->DisplayMode());
    if (bmpErr != KErrNone)
        bmpErr = iHanBmp->Create(TSize(KHanBmpW, KHanBmpH), EGray4);
    if (bmpErr == KErrNone)
        {
        TRAPD(devErr, iHanDev = CFbsBitmapDevice::NewL(iHanBmp));
        if (devErr == KErrNone && iHanDev && iHanDev->CreateContext(iHanGc) != KErrNone)
            iHanGc = NULL;
        }
    if (!iHanGc)
        {
        delete iHanDev; iHanDev = NULL;
        delete iHanBmp; iHanBmp = NULL;
        }

    // home-screen background (compiled from background.bmp into Kiina.mbm)
    {
    _LIT(KMbm0, "D:\\System\\Apps\\Kiina\\Kiina.mbm");
    _LIT(KMbm1, "C:\\System\\Apps\\Kiina\\Kiina.mbm");
    _LIT(KMbm2, "Z:\\System\\Apps\\Kiina\\Kiina.mbm");
    iBgBmp = new(ELeave) CFbsBitmap();
    if (iBgBmp->Load(KMbm0, 0) != KErrNone
     && iBgBmp->Load(KMbm1, 0) != KErrNone
     && iBgBmp->Load(KMbm2, 0) != KErrNone)
        {
        delete iBgBmp;
        iBgBmp = NULL;
        }
    // pre-scale to the view size once, so Draw() can 1:1 BitBlt it (no per-
    // redraw stretch - that was ~0.5s per keypress on the device)
    if (iBgBmp && iBgBmp->SizeInPixels() != aRect.Size())
        {
        CFbsBitmap* sc = ScaledCopy(iBgBmp, aRect.Size(), iDev->DisplayMode());
        if (sc)
            {
            delete iBgBmp;
            iBgBmp = sc;
            }
        }
    }

    FindCjkFontL();
    LoadDeckFrom(0);
    LoadArticle();
    RestoreState();
    LoadDict();

    SetFocus(ETrue);
    ActivateL();
    }

void CKiinaAppView::FindCjkFontL()
    {
    TInt id = 0;
    iDev->AddFile(KGdr0, id);
    iDev->AddFile(KGdr1, id);
    iDev->AddFile(KGdr2, id);
    iDev->AddFile(KGdr3, id);

    CGraphicsDevice* gd = iHanDev ? (CGraphicsDevice*)iHanDev
                                  : (CGraphicsDevice*)iDev;
    const TInt tw = iDev->VerticalPixelsToTwips(16);
    const TInt n = gd->NumTypefaces();
    iNumTf = n;

    CFont*   best = NULL;
    TBuf<40> bestName;
    TInt     i;

    for (i = 0; i < n && !best; i++)         // pass 1: name contains "Unicode"
        {
        TTypefaceSupport s;
        gd->TypefaceSupport(s, i);
        if (s.iTypeface.iName.FindF(_L("Unicode")) != KErrNotFound)
            {
            CFont* f = NULL;
            if (gd->GetNearestFontInTwips(f, TFontSpec(s.iTypeface.iName, tw)) == KErrNone && f)
                { best = f; bestName = s.iTypeface.iName; }
            }
        }

    for (i = 0; i < n && !best; i++)         // pass 2: real glyph at U+4F60
        {
        TTypefaceSupport s;
        gd->TypefaceSupport(s, i);
        CFont* f = NULL;
        if (gd->GetNearestFontInTwips(f, TFontSpec(s.iTypeface.iName, tw)) == KErrNone && f)
            {
            const TInt wHan = f->CharWidthInPixels(0x4F60);
            const TInt wBox = f->CharWidthInPixels(0xFFFF);
            if (wHan > 0 && wHan != wBox)
                { best = f; bestName = s.iTypeface.iName; }
            else
                gd->ReleaseFont(f);
            }
        }

    if (best)
        {
        iCjk = best;
        iCjkOwned = ETrue;
        iCjkDev = gd;
        iCjkFound = ETrue;
        iCjkW = best->CharWidthInPixels(0x4F60);
        iCjkName = bestName;

        if (gd == (CGraphicsDevice*)iDev)
            { iCjkScreen = best; iCjkScreenOwned = EFalse; }
        else
            {
            CFont* fs = NULL;
            if (iDev->GetNearestFontInTwips(fs, TFontSpec(bestName, tw)) == KErrNone && fs)
                { iCjkScreen = fs; iCjkScreenOwned = ETrue; }
            else
                { iCjkScreen = iUi; iCjkScreenOwned = EFalse; }
            }
        return;
        }

    iCjk = iUi;          iCjkOwned = EFalse; iCjkDev = NULL;
    iCjkScreen = iUi;    iCjkScreenOwned = EFalse;
    iCjkFound = EFalse;  iCjkW = 0; iCjkName = _L("<none>");
    }

void CKiinaAppView::LoadDeckFrom(TInt aWhich)
    {
    iCardWhich = aWhich;
    if (!iDeck)
        {
        TRAPD(err, iDeck = CKiinaDeck::NewL());
        if (err != KErrNone || !iDeck)
            {
            iStatus.Copy(_L("out of memory building deck"));
            return;
            }
        }

    LoadHistory();    // "Aiemmat" words are excluded from a fresh quiz round

    const TDesC* paths[4];
    TInt n;
    if (aWhich == 1)
        { paths[0] = &KSaved0; paths[1] = &KSaved1; n = 2; }
    else
        { paths[0] = &KTsv0; paths[1] = &KTsv1; paths[2] = &KTsv2; paths[3] = &KTsv3; n = 4; }

    RFs& fs = iEnv->FsSession();
    for (TInt i = 0; i < n; i++)
        {
        TRAPD(e, iDeck->LoadL(fs, *paths[i], iHistDeck));
        if (e == KErrNone && iDeck->RawCount() > 0)
            {
            if (iDeck->Count() > 0)
                iStatus.Zero();
            else                     // every card in the file is already in Aiemmat
                iStatus.Copy(aWhich == 1
                    ? _L("Kaikki tallennetut sanat jo opittu (Aiemmat).")
                    : _L("Kaikki kortit jo opittu (Aiemmat) - lis\xE4\xE4 uusia."));
            return;
            }
        }
    // every path failed - CKiinaDeck::LoadL resets state first, so iDeck is now
    // a valid empty deck; just set the message
    iStatus.Copy(aWhich == 1
        ? _L("Ei tallennettuja sanoja. Lisaa niita Uutisartikkeli-nakymassa.")
        : _L("KIINA.TSV puuttuu (D:\\)."));
    }

void CKiinaAppView::LoadArticle()
    {
    if (!iArt)
        {
        TRAPD(err, iArt = CKiinaArticle::NewL());
        if (err != KErrNone || !iArt)
            return;
        }

    const TDesC* paths[4];
    paths[0] = &KArt0; paths[1] = &KArt1; paths[2] = &KArt2; paths[3] = &KArt3;

    RFs& fs = iEnv->FsSession();
    for (TInt i = 0; i < 4; i++)
        {
        TRAPD(e, iArt->LoadL(fs, *paths[i]));
        if (e == KErrNone && iArt->Count() > 0)
            return;
        }
    }

void CKiinaAppView::LoadDict()
    {
    TRAPD(err, iDict = CKiinaDict::NewL());
    if (err != KErrNone || !iDict)
        return;

    _LIT(KD0, "D:\\KIINA.DIC");
    _LIT(KD1, "C:\\System\\Apps\\Kiina\\KIINA.DIC");
    _LIT(KD2, "Z:\\System\\Apps\\Kiina\\KIINA.DIC");
    const TDesC* paths[3];
    paths[0] = &KD0; paths[1] = &KD1; paths[2] = &KD2;

    RFs& fs = iEnv->FsSession();
    for (TInt i = 0; i < 3; i++)
        {
        TRAPD(e, iDict->OpenL(fs, *paths[i]));
        if (e == KErrNone && iDict->IsOpen())
            return;
        }
    }

TInt CKiinaAppView::DictVisibleRows() const
    {
    const TRect r = Rect();
    const TInt top  = r.iTl.iY + iUi->HeightInPixels() + 6;
    const TInt rowH = iCjkScreen->HeightInPixels() + 4;
    TInt v = (r.iBr.iY - top) / rowH;
    return v > 0 ? v : 1;
    }

_LIT(KCfg0, "C:\\System\\Apps\\Kiina\\KIINA.CFG");
_LIT(KCfg1, "D:\\KIINA.CFG");

_LIT(KFix0, "D:\\FIXME.TSV");
_LIT(KFix1, "C:\\System\\Apps\\Kiina\\FIXME.TSV");

// "Aiemmat" - every flashcard ever answered right (never pruned automatically)
_LIT(KHist0, "D:\\AIEMMAT.TSV");
_LIT(KHist1, "C:\\System\\Apps\\Kiina\\AIEMMAT.TSV");

// Save "<tokenCount> <titleLen> <cur>" so the reader can resume next launch.
void CKiinaAppView::SaveState() const
    {
    if (!iArt || iArt->Count() == 0)
        return;

    TPtrC title;
    iArt->Title(title);
    TBuf8<48> buf;
    buf.AppendNum(iArt->Count());
    buf.Append(' ');
    buf.AppendNum(title.Length());
    buf.Append(' ');
    buf.AppendNum(iArt->Cur());
    buf.Append('\n');

    RFs& fs = iEnv->FsSession();
    RFile f;
    if (f.Replace(fs, KCfg0, EFileWrite) != KErrNone
        && f.Replace(fs, KCfg1, EFileWrite) != KErrNone)
        return;
    f.Write(buf);
    f.Close();
    }

void CKiinaAppView::RestoreState()
    {
    if (!iArt || iArt->Count() == 0)
        return;

    RFs& fs = iEnv->FsSession();
    RFile f;
    if (f.Open(fs, KCfg0, EFileRead | EFileShareReadersOnly) != KErrNone
        && f.Open(fs, KCfg1, EFileRead | EFileShareReadersOnly) != KErrNone)
        return;
    TBuf8<64> buf;
    f.Read(buf, 64);
    f.Close();

    TLex8 lex(buf);
    TInt count = -1, titleLen = -1, cur = -1;
    if (lex.Val(count) != KErrNone)
        return;
    lex.SkipSpace();
    if (lex.Val(titleLen) != KErrNone)
        return;
    lex.SkipSpace();
    if (lex.Val(cur) != KErrNone)
        return;

    TPtrC title;
    iArt->Title(title);
    if (count == iArt->Count() && titleLen == title.Length())
        iArt->SetCur(cur);
    }

// --- home screen ---------------------------------------------------------

void CKiinaAppView::HomeActivate()
    {
    switch (iHomeSel)
        {
        case 0:  SetModeCardPick(); break;
        case 1:  SetModeReader();   break;
        case 2:  SetModeDict();     break;
        default: break;
        }
    }

// --- flashcard picker: HSK 3/4 vs saved words vs history --------------------

const TInt KCardPickCount = 3;

LOCAL_C void CardPickLabel(TInt aIndex, TPtrC& aOut)
    {
    _LIT(K0, "HSK 3/4");
    _LIT(K1, "Tallennetut sanat");
    _LIT(K2, "Aiemmat");
    switch (aIndex)
        {
        case 0:  aOut.Set(K0); break;
        case 1:  aOut.Set(K1); break;
        case 2:  aOut.Set(K2); break;
        default: aOut.Set(KNullDesC); break;
        }
    }

void CKiinaAppView::CardPickActivate()
    {
    if (iCardSel == 2)
        {
        SetModeHistory();          // "Aiemmat" - browse, don't quiz
        return;
        }
    LoadDeckFrom(iCardSel);
    SetModeCards();
    }

void CKiinaAppView::DrawCardPick(CWindowGc& gc, const TRect& r) const
    {
    FillWhite(gc, r);

    const TInt uiH = iUi->HeightInPixels();
    const CFont* big = iEnv->TitleFont();
    gc.UseFont(big);
    gc.SetPenColor(KRgbBlack);
    gc.DrawText(_L("Opettelukortit"), TPoint(r.iTl.iX + 10,
                r.iTl.iY + big->AscentInPixels() + 6));

    const TInt rowH = uiH + 14;
    TInt y = r.iTl.iY + big->HeightInPixels() + 18;
    for (TInt i = 0; i < KCardPickCount; i++)
        {
        TPtrC lab;
        CardPickLabel(i, lab);
        const TRect row(r.iTl.iX + 10, y, r.iBr.iX - 10, y + rowH);
        if (i == iCardSel)
            {
            gc.SetBrushColor(TRgb(0x99, 0xCC, 0xFF));
            gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
            gc.SetPenStyle(CGraphicsContext::ENullPen);
            gc.DrawRect(row);
            gc.SetPenStyle(CGraphicsContext::ESolidPen);
            gc.SetBrushStyle(CGraphicsContext::ENullBrush);
            }
        gc.UseFont(iUi);
        gc.SetPenColor(KRgbBlack);
        gc.DrawText(lab, TPoint(row.iTl.iX + 12,
                                y + iUi->AscentInPixels() + (rowH - uiH) / 2));
        y += rowH + 6;
        }
    }

void CKiinaAppView::DrawHome(CWindowGc& gc, const TRect& r) const
    {
    if (iBgBmp && iBgBmp->SizeInPixels() == r.Size())
        gc.BitBlt(r.iTl, iBgBmp);        // 1:1 copy - fast, no flash
    else if (iBgBmp)
        gc.DrawBitmap(r, iBgBmp);        // fallback if pre-scale failed
    else
        FillWhite(gc, r);
    gc.SetPenStyle(CGraphicsContext::ESolidPen);
    gc.SetBrushStyle(CGraphicsContext::ENullBrush);

    // one horizontal row of options, low on the screen (like NewsPortal's menu)
    const CFont* font = iUi;
    gc.UseFont(font);
    const TInt fH   = font->HeightInPixels();
    const TInt rowY = r.iTl.iY + r.Height() * 4 / 5;
    const TInt colW = r.Width() / KHomeCount;
    const TInt padX = 12;
    const TInt padY = 5;

    for (TInt i = 0; i < KHomeCount; i++)
        {
        TPtrC lab;
        HomeLabel(i, lab);
        const TInt tw   = font->TextWidthInPixels(lab);
        const TInt cx   = r.iTl.iX + colW * i + colW / 2;
        const TInt boxW = tw + padX * 2;
        const TInt boxH = fH + padY * 2;
        const TRect box(cx - boxW / 2, rowY - boxH / 2,
                        cx - boxW / 2 + boxW, rowY - boxH / 2 + boxH);

        if (i == iHomeSel)
            {
            gc.SetBrushColor(TRgb(0x99, 0xCC, 0xFF));
            gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
            gc.SetPenStyle(CGraphicsContext::ENullPen);
            gc.DrawRect(box);
            gc.SetPenStyle(CGraphicsContext::ESolidPen);
            gc.SetBrushStyle(CGraphicsContext::ENullBrush);
            }

        gc.SetPenColor(KRgbBlack);
        const TInt baseline = rowY + (font->AscentInPixels() - font->DescentInPixels()) / 2;
        gc.DrawText(lab, TPoint(cx - tw / 2, baseline));
        }
    }

// --- flashcard mode --------------------------------------------------------

void CKiinaAppView::RenderHanziToBitmap(const TDesC& aHan, TInt& aTextW, TInt& aTextH) const
    {
    iHanGc->SetPenStyle(CGraphicsContext::ESolidPen);
    iHanGc->SetPenColor(KRgbBlack);
    iHanGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
    iHanGc->SetBrushColor(KRgbWhite);
    iHanGc->Clear();
    iHanGc->UseFont(iCjk);
    iHanGc->DrawText(aHan, TPoint(0, iCjk->AscentInPixels()));
    iHanGc->DiscardFont();

    aTextW = iCjk->TextWidthInPixels(aHan);
    if (aTextW < 1)        aTextW = 1;
    if (aTextW > KHanBmpW) aTextW = KHanBmpW;
    aTextH = iCjk->HeightInPixels();
    if (aTextH > KHanBmpH) aTextH = KHanBmpH;
    }

void CKiinaAppView::DrawCards(CWindowGc& gc, const TRect& r) const
    {
    FillWhite(gc, r);

    if (!iDeck || iDeck->Count() == 0)
        {
        TInt y = r.iTl.iY + 24;
        if (iStatus.Length() > 0)
            DrawCentredWrapped(gc, iUi, r.iTl.iX + 8, r.Width() - 16, y, iStatus);
        else
            DrawCentredWrapped(gc, iUi, r.iTl.iX + 8, r.Width() - 16, y,
                _L("Kaikki kortit oikein! Backspace palaa valintaan."));
        return;
        }

    TPtrC han, pin, eng;
    iDeck->Current(han, pin, eng);

    TInt tw = 0, th = 0, z = 0;
    TInt y = r.iTl.iY + 40;

    if (iHanBmp && iHanGc)
        {
        RenderHanziToBitmap(han, tw, th);
        z = iZoom;
        while (z > 1 && tw * z > r.Width() - 12)
            z--;
        const TInt dw = tw * z;
        const TInt dh = th * z;
        const TInt dx = r.iTl.iX + (r.Width() - dw) / 2;
        gc.DrawBitmap(TRect(dx, y, dx + dw, y + dh), iHanBmp, TRect(0, 0, tw, th));
        y += dh + 14;
        }
    else
        {
        gc.UseFont(iCjk);
        tw = iCjk->TextWidthInPixels(han);
        gc.DrawText(han, TPoint(r.iTl.iX + (r.Width() - tw) / 2,
                                y + iCjk->AscentInPixels()));
        y += iCjk->HeightInPixels() + 14;
        }

    // the answer line: what the user has typed so far
    gc.UseFont(iPinFont);
    gc.SetPenColor(KRgbBlack);
    TBuf<80> line;
    line.Copy(_L("Pinyin: "));
    const TInt room = line.MaxLength() - line.Length() - 1;
    const TInt inN = iCardInput.Length() < room ? iCardInput.Length() : room;
    line.Append(iCardInput.Left(inN));
    if (iCardResult != ECardRight)
        line.Append('_');
    TInt lw = iPinFont->TextWidthInPixels(line);
    gc.DrawText(line, TPoint(r.iTl.iX + (r.Width() - lw) / 2,
                             y + iPinFont->AscentInPixels()));
    y += iPinFont->HeightInPixels() + 10;

    gc.UseFont(iUi);
    if (iCardResult == ECardRight)
        {
        gc.SetPenColor(TRgb(0, 0x88, 0));
        _LIT(KOk, "Oikein!");
        TInt ow = iUi->TextWidthInPixels(KOk);
        gc.DrawText(KOk, TPoint(r.iTl.iX + (r.Width() - ow) / 2,
                                y + iUi->AscentInPixels()));
        y += iUi->HeightInPixels() + 6;

        gc.SetPenColor(KRgbBlack);
        if (pin.Length())
            {
            TInt pw = iUi->TextWidthInPixels(pin);
            gc.DrawText(pin, TPoint(r.iTl.iX + (r.Width() - pw) / 2,
                                    y + iUi->AscentInPixels()));
            y += iUi->HeightInPixels() + 4;
            }
        if (eng.Length())
            {
            TInt gy = y + iUi->AscentInPixels();
            DrawCentredWrapped(gc, iUi, r.iTl.iX + 8, r.Width() - 16, gy, eng);
            }
        }
    else if (iCardResult == ECardWrong)
        {
        gc.SetPenColor(TRgb(0xC0, 0, 0));
        _LIT(KNo, "V\xE4\xE4rin - yrit\xE4 uudelleen");
        TInt nw = iUi->TextWidthInPixels(KNo);
        gc.DrawText(KNo, TPoint(r.iTl.iX + (r.Width() - nw) / 2,
                                y + iUi->AscentInPixels()));
        y += iUi->HeightInPixels() + 6;

        // show the correct pinyin so it can be memorised for the next round
        if (pin.Length())
            {
            gc.SetPenColor(KRgbBlack);
            TBuf<80> ans;
            ans.Copy(_L("Oikea: "));
            const TInt rN = ans.MaxLength() - ans.Length();
            ans.Append(pin.Left(pin.Length() < rN ? pin.Length() : rN));
            TInt aw = iUi->TextWidthInPixels(ans);
            gc.DrawText(ans, TPoint(r.iTl.iX + (r.Width() - aw) / 2,
                                    y + iUi->AscentInPixels()));
            }
        }
    else
        {
        gc.SetPenColor(TRgb(0x80, 0x80, 0x80));
        _LIT(KHint, "Kirjoita pinyin, paina Tarkista");
        TInt hw = iUi->TextWidthInPixels(KHint);
        gc.DrawText(KHint, TPoint(r.iTl.iX + (r.Width() - hw) / 2,
                                  y + iUi->AscentInPixels()));
        }

    gc.SetPenColor(KRgbBlack);
    gc.UseFont(iUi);
    TBuf<40> foot;
    foot.Format(_L("J\xE4ljell\xE4: %d"), iDeck->Count());
    gc.DrawText(foot, TPoint(r.iTl.iX + 4, r.iBr.iY - 4));
    }

// Grade the typed pinyin. Right -> reveal the gloss and, on the next key,
// drop the card. Wrong -> the card stays and comes round again.
void CKiinaAppView::CheckAnswer()
    {
    if (iMode != EModeCards || !iDeck || iDeck->Count() == 0)
        return;

    if (iCardResult == ECardRight)      // already solved -> move on, drop it
        {
        iDeck->RemoveCurrent();
        iCardResult = ECardNone;
        iCardInput.Zero();
        iRevealed = EFalse;
        DrawNow();
        return;
        }

    if (iCardInput.Length() == 0)
        return;                         // nothing typed yet

    TPtrC han, pin, eng;
    iDeck->Current(han, pin, eng);
    if (PinyinAnswerOk(iCardInput, pin))
        {
        iCardResult = ECardRight;
        iRevealed = ETrue;
        TRAPD(err, RecordHistoryL(han, pin, eng));    // Aiemmat: never forgotten
        (void) err;                                   // best-effort; quiz continues either way
        }
    else
        {
        iCardResult = ECardWrong;
        }
    DrawNow();
    }

// --- reader mode ---------------------------------------------------------

TInt CKiinaAppView::ReaderYOf(TInt aIndex) const
    {
    const TRect r = Rect();
    const TInt left  = r.iTl.iX + 2;
    const TInt right = r.iBr.iX - 2;
    const TInt lineH = iCjkScreen->HeightInPixels() + 3;

    TInt x = left;
    TInt y = 0;
    TInt i;
    for (i = 0; i < aIndex && i < iArt->Count(); i++)
        {
        if (iArt->IsBreak(i)) { x = left; y += lineH; continue; }
        TPtrC h; iArt->Han(i, h);
        const TInt w = iCjkScreen->TextWidthInPixels(h);
        if (x + w > right) { x = left; y += lineH; }
        x += w;
        }
    if (aIndex < iArt->Count() && !iArt->IsBreak(aIndex))
        {
        TPtrC h; iArt->Han(aIndex, h);
        if (x + iCjkScreen->TextWidthInPixels(h) > right)
            y += lineH;
        }
    return y;
    }

TInt CKiinaAppView::ReaderContentHeight() const
    {
    return ReaderYOf(iArt->Count()) + iCjkScreen->HeightInPixels() + 3;
    }

void CKiinaAppView::ReaderKeepCursorVisible()
    {
    if (iMode != EModeReader || !iArt || !iCjkScreen || iArt->Count() == 0)
        return;
    const TRect r = Rect();
    const TInt lineH = iCjkScreen->HeightInPixels() + 3;
    const TInt uiH   = iUi->HeightInPixels();
    const TInt viewH = (r.iBr.iY - (uiH * 2 + 10)) - (r.iTl.iY + 2);

    const TInt ty = ReaderYOf(iArt->Cur());
    if (ty < iScroll)
        iScroll = ty - lineH;
    else if (ty + lineH > iScroll + viewH)
        iScroll = ty + 2 * lineH - viewH;

    const TInt maxS = ReaderContentHeight() - viewH;
    if (maxS > 0 && iScroll > maxS)
        iScroll = maxS;
    if (iScroll < 0)
        iScroll = 0;
    }

void CKiinaAppView::DrawReader(CWindowGc& gc, const TRect& r) const
    {
    FillWhite(gc, r);

    if (!iArt || iArt->Count() == 0)
        {
        TInt y = r.iTl.iY + 20;
        DrawCentredWrapped(gc, iUi, r.iTl.iX + 8, r.Width() - 16, y,
            _L("No article. Put ARTICLE.TSV in D:\\ (card root), then menu > Reload article."));
        return;
        }

    const TInt lineH = iCjkScreen->HeightInPixels() + 3;
    const TInt uiH   = iUi->HeightInPixels();
    const TInt textTop    = r.iTl.iY + 2;
    const TInt viewBottom = r.iBr.iY - (uiH * 2 + 10);
    const TInt left  = r.iTl.iX + 2;
    const TInt right = r.iBr.iX - 2;
    const TInt cur   = iArt->Cur();

    gc.SetPenColor(KRgbBlack);

    // body: lay out every token, draw the ones fully inside the view
    // (the headline is the first paragraph, so it scrolls and selects like text)
    TInt x = left;
    TInt yrel = -iScroll;
    for (TInt i = 0; i < iArt->Count(); i++)
        {
        if (iArt->IsBreak(i)) { x = left; yrel += lineH; continue; }

        TPtrC h; iArt->Han(i, h);
        const TInt w = iCjkScreen->TextWidthInPixels(h);
        if (x + w > right) { x = left; yrel += lineH; }
        const TInt yabs = textTop + yrel;

        if (yabs >= textTop && yabs + lineH <= viewBottom)
            {
            if (i == cur)
                {
                gc.SetBrushColor(TRgb(0x99, 0xCC, 0xFF));
                gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
                gc.SetPenStyle(CGraphicsContext::ENullPen);
                gc.DrawRect(TRect(x - 1, yabs, x + w + 1, yabs + lineH));
                gc.SetPenStyle(CGraphicsContext::ESolidPen);
                gc.SetBrushStyle(CGraphicsContext::ENullBrush);
                }
            gc.UseFont(iCjkScreen);
            gc.SetPenColor(KRgbBlack);
            gc.DrawText(h, TPoint(x, yabs + iCjkScreen->AscentInPixels()));
            }

        x += w;
        if (yabs > viewBottom + lineH)
            break;
        }

    // footer: current word + reading
    gc.SetPenColor(KRgbBlack);
    gc.DrawLine(TPoint(r.iTl.iX, viewBottom + 2), TPoint(r.iBr.iX, viewBottom + 2));

    TPtrC ch, cp, ce;
    iArt->Han(cur, ch);
    iArt->Pin(cur, cp);
    iArt->Eng(cur, ce);

    gc.UseFont(iCjkScreen);
    gc.DrawText(ch, TPoint(left + 2, viewBottom + 5 + iCjkScreen->AscentInPixels()));
    const TInt cx = left + 2 + iCjkScreen->TextWidthInPixels(ch) + 8;
    const TInt fy = viewBottom + 5 + iUi->AscentInPixels();

    gc.UseFont(iUi);
    if (iRevealed)
        {
        gc.DrawText(cp, TPoint(cx, fy));
        TBuf<160> g;
        TInt gl = ce.Length() > 150 ? 150 : ce.Length();
        g.Copy(ce.Left(gl));
        gc.DrawText(g, TPoint(left + 2, viewBottom + 5 + uiH + iUi->AscentInPixels()));
        }
    else
        {
        gc.DrawText(_L("Info = n\xE4yt\xE4 k\xE4\xE4nn\xF6s"), TPoint(cx, fy));   // "Info = nayta kaannos"
        }

    // word counter, bottom-right
    TBuf<24> pg;
    pg.Format(_L("%d/%d"), cur + 1, iArt->Count());
    gc.DrawText(pg, TPoint(right - iUi->TextWidthInPixels(pg),
                           viewBottom + 5 + uiH + iUi->AscentInPixels()));
    }

// --- dictionary mode ---------------------------------------------------

void CKiinaAppView::DrawDict(CWindowGc& gc, const TRect& r) const
    {
    FillWhite(gc, r);

    const TInt uiH  = iUi->HeightInPixels();
    const TInt left = r.iTl.iX + 4;
    const TInt top  = r.iTl.iY + uiH + 6;

    // search box
    gc.UseFont(iUi);
    gc.SetPenColor(KRgbBlack);
    TBuf<64> ql;
    ql.Copy(_L("Etsi: "));
    TInt qn = iQuery.Length() > 40 ? 40 : iQuery.Length();
    ql.Append(iQuery.Left(qn));
    ql.Append(_L("_"));
    gc.DrawText(ql, TPoint(left, r.iTl.iY + iUi->AscentInPixels() + 2));

    // PY / EN indicator, top-right
    if (iDict && iDict->IsOpen() && iDict->Count() > 0)
        {
        TPtrC tag(iDict->LastWasEnglish() ? _L("EN") : _L("PY"));
        gc.DrawText(tag, TPoint(r.iBr.iX - iUi->TextWidthInPixels(tag) - 4,
                                r.iTl.iY + iUi->AscentInPixels() + 2));
        }
    gc.DrawLine(TPoint(r.iTl.iX, top - 2), TPoint(r.iBr.iX, top - 2));

    if (!iDict || !iDict->IsOpen())
        {
        gc.DrawText(_L("KIINA.DIC not found (D:\\ or \\System\\Apps\\Kiina\\)"),
                    TPoint(left, top + iUi->AscentInPixels() + 4));
        return;
        }
    if (iDict->Count() == 0)
        {
        gc.DrawText(iQuery.Length() ? _L("(ei tuloksia)")
                                    : _L("pinyin tai englanti..."),
                    TPoint(left, top + iUi->AscentInPixels() + 4));
        return;
        }

    const TInt rowH = iCjkScreen->HeightInPixels() + 4;
    const TInt vis  = DictVisibleRows();
    for (TInt row = 0; row < vis; row++)
        {
        const TInt i = iDictTop + row;
        if (i >= iDict->Count())
            break;
        const TInt y = top + row * rowH;

        if (i == iDictSel)
            {
            gc.SetBrushColor(TRgb(0x99, 0xCC, 0xFF));
            gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
            gc.SetPenStyle(CGraphicsContext::ENullPen);
            gc.DrawRect(TRect(r.iTl.iX, y, r.iBr.iX, y + rowH));
            gc.SetPenStyle(CGraphicsContext::ESolidPen);
            gc.SetBrushStyle(CGraphicsContext::ENullBrush);
            }

        TPtrC16 han;
        TPtrC8  pin8, eng8;
        iDict->Han(i, han);
        iDict->Pin(i, pin8);
        iDict->Eng(i, eng8);

        gc.SetPenColor(KRgbBlack);
        gc.UseFont(iCjkScreen);
        gc.DrawText(han, TPoint(left, y + iCjkScreen->AscentInPixels()));

        TInt x = left + iCjkScreen->TextWidthInPixels(han) + 8;
        gc.UseFont(iUi);
        TBuf<28> pin;
        pin.Copy(pin8.Left(pin8.Length() > 26 ? 26 : pin8.Length()));
        gc.DrawText(pin, TPoint(x, y + iUi->AscentInPixels() + 2));

        x += iUi->TextWidthInPixels(pin) + 8;
        TBuf<96> eng;
        eng.Copy(eng8.Left(eng8.Length() > 94 ? 94 : eng8.Length()));
        while (eng.Length() > 0
               && x + iUi->TextWidthInPixels(eng) > r.iBr.iX - 2)
            eng.SetLength(eng.Length() - 1);
        gc.DrawText(eng, TPoint(x, y + iUi->AscentInPixels() + 2));
        }
    }

// --- dispatch ------------------------------------------------------------

void CKiinaAppView::Draw(const TRect& /*aRect*/) const
    {
    CWindowGc& gc = SystemGc();
    const TRect r = Rect();

    // Each mode paints its own background as the first thing it draws, so
    // there is no white flash under the home-screen image when it redraws.
    if (iMode == EModeHome)
        DrawHome(gc, r);
    else if (iMode == EModeCardPick)
        DrawCardPick(gc, r);
    else if (iMode == EModeReader)
        DrawReader(gc, r);
    else if (iMode == EModeDict)
        DrawDict(gc, r);
    else if (iMode == EModeFixList)
        DrawFixList(gc, r);
    else if (iMode == EModeHistory)
        DrawHistory(gc, r);
    else
        DrawCards(gc, r);

    gc.DiscardFont();
    }

TKeyResponse CKiinaAppView::OfferKeyEventL(const TKeyEvent& aKeyEvent, TEventCode aType)
    {
    if (aType != EEventKey)
        return EKeyWasNotConsumed;

    const TUint code = aKeyEvent.iCode;

    if (iMode == EModeHome)
        {
        switch (code)
            {
            case EKeyUpArrow:
            case EKeyLeftArrow:
                if (iHomeSel > 0) { iHomeSel--; DrawNow(); }
                return EKeyWasConsumed;
            case EKeyDownArrow:
            case EKeyRightArrow:
                if (iHomeSel < KHomeCount - 1) { iHomeSel++; DrawNow(); }
                return EKeyWasConsumed;
            case EKeyEnter:
            case ' ':
                HomeActivate();
                return EKeyWasConsumed;
            default:
                break;
            }
        return EKeyWasNotConsumed;
        }

    if (iMode == EModeCardPick)
        {
        switch (code)
            {
            case EKeyUpArrow:
            case EKeyLeftArrow:
                if (iCardSel > 0) { iCardSel--; DrawNow(); }
                return EKeyWasConsumed;
            case EKeyDownArrow:
            case EKeyRightArrow:
                if (iCardSel < KCardPickCount - 1) { iCardSel++; DrawNow(); }
                return EKeyWasConsumed;
            case EKeyEnter:
            case ' ':
                CardPickActivate();
                return EKeyWasConsumed;
            case EKeyBackspace:
                SetModeHome();
                return EKeyWasConsumed;
            default:
                break;
            }
        return EKeyWasNotConsumed;
        }

    if (iMode == EModeCards)
        {
        const TBool typingKey =
            (code >= 'a' && code <= 'z') || (code >= 'A' && code <= 'Z')
            || (code >= '0' && code <= '9') || code == ' ' || code == '\'';

        if (iCardResult == ECardRight)
            {
            // card solved: any "continue" key drops it and shows the next
            if (typingKey || code == EKeyEnter || code == EKeyBackspace
                || code == EKeyLeftArrow  || code == EKeyRightArrow
                || code == EKeyUpArrow    || code == EKeyDownArrow)
                {
                CheckAnswer();
                return EKeyWasConsumed;
                }
            return EKeyWasNotConsumed;
            }

        if (code == EKeyEnter)
            {
            CheckAnswer();
            return EKeyWasConsumed;
            }
        if (code == EKeyBackspace)
            {
            if (iCardInput.Length() > 0)
                {
                iCardInput.SetLength(iCardInput.Length() - 1);
                iCardResult = ECardNone;
                DrawNow();
                }
            else
                SetModeCardPick();
            return EKeyWasConsumed;
            }
        if (code == EKeyLeftArrow || code == EKeyUpArrow
            || code == EKeyRightArrow || code == EKeyDownArrow)
            {
            if (iDeck)
                iDeck->Move((code == EKeyLeftArrow || code == EKeyUpArrow) ? -1 : 1);
            iCardInput.Zero();
            iCardResult = ECardNone;
            iRevealed = EFalse;
            DrawNow();
            return EKeyWasConsumed;
            }
        if (code == '+')
            {
            if (iZoom < 8) { iZoom++; DrawNow(); }
            return EKeyWasConsumed;
            }
        if (code == '-')
            {
            if (iZoom > 1) { iZoom--; DrawNow(); }
            return EKeyWasConsumed;
            }
        if (typingKey)
            {
            if (iCardResult == ECardWrong)
                iCardResult = ECardNone;
            if (iCardInput.Length() < iCardInput.MaxLength())
                iCardInput.Append((TText) code);
            DrawNow();
            return EKeyWasConsumed;
            }
        return EKeyWasNotConsumed;
        }

    if (iMode == EModeFixList)
        {
        switch (code)
            {
            case EKeyUpArrow:
                if (iFixSel > 0) iFixSel--;
                if (iFixSel < iFixTop) iFixTop = iFixSel;
                DrawNow();
                return EKeyWasConsumed;
            case EKeyDownArrow:
                if (iFixDeck && iFixSel < iFixDeck->Count() - 1) iFixSel++;
                if (iCjkScreen)
                    {
                    const TInt rowH = iCjkScreen->HeightInPixels() + 4;
                    const TInt top  = Rect().iTl.iY + iUi->HeightInPixels() + 6;
                    const TInt vis  = (Rect().iBr.iY - top) / rowH;
                    if (vis > 0 && iFixSel >= iFixTop + vis)
                        iFixTop = iFixSel - vis + 1;
                    }
                DrawNow();
                return EKeyWasConsumed;
            case EKeyBackspace:
                SetModeHome();
                return EKeyWasConsumed;
            default:
                break;
            }
        return EKeyWasNotConsumed;
        }

    if (iMode == EModeHistory)
        {
        switch (code)
            {
            case EKeyUpArrow:
                if (iHistSel > 0) iHistSel--;
                if (iHistSel < iHistTop) iHistTop = iHistSel;
                DrawNow();
                return EKeyWasConsumed;
            case EKeyDownArrow:
                if (iHistDeck && iHistSel < iHistDeck->Count() - 1) iHistSel++;
                if (iCjkScreen)
                    {
                    const TInt rowH = iCjkScreen->HeightInPixels() + 4;
                    const TInt top  = Rect().iTl.iY + iUi->HeightInPixels() + 6;
                    const TInt vis  = (Rect().iBr.iY - top) / rowH;
                    if (vis > 0 && iHistSel >= iHistTop + vis)
                        iHistTop = iHistSel - vis + 1;
                    }
                DrawNow();
                return EKeyWasConsumed;
            case EKeyBackspace:
                SetModeCardPick();        // Aiemmat lives under Opettelukortit
                return EKeyWasConsumed;
            default:
                break;
            }
        return EKeyWasNotConsumed;
        }

    if (iMode == EModeDict)
        {
        if (code == EKeyBackspace)
            {
            if (iQuery.Length() > 0)
                {
                iQuery.SetLength(iQuery.Length() - 1);
                if (iDict) { TRAPD(e, iDict->SearchL(iQuery)); }
                iDictSel = 0;
                iDictTop = 0;
                DrawNow();
                }
            else
                SetModeHome();
            return EKeyWasConsumed;
            }
        if (code == EKeyUpArrow || code == EKeyLeftArrow)
            {
            if (iDictSel > 0)
                iDictSel--;
            if (iDictSel < iDictTop)
                iDictTop = iDictSel;
            DrawNow();
            return EKeyWasConsumed;
            }
        if (code == EKeyDownArrow || code == EKeyRightArrow)
            {
            if (iDict && iDictSel < iDict->Count() - 1)
                iDictSel++;
            const TInt vis = DictVisibleRows();
            if (iDictSel >= iDictTop + vis)
                iDictTop = iDictSel - vis + 1;
            DrawNow();
            return EKeyWasConsumed;
            }
        if ((code >= 'a' && code <= 'z') || (code >= 'A' && code <= 'Z')
            || (code >= '0' && code <= '9') || code == ' ' || code == '\'')
            {
            if (iQuery.Length() < iQuery.MaxLength())
                {
                iQuery.Append((TText) code);
                if (iDict) { TRAPD(e, iDict->SearchL(iQuery)); }
                iDictSel = 0;
                iDictTop = 0;
                DrawNow();
                }
            return EKeyWasConsumed;
            }
        return EKeyWasNotConsumed;
        }

    // Backspace goes back to the home screen from either sub-mode.
    if (code == EKeyBackspace)
        {
        SetModeHome();
        return EKeyWasConsumed;
        }

    if (iMode == EModeReader)
        {
        switch (code)
            {
            case EKeyLeftArrow:  Step(-1);   return EKeyWasConsumed;
            case EKeyRightArrow: Step(1);    return EKeyWasConsumed;
            case EKeyUpArrow:    Scroll(-1); return EKeyWasConsumed;
            case EKeyDownArrow:  Scroll(1);  return EKeyWasConsumed;
            case EKeyEnter:
            case ' ':            Flip();     return EKeyWasConsumed;
            default: break;
            }
        return EKeyWasNotConsumed;
        }

    switch (code)
        {
        case EKeyLeftArrow:  Step(-1);  return EKeyWasConsumed;
        case EKeyRightArrow: Step(1);   return EKeyWasConsumed;
        case EKeyUpArrow:    Step(-10); return EKeyWasConsumed;
        case EKeyDownArrow:  Step(10);  return EKeyWasConsumed;
        case EKeyEnter:
        case ' ':            Flip();    return EKeyWasConsumed;
        case '+':
            if (iZoom < 8) { iZoom++; DrawNow(); }
            return EKeyWasConsumed;
        case '-':
            if (iZoom > 1) { iZoom--; DrawNow(); }
            return EKeyWasConsumed;
        default: break;
        }
    return EKeyWasNotConsumed;
    }

void CKiinaAppView::Step(TInt aDelta)
    {
    if (iMode == EModeHome)
        {
        TInt s = iHomeSel + (aDelta >= 0 ? 1 : -1);
        if (s < 0) s = 0;
        if (s > KHomeCount - 1) s = KHomeCount - 1;
        iHomeSel = s;
        DrawNow();
        return;
        }
    if (iMode == EModeReader)
        {
        if (iArt)
            {
            iArt->MoveWord(aDelta >= 0 ? 1 : -1);
            ReaderKeepCursorVisible();
            }
        }
    else
        {
        if (iDeck)
            iDeck->Move(aDelta >= 0 ? 1 : -1);
        iCardInput.Zero();
        iCardResult = ECardNone;
        iRevealed = EFalse;
        }
    DrawNow();
    }

void CKiinaAppView::Scroll(TInt aDir)
    {
    if (iMode != EModeReader || !iArt || !iCjkScreen || iArt->Count() == 0)
        return;
    const TRect r = Rect();
    const TInt lineH = iCjkScreen->HeightInPixels() + 3;
    const TInt uiH   = iUi->HeightInPixels();
    const TInt viewH = (r.iBr.iY - (uiH * 2 + 10)) - (r.iTl.iY + 2);

    iScroll += aDir * (viewH - lineH);
    const TInt maxS = ReaderContentHeight() - viewH;
    if (iScroll > maxS)
        iScroll = maxS;
    if (iScroll < 0)
        iScroll = 0;
    DrawNow();
    }

void CKiinaAppView::Flip()
    {
    if (iMode == EModeHome)
        {
        HomeActivate();
        return;
        }
    if (iMode == EModeCardPick)
        {
        CardPickActivate();
        return;
        }
    if (iMode == EModeCards)
        {
        CheckAnswer();
        return;
        }
    iRevealed = !iRevealed;
    DrawNow();
    }

void CKiinaAppView::ShuffleL()
    {
    if (iDeck)
        {
        TInt64 seed((TInt)User::TickCount());
        iDeck->ShuffleL(seed);
        }
    iRevealed = EFalse;
    DrawNow();
    }

void CKiinaAppView::ResetOrder()
    {
    if (iDeck)
        iDeck->ResetOrder();
    iRevealed = EFalse;
    DrawNow();
    }

void CKiinaAppView::UpdateCba()
    {
    CEikButtonGroupContainer* cba = CEikButtonGroupContainer::Current();
    if (!cba)
        return;
    TInt res = R_KIINA_CBA;                 // reader
    if (iMode == EModeHome || iMode == EModeCardPick)
        res = R_KIINA_CBA_HOME;
    else if (iMode == EModeCards)
        res = R_KIINA_CBA_CARDS;
    else if (iMode == EModeDict)
        res = R_KIINA_CBA_DICT;
    else if (iMode == EModeFixList)
        res = R_KIINA_CBA_FIX;
    else if (iMode == EModeHistory)
        res = R_KIINA_CBA_HISTORY;
    TRAPD(err, cba->SetCommandSetL(res));
    if (err == KErrNone)
        {
        // RCOMP won't take \x escapes in .rss strings; set umlaut labels here
        if (iMode == EModeDict)
            {
            TRAP(err, cba->SetCommandL(0, EKiinaCmdClear, _L("Tyhjenn\xE4")));
            }
        else if (iMode == EModeReader)
            {
            TRAP(err, cba->SetCommandL(1, EKiinaCmdAddWord, _L("Lis\xE4\xE4\nsana")));
            }
        cba->DrawDeferred();
        }
    }

void CKiinaAppView::SetModeHome()
    {
    iMode = EModeHome;
    UpdateCba();
    DrawNow();
    }

void CKiinaAppView::SetModeCardPick()
    {
    iMode = EModeCardPick;
    UpdateCba();
    DrawNow();
    }

void CKiinaAppView::SetModeCards()
    {
    iMode = EModeCards;
    iRevealed = EFalse;
    iCardInput.Zero();
    iCardResult = ECardNone;
    UpdateCba();
    DrawNow();
    }

void CKiinaAppView::SetModeReader()
    {
    iMode = EModeReader;
    iRevealed = EFalse;
    iScroll = 0;
    ReaderKeepCursorVisible();
    UpdateCba();
    DrawNow();
    }

void CKiinaAppView::SetModeDict()
    {
    iMode = EModeDict;
    iQuery.Zero();
    iDictSel = 0;
    iDictTop = 0;
    if (iDict) { TRAPD(e, iDict->SearchL(iQuery)); }
    UpdateCba();
    DrawNow();
    }

void CKiinaAppView::ClearQuery()
    {
    iQuery.Zero();
    iDictSel = 0;
    iDictTop = 0;
    if (iDict) { TRAPD(e, iDict->SearchL(iQuery)); }
    DrawNow();
    }

void CKiinaAppView::ReloadDeck()
    {
    LoadDeckFrom(iCardWhich);
    iRevealed = EFalse;
    iCardInput.Zero();
    iCardResult = ECardNone;
    DrawNow();
    }

void CKiinaAppView::ReloadArticle()
    {
    LoadArticle();
    iScroll = 0;
    if (iMode == EModeReader)
        ReaderKeepCursorVisible();
    DrawNow();
    }

// Append the highlighted reader word to SAVED.TSV (UTF-8, "han<TAB>pin<TAB>gloss").
// Open (or create) aPath, append aLine unless a line already starts with
// aNeedle (= "<hanzi>\t"). Returns KErrNone if the file was usable.
TInt CKiinaAppView::AppendLineToTsvL(const TDesC& aPath, const TDesC8& aNeedle,
                                     const TDesC8& aLine, TBool& aDup)
    {
    aDup = EFalse;
    RFs& fs = iEnv->FsSession();
    RFile f;
    TInt err = f.Open(fs, aPath, EFileWrite | EFileShareAny);
    if (err == KErrNotFound)
        err = f.Replace(fs, aPath, EFileWrite | EFileShareAny);
    if (err != KErrNone)
        return err;
    CleanupClosePushL(f);

    TInt size = 0;
    f.Size(size);
    if (size > 0 && size < 131072)
        {
        HBufC8* all = HBufC8::NewLC(size);
        TPtr8 ap = all->Des();
        if (f.Read(0, ap, size) == KErrNone)
            {
            TInt at = ap.Find(aNeedle);
            while (at != KErrNotFound)
                {
                if (at == 0 || ap[at - 1] == '\n')
                    { aDup = ETrue; break; }
                TInt nxt = ap.Mid(at + 1).Find(aNeedle);
                at = (nxt == KErrNotFound) ? KErrNotFound : at + 1 + nxt;
                }
            }
        CleanupStack::PopAndDestroy(all);
        }

    if (!aDup)
        {
        TInt pos = 0;
        f.Seek(ESeekEnd, pos);
        f.Write(aLine);
        }
    CleanupStack::PopAndDestroy(&f);         // closes f
    return KErrNone;
    }

void CKiinaAppView::AddCurrentWordL()
    {
    if (iMode != EModeReader || !iArt || iArt->Count() == 0)
        return;

    const TInt cur = iArt->Cur();
    TPtrC h, p, e;
    iArt->Han(cur, h);
    iArt->Pin(cur, p);
    iArt->Eng(cur, e);
    if (h.Length() == 0)
        return;

    TBuf8<48>  h8;
    TBuf8<64>  p8;
    TBuf8<220> e8;
    KiinaUtf16ToUtf8(h, h8);
    KiinaUtf16ToUtf8(p, p8);
    KiinaUtf16ToUtf8(e.Left(e.Length() > 60 ? 60 : e.Length()), e8);

    TBuf8<360> line;
    line.Append(h8); line.Append('\t');
    line.Append(p8); line.Append('\t');
    line.Append(e8); line.Append('\n');
    TBuf8<52> needle;
    needle.Append(h8); needle.Append('\t');

    const TDesC* paths[2];
    paths[0] = &KSaved0; paths[1] = &KSaved1;
    for (TInt i = 0; i < 2; i++)
        {
        TBool dup;
        if (AppendLineToTsvL(*paths[i], needle, line, dup) == KErrNone)
            {
            iEnv->InfoMsg(dup ? _L("Sana on jo listalla") : _L("Tallennettu"));
            if (iCardWhich == 1 && iDeck)
                LoadDeckFrom(1);
            return;
            }
        }
    iEnv->InfoMsg(_L("Tallennus epaonnistui"));
    }

// Add the current word (reader: highlighted; dict: selected result) to FIXME.TSV
void CKiinaAppView::MarkWordForEditL()
    {
    TBuf8<48>  h8;
    TBuf8<72>  p8;
    TBuf8<240> e8;

    if (iMode == EModeReader && iArt && iArt->Count() > 0)
        {
        TPtrC h, p, e;
        iArt->Han(iArt->Cur(), h);
        iArt->Pin(iArt->Cur(), p);
        iArt->Eng(iArt->Cur(), e);
        if (h.Length() == 0)
            return;
        KiinaUtf16ToUtf8(h, h8);
        KiinaUtf16ToUtf8(p, p8);
        KiinaUtf16ToUtf8(e.Left(e.Length() > 70 ? 70 : e.Length()), e8);
        }
    else if (iMode == EModeDict && iDict && iDict->Count() > 0)
        {
        TPtrC16 h;
        TPtrC8  p, e;
        iDict->Han(iDictSel, h);
        iDict->Pin(iDictSel, p);
        iDict->Eng(iDictSel, e);
        if (h.Length() == 0)
            return;
        KiinaUtf16ToUtf8(h, h8);
        p8.Copy(p.Left(p.Length() > 70 ? 70 : p.Length()));
        e8.Copy(e.Left(e.Length() > 220 ? 220 : e.Length()));
        }
    else
        {
        iEnv->InfoMsg(_L("Valitse ensin sana"));
        return;
        }

    TBuf8<400> line;
    line.Append(h8); line.Append('\t');
    line.Append(p8); line.Append('\t');
    line.Append(e8); line.Append('\n');
    TBuf8<52> needle;
    needle.Append(h8); needle.Append('\t');

    const TDesC* paths[2];
    paths[0] = &KFix0; paths[1] = &KFix1;
    for (TInt i = 0; i < 2; i++)
        {
        TBool dup;
        if (AppendLineToTsvL(*paths[i], needle, line, dup) == KErrNone)
            {
            iEnv->InfoMsg(dup ? _L("Jo listalla") : _L("Merkitty"));
            return;
            }
        }
    iEnv->InfoMsg(_L("Tallennus epaonnistui"));
    }

void CKiinaAppView::LoadFixList()
    {
    if (!iFixDeck)
        {
        TRAPD(err, iFixDeck = CKiinaDeck::NewL());
        if (err != KErrNone || !iFixDeck)
            return;
        }
    RFs& fs = iEnv->FsSession();
    TRAPD(e0, iFixDeck->LoadL(fs, KFix0));
    if (e0 == KErrNone && iFixDeck->Count() > 0)
        return;
    TRAPD(e1, iFixDeck->LoadL(fs, KFix1));
    (void) e1;
    }

void CKiinaAppView::SetModeFixList()
    {
    LoadFixList();
    iMode = EModeFixList;
    iFixSel = 0;
    iFixTop = 0;
    UpdateCba();
    DrawNow();
    }

void CKiinaAppView::DrawFixList(CWindowGc& gc, const TRect& r) const
    {
    FillWhite(gc, r);

    const TInt uiH  = iUi->HeightInPixels();
    const TInt left = r.iTl.iX + 4;
    const TInt top  = r.iTl.iY + uiH + 6;

    gc.UseFont(iUi);
    gc.SetPenColor(KRgbBlack);
    gc.DrawText(_L("Muokattavat sanat"),
                TPoint(left, r.iTl.iY + iUi->AscentInPixels() + 2));
    gc.DrawLine(TPoint(r.iTl.iX, top - 2), TPoint(r.iBr.iX, top - 2));

    if (!iFixDeck || iFixDeck->Count() == 0)
        {
        gc.DrawText(_L("Ei merkittyja sanoja."),
                    TPoint(left, top + iUi->AscentInPixels() + 4));
        return;
        }

    const TInt rowH = iCjkScreen->HeightInPixels() + 4;
    const TInt vis  = (r.iBr.iY - top) / rowH;
    for (TInt row = 0; row < vis; row++)
        {
        const TInt i = iFixTop + row;
        if (i >= iFixDeck->Count())
            break;
        const TInt y = top + row * rowH;

        if (i == iFixSel)
            {
            gc.SetBrushColor(TRgb(0x99, 0xCC, 0xFF));
            gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
            gc.SetPenStyle(CGraphicsContext::ENullPen);
            gc.DrawRect(TRect(r.iTl.iX, y, r.iBr.iX, y + rowH));
            gc.SetPenStyle(CGraphicsContext::ESolidPen);
            gc.SetBrushStyle(CGraphicsContext::ENullBrush);
            }

        TPtrC h, p, e;
        iFixDeck->Row(i, h, p, e);
        gc.SetPenColor(KRgbBlack);
        gc.UseFont(iCjkScreen);
        gc.DrawText(h, TPoint(left, y + iCjkScreen->AscentInPixels()));
        TInt x = left + iCjkScreen->TextWidthInPixels(h) + 8;
        gc.UseFont(iUi);
        TBuf<32> pb;
        pb.Copy(p.Left(p.Length() > 30 ? 30 : p.Length()));
        gc.DrawText(pb, TPoint(x, y + iUi->AscentInPixels() + 2));
        x += iUi->TextWidthInPixels(pb) + 8;
        TBuf<96> eb;
        eb.Copy(e.Left(e.Length() > 94 ? 94 : e.Length()));
        while (eb.Length() > 0 && x + iUi->TextWidthInPixels(eb) > r.iBr.iX - 2)
            eb.SetLength(eb.Length() - 1);
        gc.DrawText(eb, TPoint(x, y + iUi->AscentInPixels() + 2));
        }
    }

void CKiinaAppView::FixDeleteSelectedL()
    {
    if (iMode != EModeFixList || !iFixDeck || iFixDeck->Count() == 0)
        return;

    TPtrC h, p, e;
    iFixDeck->Row(iFixSel, h, p, e);
    TBuf8<48> h8;
    KiinaUtf16ToUtf8(h, h8);

    RFs& fs = iEnv->FsSession();
    const TDesC* paths[2];
    paths[0] = &KFix0; paths[1] = &KFix1;

    for (TInt i = 0; i < 2; i++)
        {
        RFile f;
        if (f.Open(fs, *paths[i], EFileRead | EFileShareAny) != KErrNone)
            continue;
        TInt size = 0;
        f.Size(size);
        if (size <= 0 || size > 131072)
            { f.Close(); continue; }

        HBufC8* all = HBufC8::New(size);         // non-leaving
        if (!all)
            { f.Close(); continue; }
        TPtr8 ap = all->Des();
        const TInt rr = f.Read(0, ap, size);
        f.Close();
        if (rr != KErrNone)
            { delete all; continue; }

        CleanupStack::PushL(all);
        HBufC8* out = HBufC8::NewLC(size);
        TPtr8 op = out->Des();
        TInt start = 0;
        for (TInt j = 0; j <= ap.Length(); j++)
            {
            if (j != ap.Length() && ap[j] != '\n')
                continue;
            TPtrC8 ln = ap.Mid(start, j - start);
            const TInt tab = ln.Locate('\t');
            TPtrC8 f0 = (tab < 0) ? ln : ln.Left(tab);
            if (f0.Compare(h8) != 0 && ln.Length() > 0
                && op.Length() + ln.Length() + 1 <= op.MaxLength())
                {
                op.Append(ln);
                op.Append('\n');
                }
            start = j + 1;
            }

        RFile w;
        if (w.Replace(fs, *paths[i], EFileWrite | EFileShareAny) == KErrNone)
            { w.Write(op); w.Close(); }
        CleanupStack::PopAndDestroy(2);   // out, all
        break;
        }

    LoadFixList();
    if (iFixSel >= iFixDeck->Count())
        iFixSel = iFixDeck->Count() - 1;
    if (iFixSel < 0)
        iFixSel = 0;
    DrawNow();
    }

// --- "Aiemmat" - every flashcard ever answered right, never pruned --------

// Append (dedup by hanzi) to AIEMMAT.TSV. Best-effort: called from CheckAnswer
// under a TRAP, so a failure here (e.g. no card / OOM) never disrupts the quiz.
void CKiinaAppView::RecordHistoryL(const TDesC& aHan, const TDesC& aPin, const TDesC& aEng)
    {
    TBuf8<48>  h8;
    TBuf8<64>  p8;
    TBuf8<220> e8;
    KiinaUtf16ToUtf8(aHan, h8);
    KiinaUtf16ToUtf8(aPin, p8);
    KiinaUtf16ToUtf8(aEng.Left(aEng.Length() > 200 ? 200 : aEng.Length()), e8);

    TBuf8<340> line;
    line.Append(h8); line.Append('\t');
    line.Append(p8); line.Append('\t');
    line.Append(e8); line.Append('\n');
    TBuf8<52> needle;
    needle.Append(h8); needle.Append('\t');

    const TDesC* paths[2];
    paths[0] = &KHist0; paths[1] = &KHist1;
    for (TInt i = 0; i < 2; i++)
        {
        TBool dup;
        if (AppendLineToTsvL(*paths[i], needle, line, dup) == KErrNone)
            return;
        }
    }

void CKiinaAppView::LoadHistory()
    {
    if (!iHistDeck)
        {
        TRAPD(err, iHistDeck = CKiinaDeck::NewL());
        if (err != KErrNone || !iHistDeck)
            return;
        }
    RFs& fs = iEnv->FsSession();
    TRAPD(e0, iHistDeck->LoadL(fs, KHist0));
    if (e0 == KErrNone && iHistDeck->Count() > 0)
        return;
    TRAPD(e1, iHistDeck->LoadL(fs, KHist1));
    (void) e1;
    }

void CKiinaAppView::SetModeHistory()
    {
    LoadHistory();
    iMode = EModeHistory;
    iHistSel = 0;
    iHistTop = 0;
    UpdateCba();
    DrawNow();
    }

void CKiinaAppView::DrawHistory(CWindowGc& gc, const TRect& r) const
    {
    FillWhite(gc, r);

    const TInt uiH  = iUi->HeightInPixels();
    const TInt left = r.iTl.iX + 4;
    const TInt top  = r.iTl.iY + uiH + 6;

    gc.UseFont(iUi);
    gc.SetPenColor(KRgbBlack);
    gc.DrawText(_L("Aiemmat"),
                TPoint(left, r.iTl.iY + iUi->AscentInPixels() + 2));
    gc.DrawLine(TPoint(r.iTl.iX, top - 2), TPoint(r.iBr.iX, top - 2));

    if (!iHistDeck || iHistDeck->Count() == 0)
        {
        gc.DrawText(_L("Ei viel\xE4 oikein vastattuja sanoja."),
                    TPoint(left, top + iUi->AscentInPixels() + 4));
        return;
        }

    const TInt rowH = iCjkScreen->HeightInPixels() + 4;
    const TInt vis  = (r.iBr.iY - top) / rowH;
    for (TInt row = 0; row < vis; row++)
        {
        const TInt i = iHistTop + row;
        if (i >= iHistDeck->Count())
            break;
        const TInt y = top + row * rowH;

        if (i == iHistSel)
            {
            gc.SetBrushColor(TRgb(0x99, 0xCC, 0xFF));
            gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
            gc.SetPenStyle(CGraphicsContext::ENullPen);
            gc.DrawRect(TRect(r.iTl.iX, y, r.iBr.iX, y + rowH));
            gc.SetPenStyle(CGraphicsContext::ESolidPen);
            gc.SetBrushStyle(CGraphicsContext::ENullBrush);
            }

        TPtrC h, p, e;
        iHistDeck->Row(i, h, p, e);
        gc.SetPenColor(KRgbBlack);
        gc.UseFont(iCjkScreen);
        gc.DrawText(h, TPoint(left, y + iCjkScreen->AscentInPixels()));
        TInt x = left + iCjkScreen->TextWidthInPixels(h) + 8;
        gc.UseFont(iUi);
        TBuf<32> pb;
        pb.Copy(p.Left(p.Length() > 30 ? 30 : p.Length()));
        gc.DrawText(pb, TPoint(x, y + iUi->AscentInPixels() + 2));
        x += iUi->TextWidthInPixels(pb) + 8;
        TBuf<96> eb;
        eb.Copy(e.Left(e.Length() > 94 ? 94 : e.Length()));
        while (eb.Length() > 0 && x + iUi->TextWidthInPixels(eb) > r.iBr.iX - 2)
            eb.SetLength(eb.Length() - 1);
        gc.DrawText(eb, TPoint(x, y + iUi->AscentInPixels() + 2));
        }
    }

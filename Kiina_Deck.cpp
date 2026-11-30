// Kiina_Deck.cpp
// Loads a UTF-8 tab-separated deck:  hanzi <TAB> pinyin <TAB> gloss

#include "Kiina.h"
#include "Kiina_Util.h"
#include <e32math.h>

// ---------------------------------------------------------------------------

CKiinaDeck* CKiinaDeck::NewL()
    {
    CKiinaDeck* self = new(ELeave) CKiinaDeck();
    CleanupStack::PushL(self);
    self->ConstructL();
    CleanupStack::Pop();
    return self;
    }

CKiinaDeck::CKiinaDeck()
    : iText(NULL), iRecs(NULL), iOrder(NULL), iCount(0), iRawCount(0), iCur(0),
      iShuffled(EFalse)
    {
    }

// True if aExclude already has a card with exactly this hanzi (used to keep
// "Aiemmat" words out of a freshly-loaded quiz deck).
LOCAL_C TBool HasHanzi(const CKiinaDeck* aExclude, const TDesC& aHan)
    {
    if (!aExclude)
        return EFalse;
    const TInt n = aExclude->Count();
    for (TInt i = 0; i < n; i++)
        {
        TPtrC h, p, e;
        aExclude->Row(i, h, p, e);
        if (h.Compare(aHan) == 0)
            return ETrue;
        }
    return EFalse;
    }

void CKiinaDeck::ConstructL()
    {
    }

CKiinaDeck::~CKiinaDeck()
    {
    User::Free(iRecs);
    User::Free(iOrder);
    delete iText;
    }

TInt CKiinaDeck::Count() const     { return iCount; }
TInt CKiinaDeck::RawCount() const  { return iRawCount; }
TInt CKiinaDeck::Pos() const       { return iCur; }
TBool CKiinaDeck::Shuffled() const { return iShuffled; }

void CKiinaDeck::LoadL(RFs& aFs, const TDesC& aPath, const CKiinaDeck* aExclude)
    {
    User::Free(iRecs);   iRecs  = NULL;
    User::Free(iOrder);  iOrder = NULL;
    delete iText;        iText  = NULL;
    iCount = 0;
    iRawCount = 0;
    iCur = 0;
    iShuffled = EFalse;

    RFile file;
    User::LeaveIfError(file.Open(aFs, aPath, EFileRead | EFileShareReadersOnly));
    CleanupClosePushL(file);

    TInt size = 0;
    User::LeaveIfError(file.Size(size));

    HBufC8* raw = HBufC8::NewLC(size > 0 ? size : 1);
    TPtr8 rawp = raw->Des();
    User::LeaveIfError(file.Read(rawp));

    iText = HBufC16::NewL(rawp.Length() + 1);
    TPtr16 tp = iText->Des();
    KiinaUtf8ToUtf16(rawp, tp);

    CleanupStack::PopAndDestroy(raw);
    CleanupStack::PopAndDestroy(&file);

    const TText* p = iText->Ptr();
    const TInt len = iText->Length();

    // upper bound on card count = number of lines
    TInt maxLines = 1;
    for (TInt s = 0; s < len; s++)
        if (p[s] == '\n')
            maxLines++;

    iRecs  = (TRec*) User::AllocL(maxLines * sizeof(TRec));
    iOrder = (TInt*) User::AllocL(maxLines * sizeof(TInt));

    TInt lineStart = (len > 0 && p[0] == 0xFEFF) ? 1 : 0;   // skip UTF-8 BOM
    for (TInt i = 0; i <= len; i++)
        {
        if (i == len || p[i] == '\n')
            {
            TInt lineEnd = i;
            if (lineEnd > lineStart && p[lineEnd - 1] == '\r')
                lineEnd--;

            if (lineEnd > lineStart && p[lineStart] != '#')
                {
                TInt t1 = -1;
                TInt t2 = -1;
                for (TInt j = lineStart; j < lineEnd; j++)
                    {
                    if (p[j] == '\t')
                        {
                        if (t1 < 0)      t1 = j;
                        else if (t2 < 0) { t2 = j; break; }
                        }
                    }

                TInt hOff = lineStart;
                TInt hEnd = (t1 >= 0) ? t1 : lineEnd;
                TInt pOff = (t1 >= 0) ? t1 + 1 : lineEnd;
                TInt pEnd = (t2 >= 0) ? t2 : lineEnd;
                TInt eOff = (t2 >= 0) ? t2 + 1 : lineEnd;
                TInt eEnd = lineEnd;

                if (hEnd > hOff)
                    {
                    iRawCount++;
                    TPtrC han(p + hOff, hEnd - hOff);
                    if (!HasHanzi(aExclude, han))
                        {
                        TRec& r = iRecs[iCount++];
                        r.iHanOff = hOff; r.iHanLen = hEnd - hOff;
                        r.iPinOff = pOff; r.iPinLen = pEnd - pOff;
                        r.iEngOff = eOff; r.iEngLen = eEnd - eOff;
                        }
                    }
                }
            lineStart = i + 1;
            }
        }

    for (TInt k = 0; k < iCount; k++)
        iOrder[k] = k;
    }

void CKiinaDeck::Move(TInt aDelta)
    {
    if (iCount == 0)
        return;
    TInt n = (iCur + aDelta) % iCount;
    if (n < 0)
        n += iCount;
    iCur = n;
    }

void CKiinaDeck::ShuffleL(TInt64 aSeed)
    {
    for (TInt i = iCount - 1; i > 0; i--)
        {
        TInt j = Math::Rand(aSeed) % (i + 1);
        TInt tmp = iOrder[i];
        iOrder[i] = iOrder[j];
        iOrder[j] = tmp;
        }
    iShuffled = ETrue;
    iCur = 0;
    }

void CKiinaDeck::ResetOrder()
    {
    for (TInt i = 0; i < iCount; i++)
        iOrder[i] = i;
    iShuffled = EFalse;
    iCur = 0;
    }

// Remove the card at iCur from the play order (the underlying iRecs/iText are
// left intact - a reload restores the full deck). The next card slides into
// iCur; past the end we wrap to the front so the remaining cards keep cycling.
void CKiinaDeck::RemoveCurrent()
    {
    if (iCount == 0)
        return;
    for (TInt i = iCur; i < iCount - 1; i++)
        iOrder[i] = iOrder[i + 1];
    iCount--;
    if (iCur >= iCount)
        iCur = 0;
    }

void CKiinaDeck::Current(TPtrC& aHan, TPtrC& aPin, TPtrC& aEng) const
    {
    if (iCount == 0 || !iText)
        {
        aHan.Set(KNullDesC);
        aPin.Set(KNullDesC);
        aEng.Set(KNullDesC);
        return;
        }
    const TRec& r = iRecs[iOrder[iCur]];
    const TText* base = iText->Ptr();
    aHan.Set(base + r.iHanOff, r.iHanLen);
    aPin.Set(base + r.iPinOff, r.iPinLen);
    aEng.Set(base + r.iEngOff, r.iEngLen);
    }

void CKiinaDeck::Row(TInt aIndex, TPtrC& aHan, TPtrC& aPin, TPtrC& aEng) const
    {
    if (aIndex < 0 || aIndex >= iCount || !iText)
        {
        aHan.Set(KNullDesC);
        aPin.Set(KNullDesC);
        aEng.Set(KNullDesC);
        return;
        }
    const TRec& r = iRecs[aIndex];
    const TText* base = iText->Ptr();
    aHan.Set(base + r.iHanOff, r.iHanLen);
    aPin.Set(base + r.iPinOff, r.iPinLen);
    aEng.Set(base + r.iEngOff, r.iEngLen);
    }

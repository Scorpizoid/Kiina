// Kiina_Article.cpp
// Loads a UTF-8, tab-separated reading text (word tokens in reading order).

#include "Kiina.h"
#include "Kiina_Util.h"

const TText KParaMark = 0x00B6;   // '¶'

CKiinaArticle* CKiinaArticle::NewL()
    {
    CKiinaArticle* self = new(ELeave) CKiinaArticle();
    CleanupStack::PushL(self);
    self->ConstructL();
    CleanupStack::Pop();
    return self;
    }

CKiinaArticle::CKiinaArticle()
    : iText(NULL), iToks(NULL), iCount(0), iCur(0), iTitleOff(0), iTitleLen(0)
    {
    }

void CKiinaArticle::ConstructL()
    {
    }

CKiinaArticle::~CKiinaArticle()
    {
    User::Free(iToks);
    delete iText;
    }

TInt CKiinaArticle::Count() const { return iCount; }
TInt CKiinaArticle::Cur() const   { return iCur; }

TBool CKiinaArticle::IsBreak(TInt aIndex) const
    {
    if (aIndex < 0 || aIndex >= iCount)
        return EFalse;
    return (iToks[aIndex].iFlags & EFlagBreak) != 0;
    }

TBool CKiinaArticle::IsWord(TInt aIndex) const
    {
    if (aIndex < 0 || aIndex >= iCount)
        return EFalse;
    return !(iToks[aIndex].iFlags & EFlagBreak) && iToks[aIndex].iPinLen > 0;
    }

void CKiinaArticle::Han(TInt aIndex, TPtrC& aOut) const
    {
    if (aIndex < 0 || aIndex >= iCount || !iText)
        { aOut.Set(KNullDesC); return; }
    aOut.Set(iText->Ptr() + iToks[aIndex].iHanOff, iToks[aIndex].iHanLen);
    }

void CKiinaArticle::Pin(TInt aIndex, TPtrC& aOut) const
    {
    if (aIndex < 0 || aIndex >= iCount || !iText)
        { aOut.Set(KNullDesC); return; }
    aOut.Set(iText->Ptr() + iToks[aIndex].iPinOff, iToks[aIndex].iPinLen);
    }

void CKiinaArticle::Eng(TInt aIndex, TPtrC& aOut) const
    {
    if (aIndex < 0 || aIndex >= iCount || !iText)
        { aOut.Set(KNullDesC); return; }
    aOut.Set(iText->Ptr() + iToks[aIndex].iEngOff, iToks[aIndex].iEngLen);
    }

void CKiinaArticle::Title(TPtrC& aOut) const
    {
    if (!iText || iTitleLen <= 0)
        { aOut.Set(KNullDesC); return; }
    aOut.Set(iText->Ptr() + iTitleOff, iTitleLen);
    }

void CKiinaArticle::SetCur(TInt aIndex)
    {
    if (iCount == 0)
        return;
    if (aIndex < 0)
        aIndex = 0;
    if (aIndex >= iCount)
        aIndex = iCount - 1;
    if (!IsWord(aIndex))
        {
        TInt j = aIndex;
        while (j < iCount && !IsWord(j))
            j++;
        if (j >= iCount)
            {
            j = aIndex;
            while (j >= 0 && !IsWord(j))
                j--;
            }
        if (j >= 0 && j < iCount)
            aIndex = j;
        }
    iCur = aIndex;
    }

void CKiinaArticle::MoveWord(TInt aDir)
    {
    if (iCount == 0)
        return;
    const TInt step = (aDir >= 0) ? 1 : -1;
    TInt i = iCur;
    for (;;)
        {
        i += step;
        if (i < 0 || i >= iCount)
            return;                        // stay put at the ends
        if (IsWord(i))
            { iCur = i; return; }
        }
    }

void CKiinaArticle::LoadL(RFs& aFs, const TDesC& aPath)
    {
    User::Free(iToks);  iToks = NULL;
    delete iText;       iText = NULL;
    iCount = 0;
    iCur = 0;
    iTitleOff = 0;
    iTitleLen = 0;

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

    TInt maxLines = 1;
    for (TInt s = 0; s < len; s++)
        if (p[s] == '\n')
            maxLines++;

    iToks = (TTok*) User::AllocL(maxLines * sizeof(TTok));

    TInt lineStart = 0;
    for (TInt i = 0; i <= len; i++)
        {
        if (i != len && p[i] != '\n')
            continue;

        TInt lineEnd = i;
        if (lineEnd > lineStart && p[lineEnd - 1] == '\r')
            lineEnd--;

        if (lineEnd <= lineStart)
            { lineStart = i + 1; continue; }            // blank line

        // find up to two tabs
        TInt t1 = -1, t2 = -1;
        for (TInt j = lineStart; j < lineEnd; j++)
            {
            if (p[j] == '\t')
                {
                if (t1 < 0)      t1 = j;
                else if (t2 < 0) { t2 = j; break; }
                }
            }

        if (p[lineStart] == '#')
            {
            // #key <TAB> value   - capture "title"
            if (t1 > lineStart + 1)
                {
                TPtrC key(p + lineStart + 1, t1 - (lineStart + 1));
                if (key.Compare(_L("title")) == 0)
                    {
                    iTitleOff = t1 + 1;
                    iTitleLen = lineEnd - (t1 + 1);
                    }
                }
            lineStart = i + 1;
            continue;
            }

        TInt hOff = lineStart;
        TInt hEnd = (t1 >= 0) ? t1 : lineEnd;
        TInt pOff = (t1 >= 0) ? t1 + 1 : lineEnd;
        TInt pEnd = (t2 >= 0) ? t2 : lineEnd;
        TInt eOff = (t2 >= 0) ? t2 + 1 : lineEnd;
        TInt eEnd = lineEnd;

        TTok& tok = iToks[iCount];
        tok.iHanOff = hOff; tok.iHanLen = hEnd - hOff;
        tok.iPinOff = pOff; tok.iPinLen = pEnd - pOff;
        tok.iEngOff = eOff; tok.iEngLen = eEnd - eOff;
        tok.iFlags  = 0;

        if (tok.iHanLen == 1 && p[hOff] == KParaMark)
            {
            tok.iFlags = EFlagBreak;
            tok.iHanLen = 0;
            }
        else if (tok.iHanLen <= 0)
            {
            lineStart = i + 1;
            continue;                                   // nothing to show
            }

        iCount++;
        lineStart = i + 1;
        }

    // start the cursor on the first real word
    iCur = 0;
    for (TInt k = 0; k < iCount; k++)
        if (IsWord(k)) { iCur = k; break; }
    }

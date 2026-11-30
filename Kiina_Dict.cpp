// Kiina_Dict.cpp
// On-disk binary search over KIINA.DIC (built by build_dict.py).

#include "Kiina.h"

LOCAL_C TUint Le16(const TUint8* p)
    {
    return (TUint)p[0] | ((TUint)p[1] << 8);
    }

LOCAL_C TUint Le32(const TUint8* p)
    {
    return (TUint)p[0] | ((TUint)p[1] << 8)
         | ((TUint)p[2] << 16) | ((TUint)p[3] << 24);
    }

// ---------------------------------------------------------------------------

CKiinaDict* CKiinaDict::NewL()
    {
    CKiinaDict* self = new(ELeave) CKiinaDict();
    CleanupStack::PushL(self);
    self->ConstructL();
    CleanupStack::Pop();
    return self;
    }

CKiinaDict::CKiinaDict()
    : iOpen(EFalse), iCount(0), iKeyLen(0), iIdxOff(0), iRecOff(0),
      iFileSize(0), iEngCount(0), iEngIdxOff(0), iPostOff(0),
      iHasEng(EFalse), iLastEng(EFalse), iBlock(NULL), iResN(0)
    {
    }

void CKiinaDict::ConstructL()
    {
    iBlock = HBufC8::NewL(KBlockMax);
    }

CKiinaDict::~CKiinaDict()
    {
    if (iOpen)
        iFile.Close();
    delete iBlock;
    }

TBool CKiinaDict::IsOpen() const        { return iOpen; }
TInt  CKiinaDict::Count() const         { return iResN; }
TBool CKiinaDict::LastWasEnglish() const { return iLastEng; }

void CKiinaDict::OpenL(RFs& aFs, const TDesC& aPath)
    {
    if (iOpen)
        {
        iFile.Close();
        iOpen = EFalse;
        }
    iResN = 0;

    RFile f;
    User::LeaveIfError(f.Open(aFs, aPath, EFileRead | EFileShareReadersOnly));
    CleanupClosePushL(f);

    TInt sz = 0;
    User::LeaveIfError(f.Size(sz));

    TBuf8<32> hdr;
    User::LeaveIfError(f.Read(0, hdr, 32));
    if (hdr.Length() < 20
        || hdr[0] != 'K' || hdr[1] != 'D' || hdr[2] != 'I' || hdr[3] != 'C')
        User::Leave(KErrCorrupt);

    const TUint8* p = hdr.Ptr();
    const TInt ver    = (TInt) Le16(p + 4);
    const TInt keyLen = (TInt) Le16(p + 6);
    const TInt count  = (TInt) Le32(p + 8);
    const TInt idxOff = (TInt) Le32(p + 12);
    const TInt recOff = (TInt) Le32(p + 16);
    if (keyLen <= 0 || keyLen > 28 || count <= 0
        || idxOff < 32 || recOff <= idxOff || recOff > sz)
        User::Leave(KErrCorrupt);

    TInt engCount = 0, engIdxOff = 0, postOff = 0;
    if (ver >= 2)
        {
        engCount  = (TInt) Le32(p + 20);
        engIdxOff = (TInt) Le32(p + 24);
        postOff   = (TInt) Le32(p + 28);
        }

    CleanupStack::Pop();          // keep f open, hand it to iFile
    iFile = f;
    iFileSize  = sz;
    iKeyLen    = keyLen;
    iCount     = count;
    iIdxOff    = idxOff;
    iRecOff    = recOff;
    iEngCount  = engCount;
    iEngIdxOff = engIdxOff;
    iPostOff   = postOff;
    iHasEng = (engCount > 0 && engIdxOff >= recOff && postOff > engIdxOff
               && postOff <= sz);
    iOpen   = ETrue;
    }

void CKiinaDict::SearchL(const TDesC& aQuery)
    {
    iResN = 0;
    iLastEng = EFalse;
    iBlock->Des().Zero();          // AppendRecordL (English path) appends to this
    if (!iOpen)
        return;

    SearchPinyinL(aQuery);
    if (iResN == 0 && iHasEng)
        {
        SearchEnglishL(aQuery);
        iLastEng = (iResN > 0);
        }
    }

// Does record pinyin aPin (e.g. "Zhong1 guo2") match query aReq (e.g. "hao3",
// "zhongguo2", "zhong1guo2") as a prefix?  Compares only [a-z1-5], case-folded;
// a tone digit in the record is skipped wherever the query didn't give one, so
// partly-toned queries still work.
LOCAL_C TBool ToneMatch(const TUint8* aPin, TInt aLen, const TDesC8& aReq)
    {
    TInt qi = 0;
    TInt i = 0;
    while (i < aLen && qi < aReq.Length())
        {
        TUint c = aPin[i];
        if (c >= 'A' && c <= 'Z')
            c += 32;
        const TBool recLetter = (c >= 'a' && c <= 'z');
        const TBool recDigit  = (c >= '1' && c <= '5');
        if (!recLetter && !recDigit)
            { i++; continue; }                       // skip spaces etc

        const TUint qc = (TUint) aReq[qi];
        const TBool qDigit = (qc >= '1' && qc <= '5');

        if (recDigit && !qDigit)
            { i++; continue; }                       // record tone, query silent -> ok

        if (qc != c)
            return EFalse;
        i++;
        qi++;
        }
    return qi == aReq.Length();
    }

// read one record from the file into iBlock, appending an iRes entry
void CKiinaDict::AppendRecordL(TInt aFileOff, const TDesC8* aToneReq)
    {
    if (iResN >= KMaxResults)
        return;
    TBuf8<8> hb;
    User::LeaveIfError(iFile.Read(aFileOff, hb, 6));
    if (hb.Length() < 6)
        return;
    const TUint8* p = hb.Ptr();
    const TInt hanU = (TInt) Le16(p);
    const TInt pinB = (TInt) Le16(p + 2);
    const TInt engB = (TInt) Le16(p + 4);
    TInt recLen = 6 + hanU * 2 + pinB + engB;
    if (recLen & 1)
        recLen++;                       // records are even-aligned on disk
    if (recLen > 240)
        return;

    TBuf8<240> tmp;
    User::LeaveIfError(iFile.Read(aFileOff, tmp, recLen));
    if (tmp.Length() < recLen)
        return;

    if (aToneReq && !ToneMatch(tmp.Ptr() + 6 + hanU * 2, pinB, *aToneReq))
        return;

    TPtr8 bb = iBlock->Des();
    if (bb.Length() + recLen > KBlockMax)
        return;

    const TInt at = bb.Length();
    bb.Append(tmp);

    iRes[iResN].iOff  = at;
    iRes[iResN].iHanU = hanU;
    iRes[iResN].iPinB = pinB;
    iRes[iResN].iEngB = engB;
    iResN++;
    }

// English: word-prefix over the inverted index -> posting lists of records
void CKiinaDict::SearchEnglishL(const TDesC& aQuery)
    {
    TBuf8<32> q;
    for (TInt i = 0; i < aQuery.Length() && q.Length() < 20; i++)
        {
        TUint c = aQuery[i];
        if (c >= 'A' && c <= 'Z')
            c += 32;
        if (c >= 'a' && c <= 'z')
            q.Append((TUint8) c);
        }
    if (q.Length() < 2)
        return;

    const TInt stride = 20 + 8;         // engKeyLen + postOff + postCount
    const TInt n = iEngCount;
    TBuf8<32> wb;

    TInt lo = 0, hi = n;
    while (lo < hi)
        {
        const TInt mid = (lo + hi) >> 1;
        User::LeaveIfError(iFile.Read(iEngIdxOff + mid * stride, wb, 20));
        TInt wl = 0;
        while (wl < wb.Length() && wb[wl] != 0)
            wl++;
        TPtrC8 w(wb.Ptr(), wl);
        if (w.Compare(q) < 0)
            lo = mid + 1;
        else
            hi = mid;
        }

    TInt seen[KMaxResults];
    TInt words = 0;
    for (TInt j = lo; j < n && words < KEngWordScan && iResN < KMaxResults; j++)
        {
        TBuf8<32> e;
        User::LeaveIfError(iFile.Read(iEngIdxOff + j * stride, e, stride));
        TInt wl = 0;
        while (wl < 20 && e[wl] != 0)
            wl++;
        TPtrC8 w(e.Ptr(), wl);
        if (w.Length() < q.Length() || w.Left(q.Length()).Compare(q) != 0)
            break;
        words++;

        const TInt postOff = (TInt) Le32(e.Ptr() + 20);
        TInt postCnt = (TInt) Le32(e.Ptr() + 24);
        TInt take = KMaxResults - iResN;
        if (take > 10)
            take = 10;                  // spread the budget across prefix words
        if (take > postCnt)
            take = postCnt;

        HBufC8* pl = HBufC8::NewLC(take * 4);
        TPtr8 plp = pl->Des();
        User::LeaveIfError(iFile.Read(postOff, plp, take * 4));
        for (TInt k = 0; k < take && iResN < KMaxResults; k++)
            {
            const TInt ro = (TInt) Le32(plp.Ptr() + k * 4);
            TBool dup = EFalse;
            for (TInt s = 0; s < iResN; s++)
                if (seen[s] == ro) { dup = ETrue; break; }
            if (dup)
                continue;
            const TInt before = iResN;
            AppendRecordL(ro, NULL);
            if (iResN > before)
                seen[before] = ro;
            }
        CleanupStack::PopAndDestroy(pl);
        }
    }

void CKiinaDict::SearchPinyinL(const TDesC& aQuery)
    {
    // q      = bare key (letters only, for the index lookup)
    // iQTone = letters + tone digits 1-5, for filtering ("hao3", "zhong1guo")
    TBuf8<32> q;
    iQTone.Zero();
    for (TInt i = 0; i < aQuery.Length() && iQTone.Length() < 28; i++)
        {
        TUint c = aQuery[i];
        if (c >= 'A' && c <= 'Z')
            c += 32;
        if (c >= 'a' && c <= 'z')
            {
            if (q.Length() < 28)
                q.Append((TUint8) c);
            iQTone.Append((TUint8) c);
            }
        else if (c >= '1' && c <= '5')
            iQTone.Append((TUint8) c);
        }
    if (q.Length() == 0)
        return;
    const TBool hasTone = (iQTone.Length() > q.Length());

    const TInt stride = iKeyLen + 4;
    TBuf8<32> kb;
    TInt j;                       // hoisted: VC6 leaks for-scope; two j-loops below

    // lower_bound: first index entry whose key >= q
    TInt lo = 0;
    TInt hi = iCount;
    while (lo < hi)
        {
        TInt mid = (lo + hi) >> 1;
        User::LeaveIfError(iFile.Read(iIdxOff + mid * stride, kb, iKeyLen));
        TInt kl = 0;
        while (kl < kb.Length() && kb[kl] != 0)
            kl++;
        TPtrC8 key(kb.Ptr(), kl);
        if (key.Compare(q) < 0)
            lo = mid + 1;
        else
            hi = mid;
        }
    if (lo >= iCount)
        return;

    // pull a run of index entries; when tone-filtering we may need to look at
    // more candidates to still fill the result list
    const TInt scanCap = hasTone ? 200 : KScanMax;
    TInt scan = iCount - lo;
    if (scan > scanCap)
        scan = scanCap;

    HBufC8* idxBuf = HBufC8::NewLC(scan * stride);
    TPtr8 ib = idxBuf->Des();
    User::LeaveIfError(iFile.Read(iIdxOff + lo * stride, ib, scan * stride));

    if (hasTone)
        {
        // read each candidate record and keep it only if the tones match
        for (j = 0; j < scan && iResN < KMaxResults; j++)
            {
            const TUint8* e = ib.Ptr() + j * stride;
            TInt kl = 0;
            while (kl < iKeyLen && e[kl] != 0)
                kl++;
            TPtrC8 key(e, kl);
            if (key.Length() < q.Length() || key.Left(q.Length()).Compare(q) != 0)
                break;
            AppendRecordL((TInt) Le32(e + iKeyLen), &iQTone);
            }
        CleanupStack::PopAndDestroy(idxBuf);
        return;
        }

    TInt recOff[KMaxResults];
    TInt got = 0;
    for (j = 0; j < scan && got < KMaxResults; j++)
        {
        const TUint8* e = ib.Ptr() + j * stride;
        TInt kl = 0;
        while (kl < iKeyLen && e[kl] != 0)
            kl++;
        TPtrC8 key(e, kl);
        if (key.Length() < q.Length() || key.Left(q.Length()).Compare(q) != 0)
            break;
        recOff[got++] = (TInt) Le32(e + iKeyLen);
        }
    CleanupStack::PopAndDestroy(idxBuf);

    if (got == 0)
        return;

    // records for those entries are contiguous from recOff[0]
    const TInt blockStart = recOff[0];
    TInt want = iFileSize - blockStart;
    if (want > KBlockMax)
        want = KBlockMax;

    TPtr8 bb = iBlock->Des();
    User::LeaveIfError(iFile.Read(blockStart, bb, want));
    const TInt avail = bb.Length();

    for (TInt r = 0; r < got; r++)
        {
        const TInt off = recOff[r] - blockStart;
        if (off < 0 || off + 6 > avail)
            break;
        const TUint8* rp = bb.Ptr() + off;
        const TInt hanU = (TInt) Le16(rp);
        const TInt pinB = (TInt) Le16(rp + 2);
        const TInt engB = (TInt) Le16(rp + 4);
        if (off + 6 + hanU * 2 + pinB + engB > avail)
            break;
        iRes[iResN].iOff  = off;
        iRes[iResN].iHanU = hanU;
        iRes[iResN].iPinB = pinB;
        iRes[iResN].iEngB = engB;
        iResN++;
        }
    }

void CKiinaDict::Han(TInt aIndex, TPtrC16& aOut) const
    {
    if (aIndex < 0 || aIndex >= iResN)
        { aOut.Set(KNullDesC); return; }
    const TRes& r = iRes[aIndex];
    aOut.Set((const TUint16*)(iBlock->Ptr() + r.iOff + 6), r.iHanU);
    }

void CKiinaDict::Pin(TInt aIndex, TPtrC8& aOut) const
    {
    if (aIndex < 0 || aIndex >= iResN)
        { aOut.Set(KNullDesC8); return; }
    const TRes& r = iRes[aIndex];
    aOut.Set(iBlock->Ptr() + r.iOff + 6 + r.iHanU * 2, r.iPinB);
    }

void CKiinaDict::Eng(TInt aIndex, TPtrC8& aOut) const
    {
    if (aIndex < 0 || aIndex >= iResN)
        { aOut.Set(KNullDesC8); return; }
    const TRes& r = iRes[aIndex];
    aOut.Set(iBlock->Ptr() + r.iOff + 6 + r.iHanU * 2 + r.iPinB, r.iEngB);
    }

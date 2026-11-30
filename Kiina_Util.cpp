// Kiina_Util.cpp

#include "Kiina_Util.h"

void KiinaUtf8ToUtf16(const TDesC8& aIn, TDes16& aOut)
    {
    aOut.Zero();
    const TInt n = aIn.Length();
    TInt i = 0;
    while (i < n)
        {
        TUint c = aIn[i++];
        TUint cp;
        TInt extra;
        if (c < 0x80)                { cp = c;        extra = 0; }
        else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
        else                         { cp = 0xFFFD;   extra = 0; }

        while (extra-- > 0)
            {
            if (i >= n) { cp = 0xFFFD; break; }
            TUint cc = aIn[i];
            if ((cc & 0xC0) != 0x80) { cp = 0xFFFD; break; }
            cp = (cp << 6) | (cc & 0x3F);
            i++;
            }

        if (cp > 0xFFFF)
            cp = 0xFFFD;
        if (aOut.Length() == 0 && cp == 0xFEFF)
            continue;                       // drop BOM
        if (aOut.Length() < aOut.MaxLength())
            aOut.Append((TText)cp);
        }
    }

void KiinaUtf16ToUtf8(const TDesC16& aIn, TDes8& aOut)
    {
    aOut.Zero();
    for (TInt i = 0; i < aIn.Length(); i++)
        {
        const TUint cp = aIn[i];
        if (cp < 0x80)
            {
            if (aOut.Length() + 1 > aOut.MaxLength()) break;
            aOut.Append((TUint8) cp);
            }
        else if (cp < 0x800)
            {
            if (aOut.Length() + 2 > aOut.MaxLength()) break;
            aOut.Append((TUint8) (0xC0 | (cp >> 6)));
            aOut.Append((TUint8) (0x80 | (cp & 0x3F)));
            }
        else
            {
            if (aOut.Length() + 3 > aOut.MaxLength()) break;
            aOut.Append((TUint8) (0xE0 | (cp >> 12)));
            aOut.Append((TUint8) (0x80 | ((cp >> 6) & 0x3F)));
            aOut.Append((TUint8) (0x80 | (cp & 0x3F)));
            }
        }
    }

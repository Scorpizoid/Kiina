// Kiina_Util.h

#ifndef __KIINA_UTIL_H__
#define __KIINA_UTIL_H__

#include <e32std.h>

// Decode UTF-8 bytes into UTF-16. aOut must have capacity >= aIn.Length().
// A leading U+FEFF BOM is dropped. Non-BMP code points become U+FFFD.
void KiinaUtf8ToUtf16(const TDesC8& aIn, TDes16& aOut);

// Encode UTF-16 (BMP only) into UTF-8. aOut needs capacity >= 3*aIn.Length().
void KiinaUtf16ToUtf8(const TDesC16& aIn, TDes8& aOut);

#endif // __KIINA_UTIL_H__

// Kiina_Application.cpp

#include "Kiina.h"

const TUid KUidKiinaApp = { 0x01000A11 };   // must match UID3 in Kiina.mmp

TUid CKiinaApplication::AppDllUid() const
    {
    return KUidKiinaApp;
    }

CApaDocument* CKiinaApplication::CreateDocumentL()
    {
    return CKiinaDocument::NewL(*this);
    }

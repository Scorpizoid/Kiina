// Kiina_Main.cpp
// Polymorphic DLL entry points

#include "Kiina.h"

EXPORT_C CApaApplication* NewApplication()
    {
    return new CKiinaApplication;
    }

GLDEF_C TInt E32Dll(TDllReason /*aReason*/)
    {
    return KErrNone;
    }

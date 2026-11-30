// Kiina_Document.cpp

#include "Kiina.h"

CKiinaDocument* CKiinaDocument::NewL(CEikApplication& aApp)
    {
    CKiinaDocument* self = new(ELeave) CKiinaDocument(aApp);
    CleanupStack::PushL(self);
    self->ConstructL();
    CleanupStack::Pop();
    return self;
    }

CKiinaDocument::CKiinaDocument(CEikApplication& aApp)
    : CEikDocument(aApp)
    {
    }

CKiinaDocument::~CKiinaDocument()
    {
    }

void CKiinaDocument::ConstructL()
    {
    }

CEikAppUi* CKiinaDocument::CreateAppUiL()
    {
    return new(ELeave) CKiinaAppUi;
    }

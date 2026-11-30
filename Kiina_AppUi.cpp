// Kiina_AppUi.cpp

#include "Kiina.h"

void CKiinaAppUi::ConstructL()
    {
    BaseConstructL();
    iView = CKiinaAppView::NewL(ClientRect());
    AddToStackL(iView);
    }

CKiinaAppUi::~CKiinaAppUi()
    {
    if (iView)
        {
        iView->SaveState();
        RemoveFromStack(iView);
        delete iView;
        }
    }

void CKiinaAppUi::HandleCommandL(TInt aCommand)
    {
    switch (aCommand)
        {
        case EKiinaCmdInfo:          iView->Flip();          break;
        case EKiinaCmdNext:          iView->Step(1);         break;
        case EKiinaCmdPrev:          iView->Step(-1);        break;
        case EKiinaCmdHome:          iView->SetModeHome();   break;
        case EKiinaCmdModeCards:     iView->SetModeCardPick(); break;
        case EKiinaCmdModeReader:    iView->SetModeReader(); break;
        case EKiinaCmdModeDict:      iView->SetModeDict();   break;
        case EKiinaCmdClear:         iView->ClearQuery();    break;
        case EKiinaCmdAddWord:       iView->AddCurrentWordL(); break;
        case EKiinaCmdMarkFix:       iView->MarkWordForEditL(); break;
        case EKiinaCmdShowFixList:   iView->SetModeFixList();   break;
        case EKiinaCmdFixDelete:     iView->FixDeleteSelectedL(); break;
        case EKiinaCmdShuffle:       iView->ShuffleL();      break;
        case EKiinaCmdResetOrder:    iView->ResetOrder();    break;
        case EKiinaCmdReloadDeck:    iView->ReloadDeck();    break;
        case EKiinaCmdReloadArticle: iView->ReloadArticle(); break;

        case EKiinaCmdAbout:
            // one literal (adjacent-literal concat would break the _L macro);
            // \n gives line breaks in the info dialog
            iEikonEnv->InfoWinL(_L("Kiina"),
                _L("Home + pinyin quiz + news reader + dictionary.\n\nFlashcards: type the pinyin, Tarkista checks it.\nArrows = move   Backspace = back"));
            break;

        case EEikCmdExit:
            Exit();
            break;

        default:
            break;
        }
    }

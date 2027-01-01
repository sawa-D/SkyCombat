#include "SkyPlayerController.h"

#include "../Flight/SkyCombatGameMode.h"
#include "../Flight/SkyFlightHUD.h"
#include "InputKeyEventArgs.h"
#include "Kismet/KismetSystemLibrary.h"
#include "SkySortie.h"

ASkyPlayerController::ASkyPlayerController()
{
    bShouldPerformFullTickWhenPaused = true;
}

ASkySortie* ASkyPlayerController::GetSortie() const
{
    const ASkyCombatGameMode* Mode = GetWorld()->GetAuthGameMode<ASkyCombatGameMode>();
    return Mode ? Mode->GetSortie() : nullptr;
}

void ASkyPlayerController::PlayerTick(float DeltaTime)
{
    Super::PlayerTick(DeltaTime);
    const ASkySortie* Sortie = GetSortie();
    const bool bResult = Sortie && Sortie->GetState() == ESkySortieState::Result;
    if (bResult && Menu != ESkyMenu::Result)
    {
        OpenMenu(ESkyMenu::Result);
    }
    else if (!bResult && Menu == ESkyMenu::Result)
    {
        CloseMenu();
    }
}

TArray<FString> ASkyPlayerController::GetMenuItems() const
{
    switch (Menu)
    {
    case ESkyMenu::Pause:
        return { TEXT("続ける"), TEXT("最初からやり直す"), TEXT("ゲームを終了") };
    case ESkyMenu::Result:
        return { TEXT("もう一度"), TEXT("終了") };
    default:
        return {};
    }
}

void ASkyPlayerController::OpenMenu(ESkyMenu NewMenu)
{
    Menu = NewMenu;
    Selected = 0;
    OpenedAt = FPlatformTime::Seconds();
    SetPause(true);
    if (ASkyCombatGameMode* Mode = GetWorld()->GetAuthGameMode<ASkyCombatGameMode>())
    {
        // The music plays on behind the results.
        Mode->SetMusicPaused(Menu == ESkyMenu::Pause);
    }
    FInputModeGameAndUI Mode;
    Mode.SetHideCursorDuringCapture(false);
    SetInputMode(Mode);
    SetShowMouseCursor(true);
}

void ASkyPlayerController::CloseMenu()
{
    Menu = ESkyMenu::None;
    SetPause(false);
    if (ASkyCombatGameMode* Mode = GetWorld()->GetAuthGameMode<ASkyCombatGameMode>())
    {
        Mode->SetMusicPaused(false);
    }
    SetInputMode(FInputModeGameOnly());
    SetShowMouseCursor(false);
    // The button that chose must not fire the gun as well.
    FlushPressedKeys();
}

void ASkyPlayerController::Choose()
{
    const int32 Chosen = Selected;
    const bool bRestart = Menu == ESkyMenu::Pause ? Chosen == 1 : Chosen == 0;
    const bool bQuit = Chosen == GetMenuItems().Num() - 1;
    if (bQuit)
    {
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        return;
    }
    ASkySortie* Sortie = GetSortie();
    if (bRestart && Sortie)
    {
        Sortie->Restart();
    }
    CloseMenu();
}

bool ASkyPlayerController::PressMenuKey(FKey Key)
{
    const bool bPauseKey = Key == EKeys::Gamepad_Special_Right || Key == EKeys::P || Key == EKeys::Escape;
    if (Menu == ESkyMenu::None)
    {
        const ASkySortie* Sortie = GetSortie();
        if (bPauseKey && Sortie && Sortie->GetState() != ESkySortieState::Result)
        {
            OpenMenu(ESkyMenu::Pause);
            return true;
        }
        return false;
    }
    if (bPauseKey)
    {
        if (Menu == ESkyMenu::Pause)
        {
            CloseMenu();
        }
        return true;
    }

    const int32 Count = GetMenuItems().Num();
    if (Key == EKeys::Up || Key == EKeys::W || Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_LeftStick_Up)
    {
        Selected = (Selected + Count - 1) % Count;
        return true;
    }
    if (Key == EKeys::Down || Key == EKeys::S || Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_LeftStick_Down)
    {
        Selected = (Selected + 1) % Count;
        return true;
    }

    // Right as well as bottom, because Nintendo and others disagree on which one confirms.
    bool bConfirm = Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::Gamepad_FaceButton_Bottom || Key == EKeys::Gamepad_FaceButton_Right;
    if (Key == EKeys::LeftMouseButton)
    {
        const ASkyFlightHUD* Hud = Cast<ASkyFlightHUD>(GetHUD());
        const int32 Under = Hud ? Hud->GetMenuItemUnderMouse() : INDEX_NONE;
        if (Under != INDEX_NONE)
        {
            Selected = Under;
            bConfirm = true;
        }
    }
    const float Guard = Menu == ESkyMenu::Result ? GetDefault<USkySortieSettings>()->MenuGuardTime : 0.f;
    if (bConfirm && FPlatformTime::Seconds() - OpenedAt >= Guard)
    {
        Choose();
    }
    return bConfirm;
}

bool ASkyPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
    if (Params.Event == IE_Pressed && PressMenuKey(Params.Key))
    {
        return true;
    }
    return Super::InputKey(Params);
}

#include "SkyPlayerController.h"

#include "../Flight/SkyCombatGameMode.h"
#include "../Flight/SkyFlightHUD.h"
#include "InputKeyEventArgs.h"
#include "Kismet/KismetSystemLibrary.h"
#include "SkySortie.h"

namespace
{
    /** Percent. */
    constexpr int32 VolumeStep = 10;

    /** -1 for the keys to the left, 1 for those to the right, otherwise 0. */
    int32 GetSideways(const FKey& Key)
    {
        if (Key == EKeys::Left || Key == EKeys::A || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_LeftStick_Left)
        {
            return -1;
        }
        return Key == EKeys::Right || Key == EKeys::D || Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_LeftStick_Right ? 1 : 0;
    }
}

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

    if (Menu == ESkyMenu::Pause)
    {
        bHearMusic &= IsVolumeItem(Selected);
        if (ASkyCombatGameMode* Mode = GetWorld()->GetAuthGameMode<ASkyCombatGameMode>())
        {
            Mode->SetMusicPaused(!bHearMusic);
        }
    }
}

TArray<FString> ASkyPlayerController::GetMenuItems() const
{
    switch (Menu)
    {
    case ESkyMenu::Pause:
        return { TEXT("続ける"), TEXT("最初からやり直す"), TEXT("操作方法"), TEXT("BGM 音量"),
#if !UE_BUILD_SHIPPING
            TEXT("ボス戦から始める（開発用）"), // DEV ONLY
#endif
            TEXT("ゲームを終了") };
    case ESkyMenu::Result:
        return { TEXT("もう一度"), TEXT("終了") };
    case ESkyMenu::Controls:
        return { TEXT("戻る") };
    default:
        return {};
    }
}

void ASkyPlayerController::OpenMenu(ESkyMenu NewMenu)
{
    Menu = NewMenu;
    Selected = 0;
    bHearMusic = false;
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

void ASkyPlayerController::ShowControls(bool bShow)
{
    Menu = bShow ? ESkyMenu::Controls : ESkyMenu::Pause;
    Selected = bShow ? 0 : ControlsItem;
    bHearMusic = false;
    if (ASkyCombatGameMode* Mode = GetWorld()->GetAuthGameMode<ASkyCombatGameMode>())
    {
        Mode->SetMusicPaused(true);
    }
}

void ASkyPlayerController::Choose()
{
    const int32 Chosen = Selected;
    if (Menu == ESkyMenu::Controls || (Menu == ESkyMenu::Pause && Chosen == ControlsItem))
    {
        ShowControls(Menu == ESkyMenu::Pause);
        return;
    }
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
#if !UE_BUILD_SHIPPING
    else if (Menu == ESkyMenu::Pause && Chosen == BossItem && Sortie) // DEV ONLY
    {
        Sortie->RestartAtBoss();
    }
#endif
    CloseMenu();
}

void ASkyPlayerController::ChangeVolume(int32 Direction)
{
    if (ASkyCombatGameMode* Mode = GetWorld()->GetAuthGameMode<ASkyCombatGameMode>())
    {
        Mode->SetMusicVolume(Mode->GetMusicVolume() + Direction * VolumeStep);
        bHearMusic = true;
    }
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
        else if (Menu == ESkyMenu::Controls)
        {
            ShowControls(false);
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

    if (const int32 Direction = GetSideways(Key); Direction != 0 && IsVolumeItem(Selected))
    {
        ChangeVolume(Direction);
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
            if (const int32 Direction = Hud->GetVolumeArrowUnderMouse(); Direction != 0)
            {
                ChangeVolume(Direction);
            }
        }
    }
    if (IsVolumeItem(Selected))
    {
        // Nothing to confirm here.
        return bConfirm;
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
    // Held down, a key goes on changing the volume, but does nothing else twice.
    const bool bRepeat = Params.Event == IE_Repeat && IsVolumeItem(Selected) && GetSideways(Params.Key) != 0;
    if ((Params.Event == IE_Pressed || bRepeat) && PressMenuKey(Params.Key))
    {
        return true;
    }
    return Super::InputKey(Params);
}

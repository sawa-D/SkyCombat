// Pausing and the menus. Flying itself is in ASkyFlightPawn.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "SkyPlayerController.generated.h"

class ASkySortie;

UENUM(BlueprintType)
enum class ESkyMenu : uint8
{
    None,
    Pause,
    Result,
    /** What every button does; opened from the pause menu. */
    Controls,
};

UCLASS()
class SKYCOMBAT_API ASkyPlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    ASkyPlayerController();

    virtual bool InputKey(const FInputKeyEventArgs& Params) override;
    virtual void PlayerTick(float DeltaTime) override;

    UFUNCTION(BlueprintCallable, Category = "Menu")
    ESkyMenu GetMenu() const { return Menu; }

    /** Place of "controls" in the pause menu. */
    static constexpr int32 ControlsItem = 2;

    /** Place of the music volume in the pause menu. It is changed with left and right instead of being chosen. */
    static constexpr int32 VolumeItem = 3;
    bool IsVolumeItem(int32 Index) const { return Menu == ESkyMenu::Pause && Index == VolumeItem; }

    /** DEV ONLY, not in the version for players (Shipping): place of "start at the boss" in the pause menu. */
    static constexpr int32 BossItem = 4;

    /** What can be chosen, from top to bottom. */
    TArray<FString> GetMenuItems() const;

    UFUNCTION(BlueprintCallable, Category = "Menu")
    int32 GetSelected() const { return Selected; }
    void Select(int32 Index) { Selected = Index; }

    /** A key pressed while flying or in a menu. True when it was meant for the menus. */
    UFUNCTION(BlueprintCallable, Category = "Menu")
    bool PressMenuKey(FKey Key);

private:
    void OpenMenu(ESkyMenu NewMenu);
    void CloseMenu();
    /** From the pause menu to the list of controls, or back. */
    void ShowControls(bool bShow);
    void Choose();
    /** One step down (-1) or up (1). */
    void ChangeVolume(int32 Direction);
    ASkySortie* GetSortie() const;

    ESkyMenu Menu = ESkyMenu::None;
    int32 Selected = 0;
    /** The music, silent in the pause menu, plays from the first change of its volume until something else is selected. */
    bool bHearMusic = false;
    /** Real time, because the game's stands still. */
    double OpenedAt = 0.0;
};

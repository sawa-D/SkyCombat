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
    void Choose();
    ASkySortie* GetSortie() const;

    ESkyMenu Menu = ESkyMenu::None;
    int32 Selected = 0;
    /** Real time, because the game's stands still. */
    double OpenedAt = 0.0;
};

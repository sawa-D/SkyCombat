// Default game mode: starts the player in the air in an ASkyFlightPawn in a sortie, and plays the music.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "SkyCombatGameMode.generated.h"

class ASkySortie;
class UAudioComponent;
class USoundBase;

UCLASS()
class SKYCOMBAT_API ASkyCombatGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ASkyCombatGameMode();

    /** Height (cm) added above the PlayerStart. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0"))
    float StartAltitude = 30000.f;

    /** Plays over and over. Made by Tools/import_music.py; not in Git, because it may not be passed on. */
    UPROPERTY(EditAnywhere, Category = "Music")
    TSoftObjectPtr<USoundBase> Music;

    /** Title of the piece. Its terms of use ask for it to be shown. */
    UPROPERTY(EditAnywhere, Category = "Music")
    FString MusicCredit = TEXT("\u305F\u3063\u305F\u305D\u308C\u3060\u3051\u306E\u7269\u8A9E"); // たったそれだけの物語

    /** Loudness with sky.MusicVolume at 1. Low, because the recording is far louder than the cockpit and must not cover the enemy's engine. */
    UPROPERTY(EditAnywhere, Category = "Music", meta = (ClampMin = "0", ClampMax = "1"))
    float MusicLoudness = 0.18f;

    /** What to credit on screen, or empty when there is no music. */
    FString GetMusicCredit() const;

    virtual void Tick(float DeltaTime) override;

    /** Stops the music where it is, and carries on from there. */
    void SetMusicPaused(bool bPaused);

    /** Loudness of the music in percent of the normal one, 0 to 300. Kept for the next time the game is started. */
    int32 GetMusicVolume() const;
    void SetMusicVolume(int32 Percent);

    ASkySortie* GetSortie() const { return Sortie; }

    /** Begins the sortie and starts the music. */
    virtual void StartPlay() override;

protected:
    virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform) override;

private:
    UPROPERTY(Transient)
    TObjectPtr<UAudioComponent> MusicPlayer;

    UPROPERTY(Transient)
    TObjectPtr<ASkySortie> Sortie;

    bool bHasMusic = false;
    float PlayedVolume = -1.f;
};

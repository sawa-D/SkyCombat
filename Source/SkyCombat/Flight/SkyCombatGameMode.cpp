#include "SkyCombatGameMode.h"

#include "../Sortie/SkyPlayerController.h"
#include "../Sortie/SkySortie.h"
#include "Components/AudioComponent.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/PackageName.h"
#include "SkyFlightHUD.h"
#include "SkyFlightPawn.h"

namespace
{
    TAutoConsoleVariable<float> CVarMusicVolume(TEXT("sky.MusicVolume"), 1.f, TEXT("Loudness of the music: 0 off, 1 normal, up to 2."));
    /** Where the player's choice is kept: Saved/Config, so not in Git. */
    const TCHAR* SettingsSection = TEXT("SkyCombat.Player");
    /** Not "MusicVolume": values kept under that name were shares of a much lower loudness. */
    const TCHAR* MusicVolumeKey = TEXT("MusicLevel");
}

ASkyCombatGameMode::ASkyCombatGameMode()
    : Music(FSoftObjectPath(TEXT("/Game/Music/SW_Music.SW_Music")))
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bTickEvenWhenPaused = true;
    DefaultPawnClass = ASkyFlightPawn::StaticClass();
    PlayerControllerClass = ASkyPlayerController::StaticClass();
    HUDClass = ASkyFlightHUD::StaticClass();
}

void ASkyCombatGameMode::StartPlay()
{
    Super::StartPlay();
    // The player is already in the air by now.
    Sortie = GetWorld()->SpawnActor<ASkySortie>();

    float KeptVolume = 1.f;
    if (GConfig->GetFloat(SettingsSection, MusicVolumeKey, KeptVolume, GGameUserSettingsIni))
    {
        CVarMusicVolume->Set(KeptVolume, ECVF_SetByConsole);
    }

    // Checked first, so that a copy without the music starts without errors.
    USoundBase* Piece = FPackageName::DoesPackageExist(Music.GetLongPackageName()) ? Music.LoadSynchronous() : nullptr;
    bHasMusic = Piece != nullptr;
    if (Piece)
    {
        // Keeps its place while turned down to nothing.
        Piece->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
        MusicPlayer = UGameplayStatics::CreateSound2D(this, Piece, 1.f, 1.f, 0.f, nullptr, false, false);
    }
    if (MusicPlayer)
    {
        PlayedVolume = MusicLoudness * FMath::Clamp(CVarMusicVolume.GetValueOnGameThread(), 0.f, 2.f);
        MusicPlayer->SetVolumeMultiplier(PlayedVolume);
        // Goes on while the game is paused, for the results; SetMusicPaused stops it.
        MusicPlayer->bIsUISound = true;
        MusicPlayer->Play();
    }
}

void ASkyCombatGameMode::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const float Volume = MusicLoudness * FMath::Clamp(CVarMusicVolume.GetValueOnGameThread(), 0.f, 2.f);
    if (MusicPlayer && Volume != PlayedVolume)
    {
        PlayedVolume = Volume;
        MusicPlayer->SetVolumeMultiplier(Volume);
    }
}

void ASkyCombatGameMode::SetMusicPaused(bool bPaused)
{
    if (MusicPlayer)
    {
        MusicPlayer->SetPaused(bPaused);
    }
}

int32 ASkyCombatGameMode::GetMusicVolume() const
{
    return FMath::RoundToInt32(FMath::Clamp(CVarMusicVolume.GetValueOnGameThread(), 0.f, 2.f) * 100.f);
}

void ASkyCombatGameMode::SetMusicVolume(int32 Percent)
{
    const float Volume = FMath::Clamp(Percent, 0, 200) / 100.f;
    // As if typed into the console, or a value typed there before would win.
    CVarMusicVolume->Set(Volume, ECVF_SetByConsole);
    GConfig->SetFloat(SettingsSection, MusicVolumeKey, Volume, GGameUserSettingsIni);
    GConfig->Flush(false, GGameUserSettingsIni);
}

FString ASkyCombatGameMode::GetMusicCredit() const
{
    return bHasMusic ? MusicCredit : FString();
}

APawn* ASkyCombatGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform)
{
    FTransform AirTransform = SpawnTransform;
    AirTransform.AddToTranslation(FVector(0.f, 0.f, StartAltitude));
    return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, AirTransform);
}

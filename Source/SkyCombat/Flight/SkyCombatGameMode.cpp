#include "SkyCombatGameMode.h"

#include "../Combat/SkyEnemyPawn.h"
#include "Components/AudioComponent.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "SkyFlightHUD.h"
#include "SkyFlightPawn.h"

namespace
{
    TAutoConsoleVariable<float> CVarMusicVolume(TEXT("sky.MusicVolume"), 1.f, TEXT("Loudness of the music: 0 off, 1 normal, up to 3."));
}

ASkyCombatGameMode::ASkyCombatGameMode()
    : Music(FSoftObjectPath(TEXT("/Game/Music/SW_Music.SW_Music")))
{
    PrimaryActorTick.bCanEverTick = true;
    DefaultPawnClass = ASkyFlightPawn::StaticClass();
    HUDClass = ASkyFlightHUD::StaticClass();
}

void ASkyCombatGameMode::StartPlay()
{
    Super::StartPlay();
    // It places itself relative to the player, who is already in the air by now.
    GetWorld()->SpawnActor<ASkyEnemyPawn>();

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
        PlayedVolume = MusicLoudness * FMath::Clamp(CVarMusicVolume.GetValueOnGameThread(), 0.f, 3.f);
        MusicPlayer->SetVolumeMultiplier(PlayedVolume);
        MusicPlayer->Play();
    }
}

void ASkyCombatGameMode::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const float Volume = MusicLoudness * FMath::Clamp(CVarMusicVolume.GetValueOnGameThread(), 0.f, 3.f);
    if (MusicPlayer && Volume != PlayedVolume)
    {
        PlayedVolume = Volume;
        MusicPlayer->SetVolumeMultiplier(Volume);
    }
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

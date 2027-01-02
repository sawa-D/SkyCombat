#include "SkyCloudscape.h"

#include "Components/VolumetricCloudComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/VolumeTexture.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    /** Seconds a hole takes to open, stays open, and takes to close. */
    constexpr float HoleOpens = 0.9f;
    constexpr float HoleStays = 8.f;
    constexpr float HoleCloses = 14.f;

    FAutoConsoleCommandWithWorldAndArgs HoleCommand(TEXT("sky.BlowHole"), TEXT("Blows a hole into the clouds ahead: distance (m, 1200 if left out), diameter (m, 1750)."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(World, 0);
        for (TActorIterator<ASkyCloudscape> It(World); It && Camera; ++It)
        {
            const double Distance = Args.Num() > 0 ? FCString::Atod(*Args[0]) : 1200.0;
            It->BlowHole(Camera->GetCameraLocation() + Camera->GetCameraRotation().Vector() * Distance * 100.0, Args.Num() > 1 ? FCString::Atof(*Args[1]) * 0.5f : 875.f);
        }
    }));

    UVolumeTexture* MakeVolume(int32 SizeXY, int32 SizeZ, EPixelFormat Format, const TArray<uint8>& Data)
    {
        UVolumeTexture* Texture = UVolumeTexture::CreateTransient(SizeXY, SizeXY, SizeZ, Format);
        Texture->SRGB = false;
        Texture->Filter = TF_Bilinear;
        Texture->AddressMode = TA_Wrap;
        FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
        void* Target = Mip.BulkData.Lock(LOCK_READ_WRITE);
        check(Mip.BulkData.GetBulkDataSize() == Data.Num());
        FMemory::Memcpy(Target, Data.GetData(), Data.Num());
        Mip.BulkData.Unlock();
        Texture->UpdateResource();
        return Texture;
    }
}

ASkyCloudscape::ASkyCloudscape()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    Clouds = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Clouds"));
    SetRootComponent(Clouds);
    Clouds->LayerBottomAltitude = 0.5f;
    Clouds->LayerHeight = 6.f;
}

void ASkyCloudscape::PostRegisterAllComponents()
{
    Super::PostRegisterAllComponents();
    if (!CloudInstance && !IsTemplate() && !IsRunningCommandlet())
    {
        Rebuild();
    }
}

#if WITH_EDITOR
void ASkyCloudscape::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
    Super::PostEditChangeProperty(PropertyChangedEvent);
    Rebuild();
}
#endif

void ASkyCloudscape::Rebuild()
{
    if (!CloudMaterial)
    {
        return;
    }
    const double Start = FPlatformTime::Seconds();
    Field.Build(Settings);
    ShapeTexture = MakeVolume(FSkyCloudField::ShapeSize, FSkyCloudField::ShapeHeight, PF_G8, Field.GetShape());
    NoiseTexture = MakeVolume(FSkyCloudField::NoiseSize, FSkyCloudField::NoiseSize, PF_R8G8, Field.GetNoise());

    CloudInstance = UMaterialInstanceDynamic::Create(CloudMaterial, this);
    CloudInstance->SetFlags(RF_Transient);
    CloudInstance->SetTextureParameterValue(TEXT("Shape"), ShapeTexture);
    CloudInstance->SetTextureParameterValue(TEXT("Noise"), NoiseTexture);
    CloudInstance->SetScalarParameterValue(TEXT("BulgeDepth"), Settings.BulgeDepth);
    CloudInstance->SetScalarParameterValue(TEXT("DetailDepth"), Settings.DetailDepth);
    CloudInstance->SetScalarParameterValue(TEXT("EdgeSoftness"), Settings.EdgeSoftness);
    Clouds->SetMaterial(CloudInstance);
    UE_LOG(LogTemp, Log, TEXT("Cloudscape built in %.2f s"), FPlatformTime::Seconds() - Start);
}

void ASkyCloudscape::BlowHole(const FVector& WorldLocation, float Radius)
{
    if (Holes.Num() >= FSkyCloudField::MaxHoles)
    {
        // The oldest has closed the furthest.
        Holes.RemoveAt(0);
    }
    Holes.Add({ FVector3f(WorldLocation / 100.0), Radius, 0.f });
    SetActorTickEnabled(true);
    ApplyHoles();
}

void ASkyCloudscape::SetFlash(const FVector& WorldLocation, float Brightness)
{
    if (CloudInstance)
    {
        const FVector Place = WorldLocation / 100.0;
        CloudInstance->SetVectorParameterValue(TEXT("Flash"), FLinearColor(Place.X, Place.Y, Place.Z, Brightness));
    }
}

void ASkyCloudscape::CloseHoles()
{
    Holes.Reset();
    SetActorTickEnabled(false);
    ApplyHoles();
}

void ASkyCloudscape::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    for (FHole& Hole : Holes)
    {
        Hole.Age += DeltaTime;
    }
    Holes.RemoveAll([](const FHole& Hole) { return Hole.Age >= HoleOpens + HoleStays + HoleCloses; });
    SetActorTickEnabled(!Holes.IsEmpty());
    ApplyHoles();
}

void ASkyCloudscape::ApplyHoles()
{
    // Names the material uses. Made once: this runs every frame while a hole is open.
    static const TArray<FName> Names = []()
    {
        TArray<FName> Made;
        for (int32 Index = 0; Index < FSkyCloudField::MaxHoles; ++Index)
        {
            Made.Add(*FString::Printf(TEXT("Hole%d"), Index));
        }
        return Made;
    }();
    // At this radius nothing is left of a hole, not even its soft edge.
    const float Gone = -Settings.EdgeSoftness - 0.25f * Settings.DetailDepth;
    TArray<FVector4f, TInlineAllocator<FSkyCloudField::MaxHoles>> Balls;
    for (const FHole& Hole : Holes)
    {
        const float Open = 1.f - FMath::Cube(1.f - FMath::Min(Hole.Age / HoleOpens, 1.f));
        const float Closed = FMath::SmoothStep(0.f, 1.f, (Hole.Age - HoleOpens - HoleStays) / HoleCloses);
        Balls.Add(FVector4f(Hole.Center, FMath::Lerp(Gone, Hole.Radius, Open * (1.f - Closed))));
    }
    Field.SetHoles(Balls);
    if (CloudInstance)
    {
        CloudInstance->SetScalarParameterValue(TEXT("HoleCount"), Balls.Num());
        for (int32 Index = 0; Index < Balls.Num(); ++Index)
        {
            CloudInstance->SetVectorParameterValue(Names[Index], FLinearColor(Balls[Index].X, Balls[Index].Y, Balls[Index].Z, Balls[Index].W));
        }
    }
}

float ASkyCloudscape::GetCloudDepth(const FVector& WorldLocation) const
{
    return Field.SampleDepth(WorldLocation / 100.0);
}

float ASkyCloudscape::GetCloudDensity(const FVector& WorldLocation) const
{
    return Field.SampleDensity(WorldLocation / 100.0);
}

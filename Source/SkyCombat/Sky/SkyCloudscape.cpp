#include "SkyCloudscape.h"

#include "Components/VolumetricCloudComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/VolumeTexture.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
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

float ASkyCloudscape::GetCloudDepth(const FVector& WorldLocation) const
{
    return Field.SampleDepth(WorldLocation / 100.0);
}

float ASkyCloudscape::GetCloudDensity(const FVector& WorldLocation) const
{
    return Field.SampleDensity(WorldLocation / 100.0);
}

// The level's clouds: builds the cloud field, draws it, and answers whether a position is inside a cloud.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SkyCloudField.h"
#include "SkyCloudscape.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UVolumetricCloudComponent;
class UVolumeTexture;

UCLASS()
class SKYCOMBAT_API ASkyCloudscape : public AActor
{
    GENERATED_BODY()

public:
    ASkyCloudscape();

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clouds")
    FSkyCloudSettings Settings;

    /** Cloud material made by Tools/build_sky_materials.py. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clouds")
    TObjectPtr<UMaterialInterface> CloudMaterial;

    /** Cloud thickness at a world position: 0 in clear air, 1 inside a cloud. */
    UFUNCTION(BlueprintCallable, Category = "Clouds")
    float GetCloudDensity(const FVector& WorldLocation) const;

    /** How far inside a cloud a world position is: metres from the cloud's surface, 0 in clear air. */
    UFUNCTION(BlueprintCallable, Category = "Clouds")
    float GetCloudDepth(const FVector& WorldLocation) const;

    /** Builds the clouds again after the settings changed. */
    UFUNCTION(BlueprintCallable, Category = "Clouds")
    void Rebuild();

    /** Blows the cloud away around a world position. It opens within a second and closes again slowly. Radius in metres. */
    UFUNCTION(BlueprintCallable, Category = "Clouds")
    void BlowHole(const FVector& WorldLocation, float Radius);

    /** Lights the clouds up around a world position; 0 puts it out. Real lights do not reach them. Brightness 3 is about that of a sunlit cloud. */
    void SetFlash(const FVector& WorldLocation, float Brightness);

    /** All holes are gone at once. */
    UFUNCTION(BlueprintCallable, Category = "Clouds")
    void CloseHoles();

    virtual void Tick(float DeltaTime) override;
    virtual void PostRegisterAllComponents() override;
#if WITH_EDITOR
    virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

private:
    UPROPERTY(VisibleAnywhere, Category = "Clouds")
    TObjectPtr<UVolumetricCloudComponent> Clouds;

    UPROPERTY(Transient)
    TObjectPtr<UVolumeTexture> ShapeTexture;

    UPROPERTY(Transient)
    TObjectPtr<UVolumeTexture> NoiseTexture;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> CloudInstance;

    FSkyCloudField Field;

    struct FHole
    {
        /** Metres. */
        FVector3f Center;
        float Radius;
        float Age;
    };
    TArray<FHole> Holes;

    /** Hands the holes to the game rules and to the material. */
    void ApplyHoles();
};

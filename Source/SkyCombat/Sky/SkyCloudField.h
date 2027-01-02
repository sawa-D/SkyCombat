// The one description of where clouds are. The cloud material and the game rules both read this data.

#pragma once

#include "CoreMinimal.h"
#include "SkyCloudField.generated.h"

/** Shape of the sky. Lengths are metres. */
USTRUCT(BlueprintType)
struct FSkyCloudSettings
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clouds")
    int32 Seed = 7;

    /** Number of storm clouds in one repeat of the sky. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clouds", meta = (ClampMin = "0", ClampMax = "120"))
    int32 TowerCount = 34;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clouds", meta = (ClampMin = "1000", ClampMax = "7000"))
    float TowerMinTop = 2800.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clouds", meta = (ClampMin = "1000", ClampMax = "7000"))
    float TowerMaxTop = 6000.f;

    /** How much of the sea is hidden by the low cloud layer, 0-1. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clouds", meta = (ClampMin = "0", ClampMax = "1"))
    float LowCloudCover = 0.62f;

    /** Radius around the start position that is kept free of storm clouds. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clouds", meta = (ClampMin = "0"))
    float ClearRadius = 2600.f;

    /** Size of the large bulges and of the fine ones carved into the cloud surface. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clouds", meta = (ClampMin = "0", ClampMax = "600"))
    float BulgeDepth = 420.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clouds", meta = (ClampMin = "0", ClampMax = "400"))
    float DetailDepth = 190.f;

    /** Distance from the cloud surface to its full thickness. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clouds", meta = (ClampMin = "1"))
    float EdgeSoftness = 95.f;
};

/**
 * Clouds as a distance volume (the rough shape) plus a tiling noise volume (the bulges on its surface).
 * It repeats horizontally every TileSize metres.
 */
class SKYCOMBAT_API FSkyCloudField
{
public:
    static constexpr int32 ShapeSize = 512;
    static constexpr int32 ShapeHeight = 100;
    static constexpr float VoxelSize = 80.f;
    static constexpr float TileSize = ShapeSize * VoxelSize;
    /** Distances are stored in 8 bits, clamped to this many metres either way. */
    static constexpr float DistanceRange = 640.f;

    static constexpr int32 NoiseSize = 128;
    /** The noise volume repeats after this many metres, for the large and the fine bulges. */
    static constexpr float BulgeTile = 2600.f;
    static constexpr float DetailTile = 830.f;

    /** Holes blown into the clouds at the same time. The material has one parameter for each. Eight took the GPU over 16.7 ms in the boss fight. */
    static constexpr int32 MaxHoles = 4;

    void Build(const FSkyCloudSettings& InSettings);

    /** Clears the air inside these balls: centre and radius in metres. Cloud is back to its full thickness EdgeSoftness outside. */
    void SetHoles(TConstArrayView<FVector4f> InHoles) { Holes = InHoles; }

    /** Cloud thickness at a position in metres: 0 in clear air, 1 inside a cloud. Same formula as the material. */
    float SampleDensity(const FVector& Position) const;

    /** How far inside a cloud a position in metres is: metres from the cloud's surface, 0 in clear air. */
    float SampleDepth(const FVector& Position) const;

    const TArray<uint8>& GetShape() const { return Shape; }
    /** Two channels per voxel: large bulges, fine bulges. */
    const TArray<uint8>& GetNoise() const { return Noise; }

private:
    struct FPuff
    {
        FVector3f Center;
        float Radius;
        float Base;
    };

    void PlacePuffs(TArray<FPuff>& Puffs) const;
    void BuildShape(const TArray<FPuff>& Puffs);
    void BuildNoise();

    float SampleShape(const FVector& Position) const;
    float SampleNoise(const FVector& Position, float Tile, int32 Channel) const;

    FSkyCloudSettings Settings;
    TArray<uint8> Shape;
    TArray<uint8> Noise;
    TArray<FVector4f, TInlineAllocator<MaxHoles>> Holes;
};

#include "SkyCloudField.h"

#include "Async/ParallelFor.h"
#include "Math/RandomStream.h"

namespace
{
    int32 Wrap(int32 Value, int32 Size)
    {
        const int32 Rest = Value % Size;
        return Rest < 0 ? Rest + Size : Rest;
    }

    uint32 HashCell(int32 X, int32 Y, int32 Z, uint32 Salt)
    {
        uint32 Hash = Salt;
        for (const int32 Value : { X, Y, Z })
        {
            Hash = (Hash ^ static_cast<uint32>(Value)) * 0x9E3779B1u;
            Hash ^= Hash >> 15;
        }
        Hash *= 0x85EBCA77u;
        return Hash ^ (Hash >> 13);
    }

    /** Tiling cell noise: 1 at scattered points, falling to 0 between them. Gives round, cauliflower-like bulges. */
    float CellNoise(const FVector3f& Position, int32 Cells, uint32 Salt)
    {
        const FVector3f Scaled = Position * Cells;
        const FIntVector Cell(FMath::FloorToInt32(Scaled.X), FMath::FloorToInt32(Scaled.Y), FMath::FloorToInt32(Scaled.Z));
        float Nearest = 1.f;
        for (int32 Z = Cell.Z - 1; Z <= Cell.Z + 1; ++Z)
        {
            for (int32 Y = Cell.Y - 1; Y <= Cell.Y + 1; ++Y)
            {
                for (int32 X = Cell.X - 1; X <= Cell.X + 1; ++X)
                {
                    const uint32 Hash = HashCell(Wrap(X, Cells), Wrap(Y, Cells), Wrap(Z, Cells), Salt);
                    const FVector3f Point(X + (Hash & 1023) / 1023.f, Y + ((Hash >> 10) & 1023) / 1023.f, Z + ((Hash >> 20) & 1023) / 1023.f);
                    Nearest = FMath::Min(Nearest, FVector3f::DistSquared(Point, Scaled));
                }
            }
        }
        return 1.f - FMath::Sqrt(Nearest);
    }

    float Trilinear(float A, float B, float C, float D, float E, float F, float G, float H, float X, float Y, float Z)
    {
        return FMath::Lerp(FMath::BiLerp(A, B, C, D, X, Y), FMath::BiLerp(E, F, G, H, X, Y), Z);
    }

    float LayeredCellNoise(const FVector3f& Position, int32 Cells, uint32 Salt)
    {
        return 0.55f * CellNoise(Position, Cells, Salt)
            + 0.29f * CellNoise(Position, Cells * 2, Salt + 1)
            + 0.16f * CellNoise(Position, Cells * 4, Salt + 2);
    }
}

void FSkyCloudField::Build(const FSkyCloudSettings& InSettings)
{
    Settings = InSettings;
    TArray<FPuff> Puffs;
    PlacePuffs(Puffs);
    BuildShape(Puffs);
    if (Noise.IsEmpty())
    {
        BuildNoise();
    }
}

void FSkyCloudField::PlacePuffs(TArray<FPuff>& Puffs) const
{
    FRandomStream Random(Settings.Seed);
    constexpr float HalfTile = TileSize * 0.5f;

    // Low layer: puffs gather where a slow noise is high, which leaves gaps that show the sea.
    const FVector2D NoiseOffset(Random.FRandRange(0.f, 100.f), Random.FRandRange(0.f, 100.f));
    auto Cover = [&](float X, float Y)
    {
        // Sampled on a torus-like blend so that the pattern repeats without a seam.
        auto At = [&](float U, float V) { return FMath::PerlinNoise2D(FVector2D(U, V) / 5200.0 + NoiseOffset) + 0.5f * FMath::PerlinNoise2D(FVector2D(U, V) / 2300.0 - NoiseOffset); };
        const float BlendX = FMath::SmoothStep(0.8f, 1.f, FMath::Abs(X) / HalfTile) * 0.5f;
        const float BlendY = FMath::SmoothStep(0.8f, 1.f, FMath::Abs(Y) / HalfTile) * 0.5f;
        const float OtherX = X - FMath::Sign(X) * TileSize;
        const float OtherY = Y - FMath::Sign(Y) * TileSize;
        return FMath::Lerp(FMath::Lerp(At(X, Y), At(OtherX, Y), BlendX), FMath::Lerp(At(X, OtherY), At(OtherX, OtherY), BlendX), BlendY);
    };
    const float Threshold = FMath::Lerp(0.6f, -0.6f, Settings.LowCloudCover);
    constexpr float Spacing = 330.f;
    const int32 Steps = FMath::FloorToInt32(TileSize / Spacing);
    for (int32 IndexY = 0; IndexY < Steps; ++IndexY)
    {
        for (int32 IndexX = 0; IndexX < Steps; ++IndexX)
        {
            const float X = (IndexX + Random.FRand()) * Spacing - HalfTile;
            const float Y = (IndexY + Random.FRand()) * Spacing - HalfTile;
            const float Strength = Cover(X, Y) - Threshold;
            const float Size = Random.FRand();
            if (Strength > 0.f)
            {
                const float Growth = FMath::Min(Strength * 2.2f, 1.f);
                const float Radius = FMath::Lerp(190.f, 480.f, Size * Size) * FMath::Lerp(0.6f, 1.15f, Growth);
                Puffs.Add({ FVector3f(X, Y, 880.f + 420.f * Growth * Random.FRand()), Radius, 640.f });
            }
        }
    }

    // Storm clouds: heaps of puffs, wide at the foot and domed at the top, each with a few side turrets.
    TArray<FVector2D> Placed;
    for (int32 Attempt = 0; Attempt < Settings.TowerCount * 40 && Placed.Num() < Settings.TowerCount; ++Attempt)
    {
        const FVector2D Foot(Random.FRandRange(-HalfTile, HalfTile), Random.FRandRange(-HalfTile, HalfTile));
        const float Width = Random.FRandRange(1300.f, 2900.f);
        const bool bCrowded = Placed.ContainsByPredicate([&](const FVector2D& Other) { return FVector2D::Distance(Other, Foot) < 4200.0; });
        if (bCrowded || Foot.Size() < Settings.ClearRadius + Width * 1.2f)
        {
            continue;
        }
        Placed.Add(Foot);

        const float Tallness = Random.FRand();
        const float Top = FMath::Lerp(Settings.TowerMinTop, Settings.TowerMaxTop, Tallness * Tallness);
        const int32 Turrets = Random.RandRange(5, 9);
        for (int32 Turret = 0; Turret < Turrets; ++Turret)
        {
            const bool bMain = Turret == 0;
            const float Angle = Random.FRandRange(0.f, UE_TWO_PI);
            const float Offset = bMain ? 0.f : Width * Random.FRandRange(0.45f, 0.95f);
            const FVector2f Center(Foot.X + FMath::Cos(Angle) * Offset, Foot.Y + FMath::Sin(Angle) * Offset);
            const float TurretTop = bMain ? Top : FMath::Lerp(1500.f, Top, Random.FRandRange(0.1f, 0.85f));
            const float TurretWidth = Width * (bMain ? 0.75f : Random.FRandRange(0.35f, 0.6f));
            const int32 Count = FMath::RoundToInt32(TurretTop * TurretWidth / 32000.f) + 14;
            for (int32 Index = 0; Index < Count; ++Index)
            {
                const float Height = FMath::Pow((Index + Random.FRand()) / Count, 0.85f);
                // Narrows gently, with a waist that changes with height so that the outline is uneven.
                const float Profile = FMath::Lerp(1.f, 0.5f, Height) * (1.f + 0.22f * FMath::Sin(Height * 9.f + Turret * 2.f));
                const float Around = Random.FRandRange(0.f, UE_TWO_PI);
                const float Away = FMath::Sqrt(Random.FRand()) * TurretWidth * Profile * 0.8f;
                const float Radius = FMath::Clamp(TurretWidth * Random.FRandRange(0.2f, 0.5f) * FMath::Lerp(1.f, 0.8f, Height), 220.f, 900.f);
                const float Z = FMath::Lerp(900.f, TurretTop - Radius, Height);
                Puffs.Add({ FVector3f(Center.X + FMath::Cos(Around) * Away, Center.Y + FMath::Sin(Around) * Away, Z), Radius, 640.f });
            }
        }
    }
}

void FSkyCloudField::BuildShape(const TArray<FPuff>& Puffs)
{
    constexpr int32 SliceSize = ShapeSize * ShapeSize;
    Shape.SetNumUninitialized(SliceSize * ShapeHeight);
    ParallelFor(ShapeHeight, [&](int32 SliceIndex)
    {
        const float Z = (SliceIndex + 0.5f) * VoxelSize;
        TArray<float> Distance;
        Distance.Init(DistanceRange, SliceSize);
        for (const FPuff& Puff : Puffs)
        {
            const float DeltaZ = Z - Puff.Center.Z;
            const float Reach = Puff.Radius + DistanceRange;
            if (FMath::Abs(DeltaZ) >= Reach)
            {
                continue;
            }
            const float Span = FMath::Sqrt(Reach * Reach - DeltaZ * DeltaZ);
            const float LocalX = (Puff.Center.X + TileSize * 0.5f) / VoxelSize - 0.5f;
            const float LocalY = (Puff.Center.Y + TileSize * 0.5f) / VoxelSize - 0.5f;
            const int32 Steps = FMath::CeilToInt32(Span / VoxelSize);
            const int32 CenterX = FMath::RoundToInt32(LocalX);
            const int32 CenterY = FMath::RoundToInt32(LocalY);
            // Clouds have a flat, level underside.
            const float Under = Puff.Base - Z;
            for (int32 Y = CenterY - Steps; Y <= CenterY + Steps; ++Y)
            {
                const float DeltaY = (Y - LocalY) * VoxelSize;
                float* Row = &Distance[Wrap(Y, ShapeSize) * ShapeSize];
                for (int32 X = CenterX - Steps; X <= CenterX + Steps; ++X)
                {
                    const float DeltaX = (X - LocalX) * VoxelSize;
                    const float ToSurface = FMath::Sqrt(DeltaX * DeltaX + DeltaY * DeltaY + DeltaZ * DeltaZ) - Puff.Radius;
                    float& Value = Row[Wrap(X, ShapeSize)];
                    Value = FMath::Min(Value, FMath::Max(ToSurface, Under));
                }
            }
        }
        uint8* Out = &Shape[SliceIndex * SliceSize];
        for (int32 Index = 0; Index < SliceSize; ++Index)
        {
            // Bright inside, dark outside.
            const float Inside = FMath::Clamp(-Distance[Index] / DistanceRange, -1.f, 1.f);
            Out[Index] = static_cast<uint8>(FMath::RoundToInt32((Inside * 0.5f + 0.5f) * 255.f));
        }
    });
}

void FSkyCloudField::BuildNoise()
{
    constexpr int32 SliceSize = NoiseSize * NoiseSize;
    Noise.SetNumUninitialized(SliceSize * NoiseSize * 2);
    ParallelFor(NoiseSize, [&](int32 Z)
    {
        uint8* Out = &Noise[Z * SliceSize * 2];
        for (int32 Y = 0; Y < NoiseSize; ++Y)
        {
            for (int32 X = 0; X < NoiseSize; ++X)
            {
                const FVector3f Position = FVector3f(X + 0.5f, Y + 0.5f, Z + 0.5f) / NoiseSize;
                *Out++ = static_cast<uint8>(FMath::Clamp(LayeredCellNoise(Position, 4, 11u), 0.f, 1.f) * 255.f);
                *Out++ = static_cast<uint8>(FMath::Clamp(LayeredCellNoise(Position, 7, 47u), 0.f, 1.f) * 255.f);
            }
        }
    });
}

float FSkyCloudField::SampleShape(const FVector& Position) const
{
    const double X = (Position.X / TileSize + 0.5) * ShapeSize - 0.5;
    const double Y = (Position.Y / TileSize + 0.5) * ShapeSize - 0.5;
    const double Z = FMath::Clamp(Position.Z / VoxelSize - 0.5, 0.0, ShapeHeight - 1.001);
    const int32 X0 = FMath::FloorToInt32(X), Y0 = FMath::FloorToInt32(Y), Z0 = FMath::FloorToInt32(Z);
    auto At = [&](int32 IX, int32 IY, int32 IZ)
    {
        return Shape[(IZ * ShapeSize + Wrap(IY, ShapeSize)) * ShapeSize + Wrap(IX, ShapeSize)] / 255.f;
    };
    const float Value = Trilinear(
        At(X0, Y0, Z0), At(X0 + 1, Y0, Z0), At(X0, Y0 + 1, Z0), At(X0 + 1, Y0 + 1, Z0),
        At(X0, Y0, Z0 + 1), At(X0 + 1, Y0, Z0 + 1), At(X0, Y0 + 1, Z0 + 1), At(X0 + 1, Y0 + 1, Z0 + 1),
        static_cast<float>(X - X0), static_cast<float>(Y - Y0), static_cast<float>(Z - Z0));
    return (1.f - 2.f * Value) * DistanceRange;
}

float FSkyCloudField::SampleNoise(const FVector& Position, float Tile, int32 Channel) const
{
    const FVector Local = Position / Tile * NoiseSize - FVector(0.5);
    const int32 X0 = FMath::FloorToInt32(Local.X), Y0 = FMath::FloorToInt32(Local.Y), Z0 = FMath::FloorToInt32(Local.Z);
    auto At = [&](int32 IX, int32 IY, int32 IZ)
    {
        return Noise[((Wrap(IZ, NoiseSize) * NoiseSize + Wrap(IY, NoiseSize)) * NoiseSize + Wrap(IX, NoiseSize)) * 2 + Channel] / 255.f;
    };
    return Trilinear(
        At(X0, Y0, Z0), At(X0 + 1, Y0, Z0), At(X0, Y0 + 1, Z0), At(X0 + 1, Y0 + 1, Z0),
        At(X0, Y0, Z0 + 1), At(X0 + 1, Y0, Z0 + 1), At(X0, Y0 + 1, Z0 + 1), At(X0 + 1, Y0 + 1, Z0 + 1),
        static_cast<float>(Local.X - X0), static_cast<float>(Local.Y - Y0), static_cast<float>(Local.Z - Z0));
}

float FSkyCloudField::SampleDepth(const FVector& Position) const
{
    if (Shape.IsEmpty() || Position.Z <= 0.0 || Position.Z >= ShapeHeight * VoxelSize)
    {
        return 0.f;
    }
    // Keep in step with the density code in Tools/build_sky_materials.py.
    float Distance = SampleShape(Position);
    if (Distance > 0.5f * (Settings.BulgeDepth + Settings.DetailDepth))
    {
        return 0.f;
    }
    const float Detail = (0.5f - SampleNoise(Position, DetailTile, 1)) * Settings.DetailDepth;
    Distance += (0.5f - SampleNoise(Position, BulgeTile, 0)) * Settings.BulgeDepth + Detail;
    for (const FVector4f& Hole : Holes)
    {
        // The edge is ragged like the cloud itself.
        Distance = FMath::Max(Distance, Hole.W - FVector3f::Distance(FVector3f(Position), FVector3f(Hole)) + Detail * 0.5f);
    }
    return FMath::Max(-Distance, 0.f);
}

float FSkyCloudField::SampleDensity(const FVector& Position) const
{
    return FMath::Min(SampleDepth(Position) / Settings.EdgeSoftness, 1.f);
}

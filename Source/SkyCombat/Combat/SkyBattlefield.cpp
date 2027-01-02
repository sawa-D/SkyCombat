#include "SkyBattlefield.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "SkyBombSettings.h"
#include "SkyBoss.h"
#include "SkyCombatantComponent.h"
#include "../Sky/SkyCloudscape.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY(LogSkyCombat);

namespace
{
    constexpr int32 SmokeCount = 1700;
    constexpr int32 GlowCount = 260;
    constexpr int32 FireCount = 160;
    constexpr int32 WaveCount = 6;
    constexpr int32 TracerCount = 128;
    constexpr float BulletLife = 1.5f;
    /** How close (cm) a shot has to pass to count as a hit. Generous, because targets are small and fast. */
    constexpr double BulletHitRadius = 1000.0;
    constexpr double MissileHitRadius = 1500.0;
    constexpr double MissileAcceleration = 32000.0;
    /** Cloud of this thickness (cm at full density) hides what is behind it. */
    constexpr double HidingCloud = 12000.0;
    constexpr double SightStep = 6000.0;
    constexpr float MissileMemory = 0.35f;
    const FVector3f FriendlyTracer(30.f, 16.f, 4.f);
    const FVector3f EnemyTracer(34.f, 5.f, 2.f);
    const FTransform Unused(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);

    /** Closest distance between two things during one step, given their relative start and motion. */
    double ClosestApproach(const FVector& Offset, const FVector& Motion)
    {
        const double Length = Motion.SizeSquared();
        const double Time = Length > 0.0 ? FMath::Clamp(-(Offset | Motion) / Length, 0.0, 1.0) : 0.0;
        return (Offset + Motion * Time).Size();
    }
}

void FSkyParticlePool::Init(UInstancedStaticMeshComponent* InMesh, int32 Count)
{
    Mesh = InMesh;
    Items.SetNum(Count);
    Transforms.Init(Unused, Count);
    Looks.SetNumZeroed(Count * 3);
    Mesh->ClearInstances();
    Mesh->AddInstances(Transforms, false);
}

void FSkyParticlePool::Add(const FSkyParticle& Particle)
{
    if (!Items.IsEmpty())
    {
        Items[Next] = Particle;
        Next = (Next + 1) % Items.Num();
    }
}

void FSkyParticlePool::Clear()
{
    for (FSkyParticle& Item : Items)
    {
        Item.Life = 0.f;
    }
}

void FSkyParticlePool::Update(float DeltaTime, ESkyParticleLook Look)
{
    for (int32 Index = 0; Index < Items.Num(); ++Index)
    {
        FSkyParticle& Item = Items[Index];
        Item.Age += DeltaTime;
        if (Item.Life <= 0.f || Item.Age >= Item.Life)
        {
            Item.Life = 0.f;
            Transforms[Index] = Unused;
            continue;
        }
        Item.Location += Item.Velocity * DeltaTime;
        Item.Velocity *= FMath::Exp(-Item.Drag * DeltaTime);
        Item.Velocity.Z -= Item.Gravity * DeltaTime;
        const float Progress = Item.Age / Item.Life;
        // Grows quickly at first, then settles.
        const float Size = FMath::Lerp(Item.StartSize, Item.EndSize, FMath::Sqrt(Progress));
        if (Item.Streak > 0.f)
        {
            Item.Stretch = Item.Velocity * Item.Streak;
        }
        const double Length = Item.Stretch.Size();
        Transforms[Index] = Length > 0.0
            // Longer than the gap it fills, because the ends of an oval are thin.
            ? FTransform(Item.Stretch.ToOrientationQuat(), Item.Location, FVector(Length * 2.2 + Size, Size, Size) / 100.0)
            : FTransform(FQuat::Identity, Item.Location, FVector(Size / 100.f));
        if (Look == ESkyParticleLook::Fire)
        {
            // The material does the cooling.
            Looks[Index * 3] = Progress;
            Looks[Index * 3 + 1] = Item.Look.Y;
            Looks[Index * 3 + 2] = Item.Look.Z;
            continue;
        }
        const float Fade = 1.f - Progress;
        Looks[Index * 3] = Item.Look.X * Fade;
        Looks[Index * 3 + 1] = Look == ESkyParticleLook::Smoke ? Item.Look.Y : Item.Look.Y * Fade;
        Looks[Index * 3 + 2] = Item.Look.Z * Fade;
    }
    Mesh->SetCustomData(0, Items.Num() - 1, Looks, false);
    Mesh->BatchUpdateInstancesTransforms(0, Transforms, true, true, true);
}

ASkyBattlefield::ASkyBattlefield()
{
    PrimaryActorTick.bCanEverTick = true;
    // After the aircraft have moved.
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto Make = [this](const TCHAR* Name, UStaticMesh* Shape)
    {
        UInstancedStaticMeshComponent* Mesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
        Mesh->SetupAttachment(RootComponent);
        Mesh->SetStaticMesh(Shape);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCastShadow(false);
        Mesh->SetNumCustomDataFloats(3);
        return Mesh;
    };
    SmokeMesh = Make(TEXT("Smoke"), Sphere.Object);
    GlowMesh = Make(TEXT("Glow"), Sphere.Object);
    TracerMesh = Make(TEXT("Tracers"), Cube.Object);
    FireMesh = Make(TEXT("Fire"), Sphere.Object);
    WaveMesh = Make(TEXT("Waves"), Sphere.Object);
    FlashLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FlashLight"));
    FlashLight->SetupAttachment(RootComponent);
    FlashLight->SetIntensityUnits(ELightUnits::Candelas);
    FlashLight->SetCastShadows(false);
    FlashLight->SetVisibility(false);
}

ASkyBattlefield* ASkyBattlefield::Get(UWorld* World)
{
    if (!World || !World->IsGameWorld())
    {
        return nullptr;
    }
    for (TActorIterator<ASkyBattlefield> It(World); It; ++It)
    {
        return *It;
    }
    return World->SpawnActor<ASkyBattlefield>();
}

void ASkyBattlefield::BeginPlay()
{
    Super::BeginPlay();
    for (TActorIterator<ASkyCloudscape> It(GetWorld()); It; ++It)
    {
        Cloudscape = *It;
        break;
    }
    // Loaded here and not in the constructor, so that the materials can be rebuilt while the editor is open.
    UMaterialInterface* SmokeMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Combat/M_Smoke.M_Smoke"));
    UMaterialInterface* GlowMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Combat/M_Glow.M_Glow"));
    SmokeMesh->SetMaterial(0, SmokeMaterial);
    GlowMesh->SetMaterial(0, GlowMaterial);
    TracerMesh->SetMaterial(0, GlowMaterial);

    Smoke.Init(SmokeMesh, SmokeCount);
    Glow.Init(GlowMesh, GlowCount);
    FireMesh->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Combat/M_Fire.M_Fire")));
    WaveMesh->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Combat/M_Shock.M_Shock")));
    Fire.Init(FireMesh, FireCount);
    Waves.Init(WaveMesh, WaveCount);
    TArray<FTransform> Empty;
    Empty.Init(Unused, TracerCount);
    TracerMesh->AddInstances(Empty, false);
}

void ASkyBattlefield::Register(USkyCombatantComponent* Combatant)
{
    for (const TWeakObjectPtr<USkyCombatantComponent>& Other : Combatants)
    {
        if (Other.IsValid() && Other->bPlayerSide != Combatant->bPlayerSide)
        {
            // Enemies only ever have the player; the player picks among them.
            USkyCombatantComponent* Player = Combatant->bPlayerSide ? Combatant : Other.Get();
            USkyCombatantComponent* Enemy = Combatant->bPlayerSide ? Other.Get() : Combatant;
            Enemy->SetTarget(Player);
            if (!Player->GetTarget() || Player->GetTarget()->IsDown())
            {
                Player->SetTarget(Enemy);
            }
        }
    }
    Combatants.AddUnique(Combatant);
}

ASkyBattlefield::FCombatants ASkyBattlefield::GetFoes(const USkyCombatantComponent& Self) const
{
    return GetSide(!Self.bPlayerSide);
}

ASkyBattlefield::FCombatants ASkyBattlefield::GetSide(bool bPlayerSide) const
{
    FCombatants Found;
    for (const TWeakObjectPtr<USkyCombatantComponent>& Weak : Combatants)
    {
        if (USkyCombatantComponent* Other = Weak.Get(); Other && Other->bPlayerSide == bPlayerSide)
        {
            Found.Add(Other);
        }
    }
    return Found;
}

ASkyBattlefield::FCombatants ASkyBattlefield::GetMates(const USkyCombatantComponent& Self) const
{
    FCombatants Found = GetSide(Self.bPlayerSide);
    Found.RemoveAll([&](const USkyCombatantComponent* Other) { return Other == &Self || Other->IsDown(); });
    return Found;
}

void ASkyBattlefield::Unregister(USkyCombatantComponent* Combatant)
{
    Combatants.Remove(Combatant);
}

float ASkyBattlefield::GetCloudDensity(const FVector& Location) const
{
    return Cloudscape ? Cloudscape->GetCloudDensity(Location) : 0.f;
}

bool ASkyBattlefield::IsClearBetween(const FVector& From, const FVector& To) const
{
    const double Distance = FVector::Dist(From, To);
    const int32 Steps = FMath::Clamp(FMath::CeilToInt32(Distance / SightStep), 1, 160);
    double Cloud = 0.0;
    for (int32 Index = 0; Index < Steps; ++Index)
    {
        Cloud += GetCloudDensity(FMath::Lerp(From, To, (Index + 0.5) / Steps)) * Distance / Steps;
        if (Cloud > HidingCloud)
        {
            return false;
        }
    }
    return true;
}

bool ASkyBattlefield::IsHullBetween(const FVector& From, const FVector& To) const
{
    FVector Point;
    return Boss.IsValid() && Boss->TraceHull(From, To, Point);
}

void ASkyBattlefield::FireBullet(USkyCombatantComponent* Shooter, const FVector& Location, const FVector& Velocity)
{
    Bullets.Add({ Shooter, Location, Velocity, BulletLife, Shooter->bPlayerSide });
}

void ASkyBattlefield::FireMissile(USkyCombatantComponent* Shooter, USkyCombatantComponent* Target, const FVector& Location, const FVector& Direction, double Speed)
{
    FSkyMissile& Missile = Missiles.AddDefaulted_GetRef();
    Missile.Shooter = Shooter;
    Missile.Target = Target;
    Missile.bFriendly = Shooter->bPlayerSide;
    Missile.Location = Location;
    Missile.Direction = Direction;
    Missile.Speed = Speed + 4000.0;
    Missile.Life = MissileLife;
    Missile.TrailEnd = Location;
    UE_LOG(LogSkyCombat, Log, TEXT("%s fires a missile, %s, %.0f m"), *Shooter->GetOwner()->GetClass()->GetName(), Target ? TEXT("locked") : TEXT("not locked"),
        Target ? FVector::Dist(Location, Target->GetLocation()) / 100.0 : 0.0);
}

const FSkyMissile* ASkyBattlefield::FindThreat(const USkyCombatantComponent* Combatant) const
{
    const FSkyMissile* Nearest = nullptr;
    double NearestDistance = 0.0;
    for (const FSkyMissile& Missile : Missiles)
    {
        if (Missile.Target.Get() == Combatant)
        {
            const double Distance = FVector::DistSquared(Missile.Location, Combatant->GetLocation());
            if (!Nearest || Distance < NearestDistance)
            {
                Nearest = &Missile;
                NearestDistance = Distance;
            }
        }
    }
    return Nearest;
}

void ASkyBattlefield::Clear()
{
    Bullets.Reset();
    Missiles.Reset();
    Bombs.Reset();
    Smoke.Clear();
    Glow.Clear();
    Fire.Clear();
    Waves.Clear();
    Debris.Reset();
    FlashSize = 0.f;
    if (Cloudscape)
    {
        Cloudscape->CloseHoles();
    }
}

void ASkyBattlefield::AddSmoke(const FVector& Location, const FVector& Velocity, float StartSize, float EndSize, float Life, float Opacity, float Brightness)
{
    // The last number makes every puff ragged in its own way.
    Smoke.Add({ Location, Velocity, StartSize, EndSize, 0.f, Life, FVector3f(Opacity, Brightness, FMath::FRandRange(0.01f, 1.f)) });
}

void ASkyBattlefield::AddTrail(const FVector& From, const FVector& To, float StartSize, float EndSize, float Life, float Opacity, float Brightness)
{
    FSkyParticle Piece = { (From + To) * 0.5, FVector::ZeroVector, StartSize, EndSize, 0.f, Life, FVector3f(Opacity, Brightness, 0.f) };
    Piece.Stretch = To - From;
    Smoke.Add(Piece);
}

void ASkyBattlefield::AddGlow(const FVector& Location, const FVector& Velocity, float StartSize, float EndSize, float Life, const FVector3f& Color)
{
    Glow.Add({ Location, Velocity, StartSize, EndSize, 0.f, Life, Color });
}

void ASkyBattlefield::AddFire(const FVector& Location, const FVector& Velocity, float StartSize, float EndSize, float Life, float Heat)
{
    Fire.Add({ Location, Velocity, StartSize, EndSize, 0.f, Life, FVector3f(0.f, Heat, FMath::FRandRange(0.01f, 1.f)) });
}

void ASkyBattlefield::Burst(const FVector& Location, const FVector& Velocity, float Size, int32 Sparks, int32 Pieces, float WaveSize)
{
    for (int32 Index = 0; Index < Sparks; ++Index)
    {
        FSkyParticle Spark = { Location, Velocity + FMath::VRand() * Size * FMath::FRandRange(2.f, 6.f), Size * 0.02f, Size * 0.006f, 0.f, FMath::FRandRange(0.5f, 1.5f), FVector3f(46.f, 20.f, 5.f) };
        Spark.Gravity = 3000.f;
        Spark.Streak = 0.05f;
        Glow.Add(Spark);
    }
    for (int32 Index = 0; Index < Pieces; ++Index)
    {
        // Rather up than down, so that they are seen to fall.
        const FVector Way = (FMath::VRand() + FVector(0.0, 0.0, 0.35)).GetSafeNormal();
        Debris.Add({ Location, Velocity + Way * Size * FMath::FRandRange(1.f, 2.5f), Location, Size * FMath::FRandRange(0.07f, 0.13f), FMath::FRandRange(1.f, 2.2f) });
    }
    Waves.Add({ Location, Velocity, WaveSize * 0.1f, WaveSize, 0.f, 0.55f, FVector3f(1.2f, 0.f, 0.f) });
    // A small one does not put out a large one.
    if (Size > FlashSize * FMath::Exp(-FlashAge * 4.f))
    {
        FlashSize = Size;
        FlashAge = 0.f;
        FlashLight->SetWorldLocation(Location);
    }
}

void ASkyBattlefield::UpdateDebris(float DeltaTime)
{
    for (int32 Index = Debris.Num() - 1; Index >= 0; --Index)
    {
        FSkyDebris& Piece = Debris[Index];
        Piece.Age += DeltaTime;
        if (Piece.Age >= Piece.Life)
        {
            Debris.RemoveAtSwap(Index);
            continue;
        }
        Piece.Location += Piece.Velocity * DeltaTime;
        Piece.Velocity *= FMath::Exp(-0.9f * DeltaTime);
        Piece.Velocity.Z -= 3500.f * DeltaTime;
        const float Left = 1.f - Piece.Age / Piece.Life;
        if (FVector::DistSquared(Piece.TrailEnd, Piece.Location) > FMath::Square(Piece.Size * 2.5))
        {
            // Reaches back over the piece before it, or the trail looks like beads.
            AddTrail(Piece.TrailEnd * 2.0 - Piece.Location, Piece.Location, Piece.Size * (0.4f + 0.6f * Left), Piece.Size * 2.2f, 1.5f, 0.95f * Left, 0.06f);
            Piece.TrailEnd = Piece.Location;
        }
        AddGlow(Piece.Location, Piece.Velocity, Piece.Size * 0.5f * Left, Piece.Size * 0.4f * Left, DeltaTime * 1.5f, FVector3f(40.f, 15.f, 3.f) * Left);
    }
}

void ASkyBattlefield::UpdateFlash(float DeltaTime)
{
    if (FlashSize <= 0.f)
    {
        if (FlashLight->IsVisible())
        {
            FlashLight->SetVisibility(false);
            if (Cloudscape)
            {
                Cloudscape->SetFlash(FVector::ZeroVector, 0.f);
            }
        }
        return;
    }
    // A white flash, then the glow of the fire.
    const float Flash = FMath::Exp(-FlashAge * 14.f), Glowing = 0.3f * FMath::Exp(-FlashAge * 2.6f);
    const float Strength = Flash + Glowing;
    FlashAge += DeltaTime;
    if (Strength < 0.01f)
    {
        FlashSize = 0.f;
        return;
    }
    const float Metres = FlashSize / 100.f;
    FlashLight->SetVisibility(true);
    // About five times as bright as the sun at its own size away.
    FlashLight->SetIntensity(50.f * Metres * Metres * Strength);
    FlashLight->SetAttenuationRadius(FlashSize * 6.f);
    FlashLight->SetLightColor(FMath::Lerp(FLinearColor(1.f, 0.45f, 0.14f), FLinearColor(1.f, 0.85f, 0.65f), Flash / Strength));
    if (Cloudscape)
    {
        Cloudscape->SetFlash(FlashLight->GetComponentLocation(), FMath::Square(FMath::Min(Metres / 250.f, 1.5f)) * (5.f * Flash + 4.f * Glowing));
    }
}

void ASkyBattlefield::Explode(const FVector& Location, const FVector& Velocity, float Size)
{
    ++Explosions;
    LastExplosion = Location;
    ExplosionLoudness = 1.f;
    ExplosionReach = Size * 20.f;
    Burst(Location, Velocity * 0.5, Size, 16, 5, Size * 9.f);
    AddFire(Location, Velocity * 0.5, Size * 0.5f, Size * 1.5f, 0.6f, 1.3f);
    for (int32 Index = 0; Index < 11; ++Index)
    {
        const FVector Direction = FMath::VRand();
        AddFire(Location + Direction * Size * 0.25, Velocity * 0.5 + Direction * Size * FMath::FRandRange(0.6f, 2.f), Size * 0.35f, Size * FMath::FRandRange(0.8f, 1.3f), FMath::FRandRange(0.6f, 1.3f), FMath::FRandRange(0.8f, 1.15f));
    }
    for (int32 Index = 0; Index < 22; ++Index)
    {
        const FVector Direction = FMath::VRand();
        AddSmoke(Location + Direction * Size * 0.3, Velocity * 0.4 + Direction * Size * FMath::FRandRange(0.4f, 1.6f), Size * 0.5f, Size * FMath::FRandRange(1.f, 1.9f),
            FMath::FRandRange(1.8f, 3.6f), 0.95f, FMath::FRandRange(0.03f, 0.12f));
    }
}

void ASkyBattlefield::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    UpdateBullets(DeltaTime);
    UpdateMissiles(DeltaTime);
    UpdateBombs(DeltaTime);
    UpdateDebris(DeltaTime);
    UpdateFlash(DeltaTime);
    Smoke.Update(DeltaTime, ESkyParticleLook::Smoke);
    Glow.Update(DeltaTime, ESkyParticleLook::Glow);
    Fire.Update(DeltaTime, ESkyParticleLook::Fire);
    Waves.Update(DeltaTime, ESkyParticleLook::Glow);
}

FVector FSkyBomb::GetLocationAt(float Time) const
{
    const USkyBombSettings& Settings = *GetDefault<USkyBombSettings>();
    const double Top = Settings.Speed * 100.0;
    const double First = FMath::Min(Speed, Top);
    const double Rise = FMath::Min<double>((Top - First) / MissileAcceleration, Time);
    const double Way = First * Rise + 0.5 * MissileAcceleration * Rise * Rise + Top * (Time - Rise);
    return Start + Direction * Way - FVector(0.0, 0.0, 50.0 * Settings.Gravity * Time * Time);
}

void ASkyBattlefield::FireBomb(USkyCombatantComponent* Shooter, const FVector& Location, const FVector& Direction, double Speed)
{
    FSkyBomb& Bomb = Bombs.AddDefaulted_GetRef();
    Bomb.Start = Bomb.Location = Bomb.TrailEnd = Location;
    Bomb.Direction = Direction;
    Bomb.Speed = Speed + 4000.0;
    Bomb.bFriendly = Shooter->bPlayerSide;
}

FVector ASkyBattlefield::PredictBomb(const FVector& Location, const FVector& Direction, double Speed, float& OutTime) const
{
    FSkyBomb Bomb;
    Bomb.Start = Location;
    Bomb.Direction = Direction;
    Bomb.Speed = Speed + 4000.0;
    const float Fuse = GetDefault<USkyBombSettings>()->Fuse;
    if (Boss.IsValid())
    {
        constexpr int32 Steps = 8;
        FVector From = Location, Point;
        for (int32 Step = 1; Step <= Steps; ++Step)
        {
            // Where the hull is now, seen from where the bomb will be relative to it by then.
            const float Time = Fuse * Step / Steps;
            const FVector To = Bomb.GetLocationAt(Time) - Boss->GetVelocity() * Time;
            if (Boss->TraceHull(From, To, Point))
            {
                OutTime = Time;
                return Point + Boss->GetVelocity() * Time;
            }
            From = To;
        }
    }
    OutTime = Fuse;
    return Bomb.GetLocationAt(Fuse);
}

void ASkyBattlefield::UpdateBombs(float DeltaTime)
{
    const float Fuse = GetDefault<USkyBombSettings>()->Fuse;
    TArray<TPair<FVector, bool>, TInlineAllocator<4>> Blasts;
    for (int32 Index = Bombs.Num() - 1; Index >= 0; --Index)
    {
        FSkyBomb& Bomb = Bombs[Index];
        Bomb.Age += DeltaTime;
        const FVector Next = Bomb.GetLocationAt(FMath::Min(Bomb.Age, Fuse));
        const FVector Motion = Next - Bomb.Location;
        bool bDone = Bomb.Age >= Fuse || Next.Z <= 0.0;
        FVector Place = Next;
        for (const TWeakObjectPtr<USkyCombatantComponent>& Weak : Combatants)
        {
            const USkyCombatantComponent* Other = Weak.Get();
            // It has already moved in this frame, so its way began where it was before.
            if (Other && Other->bPlayerSide != Bomb.bFriendly && !Other->IsDown()
                && ClosestApproach(Bomb.Location - Other->GetLocation() + Other->GetVelocity() * DeltaTime, Motion - Other->GetVelocity() * DeltaTime) < FMath::Max(MissileHitRadius, Other->HitRadius))
            {
                Place = Other->GetLocation();
                bDone = true;
                break;
            }
        }
        if (FVector Point; Bomb.bFriendly && Boss.IsValid() && Boss->TraceHull(Bomb.Location, Next, Point))
        {
            Place = Point;
            bDone = true;
        }
        Bomb.Location = Next;
        if (FVector::DistSquared(Bomb.TrailEnd, Next) > FMath::Square(1600.0))
        {
            // Not right in front of the aircraft that fired it, where it would fill the view.
            if (Bomb.Age > 0.35f)
            {
                AddTrail(Bomb.TrailEnd, Next, 220.f, 650.f, 1.6f, 0.6f, 0.6f);
            }
            Bomb.TrailEnd = Next;
        }
        // Pulses faster and faster until it goes off.
        const float Pulse = 0.65f + 0.35f * FMath::Sin(Bomb.Age * Bomb.Age * 9.f);
        const float Size = FMath::GetMappedRangeValueClamped(FVector2f(0.05f, 0.9f), FVector2f(60.f, 950.f), Bomb.Age);
        AddGlow(Next, FVector::ZeroVector, Size, Size * 0.8f, 0.05f, FVector3f(16.f, 34.f, 60.f) * Pulse);
        if (bDone)
        {
            Blasts.Emplace(Place, Bomb.bFriendly);
            Bombs.RemoveAtSwap(Index);
        }
    }
    // Afterwards, because winning or losing by a blast may change everything here.
    for (const TPair<FVector, bool>& One : Blasts)
    {
        Blast(One.Key, One.Value);
    }
}

void ASkyBattlefield::Blast(const FVector& Location, bool bFriendly)
{
    const USkyBombSettings& Settings = *GetDefault<USkyBombSettings>();
    const double Radius = Settings.DamageDiameter * 50.0;
    int32 Hit = 0;
    for (USkyCombatantComponent* Other : GetSide(!bFriendly))
    {
        if (!Other->IsDown() && FVector::DistSquared(Other->GetLocation(), Location) < FMath::Square(Radius))
        {
            ++Hit;
            Other->TakeBlast((Location - Other->GetLocation()).GetSafeNormal(), Settings.DamageInMissiles);
        }
    }
    UE_LOG(LogSkyCombat, Log, TEXT("Bomb goes off, %d hit"), Hit);
    if (Cloudscape && Settings.CloudDiameter > 0.f)
    {
        Cloudscape->BlowHole(Location, Settings.CloudDiameter * 0.5f);
    }

    ++Explosions;
    LastExplosion = Location;
    ExplosionLoudness = 1.8f;
    ExplosionReach = 250000.f;
    const float Size = Radius * 2.0;
    // Fire that fills what it hits, and dark smoke that stays for a while.
    Burst(Location, FVector::ZeroVector, Size, 60, 14, Settings.CloudDiameter * 100.f);
    AddFire(Location, FVector::ZeroVector, Size * 0.25f, Size * 0.85f, 0.7f, 1.5f);
    for (int32 Index = 0; Index < 46; ++Index)
    {
        // Rises a little, as hot air does.
        const FVector Way = FMath::VRand();
        AddFire(Location + Way * Size * FMath::FRandRange(0.03f, 0.2f), Way * Size * FMath::FRandRange(0.2f, 0.75f) + FVector(0.0, 0.0, Size * 0.08), Size * 0.14f, Size * FMath::FRandRange(0.3f, 0.5f), FMath::FRandRange(0.9f, 2.1f), FMath::FRandRange(0.8f, 1.25f));
    }
    for (int32 Index = 0; Index < 46; ++Index)
    {
        const FVector Way = FMath::VRand();
        AddSmoke(Location + Way * Size * FMath::FRandRange(0.02f, 0.12f), Way * Size * FMath::FRandRange(0.1f, 0.4f) + FVector(0.0, 0.0, Size * 0.08), Size * 0.03f, Size * FMath::FRandRange(0.5f, 0.8f), FMath::FRandRange(4.f, 7.f), 1.f, FMath::FRandRange(0.02f, 0.09f));
    }
    // The blast wave: a ring of torn cloud racing outwards as fast as the hole opens.
    const double Reach = Settings.CloudDiameter * 50.0;
    for (int32 Index = 0; Index < 48; ++Index)
    {
        const FVector Way = FRotator(FMath::FRandRange(-7.f, 7.f), Index * 7.5, 0.0).Vector();
        AddSmoke(Location + Way * Reach * 0.12, Way * Reach * 0.85, Reach * 0.05f, Reach * 0.17f, 1.1f, 0.5f, 1.f);
    }
}

void ASkyBattlefield::UpdateBullets(float DeltaTime)
{
    for (int32 Index = Bullets.Num() - 1; Index >= 0; --Index)
    {
        FSkyBullet& Bullet = Bullets[Index];
        const FVector Motion = Bullet.Velocity * DeltaTime;
        bool bDone = (Bullet.Life -= DeltaTime) <= 0.f;
        for (const TWeakObjectPtr<USkyCombatantComponent>& Weak : Combatants)
        {
            USkyCombatantComponent* Other = Weak.Get();
            if (bDone || !Other || Other->bPlayerSide == Bullet.bFriendly || Other->IsDown())
            {
                continue;
            }
            if (ClosestApproach(Bullet.Location - Other->GetLocation(), Motion - Other->GetVelocity() * DeltaTime) < FMath::Max(BulletHitRadius, Other->HitRadius))
            {
                AddGlow(Other->GetLocation() + FMath::VRand() * 300.0, Other->GetVelocity(), 250.f, 60.f, 0.18f, FVector3f(50.f, 28.f, 8.f));
                Other->TakeBullet(-Motion.GetSafeNormal());
                bDone = true;
            }
        }
        // The hull swallows what misses the parts.
        if (FVector Point; !bDone && Bullet.bFriendly && Boss.IsValid() && Boss->TraceHull(Bullet.Location, Bullet.Location + Motion, Point))
        {
            AddGlow(Point, Boss->GetVelocity(), 220.f, 60.f, 0.15f, FVector3f(30.f, 20.f, 10.f));
            bDone = true;
        }
        Bullet.Location += Motion;
        if (bDone)
        {
            Bullets.RemoveAtSwap(Index);
        }
    }

    const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
    const FVector Eye = Camera ? Camera->GetCameraLocation() : FVector::ZeroVector;
    TArray<FTransform> Transforms;
    TArray<float> Colors;
    Transforms.Init(Unused, TracerCount);
    Colors.SetNumZeroed(TracerCount * 3);
    for (int32 Index = 0; Index < FMath::Min(Bullets.Num(), TracerCount); ++Index)
    {
        const FSkyBullet& Bullet = Bullets[Index];
        // Never thinner than about a pixel, or it would vanish in the distance.
        const double Thickness = FMath::Max(16.0, FVector::Dist(Eye, Bullet.Location) * 0.0013);
        Transforms[Index] = FTransform(Bullet.Velocity.ToOrientationQuat(), Bullet.Location, FVector(26.0, Thickness / 100.0, Thickness / 100.0));
        const FVector3f& Color = Bullet.bFriendly ? FriendlyTracer : EnemyTracer;
        Colors[Index * 3] = Color.X;
        Colors[Index * 3 + 1] = Color.Y;
        Colors[Index * 3 + 2] = Color.Z;
    }
    TracerMesh->SetCustomData(0, TracerCount - 1, Colors, false);
    TracerMesh->BatchUpdateInstancesTransforms(0, Transforms, true, true, true);
}

void ASkyBattlefield::UpdateMissiles(float DeltaTime)
{
    for (int32 Index = Missiles.Num() - 1; Index >= 0; --Index)
    {
        FSkyMissile& Missile = Missiles[Index];
        Missile.Speed = FMath::Min(Missile.Speed + MissileAcceleration * DeltaTime, MissileSpeed);
        bool bDone = (Missile.Life -= DeltaTime) <= 0.f;

        USkyCombatantComponent* Target = Missile.Target.Get();
        if (Target)
        {
            const FVector To = Target->GetLocation() - Missile.Location;
            if ((Missile.SightTimer -= DeltaTime) <= 0.f)
            {
                constexpr float Interval = 0.1f;
                Missile.SightTimer = Interval;
                const bool bClear = !Target->IsHidden() && IsClearBetween(Missile.Location, Target->GetLocation());
                Missile.BlindTime = bClear ? 0.f : Missile.BlindTime + Interval;
            }
            // It gives up when the target is hidden in cloud, or has slipped past it.
            const bool bPassed = (To.GetSafeNormal() | Missile.Direction) < 0.25;
            if (Missile.BlindTime > MissileMemory || bPassed || Target->IsDown())
            {
                UE_LOG(LogSkyCombat, Log, TEXT("Missile lost %s: %s"), *Target->GetOwner()->GetClass()->GetName(), Missile.BlindTime > MissileMemory ? TEXT("cloud") : bPassed ? TEXT("outturned") : TEXT("already down"));
                Missile.Target = nullptr;
                Missile.Life = FMath::Min(Missile.Life, 2.f);
            }
            else
            {
                const FVector Lead = To + Target->GetVelocity() * (To.Size() / Missile.Speed) * 0.85;
                Missile.Direction = FMath::VInterpNormalRotationTo(Missile.Direction, Lead.GetSafeNormal(), DeltaTime, MissileTurnRate);
            }
        }

        const FVector Motion = Missile.Direction * Missile.Speed * DeltaTime;
        for (const TWeakObjectPtr<USkyCombatantComponent>& Weak : Combatants)
        {
            USkyCombatantComponent* Other = Weak.Get();
            if (bDone || !Other || Other->bPlayerSide == Missile.bFriendly || Other->IsDown())
            {
                continue;
            }
            if (ClosestApproach(Missile.Location - Other->GetLocation(), Motion - Other->GetVelocity() * DeltaTime) < FMath::Max(MissileHitRadius, Other->HitRadius))
            {
                Explode(Other->GetLocation(), Other->GetVelocity(), 1600.f);
                Other->TakeMissile(-Motion.GetSafeNormal());
                bDone = true;
            }
        }
        if (FVector Point; !bDone && Missile.bFriendly && Boss.IsValid() && Boss->TraceHull(Missile.Location, Missile.Location + Motion, Point))
        {
            Explode(Point, Boss->GetVelocity(), 1600.f);
            bDone = true;
        }

        Missile.Location += Motion;
        if (FVector::DistSquared(Missile.TrailEnd, Missile.Location) > FMath::Square(1600.0))
        {
            AddTrail(Missile.TrailEnd, Missile.Location, 150.f, 480.f, 3.5f, 0.75f, 0.85f);
            Missile.TrailEnd = Missile.Location;
        }
        AddGlow(Missile.Location, FVector::ZeroVector, 260.f, 120.f, 0.05f, FVector3f(60.f, 36.f, 14.f));
        if (bDone)
        {
            Missiles.RemoveAtSwap(Index);
        }
    }
}

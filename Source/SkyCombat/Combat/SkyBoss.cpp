#include "SkyBoss.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "SkyBattlefield.h"
#include "SkyBossSettings.h"
#include "SkyCombatantComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr double Metre = 100.0;
    /** How far the wings are swept back (deg). */
    constexpr double Sweep = 24.0;
    /** It starts inside the low cloud layer. */
    constexpr double StartHeight = 1000.0 * Metre;
    constexpr double RiseSpeed = 130.0 * Metre;
    constexpr double ClimbSpeed = 20.0 * Metre;
    /** Salvos are not fired at a player closer than this: the missiles could not turn in time. */
    constexpr double SalvoNearest = 500.0 * Metre;
    constexpr float SalvoSpacing = 0.3f;
    constexpr float NewsStay = 3.f;
    constexpr float SinkTime = 14.f;

    /** A place on a wing: metres out along it, metres ahead of its middle line, and height. */
    FVector OnWing(int32 Side, double Out, double Ahead, double Up)
    {
        const double Sin = FMath::Sin(FMath::DegreesToRadians(Sweep)), Cos = FMath::Cos(FMath::DegreesToRadians(Sweep));
        return FVector(10.0 - Out * Sin + Ahead * Cos, Side * (50.0 + Out * Cos + Ahead * Sin), Up);
    }

    const TCHAR* GetPartName(ESkyBossPart Kind)
    {
        switch (Kind)
        {
        case ESkyBossPart::Engine: return TEXT("エンジン");
        case ESkyBossPart::Radar: return TEXT("レーダー");
        case ESkyBossPart::Launcher: return TEXT("発射口");
        default: return TEXT("砲台");
        }
    }
}

ASkyBoss::ASkyBoss()
{
    PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeShape(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereShape(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    Cube = CubeShape.Object;
    Sphere = SphereShape.Object;

    AddHull(FVector(0.0, 0.0, 0.0), FVector(210.0, 120.0, 45.0), 0.0);
    AddHull(FVector(90.0, 0.0, 0.0), FVector(85.0, 85.0, 32.0), 45.0);
    for (const int32 Side : { -1, 1 })
    {
        AddHull(OnWing(Side, 95.0, 0.0, 0.0), FVector(130.0, 200.0, 30.0), Side * Sweep);
        AddHull(OnWing(Side, 275.0, 10.0, 0.0), FVector(90.0, 190.0, 20.0), Side * Sweep);
    }

    // Engines stick out behind the wings, where they can be hit from above and below.
    for (const int32 Side : { -1, 1 })
    {
        AddEngine(OnWing(Side, 70.0, -80.0, 0.0), Side);
        AddEngine(OnWing(Side, 215.0, -52.0, 0.0), Side);
    }
    FSkyBossPart& Radar = AddPart(ESkyBossPart::Radar, FVector(20.0, 0.0, 31.0), 0, 18.f);
    Radar.Meshes.Add(AddMesh(RootComponent, Sphere, FVector(20.0, 0.0, 28.0), FVector(30.0, 30.0, 26.0), 0.0));
    for (const int32 Side : { -1, 1 })
    {
        AddLauncher(OnWing(Side, 120.0, 15.0, 19.0), Side);
        AddLauncher(FVector(-20.0, Side * 35.0, -26.5), Side);
        // Two above and four below: from above is the easier way in.
        AddTurret(OnWing(Side, 250.0, 15.0, 15.0), Side);
        AddTurret(OnWing(Side, 110.0, 10.0, -20.0), Side);
        AddTurret(OnWing(Side, 290.0, 10.0, -15.0), Side);
    }
}

UStaticMeshComponent* ASkyBoss::AddMesh(USceneComponent* Parent, UStaticMesh* Shape, const FVector& Place, const FVector& Size, double Yaw)
{
    UStaticMeshComponent* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Mesh%d"), MeshCount++));
    Mesh->SetupAttachment(Parent);
    Mesh->SetStaticMesh(Shape);
    Mesh->SetRelativeLocationAndRotation(Place * Metre, FRotator(0.0, Yaw, 0.0));
    Mesh->SetRelativeScale3D(Size); // The shapes are 1 m wide.
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    return Mesh;
}

void ASkyBoss::AddHull(const FVector& Place, const FVector& Size, double Yaw)
{
    UStaticMeshComponent* Box = AddMesh(RootComponent, Cube, Place, Size, Yaw);
    // Solid: flying into it is the end.
    Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Hull.Add(Box);
}

FSkyBossPart& ASkyBoss::AddPart(ESkyBossPart Kind, const FVector& Place, int32 Side, float HitRadius)
{
    USkyCombatantComponent* Combatant = CreateDefaultSubobject<USkyCombatantComponent>(*FString::Printf(TEXT("Part%d"), Parts.Num()));
    Combatant->Place = Place * Metre;
    Combatant->HitRadius = HitRadius * Metre;
    Combatant->PartName = GetPartName(Kind);
    Combatant->bVital = Kind == ESkyBossPart::Engine;
    Combatant->KeepAway = 55000.0;
    // Its weapons are fired from here instead.
    Combatant->LockRange = 0.f;
    FSkyBossPart& Part = Parts.AddDefaulted_GetRef();
    Part.Combatant = Combatant;
    Part.Kind = Kind;
    Part.Side = Side;
    return Part;
}

void ASkyBoss::AddEngine(const FVector& Place, int32 Side)
{
    FSkyBossPart& Part = AddPart(ESkyBossPart::Engine, Place, Side, 24.f);
    Part.Meshes.Add(AddMesh(RootComponent, Cube, Place, FVector(60.0, 30.0, 28.0), 0.0));
}

void ASkyBoss::AddLauncher(const FVector& Place, int32 Side)
{
    FSkyBossPart& Part = AddPart(ESkyBossPart::Launcher, Place, Side, 16.f);
    Part.Meshes.Add(AddMesh(RootComponent, Cube, Place, FVector(28.0, 18.0, 8.0), 0.0));
}

void ASkyBoss::AddTurret(const FVector& Place, int32 Side)
{
    FSkyBossPart& Part = AddPart(ESkyBossPart::Turret, Place, Side, 14.f);
    Part.Gun = CreateDefaultSubobject<USceneComponent>(*FString::Printf(TEXT("Gun%d"), Parts.Num()));
    Part.Gun->SetupAttachment(RootComponent);
    Part.Gun->SetRelativeLocation(Place * Metre);
    Part.Meshes.Add(AddMesh(Part.Gun, Sphere, FVector::ZeroVector, FVector(14.0), 0.0));
    Part.Meshes.Add(AddMesh(Part.Gun, Cube, FVector(11.0, 0.0, 0.0), FVector(16.0, 2.5, 2.5), 0.0));
}

void ASkyBoss::BeginPlay()
{
    const USkyBossSettings& Settings = *GetDefault<USkyBossSettings>();
    // Before the parts begin play, which fills up their health.
    for (FSkyBossPart& Part : Parts)
    {
        const FSkyPartStrength& Strength = Part.Kind == ESkyBossPart::Engine ? Settings.Engine : Part.Kind == ESkyBossPart::Radar ? Settings.Radar
            : Part.Kind == ESkyBossPart::Launcher ? Settings.Launcher : Settings.Turret;
        // A little more than the share, or rounding would ask for one shot too many.
        Part.Combatant->MaxHealth = 100.f;
        Part.Combatant->BulletDamage = 100.01f / FMath::Max(Strength.Bullets, 1);
        Part.Combatant->MissileDamage = 100.01f / FMath::Max(Strength.Missiles, 1);
        Part.PauseLeft = FMath::FRandRange(0.f, Settings.TurretPauseTime);
    }
    Super::BeginPlay();

    Battlefield = ASkyBattlefield::Get(GetWorld());
    if (Battlefield)
    {
        Battlefield->Boss = this;
    }
    auto Load = [](const TCHAR* Name) { return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Models/%s.%s"), Name, Name)); };
    UMaterialInterface* HullMaterial = Load(TEXT("MI_Metal"));
    UMaterialInterface* PartMaterial = Load(TEXT("MI_Red"));
    UMaterialInterface* EngineMaterial = Load(TEXT("MI_Trim"));
    BrokenMaterial = Load(TEXT("MI_Rubber"));
    for (UStaticMeshComponent* Box : Hull)
    {
        Box->SetMaterial(0, HullMaterial);
    }
    for (int32 Index = 0; Index < Parts.Num(); ++Index)
    {
        for (UStaticMeshComponent* Mesh : Parts[Index].Meshes)
        {
            Mesh->SetMaterial(0, Parts[Index].Kind == ESkyBossPart::Engine ? EngineMaterial : PartMaterial);
        }
        Parts[Index].Combatant->OnDown.AddWeakLambda(this, [this, Index]() { OnPartDown(Index); });
    }
    Arrive();
}

USkyCombatantComponent* ASkyBoss::GetFoe() const
{
    USkyCombatantComponent* Foe = Parts[0].Combatant->GetTarget();
    return Foe && !Foe->IsDown() ? Foe : nullptr;
}

void ASkyBoss::Arrive()
{
    const USkyBossSettings& Settings = *GetDefault<USkyBossSettings>();
    const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    const FVector Center = Player ? Player->GetActorLocation() : GetActorLocation();
    const double Facing = Player ? Player->GetActorRotation().Yaw : 0.0;
    FVector Best = Center + FRotator(0.0, Facing, 0.0).RotateVector(FVector(Settings.StartDistance * Metre, 0.0, 0.0));
    double BestScore = -TNumericLimits<double>::Max();
    for (int32 Try = 0; Try < 150 && Battlefield; ++Try)
    {
        const double Turn = FMath::FRandRange(-60.f, 60.f);
        FVector Place = Center + FRotator(0.0, Facing + Turn, 0.0).RotateVector(FVector(Settings.StartDistance * Metre * FMath::FRandRange(0.9f, 1.25f), 0.0, 0.0));
        // Cloud below to come out of, clear air above to be seen in.
        double Score = -FMath::Abs(Turn) / 60.0;
        for (const FVector2D& Spot : { FVector2D(0.0, 0.0), FVector2D(0.0, 35000.0), FVector2D(0.0, -35000.0), FVector2D(25000.0, 0.0), FVector2D(-25000.0, 0.0) })
        {
            const FVector At = Place + FVector(Spot.GetRotated(Facing + 90.0), 0.0);
            Score += 0.4 * Battlefield->GetCloudDensity(FVector(At.X, At.Y, StartHeight));
            Score -= 2.0 * Battlefield->GetCloudDensity(FVector(At.X, At.Y, Settings.Altitude * Metre));
        }
        Place.Z = Settings.Altitude * Metre;
        Score += Battlefield->IsClearBetween(Center, Place) ? 2.0 : 0.0;
        if (Score > BestScore)
        {
            BestScore = Score;
            Best = Place;
        }
    }
    Best.Z = StartHeight;
    // Across the player's view, where its size shows.
    Course = FMath::UnwindDegrees(Facing + (FMath::RandBool() ? 75.0 : -75.0));
    SetActorLocationAndRotation(Best, FRotator(0.0, Course, 0.0));
    SalvoWait = Settings.PeaceTime;
    NextCourse = 15.f;
    UE_LOG(LogSkyCombat, Log, TEXT("Boss rises %.0f m from the player"), FVector::Dist2D(Best, Center) / Metre);
}

bool ASkyBoss::TraceHull(const FVector& From, const FVector& To, FVector& OutPoint) const
{
    bool bHit = false;
    double Nearest = 0.0;
    FHitResult Hit;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(SkyBossHull), false);
    for (UStaticMeshComponent* Box : Hull)
    {
        if (Box->LineTraceComponent(Hit, From, To, Query) && (!bHit || Hit.Time < Nearest))
        {
            bHit = true;
            Nearest = Hit.Time;
            OutPoint = Hit.bStartPenetrating ? From : FVector(Hit.ImpactPoint);
        }
    }
    return bHit;
}

bool ASkyBoss::Contains(const FVector& Location) const
{
    for (const UStaticMeshComponent* Box : Hull)
    {
        // The cube reaches 50 either way from its middle.
        if (Box->GetComponentTransform().InverseTransformPosition(Location).GetAbsMax() < 50.0)
        {
            return true;
        }
    }
    return false;
}

int32 ASkyBoss::CountParts(ESkyBossPart Kind) const
{
    int32 Count = 0;
    for (const FSkyBossPart& Part : Parts)
    {
        Count += Part.Kind == Kind && !Part.Combatant->IsDown() ? 1 : 0;
    }
    return Count;
}

FString ASkyBoss::GetNews() const
{
    return NewsTime > 0.f ? News : FString();
}

void ASkyBoss::OnPartDown(int32 Index)
{
    FSkyBossPart& Part = Parts[Index];
    for (UStaticMeshComponent* Mesh : Part.Meshes)
    {
        // Burnt out and slumped.
        Mesh->SetMaterial(0, BrokenMaterial);
        Mesh->SetRelativeScale3D(Mesh->GetRelativeScale3D() * FVector(0.8, 0.8, 0.6));
    }
    if (IsDying() || !Battlefield)
    {
        return;
    }
    const int32 Left = CountParts(Part.Kind);
    News = FString::Printf(TEXT("%s破壊"), GetPartName(Part.Kind));
    if (Left > 0)
    {
        News += FString::Printf(TEXT("  残り %d"), Left);
    }
    NewsTime = NewsStay;
    UE_LOG(LogSkyCombat, Log, TEXT("Boss loses a part: %s"), *GetReport());
    Battlefield->Explode(Part.Combatant->GetLocation(), Motion, Part.Kind == ESkyBossPart::Engine ? 5000.f : 3000.f);

    if (Part.Kind == ESkyBossPart::Engine && Left == 0)
    {
        DyingTime = 0.f;
        Charge = 0.f;
        SalvoLeft = 0;
        NewsTime = 0.f;
        // Nothing is left to aim at.
        for (const FSkyBossPart& Other : Parts)
        {
            Other.Combatant->bAboutToFire = false;
            Other.Combatant->Crash();
        }
        OnDefeated.Broadcast();
    }
}

void ASkyBoss::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (!Battlefield)
    {
        return;
    }
    Age += DeltaTime;
    NewsTime -= DeltaTime;
    if (IsDying())
    {
        Sink(DeltaTime);
        return;
    }
    Fly(DeltaTime);
    UpdateSalvo(DeltaTime);
    UpdateTurrets(DeltaTime);
    UpdateFire(DeltaTime);
}

double ASkyBoss::ChooseCourse() const
{
    const FVector Location = GetActorLocation();
    const double Heading = GetActorRotation().Yaw;
    const USkyCombatantComponent* Foe = GetFoe();
    const FVector ToFoe = Foe ? Foe->GetLocation() - Location : FVector::ZeroVector;
    // Comes along when the player is far away; otherwise goes round in a wide circle.
    const double Wish = ToFoe.Size2D() > 300000.0 ? ToFoe.Rotation().Yaw : Heading + 25.0;
    double Best = Heading, BestCost = TNumericLimits<double>::Max();
    for (int32 Step = -6; Step <= 6; ++Step)
    {
        const double Candidate = Heading + Step * 20.0;
        double Cost = FMath::Abs(FMath::FindDeltaAngleDegrees(Candidate, Wish)) / 90.0;
        for (double Ahead = 80000.0; Ahead <= 560000.0; Ahead += 80000.0)
        {
            for (const double Aside : { -30000.0, 30000.0 })
            {
                const FVector At = Location + FRotator(0.0, Candidate, 0.0).RotateVector(FVector(Ahead, Aside, 0.0));
                Cost += Battlefield->GetCloudDensity(At) * (Ahead < 250000.0 ? 1.0 : 0.5);
            }
        }
        if (Cost < BestCost)
        {
            BestCost = Cost;
            Best = Candidate;
        }
    }
    return Best;
}

void ASkyBoss::Fly(float DeltaTime)
{
    const USkyBossSettings& Settings = *GetDefault<USkyBossSettings>();
    if ((NextCourse -= DeltaTime) <= 0.f)
    {
        NextCourse = 2.f;
        Course = ChooseCourse();
    }
    FVector Location = GetActorLocation();
    FRotator Rotation = GetActorRotation();
    const double Error = FMath::FindDeltaAngleDegrees(Rotation.Yaw, Course);
    TurnSpeed = FMath::FInterpTo(TurnSpeed, FMath::Clamp(Error * 0.2, -Settings.TurnRate, Settings.TurnRate), DeltaTime, 0.5f);

    // Lower and leaning towards the dead engines.
    int32 Lost = 0, Lean = 0;
    for (const FSkyBossPart& Part : Parts)
    {
        if (Part.Kind == ESkyBossPart::Engine && Part.Combatant->IsDown())
        {
            ++Lost;
            Lean += Part.Side;
        }
    }
    const double Height = (Settings.Altitude - Settings.SinkPerEngine * Lost) * Metre;
    bRisen |= Location.Z > Height - 5000.0;
    const double Climb = FMath::Clamp((Height - Location.Z) * 0.4, -ClimbSpeed, bRisen ? ClimbSpeed : RiseSpeed);
    Rotation.Yaw += TurnSpeed * DeltaTime;
    Rotation.Roll = FMath::FInterpTo(Rotation.Roll, TurnSpeed * 2.0 + Lean * 5.0, DeltaTime, 0.4f);
    Rotation.Pitch = FMath::FInterpTo(Rotation.Pitch, bRisen ? 0.0 : 6.0, DeltaTime, 0.5f);

    Motion = FRotator(0.0, Rotation.Yaw, 0.0).Vector() * Settings.Speed * Metre + FVector(0.0, 0.0, FMath::FInterpTo(Motion.Z, Climb, DeltaTime, 1.f));
    Location += Motion * DeltaTime;
    SetActorLocationAndRotation(Location, Rotation);

    // Drags cloud along on its way up.
    if (!bRisen && Location.Z > StartHeight + 10000.0)
    {
        for (int32 Count = 0; Count < 2; ++Count)
        {
            const FVector At = OnWing(FMath::RandBool() ? 1 : -1, FMath::FRandRange(-40.f, 360.f), FMath::FRandRange(-50.f, 30.f), -20.0) * Metre;
            Battlefield->AddSmoke(GetActorTransform().TransformPosition(At), Motion * 0.3, 3000.f, 7000.f, 5.f, 0.6f, 0.9f);
        }
    }
}

void ASkyBoss::UpdateSalvo(float DeltaTime)
{
    const USkyBossSettings& Settings = *GetDefault<USkyBossSettings>();
    USkyCombatantComponent* Foe = GetFoe();
    TArray<FSkyBossPart*, TInlineAllocator<4>> Ready;
    if (Foe)
    {
        const double Distance = FVector::Dist(Foe->GetLocation(), GetActorLocation());
        for (FSkyBossPart& Part : Parts)
        {
            if (Part.Kind == ESkyBossPart::Launcher && !Part.Combatant->IsDown() && Part.Combatant->SeesTarget()
                && Distance < Settings.SalvoRange * Metre && Distance > SalvoNearest)
            {
                Ready.Add(&Part);
            }
        }
    }

    if (SalvoLeft > 0)
    {
        if ((SalvoTimer -= DeltaTime) <= 0.f)
        {
            SalvoTimer = SalvoSpacing;
            --SalvoLeft;
            if (!Ready.IsEmpty())
            {
                USkyCombatantComponent& Launcher = *Ready[NextLauncher++ % Ready.Num()]->Combatant;
                // Up and outwards first, but not so far that the missile loses sight of the player.
                const FVector To = (Foe->GetLocation() - Launcher.GetLocation()).GetSafeNormal();
                const FVector Out = GetActorUpVector() * (Launcher.Place.Z > 0.0 ? 1.0 : -1.0);
                const FVector Direction = (To + Out * 0.3 + FMath::VRand() * 0.12).GetSafeNormal();
                Battlefield->FireMissile(&Launcher, Foe, Launcher.GetLocation() + Out * 600.0, Direction, Settings.Speed * Metre + 8000.0);
                Battlefield->AddSmoke(Launcher.GetLocation() + Out * 900.0, Motion, 900.f, 3500.f, 3.f, 0.9f, 0.7f);
            }
        }
        return;
    }

    SalvoWait -= DeltaTime;
    const bool bCharging = SalvoWait <= 0.f && !Ready.IsEmpty();
    const float Seconds = Settings.SalvoWarning * (CountParts(ESkyBossPart::Radar) > 0 ? 1.f : Settings.WarningWithoutRadar);
    // Like a lock: hiding in cloud undoes it.
    Charge = FMath::Clamp(Charge + (bCharging ? DeltaTime / FMath::Max(Seconds, 0.1f) : -DeltaTime), 0.f, 1.f);
    if (Charge >= 1.f)
    {
        Charge = 0.f;
        SalvoWait = CountParts(ESkyBossPart::Engine) <= 2 ? Settings.AngrySalvoPause : Settings.SalvoPause;
        SalvoLeft = Ready.Num() * Settings.MissilesPerLauncher;
        SalvoTimer = 0.f;
        ++SalvosFired;
    }
    for (const FSkyBossPart& Part : Parts)
    {
        Part.Combatant->bAboutToFire = Part.Kind == ESkyBossPart::Launcher && Charge > 0.05f;
    }
}

void ASkyBoss::UpdateTurrets(float DeltaTime)
{
    const USkyBossSettings& Settings = *GetDefault<USkyBossSettings>();
    const USkyCombatantComponent* Foe = GetFoe();
    // Counted from the start of a burst until halfway through the pause after it, so that bursts come one after another.
    int32 Firing = 0;
    for (const FSkyBossPart& Part : Parts)
    {
        Firing += Part.Kind == ESkyBossPart::Turret && !Part.Combatant->IsDown() && Part.PauseLeft > Settings.TurretPauseTime * 0.5f ? 1 : 0;
    }
    FirstTurret = (FirstTurret + 1) % Parts.Num();
    for (int32 Count = 0; Count < Parts.Num(); ++Count)
    {
        FSkyBossPart& Part = Parts[(FirstTurret + Count) % Parts.Num()];
        if (Part.Kind != ESkyBossPart::Turret || Part.Combatant->IsDown())
        {
            continue;
        }
        const USkyCombatantComponent& Self = *Part.Combatant;
        const FVector Location = Self.GetLocation();
        Part.PauseLeft -= DeltaTime;
        const bool bSees = Foe && Self.SeesTarget();
        const FVector Wanted = bSees ? (Self.GetLeadPoint() - Location).GetSafeNormal() : GetActorForwardVector();
        Part.Aim = FMath::VInterpNormalRotationTo(Part.Aim, Wanted, DeltaTime, Settings.TurretTurnRate);
        Part.Gun->SetWorldRotation(Part.Aim.Rotation());

        const bool bInRange = bSees && Age > Settings.PeaceTime && FVector::DistSquared(Foe->GetLocation(), Location) < FMath::Square(Settings.TurretRange * Metre);
        if (!bInRange)
        {
            Part.BurstLeft = 0.f;
            continue;
        }
        if (Part.BurstLeft <= 0.f && Part.PauseLeft <= 0.f && Firing < Settings.MostTurretsFiring && (Part.Aim | Wanted) > 0.995)
        {
            ++Firing;
            Part.BurstLeft = Settings.TurretBurstTime;
            Part.PauseLeft = Settings.TurretBurstTime + Settings.TurretPauseTime * FMath::FRandRange(0.8f, 1.2f);
            Part.ShotTimer = 0.f;
        }
        if (Part.BurstLeft > 0.f)
        {
            Part.BurstLeft -= DeltaTime;
            const float Interval = 1.f / FMath::Max(Settings.TurretBulletsPerSecond, 1.f);
            for (Part.ShotTimer += DeltaTime; Part.ShotTimer >= Interval; Part.ShotTimer -= Interval)
            {
                // Evenly over the whole cone. VRandCone crowds them around its middle, where the player is.
                const FVector Across = (Part.Aim ^ FMath::VRand()).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
                const FVector Direction = Part.Aim.RotateAngleAxis(Settings.TurretSpread * FMath::Sqrt(FMath::FRand()), Across);
                ++TurretShots;
                Battlefield->FireBullet(Part.Combatant, Location + Part.Aim * 2000.0, Direction * ASkyBattlefield::BulletSpeed + Motion);
            }
        }
    }
}

void ASkyBoss::UpdateFire(float DeltaTime)
{
    const FVector Back = -GetActorForwardVector();
    const bool bPuff = (SmokeTimer -= DeltaTime) <= 0.f;
    if (bPuff)
    {
        SmokeTimer = 0.25f;
    }
    for (const FSkyBossPart& Part : Parts)
    {
        const FVector Location = Part.Combatant->GetLocation();
        const bool bEngine = Part.Kind == ESkyBossPart::Engine;
        if (!Part.Combatant->IsDown())
        {
            if (bEngine)
            {
                Battlefield->AddGlow(Location + Back * 3100.0 + Motion * DeltaTime, Motion, 2200.f, 1800.f, DeltaTime * 1.5f, FVector3f(24.f, 10.f, 3.5f));
            }
        }
        else if (bPuff && (bEngine || FMath::RandBool()))
        {
            const float Size = bEngine ? 2200.f : 1000.f;
            Battlefield->AddSmoke(Location, Motion * 0.3 + FMath::VRand() * 500.0, Size, Size * 3.5f, bEngine ? 8.f : 5.f, 0.9f, 0.05f);
            Battlefield->AddGlow(Location + FMath::VRand() * Size * 0.3, Motion, Size * 0.7f, Size * 0.3f, 0.3f, FVector3f(36.f, 14.f, 3.f));
        }
    }
}

void ASkyBoss::Sink(float DeltaTime)
{
    DyingTime += DeltaTime;
    Motion.Z -= 1100.0 * DeltaTime;
    FRotator Rotation = GetActorRotation();
    Rotation.Pitch = FMath::FInterpConstantTo(Rotation.Pitch, -25.0, DeltaTime, 2.5f);
    Rotation.Roll += (Rotation.Roll >= 0.0 ? 2.5 : -2.5) * DeltaTime;
    SetActorLocationAndRotation(GetActorLocation() + Motion * DeltaTime, Rotation);
    UpdateFire(DeltaTime);
    if ((BlastTimer -= DeltaTime) <= 0.f)
    {
        BlastTimer = FMath::FRandRange(0.25f, 0.6f);
        const FVector At = OnWing(FMath::RandBool() ? 1 : -1, FMath::FRandRange(-40.f, 350.f), FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-20.f, 20.f)) * Metre;
        Battlefield->Explode(GetActorTransform().TransformPosition(At), Motion, FMath::FRandRange(3000.f, 6500.f));
    }
    if (DyingTime > SinkTime || GetActorLocation().Z < 0.0)
    {
        Destroy();
    }
}

bool ASkyBoss::BreakPart(int32 Kind)
{
    for (const FSkyBossPart& Part : Parts)
    {
        if (int32(Part.Kind) == Kind && !Part.Combatant->IsDown())
        {
            Part.Combatant->Crash();
            return true;
        }
    }
    return false;
}

FString ASkyBoss::GetReport() const
{
    const USkyCombatantComponent* Foe = GetFoe();
    int32 Seen = 0;
    for (const FSkyBossPart& Part : Parts)
    {
        Seen += Part.Combatant->SeesTarget() ? 1 : 0;
    }
    return FString::Printf(TEXT("engines=%d radar=%d launchers=%d turrets=%d shots=%d seen=%d charge=%.2f salvos=%d height=%.0f roll=%.1f risen=%d dying=%d distance=%.0f"),
        CountParts(ESkyBossPart::Engine), CountParts(ESkyBossPart::Radar), CountParts(ESkyBossPart::Launcher), CountParts(ESkyBossPart::Turret), TurretShots, Seen, Charge, SalvosFired,
        GetActorLocation().Z / Metre, GetActorRotation().Roll, bRisen, IsDying(), Foe ? FVector::Dist(Foe->GetLocation(), GetActorLocation()) / Metre : 0.0);
}

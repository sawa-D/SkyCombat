#include "SkyPilot.h"

#include "../Flight/SkyFlightMovementComponent.h"
#include "SkyBattlefield.h"
#include "SkyBoss.h"
#include "SkyCombatantComponent.h"

namespace
{
    // Distances in cm.
    constexpr double GunRange = 110000.0;
    constexpr double TooClose = 32000.0;
    constexpr double ThreatRange = 170000.0;
    /** Companions passing closer than this within the next seconds turn away from each other. */
    constexpr double ClearDistance = 20000.0;
    constexpr double ClearTime = 2.5;
    /** Turns away from the boss's hull this long (s) before flying into it. */
    constexpr double HullTime = 3.5;
    constexpr double LowestAltitude = 90000.0;
    constexpr double HighestAltitude = 480000.0;
    /** Leaves cloud above the first amount of ice, and is ready to enter again below the second. */
    constexpr float TooMuchIce = 0.55f;
    constexpr float LittleIce = 0.25f;

    double AngleBetween(const FVector& A, const FVector& B)
    {
        return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(A.GetSafeNormal() | B.GetSafeNormal(), -1.0, 1.0)));
    }
}

void FSkyPilot::Reset()
{
    const FSkyPilotSkill Kept = Skill;
    *this = FSkyPilot();
    Skill = Kept;
}

void FSkyPilot::Enter(EState NewState)
{
    State = NewState;
    StateTime = 0.f;
}

void FSkyPilot::Fly(float DeltaTime, USkyFlightMovementComponent& Movement, USkyCombatantComponent& Self, const ASkyBattlefield& Battlefield)
{
    StateTime += DeltaTime;
    TotalTime += DeltaTime;
    NextEvade -= DeltaTime;
    MissileWait -= DeltaTime;
    WayOutTime -= DeltaTime;
    SinceSeen += DeltaTime;

    const USkyCombatantComponent* Foe = Self.GetTarget();
    const FVector Location = Self.GetLocation();
    if (Foe && (Self.SeesTarget() || SinceSeen > 100.f))
    {
        LastSeen = Foe->GetLocation();
        SinceSeen = 0.f;
    }
    // Radar: only thick cloud around the other aircraft hides it. Cloud in between just spoils the shot.
    const bool bOnRadar = Foe && !Foe->IsHidden();
    if (bOnRadar)
    {
        LastSeen = Foe->GetLocation();
    }

    ChooseState(Movement, Self, Battlefield);

    FVector Direction = Self.GetNose();
    float Throttle = 0.8f;
    switch (State)
    {
    case EState::Chase:
    {
        const double Distance = FVector::Dist(Location, LastSeen);
        const FVector Aim = Foe && Distance < GunRange * 1.3 ? Self.GetLeadPoint() : Flank(Self, Battlefield, LastSeen);
        Direction = Aim - Location;
        // Hangs back instead of overshooting a slower target.
        const double Closing = Movement.ForwardSpeed - (Foe ? Foe->GetVelocity().Size() : 0.0);
        Throttle = Distance > 130000.0 ? 1.f : Distance > 60000.0 ? 0.75f : (Closing > 0.0 ? 0.1f : 0.6f);
        break;
    }
    case EState::Search:
        if (StateTime < 0.05f || FVector::DistSquared(Location, Goal) < FMath::Square(60000.0) || StateTime > (bOnRadar ? 2.f : 10.f))
        {
            // Straight for it while the radar shows it; otherwise around the last known place.
            Goal = LastSeen + FMath::VRand().GetSafeNormal2D() * (bOnRadar ? FMath::FRandRange(0.f, 25000.f) : FMath::FRandRange(20000.f, 160000.f));
            Goal.Z = FMath::Clamp(LastSeen.Z + FMath::FRandRange(-40000.f, 40000.f), LowestAltitude * 1.4, HighestAltitude * 0.85);
            StateTime = 0.05f;
        }
        Direction = (bOnRadar ? Flank(Self, Battlefield, Goal) : Goal) - Location;
        Throttle = FVector::DistSquared(Location, LastSeen) > FMath::Square(150000.0) ? 1.f : 0.8f;
        break;
    case EState::Evade:
        Throttle = bBraking && StateTime < 2.5f ? 0.f : 1.f;
        if (bToCloud)
        {
            Direction = Goal - Location;
            if (Direction.SizeSquared() < FMath::Square(25000.0))
            {
                bToCloud = false; // Inside: carry on in a gentle turn until the ice drives it out.
                BreakDirection = Self.GetNose().RotateAngleAxis(FMath::RandBool() ? 50.0 : -50.0, FVector::UpVector);
            }
        }
        else
        {
            if ((JinkTime -= DeltaTime) <= 0.f)
            {
                JinkTime = FMath::FRandRange(1.8f, 3.2f);
                const double Turn = FMath::FRandRange(70.f, 130.f) * (FMath::RandBool() ? 1.0 : -1.0);
                BreakDirection = Self.GetNose().GetSafeNormal2D().RotateAngleAxis(Turn, FVector::UpVector);
                BreakDirection.Z = FMath::FRandRange(-0.45f, 0.45f);
            }
            Direction = BreakDirection;
        }
        break;
    case EState::Pass:
        Throttle = 1.f;
        Direction = BreakDirection;
        break;
    }

    // Ice: get out of the cloud before the controls go.
    if (Movement.Icing > TooMuchIce)
    {
        bLeavingCloud = true;
    }
    else if (Movement.Icing < LittleIce)
    {
        bLeavingCloud = false;
    }
    if (bLeavingCloud && Self.GetCloudDensity() > 0.05f)
    {
        if (WayOutTime <= 0.f)
        {
            WayOutTime = 1.f;
            WayOut = FindWayOut(Self, Battlefield);
        }
        Direction = WayOut;
        Throttle = 1.f;
    }

    Direction = KeepClear(Self, Battlefield, Direction);
    if (Battlefield.IsHullBetween(Location, Location + Self.GetVelocity() * HullTime))
    {
        // Over or under the boss, whichever side it is on already.
        const double Way = Location.Z > Battlefield.Boss->GetActorLocation().Z ? 1.0 : -1.0;
        Direction = Self.GetNose().GetSafeNormal2D() + FVector(0.0, 0.0, Way * 1.5);
    }

    Movement.SetThrottleInput(Throttle);
    Steer(Movement, Location, Self.GetOwner()->GetActorRotation(), Direction);
    Shoot(DeltaTime, Self);
}

FVector FSkyPilot::Flank(const USkyCombatantComponent& Self, const ASkyBattlefield& Battlefield, const FVector& Aim) const
{
    const ASkyBattlefield::FCombatants Mates = Battlefield.GetMates(Self);
    if (Mates.IsEmpty())
    {
        return Aim;
    }
    const FVector Location = Self.GetLocation();
    const FVector Across = (FVector::UpVector ^ (Aim - Location)).GetSafeNormal();
    // Whoever is further to one side goes round that side. In line with each other, a small fixed bias decides.
    const double Apart = (Location - Mates[0]->GetLocation()) | Across;
    const double Side = FMath::Clamp(Apart / 20000.0 + (Self.GetUniqueID() < Mates[0]->GetUniqueID() ? -0.3 : 0.3), -1.0, 1.0);
    // Little enough to keep the foe within the angle for a lock, and nothing at all once in gun range.
    const double Beyond = FMath::Max(0.0, FVector::Dist(Location, Aim) - GunRange);
    return Aim + Across * Side * FMath::Min(Beyond * 0.4, 80000.0);
}

FVector FSkyPilot::KeepClear(const USkyCombatantComponent& Self, const ASkyBattlefield& Battlefield, const FVector& Direction) const
{
    FVector Result = Direction.GetSafeNormal();
    for (const USkyCombatantComponent* Mate : Battlefield.GetMates(Self))
    {
        const FVector Offset = Self.GetLocation() - Mate->GetLocation();
        const FVector Motion = Self.GetVelocity() - Mate->GetVelocity();
        const double When = FMath::Clamp(-(Offset | Motion) / FMath::Max(Motion.SizeSquared(), 1.0), 0.0, ClearTime);
        const FVector Nearest = Offset + Motion * When;
        const double Gap = Nearest.Size();
        if (Gap < ClearDistance)
        {
            // On a collision course there is no "away": one goes up and the other down.
            const FVector Apart = FVector(0.0, 0.0, Self.GetUniqueID() < Mate->GetUniqueID() ? -1.0 : 1.0);
            const FVector Away = (Nearest + Apart * 3000.0).GetSafeNormal(UE_SMALL_NUMBER, Apart);
            Result += Away * 1.5 * (1.0 - Gap / ClearDistance);
        }
    }
    return Result;
}

void FSkyPilot::ChooseState(const USkyFlightMovementComponent& Movement, const USkyCombatantComponent& Self, const ASkyBattlefield& Battlefield)
{
    const USkyCombatantComponent* Foe = Self.GetTarget();
    if (!Foe || Foe->IsDown())
    {
        if (State != EState::Search)
        {
            Enter(EState::Search);
        }
        return;
    }

    const FVector ToFoe = Foe->GetLocation() - Self.GetLocation();
    const double Distance = ToFoe.Size();
    const FSkyMissile* Missile = Battlefield.FindThreat(&Self);
    const bool bMissileNear = Missile && FVector::DistSquared(Missile->Location, Self.GetLocation()) < FMath::Square(200000.0);
    const bool bChased = Self.SeesTarget() && Distance < ThreatRange
        && AngleBetween(Foe->GetNose(), -ToFoe) < 20.0 && AngleBetween(Self.GetNose(), ToFoe) > 70.0;

    if (State == EState::Evade)
    {
        // Turns the tables as soon as the danger has passed, but stays hidden for a while once in cloud.
        const bool bSafe = !bMissileNear && !bChased && StateTime > 2.f && !bToCloud && !Self.IsHidden();
        const bool bOver = bSafe || (StateTime > EvadeTime && !bMissileNear);
        if (bOver)
        {
            NextEvade = FMath::FRandRange(5.f, 9.f);
            Enter(Self.SeesTarget() ? EState::Chase : EState::Search);
        }
        return;
    }
    if ((bMissileNear || bChased) && (NextEvade <= 0.f || bMissileNear))
    {
        StartEvading(Self, Battlefield);
        return;
    }
    if (State == EState::Pass)
    {
        if (StateTime > 3.5f || Distance > 150000.0)
        {
            Enter(EState::Chase);
        }
        return;
    }
    if (Self.SeesTarget() && Distance < FMath::Max(TooClose, Foe->KeepAway))
    {
        // About to collide or overshoot: fly past and come round again.
        BreakDirection = Self.GetNose().RotateAngleAxis(FMath::RandBool() ? 25.0 : -25.0, FVector::UpVector) + FVector(0.0, 0.0, FMath::FRandRange(-0.2f, 0.3f));
        if (Foe->KeepAway > 0.0)
        {
            // Too large to fly past on the same level.
            BreakDirection.Z = ToFoe.Z > 0.0 ? -0.9 : 0.9;
        }
        Enter(EState::Pass);
        return;
    }
    // Keeps heading for the last known position for a few seconds after losing sight.
    const EState Wanted = SinceSeen < 5.f ? EState::Chase : EState::Search;
    if (State != Wanted)
    {
        Enter(Wanted);
    }
}

void FSkyPilot::StartEvading(const USkyCombatantComponent& Self, const ASkyBattlefield& Battlefield)
{
    Enter(EState::Evade);
    EvadeTime = FMath::FRandRange(4.f, 7.f);
    JinkTime = 0.f;
    bToCloud = !bLeavingCloud && FMath::FRand() < Skill.CloudLove && FindCloud(Self, Battlefield, Goal);
    const USkyCombatantComponent* Foe = Self.GetTarget();
    bBraking = !bToCloud && Foe && FVector::DistSquared(Foe->GetLocation(), Self.GetLocation()) < FMath::Square(80000.0) && FMath::FRand() < Skill.BrakeLove;
    if (bToCloud)
    {
        EvadeTime += 5.f;
    }
}

bool FSkyPilot::FindCloud(const USkyCombatantComponent& Self, const ASkyBattlefield& Battlefield, FVector& OutPoint) const
{
    const FVector Location = Self.GetLocation();
    const FVector Nose = Self.GetNose();
    double Best = TNumericLimits<double>::Max();
    for (int32 Try = 0; Try < 60; ++Try)
    {
        FVector Direction = FMath::VRandCone(Nose, FMath::DegreesToRadians(110.f));
        Direction.Z *= 0.5;
        const double Distance = FMath::FRandRange(50000.f, 260000.f);
        const FVector Point = Location + Direction.GetSafeNormal() * Distance;
        if (Point.Z < LowestAltitude || Point.Z > HighestAltitude || Battlefield.GetCloudDensity(Point) < 0.95f)
        {
            continue;
        }
        // Turning costs time as well.
        const double Cost = Distance + AngleBetween(Nose, Direction) * 900.0;
        if (Cost < Best)
        {
            Best = Cost;
            OutPoint = Point;
        }
    }
    return Best < TNumericLimits<double>::Max();
}

FVector FSkyPilot::FindWayOut(const USkyCombatantComponent& Self, const ASkyBattlefield& Battlefield) const
{
    const FVector Location = Self.GetLocation();
    const FVector Nose = Self.GetNose();
    FVector Best = Nose + FVector(0.0, 0.0, 0.8);
    double BestCost = TNumericLimits<double>::Max();
    for (int32 Try = 0; Try < 40; ++Try)
    {
        FVector Direction = Try == 0 ? Nose : FMath::VRandCone(Nose, FMath::DegreesToRadians(100.f));
        Direction.Z = FMath::Clamp(Direction.Z, -0.5, 0.6);
        Direction.Normalize();
        double Distance = 15000.0;
        while (Distance < 300000.0 && Battlefield.GetCloudDensity(Location + Direction * Distance) > 0.05f)
        {
            Distance += 15000.0;
        }
        const double Cost = Distance + AngleBetween(Nose, Direction) * 700.0;
        if (Cost < BestCost)
        {
            BestCost = Cost;
            Best = Direction;
        }
    }
    return Best;
}

void FSkyPilot::Steer(USkyFlightMovementComponent& Movement, const FVector& Location, const FRotator& Rotation, FVector Direction) const
{
    FRotator Wanted = Direction.Rotation();
    Wanted.Pitch = FMath::Clamp(Wanted.Pitch, -50.0, 50.0);
    // Looks a few seconds ahead, so that it pulls out of dives in time.
    const double Ahead = Location.Z + FMath::Min(0.0, Movement.Velocity.Z) * 3.0;
    if (Ahead < LowestAltitude)
    {
        Wanted.Pitch = FMath::Max(Wanted.Pitch, FMath::GetMappedRangeValueClamped(FVector2D(LowestAltitude, LowestAltitude * 0.4), FVector2D(5.0, 45.0), Ahead));
    }
    else if (Location.Z > HighestAltitude)
    {
        Wanted.Pitch = FMath::Min(Wanted.Pitch, -10.0);
    }
    const double YawError = FMath::FindDeltaAngleDegrees(Rotation.Yaw, Wanted.Yaw);
    const double PitchError = Wanted.Pitch - Rotation.Pitch;
    // Assisted turns bank by themselves; full input until close to the wanted heading.
    Movement.SetTurnInput(FMath::Clamp(YawError / 12.0, -1.0, 1.0));
    Movement.SetPitchInput(FMath::Clamp(PitchError / 12.0, -1.0, 1.0));
    Movement.SetRollInput(0.f);
    Movement.SetYawInput(0.f);
}

void FSkyPilot::Shoot(float DeltaTime, USkyCombatantComponent& Self)
{
    Self.bTrigger = false;
    const USkyCombatantComponent* Foe = Self.GetTarget();
    if (!Foe || Foe->IsDown() || TotalTime < Skill.PeaceTime || !Self.SeesTarget() || State == EState::Evade)
    {
        BurstLeft = 0.f;
        return;
    }
    const double Distance = FVector::Dist(Self.GetLocation(), Foe->GetLocation());
    const double Error = AngleBetween(Self.GetNose(), Self.GetLeadPoint() - Self.GetLocation());

    PauseLeft -= DeltaTime;
    if (BurstLeft <= 0.f && PauseLeft <= 0.f && Distance < Skill.GunRange && Error < Skill.FireAngle)
    {
        BurstLeft = Skill.BurstTime;
        PauseLeft = Skill.BurstTime + Skill.PauseTime;
    }
    BurstLeft -= DeltaTime;
    Self.bTrigger = BurstLeft > 0.f;

    if (MissileWait <= 0.f && Self.GetLock() >= 1.f && Distance > 60000.0 && Self.FireMissile())
    {
        MissileWait = Skill.MissileInterval * FMath::FRandRange(0.8f, 1.3f);
    }
}

// SkyCombat flight tuning values. All numbers are placeholders meant to be tweaked while playing.

#pragma once

#include "CoreMinimal.h"
#include "SkyFlightTuning.generated.h"

/**
 * Flight tuning values grouped in one place so they can be tweaked live
 * on the Pawn in the editor (including during PIE).
 */
USTRUCT(BlueprintType)
struct FSkyFlightTuning
{
    GENERATED_BODY()

    /** Engine thrust: acceleration (cm/s^2) applied at full throttle. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0", UIMin = "0", UIMax = "20000"))
    float EnginePower = 14400.f;

    /** How fast the throttle follows input, per second (higher = snappier). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0.1", UIMin = "0.1", UIMax = "10"))
    float ThrottleResponse = 2.f;

    /** Speed floor (cm/s). 0 = can come to a stop in the air. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0", UIMin = "0", UIMax = "10000"))
    float MinSpeed = 0.f;

    /** Speed (cm/s) when starting, and when starting over. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0", UIMin = "0", UIMax = "36000"))
    float StartSpeed = 6000.f;

    /** Top speed (cm/s). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0", UIMin = "0", UIMax = "60000"))
    float MaxSpeed = 36000.f;

    /** Drag strength: DragForce = Drag * Speed^2. Level top speed is about sqrt(EnginePower / Drag). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0", UIMin = "0", UIMax = "0.0002"))
    float Drag = 0.0000111f;

    /** Share of the drag left with the engine at idle, so that letting go of the throttle only slows down gently. 1 = all of it. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0", ClampMax = "1", UIMin = "0", UIMax = "1"))
    float CoastDrag = 0.3f;

    /** Air brake: deceleration (cm/s^2) when fully applied. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0", UIMin = "0", UIMax = "20000"))
    float BrakePower = 8000.f;

    /** Below this forward speed (cm/s) the wings carry less and less: the aircraft falls and its nose drops. Near zero it falls freely. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0", UIMin = "0", UIMax = "10000"))
    float StallSpeed = 4000.f;

    /** How fast (deg/s) the nose drops in free fall. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0", UIMin = "0", UIMax = "90"))
    float StallNoseDrop = 20.f;

    /** How much gravity affects forward speed (0 = ignored/easy, 1 = realistic-ish). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0", ClampMax = "2", UIMin = "0", UIMax = "2"))
    float GravityInfluence = 0.5f;

    /** Max pitch rate (deg/s). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0", UIMin = "0", UIMax = "360"))
    float MaxPitchRate = 40.f;

    /** Share of the pitch rate available the moment the control is pushed, so that short taps are small corrections. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0.05", ClampMax = "1", UIMin = "0.05", UIMax = "1"))
    float PitchStart = 0.6f;

    /** Seconds of holding the control until the full pitch rate is available. 0 = at once. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0", UIMin = "0", UIMax = "2"))
    float PitchBuildTime = 0.5f;

    /** How much quicker pitching stops after letting go than it starts. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "1", UIMin = "1", UIMax = "5"))
    float PitchStopBoost = 1.5f;

    /** Max roll rate (deg/s). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0", UIMin = "0", UIMax = "720"))
    float MaxRollRate = 140.f;

    /** Max yaw rate (deg/s). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0", UIMin = "0", UIMax = "360"))
    float MaxYawRate = 40.f;

    /** Assisted turn (A/D): how fast the heading changes (deg/s). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0", UIMin = "0", UIMax = "180"))
    float AssistedTurnRate = 45.f;

    /** Assisted turn (A/D): how far the aircraft banks (deg) while turning. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0", ClampMax = "80", UIMin = "0", UIMax = "80"))
    float AssistedBankAngle = 50.f;

    /** How sluggish controls feel: how fast angular velocity chases its target, per second. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0.1", UIMin = "0.1", UIMax = "20"))
    float ControlResponsiveness = 4.f;

    /** Below this speed (cm/s), control authority starts dropping off. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0", UIMin = "0", UIMax = "15000"))
    float ControlAuthoritySpeedThreshold = 9600.f;

    /** Minimum control authority retained even at zero speed (0-1). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0", ClampMax = "1", UIMin = "0", UIMax = "1"))
    float MinControlAuthority = 0.35f;

    // --- Icing inside clouds ---

    /** Seconds in thick cloud until fully iced. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Icing", meta = (ClampMin = "1", UIMin = "1", UIMax = "60"))
    float IceBuildTime = 15.f;

    /** Seconds in clear air until all ice is gone. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Icing", meta = (ClampMin = "1", UIMin = "1", UIMax = "60"))
    float IceMeltTime = 10.f;

    /** How much full icing dulls the controls (0 = not at all, 1 = strongly). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Icing", meta = (ClampMin = "0", ClampMax = "1", UIMin = "0", UIMax = "1"))
    float IceControlLoss = 0.8f;

    /** Extra drag at full icing, as a fraction of normal drag. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Icing", meta = (ClampMin = "0", UIMin = "0", UIMax = "3"))
    float IceDrag = 0.8f;

    // --- Water on the monitors, from cloud ---

    /** How many drops run over the monitors deep inside cloud. 0 = none, 1 = normal. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water", meta = (ClampMin = "0", ClampMax = "1.3", UIMin = "0", UIMax = "1.3"))
    float WaterStrength = 1.f;

    /** How deep (m from the cloud's surface) the first drops appear. Brushing a cloud reaches about 15 m, crossing a small one 80 m. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water", meta = (ClampMin = "0", UIMin = "0", UIMax = "600"))
    float WaterStartDepth = 100.f;

    /** How deep (m) there is the most water. Crossing 1-2 km of cloud reaches about 270 m, more than that 400 m and up. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water", meta = (ClampMin = "1", UIMin = "1", UIMax = "600"))
    float WaterFullDepth = 300.f;

    /** Seconds deep inside cloud until fully wet. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water", meta = (ClampMin = "0.1", UIMin = "0.1", UIMax = "10"))
    float WetTime = 1.5f;

    /** Seconds until dry after leaving the depths of a cloud. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water", meta = (ClampMin = "0.1", UIMin = "0.1", UIMax = "20"))
    float DryTime = 4.f;

    // --- Head motion (cockpit look-ahead / G-sway) ---

    /** 0 = no head motion at all (motion-sickness safety). 1 = full effect below. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HeadMotion", meta = (ClampMin = "0", ClampMax = "1", UIMin = "0", UIMax = "1"))
    float HeadMotionStrength = 1.f;

    /** How far (deg) the view leads into a turn, at full yaw or roll rate. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HeadMotion", meta = (ClampMin = "0", UIMin = "0", UIMax = "30"))
    float TurnLeadAngle = 8.f;

    /** How far (cm) the head sinks/rises at full pitch rate (approximate G feel). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HeadMotion", meta = (ClampMin = "0", UIMin = "0", UIMax = "30"))
    float GSinkOffset = 6.f;

    /** How far (cm) the head is pushed back when accelerating at full EnginePower. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HeadMotion", meta = (ClampMin = "0", UIMin = "0", UIMax = "30"))
    float AccelPushback = 4.f;

    /** How quickly head motion offsets settle toward their target, per second. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HeadMotion", meta = (ClampMin = "0.1", UIMin = "0.1", UIMax = "20"))
    float HeadMotionResponsiveness = 5.f;

    // --- Sense of speed. Each effect can be turned off on its own by setting it to 0. ---

    /** How much (deg) the field of view widens from MinSpeed to MaxSpeed. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpeedFeel", meta = (ClampMin = "0", ClampMax = "30", UIMin = "0", UIMax = "30"))
    float SpeedFovIncrease = 8.f;

    /** How strongly the rim of the view blurs and streaks past at speed. 0 = none, 1 = normal. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpeedFeel", meta = (ClampMin = "0", ClampMax = "2", UIMin = "0", UIMax = "2"))
    float EdgeFlowStrength = 1.f;

    /** View vibration from high speed and hard turns. 0 = none, 1 = normal. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpeedFeel", meta = (ClampMin = "0", ClampMax = "3", UIMin = "0", UIMax = "3"))
    float ShakeStrength = 1.f;

    /** Extra vibration while inside a cloud, before ShakeStrength. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpeedFeel", meta = (ClampMin = "0", ClampMax = "1", UIMin = "0", UIMax = "1"))
    float CloudShake = 0.5f;

    /** How much the edges of the view darken in hard turns. 0 = none, 1 = full. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpeedFeel", meta = (ClampMin = "0", ClampMax = "1", UIMin = "0", UIMax = "1"))
    float TurnVignetteStrength = 1.f;

    /** Turn load (0-1, see GetTurnLoad) at which the edges start to darken. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpeedFeel", meta = (ClampMin = "0", ClampMax = "0.95", UIMin = "0", UIMax = "0.95"))
    float TurnVignetteThreshold = 0.45f;

    /** Turn rate (deg/s) at MaxSpeed that counts as the hardest possible turn, see GetTurnLoad. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpeedFeel", meta = (ClampMin = "1", UIMin = "1", UIMax = "120"))
    float FullLoadTurnRate = 60.f;
};

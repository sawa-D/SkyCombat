#include "SkyFlightPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "../Sky/SkyCloudscape.h"
#include "SkyFlightMovementComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    /** Field of view (deg) at minimum speed. The cockpit placement is designed for this. */
    constexpr float BaseFieldOfView = 100.f;
    /** Vignette intensity in the hardest turn; the engine's default look is 0.4. */
    constexpr float FullVignetteIntensity = 1.f;
    /** How quickly the edges darken and clear again, per second. */
    constexpr float VignetteResponse = 2.5f;

    /** Vibration at ShakeStrength 1 in the worst case: noise steps per second, cm and deg. */
    constexpr float ShakeFrequency = 14.f;
    constexpr float ShakeDistance = 0.3f;
    constexpr float ShakeAngle = 0.12f;
}

ASkyFlightPawn::ASkyFlightPawn()
    // Loaded when play starts: loading it here would lock the asset, and rebuilding it would crash the editor.
    : MonitorBase(FSoftObjectPath(TEXT("/Game/Cockpit/M_Monitors.M_Monitors")))
{
    PrimaryActorTick.bCanEverTick = true;

    Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
    Collision->InitSphereRadius(300.f);
    Collision->SetCollisionProfileName(TEXT("Pawn"));
    SetRootComponent(Collision);

    // The aircraft's attitude drives the view, not the controller's rotation.
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    Camera->SetupAttachment(Collision);
    Camera->bUsePawnControlRotation = false;
    Camera->SetFieldOfView(BaseFieldOfView);
    // The cockpit keeps this field of view, so it stays small when speed widens the outside view.
    Camera->bEnableFirstPersonFieldOfView = true;
    Camera->FirstPersonFieldOfView = BaseFieldOfView;
    // Blended over the level's own vignette by weight, in UpdateSpeedFeel.
    Camera->PostProcessSettings.bOverride_VignetteIntensity = true;
    Camera->PostProcessSettings.VignetteIntensity = FullVignetteIntensity;
    Camera->PostProcessBlendWeight = 0.f;

    FlightMovement = CreateDefaultSubobject<USkyFlightMovementComponent>(TEXT("FlightMovement"));
    FlightMovement->SetUpdatedComponent(Collision);
    // Read input first, then move, so controls have no extra frame of delay.
    // Movement components tick before their owner by default, which would conflict.
    FlightMovement->bTickBeforeOwner = false;
    FlightMovement->PrimaryComponentTick.AddPrerequisite(this, PrimaryActorTick);

    CreateCockpit();

    Monitors = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Monitors"));
    Monitors->SetupAttachment(Collision);
}

void ASkyFlightPawn::CreateCockpit()
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));

    Cockpit = CreateDefaultSubobject<USceneComponent>(TEXT("Cockpit"));
    Cockpit->SetupAttachment(Collision);

    // Positions are relative to the resting eye point and match docs/skycombat-concept.png at 100 deg FOV, 16:9.
    CreateCockpitPart(TEXT("Console"), Cockpit, Cube.Object, FVector(50.f, 0.f, -41.f), FVector(20.f, 24.f, 4.f));
    CreateStick(TEXT("LeftStick"), -1.f, Cube.Object, Cylinder.Object, Sphere.Object);
    CreateStick(TEXT("RightStick"), 1.f, Cube.Object, Cylinder.Object, Sphere.Object);
}

void ASkyFlightPawn::CreateStick(const FString& Name, float Side, UStaticMesh* Cube, UStaticMesh* Cylinder, UStaticMesh* Sphere)
{
    CreateCockpitPart(Name + TEXT("Base"), Cockpit, Cube, FVector(58.f, Side * 57.7f, -42.f), FVector(12.f, 9.f, 4.f));

    // Pivot at the foot of the stick; the top leans inward.
    USceneComponent* Pivot = CreateDefaultSubobject<USceneComponent>(FName(*Name));
    Pivot->SetupAttachment(Cockpit);
    Pivot->SetRelativeLocationAndRotation(FVector(60.f, Side * 57.7f, -42.f), FRotator(0.f, 0.f, -Side * 13.f));

    CreateCockpitPart(Name + TEXT("Shaft"), Pivot, Cylinder, FVector(0.f, 0.f, 4.f), FVector(2.8f, 2.8f, 8.f));
    CreateCockpitPart(Name + TEXT("Grip"), Pivot, Cylinder, FVector(0.f, 0.f, 8.f), FVector(4.6f, 4.6f, 4.f));
    CreateCockpitPart(Name + TEXT("GripBottom"), Pivot, Sphere, FVector(0.f, 0.f, 6.f), FVector(4.6f));
    CreateCockpitPart(Name + TEXT("GripTop"), Pivot, Sphere, FVector(0.f, 0.f, 10.f), FVector(4.6f));
}

void ASkyFlightPawn::CreateCockpitPart(const FString& Name, USceneComponent* Parent, UStaticMesh* Mesh, const FVector& Location, const FVector& SizeCm)
{
    // The shapes' own material is a fixed checkerboard; this one has a Color parameter, set in BeginPlay.
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

    UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(FName(*Name));
    Part->SetupAttachment(Parent);
    Part->SetStaticMesh(Mesh);
    Part->SetMaterial(0, Material.Object);
    Part->SetRelativeLocation(Location);
    Part->SetRelativeScale3D(SizeCm / 100.f); // Basic shapes are 100 cm across.
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetCastShadow(false);
    Part->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
}

void ASkyFlightPawn::BeginPlay()
{
    Super::BeginPlay();

    for (TActorIterator<ASkyCloudscape> It(GetWorld()); It; ++It)
    {
        Cloudscape = *It;
        break;
    }

    if (UMaterialInterface* Base = MonitorBase.LoadSynchronous())
    {
        MonitorMaterial = UMaterialInstanceDynamic::Create(Base, this);
        Monitors->Settings.AddBlendable(MonitorMaterial, 1.f);
    }

    TArray<USceneComponent*> Parts;
    Cockpit->GetChildrenComponents(true, Parts);
    for (USceneComponent* Part : Parts)
    {
        if (UStaticMeshComponent* PartMesh = Cast<UStaticMeshComponent>(Part))
        {
            if (UMaterialInstanceDynamic* Material = PartMesh->CreateDynamicMaterialInstance(0))
            {
                Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.02f, 0.022f, 0.028f));
            }
        }
    }
}

UPawnMovementComponent* ASkyFlightPawn::GetMovementComponent() const
{
    return FlightMovement;
}

void ASkyFlightPawn::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    FlightMovement->SetPitchInput(GetInputValue(PitchAction));
    FlightMovement->SetRollInput(GetInputValue(RollAction));
    FlightMovement->SetYawInput(GetInputValue(YawAction));
    FlightMovement->SetTurnInput(GetInputValue(TurnAction));
    FlightMovement->SetThrottleInput(GetInputValue(ThrottleAction));

    UpdateIcing(DeltaTime);
    UpdateLook(DeltaTime);
    UpdateHeadMotion(DeltaTime);
    UpdateSpeedFeel(DeltaTime);
    ApplyCamera();
    UpdateMonitors();
}

void ASkyFlightPawn::UpdateIcing(float DeltaTime)
{
    const FSkyFlightTuning& Tuning = FlightMovement->Tuning;
    CloudDensity = Cloudscape ? Cloudscape->GetCloudDensity(GetActorLocation()) : 0.f;
    // Thin cloud neither builds nor melts much, so brushing past an edge is safe.
    const float Rate = CloudDensity > 0.f ? CloudDensity / Tuning.IceBuildTime : -1.f / Tuning.IceMeltTime;
    Ice = FMath::Clamp(Ice + Rate * DeltaTime, 0.f, 1.f);
    FlightMovement->Icing = Ice;
}

void ASkyFlightPawn::UpdateMonitors()
{
    if (!MonitorMaterial)
    {
        return;
    }
    const FQuat View = Camera->GetRelativeRotation().Quaternion();
    MonitorMaterial->SetVectorParameterValue(TEXT("Forward"), FLinearColor(FVector(View.GetForwardVector())));
    MonitorMaterial->SetVectorParameterValue(TEXT("Right"), FLinearColor(FVector(View.GetRightVector())));
    MonitorMaterial->SetVectorParameterValue(TEXT("Up"), FLinearColor(FVector(View.GetUpVector())));
    MonitorMaterial->SetScalarParameterValue(TEXT("TanHalfFov"), FMath::Tan(FMath::DegreesToRadians(Camera->FieldOfView * 0.5f)));
    MonitorMaterial->SetScalarParameterValue(TEXT("Ice"), Ice);
}

void ASkyFlightPawn::UpdateLook(float DeltaTime)
{
    // Stick values are a rate; mouse values are already a per-frame distance.
    const float YawDelta = GetInputValue(StickLookYawAction) * StickLookRate * DeltaTime + GetInputValue(MouseLookYawAction) * MouseLookSensitivity;
    const float PitchDelta = GetInputValue(StickLookPitchAction) * StickLookRate * DeltaTime + GetInputValue(MouseLookPitchAction) * MouseLookSensitivity;

    if (GetInputValue(RecenterAction) > 0.f)
    {
        bRecentering = true;
    }
    else if (YawDelta != 0.f || PitchDelta != 0.f)
    {
        bRecentering = false;
    }

    if (bRecentering)
    {
        LookRotation.Yaw = FMath::FInterpTo(LookRotation.Yaw, 0.f, DeltaTime, RecenterSpeed);
        LookRotation.Pitch = FMath::FInterpTo(LookRotation.Pitch, 0.f, DeltaTime, RecenterSpeed);
        bRecentering = !LookRotation.IsNearlyZero(0.01f);
    }
    else
    {
        LookRotation.Yaw = FMath::Clamp(LookRotation.Yaw + YawDelta, -MaxLookYaw, MaxLookYaw);
        LookRotation.Pitch = FMath::Clamp(LookRotation.Pitch + PitchDelta, -89.f, 89.f);
    }
}

void ASkyFlightPawn::UpdateHeadMotion(float DeltaTime)
{
    const FSkyFlightTuning& Tuning = FlightMovement->Tuning;
    const FRotator& Rate = FlightMovement->CurrentAngularVelocity;

    // Each signal as a fraction of its maximum, -1..1.
    auto Fraction = [](float Value, float Max)
    {
        return Max > 0.f ? FMath::Clamp(Value / Max, -1.f, 1.f) : 0.f;
    };
    const float Turn = FlightMovement->GetTurnFraction();
    const float Pull = Fraction(Rate.Pitch, Tuning.MaxPitchRate);
    const float Accel = Fraction(FlightMovement->ForwardAcceleration, Tuning.EnginePower);

    // Look into the turn, sink when pulling up, get pushed back when accelerating.
    const FVector TargetOffset(-Accel * Tuning.AccelPushback, 0.f, -Pull * Tuning.GSinkOffset);
    HeadOffset = FMath::VInterpTo(HeadOffset, TargetOffset, DeltaTime, Tuning.HeadMotionResponsiveness);
    HeadLeadYaw = FMath::FInterpTo(HeadLeadYaw, Turn * Tuning.TurnLeadAngle, DeltaTime, Tuning.HeadMotionResponsiveness);
}

void ASkyFlightPawn::UpdateSpeedFeel(float DeltaTime)
{
    const FSkyFlightTuning& Tuning = FlightMovement->Tuning;
    const float Speed = FlightMovement->GetSpeedFraction();
    const float Load = FlightMovement->GetTurnLoad();

    Camera->SetFieldOfView(BaseFieldOfView + Speed * Tuning.SpeedFovIncrease);

    // Squared so that it is calm at cruise and only builds up near the limits.
    const float Shake = FMath::Min(0.4f * Speed * Speed + 0.6f * Load * Load + Tuning.CloudShake * CloudDensity, 1.f) * Tuning.ShakeStrength;
    ShakeTime += DeltaTime * ShakeFrequency;
    auto Noise = [this](float Channel)
    {
        // Far apart on the noise line, so the axes move independently.
        return FMath::PerlinNoise1D(ShakeTime + Channel * 37.3f);
    };
    // The offset moves the cockpit in view; the rotation moves the outside world.
    ShakeOffset = FVector(0.f, Noise(0.f), Noise(1.f)) * ShakeDistance * Shake;
    ShakeRotation = FRotator(Noise(2.f), Noise(3.f), Noise(4.f)) * ShakeAngle * Shake;

    const float VignetteTarget = FMath::SmoothStep(Tuning.TurnVignetteThreshold, 1.f, Load);
    TurnVignette = FMath::FInterpTo(TurnVignette, VignetteTarget, DeltaTime, VignetteResponse);
    Camera->PostProcessBlendWeight = TurnVignette * Tuning.TurnVignetteStrength;
}

void ASkyFlightPawn::ApplyCamera()
{
    const float Strength = FlightMovement->Tuning.HeadMotionStrength;
    const FRotator Rotation(LookRotation.Pitch, LookRotation.Yaw + HeadLeadYaw * Strength, 0.f);
    // Vibration is applied in view space, so it feels the same wherever the player looks.
    Camera->SetRelativeLocationAndRotation(HeadOffset * Strength + ShakeOffset, Rotation.Quaternion() * ShakeRotation.Quaternion());
}

float ASkyFlightPawn::GetInputValue(const UInputAction* Action) const
{
    const UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent);
    return Input && Action ? Input->GetBoundActionValue(Action).Get<float>() : 0.f;
}

void ASkyFlightPawn::EnsureInputCreated()
{
    if (FlightMapping)
    {
        return;
    }

    FlightMapping = NewObject<UInputMappingContext>(this, TEXT("FlightMapping"));

    auto MakeAction = [this](const TCHAR* Name)
    {
        UInputAction* Action = NewObject<UInputAction>(this, Name);
        Action->ValueType = EInputActionValueType::Axis1D;
        return Action;
    };
    auto Map = [this](const UInputAction* Action, FKey Key, bool bNegate = false)
    {
        FEnhancedActionKeyMapping& Mapping = FlightMapping->MapKey(Action, Key);
        if (bNegate)
        {
            Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(FlightMapping));
        }
    };

    // The gamepad works like a real stick (pull back to climb); the keyboard points the nose where you press.
    PitchAction = MakeAction(TEXT("Pitch"));
    Map(PitchAction, EKeys::Gamepad_LeftY, true);
    Map(PitchAction, EKeys::W);
    Map(PitchAction, EKeys::S, true);

    RollAction = MakeAction(TEXT("Roll"));
    Map(RollAction, EKeys::Gamepad_LeftX);
    Map(RollAction, EKeys::E);
    Map(RollAction, EKeys::Q, true);

    YawAction = MakeAction(TEXT("Yaw"));
    Map(YawAction, EKeys::Gamepad_RightShoulder);
    Map(YawAction, EKeys::Gamepad_LeftShoulder, true);

    TurnAction = MakeAction(TEXT("Turn"));
    Map(TurnAction, EKeys::D);
    Map(TurnAction, EKeys::A, true);

    ThrottleAction = MakeAction(TEXT("Throttle"));
    Map(ThrottleAction, EKeys::Gamepad_RightTriggerAxis);
    Map(ThrottleAction, EKeys::LeftShift);

    StickLookYawAction = MakeAction(TEXT("StickLookYaw"));
    Map(StickLookYawAction, EKeys::Gamepad_RightX);
    StickLookPitchAction = MakeAction(TEXT("StickLookPitch"));
    Map(StickLookPitchAction, EKeys::Gamepad_RightY);

    MouseLookYawAction = MakeAction(TEXT("MouseLookYaw"));
    Map(MouseLookYawAction, EKeys::MouseX);
    MouseLookPitchAction = MakeAction(TEXT("MouseLookPitch"));
    Map(MouseLookPitchAction, EKeys::MouseY);

    RecenterAction = MakeAction(TEXT("Recenter"));
    Map(RecenterAction, EKeys::Gamepad_RightThumbstick);
    Map(RecenterAction, EKeys::MiddleMouseButton);
    Map(RecenterAction, EKeys::C);
}

void ASkyFlightPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
    Super::SetupPlayerInputComponent(PlayerInputComponent);
    EnsureInputCreated();

    UEnhancedInputComponent* Input = CastChecked<UEnhancedInputComponent>(PlayerInputComponent);
    for (const UInputAction* Action : { PitchAction.Get(), RollAction.Get(), YawAction.Get(), TurnAction.Get(), ThrottleAction.Get(),
        StickLookYawAction.Get(), StickLookPitchAction.Get(), MouseLookYawAction.Get(), MouseLookPitchAction.Get(), RecenterAction.Get() })
    {
        Input->BindActionValue(Action);
    }
}

void ASkyFlightPawn::NotifyControllerChanged()
{
    Super::NotifyControllerChanged();

    auto GetSubsystem = [](AController* InController) -> UEnhancedInputLocalPlayerSubsystem*
    {
        const APlayerController* PlayerController = Cast<APlayerController>(InController);
        return PlayerController ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()) : nullptr;
    };

    if (FlightMapping)
    {
        if (UEnhancedInputLocalPlayerSubsystem* Previous = GetSubsystem(PreviousController))
        {
            Previous->RemoveMappingContext(FlightMapping);
        }
    }
    if (UEnhancedInputLocalPlayerSubsystem* Current = GetSubsystem(Controller))
    {
        EnsureInputCreated();
        Current->AddMappingContext(FlightMapping, 0);
    }
}

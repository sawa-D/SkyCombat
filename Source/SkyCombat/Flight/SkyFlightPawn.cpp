#include "SkyFlightPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/SphereComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "SkyFlightMovementComponent.h"

ASkyFlightPawn::ASkyFlightPawn()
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
    Camera->SetFieldOfView(100.f);

    FlightMovement = CreateDefaultSubobject<USkyFlightMovementComponent>(TEXT("FlightMovement"));
    FlightMovement->SetUpdatedComponent(Collision);
    // Read input first, then move, so controls have no extra frame of delay.
    // Movement components tick before their owner by default, which would conflict.
    FlightMovement->bTickBeforeOwner = false;
    FlightMovement->PrimaryComponentTick.AddPrerequisite(this, PrimaryActorTick);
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
    FlightMovement->SetThrottleInput(GetInputValue(ThrottleAction));

    UpdateLook(DeltaTime);
    UpdateHeadMotion(DeltaTime);
    ApplyCamera();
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
    const float Turn = FMath::Clamp(Fraction(Rate.Yaw, Tuning.MaxYawRate) + Fraction(Rate.Roll, Tuning.MaxRollRate), -1.f, 1.f);
    const float Pull = Fraction(Rate.Pitch, Tuning.MaxPitchRate);
    const float Accel = Fraction(FlightMovement->ForwardAcceleration, Tuning.EnginePower);

    // Look into the turn, sink when pulling up, get pushed back when accelerating.
    const FVector TargetOffset(-Accel * Tuning.AccelPushback, 0.f, -Pull * Tuning.GSinkOffset);
    HeadOffset = FMath::VInterpTo(HeadOffset, TargetOffset, DeltaTime, Tuning.HeadMotionResponsiveness);
    HeadLeadYaw = FMath::FInterpTo(HeadLeadYaw, Turn * Tuning.TurnLeadAngle, DeltaTime, Tuning.HeadMotionResponsiveness);
}

void ASkyFlightPawn::ApplyCamera()
{
    const float Strength = FlightMovement->Tuning.HeadMotionStrength;
    const FRotator Rotation(LookRotation.Pitch, LookRotation.Yaw + HeadLeadYaw * Strength, 0.f);
    Camera->SetRelativeLocationAndRotation(HeadOffset * Strength, Rotation);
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

    // Pull back (stick down / S) raises the nose, like a real stick.
    PitchAction = MakeAction(TEXT("Pitch"));
    Map(PitchAction, EKeys::Gamepad_LeftY, true);
    Map(PitchAction, EKeys::S);
    Map(PitchAction, EKeys::W, true);

    RollAction = MakeAction(TEXT("Roll"));
    Map(RollAction, EKeys::Gamepad_LeftX);
    Map(RollAction, EKeys::D);
    Map(RollAction, EKeys::A, true);

    YawAction = MakeAction(TEXT("Yaw"));
    Map(YawAction, EKeys::Gamepad_RightShoulder);
    Map(YawAction, EKeys::Gamepad_LeftShoulder, true);
    Map(YawAction, EKeys::E);
    Map(YawAction, EKeys::Q, true);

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
    for (const UInputAction* Action : { PitchAction.Get(), RollAction.Get(), YawAction.Get(), ThrottleAction.Get(),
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

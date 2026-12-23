#include "PTRTSCameraPawn.h"
#include "Misc/App.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "Engine/GameViewportClient.h"
#include "PTTimeSubsystem.h"
#include "PTEcosystemSubsystem.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"

// test helper: run a console command after a delay (start-up -ExecCmds run before play begins)
static FAutoConsoleCommandWithWorldAndArgs GPTLaterCmd(TEXT("pt.later"), TEXT("pt.later <seconds> <console command...>: run a command after a delay"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (A.Num() < 2 || !W) return;
		const float Sec = FCString::Atof(*A[0]); FString Cmd; for (int32 i = 1; i < A.Num(); ++i) Cmd += (i > 1 ? TEXT(" ") : TEXT("")) + A[i];
		TWeakObjectPtr<UWorld> WW(W);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WW, Cmd](float) { if (UWorld* X = WW.Get()) if (GEngine) GEngine->Exec(X, *Cmd); return false; }), Sec);
	}));

static FAutoConsoleCommandWithWorldAndArgs GPTCamCmd(TEXT("pt.cam"), TEXT("pt.cam <zoom cm> [tilt deg, + looks down]: set the free camera (test helper)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr; APTRTSCameraPawn* P = PC ? Cast<APTRTSCameraPawn>(PC->GetPawn()) : nullptr; if (!P) return;
		if (A.Num() > 1) P->SetUserPitch(FCString::Atof(*A[1]));
		if (A.Num() > 0) P->SetZoom(FCString::Atof(*A[0]), true);
	}));

APTRTSCameraPawn::APTRTSCameraPawn()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
	SpringArm->SetupAttachment(Root);
	SpringArm->bDoCollisionTest = false;
	SpringArm->bEnableCameraLag = true;
	SpringArm->CameraLagSpeed = 10.f;
	SpringArm->bEnableCameraRotationLag = true;
	SpringArm->CameraRotationLagSpeed = 12.f;
	SpringArm->bUsePawnControlRotation = false;
	SpringArm->bInheritPitch = false;
	SpringArm->bInheritRoll = false;
	SpringArm->TargetArmLength = TargetZoom;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(SpringArm, USpringArmComponent::SocketName);
	Camera->FieldOfView = 55.f;

	AutoPossessPlayer = EAutoReceiveInput::Disabled;
}

void APTRTSCameraPawn::BeginPlay()
{
	Super::BeginPlay();
	UseFreeCamera();
	TargetZoom = FMath::Clamp(2400.f, MinZoom, MaxZoom);
	SpringArm->TargetArmLength = TargetZoom;
	ApplyTilt();
}

// Ancient-Cities style free camera: wheel zooms from a high strategic view right down to standing among the people
// (camera ~1.6 m up, looking level); middle-mouse drag orbits (left/right) and tilts (up/down); WASD / arrows / screen
// edges pan (Shift = fast); Q/E rotate; PageUp/PageDown tilt; Home resets the tilt.
// keep the camera over the actual land (the old +-2 km box was centred on the world origin, not on the map, and walled off
// tribes on the far side). Before the ecosystem knows the land, fall back to the old box.
void APTRTSCameraPawn::ClampToLand(FVector& L) const
{
	FBox2D B(FVector2D(-WorldBoundsHalfExtent), FVector2D(WorldBoundsHalfExtent));
	if (const UPTEcosystemSubsystem* E = GetWorld() ? GetWorld()->GetSubsystem<UPTEcosystemSubsystem>() : nullptr)
		if (E->GetBounds().bIsValid && E->GetBounds().GetArea() > 1.f) B = E->GetBounds().ExpandBy(4000.f); // a little past the edge so edge camps can be framed
	L.X = FMath::Clamp(L.X, B.Min.X, B.Max.X); L.Y = FMath::Clamp(L.Y, B.Min.Y, B.Max.Y);
}

void APTRTSCameraPawn::UseFreeCamera()
{
	// tilt stays a city-builder angle (~-35 deg at 26 m) and only flattens to level in the last few metres of zoom
	MinZoom = 45.f; MaxZoom = 18000.f; PitchAtMinZoom = -2.f; PitchAtMaxZoom = -68.f; TiltCurveExponent = 2.8f;
	ZoomStepFraction = 0.11f; ZoomInterpSpeed = 7.f; PanSpeedNear = 320.f; PanSpeedFar = 15000.f; KeyRotateSpeed = 80.f;
	SpringArm->CameraLagSpeed = 10.f; SpringArm->CameraRotationLagSpeed = 10.f;
	UserPitch = 0.f;
}

void APTRTSCameraPawn::BuildInput()
{
	if (MappingContext) return;

	auto MakeAction = [this](const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* Action = NewObject<UInputAction>(this, Name);
		Action->ValueType = Type;
		return Action;
	};

	MoveAction = MakeAction(TEXT("IA_CameraMove"), EInputActionValueType::Axis2D);
	ZoomAction = MakeAction(TEXT("IA_CameraZoom"), EInputActionValueType::Axis1D);
	RotateAction = MakeAction(TEXT("IA_CameraRotate"), EInputActionValueType::Axis1D);
	MouseXAction = MakeAction(TEXT("IA_CameraMouseX"), EInputActionValueType::Axis1D);
	MouseYAction = MakeAction(TEXT("IA_CameraMouseY"), EInputActionValueType::Axis1D);
	TiltAction = MakeAction(TEXT("IA_CameraTilt"), EInputActionValueType::Axis1D);
	RotateHoldAction = MakeAction(TEXT("IA_CameraRotateHold"), EInputActionValueType::Boolean);
	PauseAction = MakeAction(TEXT("IA_Pause"), EInputActionValueType::Boolean);
	Speed1Action = MakeAction(TEXT("IA_Speed1"), EInputActionValueType::Boolean);
	Speed2Action = MakeAction(TEXT("IA_Speed2"), EInputActionValueType::Boolean);
	Speed3Action = MakeAction(TEXT("IA_Speed3"), EInputActionValueType::Boolean);

	MappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_RTSCamera"));

	// Move: X = right, Y = forward.
	auto MapMove = [this](FKey Key, bool bForwardAxis, bool bNegate)
	{
		FEnhancedActionKeyMapping& Mapping = MappingContext->MapKey(MoveAction, Key);
		if (bForwardAxis)
		{
			UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(MappingContext);
			Swizzle->Order = EInputAxisSwizzle::YXZ;
			Mapping.Modifiers.Add(Swizzle);
		}
		if (bNegate)
		{
			Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(MappingContext));
		}
	};
	MapMove(EKeys::W, true, false);
	MapMove(EKeys::Up, true, false);
	MapMove(EKeys::S, true, true);
	MapMove(EKeys::Down, true, true);
	MapMove(EKeys::D, false, false);
	MapMove(EKeys::Right, false, false);
	MapMove(EKeys::A, false, true);
	MapMove(EKeys::Left, false, true);

	MappingContext->MapKey(ZoomAction, EKeys::MouseWheelAxis);

	MappingContext->MapKey(RotateAction, EKeys::E);
	FEnhancedActionKeyMapping& RotQ = MappingContext->MapKey(RotateAction, EKeys::Q);
	RotQ.Modifiers.Add(NewObject<UInputModifierNegate>(MappingContext));

	MappingContext->MapKey(MouseXAction, EKeys::MouseX);
	MappingContext->MapKey(MouseYAction, EKeys::MouseY);
	MappingContext->MapKey(TiltAction, EKeys::PageUp);
	FEnhancedActionKeyMapping& TiltDn = MappingContext->MapKey(TiltAction, EKeys::PageDown);
	TiltDn.Modifiers.Add(NewObject<UInputModifierNegate>(MappingContext));
	MappingContext->MapKey(RotateHoldAction, EKeys::MiddleMouseButton);

	MappingContext->MapKey(PauseAction, EKeys::SpaceBar);
	MappingContext->MapKey(Speed1Action, EKeys::One);
	MappingContext->MapKey(Speed2Action, EKeys::Two);
	MappingContext->MapKey(Speed3Action, EKeys::Three);
}

void APTRTSCameraPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	BuildInput();

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ULocalPlayer* LP = PC->GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Sub = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			{
				Sub->AddMappingContext(MappingContext, 0);
			}
		}
	}

	if (UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		EIC->BindAction(MoveAction, ETriggerEvent::Triggered, this, &APTRTSCameraPawn::OnMove);
		EIC->BindAction(ZoomAction, ETriggerEvent::Triggered, this, &APTRTSCameraPawn::OnZoom);
		EIC->BindAction(RotateAction, ETriggerEvent::Triggered, this, &APTRTSCameraPawn::OnRotate);
		EIC->BindAction(MouseXAction, ETriggerEvent::Triggered, this, &APTRTSCameraPawn::OnMouseX);
		EIC->BindAction(MouseYAction, ETriggerEvent::Triggered, this, &APTRTSCameraPawn::OnMouseY);
		EIC->BindAction(TiltAction, ETriggerEvent::Triggered, this, &APTRTSCameraPawn::OnTilt);
		EIC->BindAction(RotateHoldAction, ETriggerEvent::Started, this, &APTRTSCameraPawn::OnRotateHoldStarted);
		EIC->BindAction(RotateHoldAction, ETriggerEvent::Completed, this, &APTRTSCameraPawn::OnRotateHoldCompleted);
		EIC->BindAction(PauseAction, ETriggerEvent::Started, this, &APTRTSCameraPawn::OnPause);
		EIC->BindAction(Speed1Action, ETriggerEvent::Started, this, &APTRTSCameraPawn::OnSpeed1);
		EIC->BindAction(Speed2Action, ETriggerEvent::Started, this, &APTRTSCameraPawn::OnSpeed2);
		EIC->BindAction(Speed3Action, ETriggerEvent::Started, this, &APTRTSCameraPawn::OnSpeed3);
	}
}

void APTRTSCameraPawn::OnMove(const FInputActionValue& Value)
{
	PendingMove += Value.Get<FVector2D>();
}

void APTRTSCameraPawn::OnZoom(const FInputActionValue& Value)
{
	const float Wheel = Value.Get<float>();
	if (FMath::IsNearlyZero(Wheel)) return;
	extern bool GPTIntroOpen, GPTCreditsOpen;
	if (GPTIntroOpen || GPTCreditsOpen) return;
	// Multiplicative steps feel even at every distance.
	const float Factor = Wheel > 0.f ? (1.f - ZoomStepFraction) : (1.f + ZoomStepFraction);
	const float Old = TargetZoom;
	const UPTEcosystemSubsystem* EP = GetWorld() ? GetWorld()->GetSubsystem<UPTEcosystemSubsystem>() : nullptr;
	const float EffMin = (EP && EP->bPhotoMode) ? FMath::Min(MinZoom, 220.f) : MinZoom;
	TargetZoom = FMath::Clamp(TargetZoom * Factor, EffMin, MaxZoom);
	// zoom toward the point under the cursor (Ancient Cities feel): slide the pivot part of the way to it
	if (Wheel > 0.f && TargetZoom < Old)
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			float MX, MY; FHitResult Hit;
			if (PC->GetMousePosition(MX, MY) && PC->GetHitResultAtScreenPosition(FVector2D(MX, MY), ECC_Visibility, false, Hit))
			{
				const FVector L = GetActorLocation(); FVector To = Hit.ImpactPoint - L; To.Z = 0.f;
				FVector NL = L + To.GetClampedToMaxSize(Old * 1.5f) * (1.f - TargetZoom / Old); ClampToLand(NL); SetActorLocation(NL);
			}
		}
}

void APTRTSCameraPawn::OnRotate(const FInputActionValue& Value)
{
	PendingRotate += Value.Get<float>();
}

void APTRTSCameraPawn::OnMouseX(const FInputActionValue& Value)
{
	if (bRotateHeld)
	{
		AddActorWorldRotation(FRotator(0.f, Value.Get<float>() * MouseRotateSpeed * 10.f, 0.f));
	}
	else if (bRightHeld) { RightDragPx += FMath::Abs(Value.Get<float>()); DragPan.X += Value.Get<float>(); }
}

void APTRTSCameraPawn::OnMouseY(const FInputActionValue& Value)
{
	if (bRotateHeld) UserPitch = FMath::Clamp(UserPitch + Value.Get<float>() * MouseRotateSpeed * 6.f, -60.f, 60.f); // drag up = look down more
	else if (bRightHeld) { RightDragPx += FMath::Abs(Value.Get<float>()); DragPan.Y += Value.Get<float>(); }
}

void APTRTSCameraPawn::OnTilt(const FInputActionValue& Value)
{
	PendingTilt += Value.Get<float>();
}

void APTRTSCameraPawn::OnRotateHoldStarted(const FInputActionValue& Value) { bRotateHeld = true; }
void APTRTSCameraPawn::OnRotateHoldCompleted(const FInputActionValue& Value) { bRotateHeld = false; }

void APTRTSCameraPawn::OnPause(const FInputActionValue& Value)
{
	if (UPTTimeSubsystem* Time = GetWorld()->GetSubsystem<UPTTimeSubsystem>())
	{
		Time->TogglePause();
	}
}

void APTRTSCameraPawn::OnSpeed1(const FInputActionValue& Value) { SetGameSpeed(1.f); }
void APTRTSCameraPawn::OnSpeed2(const FInputActionValue& Value) { SetGameSpeed(3.f); }
void APTRTSCameraPawn::OnSpeed3(const FInputActionValue& Value) { SetGameSpeed(8.f); }

void APTRTSCameraPawn::SetGameSpeed(float Speed)
{
	if (UPTTimeSubsystem* Time = GetWorld()->GetSubsystem<UPTTimeSubsystem>())
	{
		Time->SetGameSpeed(Speed);
	}
}

void APTRTSCameraPawn::SetZoom(float NewArmLength, bool bInstant)
{
	TargetZoom = FMath::Clamp(NewArmLength, MinZoom, MaxZoom);
	if (bInstant)
	{
		SpringArm->TargetArmLength = TargetZoom;
		ApplyTilt();
	}
}

static int32 GPTEdgePan = 1; static FAutoConsoleVariableRef CVPTEdgePan(TEXT("pt.edgepan.on"), GPTEdgePan, TEXT("17 Dec: master switch for screen-edge panning (tests set 0)"));
FVector2D APTRTSCameraPawn::GetEdgePanInput() const
{
	FVector2D Result = FVector2D::ZeroVector;
	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (!bEdgePan || !PC) return Result;
	if (!GPTEdgePan || !FApp::HasFocus()) return Result; // 17 Dec: never pan while the game window is in the background (the camera drifted off over the river)
	// 17 Dec: in a window, only pan while the real cursor is inside it. With the game on one screen and the mouse moved to the
	// other, the last cursor position stayed stuck at the window edge and the camera slid away on its own.
	if (GEngine && GEngine->GameViewport && FSlateApplication::IsInitialized()) if (TSharedPtr<SWindow> Win = GEngine->GameViewport->GetWindow())
		if (Win->GetWindowMode() != EWindowMode::Fullscreen) { const FVector2D Cur = FSlateApplication::Get().GetCursorPos(); const FSlateRect Rc = Win->GetClientRectInScreen(); if (Cur.X < Rc.Left || Cur.X >= Rc.Right || Cur.Y < Rc.Top || Cur.Y >= Rc.Bottom) return Result; }

	float MouseX = 0.f, MouseY = 0.f;
	if (!PC->GetMousePosition(MouseX, MouseY)) return Result;

	int32 SizeX = 0, SizeY = 0;
	PC->GetViewportSize(SizeX, SizeY);
	if (SizeX <= 0 || SizeY <= 0) return Result;

	if (MouseX <= EdgePanMargin) Result.X = -1.f;
	else if (MouseX >= SizeX - EdgePanMargin) Result.X = 1.f;
	if (MouseY <= EdgePanMargin) Result.Y = 1.f;
	else if (MouseY >= SizeY - EdgePanMargin) Result.Y = -1.f;
	return Result;
}

void APTRTSCameraPawn::ApplyTilt()
{
	const float Alpha = FMath::Clamp((SpringArm->TargetArmLength - MinZoom) / FMath::Max(MaxZoom - MinZoom, 1.f), 0.f, 1.f);
	const float Curved = FMath::Pow(Alpha, 1.f / FMath::Max(TiltCurveExponent, 0.1f));
	const UPTEcosystemSubsystem* EP = GetWorld() ? GetWorld()->GetSubsystem<UPTEcosystemSubsystem>() : nullptr;
	const float MaxUp = (EP && EP->bPhotoMode) ? 28.f : 12.f;
	const float Pitch = FMath::Clamp(FMath::Lerp(PitchAtMinZoom, PitchAtMaxZoom, Curved) - UserPitch, -88.f, MaxUp); // Photo Mode unlocks low-angle horizon / aurora tilt
	SpringArm->SetRelativeRotation(FRotator(Pitch, 0.f, 0.f));
}

void APTRTSCameraPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Camera runs on real time, so it still works while the game is paused or sped up.
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);

	// Zoom + tilt.
	SpringArm->TargetArmLength = FMath::FInterpTo(SpringArm->TargetArmLength, TargetZoom, Dt, ZoomInterpSpeed);
	{
		const APlayerController* PC = Cast<APlayerController>(GetController());
		if (!FMath::IsNearlyZero(PendingTilt)) UserPitch = FMath::Clamp(UserPitch - FMath::Clamp(PendingTilt, -1.f, 1.f) * 45.f * Dt, -60.f, 60.f); // PageUp looks up, PageDown looks down
		PendingTilt = 0.f;
		if (PC && PC->WasInputKeyJustPressed(EKeys::Home)) UserPitch = 0.f;
	}
	ApplyTilt();
	// pivot height: standing eye level (~1.5 m) when zoomed all the way in, the old 0.9 m look-at point when far out
	{ const float ZA = FMath::Clamp((SpringArm->TargetArmLength - MinZoom) / FMath::Max(MaxZoom - MinZoom, 1.f), 0.f, 1.f); PivotLift = FMath::Lerp(150.f, 90.f, FMath::Clamp(ZA * 12.f, 0.f, 1.f)); }

	// Rotate: eased (accelerates and glides to a stop instead of snapping)
	RotVel = FMath::FInterpTo(RotVel, FMath::Clamp(PendingRotate, -1.f, 1.f) * KeyRotateSpeed, Dt, 6.f);
	if (!FMath::IsNearlyZero(RotVel, 0.05f)) AddActorWorldRotation(FRotator(0.f, RotVel * Dt, 0.f));
	PendingRotate = 0.f;
	// FOV widens slightly near the ground (eye-level feel), narrows when high
	{ const float ZA = FMath::Clamp((SpringArm->TargetArmLength - MinZoom) / FMath::Max(MaxZoom - MinZoom, 1.f), 0.f, 1.f); Camera->SetFieldOfView(FMath::Lerp(68.f, 50.f, FMath::Pow(ZA, 0.5f))); }
	// follow mode: F on a selected person; any pan key breaks it
	static int32 LastFollowId = INDEX_NONE;
	if (UWorld* CamWorld = GetWorld()) if (UPTEcosystemSubsystem* E = CamWorld->GetSubsystem<UPTEcosystemSubsystem>())
	{
		if (E->FollowAgent != INDEX_NONE && E->GetAgents().IsValidIndex(E->FollowAgent) && E->GetAgents()[E->FollowAgent].bAlive && E->UIMode == 2)
		{
			if (!PendingMove.IsNearlyZero()) { E->FollowAgent = INDEX_NONE; LastFollowId = INDEX_NONE; }
			else
			{
				if (LastFollowId != E->FollowAgent) { LastFollowId = E->FollowAgent; if (TargetZoom > 950.f) TargetZoom = 560.f; }
				const FPTAgent& FA = E->GetAgents()[E->FollowAgent];
				const FVector Fwd(FMath::Cos(FMath::DegreesToRadians(FA.Yaw)), FMath::Sin(FMath::DegreesToRadians(FA.Yaw)), 0.f);
				const FVector Goal = FA.Pos + Fwd * 40.f;
				const FVector L = GetActorLocation();
				FVector NL = FMath::VInterpTo(L, FVector(Goal.X, Goal.Y, L.Z), Dt, 6.f); ClampToLand(NL); SetActorLocation(NL);
			}
		}
		else LastFollowId = INDEX_NONE;
	}

	// right-mouse drag: grab the ground and pull the world with the cursor
	if (const APlayerController* PCr = Cast<APlayerController>(GetController()))
	{
		const bool bR = PCr->IsInputKeyDown(EKeys::RightMouseButton);
		if (bR && !bRightHeld) { bRightHeld = true; RightDragPx = 0.f; bRightDragged = false; DragPan = FVector2D::ZeroVector; }
		else if (!bR && bRightHeld) bRightHeld = false;
		if (bRightHeld && RightDragPx > 8.f) bRightDragged = true;
		if (bRightDragged && bRightHeld && !DragPan.IsNearlyZero())
		{
			const float PerPx = FMath::Max(1.5f, SpringArm->TargetArmLength * 0.0022f);
			const FRotator YawRot(0.f, GetActorRotation().Yaw, 0.f);
			const FVector Fw = FRotationMatrix(YawRot).GetUnitAxis(EAxis::X), Rt = FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y);
			FVector NL = GetActorLocation() - (Rt * DragPan.X + Fw * DragPan.Y) * PerPx * 6.f;
			ClampToLand(NL);
			SetActorLocation(NL);
			if (UPTEcosystemSubsystem* E = GetWorld()->GetSubsystem<UPTEcosystemSubsystem>()) E->FollowAgent = INDEX_NONE;
		}
		DragPan = FVector2D::ZeroVector;
	}

	// Pan.
	FVector2D Input = PendingMove + GetEdgePanInput();
	PendingMove = FVector2D::ZeroVector;
	if (!Input.IsNearlyZero())
	{
		Input = Input.GetClampedToMaxSize(1.f);
		const float ZoomAlpha = FMath::Clamp((SpringArm->TargetArmLength - MinZoom) / FMath::Max(MaxZoom - MinZoom, 1.f), 0.f, 1.f);
		const APlayerController* PCs = Cast<APlayerController>(GetController());
		const bool bFast = PCs && (PCs->IsInputKeyDown(EKeys::LeftShift) || PCs->IsInputKeyDown(EKeys::RightShift));
		const float Speed = FMath::Lerp(PanSpeedNear, PanSpeedFar, FMath::Pow(ZoomAlpha, 0.8f)) * (bFast ? 3.f : 1.f); // Shift: fast pan
		const FRotator YawRot(0.f, GetActorRotation().Yaw, 0.f);
		const FVector Forward = FRotationMatrix(YawRot).GetUnitAxis(EAxis::X);
		const FVector Right = FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y);
		FVector NewLoc = GetActorLocation() + (Forward * Input.Y + Right * Input.X) * Speed * Dt;
		ClampToLand(NewLoc);
		SetActorLocation(NewLoc);
	}

	// Never clip into terrain: if the camera itself would be under/too close to the ground, lift the pivot
	{
		const FVector CamLoc = SpringArm->GetComponentLocation() - SpringArm->GetForwardVector() * SpringArm->TargetArmLength;
		FHitResult GH; FCollisionQueryParams GP(SCENE_QUERY_STAT(RTSCameraClear), false, this);
		if (GetWorld()->LineTraceSingleByChannel(GH, CamLoc + FVector(0, 0, 20000.f), CamLoc - FVector(0, 0, 20000.f), ECC_Visibility, GP))
		{
			const UPTEcosystemSubsystem* ECl = GetWorld() ? GetWorld()->GetSubsystem<UPTEcosystemSubsystem>() : nullptr;
			const float ClearH = (ECl && ECl->bPhotoMode) ? 35.f : 60.f;
			const float Need = GH.ImpactPoint.Z + ClearH - CamLoc.Z; // keep the lens just above the ground
			if (Need > 0.f) ClearLift = FMath::Max(ClearLift, Need); else ClearLift = FMath::FInterpTo(ClearLift, 0.f, Dt, 2.f);
		}
	}
	// Follow terrain height.
	if (bFollowTerrain)
	{
		const FVector Loc = GetActorLocation();
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(RTSCameraGround), false, this);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Loc + FVector(0, 0, 50000.f), Loc - FVector(0, 0, 50000.f), ECC_Visibility, Params))
		{
			const float NewZ = FMath::FInterpTo(Loc.Z, Hit.ImpactPoint.Z + PivotLift + ClearLift, Dt, 6.f);
			SetActorLocation(FVector(Loc.X, Loc.Y, NewZ));
		}
	}
}

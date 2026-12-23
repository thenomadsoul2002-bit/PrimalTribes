#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "InputActionValue.h"
#include "PTRTSCameraPawn.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;

/**
 * City-builder camera: WASD / arrow keys / screen-edge pan, mouse-wheel zoom,
 * Q/E or middle-mouse-drag rotate, and a pitch that changes with zoom.
 * Number keys 1-3 set game speed, Space pauses.
 * Input actions are built in code (Enhanced Input), so no input assets are needed.
 */
UCLASS()
class PRIMALTRIBES_API APTRTSCameraPawn : public APawn
{
	GENERATED_BODY()

public:
	APTRTSCameraPawn();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<USpringArmComponent> SpringArm;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> Camera;

	/** Pan speed (cm/s) when fully zoomed in; scales up with zoom distance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Pan")
	float PanSpeedNear = 1500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Pan")
	float PanSpeedFar = 9000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Pan")
	bool bEdgePan = true;

	/** Pixels from the screen edge that trigger panning. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Pan")
	float EdgePanMargin = 12.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Zoom")
	float MinZoom = 600.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Zoom")
	float MaxZoom = 9000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Zoom")
	float ZoomStepFraction = 0.12f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Zoom")
	float ZoomInterpSpeed = 8.f;

	/** Camera pitch (degrees, negative = looking down) when fully zoomed in. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Tilt")
	float PitchAtMinZoom = -10.f;

	/** Camera pitch when fully zoomed out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Tilt")
	float PitchAtMaxZoom = -62.f;

	/** Shapes the tilt curve: <1 keeps the camera flatter through mid zoom, >1 keeps it steep until close to the ground. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Tilt")
	float TiltCurveExponent = 0.7f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Rotate")
	float KeyRotateSpeed = 90.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Rotate")
	float MouseRotateSpeed = 0.35f;

	/** Keep the pivot on the ground (trace down each frame). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	bool bFollowTerrain = true;

	/** World XY bounds the pivot may move in (cm from origin). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float WorldBoundsHalfExtent = 200000.f;

	UFUNCTION(BlueprintCallable, Category = "Camera")
	void SetZoom(float NewArmLength, bool bInstant = false);

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

protected:
	virtual void BeginPlay() override;

private:
	void BuildInput();
	void OnMove(const FInputActionValue& Value);
	void OnZoom(const FInputActionValue& Value);
	void OnRotate(const FInputActionValue& Value);
	void OnMouseX(const FInputActionValue& Value);
	void OnMouseY(const FInputActionValue& Value);
	void OnTilt(const FInputActionValue& Value);
	void OnRotateHoldStarted(const FInputActionValue& Value);
	void OnRotateHoldCompleted(const FInputActionValue& Value);
	void OnPause(const FInputActionValue& Value);
	void OnSpeed1(const FInputActionValue& Value);
	void OnSpeed2(const FInputActionValue& Value);
	void OnSpeed3(const FInputActionValue& Value);
	void SetGameSpeed(float Speed);

	FVector2D GetEdgePanInput() const;
	void ApplyTilt();

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> MappingContext;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ZoomAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> RotateAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MouseXAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MouseYAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> TiltAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> RotateHoldAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> PauseAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> Speed1Action;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> Speed2Action;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> Speed3Action;

	FVector2D PendingMove = FVector2D::ZeroVector;
	float PendingRotate = 0.f;
	float TargetZoom = 3500.f;
	bool bRotateHeld = false;
	float RotVel = 0.f;
	float ClearLift = 0.f;
	/** Free-camera tilt the player adds on top of the zoom-driven pitch (middle-mouse drag up/down, R/F keys). */
	float UserPitch = 0.f;
	float PendingTilt = 0.f;
	float PivotLift = 90.f; // pivot height above the ground: eye level when zoomed all the way in, higher when far out
	// right-mouse drag pans (grab the ground); a right click without dragging stays an order
	bool bRightHeld = false; float RightDragPx = 0.f; FVector2D DragPan = FVector2D::ZeroVector;
public:
	/** Ancient-Cities style setup used for play: eye level at full zoom-in, strategic view at full zoom-out. */
	void UseFreeCamera();
	void SetUserPitch(float P) { UserPitch = FMath::Clamp(P, -60.f, 60.f); }
	void ClampToLand(FVector& L) const;
	/** True when the right button was held and dragged far enough to count as a pan (the controller then skips the order). */
	bool bRightDragged = false;
};

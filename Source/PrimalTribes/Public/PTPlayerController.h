#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "PTPlayerController.generated.h"

/** Mouse-driven city-builder controller. Shows a debug readout of time, season and temperature. */
UCLASS()
class PRIMALTRIBES_API APTPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	APTPlayerController();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug")
	bool bShowDebugClock = false;

	virtual void PlayerTick(float DeltaTime) override;

protected:
	virtual void BeginPlay() override;
	bool bDragging = false;
	FVector2D DragA = FVector2D::ZeroVector;
};

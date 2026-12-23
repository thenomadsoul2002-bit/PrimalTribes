#include "PTGameMode.h"
#include "PTRTSCameraPawn.h"
#include "PTPlayerController.h"
#include "PTHUD.h"

APTGameMode::APTGameMode()
{
	DefaultPawnClass = APTRTSCameraPawn::StaticClass();
	PlayerControllerClass = APTPlayerController::StaticClass();
	HUDClass = APTHUD::StaticClass();
}

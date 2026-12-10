#include "Core/Title/TitleGameMode.h"
#include "Core/Title/TitlePlayerController.h"

ATitleGameMode::ATitleGameMode()
{
	PlayerControllerClass = ATitlePlayerController::StaticClass();
	DefaultPawnClass = nullptr;
}
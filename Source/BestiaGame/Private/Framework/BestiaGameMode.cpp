#include "BestiaGameMode.h"

#include "Engine/World.h"
#include "InputKeyEventArgs.h"

#include "BestiaInput.h"
#include "BestiaSession.h"

ABestiaGameMode::ABestiaGameMode()
{
	DefaultPawnClass = nullptr;
	HUDClass = ABestiaHUD::StaticClass();
	PlayerControllerClass = ABestiaPlayerController::StaticClass();
}

void ABestiaGameMode::StartPlay()
{
	Super::StartPlay();
	if (!ABestiaSession::Find(GetWorld()))
	{
		GetWorld()->SpawnActor<ABestiaSession>();
	}
}

void ABestiaHUD::DrawHUD()
{
	Super::DrawHUD();
	if (ABestiaSession* Session = ABestiaSession::Find(GetWorld()))
	{
		Session->DrawHud(Canvas);
	}
}

bool ABestiaPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	if (FBestiaInput* In = FBestiaInput::Get(); In && !Params.Key.IsAnalog())
	{
		if (Params.Event == IE_Pressed)
		{
			In->SetKey(Params.Key, true, Params.Key.IsGamepadKey() ? Params.InputDevice.GetId() : -1);
		}
		else if (Params.Event == IE_Released)
		{
			In->SetKey(Params.Key, false, Params.Key.IsGamepadKey() ? Params.InputDevice.GetId() : -1);
		}
	}
	return Super::InputKey(Params);
}

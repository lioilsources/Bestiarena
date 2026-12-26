// Game mode of the arena map: no pawn, a player controller that forwards keys to FBestiaInput, a canvas HUD drawn by the
// session, and the session itself spawned at BeginPlay.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"

#include "BestiaGameMode.generated.h"

UCLASS()
class BESTIAGAME_API ABestiaGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ABestiaGameMode();
	virtual void StartPlay() override;
};

UCLASS()
class BESTIAGAME_API ABestiaHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
};

/** Keys that reach the player controller (the window's own input, MCP InputToolset) go to the same key table as Slate's. */
UCLASS()
class BESTIAGAME_API ABestiaPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;
};

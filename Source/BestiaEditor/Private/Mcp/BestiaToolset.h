// Own MCP tools (plan ch. 2.4: BestiaToolset). Every tool must finish within 60 s. M0 has one; M2 adds
// GetMatchState, LoadReplay, StepFrames, SetPose, CaptureShot, FrameStats, ReloadData.
#pragma once

#include "CoreMinimal.h"
#include "ToolsetRegistry/ToolsetDefinition.h"

#include "BestiaToolset.generated.h"

/** Shortcuts into the Bestiarena fight core. */
UCLASS(BlueprintType, Hidden)
class UBestiaToolset : public UToolsetDefinition
{
	GENERATED_BODY()

public:
	/**
	 * Runs every golden run of the fight core (Data/ loaded like simcli) and returns its state hash.
	 * @return JSON object: run name -> 16 hex digit hash, the same as `simcli --hash`.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Read"), Category = "Bestia")
	static FString GetCoreHashes();
};

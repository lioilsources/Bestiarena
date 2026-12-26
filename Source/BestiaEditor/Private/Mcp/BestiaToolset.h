// Own MCP tools (plan ch. 2.4: BestiaToolset). Every tool must finish within 60 s. The match tools act on the session of
// the running play-in-editor world (StartPIE first); SetPose waits for baked clips (M3/M4).
#pragma once

#include "CoreMinimal.h"
#include "ToolsetRegistry/ToolsetDefinition.h"

#include "BestiaToolset.generated.h"

/** Shortcuts into the Bestiarena fight core and the running game. */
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

	/**
	 * State of the match in the running game: phase, mode, round, timer, state hash, per fighter health, state, move,
	 * move frame, position (mm), combo and the last input mask.
	 * @return JSON object, or {"error": ...} when no game runs.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Read"), Category = "Bestia")
	static FString GetMatchState();

	/**
	 * Plays a replay file (bestia-replay 1, as simcli and the game write them) in the running game from its first frame.
	 * @param Path absolute path or relative to the project directory
	 * @return JSON with ok, frames and the expected final hash.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Bestia")
	static FString LoadReplay(const FString& Path);

	/**
	 * Stops the live loop and advances the match by a number of fixed 1/60 s steps at once (at most 3600).
	 * @param Frames steps to advance
	 * @return the match state after the steps (as GetMatchState).
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Bestia")
	static FString StepFrames(int32 Frames);

	/** Resumes the live 60 Hz loop after StepFrames. */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Bestia")
	static FString Resume();

	/**
	 * Starts a fight in the running game.
	 * @param Mode vs | versus | training | demo
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Bestia")
	static FString StartMode(const FString& Mode);

	/**
	 * Writes a PNG of the next rendered frame of the game viewport, HUD included.
	 * @param Path absolute path or relative to the project directory; empty = Saved/Shots/<time>.png
	 * @return JSON with the path the file will have once the frame is drawn.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Bestia")
	static FString CaptureShot(const FString& Path);

	/** Frame time statistics of the running game since the fight began: mean, p50, p95, p99, max, GPU p95 (ms). */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Read"), Category = "Bestia")
	static FString FrameStats();

	/** Reloads Data/ (moves, fighters, AI, skeletons) into the running game and restarts the fight. */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Bestia")
	static FString ReloadData();
};

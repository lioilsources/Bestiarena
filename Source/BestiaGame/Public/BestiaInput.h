// Device input (plan B8): an IInputProcessor reads every keyboard and gamepad event before Slate routes it, so two
// players on one machine work without a second local player. The player controller forwards the keys it sees as well
// (fallback, and the path MCP InputToolset injects into); scripts set keys directly. All of them land in one key table.
#pragma once

#include "CoreMinimal.h"
#include "Framework/Application/IInputProcessor.h"
#include "InputCoreTypes.h"

enum class EBestiaAction : uint8
{
	Left,
	Right,
	Up,
	Down,
	LP,
	RP,
	LK,
	RK,
	Block,
	Confirm,
	Back,
	Pause,
	Count
};

class BESTIAGAME_API FBestiaInput : public IInputProcessor
{
public:
	static TSharedPtr<FBestiaInput> Install();
	static void Uninstall();
	static FBestiaInput* Get();

	// IInputProcessor
	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}
	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override;
	virtual bool HandleKeyUpEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override;
	virtual bool HandleAnalogInputEvent(FSlateApplication& SlateApp, const FAnalogInputEvent& InAnalogInputEvent) override;
	virtual const TCHAR* GetDebugName() const override { return TEXT("BestiaInput"); }

	/** Key change from any source; Device < 0 is the keyboard. */
	void SetKey(const FKey& Key, bool bDown, int32 Device = -1);
	void SetAxis(const FKey& Key, float Value, int32 Device);
	/** Releases every key (focus lost, end of a script). */
	void Clear();

	/** Held now, or pressed and released since the last ConsumeLatches (a tap shorter than one frame still counts). */
	bool Held(int32 Player, EBestiaAction Action) const;
	/** Became held since the previous BeginFrame (menus). */
	bool Pressed(int32 Player, EBestiaAction Action) const;
	bool PressedAny(EBestiaAction Action) const { return Pressed(0, Action) || Pressed(1, Action); }
	/** Call once per game frame before reading Pressed. */
	void BeginFrame();
	/** Call after the fight core read the held state of a step. */
	void ConsumeLatches();
	/** A keyboard key went down since the previous BeginFrame (training toggles). */
	bool KeyPressed(const FKey& Key) const { return FrameDown.Contains(Key); }

	/** Second player joins with a button on a free pad (plan ch. 1.2); true while versus wants a P2 pad. */
	bool bPreferPadForP2 = false;
	/** Pads assigned to P1 and P2 (-1 none), for the HUD. */
	int32 PadOf[2] = {-1, -1};
	bool bAnyInput = false;

	static FString ControlsText();

	/** Fight keys of the keyboard per player (M5b key rebinding), order of EBestiaBind: left right up down LP RP LK RK block. */
	TArray<FKey> Bind[2];
	void SetBindings(const TArray<FKey>& P1, const TArray<FKey>& P2);
	/** A keyboard key that went down since the previous BeginFrame, or an invalid key (rebinding waits for one). */
	FKey AnyKeyPressed() const { return FrameDown.Num() > 0 ? *FrameDown.CreateConstIterator() : FKey(); }
	/** The current keys of a player as text for the pause screen. */
	FString KeysText(int32 Player) const;

private:
	TMap<TPair<int32, FKey>, bool> Keys;
	TSet<FKey> DownSince, FrameDown;
	TMap<TPair<int32, FKey>, float> Axes;
	uint32 HeldBits[2] = {0, 0};
	uint32 LatchBits[2] = {0, 0};
	uint32 PrevBits[2] = {0, 0};
	uint32 FrameBits[2] = {0, 0};

	int32 PlayerOfDevice(int32 Device, bool bAssign);
	void Recompute();
	uint32 KeyboardBits(const FKey& Key, int32 Player) const;
	static uint32 PadBits(const FKey& Key);
};

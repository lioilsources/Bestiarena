#include "BestiaInput.h"

#include "Framework/Application/SlateApplication.h"

namespace
{
	TSharedPtr<FBestiaInput> GInput;

	constexpr uint32 Bit(EBestiaAction A) { return 1u << static_cast<uint32>(A); }
}

TSharedPtr<FBestiaInput> FBestiaInput::Install()
{
	if (!GInput.IsValid())
	{
		GInput = MakeShared<FBestiaInput>();
		GInput->Bind[0] = {EKeys::A, EKeys::D, EKeys::W, EKeys::S, EKeys::U, EKeys::I, EKeys::J, EKeys::K, EKeys::L};
		GInput->Bind[1] = {EKeys::Left, EKeys::Right, EKeys::Up, EKeys::Down, EKeys::NumPadFour, EKeys::NumPadFive, EKeys::NumPadOne, EKeys::NumPadTwo, EKeys::NumPadZero};
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().RegisterInputPreProcessor(GInput, 0);
		}
	}
	return GInput;
}

void FBestiaInput::Uninstall()
{
	if (GInput.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(GInput);
	}
	GInput.Reset();
}

FBestiaInput* FBestiaInput::Get()
{
	return GInput.Get();
}

FString FBestiaInput::ControlsText()
{
	return TEXT("P1 keyboard: W A S D move (W/S tap = sidestep, hold = jump/crouch), U I J K = LP RP LK RK, L = block, U+J = throw\n")
		TEXT("P2 keyboard: arrows move, NumPad 4 5 1 2 = LP RP LK RK, NumPad 0 = block\n")
		TEXT("Gamepad: stick or d-pad move, X/Square LP, Y/Triangle RP, A/Cross LK, B/Circle RK, RB block, Start pause\n")
		TEXT("Menus: arrows/WASD, Enter/Space/U or A = confirm, Esc/Backspace or B = back, Esc/P or Start = pause\n")
		TEXT("Training: F1 capsules, F2 dummy action, F3 frame data, R reset positions");
}

uint32 FBestiaInput::KeyboardBits(const FKey& Key, int32 Player) const
{
	static const EBestiaAction Actions[] = {EBestiaAction::Left, EBestiaAction::Right, EBestiaAction::Up, EBestiaAction::Down, EBestiaAction::LP,
		EBestiaAction::RP, EBestiaAction::LK, EBestiaAction::RK, EBestiaAction::Block};
	uint32 B = 0;
	const TArray<FKey>& Bound = Bind[Player];
	for (int32 K = 0; K < Bound.Num() && K < UE_ARRAY_COUNT(Actions); ++K)
	{
		if (Key == Bound[K])
		{
			B |= Bit(Actions[K]);
		}
	}
	if (Player == 0)
	{
		// menus: P1's left punch confirms too (U by default), the fixed menu keys never move
		if (Bound.Num() > 4 && Key == Bound[4]) B |= Bit(EBestiaAction::Confirm);
		if (Key == EKeys::Enter || Key == EKeys::SpaceBar) B |= Bit(EBestiaAction::Confirm);
		if (Key == EKeys::Escape) B |= Bit(EBestiaAction::Pause) | Bit(EBestiaAction::Back);
		if (Key == EKeys::BackSpace) B |= Bit(EBestiaAction::Back);
		if (Key == EKeys::P) B |= Bit(EBestiaAction::Pause);
	}
	return B;
}

void FBestiaInput::SetBindings(const TArray<FKey>& P1, const TArray<FKey>& P2)
{
	Bind[0] = P1;
	Bind[1] = P2;
	Recompute();
}

FString FBestiaInput::KeysText(int32 Player) const
{
	static const TCHAR* const Names[] = {TEXT("left"), TEXT("right"), TEXT("up"), TEXT("down"), TEXT("LP"), TEXT("RP"), TEXT("LK"), TEXT("RK"), TEXT("block")};
	FString Out;
	for (int32 K = 0; K < Bind[Player].Num() && K < UE_ARRAY_COUNT(Names); ++K)
	{
		Out += FString::Printf(TEXT("%s%s %s"), K ? TEXT("   ") : TEXT(""), Names[K], *Bind[Player][K].GetDisplayName(false).ToString());
	}
	return Out;
}

uint32 FBestiaInput::PadBits(const FKey& Key)
{
	uint32 B = 0;
	if (Key == EKeys::Gamepad_DPad_Left) B |= Bit(EBestiaAction::Left);
	if (Key == EKeys::Gamepad_DPad_Right) B |= Bit(EBestiaAction::Right);
	if (Key == EKeys::Gamepad_DPad_Up) B |= Bit(EBestiaAction::Up);
	if (Key == EKeys::Gamepad_DPad_Down) B |= Bit(EBestiaAction::Down);
	if (Key == EKeys::Gamepad_FaceButton_Left) B |= Bit(EBestiaAction::LP);
	if (Key == EKeys::Gamepad_FaceButton_Top) B |= Bit(EBestiaAction::RP);
	if (Key == EKeys::Gamepad_FaceButton_Bottom) B |= Bit(EBestiaAction::LK) | Bit(EBestiaAction::Confirm);
	if (Key == EKeys::Gamepad_FaceButton_Right) B |= Bit(EBestiaAction::RK) | Bit(EBestiaAction::Back);
	if (Key == EKeys::Gamepad_RightShoulder || Key == EKeys::Gamepad_RightTrigger) B |= Bit(EBestiaAction::Block);
	if (Key == EKeys::Gamepad_Special_Right) B |= Bit(EBestiaAction::Pause);
	return B;
}

int32 FBestiaInput::PlayerOfDevice(int32 Device, bool bAssign)
{
	if (Device < 0)
	{
		return -1; // keyboard: both halves, decided per key
	}
	for (int32 P = 0; P < 2; ++P)
	{
		if (PadOf[P] == Device)
		{
			return P;
		}
	}
	if (!bAssign)
	{
		return -1;
	}
	// a free pad joins: P1 first, unless versus wants the pad for P2 (P1 plays on the keyboard)
	const int32 P = (bPreferPadForP2 && PadOf[1] < 0) || PadOf[0] >= 0 ? 1 : 0;
	if (PadOf[P] >= 0)
	{
		return -1;
	}
	PadOf[P] = Device;
	return P;
}

void FBestiaInput::SetKey(const FKey& Key, bool bDown, int32 Device)
{
	bAnyInput = true;
	const TPair<int32, FKey> Id(Key.IsGamepadKey() ? FMath::Max(Device, 0) : -1, Key);
	if (bDown)
	{
		if (Key.IsGamepadKey())
		{
			PlayerOfDevice(Id.Key, true);
		}
		else
		{
			DownSince.Add(Key);
		}
		Keys.Add(Id, true);
	}
	else
	{
		Keys.Remove(Id);
	}
	const uint32 Before[2] = {HeldBits[0], HeldBits[1]};
	Recompute();
	for (int32 P = 0; P < 2; ++P)
	{
		LatchBits[P] |= HeldBits[P] & ~Before[P];
	}
}

void FBestiaInput::SetAxis(const FKey& Key, float Value, int32 Device)
{
	const TPair<int32, FKey> Id(FMath::Max(Device, 0), Key);
	if (FMath::Abs(Value) > 0.5f)
	{
		PlayerOfDevice(Id.Key, true);
	}
	Axes.Add(Id, Value);
	const uint32 Before[2] = {HeldBits[0], HeldBits[1]};
	Recompute();
	for (int32 P = 0; P < 2; ++P)
	{
		LatchBits[P] |= HeldBits[P] & ~Before[P];
	}
}

void FBestiaInput::Clear()
{
	Keys.Reset();
	Axes.Reset();
	Recompute();
}

void FBestiaInput::Recompute()
{
	HeldBits[0] = HeldBits[1] = 0;
	for (const TPair<TPair<int32, FKey>, bool>& K : Keys)
	{
		if (K.Key.Key < 0)
		{
			HeldBits[0] |= KeyboardBits(K.Key.Value, 0);
			HeldBits[1] |= KeyboardBits(K.Key.Value, 1);
		}
		else if (const int32 P = PlayerOfDevice(K.Key.Key, false); P >= 0)
		{
			HeldBits[P] |= PadBits(K.Key.Value);
		}
	}
	for (const TPair<TPair<int32, FKey>, float>& A : Axes)
	{
		const int32 P = PlayerOfDevice(A.Key.Key, false);
		if (P < 0)
		{
			continue;
		}
		if (A.Key.Value == EKeys::Gamepad_LeftX)
		{
			HeldBits[P] |= A.Value < -0.5f ? Bit(EBestiaAction::Left) : (A.Value > 0.5f ? Bit(EBestiaAction::Right) : 0);
		}
		else if (A.Key.Value == EKeys::Gamepad_LeftY)
		{
			HeldBits[P] |= A.Value > 0.5f ? Bit(EBestiaAction::Up) : (A.Value < -0.5f ? Bit(EBestiaAction::Down) : 0);
		}
	}
}

bool FBestiaInput::HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& E)
{
	if (!E.IsRepeat())
	{
		SetKey(E.GetKey(), true, E.GetKey().IsGamepadKey() ? E.GetInputDeviceId().GetId() : -1);
	}
	return false; // never swallow: the console and the editor still see every key
}

bool FBestiaInput::HandleKeyUpEvent(FSlateApplication&, const FKeyEvent& E)
{
	SetKey(E.GetKey(), false, E.GetKey().IsGamepadKey() ? E.GetInputDeviceId().GetId() : -1);
	return false;
}

bool FBestiaInput::HandleAnalogInputEvent(FSlateApplication&, const FAnalogInputEvent& E)
{
	if (E.GetKey() == EKeys::Gamepad_LeftX || E.GetKey() == EKeys::Gamepad_LeftY)
	{
		SetAxis(E.GetKey(), E.GetAnalogValue(), E.GetInputDeviceId().GetId());
	}
	return false;
}

bool FBestiaInput::Held(int32 Player, EBestiaAction Action) const
{
	return ((HeldBits[Player] | LatchBits[Player]) & Bit(Action)) != 0;
}

bool FBestiaInput::Pressed(int32 Player, EBestiaAction Action) const
{
	return (FrameBits[Player] & ~PrevBits[Player] & Bit(Action)) != 0;
}

void FBestiaInput::BeginFrame()
{
	for (int32 P = 0; P < 2; ++P)
	{
		PrevBits[P] = FrameBits[P];
		FrameBits[P] = HeldBits[P] | LatchBits[P];
	}
	FrameDown = MoveTemp(DownSince);
	DownSince.Reset();
}

void FBestiaInput::ConsumeLatches()
{
	LatchBits[0] = LatchBits[1] = 0;
}

#include "BestiaMatch.h"

#include "BestiaData.h"

using namespace bestia;

FBestiaMatch::FBestiaMatch()
	: GameData(MakeUnique<bestia::GameData>())
{
}

bool FBestiaMatch::LoadData(FString& Error)
{
	TUniquePtr<bestia::GameData> Fresh = MakeUnique<bestia::GameData>();
	if (!BestiaLoadData(*Fresh, Error))
	{
		return false;
	}
	GameData = MoveTemp(Fresh);
	return true;
}

void FBestiaMatch::Start(int32 P1, int32 P2, uint64 InSeed, int32 Arena)
{
	Mode = EMode::Live;
	Seed = InSeed;
	Frames = 0;
	State = start_match(*GameData, P1, P2, Arena >= 0 && Arena < GameData->narenas ? Arena : 0);
	Recorded.Reset();
	LastMask[0] = LastMask[1] = 0;
	for (int32 I = 0; I < 2; ++I)
	{
		SetSide(I, Who[I], Kind[I], AiLevel[I]);
	}
}

void FBestiaMatch::SetSide(int32 Side, EBestiaSide InWho, int32 InKind, int32 InAiLevel)
{
	Who[Side] = InWho;
	Kind[Side] = InWho == EBestiaSide::Ai ? InKind : CK_IDLE;
	AiLevel[Side] = InAiLevel;
	// same seeding as play_match: an engine demo with seed S plays the match simcli plays with seed S
	init_controller(Ctrl[Side], Kind[Side], InAiLevel, Side, mix_seed(Seed, static_cast<uint64_t>(Side) + 1));
}

bool FBestiaMatch::StartReplay(const FString& Text, FString& Error)
{
	std::string Err;
	bestia::Replay R;
	if (!parse_replay(std::string(TCHAR_TO_UTF8(*Text)), R, Err))
	{
		Error = UTF8_TO_TCHAR(Err.c_str());
		return false;
	}
	const int32 A = GameData->fighter(R.fighter[0].c_str()), B = GameData->fighter(R.fighter[1].c_str());
	if (A < 0 || B < 0)
	{
		Error = TEXT("unknown fighter in the replay");
		return false;
	}
	if (R.data_hash != GameData->hash)
	{
		Error = FString::Printf(TEXT("replay data hash %016llx differs from Data/ %016llx"), static_cast<unsigned long long>(R.data_hash),
			static_cast<unsigned long long>(GameData->hash));
		return false;
	}
	Replay = MoveTemp(R);
	ReplayPos = 0;
	int32 Arena = 0;
	if (!Replay.arena.empty())
	{
		Arena = GameData->arena(Replay.arena.c_str());
		if (Arena < 0)
		{
			Error = TEXT("unknown arena in the replay");
			return false;
		}
	}
	Seed = Replay.seed;
	Frames = 0;
	State = start_match(*GameData, A, B, Arena);
	Recorded.Reset();
	Who[0] = Who[1] = EBestiaSide::Replay;
	Mode = EMode::Replay;
	return true;
}

bool FBestiaMatch::Step(InputMask HumanP1, InputMask HumanP2)
{
	if (IsOver())
	{
		return false;
	}
	InputMask Mask[2] = {HumanP1, HumanP2};
	for (int32 I = 0; I < 2; ++I)
	{
		switch (Who[I])
		{
		case EBestiaSide::Ai:
			Mask[I] = control(Ctrl[I], State, *GameData);
			break;
		case EBestiaSide::Replay:
			Mask[I] = Replay.in[ReplayPos + I];
			break;
		case EBestiaSide::Dummy:
			Mask[I] = control(Ctrl[I], State, *GameData) | (Mask[I] & IN_ALL); // CK_IDLE plus whatever training sets
			break;
		default:
			break;
		}
	}
	if (Mode == EMode::Replay)
	{
		ReplayPos += 2;
	}
	Recorded.Add(Mask[0]);
	Recorded.Add(Mask[1]);
	LastMask[0] = Mask[0];
	LastMask[1] = Mask[1];
	step(State, *GameData, Mask[0], Mask[1]);
	++Frames;
	return !IsOver();
}

FString FBestiaMatch::RecordingText() const
{
	bestia::Replay R;
	R.data_hash = GameData->hash;
	R.seed = Seed;
	for (int32 I = 0; I < 2; ++I)
	{
		R.fighter[I] = GameData->fighters[State.f[I].def].code;
		switch (Who[I])
		{
		case EBestiaSide::Ai:
		{
			Entrant E;
			E.fighter = State.f[I].def;
			E.kind = Kind[I];
			E.ai = AiLevel[I];
			R.ctrl[I] = entrant_label(*GameData, E);
			break;
		}
		case EBestiaSide::Replay: R.ctrl[I] = Replay.ctrl[I]; break;
		case EBestiaSide::Dummy: R.ctrl[I] = "Dummy"; break;
		default: R.ctrl[I] = "Human"; break;
		}
	}
	if (State.arena > 0 && State.arena < GameData->narenas)
	{
		R.arena = GameData->arenas[State.arena].name;
	}
	R.in.assign(Recorded.GetData(), Recorded.GetData() + Recorded.Num());
	R.final_hash = state_hash(State);
	R.winner = State.winner;
	return UTF8_TO_TCHAR(replay_text(R).c_str());
}

// One match as the game runs it: the core state, who drives each side (a person, the AI, a replay) and the recording.
// Plain C++ without UObjects, so the automation test drives exactly the code the session actor uses.
#pragma once

#include "CoreMinimal.h"
#include "Templates/UniquePtr.h"

#include "BestiaSim/Ai.h"
#include "BestiaSim/Data.h"
#include "BestiaSim/Match.h"
#include "BestiaSim/Replay.h"

enum class EBestiaSide : uint8
{
	Human,
	Ai,
	Replay,
	Dummy,
};

class BESTIAGAME_API FBestiaMatch
{
public:
	FBestiaMatch();

	/** Loads Data/ (BestiaLoadData). */
	bool LoadData(FString& Error);
	const bestia::GameData& Data() const { return *GameData; }
	bool HasData() const { return GameData->nfighters > 0; }

	/** A new match. Kind/AiLevel follow bestia::init_controller; the seed seeds both controllers like play_match. */
	void Start(int32 P1, int32 P2, uint64 Seed, int32 Arena = 0);
	void SetSide(int32 Side, EBestiaSide Who, int32 Kind = bestia::CK_AI, int32 AiLevel = -1);
	/** Plays a replay from its first frame; both sides become Replay. */
	bool StartReplay(const FString& Text, FString& Error);

	/** One fixed 1/60 s step. Human masks are used for Human sides; returns false once the match is over. */
	bool Step(bestia::InputMask HumanP1, bestia::InputMask HumanP2);

	bool IsOver() const { return State.winner >= 0 || (Mode == EMode::Replay && ReplayPos >= Replay.in.size()); }
	bool IsReplay() const { return Mode == EMode::Replay; }
	/** For a finished replay: the final state hash equals the one simcli wrote. */
	bool ReplayHashMatches() const { return IsReplay() && bestia::state_hash(State) == Replay.final_hash; }
	uint64 ExpectedHash() const { return Replay.final_hash; }
	int32 ReplayFrames() const { return static_cast<int32>(Replay.in.size() / 2); }

	/** The match so far as replay text (seed, every mask, final hash when over). */
	FString RecordingText() const;

	bestia::MatchState State;
	EBestiaSide Who[2] = {EBestiaSide::Human, EBestiaSide::Ai};
	bestia::InputMask LastMask[2] = {0, 0};
	uint64 Seed = 1;
	int64 Frames = 0;

private:
	enum class EMode : uint8 { Live, Replay };
	EMode Mode = EMode::Live;
	TUniquePtr<bestia::GameData> GameData;
	bestia::Controller Ctrl[2];
	int32 Kind[2] = {bestia::CK_IDLE, bestia::CK_AI};
	int32 AiLevel[2] = {-1, -1};
	bestia::Replay Replay;
	size_t ReplayPos = 0;
	TArray<bestia::InputMask> Recorded;
};

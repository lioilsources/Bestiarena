// Presentation of the full game (M5b): arenas, callouts, announcer, cameras, hit bend, trails, ladder, endings,
// film mode, settings and key bindings. Plain C++ without UObjects (tests drive it directly). Nothing here feeds the
// fight core: it reads core states and events and decides what the player sees and hears.
#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

#include "BestiaMatch.h"

/** One arena: Data/anim/arenas/<id>.json (look; the rules, radius and walls, are in Data/arenas). */
struct FBestiaArena
{
	FString Id, Name, Music;
	float FloorTile = 4.f, WallTile = 1.f;
	FVector2D BackdropTile = FVector2D(6, 1);
	float SunPitch = -55.f, SunYaw = 35.f, SunIntensity = 6.f, SkyIntensity = 0.8f, FillIntensity = 400.f, FogDensity = 0.02f;
	FLinearColor SunColor = FLinearColor::White, FillColor = FLinearColor::White, FogColor = FLinearColor(0.12f, 0.16f, 0.22f);
	float ReverbDecay = 2.f, ReverbDensity = 0.8f, ReverbDiffusion = 0.9f, ReverbGain = 0.4f, ReverbSend = 0.3f;
};

struct FBestiaCalloutDef
{
	FString Text, Line;
	FLinearColor Color = FLinearColor::White;
};

struct FBestiaLadderStep
{
	FString Opponent = TEXT("other"); // other | mirror | <fighter code>
	FString Ai = TEXT("medium");
	FString Arena = TEXT("dome");
};

/** A row of the move list, read from the move files Data/moves/<code>/<move>.json (so new moves appear without code). */
struct FBestiaMoveRow
{
	FString Id, Short, Context, Input, Level;
	int32 Damage = 0, Startup = 0, Active = 0, Recovery = 0;
	bool bBig = false;
};

/** Data/anim/present.json, Data/anim/arenas, Data/texts/endings.json. */
struct BESTIAGAME_API FBestiaPresentConfig
{
	TMap<FString, FBestiaCalloutDef> Callouts;
	int32 CleanReachPct = 82;
	int32 AnnouncerGap = 50;
	TArray<FName> BendBones;
	TArray<float> BendWeights;
	float BendLight = 14.f, BendHeavy = 24.f;
	int32 BendFrames = 12;
	int32 TrailFrames = 9;
	TMap<FString, FLinearColor> TrailColor;
	float ThrowDist = 360, BigDist = 300, KoDist = 330, WinDist = 280, IntroDist = 260;
	int32 KoReplayFrames = 42, KoSlowmo = 3, CamBlend = 12;
	TSet<FString> BigMoves;
	FString TitleMusic = TEXT("title"), EndingMusic = TEXT("ending");
	float MusicVolume = 0.45f;
	TArray<FBestiaLadderStep> Ladder;
	int32 FilmCandidates = 16, FilmSlowmo = 2;
	TArray<FBestiaArena> Arenas;
	TMap<FString, TArray<FString>> Quotes, Endings;
	TMap<FString, TArray<FBestiaMoveRow>> MoveRows; // per fighter code

	/** Loads everything under Dir (the project's Data/); returns false with Error when present.json is broken. */
	bool Load(const FString& DataDir, FString& Error);
	int32 ArenaIndex(const FString& Id) const;
};

/** Player settings and key bindings: Saved/Bestia/settings.json. */
enum class EBestiaBind : uint8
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
	Count
};

struct BESTIAGAME_API FBestiaSettings
{
	float Master = 1.f, Music = 0.8f, Sfx = 1.f, Voice = 1.f;
	bool bAnnouncer = true;
	bool bBlockButton = true;   // decision 5: hold back always blocks, the block button is optional for beginners
	bool bKoSlowmo = true;
	bool bTrails = true;
	int32 Style = 0;            // 0 anime, 1 pbr, 2 lowpoly (decision 4: all three looks are prepared)
	int32 Ai = 1;               // default CPU level for versus CPU
	TArray<FKey> Keys[2];       // per player, indexed by EBestiaBind

	FBestiaSettings() { ResetKeys(); }
	void ResetKeys();
	void ResetKeys(int32 Player);
	FString ToJson() const;
	bool FromJson(const FString& Json);
	static FString Path();
	void Load();
	void Save() const;

	static const TCHAR* StyleName(int32 Style);
	static const TCHAR* BindName(EBestiaBind B);
	static constexpr int32 NumStyles = 3;
};

/** Film mode (plan ch. 1.3): simulate N CPU matches, score their drama, keep the best for a cinematic replay. */
struct BESTIAGAME_API FBestiaFilm
{
	struct FCandidate
	{
		uint64 Seed = 0;
		int32 P1 = 0, P2 = 1;
		int32 Score = 0;
		FString Replay;            // replay text (simcli format) of the whole match
		TArray<int32> SlowFrames;  // match frames with a big moment: counters, launches, KOs
		uint32 Kinds = 0;          // bit per core event the match shows at least once
	};
	/** Plays N matches with the core (no rendering) and returns them best first. */
	static TArray<FCandidate> Pick(FBestiaMatch& Scratch, int32 N, uint64 FirstSeed, int32 P1, int32 P2, int32 AiLevel, int32 Arena = 0);
};

// Fighters with meshes and clips (M4). The fight core stays the only authority: every frame the session asks
// FBestiaClipSet which clip and which frame of it shows the fighter's core state, and UBestiaAnimInstance poses the
// mesh from that (with a short cross-fade). Nothing here feeds back into the core.
//
// Clips are found by name: /Game/Fighters/<code>/Anims/<code>_<name>, where <name> is a move id after the dot (st_lp)
// or a state key mapped to candidate names in Data/anim/clips.json. A new clip needs no code, only a name.
#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"

#include "BestiaSim/Data.h"
#include "BestiaSim/Match.h"

#include "BestiaAnim.generated.h"

class UAnimSequence;
class USkeletalMesh;
class USoundBase;

/** What one fighter shows on one frame: a clip and a frame in it (60 per second). */
struct FBestiaClipPick
{
	UAnimSequence* Clip = nullptr;
	float Frame = 0.f;
	FName Key;          // the state key or move that chose it (changes start a cross-fade)
	int32 Instance = 0; // a new instance of the same key (a second jab) also restarts the fade
};

/** Visual context the core state does not carry. */
struct FBestiaAnimContext
{
	int32 HitLevel = 0;     // level of the last move that hit this fighter (bestia::LV_*)
	bool bHeavyHit = false; // the last move that hit this fighter has a heavy reaction (M5a clip choice)
	bool bTrip = false;     // knocked down by a low knockdown move: the trip clip
	int32 GroundHit = -1;   // game frame of the last hit on the floor (EV_GROUND): down_hit plays from it
	bool bIntro = false;    // round intro
	bool bWinner = false;   // won the round that just ended
	int64 GameFrame = 0;    // free-running frame counter for loops
	int32 EndFrames = -1;   // game frames since the round ended (KO, win), -1 while it runs
	float SubFrame = 0.f;   // part of a frame between two core states (the KO replay plays in slow motion, M5b)
};

/** Settings of Data/anim/clips.json shared by all fighters. */
struct BESTIAGAME_API FBestiaAnimConfig
{
	TMap<FName, TArray<FString>> States;   // state key -> candidate clip names, first that exists wins
	TSet<FName> Loops;                     // keys that loop on the frame counter
	int32 BlendFrames = 5;
	struct FFighter
	{
		float YawDeg = 0.f;
		float Scale = 1.f;
		float ForwardCm = 0.f;
		float ChestCm = 125.f; // where the cinematic cameras look
	};
	TMap<FString, FFighter> Fighters;
	TMap<FName, TArray<FString>> Sounds;   // event -> sound names under /Game/Audio
	TMap<FString, FName> MoveSounds;       // move id -> sound event for its swing

	bool Parse(const FString& Json, FString& Error);
	const FFighter& Fighter(const FString& Code) const;
};

/** The clips of one fighter, loaded by name. */
class BESTIAGAME_API FBestiaClipSet
{
public:
	/** Loads SK_<code> and every clip the config and the move list can name. False when the fighter has no mesh. */
	bool Load(const bestia::FighterDef& Def, const FBestiaAnimConfig& Config);
	USkeletalMesh* Mesh() const { return SkMesh; }
	int32 NumClips() const { return Clips.Num(); }
	UAnimSequence* Find(const FString& Name) const;

	/** The clip and frame for fighter I of the state. */
	FBestiaClipPick Pick(const bestia::MatchState& S, const bestia::GameData& D, int32 I, const FBestiaAnimContext& Ctx) const;

	/** The mesh and every clip: the owner keeps them in a UPROPERTY, this class holds raw pointers the GC cannot see. */
	void Collect(TArray<TObjectPtr<UObject>>& Out) const;

	/** Every clip of the fighter by short name, sorted (the move list's clip gallery shows them all, M5b). */
	TArray<FString> ClipNames() const;

	/** Clip names the core can ask for that have no clip (reported by the asset test). */
	TArray<FString> Missing() const { return MissingNames; }

private:
	FString Code;
	const FBestiaAnimConfig* Config = nullptr;
	USkeletalMesh* SkMesh = nullptr;
	TMap<FString, UAnimSequence*> Clips; // short name (st_lp, idle) -> clip
	TArray<FString> MissingNames;

	UAnimSequence* ForKey(FName Key) const;
	/** The first key of the list with a clip; Key is set to it (M5a names first, then the M4 clips). */
	UAnimSequence* ForKeys(std::initializer_list<const TCHAR*> Keys, FName& Key) const;
	UAnimSequence* LoadClip(const FString& Name);
};

/** Poses the mesh from two clip picks and a blend weight; set from the game thread every frame. */
UCLASS(Transient, NotBlueprintable)
class BESTIAGAME_API UBestiaAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** The new pick; a changed key or instance starts a cross-fade from the current pose over BlendFrames. */
	void Show(const FBestiaClipPick& Pick, int32 BlendFrames);

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> CurClip;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> PrevClip;
	float CurFrame = 0.f, PrevFrame = 0.f;
	float Alpha = 1.f;       // weight of CurClip
	/** Hit bend (M5b): bones bent by an angle in degrees about an axis in each bone's own frame, set the frame of the hit. */
	TArray<FName> BendBones;
	TArray<FVector> BendAxes;  // per bone, the mesh's side axis in the bone's reference frame
	TArray<float> BendWeights;
	float BendDeg = 0.f;
	/** Fills BendAxes from the mesh's reference pose (once per mesh). */
	void SetupBend(const TArray<FName>& Bones, const TArray<float>& Weights);
	FName CurKey;
	int32 CurInstance = -1;
	int32 FadeLeft = 0, FadeLen = 1;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
};

struct FBestiaAnimProxy : public FAnimInstanceProxy
{
	FBestiaAnimProxy() = default;
	explicit FBestiaAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

	UAnimSequence* Cur = nullptr;
	UAnimSequence* Prev = nullptr;
	float CurFrame = 0.f, PrevFrame = 0.f, Alpha = 1.f;
	TArray<FName> BendBones;
	TArray<FVector> BendAxes;
	TArray<float> BendWeights;
	float BendDeg = 0.f;
};

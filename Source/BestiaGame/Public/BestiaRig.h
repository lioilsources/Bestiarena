// Grey puppets (M2): every bone of Data/skeleton/<code>.json with a radius becomes a capsule. The rig poses them from the
// fight core's state alone: torso lean and drop per state, two-bone IK for arms and legs, planted feet that step, and the
// striking limb reaching for the move's hit capsule. Purely visual: nothing here feeds back into the core.
#pragma once

#include "CoreMinimal.h"

#include "BestiaSim/Match.h"

/** One capsule in world space (cm). */
struct FBestiaSeg
{
	FVector A = FVector::ZeroVector;
	FVector B = FVector::ZeroVector;
	float R = 1.f;
};

/** What the rig remembers between frames for one fighter: smoothed body values and planted feet. */
struct FBestiaRigMemory
{
	bool bInit = false;
	float Drop = 0.f, Pitch = 0.f, Roll = 0.f, Side = 0.f, Lift = 0.f;
	TArray<FVector> Anchor;     // planted ankle per leg, world
	TArray<FVector> StepFrom;   // where a step started
	TArray<int32> StepLeft;     // frames left in the step, 0 = planted
	int32 LastRound = -1;
};

class BESTIAGAME_API FBestiaRig
{
public:
	/**
	 * Parses a skeleton JSON (Data/skeleton/<code>.json). With the fighter's data, a quadruped is scaled and shifted so
	 * that its body (without the tail) spans the core's standing hurtbox: the puppet shows what the core hits.
	 */
	bool Load(const FString& Json, FString& Error, const bestia::FighterDef* Fit = nullptr);
	float FitScale() const { return Scale; }

	/** Poses fighter I of the state and appends its capsules to Out (world space, cm). */
	void Pose(const bestia::MatchState& S, const bestia::GameData& D, int32 I, FBestiaRigMemory& Mem, TArray<FBestiaSeg>& Out) const;

	int32 NumSegments() const { return Segs.Num(); }
	const FString& Code() const { return SkeletonCode; }

	/** Sim millimetres (x, z on the floor, y up) to engine centimetres; sim left-handedness kept (UE Y = -sim z). */
	static FVector SimToWorld(int64 X, int64 Y, int64 Z) { return FVector(X * 0.1, -Z * 0.1, Y * 0.1); }
	/** A point in a fighter's own frame (forward, up, left in mm) to world space. */
	static FVector LocalToWorld(const bestia::FighterState& F, int32 Fwd, int32 Up, int32 Left);

private:
	struct FBone
	{
		FString Name;
		int32 Parent = -1;
		FVector Head, Tail; // fighter-local cm: X forward, Y right, Z up
		float R = 0.f;
		int32 Group = -1;   // limb index whose end group carries it, -1 = torso
		bool bSeg = false;
	};
	struct FLimb
	{
		int32 B0 = -1, B1 = -1, B2 = -1; // chain: root, middle, end bone
		bool bLeg = false;
		FString SimBone;                  // bone name in the move data (hand_l, foot_r, claw_l)
		FVector Pole = FVector::ZeroVector;
		FVector Stance = FVector::ZeroVector; // leg: offset of the planted foot from the rest pose
		float L1 = 0.f, L2 = 0.f;
	};
	struct FSegDef
	{
		int32 Bone = -1;
	};

	FString SkeletonCode;
	TArray<FBone> Bones;
	TArray<FLimb> Limbs;
	TArray<int32> Segs;      // bones drawn as capsules
	TArray<int32> Tail;      // tail chain (bestie), base first
	TArray<int32> HeadGroup; // neck and head bones for jaw strikes
	int32 Pelvis = -1;
	int32 Weapon = -1;       // bx_weapon: a rigid blade in the right hand
	float CrouchDrop = 40.f, IdleDrop = 4.f, StepCm = 18.f;
	bool bQuadruped = false;
	float Scale = 1.f;

	int32 Find(const TCHAR* Name) const;
	void AddLimb(const TCHAR* B0, const TCHAR* B1, const TCHAR* B2, bool bLeg, const TCHAR* SimBone, FVector DefaultPole, FVector Stance);
	bool IsDescendant(int32 Bone, int32 Root) const;
};

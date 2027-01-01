#include "BestiaRig.h"

#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

using namespace bestia;

namespace
{
	/** Skeleton JSON is in Blender axes (mm, Z up, the character faces -Y, left is +X); rig space is cm, X forward, Y right. */
	FVector FromBlender(const TArray<TSharedPtr<FJsonValue>>& V)
	{
		if (V.Num() < 3)
		{
			return FVector::ZeroVector;
		}
		return FVector(-V[1]->AsNumber(), -V[0]->AsNumber(), V[2]->AsNumber()) * 0.1;
	}

	float Ease(float T)
	{
		T = FMath::Clamp(T, 0.f, 1.f);
		return T * T * (3.f - 2.f * T);
	}

	/** Two-bone IK: the middle joint for root J0, end target T, bone lengths and a pole direction. */
	void SolveIK(const FVector& J0, const FVector& Target, float L1, float L2, const FVector& Pole, FVector& J1, FVector& J2)
	{
		FVector D = Target - J0;
		float Dist = D.Size();
		const FVector Dir = Dist > KINDA_SMALL_NUMBER ? D / Dist : FVector::UpVector;
		Dist = FMath::Clamp(Dist, FMath::Abs(L1 - L2) + 0.5f, L1 + L2 - 0.05f);
		const float A = (L1 * L1 - L2 * L2 + Dist * Dist) / (2.f * Dist);
		const float H = FMath::Sqrt(FMath::Max(L1 * L1 - A * A, 0.f));
		FVector P = Pole - Dir * FVector::DotProduct(Pole, Dir);
		if (!P.Normalize())
		{
			P = FVector::CrossProduct(Dir, FVector::RightVector).GetSafeNormal();
		}
		J1 = J0 + Dir * A + P * H;
		J2 = J0 + Dir * Dist;
	}

	bool Grounded(const FighterState& F)
	{
		switch (F.state)
		{
		case FS_JUMP: case FS_AIR: case FS_DOWN: case FS_GETUP: case FS_ROLL: case FS_KO: case FS_THROWN:
			return false;
		case FS_ATTACK:
			return !F.air_move && F.y <= 0;
		default:
			return F.y <= 0;
		}
	}
}

FVector FBestiaRig::LocalToWorld(const FighterState& F, int32 Fwd, int32 Up, int32 Left)
{
	const int64 X = F.x + (static_cast<int64>(Fwd) * F.fx - static_cast<int64>(Left) * F.fz) / UNIT;
	const int64 Z = F.z + (static_cast<int64>(Fwd) * F.fz + static_cast<int64>(Left) * F.fx) / UNIT;
	return SimToWorld(X, F.y + Up, Z);
}

int32 FBestiaRig::Find(const TCHAR* Name) const
{
	return Bones.IndexOfByPredicate([Name](const FBone& B) { return B.Name == Name; });
}

bool FBestiaRig::IsDescendant(int32 Bone, int32 Root) const
{
	for (int32 B = Bone; B >= 0; B = Bones[B].Parent)
	{
		if (B == Root)
		{
			return true;
		}
	}
	return false;
}

void FBestiaRig::AddLimb(const TCHAR* B0, const TCHAR* B1, const TCHAR* B2, bool bLeg, const TCHAR* SimBone, FVector DefaultPole, FVector Stance)
{
	FLimb L;
	L.B0 = Find(B0);
	L.B1 = Find(B1);
	L.B2 = Find(B2);
	if (L.B0 < 0 || L.B1 < 0 || L.B2 < 0)
	{
		return;
	}
	L.bLeg = bLeg;
	L.SimBone = SimBone;
	L.Stance = Stance;
	const FVector J0 = Bones[L.B0].Head, J1 = Bones[L.B1].Head, J2 = Bones[L.B2].Head;
	L.L1 = (J1 - J0).Size();
	L.L2 = (J2 - J1).Size();
	// the pole is the rest pose's own bend when it has one (bestie's knees and elbows), else the given default
	const FVector Line = (J2 - J0).GetSafeNormal();
	FVector Bend = (J1 - J0) - Line * FVector::DotProduct(J1 - J0, Line);
	L.Pole = Bend.Size() > 2.f ? Bend.GetSafeNormal() : DefaultPole.GetSafeNormal();
	const int32 Index = Limbs.Add(L);
	for (int32 B = 0; B < Bones.Num(); ++B)
	{
		if (IsDescendant(B, L.B0))
		{
			Bones[B].Group = Index;
		}
	}
}

bool FBestiaRig::Load(const FString& Json, FString& Error, const FighterDef* Fit)
{
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
	{
		Error = TEXT("skeleton JSON does not parse");
		return false;
	}
	SkeletonCode = Root->GetStringField(TEXT("code"));
	for (const TSharedPtr<FJsonValue>& V : Root->GetArrayField(TEXT("bones")))
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		FBone B;
		B.Name = O->GetStringField(TEXT("name"));
		FString Parent;
		if (O->TryGetStringField(TEXT("parent"), Parent))
		{
			B.Parent = Find(*Parent);
		}
		B.Head = FromBlender(O->GetArrayField(TEXT("head")));
		B.Tail = FromBlender(O->GetArrayField(TEXT("tail")));
		double R = 0;
		if (O->TryGetNumberField(TEXT("r_mm"), R))
		{
			B.R = static_cast<float>(R) * 0.1f;
		}
		// fingers and twist bones are too small to read on screen: the hand capsule stands for them
		static const TCHAR* const Skip[] = {TEXT("twist"), TEXT("index_"), TEXT("middle_"), TEXT("ring_"), TEXT("pinky_"), TEXT("thumb_"), TEXT("ik_")};
		B.bSeg = B.R > 0.f;
		for (const TCHAR* S : Skip)
		{
			B.bSeg &= !B.Name.Contains(S);
		}
		Bones.Add(B);
	}
	Pelvis = Find(TEXT("pelvis"));
	Weapon = Find(TEXT("bx_weapon"));
	if (Pelvis < 0)
	{
		Error = TEXT("skeleton has no pelvis");
		return false;
	}
	bQuadruped = Find(TEXT("bx_tail_01")) >= 0;
	if (bQuadruped && Fit && Fit->nbody[ST_STAND] > 0)
	{
		float SimMin = 1e9f, SimMax = -1e9f, SkMin = 1e9f, SkMax = -1e9f;
		for (int32 C = 0; C < Fit->nbody[ST_STAND]; ++C)
		{
			const CapsuleDef& Cap = Fit->body[ST_STAND][C];
			SimMin = FMath::Min3(SimMin, (Cap.a.f - Cap.r) * 0.1f, (Cap.b.f - Cap.r) * 0.1f);
			SimMax = FMath::Max3(SimMax, (Cap.a.f + Cap.r) * 0.1f, (Cap.b.f + Cap.r) * 0.1f);
		}
		for (const FBone& B : Bones)
		{
			if (B.R > 0.f && !B.Name.StartsWith(TEXT("bx_tail")))
			{
				SkMin = FMath::Min3(SkMin, static_cast<float>(B.Head.X) - B.R, static_cast<float>(B.Tail.X) - B.R);
				SkMax = FMath::Max3(SkMax, static_cast<float>(B.Head.X) + B.R, static_cast<float>(B.Tail.X) + B.R);
			}
		}
		if (SkMax > SkMin && SimMax > SimMin)
		{
			Scale = FMath::Clamp((SimMax - SimMin) / (SkMax - SkMin), 0.5f, 1.5f);
			const float Shift = SimMax - Scale * SkMax;
			for (FBone& B : Bones)
			{
				B.Head = B.Head * Scale + FVector(Shift, 0, 0);
				B.Tail = B.Tail * Scale + FVector(Shift, 0, 0);
				B.R *= Scale;
			}
		}
	}
	if (bQuadruped)
	{
		CrouchDrop = 45.f * Scale;
		IdleDrop = 2.f;
		StepCm = 22.f * Scale;
		const FVector Back(-1, 0, 0), Up(0, 0, 1);
		AddLimb(TEXT("leg_front_upper_l"), TEXT("leg_front_lower_l"), TEXT("paw_front_l"), true, TEXT(""), Back, FVector::ZeroVector);
		AddLimb(TEXT("leg_front_upper_r"), TEXT("leg_front_lower_r"), TEXT("paw_front_r"), true, TEXT(""), Back, FVector::ZeroVector);
		AddLimb(TEXT("leg_back_upper_l"), TEXT("leg_back_lower_l"), TEXT("leg_back_hock_l"), true, TEXT(""), FVector(1, 0, 0), FVector::ZeroVector);
		AddLimb(TEXT("leg_back_upper_r"), TEXT("leg_back_lower_r"), TEXT("leg_back_hock_r"), true, TEXT(""), FVector(1, 0, 0), FVector::ZeroVector);
		AddLimb(TEXT("bx_arm_upper_l"), TEXT("bx_arm_lower_l"), TEXT("bx_claw_l"), false, TEXT("claw_l"), Up, FVector::ZeroVector);
		AddLimb(TEXT("bx_arm_upper_r"), TEXT("bx_arm_lower_r"), TEXT("bx_claw_r"), false, TEXT("claw_r"), Up, FVector::ZeroVector);
		for (int32 K = 1; K <= 10; ++K)
		{
			const int32 B = Find(*FString::Printf(TEXT("bx_tail_%02d"), K));
			if (B >= 0)
			{
				Tail.Add(B);
			}
		}
		if (const int32 Club = Find(TEXT("bx_tail_club")); Club >= 0)
		{
			Tail.Add(Club);
		}
	}
	else
	{
		CrouchDrop = 40.f;
		IdleDrop = 6.f;
		StepCm = 18.f;
		// fighting stance: left foot forward, right foot back; elbows down and out, knees forward
		AddLimb(TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), false, TEXT("hand_l"), FVector(-0.3, -0.5, -1), FVector::ZeroVector);
		AddLimb(TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), false, TEXT("hand_r"), FVector(-0.3, 0.5, -1), FVector::ZeroVector);
		AddLimb(TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), true, TEXT("foot_l"), FVector(1, -0.1, 0), FVector(14, -4, 0));
		AddLimb(TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), true, TEXT("foot_r"), FVector(1, 0.1, 0), FVector(-14, 4, 0));
	}
	for (const TCHAR* Name : {TEXT("neck_01"), TEXT("neck_02"), TEXT("head"), TEXT("bx_jaw"), TEXT("bx_horn_l"), TEXT("bx_horn_r")})
	{
		if (const int32 B = Find(Name); B >= 0)
		{
			HeadGroup.Add(B);
		}
	}
	for (int32 B = 0; B < Bones.Num(); ++B)
	{
		if (Bones[B].bSeg)
		{
			Segs.Add(B);
		}
	}
	return true;
}

void FBestiaRig::Pose(const MatchState& S, const GameData& D, int32 I, FBestiaRigMemory& Mem, TArray<FBestiaSeg>& Out) const
{
	const FighterState& F = S.f[I];
	const FighterDef& FD = D.fighters[F.def];
	const FVector Origin = SimToWorld(F.x, 0, F.z);
	const FVector Fwd = FVector(F.fx, -F.fz, 0).GetSafeNormal();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Fwd);
	const float Height = F.y * 0.1f;
	auto ToWorld = [&](const FVector& L) { return Origin + Fwd * L.X + Right * L.Y + FVector::UpVector * (L.Z + Height); };
	auto SimLocal = [](const Local& L) { return FVector(L.f, -L.s, L.u) * 0.1; };

	// --- body targets per state (degrees, cm) ---
	float Drop = IdleDrop + 1.5f * FMath::Sin(S.t * 0.08f + I);
	float Pitch = 0.f; // + leans forward
	float Roll = 0.f;  // + rolls onto the right side
	float Side = 0.f;  // + leans right
	float Lift = 0.f;  // legs tucked in the air
	const float T = F.slen > 0 ? FMath::Clamp(static_cast<float>(F.sf) / F.slen, 0.f, 1.f) : 0.f;
	const float Lying = bQuadruped ? 0.f : -88.f;
	// knocked down: the human lies on her back, the beast flat on its belly with folded legs
	const float LyingRoll = 0.f;
	const float LyingDrop = bQuadruped ? Bones[Pelvis].Head.Z * 0.6f : Bones[Pelvis].Head.Z - 14.f;
	const bool bBlocking = (F.state == FS_STAND || F.state == FS_CROUCH) && (F.held & (IN_BACK | IN_BLOCK)) && !(F.held & IN_FORWARD);
	switch (F.state)
	{
	case FS_CROUCH: Drop = CrouchDrop; Pitch = bQuadruped ? 0.f : 18.f; break;
	case FS_DASH: Pitch = 14.f; break;
	case FS_BACKDASH: Pitch = -10.f; break;
	case FS_SIDESTEP: Side = -F.sdir * 12.f; break;
	case FS_JUMP: Lift = 25.f; Pitch = 5.f; break;
	case FS_LAND: Drop = 15.f * (1.f - T); break;
	case FS_HITSTUN: Pitch = -18.f * (1.f - T * 0.7f); Drop = 4.f; break;
	case FS_BLOCKSTUN: Pitch = -6.f; Drop = F.crouch_block ? CrouchDrop : 6.f; break;
	case FS_RECOVER: Pitch = -8.f; break;
	case FS_AIR: Pitch = bQuadruped ? -25.f : -70.f; Roll = bQuadruped ? 40.f : 0.f; Lift = 10.f; break;
	case FS_DOWN: case FS_KO: Pitch = Lying; Roll = LyingRoll; Drop = LyingDrop; break;
	case FS_GETUP: Pitch = Lying * (1.f - Ease(T)); Roll = LyingRoll * (1.f - Ease(T)); Drop = LyingDrop * (1.f - Ease(T)); break;
	case FS_ROLL: Pitch = Lying * (1.f - Ease(T)); Roll = LyingRoll * (1.f - Ease(T)) + 360.f * T * F.sdir; Drop = LyingDrop * (1.f - Ease(T)); break;
	case FS_THROWN: Pitch = -30.f; Drop = 10.f; break;
	case FS_THROWING: Pitch = 12.f; break;
	default: break;
	}
	if (F.state == FS_ATTACK && !F.air_move && FD.moves[F.move].ctx == CTX_CROUCH)
	{
		Drop = CrouchDrop;
	}

	// --- strike: how far the move has reached (0 guard .. 1 full extension) and where ---
	float Reach = 0.f;
	FVector StrikeTip = FVector::ZeroVector; // fighter-local cm, relative to the floor under the fighter
	FString StrikeBone;
	if ((F.state == FS_ATTACK || F.state == FS_THROWING) && F.move >= 0)
	{
		const MoveDef& M = FD.moves[F.move];
		if (M.nhit > 0)
		{
			// a slash is several hit windows from high to low: follow the one of this frame (the first in the startup,
			// the last in the recovery)
			int32 Window = 0;
			while (F.state == FS_ATTACK && Window + 1 < M.nhit && F.mf >= M.hit[Window + 1].f0)
			{
				++Window;
			}
			const HitDef& H = M.hit[Window];
			StrikeBone = UTF8_TO_TCHAR(FD.bone_names[H.bone]);
			const Local P = FD.pose[M.ctx][H.bone];
			StrikeTip = SimLocal(Local{P.f + H.len, P.u, P.s});
			const float Mf = static_cast<float>(F.state == FS_THROWING ? M.startup : F.mf);
			const float LastActive = static_cast<float>(M.startup + M.active - 1);
			if (Mf < M.startup)
			{
				Reach = Ease(Mf / M.startup);
			}
			else if (Mf <= LastActive)
			{
				Reach = 1.f;
			}
			else
			{
				Reach = 1.f - Ease((Mf - LastActive) / FMath::Max(1, M.recovery));
			}
		}
		Pitch += 8.f * Reach;
		if (M.ctx == CTX_CROUCH && bQuadruped)
		{
			Pitch -= 4.f * Reach;
		}
	}

	// smooth the body so state changes blend over a few frames (the core snaps, the eye should not)
	const bool bSnap = !Mem.bInit || Mem.LastRound != S.round;
	const float K = 0.35f;
	auto Approach = [&](float& V, float Target) { V = bSnap ? Target : FMath::Lerp(V, Target, K); };
	Approach(Mem.Drop, Drop);
	Approach(Mem.Pitch, Pitch);
	Approach(Mem.Roll, Roll);
	Approach(Mem.Side, Side);
	Approach(Mem.Lift, Lift);

	// torso transform about the pelvis
	const FVector Pivot = Bones[Pelvis].Head;
	const FQuat Q = FQuat(FVector::RightVector, FMath::DegreesToRadians(Mem.Pitch)) * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Mem.Roll + Mem.Side));
	auto TorsoT = [&](const FVector& P) { return Pivot + Q.RotateVector(P - Pivot) - FVector(0, 0, Mem.Drop); };

	TArray<FVector> Head, TailP;
	Head.SetNum(Bones.Num());
	TailP.SetNum(Bones.Num());
	for (int32 B = 0; B < Bones.Num(); ++B)
	{
		Head[B] = TorsoT(Bones[B].Head);
		TailP[B] = TorsoT(Bones[B].Tail);
	}

	// the hand strikes for the hilt and the blade; a blade strike puts the tip, not the hand, on the end of the capsule
	const bool bBlade = Weapon >= 0 && StrikeBone.StartsWith(TEXT("blade_"));
	auto Strikes = [&](const FLimb& Limb) {
		return Limb.SimBone == StrikeBone || (Weapon >= 0 && Limb.SimBone == TEXT("hand_r") && (bBlade || StrikeBone == TEXT("hilt")));
	};
	const float BladeLen = Weapon >= 0 ? (Bones[Weapon].Tail - Bones[Weapon].Head).Size() : 0.f;

	// jaw strikes lunge the head; tail strikes swing the tail chain towards the tip
	if (Reach > 0.f && StrikeBone == TEXT("jaw") && HeadGroup.Num() > 0)
	{
		const int32 Jaw = Find(TEXT("bx_jaw"));
		const FVector From = Jaw >= 0 ? Head[Jaw] : Head[HeadGroup[0]];
		const FVector Shift = (StrikeTip - From) * 0.7f * Reach;
		for (int32 K2 = 0; K2 < HeadGroup.Num(); ++K2)
		{
			const float W = K2 < 2 ? 0.5f : 1.f; // the neck follows halfway
			Head[HeadGroup[K2]] += Shift * W;
			TailP[HeadGroup[K2]] += Shift * (K2 == 0 ? 0.5f : 1.f);
		}
	}
	if (Tail.Num() > 0)
	{
		const FVector Base = Head[Tail[0]];
		FQuat Swing = FQuat(FVector::UpVector, 0.15f * FMath::Sin(S.t * 0.07f + I)); // idle sway
		if (Reach > 0.f && StrikeBone == TEXT("tail"))
		{
			// the tail swings over the back towards the tip, never through the floor
			const FVector From = (Head[Tail.Last()] - Base).GetSafeNormal();
			const FVector To = (StrikeTip - Base).GetSafeNormal();
			FVector Axis = FVector::CrossProduct(From, To);
			float Angle = FMath::Acos(FMath::Clamp(FVector::DotProduct(From, To), -1.f, 1.f));
			if (!Axis.Normalize())
			{
				Axis = FVector::RightVector;
			}
			if (FQuat(Axis, Angle * 0.5f).RotateVector(From).Z < 0.f)
			{
				Axis = -Axis;
				Angle = 2.f * PI - Angle;
			}
			Swing = FQuat(Axis, Angle * Reach);
		}
		for (int32 B : Tail)
		{
			Head[B] = Base + Swing.RotateVector(Head[B] - Base);
			TailP[B] = Base + Swing.RotateVector(TailP[B] - Base);
		}
	}

	// --- limbs ---
	const bool bGround = Grounded(F) || (bQuadruped && (F.state == FS_DOWN || F.state == FS_KO || F.state == FS_GETUP));
	if (Mem.Anchor.Num() != Limbs.Num() || bSnap)
	{
		Mem.Anchor.SetNum(Limbs.Num());
		Mem.StepFrom.SetNum(Limbs.Num());
		Mem.StepLeft.Init(0, Limbs.Num());
		for (int32 L = 0; L < Limbs.Num(); ++L)
		{
			const FVector Rest = Bones[Limbs[L].B2].Head + Limbs[L].Stance;
			Mem.Anchor[L] = Origin + Fwd * Rest.X + Right * Rest.Y + FVector::UpVector * Rest.Z;
		}
	}
	bool bStepping = false;
	for (int32 L = 0; L < Limbs.Num(); ++L)
	{
		bStepping |= Mem.StepLeft[L] > 0;
	}
	for (int32 L = 0; L < Limbs.Num(); ++L)
	{
		const FLimb& Limb = Limbs[L];
		const FVector J0 = Head[Limb.B0];
		const FVector Pole = Q.RotateVector(Limb.Pole);
		FVector Target;
		if (Limb.bLeg)
		{
			const FVector Rest = Bones[Limb.B2].Head + Limb.Stance;
			const FVector Wanted = Origin + Fwd * Rest.X + Right * Rest.Y + FVector::UpVector * Rest.Z;
			if (!bGround)
			{
				Mem.Anchor[L] = Wanted;
				Mem.StepLeft[L] = 0;
				Target = TorsoT(Rest) + FVector(0, 0, Mem.Lift);
			}
			else
			{
				if (Mem.StepLeft[L] == 0 && !bStepping && FVector::Dist2D(Mem.Anchor[L], Wanted) > StepCm)
				{
					Mem.StepFrom[L] = Mem.Anchor[L];
					Mem.StepLeft[L] = 6;
					bStepping = true;
				}
				FVector Foot = Mem.Anchor[L];
				if (Mem.StepLeft[L] > 0)
				{
					const float A = 1.f - (Mem.StepLeft[L] - 1) / 6.f;
					Foot = FMath::Lerp(Mem.StepFrom[L], Wanted, Ease(A)) + FVector(0, 0, 7.f * FMath::Sin(A * PI));
					if (--Mem.StepLeft[L] == 0)
					{
						Mem.Anchor[L] = Wanted;
					}
				}
				// the foot is in world space; bring it into rig space (no height: the fighter is on the floor)
				const FVector W = Foot - Origin;
				Target = FVector(FVector::DotProduct(W, Fwd), FVector::DotProduct(W, Right), W.Z);
			}
			if (Reach > 0.f && Limb.SimBone == StrikeBone)
			{
				Target = FMath::Lerp(Target, StrikeTip, Reach);
			}
		}
		else
		{
			// guard: the move data's stand pose of this bone, pulled in; blocking raises it; rest pose otherwise
			FVector Guard = Bones[Limb.B2].Head;
			const int32 SimBone = Limb.SimBone.IsEmpty() ? -1 : [&] {
				for (int32 B = 0; B < FD.nbones; ++B)
				{
					if (Limb.SimBone == UTF8_TO_TCHAR(FD.bone_names[B]))
					{
						return B;
					}
				}
				return -1;
			}();
			if (!bQuadruped && SimBone >= 0 && FD.has_pose[CTX_STAND])
			{
				Guard = SimLocal(FD.pose[CTX_STAND][SimBone]) - FVector(6, 0, 12);
				Guard.Y *= 0.6f;
			}
			Guard = TorsoT(Guard);
			if (bBlocking || F.state == FS_BLOCKSTUN)
			{
				Guard = TorsoT(Bones[Limb.B0].Head + FVector(bQuadruped ? 30 : 22, Bones[Limb.B0].Head.Y > 0 ? -12 : 12, bQuadruped ? 10 : 18));
			}
			Target = Guard;
			if (Reach > 0.f && Strikes(Limb))
			{
				const FVector Hand = bBlade ? StrikeTip - (StrikeTip - J0).GetSafeNormal() * BladeLen : StrikeTip;
				Target = FMath::Lerp(Guard, Hand, Reach);
			}
			else if (F.state == FS_THROWING || (F.state == FS_ATTACK && FD.moves[F.move].input == MI_THROW))
			{
				Target = FMath::Lerp(Guard, StrikeTip, Reach);
			}
		}
		FVector J1, J2;
		SolveIK(J0, Target, Limb.L1, Limb.L2, Pole, J1, J2);
		const FVector OldJ2 = Head[Limb.B2];
		const FVector OldDir = (Head[Limb.B2] - Head[Limb.B1]).GetSafeNormal();
		const FQuat EndRot = Limb.bLeg ? FQuat::Identity : FQuat::FindBetweenNormals(OldDir, (J2 - J1).GetSafeNormal());
		for (int32 B = 0; B < Bones.Num(); ++B)
		{
			if (Bones[B].Group != L || B == Limb.B0 || B == Limb.B1)
			{
				continue;
			}
			Head[B] = J2 + EndRot.RotateVector(Head[B] - OldJ2);
			TailP[B] = J2 + EndRot.RotateVector(TailP[B] - OldJ2);
		}
		Head[Limb.B1] = J1;
		TailP[Limb.B0] = J1;
		TailP[Limb.B1] = J2;
		Head[Limb.B2] = J2;
	}

	if (Weapon >= 0)
	{
		// carried upright, tilted forward; the swing brings it down onto the line to the tip
		const FVector Grip = Head[Bones[Weapon].Parent];
		const FVector Carry = Q.RotateVector(FVector(0.45f, 0.1f, 0.9f)).GetSafeNormal();
		const FVector Swing = (StrikeTip - Grip).GetSafeNormal();
		const FVector Dir = bBlade ? FMath::Lerp(Carry, Swing, Reach).GetSafeNormal() : Carry;
		Head[Weapon] = Grip;
		TailP[Weapon] = Grip + (Dir.IsNearlyZero() ? Carry : Dir) * BladeLen;
		TailP[Weapon].Z = FMath::Max(TailP[Weapon].Z, 4.f - Height); // a fallen fighter's blade lies on the floor
	}

	Mem.bInit = true;
	Mem.LastRound = S.round;
	// nothing goes through the floor: a body that would (rolls, falls, the tail in the air) rests on its lowest point
	float Lowest = 0.f;
	for (int32 B : Segs)
	{
		if (B == Weapon)
		{
			continue; // a blade on the ground does not lift the body
		}
		Lowest = FMath::Min3(Lowest, static_cast<float>(Head[B].Z) + Height - Bones[B].R * 0.5f, static_cast<float>(TailP[B].Z) + Height - Bones[B].R * 0.5f);
	}
	const FVector Lift3(0, 0, -Lowest);
	for (int32 B : Segs)
	{
		FBestiaSeg Seg;
		Seg.A = ToWorld(Head[B]) + Lift3;
		Seg.B = ToWorld(TailP[B]) + Lift3;
		Seg.R = Bones[B].R;
		Out.Add(Seg);
	}
}

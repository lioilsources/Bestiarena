#include "BestiaAnim.h"

#include "Animation/AnimSequence.h"
#include "AnimationRuntime.h"
#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/Skeleton.h"
#include "Misc/PackageName.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

using namespace bestia;

DEFINE_LOG_CATEGORY_STATIC(LogBestiaAnim, Log, All);

namespace
{
	TArray<FString> Strings(const TSharedPtr<FJsonObject>& O, const FString& Field)
	{
		TArray<FString> Out;
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (O->TryGetArrayField(Field, A))
		{
			for (const TSharedPtr<FJsonValue>& V : *A)
			{
				Out.Add(V->AsString());
			}
		}
		return Out;
	}

	FString ShortName(const char* MoveId)
	{
		FString Id = UTF8_TO_TCHAR(MoveId);
		int32 Dot = INDEX_NONE;
		return Id.FindChar(TEXT('.'), Dot) ? Id.Mid(Dot + 1) : Id;
	}
}

bool FBestiaAnimConfig::Parse(const FString& Json, FString& Error)
{
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
	{
		Error = TEXT("Data/anim/clips.json does not parse");
		return false;
	}
	BlendFrames = static_cast<int32>(Root->GetNumberField(TEXT("blend_frames")));
	const TSharedPtr<FJsonObject>* Obj = nullptr;
	if (Root->TryGetObjectField(TEXT("states"), Obj))
	{
		for (const auto& Kv : (*Obj)->Values)
		{
			TArray<FString>& Names = States.Add(FName(Kv.Key));
			for (const TSharedPtr<FJsonValue>& V : Kv.Value->AsArray())
			{
				Names.Add(V->AsString());
			}
		}
	}
	for (const FString& L : Strings(Root, TEXT("loops")))
	{
		Loops.Add(FName(L));
	}
	if (Root->TryGetObjectField(TEXT("fighters"), Obj))
	{
		for (const auto& Kv : (*Obj)->Values)
		{
			const TSharedPtr<FJsonObject> F = Kv.Value->AsObject();
			FFighter& Out = Fighters.Add(FString(*Kv.Key));
			F->TryGetNumberField(TEXT("yaw_deg"), Out.YawDeg);
			F->TryGetNumberField(TEXT("scale"), Out.Scale);
			F->TryGetNumberField(TEXT("forward_cm"), Out.ForwardCm);
			F->TryGetNumberField(TEXT("chest_cm"), Out.ChestCm);
		}
	}
	if (Root->TryGetObjectField(TEXT("sounds"), Obj))
	{
		for (const auto& Kv : (*Obj)->Values)
		{
			TArray<FString>& Names = Sounds.Add(FName(Kv.Key));
			for (const TSharedPtr<FJsonValue>& V : Kv.Value->AsArray())
			{
				Names.Add(V->AsString());
			}
		}
	}
	if (Root->TryGetObjectField(TEXT("move_sounds"), Obj))
	{
		for (const auto& Kv : (*Obj)->Values)
		{
			MoveSounds.Add(FString(*Kv.Key), FName(Kv.Value->AsString()));
		}
	}
	return true;
}

const FBestiaAnimConfig::FFighter& FBestiaAnimConfig::Fighter(const FString& Code) const
{
	static const FFighter None;
	const FFighter* F = Fighters.Find(Code);
	return F ? *F : None;
}

UAnimSequence* FBestiaClipSet::LoadClip(const FString& Name)
{
	if (UAnimSequence* const* Have = Clips.Find(Name))
	{
		return *Have;
	}
	const FString Asset = FString::Printf(TEXT("%s_%s"), *Code, *Name);
	const FString Package = FString::Printf(TEXT("/Game/Fighters/%s/Anims/%s"), *Code, *Asset);
	UAnimSequence* Seq = nullptr;
	if (FPackageName::DoesPackageExist(Package))
	{
		Seq = LoadObject<UAnimSequence>(nullptr, *(Package + TEXT(".") + Asset));
	}
	if (Seq)
	{
		Clips.Add(Name, Seq);
	}
	return Seq;
}

bool FBestiaClipSet::Load(const FighterDef& Def, const FBestiaAnimConfig& InConfig)
{
	Code = UTF8_TO_TCHAR(Def.code);
	Config = &InConfig;
	Clips.Reset();
	MissingNames.Reset();
	const FString MeshPackage = FString::Printf(TEXT("/Game/Fighters/%s/SK_%s"), *Code, *Code);
	SkMesh = FPackageName::DoesPackageExist(MeshPackage) ? LoadObject<USkeletalMesh>(nullptr, *(MeshPackage + TEXT(".SK_") + Code)) : nullptr;
	if (!SkMesh)
	{
		return false;
	}
	for (int32 M = 0; M < Def.nmoves; ++M)
	{
		const FString Name = ShortName(Def.moves[M].id);
		if (!LoadClip(Name))
		{
			MissingNames.Add(Name);
		}
	}
	// every clip in the fighter's folder, also those no state names (selection, taunts, extra reactions: M5 has 83)
	{
		TArray<FAssetData> Found;
		IAssetRegistry& Reg = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		const FString AnimPath = FString::Printf(TEXT("/Game/Fighters/%s/Anims"), *Code);
		// in the editor (-game) the registry gathers asynchronously: without the scan clips no state names
		// (the whiff recoveries) were missing from the gallery
		Reg.ScanPathsSynchronous({AnimPath}, false);
		Reg.GetAssetsByPath(FName(*AnimPath), Found, false);
		const FString Prefix = Code + TEXT("_");
		for (const FAssetData& A : Found)
		{
			const FString Name = A.AssetName.ToString();
			if (Name.StartsWith(Prefix))
			{
				LoadClip(Name.Mid(Prefix.Len()));
			}
		}
	}
	for (const auto& Kv : InConfig.States)
	{
		bool bAny = false;
		for (const FString& Name : Kv.Value)
		{
			bAny |= LoadClip(Name) != nullptr;
		}
		if (!bAny)
		{
			MissingNames.Add(Kv.Key.ToString());
		}
	}
	UE_LOG(LogBestiaAnim, Display, TEXT("BestiaAnim %s: mesh %s, %d clips, missing [%s]"), *Code, *SkMesh->GetName(), Clips.Num(), *FString::Join(MissingNames, TEXT(", ")));
	return true;
}

void FBestiaClipSet::Collect(TArray<TObjectPtr<UObject>>& Out) const
{
	if (SkMesh)
	{
		Out.Add(SkMesh);
	}
	for (const auto& Kv : Clips)
	{
		Out.Add(Kv.Value);
	}
}

TArray<FString> FBestiaClipSet::ClipNames() const
{
	TArray<FString> Out;
	Clips.GetKeys(Out);
	Out.Sort();
	return Out;
}

UAnimSequence* FBestiaClipSet::Find(const FString& Name) const
{
	UAnimSequence* const* Have = Clips.Find(Name);
	return Have ? *Have : nullptr;
}

UAnimSequence* FBestiaClipSet::ForKey(FName Key) const
{
	if (const TArray<FString>* Names = Config ? Config->States.Find(Key) : nullptr)
	{
		for (const FString& N : *Names)
		{
			if (UAnimSequence* S = Find(N))
			{
				return S;
			}
		}
	}
	return Find(Key.ToString());
}

UAnimSequence* FBestiaClipSet::ForKeys(std::initializer_list<const TCHAR*> Keys, FName& Key) const
{
	for (const TCHAR* K : Keys)
	{
		if (UAnimSequence* S = ForKey(FName(K)))
		{
			Key = FName(K);
			return S;
		}
	}
	return nullptr;
}

FBestiaClipPick FBestiaClipSet::Pick(const MatchState& S, const GameData& D, int32 I, const FBestiaAnimContext& Ctx) const
{
	const FighterState& F = S.f[I];
	const FighterDef& Def = D.fighters[F.def];
	FBestiaClipPick P;
	enum class ETime : uint8 { Loop, Normalized, Clamp, Last };
	ETime Mode = ETime::Clamp;
	float Frame = static_cast<float>(F.sf);
	FName Key = TEXT("idle");
	auto Normalized = [&](FName K) { Key = K; Mode = ETime::Normalized; };
	TArray<FName, TInlineAllocator<3>> Alt; // fallbacks: M5a clip names first, then the M4 set

	if (Ctx.EndFrames >= 0 && F.health == 0)
	{
		// the loser falls and stays down while the core waits (b002-01)
		Key = TEXT("ko");
		Frame = static_cast<float>(Ctx.EndFrames);
	}
	else if (Ctx.EndFrames >= 0 && Ctx.bWinner && F.state != FS_KO && F.state != FS_DOWN)
	{
		Key = TEXT("win");
		Frame = static_cast<float>(FMath::Max(0, Ctx.EndFrames - 20));
	}
	else if (Ctx.bIntro)
	{
		Key = TEXT("intro");
		Mode = ETime::Loop;
		Frame = static_cast<float>(Ctx.GameFrame);
	}
	else
	{
		switch (F.state)
		{
		case FS_ATTACK:
		case FS_THROWING:
		{
			const MoveDef& M = Def.moves[FMath::Clamp(F.move, 0, Def.nmoves - 1)];
			const FString Short = ShortName(M.id);
			Key = FName(Short);
			Frame = static_cast<float>(F.state == FS_ATTACK ? F.mf - 1 : F.sf);
			P.Instance = S.t - (F.state == FS_ATTACK ? F.mf : F.sf);
			if (F.state == FS_THROWING && M.reaction == RE_THROW)
			{
				// paired throw (M5a): throw_hit from the grab, the victim's thrown plays from the same frame
				Alt = {Key};
				Key = TEXT("throw_hit");
			}
			else if (F.state == FS_ATTACK && !F.connected && F.mf > M.startup + M.active - 1)
			{
				// a move that missed: its whiff recovery from the first recovery frame
				const FName Whiff(*(TEXT("whiff_") + Short));
				if (ForKey(Whiff) || ((M.ctx == CTX_POWER || Short.StartsWith(TEXT("pw_"))) && ForKey(TEXT("whiff_power"))))
				{
					Key = ForKey(Whiff) ? Whiff : FName(TEXT("whiff_power"));
					Frame = static_cast<float>(F.mf - (M.startup + M.active));
					P.Instance = S.t - F.mf + M.startup + M.active;
				}
			}
			break;
		}
		case FS_STAND:
			Mode = ETime::Loop;
			Frame = static_cast<float>(Ctx.GameFrame);
			if (F.held & IN_FORWARD) Key = TEXT("walk_fwd");
			else if (F.held & IN_BACK) { Key = TEXT("walk_back"); }
			else if (F.held & IN_BLOCK) { Key = TEXT("guard"); Alt = {TEXT("block")}; }
			break;
		case FS_CROUCH:
			if (F.held & (IN_BACK | IN_BLOCK)) { Key = TEXT("guard_crouch"); Alt = {TEXT("block_crouch")}; Mode = ETime::Loop; }
			else { Key = TEXT("crouch"); Mode = ETime::Loop; }
			Frame = static_cast<float>(Ctx.GameFrame);
			break;
		case FS_DASH: Normalized(TEXT("dash")); break;
		case FS_BACKDASH: Normalized(TEXT("backdash")); break;
		case FS_SIDESTEP: Normalized(F.sdir == -1 ? FName(TEXT("sidestep_r")) : FName(TEXT("sidestep"))); Alt = {TEXT("sidestep")}; break;
		case FS_JUMP: Key = F.vf > 0 ? FName(TEXT("jump_fwd")) : (F.vf < 0 ? FName(TEXT("jump_back")) : FName(TEXT("jump"))); Alt = {TEXT("jump")}; break;
		case FS_LAND: Normalized(TEXT("land")); break;
		case FS_HITSTUN:
		{
			// zone of the contact and weight of the reaction (M5a); side hits for light mid hits
			const int32 Zone = F.hit_zone;
			if (Zone == HZ_MID && !Ctx.bHeavyHit && F.hit_side != 0)
			{
				Normalized(F.hit_side > 0 ? FName(TEXT("hit_side_l")) : FName(TEXT("hit_side_r")));
				Alt = {TEXT("hit_mid")};
			}
			else if (Zone == HZ_HIGH) { Normalized(Ctx.bHeavyHit ? FName(TEXT("hit_high_heavy")) : FName(TEXT("hit_high"))); Alt = {TEXT("hit_high")}; }
			else if (Zone == HZ_LOW) { Normalized(Ctx.bHeavyHit ? FName(TEXT("hit_low_heavy")) : FName(TEXT("hit_low"))); Alt = {TEXT("hit_low")}; }
			else { Normalized(Ctx.bHeavyHit ? FName(TEXT("hit_mid")) : FName(TEXT("hit_mid_light"))); Alt = {TEXT("hit_mid")}; }
			P.Instance = S.t - F.sf;
			break;
		}
		case FS_BLOCKSTUN:
			Normalized(F.crouch_block ? FName(TEXT("block_crouch")) : FName(TEXT("block")));
			P.Instance = S.t - F.sf;
			break;
		case FS_GUARDBREAK: Normalized(TEXT("guard_break")); Alt = {TEXT("hit_high_heavy"), TEXT("hit_high")}; P.Instance = S.t - F.sf; break;
		case FS_WALL: Normalized(TEXT("wall")); Alt = {TEXT("hit_high_heavy"), TEXT("hit_high")}; P.Instance = S.t - F.sf; break;
		case FS_CRUMPLE: Normalized(F.power_hit ? FName(TEXT("power_victim")) : FName(TEXT("crumple"))); Alt = {TEXT("crumple"), TEXT("knockdown"), TEXT("hit_mid")}; P.Instance = S.t - F.sf; break;
		case FS_THROWN: Normalized(TEXT("thrown")); break;
		case FS_AIR:
			if (F.health == 0) { Key = TEXT("ko"); }
			else if (Ctx.bTrip) { Key = TEXT("trip"); Alt = {TEXT("knockdown"), TEXT("launch")}; }
			else if (F.juggle > 0) { Key = TEXT("hit_air"); Alt = {TEXT("launch")}; }
			else { Key = TEXT("launch"); }
			break;
		case FS_DOWN:
			if (Ctx.GroundHit >= 0 && Ctx.GameFrame - Ctx.GroundHit < 40)
			{
				Key = TEXT("down_hit");
				Frame = static_cast<float>(Ctx.GameFrame - Ctx.GroundHit);
				P.Instance = static_cast<int32>(Ctx.GroundHit);
				Alt = {TEXT("down")};
			}
			else
			{
				Key = F.face_down ? FName(TEXT("fall_face")) : FName(TEXT("down"));
				Alt = {TEXT("down")};
				Mode = ETime::Last;
			}
			break;
		case FS_GETUP: Normalized(F.face_down ? FName(TEXT("getup_face")) : FName(TEXT("getup"))); Alt = {TEXT("getup")}; break;
		case FS_ROLL: Normalized(F.sdir == 1 ? FName(TEXT("getup_roll_fwd")) : FName(TEXT("getup_roll"))); Alt = {TEXT("roll"), TEXT("getup_roll")}; break;
		case FS_RECOVER: Normalized(TEXT("recover")); Alt = {TEXT("throw_break")}; break;
		case FS_KO: Key = F.face_down ? FName(TEXT("ko_face")) : FName(TEXT("ko")); Alt = {TEXT("ko")}; Frame = static_cast<float>(FMath::Max(Ctx.EndFrames, 0)); break;
		default: break;
		}
	}
	UAnimSequence* Clip = ForKey(Key);
	for (int32 A = 0; !Clip && A < Alt.Num(); ++A)
	{
		if ((Clip = ForKey(Alt[A])) != nullptr)
		{
			Key = Alt[A];
		}
	}
	if (!Clip)
	{
		Clip = ForKey(TEXT("idle"));
		Mode = ETime::Loop;
		Frame = static_cast<float>(Ctx.GameFrame);
	}
	if (Clip)
	{
		const float Frames = FMath::Max(1.f, static_cast<float>(Clip->GetNumberOfSampledKeys()));
		switch (Mode)
		{
		case ETime::Loop: Frame = FMath::Fmod(Frame, Frames); break;
		case ETime::Normalized: Frame = F.slen > 0 ? FMath::Clamp(static_cast<float>(F.sf) / F.slen, 0.f, 1.f) * (Frames - 1.f) : Frame; break;
		case ETime::Last: Frame = Frames - 1.f; break;
		default: break;
		}
		if (Mode != ETime::Last && Mode != ETime::Normalized)
		{
			Frame += Ctx.SubFrame;
		}
		P.Frame = FMath::Clamp(Frame, 0.f, Frames - 1.f);
	}
	P.Clip = Clip;
	P.Key = Key;
	return P;
}

void UBestiaAnimInstance::Show(const FBestiaClipPick& Pick, int32 BlendFrames)
{
	if (Pick.Key != CurKey || Pick.Instance != CurInstance)
	{
		if (CurClip)
		{
			PrevClip = CurClip;
			PrevFrame = CurFrame;
			FadeLen = FMath::Max(1, BlendFrames);
			FadeLeft = FadeLen;
		}
		CurKey = Pick.Key;
		CurInstance = Pick.Instance;
	}
	CurClip = Pick.Clip;
	CurFrame = Pick.Frame;
	if (FadeLeft > 0)
	{
		--FadeLeft;
	}
	Alpha = PrevClip ? 1.f - static_cast<float>(FadeLeft) / FadeLen : 1.f;
}

void UBestiaAnimInstance::SetupBend(const TArray<FName>& Bones, const TArray<float>& Weights)
{
	BendBones.Reset();
	BendAxes.Reset();
	BendWeights.Reset();
	const USkeletalMeshComponent* Comp = GetSkelMeshComponent();
	const USkeletalMesh* Mesh = Comp ? Comp->GetSkeletalMeshAsset() : nullptr;
	if (!Mesh)
	{
		return;
	}
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	for (int32 K = 0; K < Bones.Num(); ++K)
	{
		const int32 Index = Ref.FindBoneIndex(Bones[K]);
		if (Index == INDEX_NONE)
		{
			continue;
		}
		// the bone's reference rotation in component space; the mesh faces +Y, so its side axis is X
		FQuat Cs = FQuat::Identity;
		for (int32 B = Index; B != INDEX_NONE; B = Ref.GetParentIndex(B))
		{
			Cs = Ref.GetRefBonePose()[B].GetRotation() * Cs;
		}
		BendBones.Add(Bones[K]);
		BendAxes.Add(Cs.Inverse().RotateVector(FVector(1, 0, 0)).GetSafeNormal());
		BendWeights.Add(Weights.IsValidIndex(K) ? Weights[K] : 0.3f);
	}
}

FAnimInstanceProxy* UBestiaAnimInstance::CreateAnimInstanceProxy()
{
	return new FBestiaAnimProxy(this);
}

void FBestiaAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	const UBestiaAnimInstance* A = CastChecked<UBestiaAnimInstance>(InAnimInstance);
	Cur = A->CurClip;
	Prev = A->Alpha < 1.f ? A->PrevClip.Get() : nullptr;
	CurFrame = A->CurFrame;
	PrevFrame = A->PrevFrame;
	Alpha = A->Alpha;
	BendDeg = A->BendDeg;
	if (BendBones.Num() != A->BendBones.Num())
	{
		BendBones = A->BendBones;
		BendAxes = A->BendAxes;
		BendWeights = A->BendWeights;
	}
}

bool FBestiaAnimProxy::Evaluate(FPoseContext& Output)
{
	if (!Cur)
	{
		Output.ResetToRefPose();
		return true;
	}
	auto Sample = [](UAnimSequence* Seq, float Frame, FPoseContext& Into) {
		FAnimationPoseData Data(Into);
		const double Time = FMath::Clamp(static_cast<double>(Frame) / 60.0, 0.0, static_cast<double>(Seq->GetPlayLength()));
		Seq->GetAnimationPose(Data, FAnimExtractContext(Time, false));
		// the core moves the fighter: the clip's root travel (walk, dash, the jump arc) is dropped so the body stays
		// on the core's spot. The root's turn since the clip's first frame stays (a KO topples the whole body over the
		// root, b002-01), applied on top of the mesh's own root (the import may give it an axis turn).
		if (Into.Pose.GetNumBones() > 0)
		{
			const FCompactPoseBoneIndex Root(0);
			FTransform First;
			Seq->GetBoneTransform(First, FSkeletonPoseBoneIndex(0), FAnimExtractContext(0.0, false), false);
			const FQuat Turn = Into.Pose[Root].GetRotation() * First.GetRotation().Inverse();
			FTransform Out = Into.Pose.GetRefPose(Root);
			Out.SetRotation((Turn * Out.GetRotation()).GetNormalized());
			Into.Pose[Root] = Out;
		}
	};
	Sample(Cur, CurFrame, Output);
	if (Prev && Alpha < 1.f)
	{
		FPoseContext Old(this);
		Sample(Prev, PrevFrame, Old);
		FPoseContext Mixed(this);
		FAnimationPoseData MixedData(Mixed);
		FAnimationRuntime::BlendTwoPosesTogether(FAnimationPoseData(Output), FAnimationPoseData(Old), Alpha, MixedData);
		Output = Mixed;
	}
	// hit bend: the spine gives way the frame the hit lands (plan ch. 1.3), on top of whatever the clip shows
	if (FMath::Abs(BendDeg) > 0.01f)
	{
		const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
		const FReferenceSkeleton& Ref = Bones.GetReferenceSkeleton();
		for (int32 K = 0; K < BendBones.Num(); ++K)
		{
			const int32 MeshIndex = Ref.FindBoneIndex(BendBones[K]);
			if (MeshIndex == INDEX_NONE)
			{
				continue;
			}
			const FCompactPoseBoneIndex C = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
			if (!C.IsValid())
			{
				continue;
			}
			FTransform& T = Output.Pose[C];
			T.SetRotation((T.GetRotation() * FQuat(BendAxes[K], FMath::DegreesToRadians(BendDeg * BendWeights[K]))).GetNormalized());
		}
	}
	return true;
}

// Silhouette sheet in the engine (plan ch. 2.6, M4): every move of every fighter with a mesh, posed by its own clip at
// its first active frame, seen from the side by an orthographic depth capture of only that mesh. Each pair of moves of
// one fighter is compared by overlap (intersection over union of the masks, both aligned on the fighter's root); no
// pair may reach the threshold. Output: <dir>/silhouettes.json, <dir>/<code>_silhouettes.png, marker BESTIA_SIL_OK.
#include "BestiaSession.h"

#include "Animation/AnimSequence.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

using namespace bestia;

DEFINE_LOG_CATEGORY_STATIC(LogBestiaSil, Log, All);

namespace
{
	constexpr int32 SilSize = 192;       // pixels of one silhouette
	constexpr float SilWidthCm = 520.f;  // orthographic view width (a bestie with its tail fits)
	constexpr float SilThreshold = 0.75f;
	const FVector SilOrigin(0.f, 60000.f, 0.f); // far from the arena; only the posed mesh is rendered anyway
}

void ABestiaSession::StartSilhouettes()
{
	const GameData& D = Match.Data();
	for (int32 F = 0; F < D.nfighters; ++F)
	{
		if (!ClipSets.IsValidIndex(F) || !ClipSets[F].Mesh())
		{
			continue;
		}
		for (int32 M = 0; M < D.fighters[F].nmoves; ++M)
		{
			FSilItem It;
			It.Fighter = F;
			It.Move = M;
			SilItems.Add(It);
		}
	}
	SilTarget = NewObject<UTextureRenderTarget2D>(this);
	SilTarget->RenderTargetFormat = RTF_RGBA16f;
	SilTarget->ClearColor = FLinearColor(65000.f, 0.f, 0.f, 0.f);
	SilTarget->InitAutoFormat(SilSize, SilSize);
	SilTarget->UpdateResourceImmediate(true);

	SilBody = NewObject<USkeletalMeshComponent>(this);
	SilBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SilBody->SetupAttachment(RootComponent);
	SilBody->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	SilBody->RegisterComponent();

	SilCapture = NewObject<USceneCaptureComponent2D>(this);
	SilCapture->SetupAttachment(RootComponent);
	SilCapture->ProjectionType = ECameraProjectionMode::Orthographic;
	SilCapture->OrthoWidth = SilWidthCm;
	SilCapture->CaptureSource = SCS_SceneDepth;
	SilCapture->bCaptureEveryFrame = false;
	SilCapture->bCaptureOnMovement = false;
	SilCapture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	SilCapture->ShowOnlyComponents.Add(SilBody);
	SilCapture->TextureTarget = SilTarget;
	SilCapture->RegisterComponent();
	// side view: the fighter faces +X, the camera looks along +Y from 10 m away, centred 1.2 m above the floor
	SilCapture->SetWorldLocationAndRotation(SilOrigin + FVector(0.f, -1000.f, 120.f), FRotator(0.f, 90.f, 0.f));
	SilNext = 0;
	SilWait = 120;
	UE_LOG(LogBestiaSil, Display, TEXT("BestiaSil: %d moves to pose into %s"), SilItems.Num(), *SilDir);
}

/** Captures the move posed last tick, poses the next one. False once every move is captured. */
bool ABestiaSession::TickSilhouettes()
{
	const GameData& D = Match.Data();
	if (SilWait > 0)
	{
		--SilWait;
		return true;
	}
	if (SilNext > 0)
	{
		FSilItem& Prev = SilItems[SilNext - 1];
		SilCapture->CaptureScene();
		TArray<FFloat16Color> Pixels;
		FTextureRenderTargetResource* Res = SilTarget->GameThread_GetRenderTargetResource();
		Prev.Mask.SetNumZeroed(SilSize * SilSize);
		if (Res && Res->ReadFloat16Pixels(Pixels) && Pixels.Num() == SilSize * SilSize)
		{
			for (int32 K = 0; K < Pixels.Num(); ++K)
			{
				Prev.Mask[K] = Pixels[K].R.GetFloat() < 5000.f ? 1 : 0;
			}
		}
	}
	if (SilNext >= SilItems.Num())
	{
		return false;
	}
	const FSilItem& It = SilItems[SilNext++];
	const FBestiaClipSet& Set = ClipSets[It.Fighter];
	const FighterDef& Def = D.fighters[It.Fighter];
	const MoveDef& M = Def.moves[It.Move];
	const FBestiaAnimConfig::FFighter& Fc = AnimConfig.Fighter(UTF8_TO_TCHAR(Def.code));
	if (SilBody->GetSkeletalMeshAsset() != Set.Mesh())
	{
		SilBody->SetSkeletalMesh(Set.Mesh(), true);
		SilBody->SetAnimationMode(EAnimationMode::AnimationBlueprint, false);
		SilBody->SetAnimInstanceClass(UBestiaAnimInstance::StaticClass());
		SilBody->InitAnim(true);
		SilWait = 60; // a new mesh: let it stream in and its shaders compile before the capture
	}
	SilBody->SetWorldLocationAndRotation(SilOrigin + FVector(Fc.ForwardCm, 0.f, 0.f), FRotator(0.f, Fc.YawDeg, 0.f));
	SilBody->SetWorldScale3D(FVector(Fc.Scale));
	FString Id = UTF8_TO_TCHAR(M.id);
	int32 Dot = INDEX_NONE;
	const FString Name = Id.FindChar(TEXT('.'), Dot) ? Id.Mid(Dot + 1) : Id;
	FBestiaClipPick Pick;
	Pick.Clip = Set.Find(Name);
	Pick.Key = FName(Name);
	Pick.Frame = static_cast<float>(M.startup - 1);
	if (UBestiaAnimInstance* Anim = Cast<UBestiaAnimInstance>(SilBody->GetAnimInstance()))
	{
		Anim->Show(Pick, 1);
		Anim->Show(Pick, 1); // no fade from the previous move
		SilBody->TickAnimation(0.f, false);
		SilBody->RefreshBoneTransforms();
	}
	SilWait = FMath::Max(SilWait, 2);
	return true;
}

void ABestiaSession::WriteSilhouettes()
{
	const GameData& D = Match.Data();
	IFileManager::Get().MakeDirectory(*SilDir, true);
	TArray<FString> Fighters;
	bool bOk = SilItems.Num() > 0;
	for (int32 F = 0; F < D.nfighters; ++F)
	{
		TArray<const FSilItem*> Mine;
		for (const FSilItem& It : SilItems)
		{
			if (It.Fighter == F)
			{
				Mine.Add(&It);
			}
		}
		if (Mine.Num() == 0)
		{
			continue;
		}
		const FString Code = UTF8_TO_TCHAR(D.fighters[F].code);
		auto MoveName = [&](const FSilItem* It) { return FString(UTF8_TO_TCHAR(D.fighters[F].moves[It->Move].id)); };
		TArray<FString> Pairs;
		float Max = 0.f;
		FString MaxPair;
		int32 Empty = 0;
		for (int32 A = 0; A < Mine.Num(); ++A)
		{
			int32 Area = 0;
			for (uint8 V : Mine[A]->Mask) Area += V;
			Empty += Area < 50 ? 1 : 0;
			for (int32 B = A + 1; B < Mine.Num(); ++B)
			{
				int32 Inter = 0, Union = 0;
				for (int32 K = 0; K < SilSize * SilSize; ++K)
				{
					const uint8 X = Mine[A]->Mask[K], Y = Mine[B]->Mask[K];
					Inter += X & Y;
					Union += X | Y;
				}
				const float Iou = Union > 0 ? static_cast<float>(Inter) / Union : 1.f;
				if (Iou > Max)
				{
					Max = Iou;
					MaxPair = MoveName(Mine[A]) + TEXT("/") + MoveName(Mine[B]);
				}
				Pairs.Add(FString::Printf(TEXT("{\"a\":\"%s\",\"b\":\"%s\",\"iou\":%.3f}"), *MoveName(Mine[A]), *MoveName(Mine[B]), Iou));
			}
		}
		const bool bFighterOk = Max < SilThreshold && Empty == 0;
		bOk &= bFighterOk;
		Fighters.Add(FString::Printf(TEXT("{\"fighter\":\"%s\",\"moves\":%d,\"empty\":%d,\"max_iou\":%.3f,\"max_pair\":\"%s\",\"ok\":%s,\"pairs\":[%s]}"), *Code, Mine.Num(), Empty, Max,
			*MaxPair, bFighterOk ? TEXT("true") : TEXT("false"), *FString::Join(Pairs, TEXT(","))));
		UE_LOG(LogBestiaSil, Display, TEXT("BestiaSil %s: %d moves, max overlap %.3f (%s), threshold %.2f, empty %d"), *Code, Mine.Num(), Max, *MaxPair, SilThreshold, Empty);

		// the sheet: a row of black silhouettes on white, 4 per row
		const int32 Cols = 4, Rows = (Mine.Num() + Cols - 1) / Cols;
		const int32 W = Cols * SilSize, H = Rows * SilSize;
		TArray64<FColor> Image;
		Image.Init(FColor::White, int64(W) * H);
		for (int32 N = 0; N < Mine.Num(); ++N)
		{
			const int32 Ox = (N % Cols) * SilSize, Oy = (N / Cols) * SilSize;
			for (int32 Y = 0; Y < SilSize; ++Y)
			{
				for (int32 X = 0; X < SilSize; ++X)
				{
					const bool bEdge = X == 0 || Y == 0;
					Image[int64(Oy + Y) * W + Ox + X] = Mine[N]->Mask[Y * SilSize + X] ? FColor::Black : (bEdge ? FColor(200, 200, 200) : FColor::White);
				}
			}
		}
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(W, H, Image, Png);
		FFileHelper::SaveArrayToFile(Png, *(SilDir / Code + TEXT("_silhouettes.png")));
	}
	const FString Json = FString::Printf(TEXT("{\"threshold\":%.2f,\"size\":%d,\"ok\":%s,\"fighters\":[%s]}\n"), SilThreshold, SilSize, bOk ? TEXT("true") : TEXT("false"),
		*FString::Join(Fighters, TEXT(",")));
	FFileHelper::SaveStringToFile(Json, *(SilDir / TEXT("silhouettes.json")));
	UE_LOG(LogBestiaSil, Display, TEXT("%s %s"), bOk ? TEXT("BESTIA_SIL_OK") : TEXT("BESTIA_SIL_FAILED"), *SilDir);
}

#include "BestiaSession.h"

#include "Async/Async.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "CanvasItem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "DrawDebugHelpers.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "RenderTimer.h"
#include "DynamicRHI.h"
#include "UObject/ConstructorHelpers.h"
#include "UnrealClient.h"

#include "BestiaInput.h"

DEFINE_LOG_CATEGORY_STATIC(LogBestiaSession, Log, All);

using namespace bestia;

namespace
{
	constexpr double Step60 = 1.0 / 60.0;
	constexpr int32 IntroLength = 50;
	constexpr int32 ResultHold = 90; // frames the result shows before a button leaves it
	const TCHAR* const AiNames[] = {TEXT("easy"), TEXT("medium"), TEXT("hard")};
	const TCHAR* const DummyNames[] = {TEXT("stand"), TEXT("crouch"), TEXT("block"), TEXT("crouch block"), TEXT("jump"), TEXT("CPU medium")};
	constexpr int32 DummyCount = UE_ARRAY_COUNT(DummyNames);

	FLinearColor BaseColor(int32 I) { return I == 0 ? FLinearColor(0.42f, 0.47f, 0.58f) : FLinearColor(0.62f, 0.47f, 0.40f); }

	FTransform CapsuleCylinder(const FBestiaSeg& S)
	{
		const FVector D = S.B - S.A;
		const float Len = FMath::Max(D.Size(), 0.1f);
		const FQuat Q = FRotationMatrix::MakeFromZ(D.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)).ToQuat();
		return FTransform(Q, (S.A + S.B) * 0.5, FVector(S.R / 50.f, S.R / 50.f, Len / 100.f));
	}

	FString Json(const FString& S) { return S.ReplaceCharWithEscapedChar(); }

	double Percentile(TArray<double> V, double P)
	{
		if (V.Num() == 0)
		{
			return 0.0;
		}
		V.Sort();
		const int32 I = FMath::Clamp(FMath::CeilToInt(P * V.Num()) - 1, 0, V.Num() - 1);
		return V[I];
	}
}

ABestiaSession::ABestiaSession()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cyl(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sph(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cub(TEXT("/Engine/BasicShapes/Cube.Cube"));
	CubeMesh = Cub.Object;
	CylinderMesh = Cyl.Object;
	SphereMesh = Sph.Object;
	ShapeMaterial = Mat.Object;
}

ABestiaSession* ABestiaSession::Find(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	TActorIterator<ABestiaSession> It(const_cast<UWorld*>(World));
	return It ? *It : nullptr;
}

void ABestiaSession::BeginPlay()
{
	Super::BeginPlay();
	FBestiaInput::Install();
	FString Error;
	if (!Match.LoadData(Error))
	{
		UE_LOG(LogBestiaSession, Error, TEXT("Bestia data: %s"), *Error);
		Message = TEXT("DATA ERROR: ") + Error;
		MessageFrames = 100000;
		return;
	}
	LoadRigs();
	LoadAnimAndSounds();
	CreateVisuals();
	SetupCamera();
	// Mia on the left, Bestie on the right unless the command line says otherwise
	SelFighter[0] = FMath::Max(0, Match.Data().fighter("mia"));
	SelFighter[1] = FMath::Max(0, Match.Data().fighter("bestie"));
	ParseCommandLine();
	if (FParse::Value(FCommandLine::Get(), TEXT("BestiaSilhouettes="), SilDir) && !SilDir.IsEmpty())
	{
		StartSilhouettes();
	}
	Event(TEXT("begin"), FString::Printf(TEXT("\"mode\":%d"), static_cast<int32>(Mode)));
}

void ABestiaSession::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ShotHandle.IsValid())
	{
		UGameViewportClient::OnScreenshotCaptured().Remove(ShotHandle);
	}
	const double Until = FPlatformTime::Seconds() + 30.0;
	while (PendingWrites.Load() > 0 && FPlatformTime::Seconds() < Until)
	{
		FPlatformProcess::Sleep(0.01f);
	}
	FlushEvents();
	if (!PerfPath.IsEmpty() && FrameMs.Num() > 0)
	{
		WritePerf();
	}
	Super::EndPlay(Reason);
}

void ABestiaSession::LoadRigs()
{
	const GameData& D = Match.Data();
	Rigs.SetNum(D.nfighters);
	for (int32 F = 0; F < D.nfighters; ++F)
	{
		FString Text, Error;
		const FString Path = FPaths::ProjectDir() / TEXT("Data/skeleton") / FString(UTF8_TO_TCHAR(D.fighters[F].code)) + TEXT(".json");
		if (!FFileHelper::LoadFileToString(Text, *Path) || !Rigs[F].Load(Text, Error, &D.fighters[F]))
		{
			UE_LOG(LogBestiaSession, Error, TEXT("skeleton %s: %s"), *Path, *Error);
		}
	}
}

void ABestiaSession::CreateVisuals()
{
	for (int32 I = 0; I < 2; ++I)
	{
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(ShapeMaterial, this);
		Mid->SetVectorParameterValue(TEXT("Color"), BaseColor(I));
		FighterMaterials.Add(Mid);
		for (int32 Kind = 0; Kind < 2; ++Kind)
		{
			UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
			C->SetStaticMesh(Kind == 0 ? CylinderMesh : SphereMesh);
			C->SetMaterial(0, Mid);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetMobility(EComponentMobility::Movable);
			C->SetupAttachment(RootComponent);
			C->RegisterComponent();
			(Kind == 0 ? Cylinders : Spheres).Add(C);
		}
		USkeletalMeshComponent* Body = NewObject<USkeletalMeshComponent>(this);
		Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Body->SetupAttachment(RootComponent);
		Body->SetVisibility(false);
		Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Body->RegisterComponent();
		Bodies.Add(Body);
	}
	// hit effects: unlit glowing material from ue levels, the basic shape material when the map is older
	UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Glow.M_Glow"));
	const FLinearColor KindColor[3] = {FLinearColor(6.f, 3.2f, 0.8f), FLinearColor(8.f, 6.5f, 0.6f), FLinearColor(0.6f, 2.2f, 8.f)};
	for (int32 Kind = 0; Kind < 3; ++Kind)
	{
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Glow ? Glow : ShapeMaterial.Get(), this);
		Mid->SetVectorParameterValue(TEXT("Color"), KindColor[Kind]);
		for (int32 Shape = 0; Shape < 2; ++Shape)
		{
			UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
			C->SetStaticMesh(Shape == 0 ? CubeMesh : SphereMesh);
			C->SetMaterial(0, Mid);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetMobility(EComponentMobility::Movable);
			C->SetCastShadow(false);
			C->SetupAttachment(RootComponent);
			C->RegisterComponent();
			(Shape == 0 ? SparkMeshes : FlashMeshes).Add(C);
		}
	}
}

void ABestiaSession::LoadAnimAndSounds()
{
	const GameData& D = Match.Data();
	FString Text, Error;
	const FString Path = FPaths::ProjectDir() / TEXT("Data/anim/clips.json");
	if (!FFileHelper::LoadFileToString(Text, *Path) || !AnimConfig.Parse(Text, Error))
	{
		UE_LOG(LogBestiaSession, Warning, TEXT("anim config %s: %s"), *Path, *Error);
	}
	ClipSets.SetNum(D.nfighters);
	for (int32 F = 0; F < D.nfighters; ++F)
	{
		ClipSets[F].Load(D.fighters[F], AnimConfig);
		ClipSets[F].Collect(AnimAssets);
	}
	int32 Loaded = 0;
	for (const auto& Kv : AnimConfig.Sounds)
	{
		FBestiaSoundList& L = Sounds.Add(Kv.Key);
		for (const FString& Name : Kv.Value)
		{
			const FString Package = TEXT("/Game/Audio/") + Name;
			if (FPackageName::DoesPackageExist(Package))
			{
				if (USoundBase* Snd = LoadObject<USoundBase>(nullptr, *(Package + TEXT(".") + Name)))
				{
					L.List.Add(Snd);
					++Loaded;
				}
			}
		}
	}
	UE_LOG(LogBestiaSession, Display, TEXT("BestiaAudio: %d sounds for %d events"), Loaded, AnimConfig.Sounds.Num());
}

bool ABestiaSession::HasMesh(int32 Side) const
{
	const int32 Def = Match.State.f[Side].def;
	return ClipSets.IsValidIndex(Def) && ClipSets[Def].Mesh() != nullptr && Bodies.IsValidIndex(Side);
}

void ABestiaSession::PlaySound(FName Ev, float Volume)
{
	const FBestiaSoundList* L = Sounds.Find(Ev);
	if (!L || L->List.Num() == 0 || bPaused)
	{
		return;
	}
	USoundBase* Snd = L->List[SoundPick++ % L->List.Num()];
	UGameplayStatics::PlaySound2D(this, Snd, Volume, 0.95f + 0.1f * ((SoundPick * 7) % 5) / 4.f);
}

FVector ABestiaSession::StrikePoint(int32 Att) const
{
	const GameData& D = Match.Data();
	const FighterState& A = Match.State.f[Att];
	const FighterState& V = Match.State.f[1 - Att];
	const FighterDef& FD = D.fighters[A.def];
	if (A.move >= 0 && A.move < FD.nmoves && FD.moves[A.move].nhit > 0)
	{
		const MoveDef& M = FD.moves[A.move];
		const HitDef& H = M.hit[0];
		const Local P = FD.pose[M.ctx][H.bone];
		return FBestiaRig::LocalToWorld(A, P.f + H.len, P.u, P.s);
	}
	// throws and anything without a capsule: between the two, at chest height
	return (FBestiaRig::SimToWorld(A.x, A.y, A.z) + FBestiaRig::SimToWorld(V.x, V.y, V.z)) * 0.5 + FVector(0, 0, 110);
}

void ABestiaSession::SpawnHit(const FVector& At, int32 Kind, float Strength)
{
	const int32 N = Kind == 2 ? 6 : FMath::RoundToInt(10 * Strength);
	for (int32 K = 0; K < N; ++K)
	{
		// deterministic spray (visual only): a golden-angle spiral around a random-free axis
		const float A = K * 2.39996f + GameFrame * 0.7f;
		const float Up = FMath::Fmod(K * 0.618f, 1.f) * 2.f - 0.6f;
		FSpark Sp;
		Sp.Pos = At;
		Sp.Vel = FVector(FMath::Cos(A), FMath::Sin(A), Up).GetSafeNormal() * (5.f + 5.f * Strength) * (0.6f + 0.4f * FMath::Fmod(K * 0.37f, 1.f));
		Sp.MaxLife = Sp.Life = 10 + K % 6;
		Sp.Kind = Kind;
		Sp.Size = 0.6f + 0.6f * Strength;
		Sparks.Add(Sp);
	}
	FSpark Fl;
	Fl.Pos = At;
	Fl.Vel = FVector::ZeroVector;
	Fl.bFlash = true;
	Fl.MaxLife = Fl.Life = 8;
	Fl.Kind = Kind;
	Fl.Size = 0.1f + 0.1f * Strength;
	Sparks.Add(Fl);
	if (Sparks.Num() > 256)
	{
		Sparks.RemoveAt(0, Sparks.Num() - 256);
	}
}

void ABestiaSession::UpdateSparks()
{
	TArray<FTransform> Cubes[3], Balls[3];
	for (int32 K = Sparks.Num() - 1; K >= 0; --K)
	{
		FSpark& Sp = Sparks[K];
		if (!bPaused)
		{
			Sp.Pos += Sp.Vel;
			Sp.Vel = Sp.Vel * 0.86f + FVector(0, 0, -0.35f);
			--Sp.Life;
		}
		if (Sp.Life <= 0)
		{
			Sparks.RemoveAtSwap(K);
			continue;
		}
		const float T = static_cast<float>(Sp.Life) / Sp.MaxLife;
		if (Sp.bFlash)
		{
			Balls[Sp.Kind].Add(FTransform(FQuat::Identity, Sp.Pos, FVector(Sp.Size * (0.6f + 1.4f * (1.f - T)))));
		}
		else
		{
			const FQuat Q = FRotationMatrix::MakeFromZ(Sp.Vel.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)).ToQuat();
			Cubes[Sp.Kind].Add(FTransform(Q, Sp.Pos, FVector(0.025f, 0.025f, 0.05f + 0.12f * T) * Sp.Size));
		}
	}
	for (int32 Kind = 0; Kind < 3 && Kind < SparkMeshes.Num(); ++Kind)
	{
		for (int32 Shape = 0; Shape < 2; ++Shape)
		{
			UInstancedStaticMeshComponent* C = Shape == 0 ? SparkMeshes[Kind] : FlashMeshes[Kind];
			const TArray<FTransform>& X = Shape == 0 ? Cubes[Kind] : Balls[Kind];
			if (C->GetInstanceCount() != X.Num())
			{
				C->ClearInstances();
				if (X.Num() > 0)
				{
					C->AddInstances(X, false, true);
				}
			}
			else if (X.Num() > 0)
			{
				C->BatchUpdateInstancesTransforms(0, X, true, true, true);
			}
		}
	}
}

void ABestiaSession::AudioVisualEvents(const MatchState& Before)
{
	const MatchState& S = Match.State;
	const GameData& D = Match.Data();
	for (int32 I = 0; I < 2; ++I)
	{
		const FighterState& F = S.f[I];
		const FighterState& A = S.f[1 - I];
		const FString Code = UTF8_TO_TCHAR(D.fighters[F.def].code);
		const FighterDef& AD = D.fighters[A.def];
		const bool bHeavy = A.move >= 0 && A.move < AD.nmoves && AD.moves[A.move].damage >= 15;
		if (F.event == EV_HIT || F.event == EV_COUNTER || F.event == EV_LAUNCH)
		{
			if (A.move >= 0 && A.move < AD.nmoves)
			{
				AnimCtx[I].HitLevel = AD.moves[A.move].level;
			}
			const bool bCounter = F.event == EV_COUNTER;
			SpawnHit(StrikePoint(1 - I), bCounter ? 1 : 0, bCounter || F.event == EV_LAUNCH ? 1.6f : (bHeavy ? 1.2f : 0.8f));
			PlaySound(bCounter ? FName(TEXT("counter")) : (bHeavy ? FName(TEXT("hit_heavy")) : FName(TEXT("hit_light"))));
			PlaySound(FName(*(TEXT("hurt_") + Code)), 0.7f);
		}
		else if (F.event == EV_BLOCK)
		{
			SpawnHit(StrikePoint(1 - I), 2, 0.7f);
			PlaySound(TEXT("block"));
		}
		else if (F.event == EV_THROWN)
		{
			PlaySound(TEXT("throw"));
		}
		// a new move: its swing, and now and then a voice
		const FighterState& B = Before.f[I];
		const FighterDef& FD = D.fighters[F.def];
		if ((F.state == FS_ATTACK || F.state == FS_THROWING) && (B.move != F.move || (F.state == FS_ATTACK && F.mf < B.mf) || (B.state != FS_ATTACK && B.state != FS_THROWING)) && F.move >= 0 && F.move < FD.nmoves)
		{
			const MoveDef& M = FD.moves[F.move];
			const FName* Ev = AnimConfig.MoveSounds.Find(UTF8_TO_TCHAR(M.id));
			PlaySound(M.damage >= 15 ? FName(TEXT("whoosh_heavy")) : FName(TEXT("whoosh_light")), 0.6f);
			if (Ev)
			{
				PlaySound(*Ev, 0.8f);
			}
			if ((S.t / 7 + I) % 3 == 0)
			{
				PlaySound(FName(*(TEXT("attack_") + Code)), 0.6f);
			}
		}
		// footsteps on the walk cycle
		if (F.state == FS_STAND && (F.held & (IN_FORWARD | IN_BACK)))
		{
			if (++StepPhase[I] % 20 == 1)
			{
				PlaySound(FName(*(TEXT("step_") + Code)), 0.35f);
			}
		}
		else
		{
			StepPhase[I] = 0;
		}
	}
	if (Before.pause == 0 && S.pause > 0 && (S.f[0].health == 0 || S.f[1].health == 0))
	{
		PlaySound(TEXT("ko"));
	}
}

void ABestiaSession::SetupCamera()
{
	FActorSpawnParameters P;
	P.Owner = this;
	Camera = GetWorld()->SpawnActor<ACameraActor>(FVector(0, -600, 200), FRotator::ZeroRotator, P);
	Camera->GetCameraComponent()->SetFieldOfView(50.f);
	Camera->GetCameraComponent()->bConstrainAspectRatio = false;
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->SetViewTarget(Camera);
	}
}

void ABestiaSession::ParseCommandLine()
{
	const TCHAR* Cmd = FCommandLine::Get();
	const GameData& D = Match.Data();
	FString Value;
	if (FParse::Value(Cmd, TEXT("BestiaP1="), Value) && D.fighter(TCHAR_TO_UTF8(*Value)) >= 0)
	{
		SelFighter[0] = D.fighter(TCHAR_TO_UTF8(*Value));
	}
	if (FParse::Value(Cmd, TEXT("BestiaP2="), Value) && D.fighter(TCHAR_TO_UTF8(*Value)) >= 0)
	{
		SelFighter[1] = D.fighter(TCHAR_TO_UTF8(*Value));
	}
	if (FParse::Value(Cmd, TEXT("BestiaAI="), Value))
	{
		for (int32 K = 0; K < 3; ++K)
		{
			SelAi = Value == AiNames[K] ? K : SelAi;
		}
	}
	uint64 Seed = 0;
	if (FParse::Value(Cmd, TEXT("BestiaSeed="), Seed) && Seed > 0)
	{
		Match.Seed = Seed;
	}
	bFixedStep = FParse::Param(Cmd, TEXT("BestiaFixedStep"));
	bAutoQuitOnMatchEnd = FParse::Param(Cmd, TEXT("BestiaQuitOnMatchEnd"));
	int64 Frames = 0;
	if (FParse::Value(Cmd, TEXT("BestiaFrames="), Frames) && Frames > 0)
	{
		QuitAtFrame = Frames;
	}
	FParse::Value(Cmd, TEXT("BestiaEvents="), EventsPath);
	FParse::Value(Cmd, TEXT("BestiaRecord="), RecordDir);
	FParse::Value(Cmd, TEXT("BestiaPerf="), PerfPath);
	FString ScriptPath;
	if (FParse::Value(Cmd, TEXT("BestiaScript="), ScriptPath))
	{
		TArray<FString> Lines;
		if (!FFileHelper::LoadFileToStringArray(Lines, *ScriptPath))
		{
			UE_LOG(LogBestiaSession, Error, TEXT("BestiaScript: cannot read %s"), *ScriptPath);
		}
		for (const FString& Raw : Lines)
		{
			FString Line = Raw;
			Line.Split(TEXT("#"), &Line, nullptr);
			TArray<FString> F;
			Line.TrimStartAndEnd().ParseIntoArrayWS(F);
			if (F.Num() < 2)
			{
				continue;
			}
			FScriptLine S;
			S.Frame = FCString::Atoi64(*F[0]);
			S.Op = F[1].ToLower();
			for (int32 K = 2; K < F.Num(); ++K)
			{
				S.Arg += (K > 2 ? TEXT(" ") : TEXT("")) + F[K];
			}
			Script.Add(S);
		}
		Script.StableSort([](const FScriptLine& A, const FScriptLine& B) { return A.Frame < B.Frame; });
		bFixedStep = true; // a script counts frames: one sim step per frame makes it repeatable
		UE_LOG(LogBestiaSession, Display, TEXT("BestiaScript: %d lines from %s"), Script.Num(), *ScriptPath);
	}
	if (!RecordDir.IsEmpty())
	{
		bFixedStep = true;
		IFileManager::Get().MakeDirectory(*RecordDir, true);
	}
	if (bFixedStep)
	{
		FApp::SetUseFixedTimeStep(true);
		FApp::SetFixedDeltaTime(Step60);
	}
	if (!PerfPath.IsEmpty())
	{
		// measure what the machine can do, not the frame cap
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS"))) V->Set(0);
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VSync"))) V->Set(0);
		GEngine->bSmoothFrameRate = false;
	}
	ShotHandle = UGameViewportClient::OnScreenshotCaptured().AddUObject(this, &ABestiaSession::OnShot);

	FString ModeName = TEXT("title");
	FParse::Value(Cmd, TEXT("BestiaMode="), ModeName);
	ModeName = ModeName.ToLower();
	FString ReplayPath;
	if (ModeName == TEXT("replay") && FParse::Value(Cmd, TEXT("BestiaReplay="), ReplayPath))
	{
		FString Error;
		if (!LoadReplayFile(ReplayPath, Error))
		{
			UE_LOG(LogBestiaSession, Error, TEXT("BESTIA_REPLAY failed: %s"), *Error);
			Phase = EBestiaPhase::Title;
		}
	}
	else if (ModeName == TEXT("vs"))
	{
		StartFight(EBestiaMode::VsCpu);
	}
	else if (ModeName == TEXT("versus"))
	{
		StartFight(EBestiaMode::Versus);
	}
	else if (ModeName == TEXT("training"))
	{
		StartFight(EBestiaMode::Training);
	}
	else if (ModeName == TEXT("demo"))
	{
		StartFight(EBestiaMode::Demo);
	}
	else
	{
		Phase = EBestiaPhase::Title;
		MenuIndex = 0;
		// the title runs an attract match behind the menu
		Match.Who[0] = Match.Who[1] = EBestiaSide::Ai;
		Match.Start(SelFighter[0], SelFighter[1], Match.Seed);
		Match.SetSide(0, EBestiaSide::Ai, CK_AI, Match.Data().ai_level("medium"));
		Match.SetSide(1, EBestiaSide::Ai, CK_AI, Match.Data().ai_level("medium"));
	}
}

void ABestiaSession::StartFight(EBestiaMode InMode)
{
	Mode = InMode;
	Phase = EBestiaPhase::Fight;
	bPaused = false;
	const GameData& D = Match.Data();
	const int32 Ai = D.ai_level(TCHAR_TO_UTF8(AiNames[SelAi]));
	if (Mode == EBestiaMode::Demo && DemoCount > 0)
	{
		Match.Seed += 1;
		SelFighter[0] = (SelFighter[0] + DemoCount) % FMath::Max(1, D.nfighters);
		SelFighter[1] = (SelFighter[0] + 1) % FMath::Max(1, D.nfighters);
	}
	Match.Start(SelFighter[0], SelFighter[1], Match.Seed);
	switch (Mode)
	{
	case EBestiaMode::VsCpu:
		Match.SetSide(0, EBestiaSide::Human);
		Match.SetSide(1, EBestiaSide::Ai, CK_AI, Ai);
		break;
	case EBestiaMode::Versus:
		Match.SetSide(0, EBestiaSide::Human);
		Match.SetSide(1, EBestiaSide::Human);
		break;
	case EBestiaMode::Training:
		Match.SetSide(0, EBestiaSide::Human);
		Match.SetSide(1, EBestiaSide::Dummy);
		bShowCapsules = true;
		bShowFrameData = true;
		break;
	default:
		Match.SetSide(0, EBestiaSide::Ai, CK_AI, D.ai_level(Mode == EBestiaMode::Demo ? "hard" : "medium"));
		Match.SetSide(1, EBestiaSide::Ai, CK_AI, D.ai_level("medium"));
		break;
	}
	if (FBestiaInput* In = FBestiaInput::Get())
	{
		In->bPreferPadForP2 = Mode == EBestiaMode::Versus;
	}
	IntroFrames = IntroLength;
	LastRound = 1;
	LastWinner = -1;
	Message = TEXT("ROUND 1");
	MessageFrames = IntroLength;
	RigMem[0] = RigMem[1] = FBestiaRigMemory();
	Event(TEXT("fight"), FString::Printf(TEXT("\"mode\":%d,\"p1\":\"%s\",\"p2\":\"%s\",\"ai\":\"%s\",\"seed\":%llu"), static_cast<int32>(Mode),
		UTF8_TO_TCHAR(D.fighters[SelFighter[0]].code), UTF8_TO_TCHAR(D.fighters[SelFighter[1]].code), AiNames[SelAi],
		static_cast<unsigned long long>(Match.Seed)));
}

bool ABestiaSession::LoadReplayFile(const FString& Path, FString& Error)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		Error = TEXT("cannot read ") + Path;
		return false;
	}
	if (!Match.StartReplay(Text, Error))
	{
		return false;
	}
	Mode = EBestiaMode::Replay;
	Phase = EBestiaPhase::Fight;
	bPaused = false;
	IntroFrames = 0;
	LastRound = 1;
	LastWinner = -1;
	RigMem[0] = RigMem[1] = FBestiaRigMemory();
	Event(TEXT("replay"), FString::Printf(TEXT("\"file\":\"%s\",\"frames\":%d"), *Json(Path), Match.ReplayFrames()));
	return true;
}

bool ABestiaSession::ReloadData(FString& Error)
{
	if (!Match.LoadData(Error))
	{
		return false;
	}
	LoadRigs();
	StartFight(Mode == EBestiaMode::Replay ? EBestiaMode::Demo : Mode);
	return true;
}

void ABestiaSession::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Match.HasData())
	{
		return;
	}
	if (SilNext >= 0 && !TickSilhouettes())
	{
		WriteSilhouettes();
		SilNext = -1;
		bQuitRequested = true;
	}
	RunScript();
	FBestiaInput* In = FBestiaInput::Get();
	if (In)
	{
		In->BeginFrame();
	}
	const int64 FramesBefore = Match.Frames;
	if (Phase == EBestiaPhase::Fight)
	{
		TickFight(DeltaSeconds);
	}
	else
	{
		TickMenus();
		if (In)
		{
			In->ConsumeLatches();
		}
	}
	if (Match.Frames != FramesBefore || !RigMem[0].bInit || HasMesh(0) || HasMesh(1))
	{
		UpdatePuppets();
	}
	UpdateCamera(DeltaSeconds);
	UpdateColors();
	UpdateSparks();
	if (bShowCapsules && Phase == EBestiaPhase::Fight)
	{
		DrawCapsules();
	}
	if (!RecordDir.IsEmpty() && Phase == EBestiaPhase::Fight)
	{
		CaptureShot(FString::Printf(TEXT("%s/frame_%05lld.jpg"), *RecordDir, RecordedFrames++));
	}
	RecordFrameTimes();
	if (MessageFrames > 0)
	{
		--MessageFrames;
	}
	if (GameFrame % 60 == 0 && Phase == EBestiaPhase::Fight)
	{
		const MatchState& S = Match.State;
		Event(TEXT("state"), FString::Printf(TEXT("\"round\":%d,\"timer\":%d,\"hp\":[%d,%d],\"wins\":[%d,%d],\"st\":[\"%s\",\"%s\"],\"x\":[%d,%d],\"z\":[%d,%d],\"paused\":%s"),
			S.round, FMath::Max(0, (ROUND_FRAMES - S.round_t + 59) / 60), S.f[0].health, S.f[1].health, S.f[0].wins, S.f[1].wins,
			UTF8_TO_TCHAR(state_name(S.f[0].state)), UTF8_TO_TCHAR(state_name(S.f[1].state)), S.f[0].x, S.f[1].x, S.f[0].z, S.f[1].z,
			bPaused ? TEXT("true") : TEXT("false")));
	}
	++GameFrame;
	if ((QuitAtFrame > 0 && GameFrame >= QuitAtFrame) || bQuitRequested)
	{
		Quit();
	}
}

void ABestiaSession::RunScript()
{
	FBestiaInput* In = FBestiaInput::Get();
	for (int32 K = PendingUps.Num() - 1; K >= 0; --K)
	{
		if (PendingUps[K].Frame <= GameFrame)
		{
			if (In)
			{
				In->SetKey(PendingUps[K].Key, false);
			}
			PendingUps.RemoveAt(K);
		}
	}
	while (ScriptPos < Script.Num() && Script[ScriptPos].Frame <= GameFrame)
	{
		const FScriptLine& L = Script[ScriptPos++];
		TArray<FString> A;
		L.Arg.ParseIntoArrayWS(A);
		if (L.Op == TEXT("shot"))
		{
			const FString Name = A.Num() > 0 ? A[0] : FString::Printf(TEXT("shot_%05lld"), GameFrame);
			FString Dir = FPaths::GetPath(EventsPath);
			if (Dir.IsEmpty())
			{
				Dir = FPaths::ProjectSavedDir() / TEXT("Shots");
			}
			CaptureShot(Dir / Name + TEXT(".png"));
			continue;
		}
		if (L.Op == TEXT("quit"))
		{
			bQuitRequested = true;
			continue;
		}
		if (A.Num() == 0 || !In)
		{
			continue;
		}
		const FKey Key{FName(*A[0])};
		if (!Key.IsValid())
		{
			UE_LOG(LogBestiaSession, Warning, TEXT("BestiaScript: unknown key %s at frame %lld"), *A[0], L.Frame);
			continue;
		}
		const int32 Device = Key.IsGamepadKey() ? (A.Num() > 2 ? FCString::Atoi(*A[2]) : 0) : -1;
		if (L.Op == TEXT("down"))
		{
			In->SetKey(Key, true, Device);
		}
		else if (L.Op == TEXT("up"))
		{
			In->SetKey(Key, false, Device);
		}
		else if (L.Op == TEXT("tap") || L.Op == TEXT("hold"))
		{
			In->SetKey(Key, true, Device);
			const int32 Len = L.Op == TEXT("hold") && A.Num() > 1 ? FMath::Max(1, FCString::Atoi(*A[1])) : 3;
			PendingUps.Add({GameFrame + Len, Key});
		}
	}
}

void ABestiaSession::TickMenus()
{
	FBestiaInput* In = FBestiaInput::Get();
	if (!In)
	{
		return;
	}
	// attract match behind the title and the select screen
	if (Phase != EBestiaPhase::Result)
	{
		if (Match.IsOver() || Match.Who[0] != EBestiaSide::Ai)
		{
			Match.Seed += 1;
			Match.Start(SelFighter[0], SelFighter[1], Match.Seed);
			Match.SetSide(0, EBestiaSide::Ai, CK_AI, Match.Data().ai_level("medium"));
			Match.SetSide(1, EBestiaSide::Ai, CK_AI, Match.Data().ai_level("medium"));
			RigMem[0] = RigMem[1] = FBestiaRigMemory();
		}
		Match.Step(0, 0);
	}
	const bool Up = In->PressedAny(EBestiaAction::Up), Down = In->PressedAny(EBestiaAction::Down);
	const bool Left = In->PressedAny(EBestiaAction::Left), Right = In->PressedAny(EBestiaAction::Right);
	const bool Ok = In->PressedAny(EBestiaAction::Confirm), Back = In->PressedAny(EBestiaAction::Back);
	auto Nav = [&](int32 Count) { MenuIndex = (MenuIndex + (Down ? 1 : 0) - (Up ? 1 : 0) + Count) % Count; };
	const int32 NF = FMath::Max(1, Match.Data().nfighters);
	switch (Phase)
	{
	case EBestiaPhase::Title:
		Nav(5);
		if (Ok)
		{
			Event(TEXT("menu"), FString::Printf(TEXT("\"screen\":\"title\",\"item\":%d"), MenuIndex));
			switch (MenuIndex)
			{
			case 0: Mode = EBestiaMode::VsCpu; Phase = EBestiaPhase::Select; MenuIndex = 0; break;
			case 1: Mode = EBestiaMode::Versus; Phase = EBestiaPhase::Select; MenuIndex = 0; break;
			case 2: Mode = EBestiaMode::Training; Phase = EBestiaPhase::Select; MenuIndex = 0; break;
			case 3: DemoCount = 0; StartFight(EBestiaMode::Demo); break;
			default: bQuitRequested = true; break;
			}
		}
		break;
	case EBestiaPhase::Select:
	{
		const int32 Rows = 4;
		Nav(Rows);
		if ((Left || Right) && MenuIndex < 2)
		{
			SelFighter[MenuIndex] = (SelFighter[MenuIndex] + (Right ? 1 : NF - 1)) % NF;
		}
		if ((Left || Right) && MenuIndex == 2)
		{
			SelAi = (SelAi + (Right ? 1 : 2)) % 3;
		}
		if (Ok && MenuIndex == 3)
		{
			StartFight(Mode);
		}
		else if (Ok)
		{
			MenuIndex = FMath::Min(MenuIndex + 1, 3);
		}
		if (Back)
		{
			Phase = EBestiaPhase::Title;
			MenuIndex = 0;
		}
		break;
	}
	case EBestiaPhase::Result:
		++ResultFrames;
		if (Mode == EBestiaMode::Demo && ResultFrames > 180)
		{
			++DemoCount;
			StartFight(EBestiaMode::Demo);
			break;
		}
		Nav(3);
		// the result stays readable: a button mashed in the fight must not skip it (b001-08)
		if (Ok && ResultFrames > ResultHold)
		{
			switch (MenuIndex)
			{
			case 0: StartFight(Mode == EBestiaMode::Replay ? EBestiaMode::Demo : Mode); break;
			case 1: Phase = EBestiaPhase::Select; MenuIndex = 0; break;
			default: Phase = EBestiaPhase::Title; MenuIndex = 0; break;
			}
		}
		break;
	default:
		break;
	}
}

void ABestiaSession::TickFight(float DeltaSeconds)
{
	FBestiaInput* In = FBestiaInput::Get();
	if (In && In->PressedAny(EBestiaAction::Pause))
	{
		bPaused = !bPaused;
		MenuIndex = 0;
		Event(TEXT("pause"), FString::Printf(TEXT("\"paused\":%s"), bPaused ? TEXT("true") : TEXT("false")));
		In->ConsumeLatches();
		return;
	}
	if (bPaused)
	{
		if (In)
		{
			const bool Up = In->PressedAny(EBestiaAction::Up), Down = In->PressedAny(EBestiaAction::Down);
			MenuIndex = (MenuIndex + (Down ? 1 : 0) - (Up ? 1 : 0) + 4) % 4;
			if (In->PressedAny(EBestiaAction::Confirm))
			{
				bPaused = false;
				switch (MenuIndex)
				{
				case 0: break;
				case 1: StartFight(Mode == EBestiaMode::Replay ? EBestiaMode::Demo : Mode); break;
				case 2: Phase = EBestiaPhase::Select; MenuIndex = 0; break;
				default: Phase = EBestiaPhase::Title; MenuIndex = 0; break;
				}
			}
			In->ConsumeLatches();
		}
		return;
	}
	if (In && Mode == EBestiaMode::Training)
	{
		if (In->KeyPressed(EKeys::F1)) bShowCapsules = !bShowCapsules;
		if (In->KeyPressed(EKeys::F3)) bShowFrameData = !bShowFrameData;
		if (In->KeyPressed(EKeys::F2))
		{
			DummyAction = (DummyAction + 1) % DummyCount;
			const bool bCpu = DummyAction == DummyCount - 1;
			Match.SetSide(1, bCpu ? EBestiaSide::Ai : EBestiaSide::Dummy, CK_AI, Match.Data().ai_level("medium"));
		}
		if (In->KeyPressed(EKeys::R))
		{
			reset_round(Match.State, Match.Data());
			RigMem[0] = RigMem[1] = FBestiaRigMemory();
		}
	}
	if (In && (Mode == EBestiaMode::Demo || Mode == EBestiaMode::Replay) && Script.Num() == 0 && RecordDir.IsEmpty() && In->PressedAny(EBestiaAction::Back))
	{
		Phase = EBestiaPhase::Title;
		MenuIndex = 0;
		return;
	}
	if (bManualStep)
	{
		return;
	}
	int32 Steps = 1;
	if (!bFixedStep)
	{
		Accumulator = FMath::Min(Accumulator + DeltaSeconds, 4 * Step60);
		Steps = FMath::FloorToInt(Accumulator / Step60);
		Accumulator -= Steps * Step60;
	}
	for (int32 K = 0; K < Steps && Phase == EBestiaPhase::Fight; ++K)
	{
		StepOnce();
	}
}

InputMask ABestiaSession::HumanMask(int32 Player, int32 Side) const
{
	const FBestiaInput* In = FBestiaInput::Get();
	if (!In)
	{
		return 0;
	}
	InputMask M = 0;
	const bool bLeftSide = OnLeftOfScreen(Side < 0 ? Player : Side);
	if (In->Held(Player, EBestiaAction::Right)) M |= bLeftSide ? IN_FORWARD : IN_BACK;
	if (In->Held(Player, EBestiaAction::Left)) M |= bLeftSide ? IN_BACK : IN_FORWARD;
	if ((M & IN_FORWARD) && (M & IN_BACK)) M &= ~(IN_FORWARD | IN_BACK);
	if (In->Held(Player, EBestiaAction::Up)) M |= IN_UP;
	if (In->Held(Player, EBestiaAction::Down)) M |= IN_DOWN;
	if (In->Held(Player, EBestiaAction::LP)) M |= IN_LP;
	if (In->Held(Player, EBestiaAction::RP)) M |= IN_RP;
	if (In->Held(Player, EBestiaAction::LK)) M |= IN_LK;
	if (In->Held(Player, EBestiaAction::RK)) M |= IN_RK;
	if (In->Held(Player, EBestiaAction::Block)) M |= IN_BLOCK;
	return M;
}

InputMask ABestiaSession::DummyMask() const
{
	switch (DummyAction)
	{
	case 1: return IN_DOWN;
	case 2: return IN_BLOCK;
	case 3: return IN_DOWN | IN_BLOCK;
	case 4: return IN_UP;
	default: return 0;
	}
}

bool ABestiaSession::OnLeftOfScreen(int32 Player) const
{
	const FighterState& Me = Match.State.f[Player];
	const FighterState& Other = Match.State.f[1 - Player];
	const FVector D = FBestiaRig::SimToWorld(Me.x - Other.x, 0, Me.z - Other.z);
	const FVector Right = Camera ? Camera->GetActorRightVector() : FVector(1, 0, 0);
	return FVector::DotProduct(D, Right) < 0.f;
}

void ABestiaSession::StepOnce()
{
	if (IntroFrames > 0)
	{
		--IntroFrames;
		if (IntroFrames == 0)
		{
			Message = TEXT("FIGHT!");
			MessageFrames = 40;
		}
		return;
	}
	MatchState& S = Match.State;
	// a KO stays on screen: the core's short pause waits here first, no input reaches it meanwhile (b002-02)
	if (KoHold > 0)
	{
		--KoHold;
		return;
	}
	const int32 RoundBefore = S.round;
	const bool bPauseBefore = S.pause > 0;
	InputMask P1 = HumanMask(0);
	InputMask P2 = Mode == EBestiaMode::Training ? DummyMask() : HumanMask(1);
	if (Mode == EBestiaMode::VsCpu || Mode == EBestiaMode::Training)
	{
		// one person: either keyboard half drives P1
		P1 |= HumanMask(1, 0);
		if ((P1 & IN_FORWARD) && (P1 & IN_BACK))
		{
			P1 &= ~(IN_FORWARD | IN_BACK);
		}
	}
	const MatchState Before = S;
	Match.Step(P1, P2);
	AudioVisualEvents(Before);
	if (Before.pause == 0 && S.pause > 0)
	{
		KoHold = KoHoldFrames;
	}
	if (FBestiaInput* In = FBestiaInput::Get())
	{
		In->ConsumeLatches();
	}
	// events of this step
	for (int32 I = 0; I < 2; ++I)
	{
		const FighterState& F = S.f[I];
		if (F.event == EV_NONE)
		{
			continue;
		}
		static const TCHAR* const EvNames[] = {TEXT("none"), TEXT("hit"), TEXT("counter"), TEXT("block"), TEXT("thrown"), TEXT("break"), TEXT("launch"), TEXT("whiff")};
		Event(TEXT("event"), FString::Printf(TEXT("\"who\":%d,\"ev\":\"%s\",\"hp\":%d,\"combo\":%d"), I, EvNames[FMath::Clamp(F.event, 0, 7)], F.health, F.combo_hits));
		if (F.event == EV_HIT || F.event == EV_COUNTER || F.event == EV_LAUNCH || F.event == EV_THROWN)
		{
			Flash[I] = 6;
			FlashKind[I] = F.event == EV_COUNTER ? 2 : 0;
		}
		else if (F.event == EV_BLOCK)
		{
			Flash[I] = 4;
			FlashKind[I] = 1;
		}
		if (F.event == EV_COUNTER)
		{
			Message = TEXT("COUNTER");
			MessageFrames = 30;
		}
		else if (F.event == EV_BREAK)
		{
			Message = TEXT("THROW BREAK");
			MessageFrames = 40;
		}
		if (F.event == EV_HIT || F.event == EV_BLOCK || F.event == EV_COUNTER)
		{
			PendingAdvantage = I;
			AdvantageStart = S.t;
			LastEvent[I] = F.event;
		}
	}
	if (PendingAdvantage >= 0)
	{
		const int32 Def = PendingAdvantage, Att = 1 - PendingAdvantage;
		if (S.t - AdvantageStart > 120)
		{
			PendingAdvantage = -1;
		}
		else if (frames_to_act(S, Match.Data(), Def) < 9999)
		{
			const int32 A = frames_to_act(S, Match.Data(), Att), D = frames_to_act(S, Match.Data(), Def);
			if (A == 0 || D == 0)
			{
				Advantage[Att] = D - A;
				LastEventFrame[Att] = S.t;
				PendingAdvantage = -1;
			}
		}
	}
	if (Mode == EBestiaMode::Training)
	{
		for (FighterState& F : S.f)
		{
			if (actionable(F) && F.combo_hits == 0)
			{
				F.health = Match.Data().fighters[F.def].health;
			}
			F.wins = 0;
		}
		S.round_t = FMath::Min(S.round_t, 60);
	}
	if (!bPauseBefore && S.pause > 0)
	{
		const int32 W = S.round_winner;
		const bool bKo = S.f[0].health == 0 || S.f[1].health == 0;
		Message = W == 2 ? TEXT("DRAW") : (bKo ? TEXT("K.O.") : TEXT("TIME"));
		MessageFrames = 90;
		Event(TEXT("round_end"), FString::Printf(TEXT("\"round\":%d,\"winner\":%d,\"ko\":%s,\"hp\":[%d,%d]"), RoundBefore, W, bKo ? TEXT("true") : TEXT("false"),
			S.f[0].health, S.f[1].health));
	}
	if (S.round != RoundBefore && S.winner < 0)
	{
		Message = FString::Printf(TEXT("ROUND %d"), S.round);
		MessageFrames = IntroLength;
		IntroFrames = IntroLength;
		RigMem[0].bInit = RigMem[1].bInit = false;
	}
	if (Match.IsOver())
	{
		OnMatchOver();
	}
}

void ABestiaSession::OnMatchOver()
{
	const MatchState& S = Match.State;
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("Replays");
	IFileManager::Get().MakeDirectory(*Dir, true);
	if (!Match.IsReplay())
	{
		const FString Text = Match.RecordingText();
		FFileHelper::SaveStringToFile(Text, *(Dir / TEXT("last.bra")));
		FFileHelper::SaveStringToFile(Text, *(Dir / (FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")) + TEXT(".bra"))));
	}
	else
	{
		const bool bOk = Match.ReplayHashMatches();
		UE_LOG(LogBestiaSession, Display, TEXT("BESTIA_REPLAY %s frames=%lld hash=%016llx want=%016llx"), bOk ? TEXT("ok") : TEXT("mismatch"), Match.Frames,
			static_cast<unsigned long long>(state_hash(S)), static_cast<unsigned long long>(Match.ExpectedHash()));
	}
	Event(TEXT("match_end"), FString::Printf(TEXT("\"winner\":%d,\"wins\":[%d,%d],\"frames\":%lld,\"hash\":\"%016llx\""), S.winner, S.f[0].wins, S.f[1].wins,
		Match.Frames, static_cast<unsigned long long>(state_hash(S))));
	Message = S.winner == 2 ? TEXT("DRAW GAME") : FString::Printf(TEXT("%s WINS"), *FString(UTF8_TO_TCHAR(Match.Data().fighters[S.f[FMath::Clamp(S.winner, 0, 1)].def].code)).ToUpper());
	MessageFrames = 100000;
	Phase = EBestiaPhase::Result;
	ResultFrames = 0;
	MenuIndex = 0;
	if (bAutoQuitOnMatchEnd)
	{
		QuitAtFrame = GameFrame + 90;
	}
}

void ABestiaSession::UpdatePuppets()
{
	const GameData& D = Match.Data();
	const MatchState& St = Match.State;
	// frames since the round ended: the core stands still in its pause and after the match, the KO and win clips do not
	const bool bRoundOver = St.pause > 0 || St.winner >= 0;
	if (bRoundOver && !bWasOver)
	{
		EndStart = GameFrame;
	}
	bWasOver = bRoundOver;
	for (int32 I = 0; I < 2; ++I)
	{
		const int32 Def = St.f[I].def;
		const bool bMesh = HasMesh(I);
		if (Bodies.IsValidIndex(I))
		{
			Bodies[I]->SetVisibility(bMesh);
		}
		Cylinders[I]->SetVisibility(!bMesh);
		Spheres[I]->SetVisibility(!bMesh);
		if (bMesh)
		{
			// the mesh stands where the core puts the fighter, turned to the core's facing; the clip shows the state
			const FBestiaClipSet& Set = ClipSets[Def];
			const FighterState& F = St.f[I];
			const FBestiaAnimConfig::FFighter& Fc = AnimConfig.Fighter(UTF8_TO_TCHAR(D.fighters[Def].code));
			USkeletalMeshComponent* Body = Bodies[I];
			if (Body->GetSkeletalMeshAsset() != Set.Mesh())
			{
				Body->SetSkeletalMesh(Set.Mesh(), true);
				Body->SetAnimationMode(EAnimationMode::AnimationBlueprint, false);
				Body->SetAnimInstanceClass(UBestiaAnimInstance::StaticClass());
				Body->InitAnim(true);
			}
			const FVector Facing = FVector(F.fx, -F.fz, 0).GetSafeNormal();
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Facing.Y, Facing.X)) + Fc.YawDeg;
			Body->SetWorldLocationAndRotation(FBestiaRig::SimToWorld(F.x, F.y, F.z) + Facing * Fc.ForwardCm, FRotator(0, Yaw, 0));
			Body->SetWorldScale3D(FVector(Fc.Scale));
			AnimCtx[I].GameFrame = GameFrame;
			AnimCtx[I].bIntro = IntroFrames > 0;
			const bool bOver = St.pause > 0 || St.winner >= 0;
			AnimCtx[I].bWinner = bOver && (St.winner >= 0 ? St.winner == I : St.round_winner == I);
			AnimCtx[I].EndFrames = bOver ? static_cast<int32>(GameFrame - EndStart) : -1;
			UBestiaAnimInstance* Anim = Cast<UBestiaAnimInstance>(Body->GetAnimInstance());
			if (Anim)
			{
				Anim->Show(Set.Pick(St, D, I, AnimCtx[I]), AnimConfig.BlendFrames);
				// the pose follows the core this frame, whatever the component's own tick decided
				Body->TickAnimation(1.f / 60.f, false);
				Body->RefreshBoneTransforms();
			}
			continue;
		}
		if (!Rigs.IsValidIndex(Def) || Rigs[Def].NumSegments() == 0)
		{
			continue;
		}
		TArray<FBestiaSeg> Segs;
		Rigs[Def].Pose(Match.State, D, I, RigMem[I], Segs);
		TArray<FTransform> Cyl, Sph;
		Cyl.Reserve(Segs.Num());
		Sph.Reserve(Segs.Num() * 2);
		for (const FBestiaSeg& S : Segs)
		{
			Cyl.Add(CapsuleCylinder(S));
			Sph.Add(FTransform(FQuat::Identity, S.A, FVector(S.R / 50.f)));
			Sph.Add(FTransform(FQuat::Identity, S.B, FVector(S.R / 50.f)));
		}
		UInstancedStaticMeshComponent* C = Cylinders[I];
		UInstancedStaticMeshComponent* P = Spheres[I];
		if (C->GetInstanceCount() != Cyl.Num())
		{
			C->ClearInstances();
			C->AddInstances(Cyl, false, true);
			P->ClearInstances();
			P->AddInstances(Sph, false, true);
		}
		else
		{
			C->BatchUpdateInstancesTransforms(0, Cyl, true, true, true);
			P->BatchUpdateInstancesTransforms(0, Sph, true, true, true);
		}
	}
}

void ABestiaSession::UpdateColors()
{
	for (int32 I = 0; I < FighterMaterials.Num(); ++I)
	{
		FLinearColor Color = BaseColor(I);
		if (Flash[I] > 0)
		{
			const FLinearColor F = FlashKind[I] == 1 ? FLinearColor(0.35f, 0.6f, 1.f) : (FlashKind[I] == 2 ? FLinearColor(1.f, 0.85f, 0.2f) : FLinearColor::White);
			Color = FMath::Lerp(Color, F, Flash[I] / 6.f);
			if (!bPaused)
			{
				--Flash[I];
			}
		}
		FighterMaterials[I]->SetVectorParameterValue(TEXT("Color"), Color);
	}
}

void ABestiaSession::UpdateCamera(float DeltaSeconds)
{
	if (!Camera)
	{
		return;
	}
	const MatchState& S = Match.State;
	const FVector P1 = FBestiaRig::SimToWorld(S.f[0].x, S.f[0].y, S.f[0].z);
	const FVector P2 = FBestiaRig::SimToWorld(S.f[1].x, S.f[1].y, S.f[1].z);
	const FVector Mid = (P1 + P2) * 0.5;
	FVector Axis = (P2 - P1).GetSafeNormal2D();
	FVector Perp = Axis.IsNearlyZero() ? CamSide : FVector(-Axis.Y, Axis.X, 0);
	if (FVector::DotProduct(Perp, CamSide) < 0.f)
	{
		Perp = -Perp;
	}
	const float Gap = FVector::Dist2D(P1, P2);
	// horizontal FOV 50: half width at distance d is 0.466 d; keep both bodies plus a margin in frame
	const float WantDist = FMath::Clamp(Gap * 1.15f + 480.f, 620.f, 1500.f);
	const float Dt = bFixedStep ? static_cast<float>(Step60) : FMath::Min(DeltaSeconds, 0.1f);
	if (S.round != CamRound || S.t < CamT)
	{
		bCamInit = false;
		CamRound = S.round;
	}
	CamT = S.t;
	if (!bCamInit)
	{
		// each round opens with P1 on the left of the screen, where its health bar is
		const FVector Right = FVector::CrossProduct(FVector::UpVector, -Perp);
		if (FVector::DotProduct(P1 - Mid, Right) > 0.f)
		{
			Perp = -Perp;
		}
		CamSide = Perp;
		CamMid = Mid;
		CamDist = WantDist;
		bCamInit = true;
	}
	else
	{
		// soft re-orbit: the side vector follows the fighters' axis with a time constant of about 0.4 s
		CamSide = FMath::Lerp(CamSide, Perp, 1.f - FMath::Exp(-2.5f * Dt)).GetSafeNormal2D();
		CamMid = FMath::Lerp(CamMid, Mid, 1.f - FMath::Exp(-8.f * Dt));
		CamDist = FMath::Lerp(CamDist, WantDist, 1.f - FMath::Exp(-4.f * Dt));
	}
	const FVector Look = FVector(CamMid.X, CamMid.Y, 100.f + CamMid.Z * 0.5f);
	const FVector Pos = Look + CamSide * CamDist + FVector(0, 0, 60.f + 0.1f * CamDist);
	Camera->SetActorLocationAndRotation(Pos, (Look - Pos).Rotation());
}

void ABestiaSession::DrawCapsules() const
{
	UWorld* World = GetWorld();
	const GameData& D = Match.Data();
	const MatchState& S = Match.State;
	auto Capsule = [World](const FVector& A, const FVector& B, float R, const FColor& Color, float Thick) {
		const FVector Dir = B - A;
		const float Half = Dir.Size() * 0.5f + R;
		const FQuat Q = FRotationMatrix::MakeFromZ(Dir.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)).ToQuat();
		DrawDebugCapsule(World, (A + B) * 0.5, Half, R, Q, Color, false, -1.f, SDPG_Foreground, Thick);
	};
	for (int32 I = 0; I < 2; ++I)
	{
		const FighterState& F = S.f[I];
		const FighterDef& FD = D.fighters[F.def];
		const int32 St = stance_of(S, D, I);
		const FColor Body = invulnerable(F) ? FColor(80, 80, 255) : FColor(40, 220, 90);
		for (int32 C = 0; C < FD.nbody[St]; ++C)
		{
			const CapsuleDef& Cap = FD.body[St][C];
			Capsule(FBestiaRig::LocalToWorld(F, Cap.a.f, Cap.a.u, Cap.a.s), FBestiaRig::LocalToWorld(F, Cap.b.f, Cap.b.u, Cap.b.s), Cap.r * 0.1f, Body, 1.5f);
		}
		if (F.state == FS_ATTACK && F.move >= 0)
		{
			const MoveDef& M = FD.moves[F.move];
			for (int32 H = 0; H < M.nhit; ++H)
			{
				const HitDef& Hd = M.hit[H];
				const Local P = FD.pose[M.ctx][Hd.bone];
				const bool bActive = F.mf >= Hd.f0 && F.mf <= Hd.f1;
				if (!bActive && F.mf > Hd.f1)
				{
					continue;
				}
				Capsule(FBestiaRig::LocalToWorld(F, P.f, P.u, P.s), FBestiaRig::LocalToWorld(F, P.f + Hd.len, P.u, P.s), Hd.r * 0.1f,
					bActive ? FColor(255, 40, 40) : FColor(255, 200, 60), bActive ? 3.f : 1.f);
			}
		}
	}
	// the arena edge
	const int32 N = 64;
	for (int32 K = 0; K < N; ++K)
	{
		const float A0 = 2 * PI * K / N, A1 = 2 * PI * (K + 1) / N;
		DrawDebugLine(World, FVector(FMath::Cos(A0), FMath::Sin(A0), 0.02f) * ARENA_RADIUS * 0.1f, FVector(FMath::Cos(A1), FMath::Sin(A1), 0.02f) * ARENA_RADIUS * 0.1f,
			FColor(255, 120, 40), false, -1.f, SDPG_World, 2.f);
	}
}

int32 ABestiaSession::StepFrames(int32 N)
{
	bManualStep = true;
	if (Phase != EBestiaPhase::Fight)
	{
		return 0;
	}
	int32 Done = 0;
	for (; Done < FMath::Clamp(N, 0, 3600) && Phase == EBestiaPhase::Fight; ++Done)
	{
		StepOnce();
	}
	UpdatePuppets();
	return Done;
}

FString ABestiaSession::CaptureShot(const FString& Path)
{
	const FString Full = FPaths::ConvertRelativePathToFull(Path);
	if (PendingShot.IsEmpty())
	{
		PendingShot = Full;
	}
	else
	{
		PendingShot += TEXT("|") + Full;
	}
	FScreenshotRequest::RequestScreenshot(TEXT("BestiaShot"), false, false);
	return Full;
}

void ABestiaSession::OnShot(int32 Width, int32 Height, const TArray<FColor>& Colors)
{
	TArray<FString> Targets;
	PendingShot.ParseIntoArray(Targets, TEXT("|"));
	PendingShot.Reset();
	if (Targets.Num() == 0)
	{
		return;
	}
	++PendingWrites;
	TArray<FColor> Copy = Colors;
	AsyncTask(ENamedThreads::AnyBackgroundThreadNormalTask, [this, Targets, Width, Height, Copy = MoveTemp(Copy)]() {
		IImageWrapperModule& M = FModuleManager::GetModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		for (const FString& T : Targets)
		{
			const bool bJpg = T.EndsWith(TEXT(".jpg"));
			TSharedPtr<IImageWrapper> W = M.CreateImageWrapper(bJpg ? EImageFormat::JPEG : EImageFormat::PNG);
			if (W.IsValid() && W->SetRaw(Copy.GetData(), Copy.Num() * sizeof(FColor), Width, Height, ERGBFormat::BGRA, 8))
			{
				const TArray64<uint8> Data = W->GetCompressed(bJpg ? 92 : 0);
				FFileHelper::SaveArrayToFile(Data, *T);
			}
		}
		--PendingWrites;
	});
}

void ABestiaSession::RecordFrameTimes()
{
	const double Now = FPlatformTime::Seconds();
	if (LastFrameTime > 0.0 && GameFrame > 120 && Phase == EBestiaPhase::Fight)
	{
		FrameMs.Add((Now - LastFrameTime) * 1000.0);
		GpuMs.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));
		GameMs.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
		RenderMs.Add(FPlatformTime::ToMilliseconds(GRenderThreadTime));
	}
	LastFrameTime = Now;
}

FString ABestiaSession::FrameStatsJson() const
{
	FIntPoint Size(0, 0);
	if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
	{
		Size = GEngine->GameViewport->Viewport->GetSizeXY();
	}
	double Sum = 0;
	for (double V : FrameMs)
	{
		Sum += V;
	}
	return FString::Printf(TEXT("{\"frames\":%d,\"res\":[%d,%d],\"mean_ms\":%.2f,\"p50_ms\":%.2f,\"p95_ms\":%.2f,\"p99_ms\":%.2f,\"max_ms\":%.2f,")
		TEXT("\"gpu_p50_ms\":%.2f,\"gpu_p95_ms\":%.2f,\"game_p95_ms\":%.2f,\"render_p95_ms\":%.2f,\"rhi\":\"%s\"}"),
		FrameMs.Num(), Size.X, Size.Y, FrameMs.Num() ? Sum / FrameMs.Num() : 0.0, Percentile(FrameMs, 0.5), Percentile(FrameMs, 0.95),
		Percentile(FrameMs, 0.99), Percentile(FrameMs, 1.0), Percentile(GpuMs, 0.5), Percentile(GpuMs, 0.95), Percentile(GameMs, 0.95),
		Percentile(RenderMs, 0.95), GDynamicRHI ? GDynamicRHI->GetName() : TEXT("none"));
}

void ABestiaSession::WritePerf()
{
	const FString J = FrameStatsJson();
	UE_LOG(LogBestiaSession, Display, TEXT("BESTIA_PERF %s"), *J);
	FFileHelper::SaveStringToFile(J, *PerfPath);
}

void ABestiaSession::Event(const FString& Kind, const FString& Fields)
{
	if (EventsPath.IsEmpty())
	{
		return;
	}
	EventLines.Add(FString::Printf(TEXT("{\"f\":%lld,\"t\":%d,\"phase\":%d,\"kind\":\"%s\"%s%s}"), GameFrame, Match.State.t, static_cast<int32>(Phase), *Kind,
		Fields.IsEmpty() ? TEXT("") : TEXT(","), *Fields));
	if (EventLines.Num() >= 200)
	{
		FlushEvents();
	}
}

void ABestiaSession::FlushEvents()
{
	if (EventsPath.IsEmpty() || EventLines.Num() == 0)
	{
		return;
	}
	FFileHelper::SaveStringToFile(FString::Join(EventLines, TEXT("\n")) + TEXT("\n"), *EventsPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
		&IFileManager::Get(), FILEWRITE_Append);
	EventLines.Reset();
}

void ABestiaSession::Quit()
{
	if (GIsEditor)
	{
		bQuitRequested = false;
		QuitAtFrame = -1;
		return; // never close the editor from PIE
	}
	Event(TEXT("quit"), FString::Printf(TEXT("\"frames\":%lld,\"recorded\":%lld"), GameFrame, RecordedFrames));
	FlushEvents();
	if (!PerfPath.IsEmpty())
	{
		WritePerf();
		PerfPath.Reset();
	}
	const double Until = FPlatformTime::Seconds() + 60.0;
	while (PendingWrites.Load() > 0 && FPlatformTime::Seconds() < Until)
	{
		FPlatformProcess::Sleep(0.01f);
	}
	UE_LOG(LogBestiaSession, Display, TEXT("BESTIA_SESSION_DONE frames=%lld recorded=%lld"), GameFrame, RecordedFrames);
	QuitAtFrame = -1;
	bQuitRequested = false;
	FPlatformMisc::RequestExitWithStatus(false, 0);
}

FString ABestiaSession::StateJson() const
{
	const MatchState& S = Match.State;
	const GameData& D = Match.Data();
	FString Fighters;
	for (int32 I = 0; I < 2; ++I)
	{
		const FighterState& F = S.f[I];
		const FString MoveId = F.move >= 0 ? FString(UTF8_TO_TCHAR(D.fighters[F.def].moves[F.move].id)) : FString();
		Fighters += FString::Printf(TEXT("%s{\"code\":\"%s\",\"hp\":%d,\"max_hp\":%d,\"wins\":%d,\"state\":\"%s\",\"move\":\"%s\",\"mf\":%d,\"x\":%d,\"y\":%d,\"z\":%d,")
			TEXT("\"combo\":%d,\"input\":%d,\"advantage\":%d}"),
			I ? TEXT(",") : TEXT(""), UTF8_TO_TCHAR(D.fighters[F.def].code), F.health, D.fighters[F.def].health, F.wins, UTF8_TO_TCHAR(state_name(F.state)), *MoveId, F.mf,
			F.x, F.y, F.z, F.combo_hits, Match.LastMask[I], Advantage[I]);
	}
	return FString::Printf(TEXT("{\"phase\":%d,\"mode\":%d,\"paused\":%s,\"frame\":%lld,\"t\":%d,\"round\":%d,\"timer\":%d,\"winner\":%d,\"hash\":\"%016llx\",\"fighters\":[%s]}"),
		static_cast<int32>(Phase), static_cast<int32>(Mode), bPaused ? TEXT("true") : TEXT("false"), Match.Frames, S.t, S.round,
		FMath::Max(0, (ROUND_FRAMES - S.round_t + 59) / 60), S.winner, static_cast<unsigned long long>(state_hash(S)), *Fighters);
}

// ---------------------------------------------------------------------------------------------------------------- HUD

namespace
{
	void Box(UCanvas* C, float X, float Y, float W, float H, const FLinearColor& Color)
	{
		FCanvasTileItem T(FVector2D(X, Y), GWhiteTexture, FVector2D(W, H), Color);
		T.BlendMode = SE_BLEND_Translucent;
		C->DrawItem(T);
	}

	void Text(UCanvas* C, const FString& S, float X, float Y, float Scale, const FLinearColor& Color, float Align = 0.f, UFont* Font = nullptr)
	{
		Font = Font ? Font : GEngine->GetLargeFont();
		float W = 0, H = 0;
		C->TextSize(Font, S, W, H, Scale, Scale);
		FCanvasTextItem T(FVector2D(X - W * Align, Y), FText::FromString(S), Font, Color);
		T.Scale = FVector2D(Scale, Scale);
		T.EnableShadow(FLinearColor(0, 0, 0, 0.8f));
		C->DrawItem(T);
	}
}

void ABestiaSession::DrawMenu(UCanvas* C, float S, const FString& Title, const TArray<FString>& Items, int32 Selected, const FString& Footer)
{
	const float W = C->ClipX, H = C->ClipY;
	Box(C, 0, 0, W, H, FLinearColor(0, 0, 0, 0.45f));
	Text(C, Title, W * 0.5f, H * 0.18f, 2.6f * S, FLinearColor(0.95f, 0.95f, 0.95f), 0.5f);
	for (int32 K = 0; K < Items.Num(); ++K)
	{
		const bool bSel = K == Selected;
		Text(C, (bSel ? TEXT("> ") : TEXT("  ")) + Items[K] + (bSel ? TEXT(" <") : TEXT("  ")), W * 0.5f, H * 0.38f + K * 46.f * S, 1.4f * S,
			bSel ? FLinearColor(1.f, 0.8f, 0.3f) : FLinearColor(0.85f, 0.85f, 0.85f), 0.5f);
	}
	if (!Footer.IsEmpty())
	{
		TArray<FString> Lines;
		Footer.ParseIntoArrayLines(Lines);
		for (int32 K = 0; K < Lines.Num(); ++K)
		{
			Text(C, Lines[K], W * 0.5f, H * 0.78f + K * 30.f * S, 1.1f * S, FLinearColor(0.85f, 0.85f, 0.85f), 0.5f, GEngine->GetMediumFont());
		}
	}
}

void ABestiaSession::DrawHud(UCanvas* C)
{
	if (!C || !GEngine)
	{
		return;
	}
	const float S = C->ClipY / 1080.f;
	const float W = C->ClipX;
	if (!Match.HasData())
	{
		Text(C, Message, W * 0.5f, C->ClipY * 0.4f, 1.2f * S, FLinearColor::Red, 0.5f);
		return;
	}
	const GameData& D = Match.Data();
	switch (Phase)
	{
	case EBestiaPhase::Title:
		DrawMenu(C, S, TEXT("BESTIARENA"), {TEXT("Versus CPU"), TEXT("2 Players"), TEXT("Training"), TEXT("Demo (CPU vs CPU)"), TEXT("Quit")}, MenuIndex,
			FBestiaInput::ControlsText());
		return;
	case EBestiaPhase::Select:
	{
		static const TCHAR* const ModeNames[] = {TEXT("VERSUS CPU"), TEXT("2 PLAYERS"), TEXT("TRAINING"), TEXT("DEMO"), TEXT("REPLAY")};
		TArray<FString> Items = {
			FString::Printf(TEXT("P1:  < %s >"), *FString(UTF8_TO_TCHAR(D.fighters[SelFighter[0]].code)).ToUpper()),
			FString::Printf(TEXT("P2:  < %s >"), *FString(UTF8_TO_TCHAR(D.fighters[SelFighter[1]].code)).ToUpper()),
			Mode == EBestiaMode::VsCpu ? FString::Printf(TEXT("CPU:  < %s >"), *FString(AiNames[SelAi]).ToUpper()) : FString(TEXT("CPU:  -")),
			TEXT("START"),
		};
		FString Pads = FString::Printf(TEXT("Left/right changes, confirm moves on, back returns.  Pads: P1 %s, P2 %s"),
			FBestiaInput::Get() && FBestiaInput::Get()->PadOf[0] >= 0 ? TEXT("joined") : TEXT("-"),
			FBestiaInput::Get() && FBestiaInput::Get()->PadOf[1] >= 0 ? TEXT("joined") : TEXT("-  (press a button on a free pad)"));
		DrawMenu(C, S, FString(TEXT("SELECT  -  ")) + ModeNames[static_cast<int32>(Mode)], Items, MenuIndex, Pads);
		return;
	}
	default:
		break;
	}
	DrawFightHud(C, S);
	if (Phase == EBestiaPhase::Result)
	{
		DrawMenu(C, S, Message, {Mode == EBestiaMode::Replay ? TEXT("Demo") : TEXT("Rematch"), TEXT("Character select"), TEXT("Title")}, MenuIndex,
			Mode == EBestiaMode::Demo ? TEXT("next demo match in a moment") : (ResultFrames > ResultHold ? TEXT("") : TEXT("...")));
	}
	else if (bPaused)
	{
		DrawMenu(C, S, TEXT("PAUSE"), {TEXT("Resume"), TEXT("Restart"), TEXT("Character select"), TEXT("Title")}, MenuIndex, FBestiaInput::ControlsText());
	}
}

void ABestiaSession::DrawFightHud(UCanvas* C, float S)
{
	const GameData& D = Match.Data();
	const MatchState& M = Match.State;
	const float W = C->ClipX, H = C->ClipY;
	const float BarW = W * 0.36f, BarH = 30.f * S, Top = 40.f * S;
	for (int32 I = 0; I < 2; ++I)
	{
		const FighterState& F = M.f[I];
		const float Max = static_cast<float>(D.fighters[F.def].health);
		const float Frac = FMath::Clamp(F.health / Max, 0.f, 1.f);
		const float X = I == 0 ? 40.f * S : W - 40.f * S - BarW;
		Box(C, X - 3 * S, Top - 3 * S, BarW + 6 * S, BarH + 6 * S, FLinearColor(0, 0, 0, 0.6f));
		Box(C, X, Top, BarW, BarH, FLinearColor(0.25f, 0.05f, 0.05f, 0.9f));
		const float Fill = BarW * Frac;
		Box(C, I == 0 ? X + BarW - Fill : X, Top, Fill, BarH, Frac > 0.3f ? FLinearColor(0.95f, 0.8f, 0.2f) : FLinearColor(0.95f, 0.3f, 0.15f));
		const FString Name = FString(UTF8_TO_TCHAR(D.fighters[F.def].code)).ToUpper() + FString::Printf(TEXT("  %d"), F.health);
		Text(C, Name, I == 0 ? X : X + BarW, Top + BarH + 6 * S, 0.9f * S, FLinearColor::White, I == 0 ? 0.f : 1.f);
		for (int32 K = 0; K < WINS_NEEDED; ++K)
		{
			const float PX = I == 0 ? X + BarW - (K + 1) * 26.f * S : X + K * 26.f * S + 6 * S;
			Box(C, PX, Top + BarH + 10 * S, 18 * S, 18 * S, K < F.wins ? FLinearColor(1.f, 0.75f, 0.2f) : FLinearColor(0.2f, 0.2f, 0.2f, 0.8f));
		}
		// the combo count belongs to the fight: not over the KO pause or the result (b002-03)
		if (F.combo_hits >= 2 && Phase == EBestiaPhase::Fight && Match.State.pause == 0 && Match.State.winner < 0 && KoHold == 0)
		{
			Text(C, FString::Printf(TEXT("%d HITS"), F.combo_hits), I == 0 ? W - 60.f * S : 60.f * S, H * 0.3f, 1.3f * S, FLinearColor(1.f, 0.6f, 0.2f), I == 0 ? 1.f : 0.f);
		}
	}
	const int32 Timer = FMath::Max(0, (ROUND_FRAMES - M.round_t + 59) / 60);
	Text(C, Mode == EBestiaMode::Training ? FString(TEXT("--")) : FString::FromInt(Timer), W * 0.5f, Top - 12 * S, 2.0f * S, FLinearColor::White, 0.5f);
	Text(C, FString::Printf(TEXT("ROUND %d"), M.round), W * 0.5f, Top + 58 * S, 1.1f * S, FLinearColor(0.8f, 0.8f, 0.8f), 0.5f, GEngine->GetMediumFont());
	if (MessageFrames > 0 && Phase == EBestiaPhase::Fight)
	{
		Text(C, Message, W * 0.5f, H * 0.36f, 3.0f * S, FLinearColor(1.f, 0.9f, 0.6f), 0.5f);
	}
	FString Label;
	switch (Mode)
	{
	case EBestiaMode::VsCpu: Label = FString::Printf(TEXT("VERSUS CPU (%s)"), *FString(AiNames[SelAi]).ToUpper()); break;
	case EBestiaMode::Versus: Label = TEXT("2 PLAYERS"); break;
	case EBestiaMode::Training: Label = FString::Printf(TEXT("TRAINING   dummy: %s (F2)   capsules: F1   frame data: F3   reset: R"), DummyNames[DummyAction]); break;
	case EBestiaMode::Demo: Label = TEXT("DEMO  -  CPU vs CPU"); break;
	case EBestiaMode::Replay: Label = FString::Printf(TEXT("REPLAY  %lld / %d"), Match.Frames, Match.ReplayFrames()); break;
	}
	Text(C, Label, 40.f * S, H - 56.f * S, 1.1f * S, FLinearColor(0.85f, 0.85f, 0.85f), 0.f, GEngine->GetMediumFont());
	if (bShowFrameData)
	{
		for (int32 I = 0; I < 2; ++I)
		{
			const FighterState& F = M.f[I];
			FString Line = FString::Printf(TEXT("P%d %s"), I + 1, UTF8_TO_TCHAR(state_name(F.state)));
			if (F.move >= 0)
			{
				const MoveDef& Mv = D.fighters[F.def].moves[F.move];
				Line += FString::Printf(TEXT("  %s  f%d/%d (i%d, %d active)"), UTF8_TO_TCHAR(Mv.id), F.mf, Mv.total, Mv.startup, Mv.active);
			}
			else if (F.slen > 0)
			{
				Line += FString::Printf(TEXT("  f%d/%d"), F.sf, F.slen);
			}
			if (F.freeze > 0)
			{
				Line += FString::Printf(TEXT("  hitstop %d"), F.freeze);
			}
			if (LastEventFrame[I] > 0)
			{
				Line += FString::Printf(TEXT("  last: %+d on %s"), Advantage[I], LastEvent[1 - I] == EV_BLOCK ? TEXT("block") : TEXT("hit"));
			}
			Text(C, Line, 40.f * S, H * 0.62f + I * 32.f * S, 1.1f * S, FLinearColor(0.7f, 1.f, 0.8f), 0.f, GEngine->GetMediumFont());
		}
		Text(C, FString::Printf(TEXT("frame %d   distance %d mm"), M.t, distance(M)), 40.f * S, H * 0.62f + 64.f * S, 1.1f * S, FLinearColor(0.7f, 1.f, 0.8f), 0.f,
			GEngine->GetMediumFont());
	}
}

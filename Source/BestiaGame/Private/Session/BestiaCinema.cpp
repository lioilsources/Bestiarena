// M5b presentation of ABestiaSession: arenas, settings, music, announcer, reverb, callouts, cameras, KO replay, hit
// bend, limb trails and the poses of the screens. Reads the core, never writes it.
#include "BestiaSession.h"

#include "Animation/AnimSequence.h"
#include "Camera/CameraActor.h"
#include "Components/AudioComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PointLight.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Sound/ReverbEffect.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundWave.h"

#include "BestiaInput.h"

DEFINE_LOG_CATEGORY_STATIC(LogBestiaCinema, Log, All);

using namespace bestia;

namespace
{
	const TCHAR* const PartNames[] = {TEXT("floor"), TEXT("wall"), TEXT("backdrop")};

	FVector FacingOf(const FighterState& F) { return FVector(F.fx, -F.fz, 0).GetSafeNormal(); }

	/** The difficulty order of the AI levels in Data/ai (files load alphabetically). Unknown names go last. */
	TArray<int32> AiOrder(const GameData& D)
	{
		static const char* const Pref[] = {"novice", "beginner", "easy", "medium", "normal", "hard", "expert", "master"};
		TArray<int32> Out;
		for (int32 K = 0; K < D.nai; ++K)
		{
			Out.Add(K);
		}
		auto Rank = [&](int32 I) {
			for (int32 P = 0; P < UE_ARRAY_COUNT(Pref); ++P)
			{
				if (FCStringAnsi::Strcmp(D.ai[I].name, Pref[P]) == 0)
				{
					return P;
				}
			}
			return 100;
		};
		Out.StableSort([&](int32 A, int32 B) { return Rank(A) < Rank(B); });
		return Out;
	}

}

int32 ABestiaSession::AiCount() const
{
	return FMath::Max(1, Match.Data().nai);
}

FString ABestiaSession::AiName(int32 Level) const
{
	const TArray<int32> Order = AiOrder(Match.Data());
	return Order.Num() ? FString(UTF8_TO_TCHAR(Match.Data().ai[Order[FMath::Clamp(Level, 0, Order.Num() - 1)]].name)) : FString(TEXT("medium"));
}

FString ABestiaSession::FighterName(int32 Def) const
{
	const FString Code = UTF8_TO_TCHAR(Match.Data().fighters[FMath::Clamp(Def, 0, Match.Data().nfighters - 1)].code);
	return Code.Left(1).ToUpper() + Code.Mid(1);
}

// ------------------------------------------------------------------------------------------------------------ loading

void ABestiaSession::LoadPresentation()
{
	FString Error;
	if (!Present.Load(FPaths::ProjectDir() / TEXT("Data"), Error))
	{
		UE_LOG(LogBestiaCinema, Warning, TEXT("presentation: %s"), *Error);
	}
	Settings.Load();
	SelAi = FMath::Clamp(Settings.Ai, 0, AiCount() - 1);
	// announcer, music and ui sounds by name: /Game/Audio/<group>/<name>
	int32 Loaded = 0;
	for (const TCHAR* Group : {TEXT("announcer"), TEXT("music"), TEXT("ui")})
	{
		const FString Path = FString(TEXT("/Game/Audio/")) + Group;
		TArray<FString> Names;
		for (const auto& Kv : Present.Callouts)
		{
			Names.Add(Kv.Value.Line);
		}
		// try every name the game can ask for; DoesPackageExist keeps it cheap
		static const TCHAR* const Fixed[] = {TEXT("round_1"), TEXT("round_2"), TEXT("round_3"), TEXT("round_final"), TEXT("fight"), TEXT("ko"), TEXT("time"),
			TEXT("draw"), TEXT("perfect"), TEXT("counter"), TEXT("launch"), TEXT("wall"), TEXT("clean"), TEXT("great"),
			TEXT("title"), TEXT("choose"), TEXT("next"), TEXT("final_battle"), TEXT("versus"), TEXT("ladder_clear"), TEXT("ready"), TEXT("dome"), TEXT("roof"),
			TEXT("grove"), TEXT("ending"), TEXT("chain_tone"), TEXT("ui_move"), TEXT("ui_ok"), TEXT("ui_back"), TEXT("slowmo"), TEXT("crowd_cheer")};
		for (int32 K = 0; K < Match.Data().nfighters; ++K)
		{
			Names.AddUnique(FString(TEXT("win_")) + UTF8_TO_TCHAR(Match.Data().fighters[K].code));
		}
		for (const TCHAR* N : Fixed)
		{
			Names.AddUnique(N);
		}
		for (const FString& N : Names)
		{
			if (N.IsEmpty())
			{
				continue;
			}
			const FString Package = Path / N;
			if (FPackageName::DoesPackageExist(Package))
			{
				if (USoundBase* Snd = LoadObject<USoundBase>(nullptr, *(Package + TEXT(".") + N)))
				{
					if (USoundWave* Wave = Cast<USoundWave>(Snd); Wave && FCString::Strcmp(Group, TEXT("music")) == 0)
					{
						Wave->bLooping = true;
					}
					NamedSounds.Add(FName(FString(Group) + TEXT("/") + N), Snd);
					++Loaded;
				}
			}
		}
	}
	UE_LOG(LogBestiaCinema, Display, TEXT("BestiaPresent: %d arenas, %d callouts, %d lines and tracks, ladder %d"), Present.Arenas.Num(), Present.Callouts.Num(), Loaded,
		Present.Ladder.Num());
	// arena actors: every actor tagged arena_<id> (ue levels); hidden unless its arena is on
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		for (const FName& Tag : It->Tags)
		{
			if (Tag.ToString().StartsWith(TEXT("arena_")))
			{
				ArenaActors.Add(*It);
				break;
			}
		}
	}
	Reverb = NewObject<UReverbEffect>(this);
	// trails: one glowing beam set per fighter
	UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Glow.M_Glow"));
	// rim overlays for mirror matches (b003-04)
	if (UMaterialInterface* Rim = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Rim.M_Rim")))
	{
		RimMids.Reset();
		for (int32 I = 0; I < 2; ++I)
		{
			UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Rim, this);
			Mid->SetVectorParameterValue(TEXT("Color"), I == 0 ? FLinearColor(0.25f, 0.65f, 1.f) * 3.f : FLinearColor(1.f, 0.45f, 0.1f) * 3.f);
			RimMids.Add(Mid);
		}
	}
	for (int32 I = 0; I < 2; ++I)
	{
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Glow ? Glow : ShapeMaterial.Get(), this);
		Mid->SetVectorParameterValue(TEXT("Color"), I == 0 ? FLinearColor(0.3f, 1.6f, 4.f) : FLinearColor(4.f, 0.6f, 2.4f));
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetStaticMesh(CubeMesh);
		C->SetMaterial(0, Mid);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCastShadow(false);
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		TrailMeshes.Add(C);
		ArenaMids.Add(Mid); // kept alive with the arena materials
	}
}

void ABestiaSession::ApplySettings()
{
	if (FBestiaInput* In = FBestiaInput::Get())
	{
		In->SetBindings(Settings.Keys[0], Settings.Keys[1]);
	}
	if (MusicComp)
	{
		MusicComp->SetVolumeMultiplier(Settings.Master * Settings.Music * Present.MusicVolume);
	}
	if (CurArena >= 0 && CurStyle != Settings.Style)
	{
		ApplyArena(CurArena, true);
	}
}

int32 ABestiaSession::CoreArena(int32 Index) const
{
	if (!Present.Arenas.IsValidIndex(Index) || !Match.HasData())
	{
		return 0;
	}
	const int32 A = Match.Data().arena(TCHAR_TO_UTF8(*Present.Arenas[Index].Id));
	return A >= 0 ? A : 0;
}

int32 ABestiaSession::PresentArena(int32 Core) const
{
	if (!Match.HasData() || Core < 0 || Core >= Match.Data().narenas)
	{
		return 0;
	}
	const FString Name = UTF8_TO_TCHAR(Match.Data().arenas[Core].name);
	const int32 I = Present.ArenaIndex(Name);
	return I >= 0 ? I : 0;
}

void ABestiaSession::ApplyArena(int32 Index, bool bForce)
{
	if (!Present.Arenas.IsValidIndex(Index) || (Index == CurArena && CurStyle == Settings.Style && !bForce))
	{
		return;
	}
	const FBestiaArena& A = Present.Arenas[Index];
	CurArena = Index;
	CurStyle = Settings.Style;
	const FName On(*(TEXT("arena_") + A.Id));
	const FString Style = FBestiaSettings::StyleName(Settings.Style);
	// one dynamic material per part of this arena, the generated texture of the art style when ue assets imported it
	TMap<FName, UMaterialInstanceDynamic*> PartMid;
	for (AActor* Actor : ArenaActors)
	{
		if (!Actor)
		{
			continue;
		}
		const bool bShow = Actor->Tags.Contains(On);
		Actor->SetActorHiddenInGame(!bShow);
		if (!bShow)
		{
			continue;
		}
		AStaticMeshActor* Sm = Cast<AStaticMeshActor>(Actor);
		if (!Sm)
		{
			continue;
		}
		for (const TCHAR* Part : PartNames)
		{
			const FName Tag(*(FString(TEXT("part_")) + Part));
			if (!Actor->Tags.Contains(Tag))
			{
				continue;
			}
			UStaticMeshComponent* C = Sm->GetStaticMeshComponent();
			UMaterialInstanceDynamic*& Mid = PartMid.FindOrAdd(Tag);
			if (!Mid)
			{
				UMaterialInterface* Base = C->GetMaterial(0);
				if (UMaterialInstanceDynamic* Already = Cast<UMaterialInstanceDynamic>(Base))
				{
					Base = Already->Parent;
				}
				Mid = UMaterialInstanceDynamic::Create(Base, this);
				ArenaMids.Add(Mid);
				const FString Name = FString::Printf(TEXT("T_%s_%s_%s"), *A.Id, *Style, Part);
				const FString Package = FString::Printf(TEXT("/Game/Arenas/%s/%s"), *A.Id, *Name);
				UTexture2D* Tex = FPackageName::DoesPackageExist(Package) ? LoadObject<UTexture2D>(nullptr, *(Package + TEXT(".") + Name)) : nullptr;
				if (Tex)
				{
					Mid->SetTextureParameterValue(TEXT("Tex"), Tex);
					Mid->SetVectorParameterValue(TEXT("Color"), FCString::Strcmp(Part, TEXT("backdrop")) == 0 ? FLinearColor(1.1f, 1.1f, 1.1f) : FLinearColor(0.9f, 0.9f, 0.9f));
				}
				const float Tile = FCString::Strcmp(Part, TEXT("floor")) == 0 ? A.FloorTile : A.WallTile;
				if (FCString::Strcmp(Part, TEXT("backdrop")) == 0)
				{
					Mid->SetVectorParameterValue(TEXT("Tile"), FLinearColor(A.BackdropTile.X, A.BackdropTile.Y, 0, 0));
				}
				else if (FCString::Strcmp(Part, TEXT("floor")) == 0)
				{
					Mid->SetVectorParameterValue(TEXT("Tile"), FLinearColor(Tile, Tile, 0, 0));
				}
			}
			C->SetMaterial(0, Mid);
		}
	}
	// light and air of the arena
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		It->SetActorRotation(FRotator(A.SunPitch, A.SunYaw, 0));
		if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
		{
			L->SetIntensity(A.SunIntensity);
			L->SetLightColor(A.SunColor);
		}
	}
	for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It)
	{
		It->GetLightComponent()->SetIntensity(A.SkyIntensity);
	}
	for (TActorIterator<APointLight> It(GetWorld()); It; ++It)
	{
		if (UPointLightComponent* L = Cast<UPointLightComponent>(It->GetLightComponent()))
		{
			L->SetIntensity(A.FillIntensity);
			L->SetLightColor(A.FillColor);
		}
	}
	for (TActorIterator<AExponentialHeightFog> It(GetWorld()); It; ++It)
	{
		It->GetComponent()->SetFogDensity(A.FogDensity);
		It->GetComponent()->SetFogInscatteringColor(A.FogColor);
	}
	// arena reverb: a hall rings longer than an open roof
	if (Reverb)
	{
		Reverb->Density = A.ReverbDensity;
		Reverb->Diffusion = A.ReverbDiffusion;
		Reverb->DecayTime = A.ReverbDecay;
		Reverb->Gain = A.ReverbGain;
		Reverb->GainHF = 0.6f;
		UGameplayStatics::DeactivateReverbEffect(this, TEXT("arena"));
		UGameplayStatics::ActivateReverbEffect(this, Reverb, TEXT("arena"), 10.f, 1.f, 0.5f);
	}
	if (USoundClass* Master = LoadObject<USoundClass>(nullptr, TEXT("/Engine/EngineSounds/Master.Master")))
	{
		Master->Properties.Default2DReverbSendAmount = A.ReverbSend; // 2D sounds reach the reverb too
	}
	UE_LOG(LogBestiaCinema, Display, TEXT("BestiaArena %s (%s), style %s"), *A.Id, *A.Name, *Style);
	Event(TEXT("arena"), FString::Printf(TEXT("\"arena\":\"%s\",\"style\":\"%s\""), *A.Id, *Style));
}

// --------------------------------------------------------------------------------------------------------------- audio

void ABestiaSession::PlayLine(FName Key, float Volume, float Pitch)
{
	if (bPaused)
	{
		return;
	}
	if (const TObjectPtr<USoundBase>* Snd = NamedSounds.Find(Key))
	{
		UGameplayStatics::PlaySound2D(this, *Snd, Volume * Settings.Master, Pitch);
	}
}

void ABestiaSession::PlayUi(const TCHAR* Name)
{
	PlayLine(FName(FString(TEXT("ui/")) + Name), 0.5f * Settings.Sfx);
}

void ABestiaSession::Announce(const FString& Line)
{
	if (Line.IsEmpty() || !Settings.bAnnouncer || Mode == EBestiaMode::Training)
	{
		return;
	}
	Event(TEXT("announce"), FString::Printf(TEXT("\"line\":\"%s\""), *Line));
	AnnounceQueue.Add(FName(TEXT("announcer/") + Line));
	if (AnnounceQueue.Num() > 3)
	{
		AnnounceQueue.RemoveAt(0); // stale lines never pile up behind the action
	}
}

void ABestiaSession::TickAnnouncer()
{
	if (AnnounceQueue.Num() > 0 && GameFrame - LastAnnounce >= Present.AnnouncerGap)
	{
		PlayLine(AnnounceQueue[0], 0.9f * Settings.Voice);
		AnnounceQueue.RemoveAt(0);
		LastAnnounce = GameFrame;
	}
}

void ABestiaSession::PlayMusic(const FString& Name)
{
	if (Name == MusicNow)
	{
		return;
	}
	MusicNow = Name;
	if (MusicComp)
	{
		MusicComp->FadeOut(0.8f, 0.f);
		MusicComp = nullptr;
	}
	const TObjectPtr<USoundBase>* Snd = NamedSounds.Find(FName(TEXT("music/") + Name));
	if (!Snd)
	{
		return;
	}
	MusicComp = UGameplayStatics::CreateSound2D(this, *Snd, 1.f, 1.f, 0.f, nullptr, false, false);
	if (MusicComp)
	{
		MusicComp->bIsUISound = true; // keeps playing under the pause
		MusicComp->SetVolumeMultiplier(Settings.Master * Settings.Music * Present.MusicVolume);
		MusicComp->FadeIn(1.2f, 1.f);
	}
	Event(TEXT("music"), FString::Printf(TEXT("\"track\":\"%s\""), *Name));
}

// ------------------------------------------------------------------------------------------------------------ callouts

void ABestiaSession::Callout(const FString& Key, int32 Side)
{
	const FBestiaCalloutDef* D = Present.Callouts.Find(Key);
	if (!D || Mode == EBestiaMode::Film)
	{
		return;
	}
	Callouts.RemoveAll([Side](const FCallout& C) { return C.Side == Side; });
	FCallout& C = Callouts.AddDefaulted_GetRef();
	C.Text = D->Text;
	C.Color = D->Color;
	C.Side = Side;
	C.Frames = 50;
	Announce(D->Line);
	Event(TEXT("callout"), FString::Printf(TEXT("\"key\":\"%s\",\"side\":%d"), *Key, Side));
}

/**
 * What the presentation makes of one core step: callouts from the events, the hit bend the same frame, the rising
 * chain tone, the throw and big-move cameras and the trails. The core's events: EV_HIT, EV_COUNTER, EV_BLOCK,
 * EV_THROWN, EV_BREAK, EV_LAUNCH (M4), EV_WALL, EV_GROUND, EV_CRUMPLE, EV_GUARDBREAK and the cinematic flag (M5a,
 * handoff/M5-assets.md).
 */
void ABestiaSession::PresentEvents(const MatchState& Before)
{
	const MatchState& S = Match.State;
	const GameData& D = Match.Data();
	for (int32 I = 0; I < 2; ++I)
	{
		const FighterState& F = S.f[I];       // the one the event happened to
		const FighterState& A = S.f[1 - I];   // the other: the attacker of a hit
		const FighterDef& AD = D.fighters[A.def];
		const bool bHit = F.event == EV_HIT || F.event == EV_COUNTER || F.event == EV_LAUNCH || F.event == EV_GROUND || F.event == EV_CRUMPLE;
		if (bHit)
		{
			const MoveDef* M = A.move >= 0 && A.move < AD.nmoves ? &AD.moves[A.move] : nullptr;
			// hit bend: high hits snap the upper body back, mid and low fold it forward
			const float Deg = M && M->damage >= 15 ? Present.BendHeavy : Present.BendLight;
			const float Sign = M && M->level == LV_HIGH ? 1.f : -1.f;
			if (Bodies.IsValidIndex(I))
			{
				if (UBestiaAnimInstance* Anim = Cast<UBestiaAnimInstance>(Bodies[I]->GetAnimInstance()))
				{
					if (Anim->BendBones.Num() == 0)
					{
						Anim->SetupBend(Present.BendBones, Present.BendWeights);
					}
					Anim->BendDeg = Deg * Sign;
				}
			}
			if (F.event == EV_COUNTER)
			{
				Callout(TEXT("counter"), 1 - I);
			}
			else if (F.event == EV_LAUNCH)
			{
				Callout(TEXT("launch"), 1 - I);
			}
			else if (M && F.combo_hits <= 1 && AD.reach[A.move][F.def][0] > 0 && distance(S) * 100 >= AD.reach[A.move][F.def][0] * Present.CleanReachPct)
			{
				// clean hit: the move connects at the far end of its reach (the engine's own reading, no core rule)
				Callout(TEXT("clean"), 1 - I);
			}
			if (F.combo_hits >= 2)
			{
				PlayLine(TEXT("ui/chain_tone"), 0.45f * Settings.Sfx, FMath::Min(1.f + 0.09f * (F.combo_hits - 1), 2.2f));
			}
		}
		else if (F.event == EV_BREAK && (I == 0 || S.f[0].event != EV_BREAK))
		{
			Callout(TEXT("break"), I); // both fighters get the event: one callout (b003-14)
		}
		else if (F.event == EV_WALL)
		{
			Callout(TEXT("wall"), 1 - I);
			Announce(TEXT("wall"));
		}
		else if (F.event == EV_GUARDBREAK)
		{
			Callout(TEXT("guard_break"), 1 - I);
		}
		// throw camera from the first frame of a throw; big-move camera for the moves marked big (or the power context)
		const FighterState& B = Before.f[I];
		if (Mode != EBestiaMode::Training && Phase == EBestiaPhase::Fight)
		{
			if (F.state == FS_THROWING && B.state != FS_THROWING)
			{
				StartShot(EBestiaShot::Throw, THROW_ANIM + 10, I, false);
			}
			const FighterDef& FD = D.fighters[F.def];
			if (F.state == FS_ATTACK && F.mf == 1 && F.move >= 0 && F.move < FD.nmoves)
			{
				const MoveDef& M = FD.moves[F.move];
				if (Present.BigMoves.Contains(UTF8_TO_TCHAR(M.id)))
				{
					StartShot(EBestiaShot::Big, M.total + 8, I, false);
				}
			}
			// the core's cinematic flag (M5a): a landed power move gets the big-move camera for the flag's length
			if (S.cine == CI_POWER && Before.cine != CI_POWER && S.cine_who == I)
			{
				StartShot(EBestiaShot::Big, FMath::Max(S.cine_t, 30), I, false);
			}
		}
	}
}

// -------------------------------------------------------------------------------------------------------------- camera

void ABestiaSession::StartShot(EBestiaShot S, int32 Len, int32 Subject, bool bCut)
{
	if (S == Shot && Subject == ShotSubject && S != EBestiaShot::Fight)
	{
		ShotLen = FMath::Max(ShotLen, ShotFrames + Len);
		return;
	}
	if (!bCut && Camera)
	{
		BlendFromPos = CamPos;
		BlendFromLook = CamLook;
		BlendLeft = Present.CamBlend;
	}
	else
	{
		BlendLeft = 0;
	}
	Shot = S;
	ShotFrames = 0;
	ShotLen = FMath::Max(1, Len);
	ShotSubject = Subject;
	static const TCHAR* const Names[] = {TEXT("fight"), TEXT("intro"), TEXT("throw"), TEXT("big"), TEXT("ko"), TEXT("winner"), TEXT("select"), TEXT("arena"), TEXT("ending")};
	Event(TEXT("shot"), FString::Printf(TEXT("\"shot\":\"%s\",\"subject\":%d,\"len\":%d"), Names[static_cast<int32>(S)], Subject, Len));
}

void ABestiaSession::ShotCamera(EBestiaShot S, const MatchState& St, FVector& Pos, FVector& Look) const
{
	const int32 I = FMath::Clamp(ShotSubject, 0, 1);
	const FighterState& F = St.f[I];
	const FighterState& O = St.f[1 - I];
	const FVector Me = FBestiaRig::SimToWorld(F.x, F.y, F.z);
	const FVector Other = FBestiaRig::SimToWorld(O.x, O.y, O.z);
	const FVector Fwd = FacingOf(F);
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Fwd);
	const float T = static_cast<float>(ShotFrames);
	const float Chest = AnimConfig.Fighter(UTF8_TO_TCHAR(Match.Data().fighters[F.def].code)).ChestCm;
	switch (S)
	{
	case EBestiaShot::Intro:
	{
		// in front of the fighter, sliding round from its side to its face
		const float A = FMath::DegreesToRadians(55.f - 0.35f * T);
		const FVector Dir = (Fwd * FMath::Cos(A) + Side * FMath::Sin(A)).GetSafeNormal();
		Look = Me + FVector(0, 0, Chest);
		Pos = Look + Dir * Present.IntroDist + FVector(0, 0, 10.f - 0.15f * T);
		break;
	}
	case EBestiaShot::Throw:
	{
		// low and close from the side of the pair, turning a little
		const FVector Mid = (Me + Other) * 0.5;
		const FVector Axis = (Other - Me).GetSafeNormal2D();
		const FVector Perp = FVector::CrossProduct(FVector::UpVector, Axis) * (CamSide.Dot(FVector::CrossProduct(FVector::UpVector, Axis)) >= 0 ? 1.f : -1.f);
		const float A = FMath::DegreesToRadians(15.f + 0.6f * T);
		Look = Mid + FVector(0, 0, 90.f);
		Pos = Look + (Perp * FMath::Cos(A) + Axis * FMath::Sin(A)) * Present.ThrowDist + FVector(0, 0, -20.f);
		break;
	}
	case EBestiaShot::Big:
	{
		// over the attacker's shoulder towards the victim
		Look = Other + FVector(0, 0, 110.f);
		Pos = Me - Fwd * Present.BigDist * 0.6f + Side * Present.BigDist * 0.55f + FVector(0, 0, Chest + 40.f);
		break;
	}
	case EBestiaShot::Ko:
	{
		// the final hit in slow motion: low orbit round the victim
		const FVector V = FBestiaRig::SimToWorld(St.f[KoVictim].x, St.f[KoVictim].y, St.f[KoVictim].z);
		const FVector Axis = (V - FBestiaRig::SimToWorld(St.f[1 - KoVictim].x, 0, St.f[1 - KoVictim].z)).GetSafeNormal2D();
		const FVector Perp = FVector::CrossProduct(FVector::UpVector, Axis);
		const float A = FMath::DegreesToRadians(-35.f + 70.f * T / FMath::Max(1, KoReplayLen));
		Look = V + FVector(0, 0, 80.f);
		Pos = Look + (Perp * FMath::Cos(A) + Axis * FMath::Sin(A)) * Present.KoDist + FVector(0, 0, -10.f);
		break;
	}
	case EBestiaShot::Select:
		if (Phase == EBestiaPhase::Select || Phase == EBestiaPhase::Versus || Phase == EBestiaPhase::LadderMap)
		{
			// both fighters in the frame, whole bodies, claws included (b003-12)
			const FVector Mid = (Me + Other) * 0.5;
			const FVector Axis = (Other - Me).GetSafeNormal2D();
			const FVector Perp = FVector::CrossProduct(FVector::UpVector, Axis) * (CamSide.Dot(FVector::CrossProduct(FVector::UpVector, Axis)) >= 0 ? 1.f : -1.f);
			const float Sep = static_cast<float>(FVector::Dist2D(Me, Other));
			Look = Mid + FVector(0, 0, 105.f);
			Pos = Look + Perp * FMath::Max(560.f, Sep * 1.5f + 220.f) + FVector(0, 0, 40.f);
			break;
		}
		if (Phase == EBestiaPhase::MoveList)
		{
			// one fighter, shown right of the list panel on the left (b003-13)
			const float A = FMath::DegreesToRadians(25.f);
			const FVector Dir = (Fwd * FMath::Cos(A) + Side * FMath::Sin(A)).GetSafeNormal();
			const float Dist = 520.f;
			const FVector Right = FVector::CrossProduct(FVector::UpVector, -Dir).GetSafeNormal();
			Look = Me + FVector(0, 0, 100.f) - Right * (Dist * 0.32f);
			Pos = Look + Dir * Dist + FVector(0, 0, 30.f);
			break;
		}
		[[fallthrough]];
	case EBestiaShot::Winner:
	case EBestiaShot::Ending:
	{
		const float Dist = S == EBestiaShot::Winner ? Present.WinDist : (S == EBestiaShot::Select ? Present.IntroDist + 180.f : Present.WinDist + 80.f);
		const float A = FMath::DegreesToRadians((S == EBestiaShot::Select ? 25.f : 35.f) - (S == EBestiaShot::Select ? 0.f : 0.12f * T));
		const FVector Dir = (Fwd * FMath::Cos(A) + Side * FMath::Sin(A)).GetSafeNormal();
		Look = Me + FVector(0, 0, Chest);
		Pos = Look + Dir * Dist + FVector(0, 0, S == EBestiaShot::Ending ? 60.f : 15.f);
		break;
	}
	case EBestiaShot::ArenaTour:
	{
		const float A = 0.004f * static_cast<float>(GameFrame);
		Look = FVector(0, 0, 150.f);
		Pos = FVector(FMath::Cos(A) * 1300.f, FMath::Sin(A) * 1300.f, 420.f);
		break;
	}
	default:
		break;
	}
}

// --------------------------------------------------------------------------------------------------------- KO replay

void ABestiaSession::StartKoReplay(int32 Victim)
{
	if (History.Num() < 4)
	{
		return;
	}
	KoVictim = Victim;
	const int32 Frames = FMath::Min(Present.KoReplayFrames, History.Num() - 1);
	KoReplayLen = Frames * Present.KoSlowmo;
	KoReplayLeft = KoReplayLen;
	bShowReplay = true;
	ReplayShow = History[History.Num() - 1 - Frames];
	StartShot(EBestiaShot::Ko, KoReplayLen, Victim, true);
	PlayLine(TEXT("ui/slowmo"), 0.6f * Settings.Sfx);
	Event(TEXT("ko_replay"), FString::Printf(TEXT("\"victim\":%d,\"frames\":%d"), Victim, KoReplayLen));
}

// -------------------------------------------------------------------------------------------------------------- trails

void ABestiaSession::UpdateTrails()
{
	const MatchState& S = ShownState();
	const GameData& D = Match.Data();
	for (int32 I = 0; I < 2 && I < TrailMeshes.Num(); ++I)
	{
		const FighterState& F = S.f[I];
		const FighterDef& FD = D.fighters[F.def];
		const bool bSwing = Settings.bTrails && Phase == EBestiaPhase::Fight && F.state == FS_ATTACK && F.move >= 0 && F.move < FD.nmoves &&
			F.mf >= FD.moves[F.move].startup - 4 && F.mf <= FD.moves[F.move].startup + FD.moves[F.move].active + 2 && !bPaused;
		if (bSwing)
		{
			// the tip of the limb, where the hit capsule ends (the same point sparks fly from)
			const MoveDef& M = FD.moves[F.move];
			FVector P;
			if (M.nhit > 0)
			{
				const HitDef& H = M.hit[0];
				const Local L = FD.pose[M.ctx][H.bone];
				P = FBestiaRig::LocalToWorld(F, L.f + H.len, L.u, L.s);
			}
			else
			{
				P = FBestiaRig::SimToWorld(F.x, F.y, F.z) + FVector(0, 0, 110);
			}
			if (Trail[I].Num() == 0 || !Trail[I].Last().Equals(P, 0.5f))
			{
				Trail[I].Add(P);
			}
			if (Trail[I].Num() > Present.TrailFrames)
			{
				Trail[I].RemoveAt(0);
			}
		}
		else if (Trail[I].Num() > 0 && !bPaused)
		{
			Trail[I].RemoveAt(0); // the trail shrinks away after the swing
		}
		TArray<FTransform> X;
		for (int32 K = 1; K < Trail[I].Num(); ++K)
		{
			const FVector A = Trail[I][K - 1], B = Trail[I][K];
			const FVector Dir = B - A;
			const float Len = Dir.Size();
			if (Len < 1.f)
			{
				continue;
			}
			const float Thick = 0.025f + 0.07f * K / Trail[I].Num();
			X.Add(FTransform(FRotationMatrix::MakeFromX(Dir / Len).ToQuat(), (A + B) * 0.5, FVector(Len / 100.f, Thick, Thick * 0.4f)));
		}
		UInstancedStaticMeshComponent* C = TrailMeshes[I];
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

// ------------------------------------------------------------------------------------------------------- screen poses

void ABestiaSession::PoseForScreen()
{
	bOverride[0] = bOverride[1] = false;
	const GameData& D = Match.Data();
	auto Loop = [&](int32 Side, const FString& Name, int32 Frame, bool bLoop = true) {
		const int32 Def = Match.State.f[Side].def;
		if (!ClipSets.IsValidIndex(Def))
		{
			return;
		}
		const FBestiaClipSet& Set = ClipSets[Def];
		UAnimSequence* Clip = Set.Find(Name);
		for (const TCHAR* Fallback : {TEXT("select"), TEXT("intro"), TEXT("idle")})
		{
			Clip = Clip ? Clip : Set.Find(Fallback);
		}
		if (!Clip)
		{
			return;
		}
		const float N = FMath::Max(1.f, static_cast<float>(Clip->GetNumberOfSampledKeys()));
		bOverride[Side] = true;
		OverridePick[Side].Clip = Clip;
		OverridePick[Side].Frame = bLoop ? FMath::Fmod(static_cast<float>(Frame), N) : FMath::Min(static_cast<float>(Frame), N - 1.f);
		OverridePick[Side].Key = FName(*Name);
		OverridePick[Side].Instance = 0;
	};
	switch (Phase)
	{
	case EBestiaPhase::Select:
	case EBestiaPhase::Versus:
	case EBestiaPhase::LadderMap:
		Loop(0, TEXT("select"), PhaseFrames);
		Loop(1, TEXT("select_b"), PhaseFrames);
		break;
	case EBestiaPhase::Arena:
		Loop(0, TEXT("wait"), PhaseFrames);
		Loop(1, TEXT("wait"), PhaseFrames);
		break;
	case EBestiaPhase::MoveList:
		if (bGallery && GalleryNames.IsValidIndex(GalleryIndex))
		{
			Loop(0, GalleryNames[GalleryIndex], GalleryFrame, false);
		}
		else
		{
			const TArray<FBestiaMoveRow>* Rows = Present.MoveRows.Find(UTF8_TO_TCHAR(D.fighters[Match.State.f[0].def].code));
			if (Rows && Rows->IsValidIndex(MoveListIndex))
			{
				Loop(0, (*Rows)[MoveListIndex].Short, PhaseFrames % 150);
			}
		}
		Loop(1, TEXT("idle"), PhaseFrames);
		break;
	case EBestiaPhase::Ending:
		Loop(0, (PhaseFrames / 240) % 2 == 0 ? TEXT("win_b") : TEXT("taunt"), PhaseFrames);
		Loop(1, TEXT("lose"), PhaseFrames, false);
		break;
	case EBestiaPhase::Winner:
	{
		// the M5a presentation clips: the winner's second win pose, the loser's defeat
		const int32 Wn = FMath::Clamp(Match.State.winner, 0, 1);
		if (Match.State.winner >= 0 && Match.State.winner < 2)
		{
			Loop(Wn, TEXT("win_b"), PhaseFrames, false);
			if (Match.State.f[1 - Wn].health > 0)
			{
				Loop(1 - Wn, TEXT("lose"), PhaseFrames, false); // a knocked-out loser stays down
			}
		}
		break;
	}
	default:
		break;
	}
}

#include "BestiaPresent.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#include "BestiaSim/Ai.h"

using namespace bestia;

DEFINE_LOG_CATEGORY_STATIC(LogBestiaPresent, Log, All);

namespace
{
	TSharedPtr<FJsonObject> PReadJson(const FString& Path)
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (FFileHelper::LoadFileToString(Text, *Path))
		{
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root);
		}
		return Root;
	}

	FLinearColor PColor(const TSharedPtr<FJsonObject>& O, const FString& Field, const FLinearColor& Def)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (O.IsValid() && O->TryGetArrayField(Field, A) && A->Num() >= 3)
		{
			return FLinearColor((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
		}
		return Def;
	}

	float PNum(const TSharedPtr<FJsonObject>& O, const FString& Field, float Def)
	{
		double V = Def;
		if (O.IsValid())
		{
			O->TryGetNumberField(Field, V);
		}
		return static_cast<float>(V);
	}

	TArray<FString> PStrings(const TSharedPtr<FJsonObject>& O, const FString& Field)
	{
		TArray<FString> Out;
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (O.IsValid() && O->TryGetArrayField(Field, A))
		{
			for (const TSharedPtr<FJsonValue>& V : *A)
			{
				Out.Add(V->AsString());
			}
		}
		return Out;
	}

	TSharedPtr<FJsonObject> PObj(const TSharedPtr<FJsonObject>& O, const FString& Field)
	{
		const TSharedPtr<FJsonObject>* P = nullptr;
		return O.IsValid() && O->TryGetObjectField(Field, P) ? *P : nullptr;
	}
}

bool FBestiaPresentConfig::Load(const FString& DataDir, FString& Error)
{
	const TSharedPtr<FJsonObject> Root = PReadJson(DataDir / TEXT("anim/present.json"));
	if (!Root.IsValid())
	{
		Error = TEXT("Data/anim/present.json missing or broken");
		return false;
	}
	if (const TSharedPtr<FJsonObject> C = PObj(Root, TEXT("callouts")))
	{
		for (const auto& Kv : C->Values)
		{
			const TSharedPtr<FJsonObject> O = Kv.Value->AsObject();
			FBestiaCalloutDef& D = Callouts.Add(FString(*Kv.Key));
			D.Text = O->GetStringField(TEXT("text"));
			O->TryGetStringField(TEXT("line"), D.Line);
			D.Color = PColor(O, TEXT("color"), FLinearColor::White);
		}
	}
	CleanReachPct = static_cast<int32>(PNum(Root, TEXT("clean_reach_pct"), 82));
	AnnouncerGap = static_cast<int32>(PNum(Root, TEXT("announcer_gap_frames"), 50));
	if (const TSharedPtr<FJsonObject> B = PObj(Root, TEXT("bend")))
	{
		for (const FString& S : PStrings(B, TEXT("bones")))
		{
			BendBones.Add(FName(*S));
		}
		const TArray<TSharedPtr<FJsonValue>>* W = nullptr;
		if (B->TryGetArrayField(TEXT("weights"), W))
		{
			for (const TSharedPtr<FJsonValue>& V : *W)
			{
				BendWeights.Add(V->AsNumber());
			}
		}
		const TSharedPtr<FJsonObject> Deg = PObj(B, TEXT("degrees"));
		BendLight = PNum(Deg, TEXT("light"), 14);
		BendHeavy = PNum(Deg, TEXT("heavy"), 24);
		BendFrames = static_cast<int32>(PNum(B, TEXT("frames"), 12));
	}
	if (const TSharedPtr<FJsonObject> T = PObj(Root, TEXT("trails")))
	{
		TrailFrames = static_cast<int32>(PNum(T, TEXT("frames"), 9));
		for (const auto& Kv : T->Values)
		{
			if (Kv.Value->Type == EJson::Array)
			{
				TrailColor.Add(FString(*Kv.Key), PColor(T, FString(*Kv.Key), FLinearColor::White));
			}
		}
	}
	if (const TSharedPtr<FJsonObject> Cam = PObj(Root, TEXT("camera")))
	{
		ThrowDist = PNum(Cam, TEXT("throw_dist"), ThrowDist);
		BigDist = PNum(Cam, TEXT("big_dist"), BigDist);
		KoDist = PNum(Cam, TEXT("ko_dist"), KoDist);
		WinDist = PNum(Cam, TEXT("win_dist"), WinDist);
		IntroDist = PNum(Cam, TEXT("intro_dist"), IntroDist);
		KoReplayFrames = static_cast<int32>(PNum(Cam, TEXT("ko_replay_frames"), KoReplayFrames));
		KoSlowmo = FMath::Max(1, static_cast<int32>(PNum(Cam, TEXT("ko_slowmo"), KoSlowmo)));
		CamBlend = FMath::Max(1, static_cast<int32>(PNum(Cam, TEXT("blend_frames"), CamBlend)));
	}
	for (const FString& S : PStrings(Root, TEXT("big_moves")))
	{
		BigMoves.Add(S);
	}
	if (const TSharedPtr<FJsonObject> M = PObj(Root, TEXT("music")))
	{
		M->TryGetStringField(TEXT("title"), TitleMusic);
		M->TryGetStringField(TEXT("ending"), EndingMusic);
		MusicVolume = PNum(M, TEXT("volume"), MusicVolume);
	}
	const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
	if (Root->TryGetArrayField(TEXT("ladder"), L))
	{
		for (const TSharedPtr<FJsonValue>& V : *L)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			FBestiaLadderStep& S = Ladder.AddDefaulted_GetRef();
			O->TryGetStringField(TEXT("opponent"), S.Opponent);
			O->TryGetStringField(TEXT("ai"), S.Ai);
			O->TryGetStringField(TEXT("arena"), S.Arena);
		}
	}
	if (const TSharedPtr<FJsonObject> F = PObj(Root, TEXT("film")))
	{
		FilmCandidates = FMath::Clamp(static_cast<int32>(PNum(F, TEXT("candidates"), 16)), 1, 64);
		FilmSlowmo = FMath::Max(1, static_cast<int32>(PNum(F, TEXT("slowmo"), 2)));
	}

	// arenas, dome first (the arena of M4), the rest by name
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(DataDir / TEXT("anim/arenas/*.json")), true, false);
	Files.Sort([](const FString& A, const FString& B) { return A != B && (A == TEXT("dome.json") || (B != TEXT("dome.json") && A < B)); });
	for (const FString& File : Files)
	{
		const TSharedPtr<FJsonObject> A = PReadJson(DataDir / TEXT("anim/arenas") / File);
		if (!A.IsValid())
		{
			UE_LOG(LogBestiaPresent, Warning, TEXT("arena %s does not parse"), *File);
			continue;
		}
		FBestiaArena& R = Arenas.AddDefaulted_GetRef();
		R.Id = A->GetStringField(TEXT("id"));
		R.Name = A->GetStringField(TEXT("name"));
		A->TryGetStringField(TEXT("music"), R.Music);
		R.FloorTile = PNum(A, TEXT("floor_tile"), R.FloorTile);
		R.WallTile = PNum(A, TEXT("wall_tile"), R.WallTile);
		const TArray<TSharedPtr<FJsonValue>>* BT = nullptr;
		if (A->TryGetArrayField(TEXT("backdrop_tile"), BT) && BT->Num() == 2)
		{
			R.BackdropTile = FVector2D((*BT)[0]->AsNumber(), (*BT)[1]->AsNumber());
		}
		const TSharedPtr<FJsonObject> Li = PObj(A, TEXT("light"));
		R.SunPitch = PNum(Li, TEXT("sun_pitch"), R.SunPitch);
		R.SunYaw = PNum(Li, TEXT("sun_yaw"), R.SunYaw);
		R.SunIntensity = PNum(Li, TEXT("sun_intensity"), R.SunIntensity);
		R.SunColor = PColor(Li, TEXT("sun_color"), R.SunColor);
		R.SkyIntensity = PNum(Li, TEXT("sky_intensity"), R.SkyIntensity);
		R.FillIntensity = PNum(Li, TEXT("fill_intensity"), R.FillIntensity);
		R.FillColor = PColor(Li, TEXT("fill_color"), R.FillColor);
		R.FogDensity = PNum(Li, TEXT("fog_density"), R.FogDensity);
		R.FogColor = PColor(Li, TEXT("fog_color"), R.FogColor);
		const TSharedPtr<FJsonObject> Rv = PObj(A, TEXT("reverb"));
		R.ReverbDecay = PNum(Rv, TEXT("decay_s"), R.ReverbDecay);
		R.ReverbDensity = PNum(Rv, TEXT("density"), R.ReverbDensity);
		R.ReverbDiffusion = PNum(Rv, TEXT("diffusion"), R.ReverbDiffusion);
		R.ReverbGain = PNum(Rv, TEXT("gain"), R.ReverbGain);
		R.ReverbSend = PNum(Rv, TEXT("send"), R.ReverbSend);
	}

	if (const TSharedPtr<FJsonObject> E = PReadJson(DataDir / TEXT("texts/endings.json")))
	{
		for (const auto& Kv : E->Values)
		{
			if (Kv.Value->Type != EJson::Object)
			{
				continue;
			}
			Quotes.Add(FString(*Kv.Key), PStrings(Kv.Value->AsObject(), TEXT("quotes")));
			Endings.Add(FString(*Kv.Key), PStrings(Kv.Value->AsObject(), TEXT("ending")));
		}
	}

	// the move list straight from the move files
	TArray<FString> Dirs;
	IFileManager::Get().FindFiles(Dirs, *(DataDir / TEXT("moves/*")), false, true);
	for (const FString& Code : Dirs)
	{
		TArray<FString> MoveFiles;
		IFileManager::Get().FindFiles(MoveFiles, *(DataDir / TEXT("moves") / Code / TEXT("*.json")), true, false);
		TArray<FBestiaMoveRow>& Rows = MoveRows.Add(Code);
		for (const FString& File : MoveFiles)
		{
			const TSharedPtr<FJsonObject> M = PReadJson(DataDir / TEXT("moves") / Code / File);
			if (!M.IsValid())
			{
				continue;
			}
			FBestiaMoveRow& R = Rows.AddDefaulted_GetRef();
			R.Id = M->GetStringField(TEXT("id"));
			R.Short = FPaths::GetBaseFilename(File);
			M->TryGetStringField(TEXT("context"), R.Context);
			M->TryGetStringField(TEXT("input"), R.Input);
			M->TryGetStringField(TEXT("level"), R.Level);
			R.Damage = static_cast<int32>(PNum(M, TEXT("damage"), 0));
			const TSharedPtr<FJsonObject> Fr = PObj(M, TEXT("frames"));
			R.Startup = static_cast<int32>(PNum(Fr, TEXT("startup"), 0));
			R.Active = static_cast<int32>(PNum(Fr, TEXT("active"), 0));
			R.Recovery = static_cast<int32>(PNum(Fr, TEXT("recovery"), 0));
			R.bBig = BigMoves.Contains(R.Id) || R.Context == TEXT("power");
		}
		// stand, crouch, jump ... in the order of the contexts, then by input
		static const TArray<FString> Order = {TEXT("stand"), TEXT("crouch"), TEXT("jump"), TEXT("sidestep"), TEXT("dash"), TEXT("wakeup"), TEXT("chain"), TEXT("power"), TEXT("throw")};
		Rows.Sort([](const FBestiaMoveRow& A, const FBestiaMoveRow& B) {
			const int32 IA = Order.IndexOfByKey(A.Context), IB = Order.IndexOfByKey(B.Context);
			return IA != IB ? (IA < 0 ? 99 : IA) < (IB < 0 ? 99 : IB) : A.Id < B.Id;
		});
	}
	return true;
}

int32 FBestiaPresentConfig::ArenaIndex(const FString& Id) const
{
	for (int32 K = 0; K < Arenas.Num(); ++K)
	{
		if (Arenas[K].Id == Id)
		{
			return K;
		}
	}
	return Arenas.Num() > 0 ? 0 : -1;
}

// ------------------------------------------------------------------------------------------------------------ settings

void FBestiaSettings::ResetKeys()
{
	ResetKeys(0);
	ResetKeys(1);
}

void FBestiaSettings::ResetKeys(int32 P)
{
	Keys[P].SetNum(static_cast<int32>(EBestiaBind::Count));
	if (P == 0)
	{
		Keys[0] = {EKeys::A, EKeys::D, EKeys::W, EKeys::S, EKeys::U, EKeys::I, EKeys::J, EKeys::K, EKeys::L};
	}
	else
	{
		Keys[1] = {EKeys::Left, EKeys::Right, EKeys::Up, EKeys::Down, EKeys::NumPadFour, EKeys::NumPadFive, EKeys::NumPadOne, EKeys::NumPadTwo, EKeys::NumPadZero};
	}
}

const TCHAR* FBestiaSettings::StyleName(int32 S)
{
	static const TCHAR* const Names[] = {TEXT("anime"), TEXT("pbr"), TEXT("lowpoly")};
	return Names[FMath::Clamp(S, 0, NumStyles - 1)];
}

const TCHAR* FBestiaSettings::BindName(EBestiaBind B)
{
	static const TCHAR* const Names[] = {TEXT("Left"), TEXT("Right"), TEXT("Up / jump"), TEXT("Down / crouch"), TEXT("Left punch"), TEXT("Right punch"),
		TEXT("Left kick"), TEXT("Right kick"), TEXT("Block button")};
	return Names[FMath::Clamp(static_cast<int32>(B), 0, static_cast<int32>(EBestiaBind::Count) - 1)];
}

FString FBestiaSettings::Path()
{
	return FPaths::ProjectSavedDir() / TEXT("Bestia/settings.json");
}

FString FBestiaSettings::ToJson() const
{
	TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetNumberField(TEXT("master"), Master);
	O->SetNumberField(TEXT("music"), Music);
	O->SetNumberField(TEXT("sfx"), Sfx);
	O->SetNumberField(TEXT("voice"), Voice);
	O->SetBoolField(TEXT("announcer"), bAnnouncer);
	O->SetBoolField(TEXT("block_button"), bBlockButton);
	O->SetBoolField(TEXT("ko_slowmo"), bKoSlowmo);
	O->SetBoolField(TEXT("trails"), bTrails);
	O->SetStringField(TEXT("style"), StyleName(Style));
	O->SetNumberField(TEXT("ai"), Ai);
	for (int32 P = 0; P < 2; ++P)
	{
		TArray<TSharedPtr<FJsonValue>> A;
		for (const FKey& K : Keys[P])
		{
			A.Add(MakeShared<FJsonValueString>(K.GetFName().ToString()));
		}
		O->SetArrayField(P == 0 ? TEXT("keys_p1") : TEXT("keys_p2"), A);
	}
	FString Out;
	FJsonSerializer::Serialize(O, TJsonWriterFactory<>::Create(&Out));
	return Out;
}

bool FBestiaSettings::FromJson(const FString& Json)
{
	TSharedPtr<FJsonObject> O;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), O) || !O.IsValid())
	{
		return false;
	}
	Master = FMath::Clamp(PNum(O, TEXT("master"), Master), 0.f, 1.f);
	Music = FMath::Clamp(PNum(O, TEXT("music"), Music), 0.f, 1.f);
	Sfx = FMath::Clamp(PNum(O, TEXT("sfx"), Sfx), 0.f, 1.f);
	Voice = FMath::Clamp(PNum(O, TEXT("voice"), Voice), 0.f, 1.f);
	O->TryGetBoolField(TEXT("announcer"), bAnnouncer);
	O->TryGetBoolField(TEXT("block_button"), bBlockButton);
	O->TryGetBoolField(TEXT("ko_slowmo"), bKoSlowmo);
	O->TryGetBoolField(TEXT("trails"), bTrails);
	FString S;
	if (O->TryGetStringField(TEXT("style"), S))
	{
		for (int32 K = 0; K < NumStyles; ++K)
		{
			Style = S == StyleName(K) ? K : Style;
		}
	}
	Ai = FMath::Clamp(static_cast<int32>(PNum(O, TEXT("ai"), Ai)), 0, 4);
	for (int32 P = 0; P < 2; ++P)
	{
		const TArray<FString> Names = PStrings(O, P == 0 ? TEXT("keys_p1") : TEXT("keys_p2"));
		if (Names.Num() != static_cast<int32>(EBestiaBind::Count))
		{
			continue;
		}
		for (int32 K = 0; K < Names.Num(); ++K)
		{
			const FKey Key{FName(*Names[K])};
			if (Key.IsValid())
			{
				Keys[P][K] = Key;
			}
		}
	}
	return true;
}

void FBestiaSettings::Load()
{
	FString Text;
	if (FFileHelper::LoadFileToString(Text, *Path()))
	{
		FromJson(Text);
	}
}

void FBestiaSettings::Save() const
{
	FFileHelper::SaveStringToFile(ToJson(), *Path());
}

// ---------------------------------------------------------------------------------------------------------------- film

TArray<FBestiaFilm::FCandidate> FBestiaFilm::Pick(FBestiaMatch& M, int32 N, uint64 FirstSeed, int32 P1, int32 P2, int32 AiLevel, int32 Arena)
{
	TArray<FCandidate> Out;
	for (int32 K = 0; K < N; ++K)
	{
		FCandidate C;
		C.Seed = FirstSeed + K;
		C.P1 = (K % 2 == 0) ? P1 : P2;
		C.P2 = (K % 2 == 0) ? P2 : P1;
		M.Who[0] = M.Who[1] = EBestiaSide::Ai;
		M.Start(C.P1, C.P2, C.Seed, Arena);
		M.SetSide(0, EBestiaSide::Ai, CK_AI, AiLevel);
		M.SetSide(1, EBestiaSide::Ai, CK_AI, AiLevel);
		int32 Score = 0, Steps = 0;
		uint32 Kinds = 0; // which core events the film shows at least once
		while (M.Step(0, 0) && ++Steps < 60 * 60 * 6)
		{
			const MatchState& S = M.State;
			for (int32 I = 0; I < 2; ++I)
			{
				const int32 Ev = S.f[I].event;
				Kinds |= Ev > 0 && Ev < 32 ? 1u << Ev : 0u;
				if (Ev == EV_COUNTER || Ev == EV_LAUNCH || Ev == EV_WALL || Ev == EV_CRUMPLE || Ev == EV_GUARDBREAK)
				{
					Score += Ev == EV_COUNTER ? 4 : 6;
					C.SlowFrames.Add(static_cast<int32>(M.Frames));
				}
				else if (Ev == EV_HIT)
				{
					Score += FMath::Min(S.f[I].combo_hits, 6);
				}
				else if (Ev == EV_THROWN || Ev == EV_GROUND)
				{
					Score += 3;
				}
			}
			if (S.cine == CI_POWER && S.cine_t == CINE_POWER)
			{
				Score += 8;
				C.SlowFrames.Add(static_cast<int32>(M.Frames));
			}
		}
		// variety: every rare kind of moment (wall, crumple, guard break, ground hit, throw) the film shows once
		for (const int32 Ev : {EV_WALL, EV_CRUMPLE, EV_GUARDBREAK, EV_GROUND, EV_THROWN})
		{
			Score += (Kinds & (1u << Ev)) ? 25 : 0;
		}
		const MatchState& S = M.State;
		// close matches are better: every round played, a KO rather than the timer, a comeback in the last round
		Score += 12 * (S.f[0].wins + S.f[1].wins);
		Score -= 15 * S.timeouts;
		if (S.winner >= 0 && S.winner < 2)
		{
			const int32 Left = S.f[S.winner].health * 100 / FMath::Max(1, M.Data().fighters[S.f[S.winner].def].health);
			Score += Left < 30 ? 20 : (Left < 60 ? 8 : 0);
		}
		C.Score = Score;
		C.Kinds = Kinds;
		C.Replay = M.RecordingText();
		Out.Add(MoveTemp(C));
	}
	Out.StableSort([](const FCandidate& A, const FCandidate& B) { return A.Score > B.Score; });
	// the best first, then the matches that add a rare moment the films before them did not show (wall, crumple,
	// guard break, ground hit, throw), so "next film" goes through every kind of moment; the rest by score
	const uint32 Rare = (1u << EV_WALL) | (1u << EV_CRUMPLE) | (1u << EV_GUARDBREAK) | (1u << EV_GROUND) | (1u << EV_THROWN);
	uint32 Shown = Out.Num() ? Out[0].Kinds & Rare : 0u;
	for (int32 At = 1; At < Out.Num(); ++At)
	{
		int32 Best = -1, BestNew = 0;
		for (int32 K = At; K < Out.Num(); ++K)
		{
			const int32 New = FMath::CountBits(static_cast<uint64>(Out[K].Kinds & Rare & ~Shown));
			if (New > BestNew)
			{
				Best = K;
				BestNew = New;
			}
		}
		if (Best < 0)
		{
			break;
		}
		const FCandidate Picked = Out[Best];
		Out.RemoveAt(Best);
		Out.Insert(Picked, At);
		Shown |= Picked.Kinds & Rare;
	}
	return Out;
}

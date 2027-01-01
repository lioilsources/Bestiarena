// Screens and flow of ABestiaSession (M2 menus, M5b full flow): title, character select, arena select, VS screen,
// ladder map, winner page, results, ending, move list with the clip gallery, settings and key rebinding; the HUD of
// all of them; the showcase autopilot that tours everything for the M5 recording.
#include "BestiaSession.h"

#include "Animation/AnimSequence.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"

#include "BestiaInput.h"

DEFINE_LOG_CATEGORY_STATIC(LogBestiaFlow, Log, All);

using namespace bestia;

namespace
{
	constexpr int32 VersusHold = 150;   // frames of the VS screen
	constexpr int32 WinnerHold = 240;   // the winner page moves on by itself after this
	constexpr int32 EndingPageFrames = 260;   // frames per ending page
	constexpr int32 ResultHoldFrames = 90;    // the result stays readable: a mashed button does not skip it (b001-08)
	const TCHAR* const HudDummyNames[] = {TEXT("stand"), TEXT("crouch"), TEXT("block"), TEXT("crouch block"), TEXT("jump"), TEXT("CPU medium")};

	const TCHAR* const TitleItems[] = {TEXT("Ladder"), TEXT("Versus CPU"), TEXT("2 Players"), TEXT("Training"), TEXT("Film"), TEXT("Demo (CPU vs CPU)"),
		TEXT("Move list"), TEXT("Settings"), TEXT("Quit")};
	constexpr int32 NumTitle = UE_ARRAY_COUNT(TitleItems);
	enum ETitle { T_Ladder, T_Vs, T_Versus, T_Training, T_Film, T_Demo, T_Moves, T_Settings, T_Quit };
	enum ESettingsRow { S_Master, S_Music, S_Sfx, S_Voice, S_Announcer, S_Block, S_Slowmo, S_Trails, S_Style, S_Ai, S_KeysP1, S_KeysP2, S_Back, S_Count };

	void HudBox(UCanvas* C, float X, float Y, float W, float H, const FLinearColor& Color)
	{
		FCanvasTileItem T(FVector2D(X, Y), GWhiteTexture, FVector2D(W, H), Color);
		T.BlendMode = SE_BLEND_Translucent;
		C->DrawItem(T);
	}

	void HudText(UCanvas* C, const FString& S, float X, float Y, float Scale, const FLinearColor& Color, float Align = 0.f, UFont* Font = nullptr)
	{
		// the medium font is small: at 720p its lines were about 7 px high (b003-11), so it never goes below 15 px
		if (Font && Font != GEngine->GetLargeFont())
		{
			Scale = FMath::Max(Scale * 1.35f, 15.f / FMath::Max(1.f, static_cast<float>(Font->GetMaxCharHeight())));
		}
		Font = Font ? Font : GEngine->GetLargeFont();
		float W = 0, H = 0;
		C->TextSize(Font, S, W, H, Scale, Scale);
		FCanvasTextItem T(FVector2D(X - W * Align, Y), FText::FromString(S), Font, Color);
		T.Scale = FVector2D(Scale, Scale);
		T.EnableShadow(FLinearColor(0, 0, 0, 0.8f));
		C->DrawItem(T);
	}

	FString OnOff(bool B) { return B ? TEXT("on") : TEXT("off"); }
	FString Pct(float V) { return FString::Printf(TEXT("%d %%"), FMath::RoundToInt(V * 100.f)); }
}

// ---------------------------------------------------------------------------------------------------------------- flow

void ABestiaSession::SetPhase(EBestiaPhase P)
{
	const EBestiaPhase Old = Phase;
	Phase = P;
	if (P != EBestiaPhase::Fight)
	{
		bPaused = false;
		bShowReplay = false;
		KoReplayLeft = 0;
	}
	if (P == Old)
	{
		return;
	}
	Event(TEXT("screen"), FString::Printf(TEXT("\"screen\":%d"), static_cast<int32>(P)));
	auto Stage = [this](int32 A, int32 B) {
		// fighters stand at their start marks for the screens; nothing steps
		Match.Who[0] = Match.Who[1] = EBestiaSide::Ai;
		Match.Start(A, B, Match.Seed);
		RigMem[0] = RigMem[1] = FBestiaRigMemory();
	};
	switch (P)
	{
	case EBestiaPhase::Title:
		PlayMusic(Present.TitleMusic);
		StartShot(EBestiaShot::Fight, 1, 0, false);
		ApplyArena(ArenaSel);
		break;
	case EBestiaPhase::Select:
		PlayMusic(Present.TitleMusic);
		Stage(SelFighter[0], SelFighter[1]);
		StartShot(EBestiaShot::Select, 1, 0, false);
		Announce(TEXT("choose"));
		break;
	case EBestiaPhase::Arena:
	case EBestiaPhase::Settings:
	case EBestiaPhase::Keys:
	case EBestiaPhase::LadderMap:
		StartShot(EBestiaShot::ArenaTour, 1, 0, false);
		if (P == EBestiaPhase::LadderMap)
		{
			Stage(SelFighter[0], SelFighter[1]);
			Announce(LadderStep + 1 == Present.Ladder.Num() ? TEXT("final_battle") : TEXT("next"));
		}
		break;
	case EBestiaPhase::Versus:
		Stage(SelFighter[0], SelFighter[1]);
		StartShot(EBestiaShot::Fight, 1, 0, true);
		Announce(TEXT("versus"));
		break;
	case EBestiaPhase::MoveList:
		Stage(MoveListFighter, (MoveListFighter + 1) % FMath::Max(1, Match.Data().nfighters));
		StartShot(EBestiaShot::Select, 1, 0, false);
		break;
	case EBestiaPhase::Ending:
		PlayMusic(Present.EndingMusic);
		Stage(LadderFighter, (LadderFighter + 1) % FMath::Max(1, Match.Data().nfighters));
		StartShot(EBestiaShot::Ending, 1, 0, true);
		EndingPage = 0;
		Announce(TEXT("ladder_clear"));
		break;
	default:
		break;
	}
}

void ABestiaSession::ReadMenuInput()
{
	MenuIn = FMenuIn();
	if (const FBestiaInput* In = FBestiaInput::Get())
	{
		MenuIn.Up = In->PressedAny(EBestiaAction::Up);
		MenuIn.Down = In->PressedAny(EBestiaAction::Down);
		MenuIn.Left = In->PressedAny(EBestiaAction::Left);
		MenuIn.Right = In->PressedAny(EBestiaAction::Right);
		MenuIn.Ok = In->PressedAny(EBestiaAction::Confirm);
		MenuIn.Back = In->PressedAny(EBestiaAction::Back);
	}
}

void ABestiaSession::BeginFighterIntros()
{
	FighterIntro = 200;
	IntroFrames = 0;
	Message.Reset();
	MessageFrames = 0;
	StartShot(EBestiaShot::Intro, 100, 0, true);
}

int32 ABestiaSession::LadderOpponent(int32 Step) const
{
	const GameData& D = Match.Data();
	const int32 NF = FMath::Max(1, D.nfighters);
	if (!Present.Ladder.IsValidIndex(Step) || NF < 2)
	{
		return LadderFighter;
	}
	const FString& Name = Present.Ladder[Step].Opponent;
	if (const int32 Named = D.fighter(TCHAR_TO_UTF8(*Name)); Named >= 0)
	{
		return Named;
	}
	if (Name == TEXT("mirror"))
	{
		return LadderFighter;
	}
	int32 Others = 0; // "other" steps before this one: each brings the next fighter
	for (int32 K = 0; K < Step; ++K)
	{
		const FString& O = Present.Ladder[K].Opponent;
		Others += O != TEXT("mirror") && D.fighter(TCHAR_TO_UTF8(*O)) < 0 ? 1 : 0;
	}
	return (LadderFighter + 1 + Others % (NF - 1)) % NF;
}

void ABestiaSession::StartLadderFight()
{
	const FBestiaLadderStep& St = Present.Ladder.IsValidIndex(LadderStep) ? Present.Ladder[LadderStep] : FBestiaLadderStep();
	SelFighter[0] = LadderFighter;
	SelFighter[1] = LadderOpponent(LadderStep);
	for (int32 K = 0; K < AiCount(); ++K)
	{
		SelAi = AiName(K) == St.Ai ? K : SelAi;
	}
	ArenaSel = FMath::Max(0, Present.ArenaIndex(St.Arena));
	Match.Seed = Match.Seed * 31 + LadderStep + 7;
	ApplyArena(ArenaSel);
	SetPhase(EBestiaPhase::Versus);
}

void ABestiaSession::StartFilm()
{
	Mode = EBestiaMode::Film;
	FBestiaMatch Scratch;
	FString Error;
	if (FilmPicks.Num() == 0 || FilmIndex >= FilmPicks.Num())
	{
		if (!Scratch.LoadData(Error))
		{
			UE_LOG(LogBestiaFlow, Error, TEXT("film: %s"), *Error);
			SetPhase(EBestiaPhase::Title);
			return;
		}
		int32 Level = Match.Data().ai_level(TCHAR_TO_UTF8(*AiName(AiCount() - 1)));
		int32 Candidates = Present.FilmCandidates;
		if (bAutopilot)
		{
			// the M5 recording shows every kind of moment: walls and guard breaks are rare between the strongest
			// AIs (2 and 0 in 100 matches on the roof), the medium one gets about 3 of each, so more candidates
			Level = FMath::Max(0, Match.Data().ai_level("medium"));
			Candidates *= 8;
		}
		FilmPicks = FBestiaFilm::Pick(Scratch, Candidates, Match.Seed * 1000 + 11, SelFighter[0], SelFighter[1], Level,
			CoreArena(ArenaSel));
		FilmIndex = 0;
		UE_LOG(LogBestiaFlow, Display, TEXT("BestiaFilm: %d candidates, best score %d"), FilmPicks.Num(), FilmPicks.Num() ? FilmPicks[0].Score : 0);
	}
	if (!FilmPicks.IsValidIndex(FilmIndex) || !Match.StartReplay(FilmPicks[FilmIndex].Replay, Error))
	{
		UE_LOG(LogBestiaFlow, Error, TEXT("film replay: %s"), *Error);
		SetPhase(EBestiaPhase::Title);
		return;
	}
	Mode = EBestiaMode::Film;
	SetPhase(EBestiaPhase::Fight);
	bPaused = false;
	LastRound = 1;
	LastWinner = -1;
	History.Reset();
	Callouts.Reset();
	RigMem[0] = RigMem[1] = FBestiaRigMemory();
	SlowAccum = 0;
	bHideHud = true;
	ApplyArena(PresentArena(Match.State.arena));
	if (Present.Arenas.IsValidIndex(CurArena))
	{
		PlayMusic(Present.Arenas[CurArena].Music);
	}
	BeginFighterIntros();
	Event(TEXT("film"), FString::Printf(TEXT("\"index\":%d,\"score\":%d,\"seed\":%llu,\"slow\":%d"), FilmIndex, FilmPicks[FilmIndex].Score,
		static_cast<unsigned long long>(FilmPicks[FilmIndex].Seed), FilmPicks[FilmIndex].SlowFrames.Num()));
}

void ABestiaSession::TickMenus()
{
	const GameData& D = Match.Data();
	const int32 NF = FMath::Max(1, D.nfighters);
	// the attract match runs behind the title, the settings and the key screen
	if (Phase == EBestiaPhase::Title || Phase == EBestiaPhase::Settings || Phase == EBestiaPhase::Keys)
	{
		if (Match.IsOver() || Match.Who[0] != EBestiaSide::Ai || Match.IsReplay() || Match.Frames == 0)
		{
			Match.Seed += 1;
			Match.Who[0] = Match.Who[1] = EBestiaSide::Ai;
			Match.Start(SelFighter[0], SelFighter[1], Match.Seed);
			Match.SetSide(0, EBestiaSide::Ai, CK_AI, D.ai_level("medium"));
			Match.SetSide(1, EBestiaSide::Ai, CK_AI, D.ai_level("medium"));
			RigMem[0] = RigMem[1] = FBestiaRigMemory();
		}
		Match.Step(0, 0);
	}
	const bool Up = MenuIn.Up, Down = MenuIn.Down, Left = MenuIn.Left, Right = MenuIn.Right, Ok = MenuIn.Ok, Back = MenuIn.Back;
	if (Up || Down || Left || Right)
	{
		PlayUi(TEXT("ui_move"));
	}
	if (Ok)
	{
		PlayUi(TEXT("ui_ok"));
	}
	else if (Back)
	{
		PlayUi(TEXT("ui_back"));
	}
	auto Nav = [&](int32 Count) { MenuIndex = (MenuIndex + (Down ? 1 : 0) - (Up ? 1 : 0) + Count) % Count; };
	switch (Phase)
	{
	case EBestiaPhase::Title:
		Nav(NumTitle);
		if (Ok)
		{
			Event(TEXT("menu"), FString::Printf(TEXT("\"screen\":\"title\",\"item\":%d"), MenuIndex));
			switch (MenuIndex)
			{
			case T_Ladder: Mode = EBestiaMode::Ladder; MenuIndex = 0; SetPhase(EBestiaPhase::Select); break;
			case T_Vs: Mode = EBestiaMode::VsCpu; MenuIndex = 0; SetPhase(EBestiaPhase::Select); break;
			case T_Versus: Mode = EBestiaMode::Versus; MenuIndex = 0; SetPhase(EBestiaPhase::Select); break;
			case T_Training: Mode = EBestiaMode::Training; MenuIndex = 0; SetPhase(EBestiaPhase::Select); break;
			case T_Film: FilmPicks.Reset(); StartFilm(); break;
			case T_Demo: DemoCount = 0; StartFight(EBestiaMode::Demo); break;
			case T_Moves: MoveListFighter = SelFighter[0]; MoveListIndex = 0; bGallery = false; SetPhase(EBestiaPhase::MoveList); break;
			case T_Settings: SettingsIndex = 0; SetPhase(EBestiaPhase::Settings); break;
			default: bQuitRequested = true; break;
			}
		}
		break;
	case EBestiaPhase::Select:
	{
		// rows: P1, P2, CPU level, START; the ladder picks only P1, training and 2 players have no CPU level
		auto Enabled = [&](int32 Row) {
			return Row == 0 || Row == 3 || (Row == 1 && Mode != EBestiaMode::Ladder) || (Row == 2 && Mode == EBestiaMode::VsCpu);
		};
		if (Up || Down)
		{
			do
			{
				Nav(4);
			} while (!Enabled(MenuIndex));
			StartShot(EBestiaShot::Select, 1, MenuIndex == 1 ? 1 : 0, false);
		}
		if ((Left || Right) && MenuIndex < 2)
		{
			SelFighter[MenuIndex] = (SelFighter[MenuIndex] + (Right ? 1 : NF - 1)) % NF;
			Match.Start(SelFighter[0], SelFighter[1], Match.Seed);
		}
		if ((Left || Right) && MenuIndex == 2)
		{
			SelAi = (SelAi + (Right ? 1 : AiCount() - 1)) % AiCount();
		}
		if (Ok && MenuIndex == 3)
		{
			MenuIndex = 0;
			if (Mode == EBestiaMode::Ladder)
			{
				LadderFighter = SelFighter[0];
				LadderStep = 0;
				SetPhase(EBestiaPhase::LadderMap);
			}
			else if (Mode == EBestiaMode::Training)
			{
				StartFight(Mode);
			}
			else
			{
				SetPhase(EBestiaPhase::Arena);
			}
		}
		else if (Ok)
		{
			do
			{
				MenuIndex = FMath::Min(MenuIndex + 1, 3);
			} while (!Enabled(MenuIndex));
			StartShot(EBestiaShot::Select, 1, MenuIndex == 1 ? 1 : 0, false);
		}
		if (Back)
		{
			SetPhase(EBestiaPhase::Title);
			MenuIndex = 0;
		}
		break;
	}
	case EBestiaPhase::Arena:
		// rows: arena, look, START; the arena changes live behind the menu
		Nav(3);
		if ((Left || Right) && MenuIndex == 0 && Present.Arenas.Num() > 0)
		{
			ArenaSel = (ArenaSel + (Right ? 1 : Present.Arenas.Num() - 1)) % Present.Arenas.Num();
			ApplyArena(ArenaSel);
			PlayMusic(Present.Arenas[ArenaSel].Music);
		}
		if ((Left || Right) && MenuIndex == 1)
		{
			Settings.Style = (Settings.Style + (Right ? 1 : FBestiaSettings::NumStyles - 1)) % FBestiaSettings::NumStyles;
			ApplyArena(ArenaSel, true);
		}
		if (Ok)
		{
			if (MenuIndex == 2)
			{
				Settings.Save();
				SetPhase(EBestiaPhase::Versus);
			}
			else
			{
				MenuIndex = 2;
			}
		}
		if (Back)
		{
			MenuIndex = 0;
			SetPhase(EBestiaPhase::Select);
		}
		break;
	case EBestiaPhase::Versus:
		if (PhaseFrames >= VersusHold || (Ok && PhaseFrames > 20))
		{
			StartFight(Mode);
		}
		break;
	case EBestiaPhase::LadderMap:
		if (PhaseFrames >= 180 || (Ok && PhaseFrames > 20))
		{
			StartLadderFight();
		}
		if (Back)
		{
			SetPhase(EBestiaPhase::Title);
			MenuIndex = 0;
		}
		break;
	case EBestiaPhase::Winner:
		++ResultFrames;
		if (ResultFrames >= WinnerHold || (Ok && ResultFrames > ResultHoldFrames))
		{
			ResultFrames = 0;
			MenuIndex = 0;
			if (Mode == EBestiaMode::Ladder && bLadderWon)
			{
				++LadderStep;
				SetPhase(LadderStep >= Present.Ladder.Num() ? EBestiaPhase::Ending : EBestiaPhase::LadderMap);
			}
			else
			{
				SetPhase(EBestiaPhase::Result);
			}
		}
		break;
	case EBestiaPhase::Ending:
	{
		const TArray<FString>* Pages = Present.Endings.Find(UTF8_TO_TCHAR(D.fighters[LadderFighter].code));
		const int32 N = Pages ? Pages->Num() : 0;
		if (PhaseFrames >= (EndingPage + 1) * EndingPageFrames || (Ok && PhaseFrames > 30))
		{
			++EndingPage;
			PhaseFrames = EndingPage * EndingPageFrames;
		}
		if (EndingPage >= N + 1 || Back) // the last page is the credits card
		{
			Mode = EBestiaMode::VsCpu;
			SetPhase(EBestiaPhase::Title);
			MenuIndex = 0;
		}
		break;
	}
	case EBestiaPhase::Result:
	{
		++ResultFrames;
		if (Mode == EBestiaMode::Demo && ResultFrames > 180)
		{
			++DemoCount;
			StartFight(EBestiaMode::Demo);
			break;
		}
		const bool bLadder = Mode == EBestiaMode::Ladder;
		Nav(bLadder ? 2 : 3);
		if (MenuIn.Back && ResultFrames > ResultHoldFrames)
		{
			SetPhase(EBestiaPhase::Title); // Esc leaves the results (b003-15)
			MenuIndex = 0;
			break;
		}
		if (Ok && ResultFrames > ResultHoldFrames)
		{
			if (bLadder)
			{
				if (MenuIndex == 0)
				{
					StartLadderFight(); // retry the same step
				}
				else
				{
					SetPhase(EBestiaPhase::Title);
				}
			}
			else if (Mode == EBestiaMode::Film)
			{
				switch (MenuIndex)
				{
				case 0: ++FilmIndex; StartFilm(); break;
				case 1: FilmIndex = 0; StartFilm(); break;
				default: SetPhase(EBestiaPhase::Title); break;
				}
			}
			else
			{
				switch (MenuIndex)
				{
				case 0: StartFight(Mode == EBestiaMode::Replay ? EBestiaMode::Demo : Mode); break;
				case 1: SetPhase(EBestiaPhase::Select); break;
				default: SetPhase(EBestiaPhase::Title); break;
				}
			}
			MenuIndex = 0;
		}
		break;
	}
	case EBestiaPhase::MoveList:
	{
		const TArray<FBestiaMoveRow>* Rows = Present.MoveRows.Find(UTF8_TO_TCHAR(D.fighters[MoveListFighter].code));
		const int32 N = Rows ? Rows->Num() : 0;
		if (Left || Right)
		{
			MoveListFighter = (MoveListFighter + (Right ? 1 : NF - 1)) % NF;
			MoveListIndex = 0;
			GalleryIndex = 0;
			GalleryFrame = 0;
			Match.Start(MoveListFighter, (MoveListFighter + 1) % NF, Match.Seed);
		}
		if (ClipSets.IsValidIndex(MoveListFighter))
		{
			GalleryNames = ClipSets[MoveListFighter].ClipNames();
		}
		if (bGallery)
		{
			// every clip of the fighter in turn, each to its end (long ones cut at 1.5 s), up/down skips
			if (Down || Up)
			{
				GalleryIndex = (GalleryIndex + (Down ? 1 : GalleryNames.Num() - 1)) % FMath::Max(1, GalleryNames.Num());
				GalleryFrame = 0;
			}
			const UAnimSequence* Clip = GalleryNames.IsValidIndex(GalleryIndex) ? ClipSets[MoveListFighter].Find(GalleryNames[GalleryIndex]) : nullptr;
			const int32 Len = Clip ? FMath::Clamp(Clip->GetNumberOfSampledKeys(), 30, 90) : 30;
			if (++GalleryFrame >= Len)
			{
				GalleryFrame = 0;
				if (GalleryNames.IsValidIndex(GalleryIndex))
				{
					Event(TEXT("clip"), FString::Printf(TEXT("\"fighter\":\"%s\",\"clip\":\"%s\""), UTF8_TO_TCHAR(D.fighters[MoveListFighter].code), *GalleryNames[GalleryIndex]));
				}
				GalleryIndex = (GalleryIndex + 1) % FMath::Max(1, GalleryNames.Num());
			}
			if (Back || Ok)
			{
				bGallery = false;
			}
		}
		else
		{
			if (N > 0)
			{
				Nav(N);
				MoveListIndex = MenuIndex = FMath::Clamp(MenuIndex, 0, N - 1);
			}
			if (Ok)
			{
				bGallery = true;
				GalleryIndex = 0;
				GalleryFrame = 0;
			}
			else if (Back)
			{
				SetPhase(EBestiaPhase::Title);
				MenuIndex = T_Moves;
			}
		}
		break;
	}
	case EBestiaPhase::Settings:
		if (Up || Down)
		{
			SettingsIndex = (SettingsIndex + (Down ? 1 : 0) - (Up ? 1 : 0) + S_Count) % S_Count;
		}
		if (Left || Right)
		{
			const float Dv = Right ? 0.1f : -0.1f;
			switch (SettingsIndex)
			{
			case S_Master: Settings.Master = FMath::Clamp(Settings.Master + Dv, 0.f, 1.f); break;
			case S_Music: Settings.Music = FMath::Clamp(Settings.Music + Dv, 0.f, 1.f); break;
			case S_Sfx: Settings.Sfx = FMath::Clamp(Settings.Sfx + Dv, 0.f, 1.f); break;
			case S_Voice: Settings.Voice = FMath::Clamp(Settings.Voice + Dv, 0.f, 1.f); break;
			case S_Announcer: Settings.bAnnouncer = !Settings.bAnnouncer; break;
			case S_Block: Settings.bBlockButton = !Settings.bBlockButton; break;
			case S_Slowmo: Settings.bKoSlowmo = !Settings.bKoSlowmo; break;
			case S_Trails: Settings.bTrails = !Settings.bTrails; break;
			case S_Style: Settings.Style = (Settings.Style + (Right ? 1 : FBestiaSettings::NumStyles - 1)) % FBestiaSettings::NumStyles; break;
			case S_Ai: Settings.Ai = (Settings.Ai + (Right ? 1 : AiCount() - 1)) % AiCount(); SelAi = Settings.Ai; break;
			default: break;
			}
			ApplySettings();
		}
		if (Ok && (SettingsIndex == S_KeysP1 || SettingsIndex == S_KeysP2))
		{
			KeysPlayer = SettingsIndex == S_KeysP1 ? 0 : 1;
			KeysIndex = 0;
			bWaitKey = false;
			SetPhase(EBestiaPhase::Keys);
		}
		else if ((Ok && SettingsIndex == S_Back) || Back)
		{
			Settings.Save();
			SetPhase(EBestiaPhase::Title);
			MenuIndex = T_Settings;
		}
		break;
	case EBestiaPhase::Keys:
	{
		// rows: every fight key, then reset and back. Confirm waits for a key; Escape cancels the wait.
		const int32 NB = static_cast<int32>(EBestiaBind::Count);
		const FBestiaInput* In = FBestiaInput::Get();
		if (bWaitKey)
		{
			const FKey K = In ? In->AnyKeyPressed() : FKey();
			if (bAutopilot && PhaseFrames % 40 == 39)
			{
				bWaitKey = false; // the tour shows the wait, keeps the keys
			}
			else if (K.IsValid() && K == EKeys::Escape)
			{
				bWaitKey = false;
			}
			else if (K.IsValid() && K != EKeys::Enter)
			{
				TArray<FKey>& Keys = Settings.Keys[KeysPlayer];
				const int32 Other = Keys.IndexOfByKey(K);
				if (Other != INDEX_NONE)
				{
					Keys[Other] = Keys[KeysIndex]; // a key used twice swaps
				}
				Keys[KeysIndex] = K;
				bWaitKey = false;
				ApplySettings();
				Event(TEXT("rebind"), FString::Printf(TEXT("\"player\":%d,\"bind\":%d,\"key\":\"%s\""), KeysPlayer, KeysIndex, *K.GetFName().ToString()));
			}
			break;
		}
		if (Up || Down)
		{
			KeysIndex = (KeysIndex + (Down ? 1 : 0) - (Up ? 1 : 0) + NB + 2) % (NB + 2);
		}
		if (Left || Right)
		{
			KeysPlayer = 1 - KeysPlayer;
		}
		if (Ok)
		{
			if (KeysIndex < NB)
			{
				bWaitKey = true;
			}
			else if (KeysIndex == NB)
			{
				Settings.ResetKeys(KeysPlayer);
				ApplySettings();
			}
			else
			{
				Settings.Save();
				SetPhase(EBestiaPhase::Settings);
			}
		}
		else if (Back)
		{
			Settings.Save();
			SetPhase(EBestiaPhase::Settings);
		}
		break;
	}
	default:
		break;
	}
}

// ------------------------------------------------------------------------------------------------------------- autopilot

/**
 * The showcase tour (-BestiaShowcase) for the M5 recording: title, move list with every clip of both fighters,
 * settings and the key screen, the ladder from select to the ending (the CPU plays P1, a lost fight is retried),
 * the pause screen once, then film mode and quit. It only presses menu buttons; everything else is the real game.
 */
void ABestiaSession::Autopilot()
{
	const int32 F = PhaseFrames;
	auto Every = [F](int32 N) { return F > 0 && F % N == 0; };
	auto GoTo = [&](int32 Item) {
		if (MenuIndex != Item)
		{
			if (Every(10))
			{
				MenuIn.Down = true;
			}
		}
		else if (F > 30 && Every(25))
		{
			MenuIn.Ok = true;
		}
	};
	switch (Phase)
	{
	case EBestiaPhase::Title:
		if (F < 150)
		{
			break; // the title with its attract match
		}
		switch (AutoStage)
		{
		case 0: GoTo(T_Moves); break;
		case 1: GoTo(T_Settings); break;
		case 2: GoTo(T_Ladder); break;
		case 3:
			// the film on the walled arena: wall hits are a moment of the M5 recording too
			ArenaSel = FMath::Max(0, Present.ArenaIndex(TEXT("roof")));
			GoTo(T_Film);
			break;
		default: bQuitRequested = true; break;
		}
		break;
	case EBestiaPhase::MoveList:
		if (!bGallery)
		{
			if (MoveListFighter == SelFighter[0] && F < 200)
			{
				MenuIn.Down = Every(50); // a few moves with their preview
			}
			else if (F > 20 && Every(30))
			{
				MenuIn.Ok = true; // into the gallery
			}
		}
		else if (GalleryIndex == GalleryNames.Num() - 1)
		{
			bAutoLastClip = true; // the last clip plays to its end (the gallery tells each clip when it ends)
		}
		else if (bAutoLastClip && GalleryIndex == 0)
		{
			// the last clip ended: next fighter, or back to the title after both
			bAutoLastClip = false;
			if (MoveListFighter == SelFighter[0])
			{
				MenuIn.Right = true;
			}
			else
			{
				AutoStage = 1;
				bGallery = false;
				SetPhase(EBestiaPhase::Title);
				MenuIndex = 0;
			}
		}
		break;
	case EBestiaPhase::Settings:
		if (SettingsIndex < S_KeysP1)
		{
			MenuIn.Down = Every(18);
		}
		else if (AutoStage == 1)
		{
			MenuIn.Ok = Every(30);
		}
		else if (Every(30))
		{
			MenuIn.Back = true;
		}
		break;
	case EBestiaPhase::Keys:
		if (F == 60)
		{
			MenuIn.Ok = true; // show the wait for a key
		}
		else if (F > 120 && KeysIndex < static_cast<int32>(EBestiaBind::Count) - 1 && !bWaitKey)
		{
			MenuIn.Down = Every(12);
		}
		else if (F > 260)
		{
			AutoStage = 2;
			MenuIn.Back = true;
		}
		break;
	case EBestiaPhase::Select:
		MenuIn.Ok = Every(45);
		break;
	case EBestiaPhase::Arena:
		if (F < 200)
		{
			MenuIn.Right = Every(60) && MenuIndex == 0;
		}
		else
		{
			MenuIn.Ok = Every(30);
		}
		break;
	case EBestiaPhase::Fight:
		// the pause screen with both players' keys once, in the first ladder fight
		if (Mode == EBestiaMode::Ladder && LadderStep == 0 && Match.State.round == 1 && FighterIntro == 0)
		{
			if (F == 900 && !bPaused)
			{
				MenuIn.Back = true;
			}
			else if (F == 1020 && bPaused)
			{
				MenuIn.Ok = true;
			}
		}
		break;
	case EBestiaPhase::Result:
		if (ResultFrames > ResultHoldFrames + 30)
		{
			if (Mode == EBestiaMode::Ladder)
			{
				MenuIn.Ok = true; // retry
			}
			else if (Mode == EBestiaMode::Film && FilmIndex == 0 && FilmPicks.Num() > 1)
			{
				// the next film: the moments the first did not show
				MenuIn.Up = MenuIndex != 0 && Every(10);
				MenuIn.Ok = MenuIndex == 0 && Every(30);
			}
			else if (Mode == EBestiaMode::Film)
			{
				AutoStage = 4;
				if (MenuIndex != 2)
				{
					MenuIn.Down = Every(10);
				}
				else
				{
					MenuIn.Ok = true;
				}
			}
		}
		break;
	case EBestiaPhase::Ending:
		AutoStage = 3;
		break;
	default:
		break;
	}
}

// ----------------------------------------------------------------------------------------------------------------- HUD

void ABestiaSession::DrawMenu(UCanvas* C, float S, const FString& Title, const TArray<FString>& Items, int32 Selected, const FString& Footer)
{
	const float W = C->ClipX, H = C->ClipY;
	HudBox(C, 0, 0, W, H, FLinearColor(0, 0, 0, 0.45f));
	HudText(C, Title, W * 0.5f, H * 0.14f, 2.6f * S, FLinearColor(0.95f, 0.95f, 0.95f), 0.5f);
	const float Step = Items.Num() > 7 ? 40.f : 46.f;
	// a dark panel behind the items: the fighters behind the menu must not cut through the text (b003-10)
	HudBox(C, W * 0.32f, H * 0.30f - 10.f * S, W * 0.36f, Items.Num() * Step * S + 16.f * S, FLinearColor(0.02f, 0.02f, 0.03f, 0.82f));
	for (int32 K = 0; K < Items.Num(); ++K)
	{
		const bool bSel = K == Selected;
		HudText(C, (bSel ? TEXT("> ") : TEXT("  ")) + Items[K] + (bSel ? TEXT(" <") : TEXT("  ")), W * 0.5f, H * 0.30f + K * Step * S, 1.3f * S,
			bSel ? FLinearColor(1.f, 0.8f, 0.3f) : FLinearColor(0.85f, 0.85f, 0.85f), 0.5f);
	}
	if (!Footer.IsEmpty())
	{
		TArray<FString> Lines;
		Footer.ParseIntoArrayLines(Lines);
		for (int32 K = 0; K < Lines.Num(); ++K)
		{
			// below the last item, never on it (b003-09)
			const float FootY = FMath::Max(H * 0.76f, H * 0.30f + Items.Num() * Step * S + 24.f * S);
			HudText(C, Lines[K], W * 0.5f, FootY + K * 28.f * S, 1.0f * S, FLinearColor(0.85f, 0.85f, 0.85f), 0.5f, GEngine->GetMediumFont());
		}
	}
}

void ABestiaSession::DrawKeysPanel(UCanvas* C, float S, float Y)
{
	const FBestiaInput* In = FBestiaInput::Get();
	if (!In)
	{
		return;
	}
	const float W = C->ClipX;
	HudBox(C, W * 0.08f, Y - 8 * S, W * 0.84f, 96 * S, FLinearColor(0, 0, 0, 0.55f));
	for (int32 P = 0; P < 2; ++P)
	{
		HudText(C, FString::Printf(TEXT("P%d  %s"), P + 1, *In->KeysText(P)), W * 0.1f, Y + P * 30.f * S, 1.0f * S, P == 0 ? FLinearColor(0.6f, 0.85f, 1.f) : FLinearColor(1.f, 0.7f, 0.6f), 0.f,
			GEngine->GetMediumFont());
	}
	HudText(C, FString::Printf(TEXT("throw = LP+LK   block = hold back%s   pad: X Y A B, RB block, Start pause"), Settings.bBlockButton ? TEXT(" or the block button") : TEXT("")),
		W * 0.1f, Y + 60.f * S, 0.9f * S, FLinearColor(0.8f, 0.8f, 0.8f), 0.f, GEngine->GetMediumFont());
}

void ABestiaSession::DrawCallouts(UCanvas* C, float S)
{
	const float W = C->ClipX, H = C->ClipY;
	for (const FCallout& Co : Callouts)
	{
		// slides in from the attacker's side, holds, fades
		const float T = static_cast<float>(50 - Co.Frames);
		const float In = FMath::Clamp(T / 6.f, 0.f, 1.f);
		const float Alpha = FMath::Clamp(Co.Frames / 12.f, 0.f, 1.f);
		const float X = Co.Side == 0 ? W * (0.04f + 0.08f * In) : W * (0.96f - 0.08f * In);
		FLinearColor Col = Co.Color;
		Col.A = Alpha;
		HudBox(C, Co.Side == 0 ? X - 20 * S : X - 380 * S, H * 0.42f - 6 * S, 400 * S, 70 * S, FLinearColor(0, 0, 0, 0.45f * Alpha));
		HudText(C, Co.Text, X, H * 0.42f, (1.7f + 0.4f * (1.f - In)) * S, Col, Co.Side == 0 ? 0.f : 1.f);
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
		HudText(C, Message, W * 0.5f, C->ClipY * 0.4f, 1.2f * S, FLinearColor::Red, 0.5f);
		return;
	}
	if (Phase == EBestiaPhase::Fight || Phase == EBestiaPhase::Winner || Phase == EBestiaPhase::Result)
	{
		// no fight HUD on the winner page: it showed through the letterbox (b003-05)
		if (!bHideHud && Shot != EBestiaShot::Intro && Phase != EBestiaPhase::Winner)
		{
			DrawFightHud(C, S);
		}
		DrawCallouts(C, S);
	}
	DrawScreen(C, S);
}

void ABestiaSession::DrawScreen(UCanvas* C, float S)
{
	const GameData& D = Match.Data();
	const float W = C->ClipX, H = C->ClipY;
	UFont* Medium = GEngine->GetMediumFont();
	auto Code = [&](int32 Def) { return FighterName(Def).ToUpper(); };
	auto Letterbox = [&]() {
		HudBox(C, 0, 0, W, H * 0.1f, FLinearColor(0, 0, 0, 1.f));
		HudBox(C, 0, H * 0.9f, W, H * 0.1f, FLinearColor(0, 0, 0, 1.f));
	};
	switch (Phase)
	{
	case EBestiaPhase::Title:
	{
		TArray<FString> Items;
		for (const TCHAR* T : TitleItems)
		{
			Items.Add(T);
		}
		DrawMenu(C, S, TEXT("BESTIARENA"), Items, MenuIndex, FBestiaInput::ControlsText());
		return;
	}
	case EBestiaPhase::Select:
	{
		static const TCHAR* const ModeNames[] = {TEXT("VERSUS CPU"), TEXT("2 PLAYERS"), TEXT("TRAINING"), TEXT("DEMO"), TEXT("REPLAY"), TEXT("LADDER"), TEXT("FILM")};
		const bool bLadder = Mode == EBestiaMode::Ladder;
		TArray<FString> Items = {
			FString::Printf(TEXT("P1:  < %s >"), *Code(SelFighter[0])),
			bLadder ? FString(TEXT("opponents: the ladder")) : FString::Printf(TEXT("P2:  < %s >"), *Code(SelFighter[1])),
			Mode == EBestiaMode::VsCpu ? FString::Printf(TEXT("CPU:  < %s >"), *AiName(SelAi).ToUpper()) : FString(TEXT("CPU:  -")),
			TEXT("START"),
		};
		FString Pads = FString::Printf(TEXT("Left/right changes, confirm moves on, back returns.  Pads: P1 %s, P2 %s"),
			FBestiaInput::Get() && FBestiaInput::Get()->PadOf[0] >= 0 ? TEXT("joined") : TEXT("-"),
			FBestiaInput::Get() && FBestiaInput::Get()->PadOf[1] >= 0 ? TEXT("joined") : TEXT("-  (press a button on a free pad)"));
		HudBox(C, 0, 0, W, H * 0.24f, FLinearColor(0, 0, 0, 0.5f));
		HudText(C, FString(TEXT("SELECT  -  ")) + ModeNames[FMath::Clamp(static_cast<int32>(Mode), 0, 6)], W * 0.5f, H * 0.06f, 2.2f * S, FLinearColor::White, 0.5f);
		for (int32 K = 0; K < Items.Num(); ++K)
		{
			const bool bSel = K == MenuIndex;
			HudText(C, (bSel ? TEXT("> ") : TEXT("  ")) + Items[K], W * 0.06f, H * 0.55f + K * 46.f * S, 1.3f * S, bSel ? FLinearColor(1.f, 0.8f, 0.3f) : FLinearColor(0.9f, 0.9f, 0.9f));
		}
		HudText(C, Pads, W * 0.5f, H * 0.92f, 1.0f * S, FLinearColor(0.85f, 0.85f, 0.85f), 0.5f, Medium);
		return;
	}
	case EBestiaPhase::Arena:
	{
		const FBestiaArena* A = Present.Arenas.IsValidIndex(ArenaSel) ? &Present.Arenas[ArenaSel] : nullptr;
		TArray<FString> Items = {
			FString::Printf(TEXT("Arena:  < %s >"), A ? *A->Name : TEXT("-")),
			FString::Printf(TEXT("Look:  < %s >"), FBestiaSettings::StyleName(Settings.Style)),
			TEXT("START"),
		};
		HudBox(C, 0, 0, W, H * 0.2f, FLinearColor(0, 0, 0, 0.5f));
		HudText(C, TEXT("SELECT ARENA"), W * 0.5f, H * 0.06f, 2.2f * S, FLinearColor::White, 0.5f);
		for (int32 K = 0; K < Items.Num(); ++K)
		{
			const bool bSel = K == MenuIndex;
			HudText(C, (bSel ? TEXT("> ") : TEXT("  ")) + Items[K], W * 0.06f, H * 0.62f + K * 46.f * S, 1.3f * S, bSel ? FLinearColor(1.f, 0.8f, 0.3f) : FLinearColor(0.9f, 0.9f, 0.9f));
		}
		return;
	}
	case EBestiaPhase::Versus:
	{
		// two slanted bands sliding in, the names, the arena
		const float T = FMath::Clamp(PhaseFrames / 20.f, 0.f, 1.f);
		HudBox(C, -W * (1.f - T), H * 0.30f, W * 0.55f, H * 0.16f, FLinearColor(0.1f, 0.3f, 0.6f, 0.85f));
		HudBox(C, W - W * 0.55f * T, H * 0.54f, W * 0.55f, H * 0.16f, FLinearColor(0.6f, 0.15f, 0.1f, 0.85f));
		HudText(C, Code(SelFighter[0]), W * 0.06f, H * 0.33f, 3.2f * S, FLinearColor::White);
		HudText(C, Code(SelFighter[1]), W * 0.94f, H * 0.57f, 3.2f * S, FLinearColor::White, 1.f);
		HudText(C, TEXT("VS"), W * 0.5f, H * 0.445f, 3.6f * S * (1.4f - 0.4f * T), FLinearColor(1.f, 0.85f, 0.3f), 0.5f);
		if (Present.Arenas.IsValidIndex(ArenaSel))
		{
			HudText(C, Present.Arenas[ArenaSel].Name, W * 0.5f, H * 0.82f, 1.4f * S, FLinearColor(0.9f, 0.9f, 0.9f), 0.5f);
		}
		if (Mode == EBestiaMode::Ladder)
		{
			HudText(C, FString::Printf(TEXT("LADDER  %d / %d   CPU %s"), LadderStep + 1, Present.Ladder.Num(), *AiName(SelAi).ToUpper()), W * 0.5f, H * 0.12f, 1.4f * S,
				FLinearColor(1.f, 0.8f, 0.4f), 0.5f);
		}
		return;
	}
	case EBestiaPhase::LadderMap:
	{
		HudBox(C, 0, 0, W, H, FLinearColor(0, 0, 0, 0.5f));
		HudText(C, FString::Printf(TEXT("LADDER  -  %s"), *Code(LadderFighter)), W * 0.5f, H * 0.12f, 2.4f * S, FLinearColor::White, 0.5f);
		for (int32 K = 0; K < Present.Ladder.Num(); ++K)
		{
			const FBestiaLadderStep& St = Present.Ladder[K];
			const int32 Opp = LadderOpponent(K);
			const int32 Ai = Present.Arenas.IsValidIndex(Present.ArenaIndex(St.Arena)) ? Present.ArenaIndex(St.Arena) : 0;
			const FLinearColor Col = K < LadderStep ? FLinearColor(0.5f, 0.9f, 0.5f) : (K == LadderStep ? FLinearColor(1.f, 0.8f, 0.3f) : FLinearColor(0.7f, 0.7f, 0.7f));
			const float Y = H * 0.32f + K * 90.f * S;
			HudBox(C, W * 0.2f, Y - 10 * S, W * 0.6f, 70 * S, FLinearColor(0, 0, 0, K == LadderStep ? 0.7f : 0.4f));
			HudText(C, FString::Printf(TEXT("%d.  %s   %s   CPU %s%s"), K + 1, *Code(Opp), Present.Arenas.IsValidIndex(Ai) ? *Present.Arenas[Ai].Name : TEXT(""), *St.Ai.ToUpper(),
				K < LadderStep ? TEXT("   cleared") : TEXT("")), W * 0.23f, Y, 1.3f * S, Col);
		}
		return;
	}
	case EBestiaPhase::Fight:
	{
		if (Shot == EBestiaShot::Intro || Shot == EBestiaShot::Ko || Shot == EBestiaShot::Throw || Shot == EBestiaShot::Big || bHideHud)
		{
			Letterbox();
		}
		if (Shot == EBestiaShot::Intro)
		{
			const int32 I = FMath::Clamp(ShotSubject, 0, 1);
			HudText(C, Code(Match.State.f[I].def), I == 0 ? W * 0.06f : W * 0.94f, H * 0.72f, 3.4f * S, FLinearColor::White, I == 0 ? 0.f : 1.f);
			HudText(C, I == 0 ? TEXT("PLAYER 1") : (Match.Who[1] == EBestiaSide::Human ? TEXT("PLAYER 2") : TEXT("CPU")), I == 0 ? W * 0.06f : W * 0.94f, H * 0.66f, 1.2f * S,
				FLinearColor(1.f, 0.8f, 0.4f), I == 0 ? 0.f : 1.f);
		}
		if (Shot == EBestiaShot::Ko)
		{
			HudText(C, TEXT("K.O."), W * 0.5f, H * 0.14f, 3.0f * S, FLinearColor(1.f, 0.3f, 0.2f), 0.5f);
		}
		if (bPaused)
		{
			DrawMenu(C, S, TEXT("PAUSE"), {TEXT("Resume"), TEXT("Restart"), Mode == EBestiaMode::Ladder ? TEXT("Quit ladder") : TEXT("Character select"), TEXT("Title")}, MenuIndex, FString());
			DrawKeysPanel(C, S, H * 0.62f);
		}
		return;
	}
	case EBestiaPhase::Winner:
	{
		const MatchState& M = Match.State;
		const int32 Wn = FMath::Clamp(M.winner, 0, 1);
		Letterbox();
		HudText(C, Message, W * 0.06f, H * 0.62f, 3.4f * S, FLinearColor(1.f, 0.85f, 0.4f));
		const TArray<FString>* Q = Present.Quotes.Find(UTF8_TO_TCHAR(D.fighters[M.f[Wn].def].code));
		if (Q && Q->Num() > 0)
		{
			HudText(C, FString::Printf(TEXT("\"%s\""), *(*Q)[WinQuote % Q->Num()]), W * 0.06f, H * 0.74f, 1.3f * S, FLinearColor(0.95f, 0.95f, 0.95f), 0.f, Medium);
		}
		return;
	}
	case EBestiaPhase::Result:
	{
		const MatchState& M = Match.State;
		// opaque panels: the winner model must not show through the stats and the menu (b003-03)
		HudBox(C, W * 0.15f, H * 0.12f, W * 0.7f, H * 0.42f, FLinearColor(0.02f, 0.02f, 0.03f, 0.92f));
		HudBox(C, W * 0.3f, H * 0.57f, W * 0.4f, H * 0.33f, FLinearColor(0.02f, 0.02f, 0.03f, 0.92f));
		HudText(C, Message, W * 0.5f, H * 0.14f, 2.2f * S, FLinearColor(1.f, 0.85f, 0.4f), 0.5f);
		static const TCHAR* const Labels[] = {TEXT("rounds won"), TEXT("hits"), TEXT("blocked"), TEXT("counters"), TEXT("launches"), TEXT("throws"), TEXT("best combo")};
		for (int32 R = 0; R < 7; ++R)
		{
			const float Y = H * 0.24f + R * 30.f * S;
			HudText(C, Labels[R], W * 0.5f, Y, 1.0f * S, FLinearColor(0.8f, 0.8f, 0.8f), 0.5f, Medium);
			for (int32 I = 0; I < 2; ++I)
			{
				const FighterState& F = M.f[I];
				const int32 V[] = {F.wins, F.n_hits, F.n_blocked, F.n_counters, F.n_launches, F.n_throws, F.max_combo};
				HudText(C, FString::FromInt(V[R]), I == 0 ? W * 0.3f : W * 0.7f, Y, 1.0f * S, FLinearColor::White, 0.5f, Medium);
			}
		}
		HudText(C, Code(M.f[0].def), W * 0.3f, H * 0.2f, 1.1f * S, FLinearColor(0.6f, 0.85f, 1.f), 0.5f);
		HudText(C, Code(M.f[1].def), W * 0.7f, H * 0.2f, 1.1f * S, FLinearColor(1.f, 0.7f, 0.6f), 0.5f);
		TArray<FString> Items;
		if (Mode == EBestiaMode::Ladder)
		{
			Items = {TEXT("Retry"), TEXT("Title")};
		}
		else if (Mode == EBestiaMode::Film)
		{
			Items = {TEXT("Next film"), TEXT("Best film again"), TEXT("Title")};
		}
		else
		{
			Items = {Mode == EBestiaMode::Replay ? TEXT("Demo") : TEXT("Rematch"), TEXT("Character select"), TEXT("Title")};
		}
		for (int32 K = 0; K < Items.Num(); ++K)
		{
			const bool bSel = K == MenuIndex;
			HudText(C, (bSel ? TEXT("> ") : TEXT("  ")) + Items[K], W * 0.5f, H * 0.6f + K * 44.f * S, 1.3f * S, bSel ? FLinearColor(1.f, 0.8f, 0.3f) : FLinearColor(0.85f, 0.85f, 0.85f), 0.5f);
		}
		HudText(C, Mode == EBestiaMode::Demo ? TEXT("next demo match in a moment") : (ResultFrames > ResultHoldFrames ? TEXT("") : TEXT("...")), W * 0.5f, H * 0.86f, 1.0f * S,
			FLinearColor(0.8f, 0.8f, 0.8f), 0.5f, Medium);
		return;
	}
	case EBestiaPhase::Ending:
	{
		Letterbox();
		const TArray<FString>* Pages = Present.Endings.Find(UTF8_TO_TCHAR(D.fighters[LadderFighter].code));
		const FString Line = Pages && Pages->IsValidIndex(EndingPage) ? (*Pages)[EndingPage] :
			FString::Printf(TEXT("BESTIARENA  -  %s ENDING  -  thanks for playing"), *Code(LadderFighter));
		const float A = FMath::Clamp((PhaseFrames - EndingPage * EndingPageFrames) / 30.f, 0.f, 1.f);
		HudText(C, Line, W * 0.5f, H * 0.92f, 1.3f * S, FLinearColor(1.f, 1.f, 1.f, A), 0.5f, Medium);
		HudText(C, TEXT("ENDING"), W * 0.5f, H * 0.03f, 1.6f * S, FLinearColor(1.f, 0.85f, 0.4f), 0.5f);
		return;
	}
	case EBestiaPhase::MoveList:
	{
		const FString C0 = UTF8_TO_TCHAR(D.fighters[MoveListFighter].code);
		const TArray<FBestiaMoveRow>* Rows = Present.MoveRows.Find(C0);
		HudBox(C, 0, 0, W * 0.52f, H, FLinearColor(0, 0, 0, 0.6f));
		HudText(C, FString::Printf(TEXT("MOVE LIST  < %s >"), *C0.ToUpper()), W * 0.03f, H * 0.04f, 1.8f * S, FLinearColor::White);
		if (bGallery)
		{
			HudText(C, FString::Printf(TEXT("CLIP GALLERY  %d / %d"), GalleryIndex + 1, GalleryNames.Num()), W * 0.03f, H * 0.12f, 1.3f * S, FLinearColor(1.f, 0.8f, 0.3f));
			const int32 From = FMath::Max(0, GalleryIndex - 10);
			for (int32 K = From; K < FMath::Min(GalleryNames.Num(), From + 22); ++K)
			{
				HudText(C, (K == GalleryIndex ? TEXT("> ") : TEXT("  ")) + GalleryNames[K], W * 0.03f, H * 0.18f + (K - From) * 32.f * S, 1.0f * S,
					K == GalleryIndex ? FLinearColor(1.f, 0.8f, 0.3f) : FLinearColor(0.85f, 0.85f, 0.85f), 0.f, Medium);
			}
			HudText(C, TEXT("up/down skip, confirm or back: move list"), W * 0.03f, H * 0.94f, 1.0f * S, FLinearColor(0.8f, 0.8f, 0.8f), 0.f, Medium);
			return;
		}
		HudText(C, TEXT("move               input    level   dmg   startup  active  recovery"), W * 0.03f, H * 0.12f, 1.0f * S, FLinearColor(0.7f, 0.85f, 1.f), 0.f, Medium);
		const int32 N = Rows ? Rows->Num() : 0;
		const int32 From = FMath::Clamp(MoveListIndex - 10, 0, FMath::Max(0, N - 22));
		for (int32 K = From; K < FMath::Min(N, From + 22); ++K)
		{
			const FBestiaMoveRow& R = (*Rows)[K];
			const FString Line = FString::Printf(TEXT("%-18s %-8s %-7s %4d   i%-6d %-6d %d%s"), *R.Short, *R.Input, *R.Level, R.Damage, R.Startup, R.Active, R.Recovery, R.bBig ? TEXT("  BIG") : TEXT(""));
			HudText(C, (K == MoveListIndex ? TEXT("> ") : TEXT("  ")) + Line, W * 0.03f, H * 0.17f + (K - From) * 32.f * S, 1.0f * S,
				K == MoveListIndex ? FLinearColor(1.f, 0.8f, 0.3f) : FLinearColor(0.88f, 0.88f, 0.88f), 0.f, Medium);
		}
		HudText(C, TEXT("left/right fighter, up/down move, confirm: clip gallery, back: title"), W * 0.03f, H * 0.94f, 1.0f * S, FLinearColor(0.8f, 0.8f, 0.8f), 0.f, Medium);
		return;
	}
	case EBestiaPhase::Settings:
	{
		const FString Vals[] = {Pct(Settings.Master), Pct(Settings.Music), Pct(Settings.Sfx), Pct(Settings.Voice), OnOff(Settings.bAnnouncer), OnOff(Settings.bBlockButton),
			OnOff(Settings.bKoSlowmo), OnOff(Settings.bTrails), FBestiaSettings::StyleName(Settings.Style), AiName(Settings.Ai), TEXT(""), TEXT(""), TEXT("")};
		static const TCHAR* const Names[] = {TEXT("Master volume"), TEXT("Music"), TEXT("Effects"), TEXT("Announcer volume"), TEXT("Announcer"), TEXT("Block button"),
			TEXT("KO slow motion"), TEXT("Limb trails"), TEXT("Arena look"), TEXT("CPU level"), TEXT("Keys: player 1"), TEXT("Keys: player 2"), TEXT("Back")};
		TArray<FString> Items;
		for (int32 K = 0; K < S_Count; ++K)
		{
			Items.Add(Vals[K].IsEmpty() ? FString(Names[K]) : FString::Printf(TEXT("%s:  < %s >"), Names[K], *Vals[K]));
		}
		DrawMenu(C, S, TEXT("SETTINGS"), Items, SettingsIndex, TEXT("Settings are kept when you leave this page"));
		return;
	}
	case EBestiaPhase::Keys:
	{
		TArray<FString> Items;
		for (int32 K = 0; K < static_cast<int32>(EBestiaBind::Count); ++K)
		{
			const FKey& Key = Settings.Keys[KeysPlayer][K];
			Items.Add(FString::Printf(TEXT("%s:  %s"), FBestiaSettings::BindName(static_cast<EBestiaBind>(K)),
				bWaitKey && K == KeysIndex ? TEXT("... press a key (Esc cancels)") : *Key.GetDisplayName(false).ToString()));
		}
		Items.Add(TEXT("Reset to defaults"));
		Items.Add(TEXT("Back"));
		DrawMenu(C, S, FString::Printf(TEXT("KEYS  -  PLAYER %d  (left/right: other player)"), KeysPlayer + 1), Items, KeysIndex,
			TEXT("Pads keep their buttons. Menus also take Enter, Space, Esc and Backspace."));
		return;
	}
	default:
		return;
	}
}

void ABestiaSession::DrawFightHud(UCanvas* C, float S)
{
	const GameData& D = Match.Data();
	const MatchState& M = ShownState();
	const float W = C->ClipX, H = C->ClipY;
	const float BarW = W * 0.36f, BarH = 30.f * S, Top = 40.f * S;
	for (int32 I = 0; I < 2; ++I)
	{
		const FighterState& F = M.f[I];
		const float Max = static_cast<float>(D.fighters[F.def].health);
		const float Frac = FMath::Clamp(F.health / Max, 0.f, 1.f);
		const float X = I == 0 ? 40.f * S : W - 40.f * S - BarW;
		HudBox(C, X - 3 * S, Top - 3 * S, BarW + 6 * S, BarH + 6 * S, FLinearColor(0, 0, 0, 0.6f));
		HudBox(C, X, Top, BarW, BarH, FLinearColor(0.25f, 0.05f, 0.05f, 0.9f));
		const float Fill = BarW * Frac;
		HudBox(C, I == 0 ? X + BarW - Fill : X, Top, Fill, BarH, Frac > 0.3f ? FLinearColor(0.95f, 0.8f, 0.2f) : FLinearColor(0.95f, 0.3f, 0.15f));
		// guard meter (M5a): a thin bar under the health, colour by guard_state
		{
			const float GMax = static_cast<float>(FMath::Max(1, D.fighters[F.def].guard));
			const float GFrac = FMath::Clamp(F.guard / GMax, 0.f, 1.f);
			const int32 GS = guard_state(Match.State, D, I);
			const FLinearColor GCol = GS == GS_FULL ? FLinearColor(0.3f, 0.7f, 1.f) : GS == GS_WORN ? FLinearColor(0.9f, 0.85f, 0.3f)
				: GS == GS_CRACKED ? FLinearColor(1.f, 0.45f, 0.15f) : FLinearColor(1.f, 0.1f, 0.1f);
			const float GW = BarW * 0.6f, GH = 5 * S, GY = Top + BarH + 3 * S;
			const float GX = I == 0 ? X + BarW - GW : X;
			HudBox(C, GX, GY, GW, GH, FLinearColor(0, 0, 0, 0.6f));
			HudBox(C, I == 0 ? GX + GW - GW * GFrac : GX, GY, GW * GFrac, GH, GCol);
		}
		const FString Name = FString(UTF8_TO_TCHAR(D.fighters[F.def].code)).ToUpper() + FString::Printf(TEXT("  %d"), F.health);
		HudText(C, Name, I == 0 ? X : X + BarW, Top + BarH + 12 * S, 1.1f * S, FLinearColor::White, I == 0 ? 0.f : 1.f);
		for (int32 K = 0; K < WINS_NEEDED; ++K)
		{
			const float PX = I == 0 ? X + BarW - (K + 1) * 26.f * S : X + K * 26.f * S + 6 * S;
			HudBox(C, PX, Top + BarH + 10 * S, 18 * S, 18 * S, K < F.wins ? FLinearColor(1.f, 0.75f, 0.2f) : FLinearColor(0.2f, 0.2f, 0.2f, 0.8f));
		}
		// the combo count belongs to the fight: not over the KO pause or the result (b002-03)
		if (F.combo_hits >= 2 && Phase == EBestiaPhase::Fight && M.pause == 0 && M.winner < 0 && KoHold == 0)
		{
			HudText(C, FString::Printf(TEXT("%d HITS"), F.combo_hits), I == 0 ? W - 60.f * S : 60.f * S, H * 0.3f, (1.3f + 0.05f * FMath::Min(F.combo_hits, 10)) * S,
				FLinearColor(1.f, 0.6f, 0.2f), I == 0 ? 1.f : 0.f);
		}
	}
	const int32 Timer = FMath::Max(0, (ROUND_FRAMES - M.round_t + 59) / 60);
	HudText(C, Mode == EBestiaMode::Training ? FString(TEXT("--")) : FString::FromInt(Timer), W * 0.5f, Top - 12 * S, 2.0f * S, FLinearColor::White, 0.5f);
	HudText(C, FString::Printf(TEXT("ROUND %d"), M.round), W * 0.5f, Top + 58 * S, 1.1f * S, FLinearColor(0.8f, 0.8f, 0.8f), 0.5f, GEngine->GetMediumFont());
	if (MessageFrames > 0 && Phase == EBestiaPhase::Fight && Shot != EBestiaShot::Ko)
	{
		HudText(C, Message, W * 0.5f, H * 0.36f, 3.0f * S, FLinearColor(1.f, 0.9f, 0.6f), 0.5f);
	}
	FString Label;
	switch (Mode)
	{
	case EBestiaMode::VsCpu: Label = FString::Printf(TEXT("VERSUS CPU (%s)"), *AiName(SelAi).ToUpper()); break;
	case EBestiaMode::Ladder: Label = FString::Printf(TEXT("LADDER %d / %d  (CPU %s)"), LadderStep + 1, Present.Ladder.Num(), *AiName(SelAi).ToUpper()); break;
	case EBestiaMode::Versus: Label = TEXT("2 PLAYERS"); break;
	case EBestiaMode::Training: Label = FString::Printf(TEXT("TRAINING   dummy: %s (F2)   capsules: F1   frame data: F3   reset: R"), HudDummyNames[DummyAction]); break;
	case EBestiaMode::Demo: Label = TEXT("DEMO  -  CPU vs CPU"); break;
	case EBestiaMode::Replay: Label = FString::Printf(TEXT("REPLAY  %lld / %d"), Match.Frames, Match.ReplayFrames()); break;
	case EBestiaMode::Film: Label = TEXT(""); break;
	}
	if (Phase == EBestiaPhase::Fight)
	{
		HudText(C, Label, 40.f * S, H - 56.f * S, 1.1f * S, FLinearColor(0.85f, 0.85f, 0.85f), 0.f, GEngine->GetMediumFont());
	}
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
			HudText(C, Line, 40.f * S, H * 0.62f + I * 32.f * S, 1.1f * S, FLinearColor(0.7f, 1.f, 0.8f), 0.f, GEngine->GetMediumFont());
		}
		HudText(C, FString::Printf(TEXT("frame %d   distance %d mm"), M.t, distance(M)), 40.f * S, H * 0.62f + 64.f * S, 1.1f * S, FLinearColor(0.7f, 1.f, 0.8f), 0.f,
			GEngine->GetMediumFont());
	}
}

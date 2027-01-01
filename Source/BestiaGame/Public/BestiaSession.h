// The running game (M2): screens, the fixed 60 Hz loop over the fight core, grey puppets, the fighting camera, training
// draw, demo and replay, scripted input, frame capture for `bestia ue record` and frame time statistics.
//
// Command line (all optional):
//   -BestiaMode=title|vs|versus|training|demo|replay   start screen or mode (default title)
//   -BestiaP1=mia -BestiaP2=bestie -BestiaAI=easy|medium|hard -BestiaSeed=<n>
//   -BestiaReplay=<file>        replay to play (mode replay)
//   -BestiaScript=<file>        timed key events, shots and quit (see docs/hra.md)
//   -BestiaEvents=<file>        JSON lines: phases, rounds, hits, a state line every second
//   -BestiaRecord=<dir>         every frame as PNG (frame_00000.png ...), encoded by `bestia ue record`
//   -BestiaPerf=<file>          frame time statistics (JSON) at exit
//   -BestiaFrames=<n>           quit after n game frames;  -BestiaFixedStep  one sim step per rendered frame
//   -BestiaQuitOnMatchEnd       quit when the first match (or the replay) ends
//   -BestiaSilhouettes=<dir>    silhouette sheet of every move at its first active frame on the real mesh, then quit
//   -BestiaArena=dome|roof|grove  arena of a direct start;  -BestiaStyle=anime|pbr|lowpoly  arena art look
//   -BestiaShowcase             autopilot tour (M5b): title, move list with every clip, settings, ladder to the ending,
//                               film; the recording of plan M5 (`bestia ue record --showcase`)
//   -BestiaKOs=<n>              quit after n KO rounds (soak, `bestia ue soak`);  -BestiaSpeed=<n>  presentation
//                               ticks per rendered frame (soak only)
//   -BestiaNoIntro              skip fighter intros and the VS screen of a direct start (scripts of older builds)
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "BestiaAnim.h"
#include "BestiaMatch.h"
#include "BestiaPresent.h"
#include "BestiaRig.h"

#include "BestiaSession.generated.h"

class ACameraActor;
class UCanvas;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMesh;
class USkeletalMeshComponent;
class USoundBase;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class UAudioComponent;
class UReverbEffect;
class UMaterialInterface;

UENUM()
enum class EBestiaPhase : uint8
{
	Title,
	Select,
	Fight,
	Result,
	// M5b (appended: the numbers are in events and StateJson)
	Arena,
	Versus,
	Winner,
	LadderMap,
	Ending,
	MoveList,
	Settings,
	Keys,
};

UENUM()
enum class EBestiaMode : uint8
{
	VsCpu,
	Versus,
	Training,
	Demo,
	Replay,
	Ladder,
	Film,
};

/** Camera shots of the presentation (M5b). */
enum class EBestiaShot : uint8
{
	Fight,
	Intro,
	Throw,
	Big,
	Ko,
	Winner,
	Select,
	ArenaTour,
	Ending,
};

USTRUCT()
struct FBestiaSoundList
{
	GENERATED_BODY()
	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> List;
};

UCLASS()
class BESTIAGAME_API ABestiaSession : public AActor
{
	GENERATED_BODY()

public:
	ABestiaSession();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** The session of a world, if one runs. */
	static ABestiaSession* Find(const UWorld* World);

	/** Drawn by ABestiaHUD. */
	void DrawHud(UCanvas* Canvas);

	// agent tools (BestiaToolset) and tests
	FString StateJson() const;
	bool LoadReplayFile(const FString& Path, FString& Error);
	/** Stops the live loop and advances the match by N fixed steps at once (N <= 3600). */
	int32 StepFrames(int32 N);
	/** Resumes the live loop after StepFrames. */
	void Resume() { bManualStep = false; }
	/** Asks the viewport for a PNG of the next frame (with the HUD); returns the path it will write. */
	FString CaptureShot(const FString& Path);
	FString FrameStatsJson() const;
	bool ReloadData(FString& Error);
	void StartFight(EBestiaMode InMode);

	FBestiaMatch Match;
	EBestiaPhase Phase = EBestiaPhase::Title;
	EBestiaMode Mode = EBestiaMode::VsCpu;
	bool bPaused = false;
	int32 MenuIndex = 0;
	int32 SelFighter[2] = {0, 1};
	int32 SelAi = 1;
	bool bShowCapsules = false;
	bool bShowFrameData = false;
	int32 DummyAction = 0;
	int64 GameFrame = 0;

	// M5b presentation state (public for tests and agent tools)
	FBestiaPresentConfig Present;
	FBestiaSettings Settings;
	int32 ArenaSel = 0;
	int32 LadderStep = 0;
	int32 KoCount = 0;
	double LastAliveLog = 0.0;
	/** Switches the arena dressing (geometry by tag, textures of the art style, light, music, reverb). */
	void ApplyArena(int32 Index, bool bForce = false);
	/** Applies the settings: key bindings, volumes, art style. */
	void ApplySettings();
	/** Core arena index (Data/arenas, rules) of a presentation arena and back, matched by name. */
	int32 CoreArena(int32 PresentIndex) const;
	int32 PresentArena(int32 CoreIndex) const;

protected:
	UPROPERTY(EditAnywhere, Category = "Bestia")
	TObjectPtr<UStaticMesh> CylinderMesh;
	UPROPERTY(EditAnywhere, Category = "Bestia")
	TObjectPtr<UStaticMesh> SphereMesh;
	UPROPERTY(EditAnywhere, Category = "Bestia")
	TObjectPtr<UMaterialInterface> ShapeMaterial;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Cylinders;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Spheres;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> FighterMaterials;
	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Camera;
	/** Fighters with a mesh (M4); a fighter without one keeps its capsule puppet. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USkeletalMeshComponent>> Bodies;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> RimMids; // M_Rim per side for mirror matches
	bool bRimOn[2] = {false, false};
	/** Hit sparks and flashes: per kind (hit, counter, block) a stretched cube and a sphere, unlit and glowing. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> SparkMeshes;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> FlashMeshes;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY(Transient)
	TMap<FName, FBestiaSoundList> Sounds;
	/** Meshes and clips of ClipSets: referenced here so the garbage collector keeps them (a freed clip crashed b002). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> AnimAssets;
	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> SilCapture;
	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> SilTarget;
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> SilBody;
	/** Limb trails (M5b): per fighter a glowing beam chain behind the striking limb. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> TrailMeshes;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MusicComp;
	UPROPERTY(Transient)
	TObjectPtr<UReverbEffect> Reverb;
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<USoundBase>> NamedSounds;    // announcer, music, ui (by name under /Game/Audio/<group>/)
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> ArenaMids;
	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> ArenaActors;

private:
	TArray<FBestiaRig> Rigs;           // per fighter definition (GameData index)
	FBestiaAnimConfig AnimConfig;
	TArray<FBestiaClipSet> ClipSets;   // per fighter definition; Mesh() null = capsule puppet
	FBestiaAnimContext AnimCtx[2];
	struct FSpark
	{
		FVector Pos, Vel;
		int32 Life = 0, MaxLife = 1, Kind = 0;
		bool bFlash = false;
		float Size = 1.f;
	};
	TArray<FSpark> Sparks;
	int32 SoundPick = 0;
	int32 StepPhase[2] = {0, 0};
	FBestiaRigMemory RigMem[2];
	FVector CamSide = FVector(0, 1, 0);
	FVector CamMid = FVector::ZeroVector;
	float CamDist = 600.f;
	bool bCamInit = false;
	int32 CamRound = -1; // round the camera last framed; a new round or match snaps it back with P1 on the left
	int32 CamT = 0;
	double Accumulator = 0.0;
	bool bFixedStep = false;
	bool bManualStep = false;
	int32 IntroFrames = 0;
	int32 ResultFrames = 0;
	int32 KoHold = 0;                     // game frames the KO stays before the core's pause runs
	static constexpr int32 KoHoldFrames = 90;
	int64 EndStart = 0;                   // game frame the round ended (KO and win clips run from it)
	bool bWasOver = false;
	int32 Flash[2] = {0, 0};
	int32 FlashKind[2] = {0, 0};
	int32 LastEventFrame[2] = {-1000, -1000};
	int32 LastEvent[2] = {0, 0};
	int32 Advantage[2] = {0, 0};
	int32 PendingAdvantage = -1; // defender index whose advantage is measured when both act again
	int32 AdvantageStart = 0;
	int32 LastRound = 1;
	int32 LastWinner = -1;
	FString Message;
	int32 MessageFrames = 0;
	bool bAutoQuitOnMatchEnd = false;
	bool bQuitRequested = false;
	int64 QuitAtFrame = -1;
	int32 DemoCount = 0;

	// M5b presentation
	struct FCallout
	{
		FString Text;
		FLinearColor Color;
		int32 Side = 0;
		int32 Frames = 0;
	};
	TArray<FCallout> Callouts;
	EBestiaShot Shot = EBestiaShot::Fight;
	int32 ShotFrames = 0, ShotLen = 1, ShotSubject = 0;
	FVector CamPos = FVector::ZeroVector, CamLook = FVector::ZeroVector;
	FVector BlendFromPos = FVector::ZeroVector, BlendFromLook = FVector::ZeroVector;
	int32 BlendLeft = 0;
	int32 CurArena = -1, CurStyle = -1;
	TArray<bestia::MatchState> History;  // last states of the fight, for the KO replay
	int32 KoReplayLeft = 0, KoReplayLen = 0, KoVictim = 0;
	bestia::MatchState ReplayShow;       // the state the KO replay shows this frame
	float ReplaySub = 0.f;
	bool bShowReplay = false;
	TArray<FVector> Trail[2];
	FString MusicNow;
	TArray<FName> AnnounceQueue;
	int64 LastAnnounce = -1000;
	int32 FighterIntro = 0;               // frames left of the fighter intros before the round intro
	int32 PhaseFrames = 0;                // frames since the phase began (screens, autopilot)
	EBestiaPhase LastPhase = EBestiaPhase::Title;
	int32 SelectRows = 4;
	int32 LadderFighter = 0;
	bool bLadderWon = false;
	int32 MoveListFighter = 0, MoveListIndex = 0, MoveListTop = 0;
	bool bGallery = false;
	int32 GalleryIndex = 0, GalleryFrame = 0;
	TArray<FString> GalleryNames;
	int32 SettingsIndex = 0, KeysPlayer = 0, KeysIndex = 0;
	bool bWaitKey = false;
	int32 EndingPage = 0;
	TArray<FBestiaFilm::FCandidate> FilmPicks;
	int32 FilmIndex = 0;
	bool bHideHud = false;
	int32 SlowAccum = 0;
	bool bAutopilot = false;
	int32 AutoStage = 0;
	bool bAutoLastClip = false; // the showcase reached the gallery's last clip and waits for it to end
	int32 KoTarget = 0;
	int32 SimSpeed = 1;
	bool bNoIntro = false;
	int32 WinQuote = 0;
	bool bOverride[2] = {false, false};
	FBestiaClipPick OverridePick[2];
	struct FMenuIn
	{
		bool Up = false, Down = false, Left = false, Right = false, Ok = false, Back = false;
	} MenuIn;
	int32 Rounds[2] = {0, 0};

	// script
	struct FScriptLine
	{
		int64 Frame = 0;
		FString Op, Arg;
	};
	TArray<FScriptLine> Script;
	int32 ScriptPos = 0;
	struct FPendingUp
	{
		int64 Frame;
		FKey Key;
	};
	TArray<FPendingUp> PendingUps;

	// output
	FString EventsPath, RecordDir, PerfPath;
	TArray<FString> EventLines;
	int64 RecordedFrames = 0;
	FString PendingShot;
	FDelegateHandle ShotHandle;
	TArray<double> FrameMs, GpuMs, GameMs, RenderMs;
	double LastFrameTime = 0.0;
	TAtomic<int32> PendingWrites{0};

	void LoadRigs();
	void CreateVisuals();
	void SetupCamera();
	void ParseCommandLine();
	void RunScript();
	void TickMenus();
	void TickFight(float DeltaSeconds);
	void StepOnce();
	/** Player's keys as a core mask; directions are read from Side's place on screen (default: the player's own). */
	bestia::InputMask HumanMask(int32 Player, int32 Side = -1) const;
	bestia::InputMask DummyMask() const;
	void UpdatePuppets();
	bool HasMesh(int32 Side) const;
	void LoadAnimAndSounds();
	void PlaySound(FName Event, float Volume = 1.f);
	void SpawnHit(const FVector& At, int32 Kind, float Strength);
	void UpdateSparks();
	/** Where fighter Att's current move touches (its hit capsule tip), world cm. */
	FVector StrikePoint(int32 Att) const;
	void AudioVisualEvents(const bestia::MatchState& Before);
	/** Silhouette sheet (-BestiaSilhouettes): one move posed per tick, captured the next tick (bones reach the renderer at the end of a tick). */
	struct FSilItem
	{
		int32 Fighter = 0, Move = 0;
		TArray<uint8> Mask;
	};
	FString SilDir;
	TArray<FSilItem> SilItems;
	int32 SilNext = -1;
	int32 SilWait = 0;  // ticks to wait before the next capture (meshes and shaders still loading in a packaged game)
	void StartSilhouettes();
	bool TickSilhouettes();
	void WriteSilhouettes();
	/** Hit flash per rendered frame (also while the core waits in a round intro). */
	void UpdateColors();
	void UpdateCamera(float DeltaSeconds);
	void DrawCapsules() const;
	void OnMatchOver();
	void Event(const FString& Kind, const FString& JsonFields = FString());
	void FlushEvents();
	void OnShot(int32 Width, int32 Height, const TArray<FColor>& Colors);
	void RecordFrameTimes();
	void WritePerf();
	void Quit();
	bool OnLeftOfScreen(int32 Player) const;

	// M5b
	void LoadPresentation();
	void SetPhase(EBestiaPhase P);
	void ReadMenuInput();
	void Autopilot();
	void StartLadderFight();
	/** Fighter index of a ladder step: a named one, the mirror, or the next of the others in turn. */
	int32 LadderOpponent(int32 Step) const;
	void StartFilm();
	void BeginFighterIntros();
	void Announce(const FString& Line);
	void TickAnnouncer();
	void PlayMusic(const FString& Name);
	void PlayUi(const TCHAR* Name);
	void PlayLine(FName Key, float Volume, float Pitch = 1.f);
	void Callout(const FString& Key, int32 Side);
	void PresentEvents(const bestia::MatchState& Before);
	void StartShot(EBestiaShot S, int32 Len, int32 Subject, bool bCut);
	void ShotCamera(EBestiaShot S, const bestia::MatchState& St, FVector& Pos, FVector& Look) const;
	void UpdateTrails();
	void StartKoReplay(int32 Victim);
	const bestia::MatchState& ShownState() const { return bShowReplay ? ReplayShow : Match.State; }
	void PoseForScreen();
	FString FighterName(int32 Def) const;
	FString AiName(int32 Level) const;
	int32 AiCount() const;
	void TickScreen();
	void DrawScreen(UCanvas* C, float S);
	void DrawCallouts(UCanvas* C, float S);
	void DrawKeysPanel(UCanvas* C, float S, float Y);

	// HUD pieces
	void DrawFightHud(UCanvas* C, float S);
	void DrawMenu(UCanvas* C, float S, const FString& Title, const TArray<FString>& Items, int32 Selected, const FString& Footer);
};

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
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "BestiaMatch.h"
#include "BestiaRig.h"

#include "BestiaSession.generated.h"

class ACameraActor;
class UCanvas;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMesh;

UENUM()
enum class EBestiaPhase : uint8
{
	Title,
	Select,
	Fight,
	Result,
};

UENUM()
enum class EBestiaMode : uint8
{
	VsCpu,
	Versus,
	Training,
	Demo,
	Replay,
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

private:
	TArray<FBestiaRig> Rigs;           // per fighter definition (GameData index)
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

	// HUD pieces
	void DrawFightHud(UCanvas* C, float S);
	void DrawMenu(UCanvas* C, float S, const FString& Title, const TArray<FString>& Items, int32 Selected, const FString& Footer);
};

#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/RunResult.h"
#include "Modules/ModuleManager.h"
#include "UObject/UObjectGlobals.h"

#include "BestiaData.h"
#include "BestiaInput.h"
#include "BestiaSim/Tourney.h"
#include "Templates/UniquePtr.h"

DEFINE_LOG_CATEGORY_STATIC(LogBestia, Log, All);

/**
 * Game runtime (the session, puppets, camera and HUD live in ABestiaSession). The module reports to the agent harness: native -game runs print no UE_RUN READY by themselves,
 * so the game prints it once the first map is up, with the core's hash of one golden run (seed1). With -BestiaQuitAfterFrames=<n>
 * it ends itself n frames later (-ExitTimeout stays a failure limit).
 */
class FBestiaGameModule : public FDefaultGameModuleImpl
{
	FDelegateHandle MapLoaded;
	FTSTicker::FDelegateHandle Ticker;
	int32 FramesLeft = -1;

	virtual void StartupModule() override
	{
		MapLoaded = FCoreUObjectDelegates::PostLoadMapWithWorld.AddRaw(this, &FBestiaGameModule::OnMapLoaded);
	}

	virtual void ShutdownModule() override
	{
		FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(MapLoaded);
		FBestiaInput::Uninstall();
		if (Ticker.IsValid())
		{
			FTSTicker::RemoveTicker(Ticker);
		}
	}

	void OnMapLoaded(UWorld* World)
	{
		if (!World || !World->IsGameWorld() || FramesLeft >= 0 || Ticker.IsValid())
		{
			return;
		}
		TUniquePtr<bestia::GameData> Data = MakeUnique<bestia::GameData>();
		FString Error;
		if (BestiaLoadData(*Data, Error))
		{
			const uint64 Hash = bestia::golden_seed_hash(*Data, 1);
			UE_LOG(LogBestia, Display, TEXT("BestiaHash seed1 %016llx"), static_cast<unsigned long long>(Hash));
		}
		else
		{
			UE_LOG(LogBestia, Error, TEXT("Bestia data: %s"), *Error);
		}
		UE::RunResult::Marker(TEXT("READY"), FString::Printf(TEXT("map=%s"), *World->GetMapName()));

		int32 Frames = 0;
		if (FParse::Value(FCommandLine::Get(), TEXT("BestiaQuitAfterFrames="), Frames) && Frames > 0)
		{
			FramesLeft = Frames;
			Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FBestiaGameModule::Tick));
		}
	}

	bool Tick(float)
	{
		if (--FramesLeft > 0)
		{
			return true;
		}
		UE_LOG(LogBestia, Display, TEXT("BestiaQuitAfterFrames reached, exiting"));
		Ticker.Reset();
		FPlatformMisc::RequestExitWithStatus(false, 0);
		return false;
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FBestiaGameModule, BestiaGame, "Bestiarena");

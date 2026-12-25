#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/RunResult.h"
#include "Modules/ModuleManager.h"
#include "UObject/UObjectGlobals.h"

#include "BestiaSim/Match.h"

DEFINE_LOG_CATEGORY_STATIC(LogBestia, Log, All);

/**
 * Game runtime. In M0 it only reports to the agent harness: native -game runs print no UE_RUN READY by themselves,
 * so the game prints it once the first map is up, with the core's hash of one scenario. With -BestiaQuitAfterFrames=<n>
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
		const bestia::Scenario& Sc = bestia::SCENARIOS[1];
		const uint64 Hash = bestia::state_hash(bestia::run_scenario(Sc));
		UE_LOG(LogBestia, Display, TEXT("BestiaHash %s %016llx"), ANSI_TO_TCHAR(Sc.name), static_cast<unsigned long long>(Hash));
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

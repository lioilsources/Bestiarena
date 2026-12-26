// M2 gate: the game's own match loop (FBestiaMatch, the code ABestiaSession runs) plays replays recorded by simcli and
// ends on simcli's final hash. `bestia ue test` writes 20 replays (different fighters, AI levels and test bots) into
// Saved/BestiaReplays before the run and compares the BestiaReplay lines of the log as well.
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include "BestiaMatch.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBestiaReplayParityTest, "Bestia.Game.ReplayParity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FBestiaReplayParityTest::RunTest(const FString&)
{
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("BestiaReplays");
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Dir / TEXT("*.bra")), true, false);
	Files.Sort();
	if (!TestTrue(TEXT("at least 20 replays in Saved/BestiaReplays (bestia ue test writes them)"), Files.Num() >= 20))
	{
		return false;
	}
	FBestiaMatch Match;
	FString Error;
	if (!TestTrue(TEXT("data loads: ") + Error, Match.LoadData(Error)))
	{
		return false;
	}
	int32 Same = 0;
	for (const FString& Name : Files)
	{
		FString Text;
		if (!TestTrue(Name + TEXT(" reads"), FFileHelper::LoadFileToString(Text, *(Dir / Name))))
		{
			continue;
		}
		if (!TestTrue(Name + TEXT(" starts: ") + Error, Match.StartReplay(Text, Error)))
		{
			continue;
		}
		while (Match.Step(0, 0))
		{
		}
		const uint64 Hash = bestia::state_hash(Match.State);
		const bool bSame = Match.ReplayHashMatches();
		TestTrue(FString::Printf(TEXT("%s final hash %016llx = simcli %016llx"), *Name, static_cast<unsigned long long>(Hash),
			static_cast<unsigned long long>(Match.ExpectedHash())), bSame);
		Same += bSame ? 1 : 0;
		UE_LOG(LogTemp, Display, TEXT("BestiaReplay %s %016llx frames=%lld"), *FPaths::GetBaseFilename(Name), static_cast<unsigned long long>(Hash), Match.Frames);
	}
	UE_LOG(LogTemp, Display, TEXT("BestiaReplayParity %d/%d"), Same, Files.Num());
	return true;
}

#endif

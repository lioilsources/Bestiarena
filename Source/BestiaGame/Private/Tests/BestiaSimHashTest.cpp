// Hash parity of the core inside the engine (plan B3): every scenario against Tools/simcli/golden.txt, which simcli
// writes and CI checks on Linux. `bestia ue test` also compares the logged lines with a fresh `simcli --hash`.
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include "BestiaSim/Match.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBestiaSimHashTest, "Bestia.Sim.HashParity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FBestiaSimHashTest::RunTest(const FString&)
{
	TArray<FString> Lines;
	if (!TestTrue(TEXT("golden file loads"), FFileHelper::LoadFileToStringArray(Lines, *(FPaths::ProjectDir() / TEXT("Tools/simcli/golden.txt")))))
	{
		return false;
	}
	TMap<FString, FString> Golden;
	for (const FString& Line : Lines)
	{
		FString Name, Hash;
		if (Line.Split(TEXT(" "), &Name, &Hash))
		{
			Golden.Add(Name, Hash.TrimStartAndEnd());
		}
	}
	TestEqual(TEXT("number of scenarios"), Golden.Num(), bestia::SCENARIO_COUNT);
	for (const bestia::Scenario& Sc : bestia::SCENARIOS)
	{
		const FString Name = ANSI_TO_TCHAR(Sc.name);
		const FString Hash = FString::Printf(TEXT("%016llx"), static_cast<unsigned long long>(bestia::state_hash(bestia::run_scenario(Sc))));
		const FString* Want = Golden.Find(Name);
		if (TestNotNull(Name + TEXT(" is in the golden file"), Want))
		{
			TestEqual(Name + TEXT(" hash"), Hash, *Want);
		}
		UE_LOG(LogTemp, Display, TEXT("BestiaHash %s %s"), *Name, *Hash);
	}
	return true;
}

#endif

// Hash parity of the core inside the engine (plan B3): every golden run against Tools/simcli/golden.txt, which simcli
// writes and CI checks on Linux. The engine loads the same Data/ bytes (BestiaLoadData) and hands them to the core.
// `bestia ue test` also compares the logged lines with a fresh `simcli --hash`.
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Templates/UniquePtr.h"

#include "BestiaData.h"
#include "BestiaSim/Tourney.h"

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
	TUniquePtr<bestia::GameData> Data = MakeUnique<bestia::GameData>();
	FString Error;
	if (!TestTrue(TEXT("data loads: ") + Error, BestiaLoadData(*Data, Error)))
	{
		return false;
	}
	const std::vector<bestia::GoldenEntry> Entries = bestia::golden_hashes(*Data);
	TestEqual(TEXT("number of golden runs"), Golden.Num(), static_cast<int32>(Entries.size()));
	for (const bestia::GoldenEntry& Entry : Entries)
	{
		const FString Name = UTF8_TO_TCHAR(Entry.name.c_str());
		const FString Hash = FString::Printf(TEXT("%016llx"), static_cast<unsigned long long>(Entry.hash));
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

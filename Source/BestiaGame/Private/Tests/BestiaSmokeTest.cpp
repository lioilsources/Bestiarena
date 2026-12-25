// The project skeleton works: the empty map made by `bestia ue levels` exists and loads as a world.
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBestiaSmokeTest, "Bestia.Smoke.EmptyMap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBestiaSmokeTest::RunTest(const FString&)
{
	const TCHAR* Map = TEXT("/Game/Maps/Empty");
	if (!TestTrue(TEXT("map package exists (bestia ue levels)"), FPackageName::DoesPackageExist(Map)))
	{
		return false;
	}
	UPackage* Package = LoadPackage(nullptr, Map, LOAD_None);
	TestNotNull(TEXT("map loads"), Package ? UWorld::FindWorldInPackage(Package) : nullptr);
	return true;
}

#endif

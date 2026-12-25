#include "Levels/BestiaLevelsCommandlet.h"

#include "Engine/World.h"
#include "Factories/WorldFactory.h"
#include "GameFramework/PlayerStart.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/RunResult.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogBestiaLevels, Log, All);

namespace
{
	/** Never loads the previous file, so nothing made by hand can survive. */
	UWorld* NewMap(const FString& PackageName, const TCHAR* Name)
	{
		UPackage* Package = CreatePackage(*PackageName);
		Package->MarkAsFullyLoaded(); // an existing file must not be merged in, and SavePackage refuses a partial package
		UWorldFactory* Factory = NewObject<UWorldFactory>();
		Factory->WorldType = EWorldType::Inactive;
		Factory->bInformEngineOfWorld = false;
		Factory->bCreateWorldPartition = false;
		return CastChecked<UWorld>(Factory->FactoryCreateNew(UWorld::StaticClass(), Package, Name, RF_Public | RF_Standalone, nullptr, GWarn));
	}

	/** Saves and reports with the project's own marker: the exit code may count foreign errors (seen in SjezdUE). */
	bool SaveMap(UWorld* World)
	{
		UPackage* Package = World->GetPackage();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetMapPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		const bool bSaved = UPackage::SavePackage(Package, World, *File, Args) && FPaths::FileExists(File);
		World->DestroyWorld(false);
		if (bSaved)
		{
			UE_LOG(LogBestiaLevels, Display, TEXT("BESTIA_LEVELS_OK %s"), *Package->GetName());
			UE::RunResult::Marker(TEXT("BESTIA_LEVELS"), FString::Printf(TEXT("ok %s"), *Package->GetName()));
		}
		else
		{
			UE_LOG(LogBestiaLevels, Error, TEXT("BESTIA_LEVELS_FAILED %s"), *Package->GetName());
		}
		return bSaved;
	}
}

int32 UBestiaLevelsCommandlet::Main(const FString&)
{
	UWorld* Empty = NewMap(TEXT("/Game/Maps/Empty"), TEXT("Empty"));
	Empty->SpawnActor<APlayerStart>();
	return SaveMap(Empty) ? 0 : 1;
}

#include "Levels/BestiaLevelsCommandlet.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Factories/WorldFactory.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/RunResult.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include "BestiaGameMode.h"
#include "BestiaSim/Match.h"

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

	bool SavePackageFile(UPackage* Package, UObject* Asset, const FString& Extension)
	{
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), Extension);
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		return UPackage::SavePackage(Package, Asset, *File, Args) && FPaths::FileExists(File);
	}

	/** Saves and reports with the project's own marker: the exit code may count foreign errors (seen in SjezdUE). */
	bool SaveMap(UWorld* World)
	{
		UPackage* Package = World->GetPackage();
		const bool bSaved = SavePackageFile(Package, World, FPackageName::GetMapPackageExtension());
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

	/** A grey material instance of the engine's basic shape material, made fresh each run. */
	UMaterialInterface* Grey(const TCHAR* Name, const FLinearColor& Color, bool& bOk)
	{
		UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		const FString PackageName = FString(TEXT("/Game/Materials/")) + Name;
		UPackage* Package = CreatePackage(*PackageName);
		Package->MarkAsFullyLoaded();
		UMaterialInstanceConstant* Mi = NewObject<UMaterialInstanceConstant>(Package, Name, RF_Public | RF_Standalone);
		Mi->SetParentEditorOnly(Parent);
		Mi->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Color")), Color);
		Mi->PostEditChange();
		bOk &= SavePackageFile(Package, Mi, FPackageName::GetAssetPackageExtension());
		return Mi;
	}

	AStaticMeshActor* Shape(UWorld* World, UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& At, const FVector& Scale, const FRotator& Rot = FRotator::ZeroRotator)
	{
		AStaticMeshActor* A = World->SpawnActor<AStaticMeshActor>(At, Rot);
		UStaticMeshComponent* C = A->GetStaticMeshComponent();
		C->SetMobility(EComponentMobility::Static);
		C->SetStaticMesh(Mesh);
		C->SetMaterial(0, Mat);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		A->SetActorScale3D(Scale);
		return A;
	}

	/**
	 * The grey arena (plan M2): the dome's floor of radius ARENA_RADIUS, an orange ring of markers at the invisible edge,
	 * an outer floor and pillars for depth, sun, sky, fog. The game mode comes from the world settings; the session that
	 * runs the fight spawns itself at play.
	 */
	bool BuildArena()
	{
		bool bOk = true;
		UMaterialInterface* Floor = Grey(TEXT("MI_Floor"), FLinearColor(0.32f, 0.32f, 0.33f), bOk);
		UMaterialInterface* Outer = Grey(TEXT("MI_Outer"), FLinearColor(0.12f, 0.12f, 0.13f), bOk);
		UMaterialInterface* Edge = Grey(TEXT("MI_Edge"), FLinearColor(0.85f, 0.42f, 0.12f), bOk);
		UMaterialInterface* Pillar = Grey(TEXT("MI_Pillar"), FLinearColor(0.45f, 0.45f, 0.47f), bOk);
		UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		if (!bOk || !Cylinder || !Cube || !Sphere)
		{
			UE_LOG(LogBestiaLevels, Error, TEXT("BESTIA_LEVELS_FAILED materials or basic shapes"));
			return false;
		}
		UWorld* World = NewMap(TEXT("/Game/Maps/Arena"), TEXT("Arena"));
		AWorldSettings* Settings = World->GetWorldSettings();
		Settings->DefaultGameMode = ABestiaGameMode::StaticClass();
		Settings->bForceNoPrecomputedLighting = true;

		const float R = bestia::ARENA_RADIUS * 0.1f; // cm
		Shape(World, Cylinder, Floor, FVector(0, 0, -5), FVector(R / 50.f, R / 50.f, 0.1f));
		Shape(World, Cylinder, Outer, FVector(0, 0, -12), FVector(R * 4.f / 50.f, R * 4.f / 50.f, 0.1f));
		const int32 Markers = 48;
		for (int32 K = 0; K < Markers; ++K)
		{
			const float A = 2.f * PI * K / Markers;
			Shape(World, Cube, Edge, FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, 1.f), FVector(0.5f, 0.12f, 0.06f), FRotator(0, FMath::RadiansToDegrees(A) + 90.f, 0));
		}
		for (int32 K = 0; K < 8; ++K)
		{
			const float A = 2.f * PI * (K + 0.5f) / 8;
			const FVector At(FMath::Cos(A) * R * 1.9f, FMath::Sin(A) * R * 1.9f, 0);
			Shape(World, Cylinder, Pillar, At + FVector(0, 0, 400), FVector(1.2f, 1.2f, 8.f));
			Shape(World, Sphere, Edge, At + FVector(0, 0, 830), FVector(1.4f));
		}
		Shape(World, Cylinder, Pillar, FVector(0, 0, -2), FVector(0.6f, 0.6f, 0.06f)); // centre mark

		ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector(0, 0, 1000), FRotator(-48.f, 35.f, 0));
		UDirectionalLightComponent* SunC = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
		SunC->SetMobility(EComponentMobility::Movable);
		SunC->SetIntensity(6.f);
		SunC->SetAtmosphereSunLight(true);
		SunC->DynamicShadowDistanceMovableLight = 4000.f;
		SunC->DynamicShadowCascades = 2;

		ASkyLight* Sky = World->SpawnActor<ASkyLight>(FVector(0, 0, 600), FRotator::ZeroRotator);
		USkyLightComponent* SkyC = Sky->GetLightComponent();
		SkyC->SetMobility(EComponentMobility::Movable);
		SkyC->bRealTimeCapture = true;
		SkyC->SetIntensity(1.f);

		World->SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator);
		AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(FVector(0, 0, -100), FRotator::ZeroRotator);
		Fog->GetComponent()->SetFogDensity(0.01f);

		APostProcessVolume* Post = World->SpawnActor<APostProcessVolume>();
		Post->bUnbound = true;
		Post->Settings.bOverride_AutoExposureMinBrightness = true;
		Post->Settings.bOverride_AutoExposureMaxBrightness = true;
		Post->Settings.AutoExposureMinBrightness = 1.f;
		Post->Settings.AutoExposureMaxBrightness = 1.f;
		Post->Settings.bOverride_MotionBlurAmount = true;
		Post->Settings.MotionBlurAmount = 0.f;

		World->SpawnActor<APlayerStart>(FVector(0, -600, 100), FRotator::ZeroRotator);
		return SaveMap(World);
	}
}

int32 UBestiaLevelsCommandlet::Main(const FString&)
{
	UWorld* Empty = NewMap(TEXT("/Game/Maps/Empty"), TEXT("Empty"));
	Empty->SpawnActor<APlayerStart>();
	const bool bEmpty = SaveMap(Empty);
	const bool bArena = BuildArena();
	return bEmpty && bArena ? 0 : 1;
}

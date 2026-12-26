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
#include "Materials/Material.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Components/PointLightComponent.h"
#include "Engine/PointLight.h"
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

	/**
	 * A parent material made from nodes, fresh each run. Lit: base colour, roughness, metallic and a glow added as
	 * emission (light strips, ring lines). Unlit: only the glow (hit sparks, M_Glow).
	 */
	UMaterial* NodeMaterial(const TCHAR* Name, bool bUnlit, bool& bOk)
	{
		const FString PackageName = FString(TEXT("/Game/Materials/")) + Name;
		UPackage* Package = CreatePackage(*PackageName);
		Package->MarkAsFullyLoaded();
		UMaterial* M = NewObject<UMaterial>(Package, Name, RF_Public | RF_Standalone);
		UMaterialEditorOnlyData* Ed = M->GetEditorOnlyData();
		auto Vector = [M](const TCHAR* Param, const FLinearColor& Def) {
			UMaterialExpressionVectorParameter* V = NewObject<UMaterialExpressionVectorParameter>(M);
			V->ParameterName = Param;
			V->DefaultValue = Def;
			M->GetExpressionCollection().AddExpression(V);
			return V;
		};
		auto Scalar = [M](const TCHAR* Param, float Def) {
			UMaterialExpressionScalarParameter* V = NewObject<UMaterialExpressionScalarParameter>(M);
			V->ParameterName = Param;
			V->DefaultValue = Def;
			M->GetExpressionCollection().AddExpression(V);
			return V;
		};
		M->bUsedWithInstancedStaticMeshes = true;
		if (bUnlit)
		{
			M->SetShadingModel(MSM_Unlit);
			Ed->EmissiveColor.Expression = Vector(TEXT("Color"), FLinearColor(4.f, 2.f, 0.5f));
		}
		else
		{
			Ed->BaseColor.Expression = Vector(TEXT("Color"), FLinearColor(0.3f, 0.3f, 0.32f));
			Ed->Roughness.Expression = Scalar(TEXT("Roughness"), 0.6f);
			Ed->Metallic.Expression = Scalar(TEXT("Metallic"), 0.f);
			Ed->EmissiveColor.Expression = Vector(TEXT("Glow"), FLinearColor::Black);
		}
		M->PostEditChange();
		bOk &= SavePackageFile(Package, M, FPackageName::GetAssetPackageExtension());
		return M;
	}

	UMaterialInterface* Inst(UMaterial* Parent, const TCHAR* Name, const FLinearColor& Color, float Roughness, float Metallic, const FLinearColor& Glow, bool& bOk)
	{
		const FString PackageName = FString(TEXT("/Game/Materials/")) + Name;
		UPackage* Package = CreatePackage(*PackageName);
		Package->MarkAsFullyLoaded();
		UMaterialInstanceConstant* Mi = NewObject<UMaterialInstanceConstant>(Package, Name, RF_Public | RF_Standalone);
		Mi->SetParentEditorOnly(Parent);
		Mi->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Color")), Color);
		Mi->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Roughness")), Roughness);
		Mi->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Metallic")), Metallic);
		Mi->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Glow")), Glow);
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
	 * The arena `dome` (plan ch. 1.1, M4): a round quarantine hall. The fight floor of radius ARENA_RADIUS with a glowing
	 * edge line just outside the core's edge (a body never stands beyond it), an outer floor, a low barrier ring, a
	 * wall of panels with light strips and a glass dome of ribs with a light ring at the top. Everything is basic shapes
	 * with node materials made here; the generated art comes later. The game mode comes from the world settings.
	 */
	bool BuildArena()
	{
		bool bOk = true;
		UMaterial* Lit = NodeMaterial(TEXT("M_Arena"), false, bOk);
		NodeMaterial(TEXT("M_Glow"), true, bOk); // hit sparks (ABestiaSession)
		const FLinearColor NoGlow = FLinearColor::Black;
		UMaterialInterface* Floor = Inst(Lit, TEXT("MI_Floor"), FLinearColor(0.20f, 0.21f, 0.23f), 0.42f, 0.55f, NoGlow, bOk);
		UMaterialInterface* Inlay = Inst(Lit, TEXT("MI_Inlay"), FLinearColor(0.08f, 0.09f, 0.10f), 0.5f, 0.3f, NoGlow, bOk);
		UMaterialInterface* Outer = Inst(Lit, TEXT("MI_Outer"), FLinearColor(0.06f, 0.06f, 0.07f), 0.7f, 0.2f, NoGlow, bOk);
		UMaterialInterface* Edge = Inst(Lit, TEXT("MI_Edge"), FLinearColor(0.9f, 0.4f, 0.1f), 0.4f, 0.f, FLinearColor(6.f, 2.2f, 0.4f), bOk);
		UMaterialInterface* Cyan = Inst(Lit, TEXT("MI_Strip"), FLinearColor(0.1f, 0.5f, 0.7f), 0.4f, 0.f, FLinearColor(0.4f, 2.4f, 4.f), bOk);
		UMaterialInterface* Wall = Inst(Lit, TEXT("MI_Wall"), FLinearColor(0.16f, 0.17f, 0.19f), 0.5f, 0.6f, NoGlow, bOk);
		UMaterialInterface* Rib = Inst(Lit, TEXT("MI_Rib"), FLinearColor(0.10f, 0.10f, 0.11f), 0.35f, 0.9f, NoGlow, bOk);
		UMaterialInterface* Barrier = Inst(Lit, TEXT("MI_Barrier"), FLinearColor(0.55f, 0.42f, 0.08f), 0.6f, 0.1f, NoGlow, bOk);
		UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		if (!bOk || !Cylinder || !Cube)
		{
			UE_LOG(LogBestiaLevels, Error, TEXT("BESTIA_LEVELS_FAILED materials or basic shapes"));
			return false;
		}
		UWorld* World = NewMap(TEXT("/Game/Maps/Arena"), TEXT("Arena"));
		AWorldSettings* Settings = World->GetWorldSettings();
		Settings->DefaultGameMode = ABestiaGameMode::StaticClass();
		Settings->bForceNoPrecomputedLighting = true;

		const float R = bestia::ARENA_RADIUS * 0.1f; // cm
		const float EdgeR = R + 70.f;                // a body (up to 70 cm from its centre) stays inside the line (b001-05)
		const float WallR = 1700.f, WallH = 900.f;
		// a cube between two points with a square section of Thick cm
		auto Beam = [&](const FVector& A, const FVector& B, float Thick, UMaterialInterface* Mat) {
			const FVector D = B - A;
			const FRotator Rot = FRotationMatrix::MakeFromX(D.GetSafeNormal()).Rotator();
			Shape(World, Cube, Mat, (A + B) * 0.5, FVector(D.Size() / 100.f, Thick / 100.f, Thick / 100.f), Rot);
		};
		auto Ring = [&](float Radius, float Z, int32 N, float Width, float Height, float Fill, UMaterialInterface* Mat) {
			for (int32 K = 0; K < N; ++K)
			{
				const float A = 2.f * PI * K / N;
				const float Len = 2.f * PI * Radius / N * Fill;
				Shape(World, Cube, Mat, FVector(FMath::Cos(A) * Radius, FMath::Sin(A) * Radius, Z), FVector(Width / 100.f, Len / 100.f, Height / 100.f),
					FRotator(0, FMath::RadiansToDegrees(A), 0));
			}
		};

		// floors
		Shape(World, Cylinder, Floor, FVector(0, 0, -5), FVector((EdgeR + 40.f) / 50.f, (EdgeR + 40.f) / 50.f, 0.1f));
		Shape(World, Cylinder, Outer, FVector(0, 0, -12), FVector(WallR / 50.f, WallR / 50.f, 0.1f));
		Shape(World, Cylinder, Inlay, FVector(0, 0, -4.6f), FVector(R * 0.42f / 50.f, R * 0.42f / 50.f, 0.1f));
		Shape(World, Cylinder, Floor, FVector(0, 0, -4.3f), FVector(R * 0.40f / 50.f, R * 0.40f / 50.f, 0.1f));
		Ring(EdgeR, 0.6f, 96, 8.f, 1.2f, 0.92f, Edge);     // the edge line
		Ring(R * 0.42f, 0.8f, 48, 3.f, 0.8f, 0.6f, Cyan);  // decor ring around the centre
		Shape(World, Cylinder, Edge, FVector(0, 0, 0.2f), FVector(0.25f, 0.25f, 0.01f)); // centre mark
		// barrier ring with gaps, the wall of panels, light strips
		// the barrier stands right behind the edge line: the edge of the fight reads as a wall, not as open floor (b002-04)
		Ring(EdgeR + 45.f, 30.f, 32, 20.f, 60.f, 0.86f, Barrier);
		for (int32 K = 0; K < 36; ++K)
		{
			const float A = 2.f * PI * K / 36, A2 = 2.f * PI * (K + 0.5f) / 36;
			const float W = 2.f * PI * WallR / 36;
			Shape(World, Cube, Wall, FVector(FMath::Cos(A2) * WallR, FMath::Sin(A2) * WallR, WallH * 0.5f), FVector(0.3f, W * 0.97f / 100.f, WallH / 100.f),
				FRotator(0, FMath::RadiansToDegrees(A2), 0));
			Shape(World, Cube, Cyan, FVector(FMath::Cos(A) * (WallR - 18.f), FMath::Sin(A) * (WallR - 18.f), WallH * 0.45f), FVector(0.1f, 0.1f, WallH * 0.8f / 100.f),
				FRotator(0, FMath::RadiansToDegrees(A), 0));
		}
		Ring(WallR - 20.f, WallH - 30.f, 72, 20.f, 12.f, 0.95f, Cyan); // strip along the top of the wall
		// the glass dome: ribs from the wall top to a light ring at the apex
		const int32 Ribs = 12, Segs = 9;
		const float Apex = WallH + 1000.f, TopR = 300.f;
		for (int32 K = 0; K < Ribs; ++K)
		{
			const float A = 2.f * PI * K / Ribs;
			const FVector Dir(FMath::Cos(A), FMath::Sin(A), 0);
			for (int32 J = 0; J < Segs; ++J)
			{
				auto P = [&](int32 Step) {
					const float T = static_cast<float>(Step) / Segs * 0.5f * PI;
					const float Rr = TopR + (WallR - TopR) * FMath::Cos(T);
					return Dir * Rr + FVector(0, 0, WallH + (Apex - WallH) * FMath::Sin(T));
				};
				Beam(P(J), P(J + 1), 35.f, Rib);
			}
		}
		Ring(TopR, Apex, 24, 30.f, 20.f, 0.9f, Cyan);
		Ring(TopR + 40.f, Apex - 10.f, 24, 30.f, 30.f, 1.f, Rib);

		APointLight* Fill = World->SpawnActor<APointLight>(FVector(0, 0, 1100), FRotator::ZeroRotator);
		UPointLightComponent* FillC = CastChecked<UPointLightComponent>(Fill->GetLightComponent());
		FillC->SetMobility(EComponentMobility::Movable);
		FillC->SetIntensityUnits(ELightUnits::Candelas);
		FillC->SetIntensity(400.f);
		FillC->SetAttenuationRadius(2600.f);
		FillC->SetCastShadows(false);
		FillC->SetLightColor(FLinearColor(0.75f, 0.85f, 1.f));

		ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector(0, 0, 1000), FRotator(-55.f, 35.f, 0));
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
		SkyC->SetIntensity(0.8f);

		World->SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator);
		AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(FVector(0, 0, -100), FRotator::ZeroRotator);
		Fog->GetComponent()->SetFogDensity(0.02f);
		Fog->GetComponent()->SetFogInscatteringColor(FLinearColor(0.12f, 0.16f, 0.22f));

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

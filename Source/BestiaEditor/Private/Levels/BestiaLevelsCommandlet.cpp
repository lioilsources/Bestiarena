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
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionFresnel.h"
#include "Materials/MaterialExpressionAppendVector.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Components/PointLightComponent.h"
#include "Engine/PointLight.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/RunResult.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include "BestiaGameMode.h"
#include "BestiaSim/Match.h"

namespace
{
/** radius_mm of Data/arenas/<id>.json (the core's rule, M5a) in cm, or the default. */
float LevelArenaRadiusCm(const TCHAR* Id, float DefaultCm)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectDir() / TEXT("Data/arenas") / (FString(Id) + TEXT(".json")))))
	{
		return DefaultCm;
	}
	const int32 At = Text.Find(TEXT("\"radius_mm\""));
	if (At == INDEX_NONE)
	{
		return DefaultCm;
	}
	const int32 Colon = Text.Find(TEXT(":"), ESearchCase::CaseSensitive, ESearchDir::FromStart, At);
	return Colon == INDEX_NONE ? DefaultCm : FCString::Atoi(*Text.Mid(Colon + 1, 12).TrimStart()) * 0.1f;
}
} // namespace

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

	/**
	 * Textured parents (M5b): the generated arena art comes in as textures (`ue assets`), the session swaps them by
	 * arena and art style at run time. Lit: base colour = texture * Color, roughness, metallic, glow = texture * Glow.
	 * Unlit two-sided backdrop: emission = texture * Color. Both tile with the vector parameter Tile (u, v).
	 */
	UMaterial* TexturedMaterial(const TCHAR* Name, bool bUnlit, bool& bOk)
	{
		const FString PackageName = FString(TEXT("/Game/Materials/")) + Name;
		UPackage* Package = CreatePackage(*PackageName);
		Package->MarkAsFullyLoaded();
		UMaterial* M = NewObject<UMaterial>(Package, Name, RF_Public | RF_Standalone);
		UMaterialEditorOnlyData* Ed = M->GetEditorOnlyData();
		auto Add = [M](UMaterialExpression* E) { M->GetExpressionCollection().AddExpression(E); return E; };
		UMaterialExpressionTextureCoordinate* Uv = NewObject<UMaterialExpressionTextureCoordinate>(M);
		Add(Uv);
		UMaterialExpressionVectorParameter* Tile = NewObject<UMaterialExpressionVectorParameter>(M);
		Tile->ParameterName = TEXT("Tile");
		Tile->DefaultValue = FLinearColor(1, 1, 0, 0);
		Add(Tile);
		UMaterialExpressionComponentMask* TileUv = NewObject<UMaterialExpressionComponentMask>(M);
		TileUv->Input.Expression = Tile;
		TileUv->R = TileUv->G = true;
		TileUv->B = TileUv->A = false;
		Add(TileUv);
		UMaterialExpressionMultiply* Scaled = NewObject<UMaterialExpressionMultiply>(M);
		Scaled->A.Expression = Uv;
		Scaled->B.Expression = TileUv;
		Add(Scaled);
		UMaterialExpressionTextureSampleParameter2D* Tex = NewObject<UMaterialExpressionTextureSampleParameter2D>(M);
		Tex->ParameterName = TEXT("Tex");
		Tex->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
		Tex->SamplerType = SAMPLERTYPE_Color;
		Tex->Coordinates.Expression = Scaled;
		Add(Tex);
		UMaterialExpressionVectorParameter* Col = NewObject<UMaterialExpressionVectorParameter>(M);
		Col->ParameterName = TEXT("Color");
		Col->DefaultValue = FLinearColor::White;
		Add(Col);
		UMaterialExpressionMultiply* Tinted = NewObject<UMaterialExpressionMultiply>(M);
		Tinted->A.Expression = Tex;
		Tinted->B.Expression = Col;
		Add(Tinted);
		if (bUnlit)
		{
			M->SetShadingModel(MSM_Unlit);
			M->TwoSided = true;
			Ed->EmissiveColor.Expression = Tinted;
		}
		else
		{
			Ed->BaseColor.Expression = Tinted;
			UMaterialExpressionScalarParameter* R = NewObject<UMaterialExpressionScalarParameter>(M);
			R->ParameterName = TEXT("Roughness");
			R->DefaultValue = 0.6f;
			Ed->Roughness.Expression = Add(R);
			UMaterialExpressionScalarParameter* Me = NewObject<UMaterialExpressionScalarParameter>(M);
			Me->ParameterName = TEXT("Metallic");
			Me->DefaultValue = 0.f;
			Ed->Metallic.Expression = Add(Me);
			UMaterialExpressionVectorParameter* Glow = NewObject<UMaterialExpressionVectorParameter>(M);
			Glow->ParameterName = TEXT("Glow");
			Glow->DefaultValue = FLinearColor::Black;
			Add(Glow);
			UMaterialExpressionMultiply* G = NewObject<UMaterialExpressionMultiply>(M);
			G->A.Expression = Tex;
			G->B.Expression = Glow;
			Ed->EmissiveColor.Expression = Add(G);
		}
		M->PostEditChange();
		bOk &= SavePackageFile(Package, M, FPackageName::GetAssetPackageExtension());
		return M;
	}

	/** M_Rim: translucent unlit fresnel rim in Color, the overlay that tells two copies of one fighter apart (b003-04). */
	UMaterial* RimMaterial(bool& bOk)
	{
		const TCHAR* Name = TEXT("M_Rim");
		UPackage* Package = CreatePackage(*(FString(TEXT("/Game/Materials/")) + Name));
		Package->MarkAsFullyLoaded();
		UMaterial* M = NewObject<UMaterial>(Package, Name, RF_Public | RF_Standalone);
		UMaterialEditorOnlyData* Ed = M->GetEditorOnlyData();
		auto Add = [M](UMaterialExpression* E) { M->GetExpressionCollection().AddExpression(E); return E; };
		M->SetShadingModel(MSM_Unlit);
		M->BlendMode = BLEND_Translucent;
		// an overlay on the fighters' skeletal meshes: without the usage flag the game falls back to the default material
		M->bUsedWithSkeletalMesh = true;
		UMaterialExpressionFresnel* Fr = NewObject<UMaterialExpressionFresnel>(M);
		Fr->Exponent = 2.5f;
		Add(Fr);
		UMaterialExpressionVectorParameter* Col = NewObject<UMaterialExpressionVectorParameter>(M);
		Col->ParameterName = TEXT("Color");
		Col->DefaultValue = FLinearColor(0.2f, 0.6f, 1.f);
		Add(Col);
		UMaterialExpressionMultiply* E = NewObject<UMaterialExpressionMultiply>(M);
		E->A.Expression = Col;
		E->B.Expression = Fr;
		Ed->EmissiveColor.Expression = Add(E);
		UMaterialExpressionScalarParameter* Op = NewObject<UMaterialExpressionScalarParameter>(M);
		Op->ParameterName = TEXT("Opacity");
		Op->DefaultValue = 0.85f;
		Add(Op);
		UMaterialExpressionMultiply* O = NewObject<UMaterialExpressionMultiply>(M);
		O->A.Expression = Op;
		O->B.Expression = Fr;
		Ed->Opacity.Expression = Add(O);
		M->PostEditChange();
		bOk &= SavePackageFile(Package, M, FPackageName::GetAssetPackageExtension());
		return M;
	}

	UMaterialInterface* TexInst(UMaterial* Parent, const TCHAR* Name, const FLinearColor& Color, float Roughness, float Metallic, const FLinearColor& Tile, bool& bOk)
	{
		const FString PackageName = FString(TEXT("/Game/Materials/")) + Name;
		UPackage* Package = CreatePackage(*PackageName);
		Package->MarkAsFullyLoaded();
		UMaterialInstanceConstant* Mi = NewObject<UMaterialInstanceConstant>(Package, Name, RF_Public | RF_Standalone);
		Mi->SetParentEditorOnly(Parent);
		Mi->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Color")), Color);
		Mi->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Tile")), Tile);
		Mi->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Roughness")), Roughness);
		Mi->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Metallic")), Metallic);
		Mi->PostEditChange();
		bOk &= SavePackageFile(Package, Mi, FPackageName::GetAssetPackageExtension());
		return Mi;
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

	/** Tags of the shapes spawned next: the arena they belong to (arena_<id>, the session shows one arena at a time) and
	 *  the part whose texture the session swaps (part_floor, part_wall, part_backdrop). */
	FName GArenaTag, GPartTag;

	AStaticMeshActor* Shape(UWorld* World, UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& At, const FVector& Scale, const FRotator& Rot = FRotator::ZeroRotator)
	{
		AStaticMeshActor* A = World->SpawnActor<AStaticMeshActor>(At, Rot);
		if (!GArenaTag.IsNone())
		{
			A->Tags.Add(GArenaTag);
		}
		if (!GPartTag.IsNone())
		{
			A->Tags.Add(GPartTag);
		}
		UStaticMeshComponent* C = A->GetStaticMeshComponent();
		C->SetMobility(EComponentMobility::Static);
		C->SetStaticMesh(Mesh);
		C->SetMaterial(0, Mat);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (GPartTag == TEXT("part_backdrop"))
		{
			C->SetCastShadow(false); // a closed backdrop cylinder would shade the whole arena from the sun
		}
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
		UMaterialInterface* Outer = Inst(Lit, TEXT("MI_Outer"), FLinearColor(0.06f, 0.06f, 0.07f), 0.7f, 0.2f, NoGlow, bOk);
		UMaterialInterface* Edge = Inst(Lit, TEXT("MI_Edge"), FLinearColor(0.9f, 0.4f, 0.1f), 0.4f, 0.f, FLinearColor(6.f, 2.2f, 0.4f), bOk);
		UMaterialInterface* Cyan = Inst(Lit, TEXT("MI_Strip"), FLinearColor(0.1f, 0.5f, 0.7f), 0.4f, 0.f, FLinearColor(0.4f, 2.4f, 4.f), bOk);
		UMaterialInterface* Rib = Inst(Lit, TEXT("MI_Rib"), FLinearColor(0.10f, 0.10f, 0.11f), 0.35f, 0.9f, NoGlow, bOk);
		UMaterialInterface* Barrier = Inst(Lit, TEXT("MI_Barrier"), FLinearColor(0.55f, 0.42f, 0.08f), 0.6f, 0.1f, NoGlow, bOk);
		// M5b: textured surfaces (generated art swapped in by the session) and the other two arenas
		UMaterial* TexLit = TexturedMaterial(TEXT("M_ArenaTex"), false, bOk);
		UMaterial* TexSky = TexturedMaterial(TEXT("M_Backdrop"), true, bOk);
		RimMaterial(bOk);
		UMaterialInterface* FloorTex = TexInst(TexLit, TEXT("MI_FloorTex"), FLinearColor(0.85f, 0.85f, 0.85f), 0.45f, 0.4f, FLinearColor(4, 4, 0, 0), bOk);
		UMaterialInterface* WallTex = TexInst(TexLit, TEXT("MI_WallTex"), FLinearColor(0.8f, 0.8f, 0.8f), 0.5f, 0.5f, FLinearColor(1, 3, 0, 0), bOk);
		UMaterialInterface* SkyTex = TexInst(TexSky, TEXT("MI_BackdropTex"), FLinearColor(1.f, 1.f, 1.f), 1.f, 0.f, FLinearColor(6, 1, 0, 0), bOk);
		UMaterialInterface* Glass = Inst(Lit, TEXT("MI_Glass"), FLinearColor(0.35f, 0.45f, 0.55f), 0.08f, 0.9f, FLinearColor(0.02f, 0.04f, 0.06f), bOk);
		UMaterialInterface* Steel = Inst(Lit, TEXT("MI_Steel"), FLinearColor(0.25f, 0.26f, 0.28f), 0.3f, 1.f, NoGlow, bOk);
		UMaterialInterface* Warn = Inst(Lit, TEXT("MI_Warn"), FLinearColor(1.f, 0.2f, 0.1f), 0.4f, 0.f, FLinearColor(8.f, 1.2f, 0.4f), bOk);
		UMaterialInterface* Window = Inst(Lit, TEXT("MI_Window"), FLinearColor(0.05f, 0.05f, 0.08f), 0.3f, 0.5f, FLinearColor(1.6f, 1.0f, 2.6f), bOk);
		UMaterialInterface* Tower = Inst(Lit, TEXT("MI_Tower"), FLinearColor(0.04f, 0.04f, 0.06f), 0.4f, 0.6f, NoGlow, bOk);
		UMaterialInterface* Stone = Inst(Lit, TEXT("MI_Stone"), FLinearColor(0.22f, 0.24f, 0.2f), 0.85f, 0.f, NoGlow, bOk);
		UMaterialInterface* Root = Inst(Lit, TEXT("MI_Root"), FLinearColor(0.12f, 0.08f, 0.05f), 0.8f, 0.f, NoGlow, bOk);
		UMaterialInterface* Water = Inst(Lit, TEXT("MI_Water"), FLinearColor(0.01f, 0.03f, 0.04f), 0.04f, 0.2f, FLinearColor(0.f, 0.02f, 0.03f), bOk);
		UMaterialInterface* Moss = Inst(Lit, TEXT("MI_Moss"), FLinearColor(0.1f, 0.6f, 0.5f), 0.6f, 0.f, FLinearColor(0.2f, 3.2f, 2.4f), bOk);
		UMaterialInterface* Shroom = Inst(Lit, TEXT("MI_Shroom"), FLinearColor(0.2f, 0.4f, 1.f), 0.5f, 0.f, FLinearColor(0.6f, 1.4f, 6.f), bOk);
		UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		if (!bOk || !Cylinder || !Cube || !Sphere)
		{
			UE_LOG(LogBestiaLevels, Error, TEXT("BESTIA_LEVELS_FAILED materials or basic shapes"));
			return false;
		}
		GArenaTag = GPartTag = NAME_None;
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

		// ---------------------------------------------------------------------------------------------------- dome
		GArenaTag = TEXT("arena_dome");
		// floors
		GPartTag = TEXT("part_floor");
		Shape(World, Cylinder, FloorTex, FVector(0, 0, -5), FVector((EdgeR + 40.f) / 50.f, (EdgeR + 40.f) / 50.f, 0.1f));
		GPartTag = NAME_None;
		Shape(World, Cylinder, Outer, FVector(0, 0, -12), FVector(WallR / 50.f, WallR / 50.f, 0.1f));
		// M5b: no plain centre plate any more, the generated floor texture shows across the whole fight area
		Ring(EdgeR, 0.6f, 96, 8.f, 1.2f, 0.92f, Edge);     // the edge line
		Ring(R * 0.42f, 0.8f, 48, 3.f, 0.8f, 0.6f, Cyan);  // decor ring around the centre
		Shape(World, Cylinder, Edge, FVector(0, 0, 0.2f), FVector(0.25f, 0.25f, 0.01f)); // centre mark
		// barrier ring with gaps, the wall of panels, light strips
		// the barrier stands right behind the edge line: the edge of the fight reads as a wall, not as open floor (b002-04)
		Ring(EdgeR + 45.f, 14.f, 32, 20.f, 28.f, 0.86f, Barrier); // low: no fighter's legs hidden behind it (b003-06)
		for (int32 K = 0; K < 36; ++K)
		{
			const float A = 2.f * PI * K / 36, A2 = 2.f * PI * (K + 0.5f) / 36;
			const float W = 2.f * PI * WallR / 36;
			GPartTag = TEXT("part_wall");
			Shape(World, Cube, WallTex, FVector(FMath::Cos(A2) * WallR, FMath::Sin(A2) * WallR, WallH * 0.5f), FVector(0.3f, W * 0.97f / 100.f, WallH / 100.f),
				FRotator(0, FMath::RadiansToDegrees(A2), 0));
			GPartTag = NAME_None;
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
		GPartTag = TEXT("part_backdrop");
		Shape(World, Cylinder, SkyTex, FVector(0, 0, Apex + 400.f), FVector(TopR * 1.2f / 50.f, TopR * 1.2f / 50.f, 0.02f)); // sky through the dome's eye
		GPartTag = NAME_None;

		// ---------------------------------------------------------------------------------------------------- roof
		// A rooftop landing pad at dusk: the pad, a steel lip, glass railings with warning lights right behind the edge
		// line, the city as a backdrop cylinder far below and around, a few dark towers with lit windows in between.
		GArenaTag = TEXT("arena_roof");
		{
		// the roof is smaller and walled (Data/arenas/roof.json): the railing is the wall the core splats against
		const float RoofEdge = LevelArenaRadiusCm(TEXT("roof"), 450.f) + 70.f;
		GPartTag = TEXT("part_floor");
		Shape(World, Cylinder, FloorTex, FVector(0, 0, -5), FVector((RoofEdge + 60.f) / 50.f, (RoofEdge + 60.f) / 50.f, 0.1f));
		GPartTag = NAME_None;
		Shape(World, Cylinder, Steel, FVector(0, 0, -60), FVector((RoofEdge + 140.f) / 50.f, (RoofEdge + 140.f) / 50.f, 1.1f));
		Ring(RoofEdge, 0.6f, 96, 8.f, 1.2f, 0.92f, Warn);
		GPartTag = TEXT("part_wall");
		Ring(RoofEdge + 10.f, 35.f, 40, 6.f, 70.f, 0.9f, WallTex); // b003-06: lower railing
		GPartTag = NAME_None;
		Ring(RoofEdge + 10.f, 72.f, 40, 12.f, 6.f, 1.f, Steel);
		for (int32 K = 0; K < 8; ++K)
		{
			const float A = 2.f * PI * (K + 0.5f) / 8;
			Shape(World, Sphere, Warn, FVector(FMath::Cos(A) * (RoofEdge + 10.f), FMath::Sin(A) * (RoofEdge + 10.f), 82.f), FVector(0.12f));
		}
		for (int32 K = 0; K < 18; ++K)
		{
			const float A = 2.f * PI * K / 18 + 0.17f;
			const float Dist = 3200.f + 900.f * FMath::Fmod(K * 0.618f, 1.f);
			const float H = 1400.f + 1600.f * FMath::Fmod(K * 0.371f, 1.f);
			const float Wd = 500.f + 300.f * FMath::Fmod(K * 0.29f, 1.f);
			const FVector At(FMath::Cos(A) * Dist, FMath::Sin(A) * Dist, -2400.f + H * 0.5f);
			Shape(World, Cube, Tower, At, FVector(Wd / 100.f, Wd / 100.f, H / 100.f), FRotator(0, FMath::RadiansToDegrees(A), 0));
			Shape(World, Cube, Window, At + FVector(0, 0, H * 0.1f), FVector(Wd * 1.01f / 100.f, Wd * 0.2f / 100.f, H * 0.7f / 100.f), FRotator(0, FMath::RadiansToDegrees(A), 0));
		}
		GPartTag = TEXT("part_backdrop");
		Shape(World, Cylinder, SkyTex, FVector(0, 0, -600.f), FVector(6000.f / 50.f, 6000.f / 50.f, 3400.f / 100.f));
		GPartTag = NAME_None;
		}

		// --------------------------------------------------------------------------------------------------- grove
		// A flooded stone court of an invented jungle temple at night: flagstones, a stone kerb as the edge, still dark
		// water around, broken pillars and roots, glowing moss and mushrooms, the jungle as a backdrop cylinder.
		GArenaTag = TEXT("arena_grove");
		{
		const float GroveEdge = LevelArenaRadiusCm(TEXT("grove"), 650.f) + 70.f;
		GPartTag = TEXT("part_floor");
		Shape(World, Cylinder, FloorTex, FVector(0, 0, -5), FVector((GroveEdge + 40.f) / 50.f, (GroveEdge + 40.f) / 50.f, 0.1f));
		GPartTag = NAME_None;
		Shape(World, Cylinder, Water, FVector(0, 0, -25), FVector(3200.f / 50.f, 3200.f / 50.f, 0.1f));
		Ring(GroveEdge, 0.6f, 96, 8.f, 1.2f, 0.92f, Moss);
		GPartTag = TEXT("part_wall");
		Ring(GroveEdge + 45.f, 12.f, 28, 40.f, 26.f, 0.8f, WallTex);
		GPartTag = NAME_None;
		for (int32 K = 0; K < 10; ++K)
		{
			const float A = 2.f * PI * K / 10 + 0.3f;
			const float Dist = 1500.f + 350.f * FMath::Fmod(K * 0.618f, 1.f);
			const float H = 300.f + 600.f * FMath::Fmod(K * 0.43f, 1.f);
			const FVector At(FMath::Cos(A) * Dist, FMath::Sin(A) * Dist, H * 0.5f - 20.f);
			GPartTag = TEXT("part_wall");
			Shape(World, Cylinder, WallTex, At, FVector(1.6f, 1.6f, H / 100.f), FRotator(FMath::Fmod(K * 7.f, 9.f) - 4.f, 0, 0));
			GPartTag = NAME_None;
			Shape(World, Sphere, Moss, At + FVector(0, 0, H * 0.5f), FVector(0.9f, 0.9f, 0.25f));
			Beam(At + FVector(0, 0, H * 0.4f), FVector(FMath::Cos(A) * (Dist - 500.f), FMath::Sin(A) * (Dist - 500.f), -20.f), 40.f, Root);
		}
		for (int32 K = 0; K < 26; ++K)
		{
			const float A = 2.f * PI * K / 26 + 0.11f;
			const float Dist = EdgeR + 180.f + 900.f * FMath::Fmod(K * 0.618f, 1.f);
			const float Sz = 0.25f + 0.35f * FMath::Fmod(K * 0.37f, 1.f);
			Shape(World, Cylinder, Root, FVector(FMath::Cos(A) * Dist, FMath::Sin(A) * Dist, Sz * 40.f - 20.f), FVector(0.12f, 0.12f, Sz * 0.8f));
			Shape(World, Sphere, Shroom, FVector(FMath::Cos(A) * Dist, FMath::Sin(A) * Dist, Sz * 80.f - 15.f), FVector(Sz, Sz, Sz * 0.45f));
		}
		GPartTag = TEXT("part_backdrop");
		Shape(World, Cylinder, SkyTex, FVector(0, 0, 900.f), FVector(4500.f / 50.f, 4500.f / 50.f, 2600.f / 100.f));
		GPartTag = NAME_None;
		}
		GArenaTag = NAME_None;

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

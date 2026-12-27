#include "Assets/BestiaAssetsCommandlet.h"

#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "Engine/SkeletalMesh.h"
#include "Factories/FbxAnimSequenceImportData.h"
#include "Factories/FbxFactory.h"
#include "Factories/FbxImportUI.h"
#include "Factories/FbxSkeletalMeshImportData.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/RunResult.h"
#include "Sound/SoundWave.h"
#include "Engine/Texture2D.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogBestiaAssets, Log, All);

namespace
{
	UAssetImportTask* NewTask(const FString& File, const FString& Path, const FString& Name, UFactory* Factory, UObject* Options)
	{
		UAssetImportTask* Task = NewObject<UAssetImportTask>();
		Task->Filename = File;
		Task->DestinationPath = Path;
		Task->DestinationName = Name;
		Task->bReplaceExisting = true;
		Task->bReplaceExistingSettings = true;
		Task->bAutomated = true;
		Task->bSave = true;
		Task->Factory = Factory;
		Task->Options = Options;
		return Task;
	}

	/**
	 * The import task saves only the asset it names; the skeleton, physics asset, materials and textures it made on
	 * the way stay dirty in memory (the game then finds a mesh without a skeleton). Saves every dirty package under Dir.
	 */
	int32 SaveDirty(const FString& Dir, int32& Errors)
	{
		int32 Saved = 0;
		for (TObjectIterator<UPackage> It; It; ++It)
		{
			UPackage* Package = *It;
			if (!Package->IsDirty() || !Package->GetName().StartsWith(Dir))
			{
				continue;
			}
			UObject* Asset = Package->FindAssetInPackage();
			const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
			FSavePackageArgs Args;
			Args.TopLevelFlags = RF_Public | RF_Standalone;
			if (Asset && UPackage::SavePackage(Package, Asset, *File, Args))
			{
				++Saved;
			}
			else
			{
				UE_LOG(LogBestiaAssets, Error, TEXT("BESTIA_ASSETS_FAILED save %s"), *Package->GetName());
				++Errors;
			}
		}
		return Saved;
	}

	template <typename T>
	T* FirstOf(const UAssetImportTask* Task)
	{
		for (UObject* O : Task->GetObjects())
		{
			if (T* X = Cast<T>(O))
			{
				return X;
			}
		}
		for (const FString& P : Task->ImportedObjectPaths)
		{
			if (T* X = LoadObject<T>(nullptr, *P))
			{
				return X;
			}
		}
		return nullptr;
	}

	UFbxFactory* FbxFactory(bool bMesh, USkeleton* Skeleton)
	{
		UFbxFactory* F = NewObject<UFbxFactory>();
		F->AddToRoot();
		UFbxImportUI* Ui = NewObject<UFbxImportUI>(F);
		Ui->bAutomatedImportShouldDetectType = false;
		Ui->bIsObjImport = false;
		Ui->bImportAsSkeletal = true;
		Ui->bImportMesh = bMesh;
		Ui->bImportAnimations = !bMesh;
		Ui->bCreatePhysicsAsset = false;
		Ui->bImportMaterials = bMesh;
		Ui->bImportTextures = bMesh;
		Ui->Skeleton = Skeleton;
		Ui->MeshTypeToImport = bMesh ? FBXIT_SkeletalMesh : FBXIT_Animation;
		Ui->SkeletalMeshImportData->bImportMorphTargets = false;
		Ui->SkeletalMeshImportData->bUseT0AsRefPose = false;
		Ui->AnimSequenceImportData->bImportBoneTracks = true;
		Ui->AnimSequenceImportData->AnimationLength = FBXALIT_ExportedTime;
		Ui->AnimSequenceImportData->bRemoveRedundantKeys = false;
		F->ImportUI = Ui;
		F->SetDetectImportTypeOnImport(false);
		return F;
	}
}

int32 UBestiaAssetsCommandlet::Main(const FString& Params)
{
	FString Root = FPaths::ProjectDir() / TEXT("run/assets");
	FParse::Value(*Params, TEXT("AssetsDir="), Root);
	Root = FPaths::ConvertRelativePathToFull(Root);
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
	TArray<FString> Report;
	int32 Errors = 0;

	TArray<FString> Fighters;
	IFileManager::Get().FindFiles(Fighters, *(FPaths::ProjectDir() / TEXT("Data/fighters/*.json")), true, false);
	for (const FString& FighterFile : Fighters)
	{
		const FString Code = FPaths::GetBaseFilename(FighterFile);
		const FString MeshFile = Root / TEXT("mesh") / Code / Code + TEXT("_mesh.fbx");
		const FString Dir = TEXT("/Game/Fighters/") + Code;
		if (!FPaths::FileExists(MeshFile))
		{
			UE_LOG(LogBestiaAssets, Warning, TEXT("BESTIA_ASSETS no mesh for %s (%s): the game keeps the capsule puppet"), *Code, *MeshFile);
			Report.Add(FString::Printf(TEXT("{\"fighter\":\"%s\",\"mesh\":false}"), *Code));
			continue;
		}
		UAssetImportTask* MeshTask = NewTask(MeshFile, Dir, TEXT("SK_") + Code, FbxFactory(true, nullptr), nullptr);
		Tools.ImportAssetTasks({MeshTask});
		USkeletalMesh* Mesh = FirstOf<USkeletalMesh>(MeshTask);
		USkeleton* Skeleton = Mesh ? Mesh->GetSkeleton() : nullptr;
		if (!Skeleton)
		{
			UE_LOG(LogBestiaAssets, Error, TEXT("BESTIA_ASSETS_FAILED mesh %s"), *MeshFile);
			++Errors;
			continue;
		}
		UE_LOG(LogBestiaAssets, Display, TEXT("BESTIA_ASSETS mesh %s bones=%d"), *Mesh->GetPathName(), Skeleton->GetReferenceSkeleton().GetNum());

		TArray<FString> Clips;
		IFileManager::Get().FindFiles(Clips, *(Root / TEXT("clips") / Code / Code + TEXT("_*.fbx")), true, false);
		// M5a writes target silhouettes beside the clips (<clip>.target.fbx, a static pose for the judges): not clips
		Clips.RemoveAll([](const FString& F) { return F.EndsWith(TEXT(".target.fbx")); });
		Clips.Sort();
		TArray<FString> Imported;
		for (const FString& ClipFile : Clips)
		{
			const FString Name = FPaths::GetBaseFilename(ClipFile);
			UAssetImportTask* Task = NewTask(Root / TEXT("clips") / Code / ClipFile, Dir / TEXT("Anims"), Name, FbxFactory(false, Skeleton), nullptr);
			Tools.ImportAssetTasks({Task});
			UAnimSequence* Seq = FirstOf<UAnimSequence>(Task);
			if (!Seq)
			{
				UE_LOG(LogBestiaAssets, Error, TEXT("BESTIA_ASSETS_FAILED clip %s"), *ClipFile);
				++Errors;
				continue;
			}
			UE_LOG(LogBestiaAssets, Display, TEXT("BESTIA_ASSETS clip %s frames=%d"), *Seq->GetPathName(), Seq->GetNumberOfSampledKeys());
			Imported.Add(FString::Printf(TEXT("\"%s\""), *Seq->GetPathName()));
		}
		const int32 Extra = SaveDirty(Dir, Errors);
		UE_LOG(LogBestiaAssets, Display, TEXT("BESTIA_ASSETS %s saved %d more packages (skeleton %s)"), *Code, Extra, *Skeleton->GetPathName());
		Report.Add(FString::Printf(TEXT("{\"fighter\":\"%s\",\"mesh\":\"%s\",\"bones\":%d,\"clips\":[%s]}"), *Code, *Mesh->GetPathName(),
			Skeleton->GetReferenceSkeleton().GetNum(), *FString::Join(Imported, TEXT(","))));
	}

	TArray<FString> Sounds;
	IFileManager::Get().FindFiles(Sounds, *(Root / TEXT("sfx/*.wav")), true, false);
	Sounds.Sort();
	TArray<FString> SoundPaths;
	for (const FString& File : Sounds)
	{
		UAssetImportTask* Task = NewTask(Root / TEXT("sfx") / File, TEXT("/Game/Audio"), FPaths::GetBaseFilename(File), nullptr, nullptr);
		Tools.ImportAssetTasks({Task});
		if (USoundWave* Wave = FirstOf<USoundWave>(Task))
		{
			SoundPaths.Add(FString::Printf(TEXT("\"%s\""), *Wave->GetPathName()));
		}
		else
		{
			UE_LOG(LogBestiaAssets, Error, TEXT("BESTIA_ASSETS_FAILED sound %s"), *File);
			++Errors;
		}
	}

	// M5b: music, announcer and ui sounds by group (run/assets/audio/<group>/<name>.wav -> /Game/Audio/<group>/<name>)
	TArray<FString> Groups;
	IFileManager::Get().FindFiles(Groups, *(Root / TEXT("audio/*")), false, true);
	for (const FString& Group : Groups)
	{
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(Root / TEXT("audio") / Group / TEXT("*.wav")), true, false);
		Files.Sort();
		for (const FString& File : Files)
		{
			UAssetImportTask* Task = NewTask(Root / TEXT("audio") / Group / File, TEXT("/Game/Audio/") + Group, FPaths::GetBaseFilename(File), nullptr, nullptr);
			Tools.ImportAssetTasks({Task});
			if (USoundWave* Wave = FirstOf<USoundWave>(Task))
			{
				SoundPaths.Add(FString::Printf(TEXT("\"%s\""), *Wave->GetPathName()));
			}
			else
			{
				UE_LOG(LogBestiaAssets, Error, TEXT("BESTIA_ASSETS_FAILED sound %s/%s"), *Group, *File);
				++Errors;
			}
		}
	}

	// M5b: arena art (run/assets/arenas/<arena>/<style>/<part>.png -> /Game/Arenas/<arena>/T_<arena>_<style>_<part>)
	TArray<FString> TexturePaths;
	TArray<FString> Arenas;
	IFileManager::Get().FindFiles(Arenas, *(Root / TEXT("arenas/*")), false, true);
	for (const FString& Arena : Arenas)
	{
		TArray<FString> Styles;
		IFileManager::Get().FindFiles(Styles, *(Root / TEXT("arenas") / Arena / TEXT("*")), false, true);
		for (const FString& Style : Styles)
		{
			TArray<FString> Parts;
			IFileManager::Get().FindFiles(Parts, *(Root / TEXT("arenas") / Arena / Style / TEXT("*.png")), true, false);
			for (const FString& Part : Parts)
			{
				const FString Name = FString::Printf(TEXT("T_%s_%s_%s"), *Arena, *Style, *FPaths::GetBaseFilename(Part));
				UAssetImportTask* Task = NewTask(Root / TEXT("arenas") / Arena / Style / Part, TEXT("/Game/Arenas/") + Arena, Name, nullptr, nullptr);
				Tools.ImportAssetTasks({Task});
				if (UTexture2D* Tex = FirstOf<UTexture2D>(Task))
				{
					TexturePaths.Add(FString::Printf(TEXT("\"%s\""), *Tex->GetPathName()));
				}
				else
				{
					UE_LOG(LogBestiaAssets, Error, TEXT("BESTIA_ASSETS_FAILED texture %s/%s/%s"), *Arena, *Style, *Part);
					++Errors;
				}
			}
		}
	}
	SaveDirty(TEXT("/Game/Arenas"), Errors);
	SaveDirty(TEXT("/Game/Audio"), Errors);

	const FString Json = FString::Printf(TEXT("{\"root\":\"run/assets\",\"errors\":%d,\"fighters\":[%s],\"sounds\":[%s],\"textures\":[%s]}\n"), Errors,
		*FString::Join(Report, TEXT(",")), *FString::Join(SoundPaths, TEXT(",")), *FString::Join(TexturePaths, TEXT(",")));
	FFileHelper::SaveStringToFile(Json, *(FPaths::ProjectSavedDir() / TEXT("BestiaAssets.json")));
	if (Errors == 0)
	{
		UE_LOG(LogBestiaAssets, Display, TEXT("BESTIA_ASSETS_OK fighters=%d sounds=%d"), Report.Num(), SoundPaths.Num());
		UE::RunResult::Marker(TEXT("BESTIA_ASSETS"), TEXT("ok"));
	}
	else
	{
		UE_LOG(LogBestiaAssets, Error, TEXT("BESTIA_ASSETS_FAILED errors=%d"), Errors);
	}
	return Errors == 0 ? 0 : 1;
}

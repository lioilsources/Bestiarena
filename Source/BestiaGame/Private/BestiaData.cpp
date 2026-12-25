#include "BestiaData.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

bool BestiaLoadData(bestia::GameData& Out, FString& Error)
{
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data"));
	TArray<FString> Found;
	IFileManager::Get().FindFilesRecursive(Found, *Root, TEXT("*.json"), true, false);
	std::vector<bestia::DataFile> Files;
	for (const FString& Path : Found)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path))
		{
			Error = TEXT("cannot read ") + Path;
			return false;
		}
		FString Rel = Path;
		FPaths::MakePathRelativeTo(Rel, *(Root + TEXT("/")));
		bestia::DataFile File;
		File.path = TCHAR_TO_UTF8(*Rel);
		File.text.assign(reinterpret_cast<const char*>(Bytes.GetData()), static_cast<size_t>(Bytes.Num()));
		Files.push_back(MoveTemp(File));
	}
	std::string Err;
	if (!bestia::load_data(Out, MoveTemp(Files), Err))
	{
		Error = UTF8_TO_TCHAR(Err.c_str());
		return false;
	}
	return true;
}

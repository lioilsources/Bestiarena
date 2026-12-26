#include "Mcp/BestiaToolset.h"

#include "Editor.h"
#include "Misc/DateTime.h"
#include "Misc/Paths.h"
#include "Templates/UniquePtr.h"

#include "BestiaData.h"
#include "BestiaSession.h"
#include "BestiaSim/Tourney.h"

namespace
{
	FString Err(const FString& Message)
	{
		return FString::Printf(TEXT("{\"error\":\"%s\"}"), *Message.ReplaceCharWithEscapedChar());
	}

	ABestiaSession* Session()
	{
		UWorld* World = GEditor ? GEditor->PlayWorld.Get() : nullptr;
		return ABestiaSession::Find(World);
	}

	FString Abs(const FString& Path)
	{
		return FPaths::IsRelative(Path) ? FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / Path) : Path;
	}

	const TCHAR* NoGame = TEXT("no running game: call StartPIE on the arena map first");
}

FString UBestiaToolset::GetCoreHashes()
{
	TUniquePtr<bestia::GameData> Data = MakeUnique<bestia::GameData>();
	FString Error;
	if (!BestiaLoadData(*Data, Error))
	{
		return Err(Error);
	}
	FString Out = TEXT("{");
	bool First = true;
	for (const bestia::GoldenEntry& Entry : bestia::golden_hashes(*Data))
	{
		Out += FString::Printf(TEXT("%s\"%s\":\"%016llx\""), First ? TEXT("") : TEXT(","), UTF8_TO_TCHAR(Entry.name.c_str()),
			static_cast<unsigned long long>(Entry.hash));
		First = false;
	}
	return Out + TEXT("}");
}

FString UBestiaToolset::GetMatchState()
{
	ABestiaSession* S = Session();
	return S ? S->StateJson() : Err(NoGame);
}

FString UBestiaToolset::LoadReplay(const FString& Path)
{
	ABestiaSession* S = Session();
	if (!S)
	{
		return Err(NoGame);
	}
	FString Error;
	if (!S->LoadReplayFile(Abs(Path), Error))
	{
		return Err(Error);
	}
	return FString::Printf(TEXT("{\"ok\":true,\"frames\":%d,\"expected_hash\":\"%016llx\"}"), S->Match.ReplayFrames(),
		static_cast<unsigned long long>(S->Match.ExpectedHash()));
}

FString UBestiaToolset::StepFrames(int32 Frames)
{
	ABestiaSession* S = Session();
	if (!S)
	{
		return Err(NoGame);
	}
	S->StepFrames(Frames);
	return S->StateJson();
}

FString UBestiaToolset::Resume()
{
	ABestiaSession* S = Session();
	if (!S)
	{
		return Err(NoGame);
	}
	S->Resume();
	return TEXT("{\"ok\":true}");
}

FString UBestiaToolset::StartMode(const FString& Mode)
{
	ABestiaSession* S = Session();
	if (!S)
	{
		return Err(NoGame);
	}
	const FString M = Mode.ToLower();
	S->StartFight(M == TEXT("versus") ? EBestiaMode::Versus : M == TEXT("training") ? EBestiaMode::Training : M == TEXT("demo") ? EBestiaMode::Demo : EBestiaMode::VsCpu);
	return S->StateJson();
}

FString UBestiaToolset::CaptureShot(const FString& Path)
{
	ABestiaSession* S = Session();
	if (!S)
	{
		return Err(NoGame);
	}
	const FString Target = Path.IsEmpty() ? FPaths::ProjectSavedDir() / TEXT("Shots") / (FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")) + TEXT(".png")) : Abs(Path);
	return FString::Printf(TEXT("{\"path\":\"%s\",\"note\":\"written after the next rendered frame\"}"), *S->CaptureShot(Target).ReplaceCharWithEscapedChar());
}

FString UBestiaToolset::FrameStats()
{
	ABestiaSession* S = Session();
	return S ? S->FrameStatsJson() : Err(NoGame);
}

FString UBestiaToolset::ReloadData()
{
	ABestiaSession* S = Session();
	if (!S)
	{
		return Err(NoGame);
	}
	FString Error;
	return S->ReloadData(Error) ? S->StateJson() : Err(Error);
}

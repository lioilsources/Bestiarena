#include "Mcp/BestiaToolset.h"

#include "BestiaData.h"
#include "BestiaSim/Tourney.h"
#include "Templates/UniquePtr.h"

FString UBestiaToolset::GetCoreHashes()
{
	TUniquePtr<bestia::GameData> Data = MakeUnique<bestia::GameData>();
	FString Error;
	if (!BestiaLoadData(*Data, Error))
	{
		return FString::Printf(TEXT("{\"error\":\"%s\"}"), *Error.ReplaceCharWithEscapedChar());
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

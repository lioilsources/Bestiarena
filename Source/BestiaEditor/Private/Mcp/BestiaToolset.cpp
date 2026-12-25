#include "Mcp/BestiaToolset.h"

#include "BestiaSim/Match.h"

FString UBestiaToolset::GetCoreHashes()
{
	FString Out = TEXT("{");
	for (int32 I = 0; I < bestia::SCENARIO_COUNT; ++I)
	{
		const bestia::Scenario& Sc = bestia::SCENARIOS[I];
		Out += FString::Printf(TEXT("%s\"%s\":\"%016llx\""), I ? TEXT(",") : TEXT(""), ANSI_TO_TCHAR(Sc.name),
			static_cast<unsigned long long>(bestia::state_hash(bestia::run_scenario(Sc))));
	}
	return Out + TEXT("}");
}

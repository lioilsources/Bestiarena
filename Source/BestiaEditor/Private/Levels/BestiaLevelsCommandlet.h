#pragma once

#include "Commandlets/Commandlet.h"

#include "BestiaLevelsCommandlet.generated.h"

/** Builds every map from nothing (plan B5): bestia ue levels. M0: one empty map. */
UCLASS()
class UBestiaLevelsCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	virtual int32 Main(const FString& Params) override;
};

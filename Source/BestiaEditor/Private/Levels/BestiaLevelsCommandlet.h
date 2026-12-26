#pragma once

#include "Commandlets/Commandlet.h"

#include "BestiaLevelsCommandlet.generated.h"

/** Builds every map from nothing (plan B5): bestia ue levels. The empty map (smoke) and the grey arena (M2). */
UCLASS()
class UBestiaLevelsCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	virtual int32 Main(const FString& Params) override;
};

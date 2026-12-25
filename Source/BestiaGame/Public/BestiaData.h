// Loads Data/**/*.json into the fight core the way simcli does: the raw bytes, paths relative to Data/ with forward
// slashes, so the data hash (part of every replay) is the same in the engine and in simcli.
#pragma once

#include "CoreMinimal.h"

#include "BestiaSim/Data.h"

/** Fills Out from <project>/Data; false with a message in Error. */
BESTIAGAME_API bool BestiaLoadData(bestia::GameData& Out, FString& Error);

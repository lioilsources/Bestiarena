#pragma once

#include "Commandlets/Commandlet.h"

#include "BestiaAssetsCommandlet.generated.h"

/**
 * Imports the generated assets (M4): bestia ue assets. Everything comes from run/assets (or -AssetsDir=), nothing by hand:
 *   mesh/<code>/<code>_mesh.fbx  -> /Game/Fighters/<code>/SK_<code> (+ its skeleton and materials)
 *   clips/<code>/<code>_*.fbx    -> /Game/Fighters/<code>/Anims/<code>_* on that skeleton (every clip, picked up by name)
 *   sfx/<name>.wav               -> /Game/Audio/<name>
 * The game finds clips and sounds by name (Data/anim/clips.json), so a new clip needs no code. Success is the marker
 * BESTIA_ASSETS_OK and Saved/BestiaAssets.json, not the exit code.
 */
UCLASS()
class UBestiaAssetsCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	virtual int32 Main(const FString& Params) override;
};

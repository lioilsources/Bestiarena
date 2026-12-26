// Fighters with meshes (M4): Data/anim/clips.json parses, and once `bestia ue assets` has imported the meshes every
// fighter has its mesh, a clip for each of its moves and for each state key, and every frame of a match picks a clip
// with a frame inside it. Without imported assets the test says so and checks only the config.
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"

#include "BestiaAnim.h"
#include "BestiaMatch.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBestiaAnimTest, "Bestia.Game.Anim",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FBestiaAnimTest::RunTest(const FString&)
{
	FBestiaMatch Match;
	FString Error, Text;
	if (!TestTrue(TEXT("data loads: ") + Error, Match.LoadData(Error)))
	{
		return false;
	}
	FBestiaAnimConfig Config;
	TestTrue(TEXT("clips.json reads"), FFileHelper::LoadFileToString(Text, *(FPaths::ProjectDir() / TEXT("Data/anim/clips.json"))));
	if (!TestTrue(TEXT("clips.json parses: ") + Error, Config.Parse(Text, Error)))
	{
		return false;
	}
	TestTrue(TEXT("clips.json names the idle state"), Config.States.Contains(TEXT("idle")));
	const bestia::GameData& D = Match.Data();
	TArray<FBestiaClipSet> Sets;
	Sets.SetNum(D.nfighters);
	int32 WithMesh = 0;
	for (int32 F = 0; F < D.nfighters; ++F)
	{
		if (Sets[F].Load(D.fighters[F], Config))
		{
			++WithMesh;
			TestNotNull(FString(UTF8_TO_TCHAR(D.fighters[F].code)) + TEXT(" mesh has its skeleton"), Sets[F].Mesh()->GetSkeleton());
			TestEqual(FString(UTF8_TO_TCHAR(D.fighters[F].code)) + TEXT(" clips missing: ") + FString::Join(Sets[F].Missing(), TEXT(", ")), Sets[F].Missing().Num(), 0);
		}
	}
	if (WithMesh == 0)
	{
		AddInfo(TEXT("no imported fighter meshes (run bestia ue assets): only the config is checked"));
		return true;
	}
	Match.Start(0, D.nfighters > 1 ? 1 : 0, 11);
	Match.SetSide(0, EBestiaSide::Ai, bestia::CK_MASHER);
	Match.SetSide(1, EBestiaSide::Ai, bestia::CK_AI, D.ai_level("hard"));
	int32 Frames = 0, Bad = 0;
	TSet<FName> Keys;
	while (Match.Step(0, 0) && Frames < 4000)
	{
		++Frames;
		for (int32 I = 0; I < 2; ++I)
		{
			const FBestiaClipSet& Set = Sets[Match.State.f[I].def];
			if (!Set.Mesh())
			{
				continue;
			}
			FBestiaAnimContext Ctx;
			Ctx.GameFrame = Frames;
			const FBestiaClipPick P = Set.Pick(Match.State, D, I, Ctx);
			Keys.Add(P.Key);
			if (!P.Clip || P.Frame < 0.f || P.Frame > P.Clip->GetNumberOfSampledKeys())
			{
				++Bad;
			}
		}
	}
	TestEqual(TEXT("frames without a clip or outside it"), Bad, 0);
	AddInfo(FString::Printf(TEXT("%d fighters with a mesh, %d frames, %d clip keys shown"), WithMesh, Frames, Keys.Num()));
	return true;
}

#endif

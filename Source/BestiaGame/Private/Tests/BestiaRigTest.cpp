// The grey puppets: both skeletons load, every state of a random match poses without NaN, and the feet of a standing
// fighter stay on the floor.
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include "BestiaMatch.h"
#include "BestiaRig.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBestiaRigTest, "Bestia.Game.Rig",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FBestiaRigTest::RunTest(const FString&)
{
	FBestiaMatch Match;
	FString Error;
	if (!TestTrue(TEXT("data loads: ") + Error, Match.LoadData(Error)))
	{
		return false;
	}
	const bestia::GameData& D = Match.Data();
	TArray<FBestiaRig> Rigs;
	Rigs.SetNum(D.nfighters);
	for (int32 F = 0; F < D.nfighters; ++F)
	{
		FString Text;
		const FString Path = FPaths::ProjectDir() / TEXT("Data/skeleton") / FString(UTF8_TO_TCHAR(D.fighters[F].code)) + TEXT(".json");
		TestTrue(Path + TEXT(" reads"), FFileHelper::LoadFileToString(Text, *Path));
		TestTrue(Path + TEXT(" parses: ") + Error, Rigs[F].Load(Text, Error, &D.fighters[F]));
		TestTrue(Path + TEXT(" has capsules"), Rigs[F].NumSegments() > 10);
	}
	Match.Who[0] = Match.Who[1] = EBestiaSide::Ai;
	Match.Start(0, D.nfighters > 1 ? 1 : 0, 7);
	Match.SetSide(0, EBestiaSide::Ai, bestia::CK_MASHER);
	Match.SetSide(1, EBestiaSide::Ai, bestia::CK_AI, D.ai_level("hard"));
	FBestiaRigMemory Mem[2];
	int32 Bad = 0, Frames = 0;
	while (Match.Step(0, 0) && Frames < 3000)
	{
		++Frames;
		for (int32 I = 0; I < 2; ++I)
		{
			TArray<FBestiaSeg> Segs;
			Rigs[Match.State.f[I].def].Pose(Match.State, D, I, Mem[I], Segs);
			for (int32 K = 0; K < Segs.Num(); ++K)
			{
				const FBestiaSeg& S = Segs[K];
				if (S.A.ContainsNaN() || S.B.ContainsNaN() || S.A.Z < -20.f || S.B.Z < -20.f)
				{
					if (Bad++ < 8)
					{
						AddInfo(FString::Printf(TEXT("frame %d fighter %d state %s seg %d A %s B %s"), Frames, I,
							UTF8_TO_TCHAR(bestia::state_name(Match.State.f[I].state)), K, *S.A.ToString(), *S.B.ToString()));
						UE_LOG(LogTemp, Display, TEXT("BestiaRigBad frame %d fighter %d state %s seg %d A %s B %s"), Frames, I,
							UTF8_TO_TCHAR(bestia::state_name(Match.State.f[I].state)), K, *S.A.ToString(), *S.B.ToString());
					}
				}
			}
		}
	}
	TestEqual(TEXT("capsules with NaN or deep below the floor"), Bad, 0);
	TestTrue(TEXT("frames posed"), Frames > 600);
	return true;
}

#endif

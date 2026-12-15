// Copyright Ashen Spire. All Rights Reserved.
//
// Goblin turn in place: which root-motion turn clip a target offset selects (data from Config/Animation/
// Goblin_Locomotion.json turn_in_place, built into the goblin archetypes), and that each bound montage really turns
// the way its name says (root-motion yaw sign and size).

#include "CoreMinimal.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "AshenEnemyArchetype.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshenGoblinTurnInPlaceSelectionTest, "AshenCombat.AI.GoblinTurnInPlaceSelection",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FAshenGoblinTurnInPlaceSelectionTest::RunTest(const FString& Parameters)
{
	const TCHAR* Names[] = { TEXT("None"), TEXT("Left90"), TEXT("Right90"), TEXT("Left180"), TEXT("Right180") };
	auto Name = [&](EAshenTurnInPlaceChoice C) { return Names[FMath::Clamp(static_cast<int32>(C), 0, 4)]; };

	// 1. Off by default: no turn whatever the offset.
	const FAshenTurnInPlaceTuning Off;
	TestEqual(TEXT("default (disabled) tuning selects None at 170 deg"), Name(Off.Select(170.f)), Name(EAshenTurnInPlaceChoice::None));

	// 2. The built goblin archetypes carry the JSON data; 120 deg -> 90 clip, 170 deg -> 180 clip, by side.
	const TCHAR* ArchPaths[] = { UAshenEnemyArchetype::GoblinSwarmerPath, UAshenEnemyArchetype::GoblinShamanPath };
	for (const TCHAR* Path : ArchPaths)
	{
		const UAshenEnemyArchetype* A = LoadObject<UAshenEnemyArchetype>(nullptr, Path);
		TestNotNull(FString::Printf(TEXT("%s loads"), Path), A);
		if (!A)
		{
			continue;
		}
		const FAshenTurnInPlaceTuning& T = A->TurnInPlace;
		const FString Id = A->GetName();
		TestTrue(FString::Printf(TEXT("%s: TurnInPlace enabled from Goblin_Locomotion.json"), *Id), T.bEnabled);
		TestTrue(FString::Printf(TEXT("%s: threshold %.0f in (45, 90), 180 cut-over %.0f in (120, 170)"), *Id, T.ThresholdDeg, T.Use180AboveDeg),
			T.ThresholdDeg > 45.f && T.ThresholdDeg < 90.f && T.Use180AboveDeg > 120.f && T.Use180AboveDeg < 170.f);
		TestTrue(FString::Printf(TEXT("%s: turns only at idle/prowl (MaxSpeedCmS %.0f <= WalkSpeed %.0f x 1.25, < ChaseSpeed %.0f)"), *Id,
			T.MaxSpeedCmS, A->WalkSpeed, A->ChaseSpeed), T.MaxSpeedCmS > 0.f && T.MaxSpeedCmS <= A->WalkSpeed * 1.25f && T.MaxSpeedCmS < A->ChaseSpeed);

		TestEqual(FString::Printf(TEXT("%s: +120 deg -> Right90"), *Id), Name(T.Select(120.f)), Name(EAshenTurnInPlaceChoice::Right90));
		TestEqual(FString::Printf(TEXT("%s: -120 deg -> Left90"), *Id), Name(T.Select(-120.f)), Name(EAshenTurnInPlaceChoice::Left90));
		TestEqual(FString::Printf(TEXT("%s: +170 deg -> Right180"), *Id), Name(T.Select(170.f)), Name(EAshenTurnInPlaceChoice::Right180));
		TestEqual(FString::Printf(TEXT("%s: -170 deg -> Left180"), *Id), Name(T.Select(-170.f)), Name(EAshenTurnInPlaceChoice::Left180));
		TestEqual(FString::Printf(TEXT("%s: 45 deg stays turn-while-moving"), *Id), Name(T.Select(45.f)), Name(EAshenTurnInPlaceChoice::None));
		TestEqual(FString::Printf(TEXT("%s: -400 deg wraps to -40 -> None"), *Id), Name(T.Select(-400.f)), Name(EAshenTurnInPlaceChoice::None));

		// 3. Each bound montage turns the way its name says: root-motion yaw +90 (right), -90 (left), |180| for the 180s.
		struct FWant { EAshenTurnInPlaceChoice Choice; float Yaw; bool bAbs; };
		const FWant Wants[] = {
			{ EAshenTurnInPlaceChoice::Right90, 90.f, false }, { EAshenTurnInPlaceChoice::Left90, -90.f, false },
			{ EAshenTurnInPlaceChoice::Right180, 180.f, true }, { EAshenTurnInPlaceChoice::Left180, 180.f, true } };
		for (const FWant& W : Wants)
		{
			const UAnimMontage* M = T.MontageFor(W.Choice).LoadSynchronous();
			TestNotNull(FString::Printf(TEXT("%s: %s montage %s loads"), *Id, Name(W.Choice), *T.MontageFor(W.Choice).ToString()), M);
			const UAnimSequence* Seq = (M && M->SlotAnimTracks.Num() > 0 && M->SlotAnimTracks[0].AnimTrack.AnimSegments.Num() > 0)
				? Cast<UAnimSequence>(M->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference()) : nullptr;
			TestTrue(FString::Printf(TEXT("%s: %s montage plays a root-motion sequence"), *Id, Name(W.Choice)), Seq && Seq->HasRootMotion());
			if (!Seq || !Seq->HasRootMotion())
			{
				continue;
			}
			const FAnimExtractContext Ctx(0.0, /*bExtractRootMotion=*/true);
			const FTransform RM = Seq->ExtractRootMotionFromRange(0.0, Seq->GetPlayLength(), Ctx);
			const float Yaw = RM.GetRotation().Rotator().Yaw;
			const float Err = W.bAbs ? FMath::Abs(FMath::Abs(Yaw) - W.Yaw) : FMath::Abs(Yaw - W.Yaw);
			TestTrue(FString::Printf(TEXT("%s: %s root-motion yaw %.1f deg (want %s%.0f +/- 15)"), *Id, Name(W.Choice), Yaw,
				W.bAbs ? TEXT("|yaw| ") : TEXT(""), W.Yaw), Err <= 15.f);
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

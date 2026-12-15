// Copyright Ashen Spire. All Rights Reserved.
//
// Goblin locomotion grounding: Config/Animation/Goblin_Locomotion.json is the single source of clip speeds.
// These tests fail when the built assets or the AI move speeds drift from what the clips' feet can carry.

#include "CoreMinimal.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "AshenEnemyAnimInstance.h"
#include "AshenEnemyArchetype.h"
#include "Dom/JsonObject.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace AshenGoblinLocoTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;
	const TCHAR* BlendSpacePath = TEXT("/Game/Art/Animations/Goblin/BS_Goblin_CombatLocomotion.BS_Goblin_CombatLocomotion");
	const TCHAR* AnimBPClassPath = TEXT("/Game/Art/Animations/Goblin/ABP_Ashen_Goblin.ABP_Ashen_Goblin_C");

	TSharedPtr<FJsonObject> LoadData(FAutomationTestBase& T)
	{
		const FString Path = FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("Animation"), TEXT("Goblin_Locomotion.json"));
		FString Raw;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Raw, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Raw), Root) || !Root.IsValid())
		{
			T.AddError(FString::Printf(TEXT("Missing or unparsable %s"), *Path));
			return nullptr;
		}
		return Root;
	}

	float ClipSpeed(const TSharedPtr<FJsonObject>& Root, const FString& Clip)
	{
		const TSharedPtr<FJsonObject>* Clips = nullptr;
		const TSharedPtr<FJsonObject>* C = nullptr;
		double Speed = -1.0;
		if (Root->TryGetObjectField(TEXT("clips"), Clips) && (*Clips)->TryGetObjectField(Clip, C))
		{
			(*C)->TryGetNumberField(TEXT("speed_cm_s"), Speed);
		}
		return static_cast<float>(Speed);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshenGoblinLocomotionDataTest, "AshenCombat.Anim.GoblinLocomotionData", AshenGoblinLocoTests::Flags)

bool FAshenGoblinLocomotionDataTest::RunTest(const FString& Parameters)
{
	using namespace AshenGoblinLocoTests;

	// 1. Play-rate math: 1 at/below the top sample, GroundSpeed/top above it, never beyond 1.5 even if data asks for more.
	TestEqual(TEXT("rate = 1 below top sample"), UAshenEnemyAnimInstance::ComputeBoundedLocoPlayRate(100.f, 200.f, 1.5f), 1.f);
	TestEqual(TEXT("rate = speed/top between"), UAshenEnemyAnimInstance::ComputeBoundedLocoPlayRate(250.f, 200.f, 1.5f), 1.25f);
	TestEqual(TEXT("rate capped at data max"), UAshenEnemyAnimInstance::ComputeBoundedLocoPlayRate(400.f, 200.f, 1.3f), 1.3f);
	TestEqual(TEXT("rate never beyond 1.5"), UAshenEnemyAnimInstance::ComputeBoundedLocoPlayRate(900.f, 200.f, 3.f), 1.5f);
	TestEqual(TEXT("no table -> rate 1"), UAshenEnemyAnimInstance::ComputeBoundedLocoPlayRate(900.f, 0.f, 1.5f), 1.f);
	const TArray<float> Ring = { 100.f, 110.f, 120.f, 130.f, 200.f, 130.f, 120.f, 110.f };
	TestEqual(TEXT("heading 0 -> entry 4"), UAshenEnemyAnimInstance::TopSampleSpeedAtHeading(Ring, 0.f), 200.f);
	TestEqual(TEXT("heading 22.5 interpolates"), UAshenEnemyAnimInstance::TopSampleSpeedAtHeading(Ring, 22.5f), 165.f);
	TestEqual(TEXT("heading 180 wraps to -180"), UAshenEnemyAnimInstance::TopSampleSpeedAtHeading(Ring, 180.f), 100.f);
	TestEqual(TEXT("heading 157.5 interpolates across the wrap"), UAshenEnemyAnimInstance::TopSampleSpeedAtHeading(Ring, 157.5f), 105.f);
	TestEqual(TEXT("bad table -> 0"), UAshenEnemyAnimInstance::TopSampleSpeedAtHeading({ 1.f, 2.f }, 0.f), 0.f);

	// 2. The built blend space holds exactly the JSON samples (clip, heading, measured speed).
	const TSharedPtr<FJsonObject> Root = LoadData(*this);
	UBlendSpace* BS = LoadObject<UBlendSpace>(nullptr, BlendSpacePath);
	TestNotNull(TEXT("BS_Goblin_CombatLocomotion loads"), BS);
	if (!Root.IsValid() || !BS)
	{
		return false;
	}
	FString ClipDir;
	Root->TryGetStringField(TEXT("clip_dir"), ClipDir);
	const TArray<TSharedPtr<FJsonValue>>* Samples = nullptr;
	if (!Root->TryGetArrayField(TEXT("samples"), Samples) || !Samples || Samples->Num() == 0)
	{
		AddError(TEXT("Goblin_Locomotion.json has no samples"));
		return false;
	}
	TestEqual(TEXT("blend space sample count == JSON samples"), BS->GetBlendSamples().Num(), Samples->Num());
	TArray<float> Top;
	Top.Init(0.f, 8);
	for (const TSharedPtr<FJsonValue>& V : *Samples)
	{
		const TSharedPtr<FJsonObject> S = V->AsObject();
		const FString Clip = S->GetStringField(TEXT("clip"));
		const float Dir = static_cast<float>(S->GetNumberField(TEXT("dir_deg")));
		const float Speed = ClipSpeed(Root, Clip);
		const FString Want = FString::Printf(TEXT("%s/%s.%s"), *ClipDir, *Clip, *Clip);
		bool bFound = false;
		for (const FBlendSample& B : BS->GetBlendSamples())
		{
			bFound |= B.Animation && B.Animation->GetPathName() == Want
				&& FMath::IsNearlyEqual(B.SampleValue.X, Dir, 0.01f) && FMath::IsNearlyEqual(B.SampleValue.Y, Speed, 0.05f);
		}
		TestTrue(FString::Printf(TEXT("blend space has %s at (%.0f deg, %.1f cm/s)"), *Clip, Dir, Speed), bFound);
		const int32 Idx = FMath::RoundToInt32((FRotator::NormalizeAxis(Dir) + 180.f) / 45.f) % 8;
		Top[Idx] = FMath::Max(Top[Idx], Speed);
	}

	// 3. ABP_Ashen_Goblin class defaults carry the same top-speed ring and the data's play-rate cap.
	UClass* AnimClass = LoadClass<UAshenEnemyAnimInstance>(nullptr, AnimBPClassPath);
	TestNotNull(TEXT("ABP_Ashen_Goblin class loads as UAshenEnemyAnimInstance"), AnimClass);
	if (!AnimClass)
	{
		return false;
	}
	const UAshenEnemyAnimInstance* CDO = GetDefault<UAshenEnemyAnimInstance>(AnimClass);
	const double MaxRate = Root->GetNumberField(TEXT("max_play_rate"));
	TestEqual(TEXT("ABP LocoMaxPlayRate == JSON max_play_rate"), CDO->LocoMaxPlayRate, static_cast<float>(MaxRate));
	TestTrue(TEXT("ABP LocoMaxPlayRate within [1, 1.5]"), CDO->LocoMaxPlayRate >= 1.f && CDO->LocoMaxPlayRate <= UAshenEnemyAnimInstance::MaxAllowedLocoPlayRate);
	TestEqual(TEXT("ABP LocoTopSampleSpeedByHeading has 8 entries"), CDO->LocoTopSampleSpeedByHeading.Num(), 8);
	if (CDO->LocoTopSampleSpeedByHeading.Num() == 8)
	{
		for (int32 i = 0; i < 8; ++i)
		{
			TestTrue(FString::Printf(TEXT("ABP top speed at %d deg == JSON (%.1f vs %.1f)"), -180 + 45 * i, CDO->LocoTopSampleSpeedByHeading[i], Top[i]),
				FMath::IsNearlyEqual(CDO->LocoTopSampleSpeedByHeading[i], Top[i], 0.05f));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshenGoblinSpeedsWithinClipPlayRateTest, "AshenCombat.AI.GoblinSpeedsWithinClipPlayRate", AshenGoblinLocoTests::Flags)

bool FAshenGoblinSpeedsWithinClipPlayRateTest::RunTest(const FString& Parameters)
{
	using namespace AshenGoblinLocoTests;
	const TSharedPtr<FJsonObject> Root = LoadData(*this);
	const UAshenEnemyArchetype* Swarmer = LoadObject<UAshenEnemyArchetype>(nullptr, UAshenEnemyArchetype::GoblinSwarmerPath);
	const UAshenEnemyArchetype* Shaman = LoadObject<UAshenEnemyArchetype>(nullptr, UAshenEnemyArchetype::GoblinShamanPath);
	TestNotNull(TEXT("DA_Archetype_GoblinSwarmer loads"), Swarmer);
	TestNotNull(TEXT("DA_Archetype_GoblinShaman loads"), Shaman);
	const TSharedPtr<FJsonObject>* Ref = nullptr;
	if (!Root.IsValid() || !Swarmer || !Shaman || !Root->TryGetObjectField(TEXT("ai_speed_reference"), Ref))
	{
		AddError(TEXT("Missing data, archetypes or ai_speed_reference"));
		return false;
	}
	const float MaxRate = FMath::Min(static_cast<float>(Root->GetNumberField(TEXT("max_play_rate"))), UAshenEnemyAnimInstance::MaxAllowedLocoPlayRate);
	const float ProwlCarry = ClipSpeed(Root, (*Ref)->GetStringField(TEXT("prowl"))) * MaxRate;
	const float ChaseCarry = ClipSpeed(Root, (*Ref)->GetStringField(TEXT("chase"))) * MaxRate;
	TestTrue(TEXT("reference clips have measured speeds"), ProwlCarry > 0.f && ChaseCarry > 0.f);

	// Every AI move speed must be one the clips' feet can carry at <= max_play_rate (no float).
	auto Check = [&](const TCHAR* What, float Speed, float Carry)
	{
		TestTrue(FString::Printf(TEXT("%s %.0f cm/s <= clip carry %.0f cm/s (speed x %.2f)"), What, Speed, Carry, MaxRate), Speed <= Carry + 0.5f);
	};
	Check(TEXT("Swarmer prowl (WalkSpeed)"), Swarmer->WalkSpeed, ProwlCarry);
	Check(TEXT("Swarmer chase (ChaseSpeed)"), Swarmer->ChaseSpeed, ChaseCarry);
	Check(TEXT("Shaman prowl (WalkSpeed)"), Shaman->WalkSpeed, ProwlCarry);
	Check(TEXT("Shaman chase (ChaseSpeed)"), Shaman->ChaseSpeed, ChaseCarry);
	if (Shaman->bHasPackRallyBuff)
	{
		Check(TEXT("Rallied Swarmer chase (ChaseSpeed x RallyMoveSpeedMultiplier)"), Swarmer->ChaseSpeed * Shaman->RallyMoveSpeedMultiplier, ChaseCarry);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

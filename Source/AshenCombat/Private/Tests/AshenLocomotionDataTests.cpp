// Copyright Ashen Spire. All Rights Reserved.
//
// Creature locomotion data: every Config/Animation/<Id>_Locomotion.json is the single source of that creature's
// clip speeds. These tests fail when the built blend space / ABP, or the AI move speeds, drift from what the
// clips' feet can carry (speed_cm_s x max_play_rate, max_play_rate <= 1.5).

#include "CoreMinimal.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "AshenEnemyAnimInstance.h"
#include "AshenEnemyArchetype.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace AshenLocoDataTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;

	struct FCreatureData
	{
		FString Id;
		TSharedPtr<FJsonObject> Root;
	};

	/** Every Config/Animation/*_Locomotion.json. Zero files, or one that fails to parse, is an error. */
	TArray<FCreatureData> LoadAll(FAutomationTestBase& T)
	{
		TArray<FCreatureData> Out;
		const FString Dir = FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("Animation"));
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *FPaths::Combine(Dir, TEXT("*_Locomotion.json")), true, false);
		Files.Sort();
		for (const FString& File : Files)
		{
			FString Raw;
			TSharedPtr<FJsonObject> Root;
			if (!FFileHelper::LoadFileToString(Raw, *FPaths::Combine(Dir, File))
				|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Raw), Root) || !Root.IsValid())
			{
				T.AddError(FString::Printf(TEXT("Missing or unparsable %s"), *File));
				continue;
			}
			Out.Add({ File.LeftChop(FString(TEXT("_Locomotion.json")).Len()), Root });
		}
		if (Files.Num() == 0)
		{
			T.AddError(FString::Printf(TEXT("No *_Locomotion.json in %s"), *Dir));
		}
		return Out;
	}

	FString ObjectPath(const FString& PkgPath)
	{
		return FString::Printf(TEXT("%s.%s"), *PkgPath, *FPackageName::GetLongPackageAssetName(PkgPath));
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

	void CheckCreature(FAutomationTestBase& T, const FCreatureData& D)
	{
		const TSharedPtr<FJsonObject>& Root = D.Root;
		FString ClipDir, BSPath, ABPPath;
		const TArray<TSharedPtr<FJsonValue>>* Samples = nullptr;
		double MaxRate = 0.0;
		if (!Root->TryGetStringField(TEXT("clip_dir"), ClipDir) || !Root->TryGetStringField(TEXT("blend_space"), BSPath)
			|| !Root->TryGetStringField(TEXT("anim_blueprint"), ABPPath) || !Root->TryGetNumberField(TEXT("max_play_rate"), MaxRate)
			|| !Root->TryGetArrayField(TEXT("samples"), Samples) || !Samples || Samples->Num() == 0)
		{
			T.AddError(FString::Printf(TEXT("%s: needs clip_dir, blend_space, anim_blueprint, max_play_rate and samples"), *D.Id));
			return;
		}
		UBlendSpace* BS = LoadObject<UBlendSpace>(nullptr, *ObjectPath(BSPath));
		T.TestNotNull(FString::Printf(TEXT("%s: %s loads"), *D.Id, *BSPath), BS);
		if (!BS)
		{
			return;
		}
		T.TestEqual(FString::Printf(TEXT("%s: blend space sample count == JSON samples"), *D.Id), BS->GetBlendSamples().Num(), Samples->Num());
		TArray<float> Top;
		Top.Init(0.f, 8);
		for (const TSharedPtr<FJsonValue>& V : *Samples)
		{
			const TSharedPtr<FJsonObject> S = V->AsObject();
			const FString Clip = S->GetStringField(TEXT("clip"));
			const float Dir = static_cast<float>(S->GetNumberField(TEXT("dir_deg")));
			const float Speed = ClipSpeed(Root, Clip);
			const FString Want = ObjectPath(FString::Printf(TEXT("%s/%s"), *ClipDir, *Clip));
			bool bFound = false;
			for (const FBlendSample& B : BS->GetBlendSamples())
			{
				bFound |= B.Animation && B.Animation->GetPathName() == Want
					&& FMath::IsNearlyEqual(B.SampleValue.X, Dir, 0.01f) && FMath::IsNearlyEqual(B.SampleValue.Y, Speed, 0.05f);
			}
			T.TestTrue(FString::Printf(TEXT("%s: blend space has %s at (%.0f deg, %.1f cm/s)"), *D.Id, *Clip, Dir, Speed), bFound);
			const int32 Idx = FMath::RoundToInt32((FRotator::NormalizeAxis(Dir) + 180.f) / 45.f) % 8;
			Top[Idx] = FMath::Max(Top[Idx], Speed);
		}

		UClass* AnimClass = LoadClass<UAshenEnemyAnimInstance>(nullptr, *(ObjectPath(ABPPath) + TEXT("_C")));
		T.TestNotNull(FString::Printf(TEXT("%s: %s class loads as UAshenEnemyAnimInstance"), *D.Id, *ABPPath), AnimClass);
		if (!AnimClass)
		{
			return;
		}
		const UAshenEnemyAnimInstance* CDO = GetDefault<UAshenEnemyAnimInstance>(AnimClass);
		T.TestEqual(FString::Printf(TEXT("%s: ABP LocoMaxPlayRate == JSON max_play_rate"), *D.Id), CDO->LocoMaxPlayRate, static_cast<float>(MaxRate));
		T.TestTrue(FString::Printf(TEXT("%s: ABP LocoMaxPlayRate within [1, 1.5]"), *D.Id),
			CDO->LocoMaxPlayRate >= 1.f && CDO->LocoMaxPlayRate <= UAshenEnemyAnimInstance::MaxAllowedLocoPlayRate);
		T.TestEqual(FString::Printf(TEXT("%s: ABP LocoTopSampleSpeedByHeading has 8 entries"), *D.Id), CDO->LocoTopSampleSpeedByHeading.Num(), 8);
		if (CDO->LocoTopSampleSpeedByHeading.Num() == 8)
		{
			for (int32 i = 0; i < 8; ++i)
			{
				T.TestTrue(FString::Printf(TEXT("%s: ABP top speed at %d deg == JSON (%.1f vs %.1f)"), *D.Id, -180 + 45 * i,
					CDO->LocoTopSampleSpeedByHeading[i], Top[i]), FMath::IsNearlyEqual(CDO->LocoTopSampleSpeedByHeading[i], Top[i], 0.05f));
			}
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshenLocomotionDataTest, "AshenCombat.Anim.LocomotionData", AshenLocoDataTests::Flags)

bool FAshenLocomotionDataTest::RunTest(const FString& Parameters)
{
	using namespace AshenLocoDataTests;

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

	// 2. Per creature: built blend space holds exactly the JSON samples; ABP class defaults carry the same top-speed ring.
	for (const FCreatureData& D : LoadAll(*this))
	{
		CheckCreature(*this, D);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshenLocomotionSpeedsWithinClipPlayRateTest, "AshenCombat.AI.LocomotionSpeedsWithinClipPlayRate", AshenLocoDataTests::Flags)

bool FAshenLocomotionSpeedsWithinClipPlayRateTest::RunTest(const FString& Parameters)
{
	using namespace AshenLocoDataTests;
	for (const FCreatureData& D : LoadAll(*this))
	{
		const TSharedPtr<FJsonObject>* Ref = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* ArchPaths = nullptr;
		if (!D.Root->TryGetObjectField(TEXT("ai_speed_reference"), Ref) || !(*Ref)->TryGetArrayField(TEXT("archetypes"), ArchPaths)
			|| ArchPaths->Num() == 0)
		{
			AddError(FString::Printf(TEXT("%s: needs ai_speed_reference with prowl, chase and a non-empty archetypes list"), *D.Id));
			continue;
		}
		const float MaxRate = FMath::Min(static_cast<float>(D.Root->GetNumberField(TEXT("max_play_rate"))), UAshenEnemyAnimInstance::MaxAllowedLocoPlayRate);
		const float ProwlCarry = ClipSpeed(D.Root, (*Ref)->GetStringField(TEXT("prowl"))) * MaxRate;
		const float ChaseCarry = ClipSpeed(D.Root, (*Ref)->GetStringField(TEXT("chase"))) * MaxRate;
		TestTrue(FString::Printf(TEXT("%s: prowl/chase reference clips have measured speeds"), *D.Id), ProwlCarry > 0.f && ChaseCarry > 0.f);

		TArray<const UAshenEnemyArchetype*> Archs;
		for (const TSharedPtr<FJsonValue>& P : *ArchPaths)
		{
			const FString Path = ObjectPath(P->AsString());
			const UAshenEnemyArchetype* A = LoadObject<UAshenEnemyArchetype>(nullptr, *Path);
			TestNotNull(FString::Printf(TEXT("%s: %s loads"), *D.Id, *Path), A);
			if (A)
			{
				Archs.Add(A);
			}
		}

		// Every AI move speed must be one the clips' feet carry at <= max_play_rate (no float).
		auto Check = [&](const FString& What, float Speed, float Carry)
		{
			TestTrue(FString::Printf(TEXT("%s: %s %.0f cm/s <= clip carry %.0f cm/s (speed x %.2f)"), *D.Id, *What, Speed, Carry, MaxRate),
				Speed <= Carry + 0.5f);
		};
		for (const UAshenEnemyArchetype* A : Archs)
		{
			Check(A->GetName() + TEXT(" prowl (WalkSpeed)"), A->WalkSpeed, ProwlCarry);
			Check(A->GetName() + TEXT(" chase (ChaseSpeed)"), A->ChaseSpeed, ChaseCarry);
			// One source: the archetype builder sets the move speeds to the reference clips' speeds (play rate 1.0).
			TestTrue(FString::Printf(TEXT("%s: %s WalkSpeed %.1f == prowl clip speed %.1f, ChaseSpeed %.1f == chase clip speed %.1f"), *D.Id,
				*A->GetName(), A->WalkSpeed, ProwlCarry / MaxRate, A->ChaseSpeed, ChaseCarry / MaxRate),
				FMath::IsNearlyEqual(A->WalkSpeed, ProwlCarry / MaxRate, 0.5f) && FMath::IsNearlyEqual(A->ChaseSpeed, ChaseCarry / MaxRate, 0.5f));
		}
		for (const UAshenEnemyArchetype* Rallier : Archs)
		{
			if (!Rallier->bHasPackRallyBuff)
			{
				continue;
			}
			for (const UAshenEnemyArchetype* A : Archs)
			{
				Check(FString::Printf(TEXT("%s chase x %s RallyMoveSpeedMultiplier %.2f"), *A->GetName(), *Rallier->GetName(),
					Rallier->RallyMoveSpeedMultiplier), A->ChaseSpeed * Rallier->RallyMoveSpeedMultiplier, ChaseCarry);
			}
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

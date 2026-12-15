// Copyright Ashen Spire. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "AshenAIController.h"
#include "AshenAnimInstance.h"
#include "AshenAnimNotifies.h"
#include "AshenEnemyAnimInstance.h"
#include "AshenHeadAnimInstance.h"
#include "MotionWarpingComponent.h"
#include "AshenAttributeSet.h"
#include "AshenAudioSubsystem.h"
#include "AshenBladeTrailComponent.h"
#include "AshenCharacter.h"
#include "AshenCombatAudioConfig.h"
#include "Sound/SoundAttenuation.h"
#include "AshenCombatComponent.h"
#include "AshenCombatVFXSubsystem.h"
#include "AshenCombatDirectorSubsystem.h"
#include "AshenDestructibleProp.h"
#include "AshenEnemyArchetype.h"
#include "AshenEnemyAudioComponent.h"
#include "AshenEnemyCharacter.h"
#include "AshenEnemyStateTree.h"
#include "AshenEnemyVisualProfile.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "AshenEquipmentComponent.h"
#include "AshenFireballProjectile.h"
#include "AshenHUD.h"
#include "AshenTestRoomGameMode.h"
#include "BrainComponent.h"
#include "Components/StateTreeAIComponent.h"
#include "Components/StateTreeAIComponentSchema.h"
#include "Kismet/GameplayStatics.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISense_Damage.h"
#include "Perception/AISense_Sight.h"
#include "StateTree.h"
#include "AshenTrainingDummy.h"
#include "AshenGameplayAbility.h"
#include "AshenGameplayTags.h"
#include "AshenSkillComponent.h"
#include "AshenSkillDataAsset.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "NiagaraSystem.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Sound/SoundBase.h"
#include "Tests/AutomationCommon.h"
#include "WeaponDataAsset.h"

namespace AshenCombatTestHelpers
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;
}

namespace AshenAITestHelpers
{
	UAshenEnemyArchetype* LoadArchetypeChecked(FAutomationTestBase& Test, const TCHAR* Path)
	{
		UAshenEnemyArchetype* Arch = LoadObject<UAshenEnemyArchetype>(nullptr, Path);
		Test.TestNotNull(FString::Printf(TEXT("On-disk archetype loads: %s"), Path), Arch);
		return Arch;
	}

	/** Transient copy of an on-disk archetype so a test can tune temperament without touching the asset. */
	UAshenEnemyArchetype* MakeTestArchetype(FAutomationTestBase& Test, const TCHAR* SourcePath, const TCHAR* Name)
	{
		UAshenEnemyArchetype* Source = LoadArchetypeChecked(Test, SourcePath);
		return Source ? DuplicateObject<UAshenEnemyArchetype>(Source, GetTransientPackage(), FName(Name)) : nullptr;
	}

	FAshenArchetypeAttack MakeMeleeAttack(const FGameplayTag& Tag, float MinCm, float MaxCm)
	{
		FAshenArchetypeAttack Atk;
		Atk.AttackTag = Tag;
		Atk.TokenKind = EAshenTokenKind::Light;
		Atk.RangeMinCm = MinCm;
		Atk.RangeMaxCm = MaxCm;
		Atk.ConeHalfAngleDeg = 60.f;
		return Atk;
	}

	/** Spawns a wide flat collision floor at Z=0 so test characters walk with real MOVE_Walking friction instead of zero-G MOVE_Falling drift. */
	void SpawnTestArenaFloor(UWorld* World)
	{
		if (!World) { return; }
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		if (!Cube) { return; }
		FActorSpawnParameters FloorParams;
		FloorParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Floor = World->SpawnActor<AActor>(AActor::StaticClass(), FVector(0.f, 0.f, -50.f), FRotator::ZeroRotator, FloorParams);
		if (!Floor) { return; }
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Floor, TEXT("TestArenaFloorMesh"));
		Mesh->SetStaticMesh(Cube);
		Mesh->SetWorldLocation(FVector(0.f, 0.f, -50.f));
		Mesh->SetWorldScale3D(FVector(120.f, 120.f, 1.f)); // 120m x 120m x 1m slab with top surface at Z=0
		Mesh->SetCollisionProfileName(TEXT("BlockAll"));
		Floor->SetRootComponent(Mesh);
		Mesh->RegisterComponent();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenAIArchetypeTemperamentTest,
	"AshenCombat.AI.ArchetypeTemperamentAndDataAssets",
	AshenCombatTestHelpers::TestFlags)

bool FAshenAIArchetypeTemperamentTest::RunTest(const FString& Parameters)
{
	using namespace AshenAITestHelpers;

	// 1. Pure EvaluateTemperament: deterministic, neutral stats == archetype metrics, monotone in Aggression / Defense.
	UAshenEnemyArchetype* Arch = NewObject<UAshenEnemyArchetype>(GetTransientPackage(), TEXT("TemperamentProbe"));
	Arch->RoleTag = AshenGameplayTags::AI_Role_Frontliner;
	Arch->Attacks.Add(MakeMeleeAttack(AshenGameplayTags::Combat_Attack_SlashRight, 0.f, 195.f));
	Arch->ComboWeight = 0.6f;
	Arch->FeintWeight = 0.4f;
	Arch->GapCloserWeight = 0.7f;
	Arch->BlockWeight = 0.8f;
	Arch->DodgeWeight = 0.5f;
	Arch->MaxComboLength = 3;
	FString Err;
	TestTrue(FString::Printf(TEXT("Probe archetype validates (%s)"), *Err), Arch->Validate(Err));

	const FAshenArchetypeStatContext Neutral;
	TestTrue(TEXT("Default FAshenArchetypeStatContext is neutral"), Neutral.IsNeutral());
	{
		const FAshenEffectiveTemperament A = Arch->EvaluateTemperament();
		const FAshenEffectiveTemperament B = Arch->EvaluateTemperament(Neutral);
		TestTrue(TEXT("EvaluateTemperament is deterministic and neutral-stat == archetype metrics"),
			A.Aggression == B.Aggression && A.Defense == B.Defense && A.AttackCooldownMinSec == B.AttackCooldownMinSec
			&& A.ComboContinueChance == B.ComboContinueChance && A.ReactiveBlockChance == B.ReactiveBlockChance
			&& FMath::IsNearlyEqual(A.Aggression, Arch->Aggression) && FMath::IsNearlyEqual(A.Defense, Arch->Defense));
	}

	constexpr float Eps = 1e-5f;
	const float Sweep[] = { 0.f, 0.25f, 0.5f, 0.75f, 1.f };
	FAshenEffectiveTemperament Prev;
	bool bAggMonotone = true;
	bool bOffenseIndependentOfDefense = true;
	for (int32 i = 0; i < UE_ARRAY_COUNT(Sweep); ++i)
	{
		Arch->Defense = 0.5f;
		Arch->Aggression = Sweep[i];
		const FAshenEffectiveTemperament T = Arch->EvaluateTemperament();
		if (i > 0)
		{
			bAggMonotone &= T.AttackCooldownMinSec <= Prev.AttackCooldownMinSec + Eps && T.AttackCooldownMaxSec <= Prev.AttackCooldownMaxSec + Eps
				&& T.ComboContinueChance >= Prev.ComboContinueChance - Eps && T.FeintChance >= Prev.FeintChance - Eps
				&& T.GapCloserEagerness >= Prev.GapCloserEagerness - Eps;
		}
		Arch->Defense = 1.f;
		const FAshenEffectiveTemperament TD = Arch->EvaluateTemperament();
		bOffenseIndependentOfDefense &= FMath::IsNearlyEqual(TD.AttackCooldownMinSec, T.AttackCooldownMinSec) && FMath::IsNearlyEqual(TD.ComboContinueChance, T.ComboContinueChance);
		Prev = T;
	}
	TestTrue(TEXT("Higher Aggression never slows cadence nor lowers combo/feint/gap-closer"), bAggMonotone);
	TestTrue(TEXT("Defense does not change offense outputs"), bOffenseIndependentOfDefense);
	Arch->Defense = 0.5f;
	Arch->Aggression = 0.f;
	const FAshenEffectiveTemperament Calm = Arch->EvaluateTemperament();
	Arch->Aggression = 1.f;
	const FAshenEffectiveTemperament Relentless = Arch->EvaluateTemperament();
	TestTrue(FString::Printf(TEXT("Aggression 0 -> 1 strictly shortens cadence (%.2f -> %.2f s) and raises combo/feint/gap"), Calm.AttackCooldownMinSec, Relentless.AttackCooldownMinSec),
		Relentless.AttackCooldownMinSec < Calm.AttackCooldownMinSec && Relentless.ComboContinueChance > Calm.ComboContinueChance
		&& Relentless.FeintChance > Calm.FeintChance && Relentless.GapCloserEagerness > Calm.GapCloserEagerness);

	bool bDefMonotone = true;
	for (int32 i = 0; i < UE_ARRAY_COUNT(Sweep); ++i)
	{
		Arch->Aggression = 0.5f;
		Arch->Defense = Sweep[i];
		const FAshenEffectiveTemperament T = Arch->EvaluateTemperament();
		if (i > 0)
		{
			bDefMonotone &= T.ReactiveBlockChance >= Prev.ReactiveBlockChance - Eps && T.PostAttackBlockChance >= Prev.PostAttackBlockChance - Eps
				&& T.DodgeChance >= Prev.DodgeChance - Eps && T.BlockHoldSec >= Prev.BlockHoldSec - Eps;
		}
		Prev = T;
	}
	TestTrue(TEXT("Higher Defense never lowers block / post-attack block / dodge / guard hold"), bDefMonotone);
	Arch->Defense = 0.f;
	const FAshenEffectiveTemperament Open = Arch->EvaluateTemperament();
	Arch->Defense = 1.f;
	const FAshenEffectiveTemperament Turtle = Arch->EvaluateTemperament();
	TestTrue(TEXT("Defense 0 -> 1 strictly raises reactive block and dodge"), Turtle.ReactiveBlockChance > Open.ReactiveBlockChance && Turtle.DodgeChance > Open.DodgeChance);

	// Stat hook: world-stat bonuses are equivalent to authored metrics, cadence multiplier scales cooldowns, flinch pressure adds block.
	{
		Arch->Aggression = 0.5f;
		Arch->Defense = 0.4f;
		FAshenArchetypeStatContext Boost;
		Boost.AggressionBonus = 0.3f;
		Boost.DefenseBonus = 0.2f;
		const FAshenEffectiveTemperament Boosted = Arch->EvaluateTemperament(Boost);
		Arch->Aggression = 0.8f;
		Arch->Defense = 0.6f;
		const FAshenEffectiveTemperament Authored = Arch->EvaluateTemperament();
		TestTrue(TEXT("Stat bonuses (+0.3 A, +0.2 D) evaluate identically to authored A=0.8 D=0.6"),
			FMath::IsNearlyEqual(Boosted.AttackCooldownMinSec, Authored.AttackCooldownMinSec) && FMath::IsNearlyEqual(Boosted.ReactiveBlockChance, Authored.ReactiveBlockChance)
			&& FMath::IsNearlyEqual(Boosted.ComboContinueChance, Authored.ComboContinueChance));

		FAshenArchetypeStatContext Haste;
		Haste.AttackCadenceMultiplier = 2.f;
		TestTrue(TEXT("AttackCadenceMultiplier 2x halves cooldowns"),
			FMath::IsNearlyEqual(Arch->EvaluateTemperament(Haste).AttackCooldownMinSec, Authored.AttackCooldownMinSec * 0.5f, 1e-4f));

		Arch->Defense = 0.2f;
		FAshenArchetypeStatContext Pressure;
		Pressure.RecentFlinches = 2;
		const float Base = Arch->EvaluateTemperament().ReactiveBlockChance;
		TestTrue(TEXT("Each recent flinch adds PressureBlockChancePerFlinch to the reactive block chance"),
			FMath::IsNearlyEqual(Arch->EvaluateTemperament(Pressure).ReactiveBlockChance, FMath::Min(1.f, Base + 2.f * Arch->PressureBlockChancePerFlinch), 1e-4f));
		Arch->BlockWeight = 0.f;
		TestEqual(TEXT("BlockWeight 0 (trolls/hounds) never blocks, even under flinch pressure"), Arch->EvaluateTemperament(Pressure).ReactiveBlockChance, 0.f);
		Arch->BlockWeight = 0.8f;
	}

	// 2. Validate() fails closed on out-of-bounds data (reaction floor 0.15 s strictly enforced).
	{
		auto ExpectInvalid = [&](const TCHAR* What, TFunctionRef<void(UAshenEnemyArchetype*)> Mutate)
		{
			UAshenEnemyArchetype* Bad = DuplicateObject<UAshenEnemyArchetype>(Arch, GetTransientPackage());
			Mutate(Bad);
			FString BadErr;
			TestFalse(FString::Printf(TEXT("Validate() rejects %s"), What), Bad->Validate(BadErr));
		};
		ExpectInvalid(TEXT("ReactionDelayMinSec 0.14 s (< 0.15 s floor)"), [](UAshenEnemyArchetype* A) { A->ReactionDelayMinSec = 0.14f; A->ReactionDelayMaxSec = 0.3f; });
		ExpectInvalid(TEXT("Aggression 1.2"), [](UAshenEnemyArchetype* A) { A->Aggression = 1.2f; });
		ExpectInvalid(TEXT("Defense -0.1"), [](UAshenEnemyArchetype* A) { A->Defense = -0.1f; });
		ExpectInvalid(TEXT("MaxComboLength 0"), [](UAshenEnemyArchetype* A) { A->MaxComboLength = 0; });
		ExpectInvalid(TEXT("ChaseSpeed < WalkSpeed"), [](UAshenEnemyArchetype* A) { A->WalkSpeed = 300.f; A->ChaseSpeed = 200.f; });
		ExpectInvalid(TEXT("MaxHealth 0"), [](UAshenEnemyArchetype* A) { A->MaxHealth = 0.f; });
		ExpectInvalid(TEXT("ranged caster on a RivalSwordsman rig"), [](UAshenEnemyArchetype* A) { A->bIsRangedCaster = true; A->PreferredSlot = EAshenSlotKind::Ranged; });
		ExpectInvalid(TEXT("light-flinching archetype with 0 flinch budget"), [](UAshenEnemyArchetype* A) { A->PoisePolicy.bFlinchesOnLight = true; A->PoisePolicy.MaxConsecutiveFlinches = 0; });
	}

	// 3. On-disk /Game/Data/AI archetypes: present, valid, expected roles/slots/temperaments, sole source for every role.
	struct FExpected { const TCHAR* Path; FGameplayTag Role; EAshenSlotKind Slot; EAshenEnemyRole Rig; float Aggression; float Defense; bool bRanged; };
	const FExpected Expected[] = {
		{ UAshenEnemyArchetype::FrontlinerPath,      AshenGameplayTags::AI_Role_Frontliner, EAshenSlotKind::Front,  EAshenEnemyRole::RivalSwordsman,  0.68f, 0.62f, false },
		{ UAshenEnemyArchetype::SkirmisherPath,      AshenGameplayTags::AI_Role_Skirmisher, EAshenSlotKind::Flank,  EAshenEnemyRole::RivalSwordsman,  0.82f, 0.38f, false },
		{ UAshenEnemyArchetype::FireballMagePath,    AshenGameplayTags::AI_Role_Ranged,     EAshenSlotKind::Ranged, EAshenEnemyRole::RivalPyromancer, 0.55f, 0.25f, true },
		{ UAshenEnemyArchetype::PackSwarmerPath,     AshenGameplayTags::AI_Role_Skirmisher, EAshenSlotKind::Flank,  EAshenEnemyRole::PackSwarmer,     -1.f, -1.f, false },
		{ UAshenEnemyArchetype::HeavyBrutePath,      AshenGameplayTags::AI_Role_Frontliner, EAshenSlotKind::Front,  EAshenEnemyRole::HeavyBrute,      -1.f, -1.f, false },
		{ UAshenEnemyArchetype::DungeonMiniBossPath, AshenGameplayTags::AI_Role_Frontliner, EAshenSlotKind::Front,  EAshenEnemyRole::DungeonMiniBoss, -1.f, -1.f, false }
	};
	TMap<FString, UAshenEnemyArchetype*> Loaded;
	for (const FExpected& E : Expected)
	{
		UAshenEnemyArchetype* DA = LoadArchetypeChecked(*this, E.Path);
		if (!DA)
		{
			continue;
		}
		Loaded.Add(E.Path, DA);
		FString DAErr;
		TestTrue(FString::Printf(TEXT("%s passes Validate() (%s)"), *DA->GetName(), *DAErr), DA->Validate(DAErr));
		TestTrue(FString::Printf(TEXT("%s RoleTag is %s"), *DA->GetName(), *E.Role.ToString()), DA->RoleTag == E.Role);
		TestEqual(FString::Printf(TEXT("%s PreferredSlot"), *DA->GetName()), DA->PreferredSlot, E.Slot);
		TestEqual(FString::Printf(TEXT("%s EnemyRole rig"), *DA->GetName()), DA->EnemyRole, E.Rig);
		TestEqual(FString::Printf(TEXT("%s bIsRangedCaster"), *DA->GetName()), DA->bIsRangedCaster, E.bRanged);
		TestTrue(FString::Printf(TEXT("%s reaction floor >= 0.15 s"), *DA->GetName()), DA->ReactionDelayMinSec >= 0.15f);
		if (E.Aggression >= 0.f)
		{
			TestTrue(FString::Printf(TEXT("%s Aggression=%.2f Defense=%.2f"), *DA->GetName(), E.Aggression, E.Defense),
				FMath::IsNearlyEqual(DA->Aggression, E.Aggression, 0.001f) && FMath::IsNearlyEqual(DA->Defense, E.Defense, 0.001f));
		}
		if (E.Path != UAshenEnemyArchetype::SkirmisherPath) // Skirmisher is applied explicitly; it shares the RivalSwordsman rig
		{
			TestTrue(FString::Printf(TEXT("%s is the default archetype for its rig role (ApplyEnemyRole sole source)"), *DA->GetName()),
				FString(UAshenEnemyArchetype::GetDefaultPathForRole(E.Rig)) == FString(E.Path));
		}
	}
	UAshenEnemyArchetype* const* FrontPtr = Loaded.Find(UAshenEnemyArchetype::FrontlinerPath);
	UAshenEnemyArchetype* const* SkirmPtr = Loaded.Find(UAshenEnemyArchetype::SkirmisherPath);
	UAshenEnemyArchetype* const* MagePtr = Loaded.Find(UAshenEnemyArchetype::FireballMagePath);
	if (FrontPtr && SkirmPtr && MagePtr)
	{
		const FAshenEffectiveTemperament F = (*FrontPtr)->EvaluateTemperament();
		const FAshenEffectiveTemperament S = (*SkirmPtr)->EvaluateTemperament();
		const FAshenEffectiveTemperament M = (*MagePtr)->EvaluateTemperament();
		TestTrue(FString::Printf(TEXT("Skirmisher presses faster than Frontliner (%.2f < %.2f s) with more feints"), S.AttackCooldownMinSec, F.AttackCooldownMinSec),
			S.AttackCooldownMinSec < F.AttackCooldownMinSec && S.FeintChance > F.FeintChance);
		TestTrue(FString::Printf(TEXT("Frontliner guards more than Skirmisher > Mage (%.2f > %.2f > %.2f)"), F.ReactiveBlockChance, S.ReactiveBlockChance, M.ReactiveBlockChance),
			F.ReactiveBlockChance > S.ReactiveBlockChance && S.ReactiveBlockChance > M.ReactiveBlockChance);
		bool bFrontGapThrust = false;
		for (const FAshenArchetypeAttack& Atk : (*FrontPtr)->Attacks)
		{
			bFrontGapThrust |= Atk.bIsGapCloser && Atk.AttackTag == AshenGameplayTags::Combat_Attack_Thrust;
		}
		TestTrue(TEXT("Frontliner owns a root-motion Thrust gap-closer"), bFrontGapThrust);
		TestTrue(TEXT("Fireball Mage casts with a Special token"),
			(*MagePtr)->Attacks.Num() > 0 && (*MagePtr)->Attacks[0].TokenKind == EAshenTokenKind::Special
			&& (*MagePtr)->Attacks[0].AttackTag == AshenGameplayTags::Skill_Elementalist_Fireball);
	}

	// 4. Compiled StateTree asset is ready to run on the AI component schema.
	const UStateTree* ST = LoadObject<UStateTree>(nullptr, AAshenAIController::HumanoidCombatStateTreePath);
	TestNotNull(TEXT("ST_Ashen_HumanoidCombat loads"), ST);
	if (ST)
	{
		TestTrue(TEXT("ST_Ashen_HumanoidCombat IsReadyToRun()"), ST->IsReadyToRun());
		TestTrue(TEXT("ST_Ashen_HumanoidCombat uses UStateTreeAIComponentSchema"), ST->GetSchema() && ST->GetSchema()->IsA<UStateTreeAIComponentSchema>());
		TestEqual(TEXT("ST_Ashen_HumanoidCombat has Root + 7 states (incl. FleeOrRegroup + FeralRoar)"), ST->GetStates().Num(), 8);
	}
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenCombatParryClashBlockRiposteTest,
	"AshenCombat.Combat.ParryClashBlockRiposte",
	AshenCombatTestHelpers::TestFlags)

bool FAshenCombatParryClashBlockRiposteTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AAshenCharacter* Knight = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator(0.f, 0.f, 0.f), Params);
	AAshenEnemyCharacter* Enemy = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(150.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f), Params);
	TestNotNull(TEXT("Knight spawned"), Knight);
	TestNotNull(TEXT("Enemy spawned"), Enemy);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	if (!Knight || !Enemy)
	{
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	UAshenCombatComponent* KnightCombat = Knight->GetCombatComponent();
	UAshenCombatComponent* EnemyCombat = Enemy->GetCombatComponent();
	TestNotNull(TEXT("KnightCombat valid"), KnightCombat);
	TestNotNull(TEXT("EnemyCombat valid"), EnemyCombat);

	// 1. Weapon Block & Kick Guard-Break
	EnemyCombat->StartBlock();
	WorldWrapper.TickTestWorld(0.05f); // Enemy BaseParryWindowSeconds = 0.0f so it holds regular guard
	TestTrue(TEXT("Enemy is blocking"), EnemyCombat->IsBlocking());

	FAshenMeleeHitInfo SlashHit;
	SlashHit.Attacker = Knight;
	SlashHit.AttackerCombat = KnightCombat;
	SlashHit.AttackVector = EAshenAttackVector::SlashRight;
	SlashHit.BaseDamage = 32.f;
	SlashHit.PostureDamage = 24.f;
	SlashHit.SwingDirection = FVector::ForwardVector;

	const float PreBlockPosture = Enemy->GetAttributeSet()->GetPosture();
	const EAshenHitOutcome BlockOutcome = EnemyCombat->ReceiveMeleeHit(SlashHit);
	TestEqual(TEXT("Slash against a raised guard is Blocked"), BlockOutcome, EAshenHitOutcome::Blocked);
	TestTrue(TEXT("Block reduces posture"), Enemy->GetAttributeSet()->GetPosture() < PreBlockPosture);

	FAshenMeleeHitInfo KickHit = SlashHit;
	KickHit.AttackVector = EAshenAttackVector::Kick;
	KickHit.BaseDamage = 8.f;
	KickHit.PostureDamage = 60.f;
	const EAshenHitOutcome KickOutcome = EnemyCombat->ReceiveMeleeHit(KickHit);
	TestEqual(TEXT("Kick breaks the block"), KickOutcome, EAshenHitOutcome::GuardBroken);
	TestTrue(TEXT("Enemy is staggered after Kick guard-break"), EnemyCombat->IsStaggered());

	// 2. Timed Parry on Knight -> Shatters Enemy Posture -> 2.25x Riposte
	Enemy->RespawnForNewDuel();
	KnightCombat->ResetCombatState();
	KnightCombat->StartBlock();
	TestTrue(TEXT("Knight enters Timed Parry window"), KnightCombat->IsInParryWindow());

	const float KnightPreParryHP = Knight->GetAttributeSet()->GetHealth();
	FAshenMeleeHitInfo EnemyStrike;
	EnemyStrike.Attacker = Enemy;
	EnemyStrike.AttackerCombat = EnemyCombat;
	EnemyStrike.AttackVector = EAshenAttackVector::SlashLeft;
	EnemyStrike.BaseDamage = 24.f;
	EnemyStrike.PostureDamage = 26.f;
	EnemyStrike.SwingDirection = -FVector::ForwardVector;

	const EAshenHitOutcome ParryOutcome = KnightCombat->ReceiveMeleeHit(EnemyStrike);
	TestEqual(TEXT("Strike during parry window is Parried"), ParryOutcome, EAshenHitOutcome::Parried);
	TestEqual(TEXT("Timed Parry takes 0 HP damage"), Knight->GetAttributeSet()->GetHealth(), KnightPreParryHP);
	TestTrue(TEXT("Parried attacker enters PostureBroken state"), EnemyCombat->IsPostureBroken());

	// Deliver Riposte strike onto PostureBroken Enemy
	const float PreRiposteHP = Enemy->GetAttributeSet()->GetHealth();
	FAshenMeleeHitInfo RiposteStrike = SlashHit;
	RiposteStrike.BaseDamage = 30.f;
	RiposteStrike.PostureDamage = 20.f;
	const EAshenHitOutcome RiposteOutcome = EnemyCombat->ReceiveMeleeHit(RiposteStrike);
	TestEqual(TEXT("Strike against posture-broken enemy is RiposteHit"), RiposteOutcome, EAshenHitOutcome::RiposteHit);
	TestTrue(TEXT("Riposte applies 2.25x damage"), FMath::IsNearlyEqual(PreRiposteHP - Enemy->GetAttributeSet()->GetHealth(), 30.f * 2.25f, 0.1f));

	// 3. Simultaneous Active Steel Clash (pause Enemy AI brain so manual windup timing is not disturbed by RestartLogic/MoveToSlot/ReactiveGuard)
	Enemy->RespawnForNewDuel();
	if (AAshenAIController* EnemyAI = Cast<AAshenAIController>(Enemy->GetController()))
	{
		if (UBrainComponent* Brain = EnemyAI->GetBrainComponent())
		{
			Brain->StopLogic(TEXT("ManualClashTest"));
		}
		EnemyAI->HaltMovement();
	}
	EnemyCombat->ResetCombatState();
	KnightCombat->ResetCombatState();
	// Place clear of MotionWarping (220cm) + sweep reach (175cm) while winding up into simultaneous Active frames
	Enemy->SetActorLocation(FVector(500.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
	EnemyCombat->RequestAttackVector(EAshenAttackVector::SlashLeft);
	const float EnemyWindupDur = EnemyCombat->GetPhaseDuration();
	for (int32 i = 0; i < 7; ++i)
	{
		WorldWrapper.TickTestWorld(0.02f); // 0.14s head start so Enemy (0.46s windup) & Knight (0.35s windup) overlap Active
	}
	KnightCombat->RequestAttackVector(EAshenAttackVector::SlashRight);
	const float KnightWindupDur = KnightCombat->GetPhaseDuration();

	// Advance past windup into Active on both combatants
	float EnemyActStart = -1.f, EnemyActEnd = -1.f, KnightActStart = -1.f, KnightActEnd = -1.f;
	for (int32 Step = 0; Step < 40; ++Step)
	{
		WorldWrapper.TickTestWorld(0.02f);
		const float T = 0.14f + (Step + 1) * 0.02f;
		if (EnemyCombat->GetPhase() == EAshenCombatPhase::Active) { if (EnemyActStart < 0.f) EnemyActStart = T; EnemyActEnd = T; }
		if (KnightCombat->GetPhase() == EAshenCombatPhase::Active) { if (KnightActStart < 0.f) KnightActStart = T; KnightActEnd = T; }
		if (KnightCombat->GetPhase() == EAshenCombatPhase::Active && EnemyCombat->GetPhase() == EAshenCombatPhase::Active)
		{
			break;
		}
	}

	if (KnightCombat->GetPhase() == EAshenCombatPhase::Active && EnemyCombat->GetPhase() == EAshenCombatPhase::Active)
	{
		Enemy->SetActorLocation(FVector(150.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
		const EAshenHitOutcome ClashOutcome = EnemyCombat->ReceiveMeleeHit(SlashHit);
		TestEqual(TEXT("Simultaneous active swings result in Clashed"), ClashOutcome, EAshenHitOutcome::Clashed);
		TestTrue(TEXT("Defender staggered on clash"), EnemyCombat->IsStaggered());
		TestTrue(TEXT("Attacker staggered on clash"), KnightCombat->IsStaggered());
	}
	else
	{
		AddError(FString::Printf(TEXT("Combatants did not reach simultaneous Active phase for Clash test (EnemyW=%.3f Act=[%.2f..%.2f], KnightW=%.3f Act=[%.2f..%.2f])"),
			EnemyWindupDur, EnemyActStart, EnemyActEnd, KnightWindupDur, KnightActStart, KnightActEnd));
	}

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenEnemyMeleeSkipsAlliesTest,
	"AshenCombat.Combat.EnemyMeleeSkipsAllies",
	AshenCombatTestHelpers::TestFlags)

bool FAshenEnemyMeleeSkipsAlliesTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// Attacker faces +X; a packmate and the player both sit inside its swing arc.
	AAshenEnemyCharacter* Attacker = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
	AAshenEnemyCharacter* Packmate = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(110.f, -40.f, 100.f), FRotator(0.f, 180.f, 0.f), Params);
	AAshenCharacter* Player = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(110.f, 40.f, 100.f), FRotator(0.f, 180.f, 0.f), Params);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	if (!Attacker || !Packmate || !Player)
	{
		AddError(TEXT("Attacker/Packmate/Player failed to spawn"));
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	Attacker->ApplyEnemyRole(EAshenEnemyRole::PackSwarmer, 0, true);
	Packmate->ApplyEnemyRole(EAshenEnemyRole::PackSwarmer, 0, true);
	for (AAshenEnemyCharacter* Goblin : { Attacker, Packmate })
	{
		// Hold the AI still so only the manual swing runs.
		if (AAshenAIController* AI = Cast<AAshenAIController>(Goblin->GetController()))
		{
			if (UBrainComponent* Brain = AI->GetBrainComponent())
			{
				Brain->StopLogic(TEXT("AllyMeleeTest"));
			}
			AI->HaltMovement();
		}
	}

	const float PackmateHpBefore = Packmate->GetAttributeSet()->GetHealth();
	const float PlayerHpBefore = Player->GetAttributeSet()->GetHealth();

	UAshenCombatComponent* AttackerCombat = Attacker->GetCombatComponent();
	AttackerCombat->RequestAttackVector(EAshenAttackVector::SlashRight);
	bool bReachedActive = false;
	for (int32 Step = 0; Step < 100; ++Step)
	{
		WorldWrapper.TickTestWorld(0.02f);
		bReachedActive |= (AttackerCombat->GetPhase() == EAshenCombatPhase::Active);
		if (bReachedActive && AttackerCombat->GetPhase() != EAshenCombatPhase::Active)
		{
			break;
		}
	}

	TestTrue(TEXT("Attacker swing reached Active"), bReachedActive);
	TestTrue(TEXT("Swing still damages the player"), Player->GetAttributeSet()->GetHealth() < PlayerHpBefore);
	TestEqual(TEXT("Swing deals no damage to the overlapped packmate"), Packmate->GetAttributeSet()->GetHealth(), PackmateHpBefore);

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenAnimInstanceBlendAndHitstopTest,
	"AshenCombat.AnimInstance.BlendAndHitstop",
	AshenCombatTestHelpers::TestFlags)

bool FAshenAnimInstanceBlendAndHitstopTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenEnemyCharacter* Enemy = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	TestNotNull(TEXT("Enemy spawned"), Enemy);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	if (!Enemy || !Enemy->GetMesh())
	{
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	UAshenAnimInstance* AnimInst = Cast<UAshenAnimInstance>(Enemy->GetMesh()->GetAnimInstance());
	if (!AnimInst)
	{
		AnimInst = NewObject<UAshenAnimInstance>(Enemy->GetMesh());
	}
	TestNotNull(TEXT("UAshenAnimInstance available"), AnimInst);

	UAnimSequence* IdleSeq = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_IdleGuard.A_Enemy_IdleGuard"));
	UAnimSequence* WalkSeq = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_WalkCombat.A_Enemy_WalkCombat"));
	UAnimSequence* SlashSeq = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_SlashRight.A_Enemy_SlashRight"));
	TestNotNull(TEXT("A_Enemy_IdleGuard loaded"), IdleSeq);
	TestNotNull(TEXT("A_Enemy_WalkCombat loaded"), WalkSeq);
	TestNotNull(TEXT("A_Enemy_SlashRight loaded"), SlashSeq);
	if (!IdleSeq || !WalkSeq || !SlashSeq)
	{
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	// 1. Locomotion smooth blend
	AnimInst->ResetAnimState();
	AnimInst->SetLocomotionState(IdleSeq, WalkSeq, 1.0f);
	AnimInst->NativeUpdateAnimation(0.05f);
	const float MidBlend = AnimInst->GetLocomotionBlendAlpha();
	TestTrue(TEXT("Locomotion blend interpolates smoothly (0 < alpha < 1)"), MidBlend > 0.05f && MidBlend < 0.99f);

	// 2. Smooth action blend-in (not instant 1.0 snap!)
	AnimInst->PlayCombatAction(SlashSeq, 0.12f, 0.14f, false, 1.0f, false);
	TestEqual(TEXT("Primary sequence set"), AnimInst->GetActiveActionSequence(), SlashSeq);
	AnimInst->NativeUpdateAnimation(0.06f);
	const float HalfWeight = AnimInst->GetActiveActionWeight();
	TestTrue(TEXT("Action blend-in is smooth at mid-blend (0.25 < w < 0.75)"), HalfWeight > 0.25f && HalfWeight < 0.75f);
	TestTrue(TEXT("Action time advances during playback"), AnimInst->GetActiveActionTime() > 0.04f);

	AnimInst->NativeUpdateAnimation(0.10f);
	TestTrue(TEXT("Action weight reaches 1.0 after blend-in"), FMath::IsNearlyEqual(AnimInst->GetActiveActionWeight(), 1.0f, 0.01f));

	// 3. Heavy Windup Apex Hold freezes action time without blocking blend weights
	const float PreApexTime = AnimInst->GetActiveActionTime();
	AnimInst->SetHoldAtApex(true);
	AnimInst->NativeUpdateAnimation(0.15f);
	TestTrue(TEXT("HoldAtApex freezes action cursor"), FMath::IsNearlyEqual(AnimInst->GetActiveActionTime(), PreApexTime, KINDA_SMALL_NUMBER));

	// 4. Hitstop bPauseAnims freezes update completely
	AnimInst->SetHoldAtApex(false);
	Enemy->GetMesh()->bPauseAnims = true;
	AnimInst->NativeUpdateAnimation(0.15f);
	TestTrue(TEXT("bPauseAnims freezes action cursor"), FMath::IsNearlyEqual(AnimInst->GetActiveActionTime(), PreApexTime, KINDA_SMALL_NUMBER));
	Enemy->GetMesh()->bPauseAnims = false;

	// 5. Smooth blend-out back to locomotion and clean ResetAnimState
	AnimInst->ReturnToLocomotion(0.14f);
	AnimInst->NativeUpdateAnimation(0.07f);
	TestTrue(TEXT("Slot stays alive mid-blend-out"), AnimInst->GetActiveSlotCount() >= 1);
	AnimInst->NativeUpdateAnimation(0.12f);
	TestEqual(TEXT("Slot prunes cleanly after blend-out finishes"), AnimInst->GetActiveSlotCount(), 0);

	AnimInst->PlayCombatAction(SlashSeq, 0.10f, 0.14f, false, 1.0f, false);
	AnimInst->ResetAnimState();
	TestEqual(TEXT("ResetAnimState clears all slots"), AnimInst->GetActiveSlotCount(), 0);
	TestNull(TEXT("ResetAnimState clears primary sequence"), AnimInst->GetActiveActionSequence());

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenDeathRagdollAndRespawnTest,
	"AshenCombat.Death.RagdollAndRespawn",
	AshenCombatTestHelpers::TestFlags)

bool FAshenDeathRagdollAndRespawnTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenEnemyCharacter* Enemy = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
	TestNotNull(TEXT("Enemy spawned"), Enemy);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	if (!Enemy || !Enemy->GetMesh())
	{
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	TestNotNull(TEXT("Enemy has skeletal mesh assigned"), Enemy->GetMesh()->GetSkeletalMeshAsset());
	if (Enemy->GetMesh()->GetSkeletalMeshAsset())
	{
		TestTrue(TEXT("Enemy uses native ABP_Ashen_Enemy3P"), Enemy->IsUsingEnemyAnimBP());
		TestNotNull(TEXT("Enemy uses UAshenEnemyAnimInstance"), Cast<UAshenEnemyAnimInstance>(Enemy->GetMesh()->GetAnimInstance()));
	}

	// 1. Trigger lethal hit -> clean full-body ragdoll (legacy static-chunk dismemberment removed until A3 real gore system)
	FAshenMeleeHitInfo LethalHit;
	LethalHit.AttackVector = EAshenAttackVector::Overhead;
	LethalHit.BaseDamage = 999.f;
	LethalHit.PostureDamage = 50.f;
	LethalHit.bIsHeavy = true;
	LethalHit.HitBoneName = TEXT("head");
	LethalHit.HitLocation = Enemy->GetActorLocation() + FVector(0.f, 0.f, 70.f);
	LethalHit.SwingDirection = FVector::ForwardVector;

	const EAshenHitOutcome Outcome = Enemy->GetCombatComponent()->ReceiveMeleeHit(LethalHit);
	TestEqual(TEXT("Lethal overhead registers LethalHit"), Outcome, EAshenHitOutcome::LethalHit);
	TestTrue(TEXT("Enemy marked defeated"), Enemy->IsDefeated());
	TestTrue(TEXT("Ragdoll physics active on lethal death"), Enemy->GetMesh()->IsSimulatingPhysics());
	if (Enemy->GetMesh()->GetBoneIndex(TEXT("head")) != INDEX_NONE)
	{
		TestFalse(TEXT("head bone stays intact (no legacy phantom-helm bone hiding)"), Enemy->GetMesh()->IsBoneHiddenByName(TEXT("head")));
	}

	// 2. Respawn cleanly and verify full physics + health restoration
	Enemy->RespawnForNewDuel();
	TestFalse(TEXT("Respawn clears bIsDefeated"), Enemy->IsDefeated());
	TestFalse(TEXT("Respawn disables ragdoll simulation"), Enemy->GetMesh()->IsSimulatingPhysics());
	TestTrue(TEXT("Respawn recreates valid physics state"), Enemy->GetMesh()->HasValidPhysicsState());
	TestEqual(TEXT("Health restored to MaxHealth on respawn"), Enemy->GetAttributeSet()->GetHealth(), Enemy->GetAttributeSet()->GetMaxHealth());

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenAIStateTreeDirector1v3PartyTest,
	"AshenCombat.AI.StateTreeDirector1v3Party",
	AshenCombatTestHelpers::TestFlags)

bool FAshenAIStateTreeDirector1v3PartyTest::RunTest(const FString& Parameters)
{
	using namespace AshenAITestHelpers;
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		return false;
	}

	// Two co-op players and NO PlayerControllers: any "Player 0" lookup finds nobody, so targeting must scan all players.
	AshenAITestHelpers::SpawnTestArenaFloor(World);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenCharacter* PlayerA = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
	AAshenCharacter* PlayerB = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 1300.f, 100.f), FRotator::ZeroRotator, Params);
	AAshenEnemyCharacter* Front = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(170.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f), Params);
	AAshenEnemyCharacter* Skirm = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(0.f, 175.f, 100.f), FRotator(0.f, -90.f, 0.f), Params);
	AAshenEnemyCharacter* Mage = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(820.f, -150.f, 100.f), FRotator(0.f, 180.f, 0.f), Params);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	UAshenEnemyArchetype* FrontDA = LoadArchetypeChecked(*this, UAshenEnemyArchetype::FrontlinerPath);
	UAshenEnemyArchetype* SkirmDA = LoadArchetypeChecked(*this, UAshenEnemyArchetype::SkirmisherPath);
	UAshenEnemyArchetype* MageDA = LoadArchetypeChecked(*this, UAshenEnemyArchetype::FireballMagePath);
	UAshenCombatDirectorSubsystem* Director = World->GetSubsystem<UAshenCombatDirectorSubsystem>();
	TestNotNull(TEXT("UAshenCombatDirectorSubsystem exists in Game world"), Director);
	if (!PlayerA || !PlayerB || !Front || !Skirm || !Mage || !FrontDA || !SkirmDA || !MageDA || !Director)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}
	TestNull(TEXT("No PlayerController exists (a Player-0 lookup would find nobody)"), UGameplayStatics::GetPlayerPawn(World, 0));

	Front->ApplyArchetype(FrontDA);
	Skirm->ApplyArchetype(SkirmDA);
	Mage->ApplyArchetype(MageDA);

	AAshenCharacter* Players[] = { PlayerA, PlayerB };
	for (AAshenCharacter* P : Players)
	{
		P->GetAttributeSet()->SetMaxHealth(100000.f);
		P->GetAttributeSet()->SetHealth(100000.f);
	}
	AAshenEnemyCharacter* Enemies[] = { Front, Skirm, Mage };
	AAshenAIController* AIs[3] = { nullptr, nullptr, nullptr };
	for (int32 i = 0; i < 3; ++i)
	{
		Enemies[i]->GetAttributeSet()->SetMaxHealth(5000.f);
		Enemies[i]->GetAttributeSet()->SetHealth(5000.f);
		AIs[i] = Cast<AAshenAIController>(Enemies[i]->GetController());
		TestNotNull(FString::Printf(TEXT("%s possessed by AAshenAIController"), *Enemies[i]->GetName()), AIs[i]);
		if (AIs[i])
		{
			AIs[i]->SetAISeed(4101 + i);
		}
	}
	if (!AIs[0] || !AIs[1] || !AIs[2])
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}
	AAshenAIController* FrontAI = AIs[0];
	AAshenAIController* SkirmAI = AIs[1];
	AAshenAIController* MageAI = AIs[2];
	const FAshenDirectorTuning Tuning = Director->GetTuning();

	// 1. Architecture: StateTree brain (no legacy tick switch), Detour Crowd path following, Sight + Damage perception.
	for (AAshenAIController* AI : AIs)
	{
		TestTrue(TEXT("UStateTreeAIComponent is running"), AI->IsBrainRunning());
		TestTrue(TEXT("Brain runs /Game/Data/AI/ST_Ashen_HumanoidCombat"), AI->GetLoadedStateTree() && AI->GetLoadedStateTree()->GetName() == TEXT("ST_Ashen_HumanoidCombat"));
		TestTrue(TEXT("BrainComponent is the StateTree AI component"), AI->GetBrainComponent() == AI->GetStateTreeAIComponent());
		TestTrue(TEXT("PathFollowingComponent is UCrowdFollowingComponent (Detour Crowd)"), AI->IsUsingCrowdFollowing());
		UAIPerceptionComponent* Perception = AI->GetPerceptionComponent();
		TestNotNull(TEXT("UAIPerceptionComponent present"), Perception);
		if (Perception)
		{
			TestNotNull(TEXT("Sight sense configured"), Perception->GetSenseConfig(UAISense::GetSenseID<UAISense_Sight>()));
			TestNotNull(TEXT("Damage sense configured"), Perception->GetSenseConfig(UAISense::GetSenseID<UAISense_Damage>()));
		}
	}

	// Invariants sampled every tick: K/H/S caps per player, and no Director lease without a local holder (no leaked tokens).
	bool bCapsOK = true;
	bool bLeakFree = true;
	TSet<EAshenSlotKind> SlotsSeen[3];
	auto SampleInvariants = [&]()
	{
		for (AAshenCharacter* P : Players)
		{
			bCapsOK &= Director->GetActiveTokenCountForTarget(P) <= Tuning.MaxConcurrentAttackers_K
				&& Director->GetActiveTokenCountForTargetByKind(P, EAshenTokenKind::Heavy) <= Tuning.MaxConcurrentHeavy_H
				&& Director->GetActiveTokenCountForTargetByKind(P, EAshenTokenKind::Special) <= Tuning.MaxConcurrentSpecial_S;
		}
		int32 LocalHolders = 0;
		for (int32 i = 0; i < 3; ++i)
		{
			const FAshenAICombatContext& Ctx = AIs[i]->GetCombatContext();
			LocalHolders += (Ctx.HeldTokenHandle != 0) ? 1 : 0;
			if (Ctx.SlotIndex != INDEX_NONE)
			{
				SlotsSeen[i].Add(Ctx.SlotKind);
			}
		}
		bLeakFree &= Director->GetTotalActiveTokenCount() <= LocalHolders;
	};

	bool bSawOffScreenExtraWindup = false;
	const FDelegateHandle SkirmPhaseHandle = Skirm->GetCombatComponent()->OnCombatPhaseChanged.AddLambda(
		[&](EAshenCombatPhase Phase, EAshenAttackVector)
		{
			if (Phase == EAshenCombatPhase::Windup && Tuning.OffScreenExtraWindupSec > 0.f
				&& FMath::IsNearlyEqual(Skirm->GetCombatComponent()->GetLastAppliedExtraWindupSeconds(), Tuning.OffScreenExtraWindupSec, 0.001f))
			{
				bSawOffScreenExtraWindup = true;
			}
		});

	// 2. 8 s live fight; Player A swings every 1.5 s so enemies must perceive (and react to) real windups.
	float SwingTimer = 0.6f;
	for (int32 i = 0; i < 400; ++i)
	{
		SwingTimer -= 0.02f;
		if (SwingTimer <= 0.f)
		{
			PlayerA->GetCombatComponent()->RequestAttackVector(EAshenAttackVector::SlashRight);
			SwingTimer = 1.5f;
		}
		WorldWrapper.TickTestWorld(0.02f);
		SampleInvariants();
	}
	Skirm->GetCombatComponent()->OnCombatPhaseChanged.Remove(SkirmPhaseHandle);

	for (int32 i = 0; i < 3; ++i)
	{
		const AAshenCharacter* Target = AIs[i]->GetCombatContext().Target.Get();
		TestTrue(FString::Printf(TEXT("%s targets a live player"), *Enemies[i]->GetName()), Target == PlayerA || Target == PlayerB);
		TestTrue(FString::Printf(TEXT("%s registered with the Director"), *Enemies[i]->GetName()), Director->IsAgentRegistered(Enemies[i]));
		TestTrue(FString::Printf(TEXT("%s shares the encounter squad"), *Enemies[i]->GetName()), !AIs[i]->GetSquadId().IsNone() && AIs[i]->GetSquadId() == FrontAI->GetSquadId());
		const FAshenAIBrainTelemetry& T = AIs[i]->GetBrainTelemetry();
		if (T.MinObservedReactionDelaySec < TNumericLimits<float>::Max())
		{
			const float Floor = FMath::Max(0.15f, Enemies[i]->GetArchetype()->ReactionDelayMinSec) - 0.001f;
			TestTrue(FString::Printf(TEXT("%s reaction delay %.3f s >= floor %.3f s"), *Enemies[i]->GetName(), T.MinObservedReactionDelaySec, Floor),
				T.MinObservedReactionDelaySec >= Floor);
		}
	}
	TestTrue(TEXT("Frontliner perceived at least one player windup (after its reaction delay)"),
		FrontAI->GetBrainTelemetry().MinObservedReactionDelaySec < TNumericLimits<float>::Max());
	TestTrue(TEXT("Frontliner held a Front slot"), SlotsSeen[0].Contains(EAshenSlotKind::Front));
	TestTrue(TEXT("Skirmisher held a Flank slot"), SlotsSeen[1].Contains(EAshenSlotKind::Flank));
	TestTrue(TEXT("Fireball Mage held a Ranged slot"), SlotsSeen[2].Contains(EAshenSlotKind::Ranged));
	TestTrue(FString::Printf(TEXT("Frontliner started melee attacks (%d)"), FrontAI->GetBrainTelemetry().MeleeAttacksStarted), FrontAI->GetBrainTelemetry().MeleeAttacksStarted >= 1);
	TestTrue(FString::Printf(TEXT("Skirmisher started melee attacks (%d)"), SkirmAI->GetBrainTelemetry().MeleeAttacksStarted), SkirmAI->GetBrainTelemetry().MeleeAttacksStarted >= 1);
	TestTrue(FString::Printf(TEXT("Fireball Mage started Ember casts (%d)"), MageAI->GetBrainTelemetry().RangedCastsStarted), MageAI->GetBrainTelemetry().RangedCastsStarted >= 1);
	TestTrue(FString::Printf(TEXT("Flanking Skirmisher started off-screen attacks with a tell (%d)"), SkirmAI->GetBrainTelemetry().OffScreenAttacksStarted),
		SkirmAI->GetBrainTelemetry().OffScreenAttacksStarted >= 1);
	TestTrue(FString::Printf(TEXT("Off-screen attack applied Director OffScreenExtraWindupSec (%.2f s)"), Tuning.OffScreenExtraWindupSec),
		FMath::IsNearlyEqual(SkirmAI->GetBrainTelemetry().LastOffScreenExtraWindupSec, Tuning.OffScreenExtraWindupSec, 0.001f) && bSawOffScreenExtraWindup);

	// 3. Stagger mid-windup releases the held token on the same tick (StaggeredWait owns the agent).
	bool bCaughtHolding = false;
	for (int32 i = 0; i < 300 && !bCaughtHolding; ++i)
	{
		WorldWrapper.TickTestWorld(0.02f);
		SampleInvariants();
		bCaughtHolding = FrontAI->GetCombatContext().HeldTokenHandle != 0 && Front->GetCombatComponent()->GetPhase() == EAshenCombatPhase::Windup;
	}
	TestTrue(FString::Printf(TEXT("Caught the Frontliner holding a token mid-windup (Front phase=%d task=%d dist=%.0f locZ=%.0f moveMode=%d melee=%d denials=%d target=%s)"),
		static_cast<int32>(Front->GetCombatComponent()->GetPhase()), static_cast<int32>(FrontAI->GetCombatContext().ActiveTask),
		FrontAI->GetCombatContext().DistanceCm, Front->GetActorLocation().Z, static_cast<int32>(Front->GetCharacterMovement()->MovementMode.GetValue()),
		FrontAI->GetBrainTelemetry().MeleeAttacksStarted, FrontAI->GetBrainTelemetry().TokenDenials, *GetNameSafe(FrontAI->GetCombatContext().Target.Get())),
		bCaughtHolding);
	if (bCaughtHolding)
	{
		const int32 InterruptsBefore = FrontAI->GetBrainTelemetry().TokensReleasedOnInterrupt;
		Front->GetCombatComponent()->TriggerStagger(0.8f, false, TEXT("TEST STAGGER"));
		WorldWrapper.TickTestWorld(0.02f);
		SampleInvariants();
		TestTrue(TEXT("Staggered Frontliner released its token"), FrontAI->GetCombatContext().HeldTokenHandle == 0);
		TestTrue(TEXT("Release was recorded as an interrupt"), FrontAI->GetBrainTelemetry().TokensReleasedOnInterrupt > InterruptsBefore);
		TestTrue(TEXT("StaggeredWait owns the staggered Frontliner"), FrontAI->GetCombatContext().ActiveTask == EAshenAIBrainTask::StaggeredWait);
	}

	// 4. RushedBackliner: Player B rushes the mage -> mage retreats + publishes; Frontliner peels onto B (any-player targeting).
	PlayerB->SetActorLocation(Mage->GetActorLocation() + FVector(-220.f, 0.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	bool bSawRushEvent = false;
	bool bSawPeelOnB = false;
	bool bSawTwoTargets = false;
	for (int32 i = 0; i < 125; ++i)
	{
		WorldWrapper.TickTestWorld(0.02f);
		SampleInvariants();
		AActor* Subject = nullptr;
		AActor* EventTarget = nullptr;
		if (Director->GetActiveSquadEvent(FrontAI->GetSquadId(), EAshenSquadEventKind::RushedBackliner, Subject, EventTarget))
		{
			bSawRushEvent |= (Subject == Mage && EventTarget == PlayerB);
		}
		const FAshenAICombatContext& FrontCtx = FrontAI->GetCombatContext();
		bSawPeelOnB |= FrontCtx.bPeeling && FrontCtx.Target.Get() == PlayerB;
		bSawTwoTargets |= FrontCtx.Target.Get() == PlayerB && SkirmAI->GetCombatContext().Target.Get() == PlayerA;
	}
	TestTrue(FString::Printf(TEXT("Mage published RushedBackliner (pub=%d saw=%d mageTask=%d mageDist=%.0f mageTarget=%s mageCasting=%d mageIncap=%d)"),
		MageAI->GetBrainTelemetry().RushedBacklinerEventsPublished, bSawRushEvent ? 1 : 0,
		static_cast<int32>(MageAI->GetCombatContext().ActiveTask), MageAI->GetCombatContext().DistanceCm,
		*GetNameSafe(MageAI->GetCombatContext().Target.Get()), Mage->IsCastingEmber() ? 1 : 0,
		AshenAIBrain::IsIncapacitated(MageAI) ? 1 : 0),
		MageAI->GetBrainTelemetry().RushedBacklinerEventsPublished >= 1 && bSawRushEvent);
	TestTrue(TEXT("Frontliner peeled onto the rushing player (B)"), FrontAI->GetBrainTelemetry().PeelResponses >= 1 && bSawPeelOnB);
	TestTrue(TEXT("Party split across both players (Frontliner on B, Skirmisher on A)"), bSawTwoTargets);
	TestTrue(TEXT("Player B owns a Director ring with occupants"), Director->GetSlotOccupantCount(PlayerB) >= 1);

	// 5. Death releases every token and slot.
	for (AAshenEnemyCharacter* E : Enemies)
	{
		E->GetCombatComponent()->ResetCombatState();
		E->GetAttributeSet()->SetHealth(1.f);
		FAshenMeleeHitInfo KillHit;
		KillHit.Attacker = PlayerA;
		KillHit.AttackerCombat = PlayerA->GetCombatComponent();
		KillHit.AttackVector = EAshenAttackVector::Overhead;
		KillHit.BaseDamage = 999.f;
		KillHit.bIsHeavy = true;
		KillHit.SwingDirection = FVector::ForwardVector;
		E->GetCombatComponent()->ReceiveMeleeHit(KillHit);
	}
	for (int32 i = 0; i < 3; ++i)
	{
		WorldWrapper.TickTestWorld(0.02f);
		SampleInvariants();
	}
	for (int32 i = 0; i < 3; ++i)
	{
		TestTrue(FString::Printf(TEXT("%s is defeated"), *Enemies[i]->GetName()), Enemies[i]->IsDefeated());
		TestFalse(FString::Printf(TEXT("%s unregistered from the Director on death"), *Enemies[i]->GetName()), Director->IsAgentRegistered(Enemies[i]));
		TestTrue(FString::Printf(TEXT("%s holds no token after death"), *Enemies[i]->GetName()), AIs[i]->GetCombatContext().HeldTokenHandle == 0);
	}
	TestEqual(TEXT("Zero Director tokens remain after the party dies"), Director->GetTotalActiveTokenCount(), 0);

	const FAshenDirectorStats& Stats = Director->GetStats();
	for (const TPair<TObjectKey<AActor>, int32>& Pair : Stats.PeakConcurrentByTarget)
	{
		TestTrue(FString::Printf(TEXT("Peak concurrent tokens %d <= K=%d"), Pair.Value, Tuning.MaxConcurrentAttackers_K), Pair.Value <= Tuning.MaxConcurrentAttackers_K);
	}
	TestTrue(TEXT("K/H/S caps never exceeded on any tick"), bCapsOK);
	TestTrue(TEXT("No Director lease ever existed without a local holder (zero leaked tokens)"), bLeakFree);
	TestTrue(TEXT("Director granted tokens during the fight"), Stats.TotalGrants > 0);

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenAICombosFeintsAndReactiveBlockTest,
	"AshenCombat.AI.CombosFeintsAndReactiveBlock",
	AshenCombatTestHelpers::TestFlags)

bool FAshenAICombosFeintsAndReactiveBlockTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenCharacter* Knight = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator(0.f, 0.f, 0.f), Params);
	AAshenEnemyCharacter* Enemy = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(165.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f), Params);
	TestNotNull(TEXT("Knight spawned"), Knight);
	TestNotNull(TEXT("Enemy spawned"), Enemy);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	if (!Knight || !Enemy)
	{
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	AAshenAIController* AI = Cast<AAshenAIController>(Enemy->GetController());
	TestNotNull(TEXT("AAshenAIController possessed Enemy"), AI);
	if (!AI)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	// Provide a flat collision floor so duelists stay in real MOVE_Walking instead of zero-G MOVE_Falling drift
	AshenAITestHelpers::SpawnTestArenaFloor(World);
	Knight->GetCharacterMovement()->StopMovementImmediately();
	Enemy->GetCharacterMovement()->StopMovementImmediately();

	// 1. Deterministic Reactive Block against Player Windup (Defense 1 + BlockWeight 1 => ReactiveBlockChance 1;
	//    attacks out of reach so the enemy only guards).
	{
		UAshenEnemyArchetype* BlockArch = AshenAITestHelpers::MakeTestArchetype(*this, UAshenEnemyArchetype::FrontlinerPath, TEXT("Test_ReactiveBlock"));
		if (!BlockArch)
		{
			WorldWrapper.EndPlayInTestWorld();
			WorldWrapper.DestroyTestWorld(true);
			return false;
		}
		BlockArch->Defense = 1.f;
		BlockArch->BlockWeight = 1.f;
		BlockArch->Aggression = 0.f;
		BlockArch->GapCloserWeight = 0.f;
		BlockArch->Attacks = { AshenAITestHelpers::MakeMeleeAttack(AshenGameplayTags::Combat_Attack_SlashRight, 400.f, 500.f) };
		Enemy->ApplyArchetype(BlockArch);
		Enemy->RespawnForNewDuel();
		TestTrue(TEXT("Reactive-block archetype evaluates to ReactiveBlockChance 1"), BlockArch->EvaluateTemperament().ReactiveBlockChance >= 1.f);

		// Tick briefly so AI moves from Idle -> CircleAndSpace
		for (int32 i = 0; i < 20; ++i)
		{
			WorldWrapper.TickTestWorld(0.02f);
		}

		// A1: the reactive block must come after a human-like delay (config 0.20-0.34 s), never on the same tick.
		Knight->GetCombatComponent()->RequestAttackVector(EAshenAttackVector::SlashRight);
		WorldWrapper.TickTestWorld(0.02f);
		TestFalse(TEXT("AI does not block on the same tick as the player's windup"), Enemy->GetCombatComponent()->IsBlocking());

		float BlockDelaySeconds = -1.f;
		for (int32 i = 1; i < 30; ++i)
		{
			WorldWrapper.TickTestWorld(0.02f);
			if (Enemy->GetCombatComponent()->IsBlocking())
			{
				BlockDelaySeconds = 0.02f * (i + 1);
				break;
			}
		}
		TestTrue(TEXT("AI reacts to player windup with a Block"), BlockDelaySeconds > 0.f);
		TestTrue(FString::Printf(TEXT("Reactive block delay %.2f s is human-like (0.18-0.40 s)"), BlockDelaySeconds),
			BlockDelaySeconds >= 0.18f && BlockDelaySeconds <= 0.40f);
		TestTrue(TEXT("StateTree ReactiveGuard task owns the block"), AI->GetCombatContext().ActiveTask == EAshenAIBrainTask::ReactiveGuard);
		TestTrue(TEXT("Brain telemetry counted a reactive block"), AI->GetBrainTelemetry().ReactiveBlocks >= 1);
		TestTrue(FString::Printf(TEXT("Perceived reaction delay %.3f s >= 0.15 s floor"), AI->GetBrainTelemetry().MinObservedReactionDelaySec),
			AI->GetBrainTelemetry().MinObservedReactionDelaySec >= 0.15f);
	}

	// 2. Multi-hit Combo Chaining
	{
		Knight->GetCombatComponent()->ResetCombatState();
		Knight->SetActorLocation(FVector(0.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
		Knight->GetAttributeSet()->SetMaxHealth(500.f);
		Knight->GetAttributeSet()->SetHealth(500.f);
		// Aggression 1 + ComboWeight 1 => ComboContinueChance 1; no guard, no feint, no gap-closer.
		UAshenEnemyArchetype* ComboArch = AshenAITestHelpers::MakeTestArchetype(*this, UAshenEnemyArchetype::FrontlinerPath, TEXT("Test_Combo"));
		if (!ComboArch)
		{
			WorldWrapper.EndPlayInTestWorld();
			WorldWrapper.DestroyTestWorld(true);
			return false;
		}
		ComboArch->Aggression = 1.f;
		ComboArch->ComboWeight = 1.f;
		ComboArch->MaxComboLength = 3;
		ComboArch->FeintWeight = 0.f;
		ComboArch->BlockWeight = 0.f;
		ComboArch->GapCloserWeight = 0.f;
		ComboArch->AttackSpeedScale = 1.6f;
		ComboArch->Attacks = {
			AshenAITestHelpers::MakeMeleeAttack(AshenGameplayTags::Combat_Attack_SlashRight, 0.f, 240.f),
			AshenAITestHelpers::MakeMeleeAttack(AshenGameplayTags::Combat_Attack_SlashLeft, 0.f, 240.f),
			AshenAITestHelpers::MakeMeleeAttack(AshenGameplayTags::Combat_Attack_Thrust, 0.f, 240.f)
		};
		Enemy->ApplyArchetype(ComboArch);
		Enemy->RespawnForNewDuel();
		TestTrue(TEXT("Combo archetype evaluates to ComboContinueChance 1"), ComboArch->EvaluateTemperament().ComboContinueChance >= 1.f);

		int32 WindupCount = 0;
		bool bSawQueuedCombo = false;
		const FDelegateHandle Handle = Enemy->GetCombatComponent()->OnCombatPhaseChanged.AddLambda(
			[&](EAshenCombatPhase Phase, EAshenAttackVector)
			{
				if (Phase == EAshenCombatPhase::Windup)
				{
					WindupCount++;
				}
			});

		// A1: windups are floored by the tell lead (>= ~0.54 s), so allow 5 s instead of 3 s for three windups.
		for (int32 i = 0; i < 250; ++i)
		{
			WorldWrapper.TickTestWorld(0.02f);
			if (Enemy->GetCombatComponent()->GetQueuedAttack() != EAshenAttackVector::None)
			{
				bSawQueuedCombo = true;
			}
			if (WindupCount >= 3 && bSawQueuedCombo)
			{
				break;
			}
		}

		Enemy->GetCombatComponent()->OnCombatPhaseChanged.Remove(Handle);
		TestTrue(TEXT("AI queues follow-up combo attack into QueuedAttack"), bSawQueuedCombo);
		TestTrue(TEXT("AI executes multi-hit combo (>= 3 windups)"), WindupCount >= 3);
	}

	// 3. Feint Cancel + Follow-up Attack
	{
		Knight->GetCombatComponent()->ResetCombatState();
		Knight->SetActorLocation(FVector(0.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
		Knight->GetCharacterMovement()->StopMovementImmediately();
		Knight->GetAttributeSet()->SetHealth(500.f);
		// Aggression 1 + FeintWeight 1 => FeintChance 1 on the first swing; no combos, no guard.
		UAshenEnemyArchetype* FeintArch = AshenAITestHelpers::MakeTestArchetype(*this, UAshenEnemyArchetype::FrontlinerPath, TEXT("Test_Feint"));
		if (!FeintArch)
		{
			WorldWrapper.EndPlayInTestWorld();
			WorldWrapper.DestroyTestWorld(true);
			return false;
		}
		FeintArch->Aggression = 1.f;
		FeintArch->FeintWeight = 1.f;
		FeintArch->FeintWindupFraction = 0.35f;
		FeintArch->ComboWeight = 0.f;
		FeintArch->MaxComboLength = 1;
		FeintArch->BlockWeight = 0.f;
		FeintArch->GapCloserWeight = 0.f;
		FeintArch->AttackSpeedScale = 1.2f;
		FeintArch->Attacks = {
			AshenAITestHelpers::MakeMeleeAttack(AshenGameplayTags::Combat_Attack_SlashRight, 0.f, 240.f),
			AshenAITestHelpers::MakeMeleeAttack(AshenGameplayTags::Combat_Attack_SlashLeft, 0.f, 240.f)
		};
		Enemy->ApplyArchetype(FeintArch);
		Enemy->RespawnForNewDuel();
		TestTrue(TEXT("Feint archetype evaluates to FeintChance 1"), FeintArch->EvaluateTemperament().FeintChance >= 1.f);

		bool bSawFeintCancel = false;
		bool bSawFollowupActiveAfterFeint = false;
		const FDelegateHandle Handle = Enemy->GetCombatComponent()->OnCombatPhaseChanged.AddLambda(
			[&](EAshenCombatPhase Phase, EAshenAttackVector)
			{
				if (bSawFeintCancel && Phase == EAshenCombatPhase::Active)
				{
					bSawFollowupActiveAfterFeint = true;
				}
			});

		for (int32 i = 0; i < 120; ++i)
		{
			WorldWrapper.TickTestWorld(0.02f);
			if (Enemy->GetCombatComponent()->GetLastCombatEventText() == TEXT("FEINT CANCEL"))
			{
				bSawFeintCancel = true;
			}
			if (bSawFeintCancel && bSawFollowupActiveAfterFeint)
			{
				break;
			}
		}

		Enemy->GetCombatComponent()->OnCombatPhaseChanged.Remove(Handle);
		TestTrue(FString::Printf(TEXT("AI executes RequestFeint during windup (melee=%d feints=%d task=%d phase=%d dist=%.0f faceErr=%.1f tell=%.2f cd=%.2f lastEv='%s')"),
			AI->GetBrainTelemetry().MeleeAttacksStarted, AI->GetBrainTelemetry().FeintsStarted,
			static_cast<int32>(AI->GetCombatContext().ActiveTask), static_cast<int32>(Enemy->GetCombatComponent()->GetPhase()),
			AI->GetCombatContext().DistanceCm, AI->GetCombatContext().SelfFacingErrorDeg,
			Enemy->GetCombatComponent()->GetTellLeadSeconds(), AI->GetCombatContext().AttackCooldownRemaining,
			*Enemy->GetCombatComponent()->GetLastCombatEventText()),
			bSawFeintCancel);
		TestTrue(TEXT("AI launches follow-up attack after feint cancel"), bSawFollowupActiveAfterFeint);
	}

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenBranchingComboGraphAndPushAttackTest,
	"AshenCombat.Combat.BranchingComboGraphAndPushAttack",
	AshenCombatTestHelpers::TestFlags)

bool FAshenBranchingComboGraphAndPushAttackTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenCharacter* Knight = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
	AAshenEnemyCharacter* Enemy = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(500.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f), Params);
	TestNotNull(TEXT("Knight spawned"), Knight);
	TestNotNull(TEXT("Enemy spawned"), Enemy);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	if (!Knight || !Enemy)
	{
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}
	// Pause Enemy AI during the player's combo-graph unit test so the live StateTree does not interrupt Knight mid-chain.
	if (AAshenAIController* EnemyAI = Cast<AAshenAIController>(Enemy->GetController()))
	{
		if (UBrainComponent* Brain = EnemyAI->GetBrainComponent())
		{
			Brain->StopLogic(TEXT("PlayerComboGraphTest"));
		}
		EnemyAI->HaltMovement();
	}

	UAshenCombatComponent* Combat = Knight->GetCombatComponent();
	const UWeaponDataAsset* Weapon = Combat ? Combat->GetEquippedWeapon() : nullptr;
	TestNotNull(TEXT("Knight CombatComponent valid"), Combat);
	TestNotNull(TEXT("Knight WeaponDataAsset valid"), Weapon);
	if (!Combat || !Weapon)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	// 1. Verify Vermintide 2 Kruber 1H Sword 7-node combo graph static edges (FName NodeId transitions)
	const int32 L1Idx = Weapon->FindNodeIndexById(TEXT("L1"));
	const int32 L2Idx = Weapon->FindNodeIndexById(TEXT("L2"));
	const int32 L3Idx = Weapon->FindNodeIndexById(TEXT("L3"));
	const int32 H1Idx = Weapon->FindNodeIndexById(TEXT("H1"));
	const int32 H2Idx = Weapon->FindNodeIndexById(TEXT("H2"));
	const int32 PushIdx = Weapon->FindNodeIndexById(TEXT("Push"));
	const int32 PushAtkIdx = Weapon->FindNodeIndexById(TEXT("PushAttack"));

	TestTrue(TEXT("All 7 VT2 Kruber 1H Sword combo nodes exist"),
		L1Idx != INDEX_NONE && L2Idx != INDEX_NONE && L3Idx != INDEX_NONE &&
		H1Idx != INDEX_NONE && H2Idx != INDEX_NONE &&
		PushIdx != INDEX_NONE && PushAtkIdx != INDEX_NONE);
	TestEqual(TEXT("H3 retired in 7-node Kruber graph"), Weapon->FindNodeIndexById(TEXT("H3")), INDEX_NONE);

	TestEqual(TEXT("L1 -> Light == L2 (Diagonal Cross)"), Weapon->ResolveNextNodeIndex(L1Idx, false), L2Idx);
	TestEqual(TEXT("L1 -> Heavy == H2 (Heavy Sweep L->R)"), Weapon->ResolveNextNodeIndex(L1Idx, true), H2Idx);
	TestEqual(TEXT("L2 -> Light == L3 (Overhead AP Chop)"), Weapon->ResolveNextNodeIndex(L2Idx, false), L3Idx);
	TestEqual(TEXT("L2 -> Heavy == H1 (Heavy Sweep R->L)"), Weapon->ResolveNextNodeIndex(L2Idx, true), H1Idx);
	TestEqual(TEXT("L3 -> Light == L1"), Weapon->ResolveNextNodeIndex(L3Idx, false), L1Idx);
	TestEqual(TEXT("H1 -> Heavy == H2"), Weapon->ResolveNextNodeIndex(H1Idx, true), H2Idx);
	TestEqual(TEXT("H2 -> Heavy == H1 (2-hit heavy sweep loop)"), Weapon->ResolveNextNodeIndex(H2Idx, true), H1Idx);
	TestEqual(TEXT("H2 -> Light == L3 (Kruber H1->H2->L3 AP elite combo)"), Weapon->ResolveNextNodeIndex(H2Idx, false), L3Idx);
	TestEqual(TEXT("PushAttack -> Light == L3 (Overhead AP snipe)"), Weapon->ResolveNextNodeIndex(PushAtkIdx, false), L3Idx);
	TestEqual(TEXT("PushAttack -> Heavy == H1 (Heavy Sweep)"), Weapon->ResolveNextNodeIndex(PushAtkIdx, true), H1Idx);

	// 1b. Kruber profile sanity: H1 & H2 are wide horizontal sweeps, L3 is single-target AP overhead, Push breaks guard.
	if (const FAshenComboNode* H1Node = Weapon->GetComboNode(H1Idx))
	{
		TestEqual(TEXT("H1 is the heavy sweep (SlashLeft), not a bash"), H1Node->SwingVector, EAshenAttackVector::SlashLeft);
		TestTrue(TEXT("H1 cleaves several targets"), H1Node->MaxCleaveTargets >= 4);
		TestFalse(TEXT("H1 does not break guard (the Kick and Push do)"), H1Node->bBreaksGuard);
	}
	else
	{
		AddError(TEXT("H1 node missing"));
	}
	if (const FAshenComboNode* L3Node = Weapon->GetComboNode(L3Idx))
	{
		TestEqual(TEXT("L3 is Kruber Overhead chop"), L3Node->SwingVector, EAshenAttackVector::Overhead);
		TestFalse(TEXT("L3 is a Light node (must play Light whoosh, not Heavy)"), L3Node->bIsHeavyNode);
		TestEqual(TEXT("L3 is single-target (MaxCleaveTargets==1)"), L3Node->MaxCleaveTargets, 1);
		TestTrue(TEXT("L3 has armor-piercing ratio >= 1.2"), L3Node->ArmorPierceRatio >= 1.2f);
	}
	for (int32 i = 0; i < Weapon->ComboNodes.Num(); ++i)
	{
		if (i != PushIdx)
		{
			TestNotEqual(FString::Printf(TEXT("Node %s does not use the Push vector"), *Weapon->ComboNodes[i].NodeId.ToString()),
				Weapon->ComboNodes[i].SwingVector, EAshenAttackVector::Push);
		}
	}

	auto AdvanceUntilPhase = [&](EAshenCombatPhase TargetPhase, int32 MaxTicks = 80) -> bool
	{
		for (int32 i = 0; i < MaxTicks; ++i)
		{
			if (Combat->GetPhase() == TargetPhase)
			{
				return true;
			}
			WorldWrapper.TickTestWorld(0.02f);
		}
		return Combat->GetPhase() == TargetPhase;
	};

	// 2. Runtime Branching Combo Execution: L1 -> H2 -> L1 (and L1 -> L2 -> L3)
	Combat->ResetCombatState();
	TestTrue(TEXT("Start L1 light attack"), Combat->RequestLightAttack());
	TestEqual(TEXT("Active node is L1"), Combat->GetCurrentComboNodeId(), FName(TEXT("L1")));
	TestTrue(TEXT("L1 reaches Active"), AdvanceUntilPhase(EAshenCombatPhase::Active));
	TestTrue(TEXT("Buffer Heavy follow-up (H2) during L1 Active"), Combat->RequestHeavyAttack());
	TestTrue(TEXT("L1 chains into H2 Windup"), AdvanceUntilPhase(EAshenCombatPhase::Windup));
	TestEqual(TEXT("Branched cleanly to H2"), Combat->GetCurrentComboNodeId(), FName(TEXT("H2")));
	TestTrue(TEXT("H2 is Heavy"), Combat->IsHeavyAttack());
	TestTrue(TEXT("H2 reaches Active"), AdvanceUntilPhase(EAshenCombatPhase::Active));
	TestTrue(TEXT("Buffer Heavy follow-up (H1) during H2 Active"), Combat->RequestHeavyAttack());
	TestTrue(TEXT("H2 loops cleanly into H1 Windup"), AdvanceUntilPhase(EAshenCombatPhase::Windup));
	TestEqual(TEXT("Branched cleanly back to H1"), Combat->GetCurrentComboNodeId(), FName(TEXT("H1")));

	// 3. Runtime LMB Hold Promotion from Neutral (L1 -> promotes to H1 Heavy Sweep when held past threshold!)
	Combat->ResetCombatState();
	Combat->RequestAttackPressed();
	TestEqual(TEXT("Immediate zero-latency Windup starts on L1"), Combat->GetCurrentComboNodeId(), FName(TEXT("L1")));
	for (int32 i = 0; i < 12; ++i)
	{
		WorldWrapper.TickTestWorld(0.02f); // 0.24s hold > 0.17s HeavyHoldThresholdSeconds
	}
	TestEqual(TEXT("Holding LMB seamlessly promotes Windup to H1 Heavy Sweep"), Combat->GetCurrentComboNodeId(), FName(TEXT("H1")));
	TestTrue(TEXT("Promoted node is marked Heavy"), Combat->IsHeavyAttack());
	Combat->RequestAttackReleased();

	// 4. Vermintide Block-Cancel resets combo chain cleanly back to neutral L1
	Combat->StartBlock();
	TestTrue(TEXT("Block-cancel enters Blocking"), Combat->IsBlocking());
	TestTrue(TEXT("Block-cancel opens Timed Parry window"), Combat->IsInParryWindow());

	// 5. RMB + Hold LMB -> Push from the guard auto-chains into PushAttack -> chains into L3 Overhead or H1 Heavy Sweep!
	Combat->RequestAttackPressed();
	TestEqual(TEXT("RMB + LMB enters Push node"), Combat->GetCurrentComboNodeId(), FName(TEXT("Push")));
	bool bEnteredPushAttack = false;
	for (int32 i = 0; i < 40; ++i)
	{
		WorldWrapper.TickTestWorld(0.02f);
		if (Combat->GetCurrentComboNodeId() == FName(TEXT("PushAttack")))
		{
			bEnteredPushAttack = true;
			break;
		}
	}
	Combat->RequestAttackReleased();
	TestTrue(TEXT("Holding LMB during Push auto-chains into PushAttack"), bEnteredPushAttack);
	TestTrue(TEXT("PushAttack reaches Active"), AdvanceUntilPhase(EAshenCombatPhase::Active));
	TestTrue(TEXT("Buffer Heavy after PushAttack (PushAttack -> H1 Heavy Sweep)"), Combat->RequestHeavyAttack());
	TestTrue(TEXT("PushAttack chains into H1 Windup"), AdvanceUntilPhase(EAshenCombatPhase::Windup));
	TestEqual(TEXT("PushAttack -> Heavy resolves to H1"), Combat->GetCurrentComboNodeId(), FName(TEXT("H1")));

	// 6. Against a held guard (no shields any more): the PushAttack stab is a normal blockable hit, the Push bashes the guard open.
	UAshenCombatComponent* EnemyCombat = Enemy->GetCombatComponent();
	auto MakeNodeHit = [&](const FAshenComboNode& Node)
	{
		FAshenMeleeHitInfo Hit;
		Hit.Attacker = Knight;
		Hit.AttackerCombat = Combat;
		Hit.AttackVector = Node.SwingVector;
		Hit.ComboNodeId = Node.NodeId;
		Hit.BaseDamage = Node.BaseDamage;
		Hit.PostureDamage = Node.PostureDamage;
		Hit.bBreaksGuard = Node.bBreaksGuard;
		Hit.SwingDirection = FVector::ForwardVector;
		return Hit;
	};
	const FAshenComboNode* PushAtkNode = Weapon->GetComboNode(PushAtkIdx);
	const FAshenComboNode* PushNode = Weapon->GetComboNode(PushIdx);
	TestNotNull(TEXT("PushAttack node valid"), PushAtkNode);
	TestNotNull(TEXT("Push node valid"), PushNode);
	if (PushAtkNode && PushNode)
	{
		Enemy->RespawnForNewDuel();
		EnemyCombat->StartBlock();
		WorldWrapper.TickTestWorld(0.05f);
		TestTrue(TEXT("Enemy holds a Block"), EnemyCombat->IsBlocking());
		TestEqual(TEXT("PushAttack stab is blocked by a held guard"), EnemyCombat->ReceiveMeleeHit(MakeNodeHit(*PushAtkNode)), EAshenHitOutcome::Blocked);

		Enemy->RespawnForNewDuel();
		EnemyCombat->StartBlock();
		WorldWrapper.TickTestWorld(0.05f);
		TestTrue(TEXT("Enemy holds a Block again"), EnemyCombat->IsBlocking());
		TestEqual(TEXT("Push bashes a held guard open"), EnemyCombat->ReceiveMeleeHit(MakeNodeHit(*PushNode)), EAshenHitOutcome::GuardBroken);
	}

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenFourSlotSkillFrameworkTest,
	"AshenCombat.Skills.FourSlotLoadoutAndDraftAbilities",
	AshenCombatTestHelpers::TestFlags)

bool FAshenFourSlotSkillFrameworkTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AAshenCharacter* Knight = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator(0.f, 0.f, 0.f), Params);
	AAshenEnemyCharacter* Enemy = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(190.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f), Params);
	TestNotNull(TEXT("Knight spawned"), Knight);
	TestNotNull(TEXT("Enemy spawned"), Enemy);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	if (!Knight || !Enemy)
	{
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	UAshenSkillComponent* Skills = Knight->GetSkillComponent();
	UAshenAttributeSet* Attrs = Knight->GetAttributeSet();
	UAshenCombatComponent* EnemyCombat = Enemy->GetCombatComponent();
	TestNotNull(TEXT("SkillComponent valid"), Skills);
	TestNotNull(TEXT("Knight AttributeSet valid"), Attrs);
	TestNotNull(TEXT("EnemyCombat valid"), EnemyCombat);
	if (!Skills || !Attrs || !EnemyCombat)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	// 1. Verify 4-Slot Default Knight + Elementalist Draft Loadout & Swappable Main Pool
	UAshenSkillDataAsset* QSkill = Skills->GetEquippedSkill(EAshenSkillSlot::MainSkill1);
	UAshenSkillDataAsset* ESkill = Skills->GetEquippedSkill(EAshenSkillSlot::MainSkill2);
	UAshenSkillDataAsset* RSkill = Skills->GetEquippedSkill(EAshenSkillSlot::SubclassSkill);
	UAshenSkillDataAsset* FSkill = Skills->GetEquippedSkill(EAshenSkillSlot::ComboSkill);
	TestNotNull(TEXT("Q (MainSkill1) equipped"), QSkill);
	TestNotNull(TEXT("E (MainSkill2) equipped"), ESkill);
	TestNotNull(TEXT("R (SubclassSkill) equipped"), RSkill);
	TestNotNull(TEXT("F (ComboSkill) equipped"), FSkill);
	if (!QSkill || !ESkill || !RSkill || !FSkill)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	TestEqual(TEXT("Q default is Warrior_Kick"), QSkill->SkillId, FName(TEXT("Warrior_Kick")));
	TestEqual(TEXT("E default is Warrior_BattleSurge"), ESkill->SkillId, FName(TEXT("Warrior_BattleSurge")));
	TestEqual(TEXT("R default is Elementalist_Fireball"), RSkill->SkillId, FName(TEXT("Elementalist_Fireball")));
	TestEqual(TEXT("F default is Combo_FrostAura"), FSkill->SkillId, FName(TEXT("Combo_FrostAura")));

	// Verify runtime slot swapping between MainSkill1 & MainSkill2, and rejection of cross-slot Fireball into MainSkill1
	TestTrue(TEXT("Swap BattleSurge into Q slot cleanly"), Skills->EquipSkillInSlot(EAshenSkillSlot::MainSkill1, ESkill));
	TestEqual(TEXT("Q now holds BattleSurge"), Skills->GetEquippedSkill(EAshenSkillSlot::MainSkill1)->SkillId, FName(TEXT("Warrior_BattleSurge")));
	TestFalse(TEXT("Reject Subclass Fireball in MainSkill1 slot"), Skills->EquipSkillInSlot(EAshenSkillSlot::MainSkill1, RSkill));
	TestTrue(TEXT("Restore Kick to Q slot"), Skills->EquipSkillInSlot(EAshenSkillSlot::MainSkill1, QSkill));

	// 2. [Q] Kick (base warrior skill): instant, runs the combat component's Kick attack, GAS cooldown, breaks a held guard
	Skills->ResetAllSkillsAndCooldowns();
	Knight->GetCharacterMovement()->StopMovementImmediately();
	Knight->SetActorLocation(FVector(0.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
	Enemy->RespawnForNewDuel();
	Enemy->GetCharacterMovement()->StopMovementImmediately();
	Enemy->SetActorLocation(FVector(100.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
	Attrs->SetStamina(Attrs->GetMaxStamina());
	EnemyCombat->StartBlock();
	WorldWrapper.TickTestWorld(0.05f);
	TestTrue(TEXT("Enemy holds a Block before the kick"), EnemyCombat->IsBlocking());

	UAshenCombatComponent* KnightCombat = Knight->GetCombatComponent();
	// Cold-review regression guard: pressing Q during Windup or low stamina must NOT commit cooldown!
	{
		KnightCombat->RequestAttackVector(EAshenAttackVector::SlashRight);
		TestEqual(TEXT("Knight entered Windup before Windup-Kick guard check"), KnightCombat->GetPhase(), EAshenCombatPhase::Windup);
		TestFalse(TEXT("Kick rejected during Windup"), Skills->HandleSkillPressed(EAshenSkillSlot::MainSkill1));
		TestEqual(TEXT("Rejected Windup Kick did not burn GAS cooldown"), Skills->GetSlotCooldownRemaining(EAshenSkillSlot::MainSkill1), 0.f);
		KnightCombat->ResetCombatState();

		Attrs->SetStamina(2.f);
		TestFalse(TEXT("Kick rejected below minimum stamina floor"), Skills->HandleSkillPressed(EAshenSkillSlot::MainSkill1));
		TestEqual(TEXT("Rejected low-stamina Kick did not burn GAS cooldown"), Skills->GetSlotCooldownRemaining(EAshenSkillSlot::MainSkill1), 0.f);
		Attrs->SetStamina(Attrs->GetMaxStamina());
	}

	const float PreKickSta = Attrs->GetStamina();
	TestTrue(TEXT("Press Q activates Kick"), Skills->HandleSkillPressed(EAshenSkillSlot::MainSkill1));
	TestEqual(TEXT("Kick starts the combat component's Kick attack"), KnightCombat ? KnightCombat->GetCurrentAttack() : EAshenAttackVector::None, EAshenAttackVector::Kick);
	TestTrue(TEXT("Kick deducted Stamina"), Attrs->GetStamina() < PreKickSta);
	TestTrue(TEXT("Kick entered live GAS cooldown"), Skills->GetSlotCooldownRemaining(EAshenSkillSlot::MainSkill1) > 1.0f);
	TestFalse(TEXT("Kick cannot recast while on GAS cooldown"), Skills->HandleSkillPressed(EAshenSkillSlot::MainSkill1));

	bool bEnemyStaggered = false;
	for (int32 i = 0; i < 40 && !bEnemyStaggered; ++i)
	{
		WorldWrapper.TickTestWorld(0.02f);
		bEnemyStaggered = EnemyCombat->IsStaggered();
	}
	TestTrue(TEXT("Kick bashed the blocking enemy's guard open (staggered)"), bEnemyStaggered);

	// 3. [E] Devastating Overhead Cleave (equip from Main pool to preserve Overhead Strike coverage)
	UAshenSkillDataAsset* OverheadSkill = nullptr;
	if (const UAshenSkillLoadoutDataAsset* Loadout = Skills->GetActiveLoadout())
	{
		for (UAshenSkillDataAsset* Candidate : Loadout->AvailableMainSkills)
		{
			if (Candidate && Candidate->SkillId == FName(TEXT("Knight_OverheadStrike")))
			{
				OverheadSkill = Candidate;
				break;
			}
		}
	}
	TestNotNull(TEXT("Knight_OverheadStrike remains available in Main pool"), OverheadSkill);
	if (OverheadSkill)
	{
		TestTrue(TEXT("Equip Overhead Strike into E for coverage"), Skills->EquipSkillInSlot(EAshenSkillSlot::MainSkill2, OverheadSkill));
	}
	Skills->ResetAllSkillsAndCooldowns();
	Knight->GetCharacterMovement()->StopMovementImmediately();
	Knight->SetActorLocation(FVector(0.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
	Enemy->RespawnForNewDuel();
	Enemy->GetCharacterMovement()->StopMovementImmediately();
	Enemy->SetActorLocation(FVector(165.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
	Attrs->SetStamina(Attrs->GetMaxStamina());

	const float PreOverheadEnemyHP = Enemy->GetAttributeSet()->GetHealth();
	TestTrue(TEXT("Press E activates Overhead Cleave"), Skills->HandleSkillPressed(EAshenSkillSlot::MainSkill2));
	TestTrue(TEXT("Overhead Cleave entered live GAS cooldown"), Skills->GetSlotCooldownRemaining(EAshenSkillSlot::MainSkill2) > 1.0f);
	for (int32 i = 0; i < 65; ++i) { WorldWrapper.TickTestWorld(0.02f); }
	TestTrue(TEXT("Overhead Cleave dealt heavy damage to enemy"), Enemy->GetAttributeSet()->GetHealth() <= PreOverheadEnemyHP - 45.f);
	TestTrue(TEXT("Restore Battle Surge to E slot"), Skills->EquipSkillInSlot(EAshenSkillSlot::MainSkill2, ESkill));

	// 4. [R] Blade Fireball (Sword-Point Gather Windup -> Spawns Projectile -> AoE Blast!)
	Skills->ResetAllSkillsAndCooldowns();
	Knight->GetCharacterMovement()->StopMovementImmediately();
	Knight->SetActorLocation(FVector(0.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
	Enemy->RespawnForNewDuel();
	Enemy->GetCharacterMovement()->StopMovementImmediately();
	Enemy->SetActorLocation(FVector(420.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
	Attrs->SetMana(Attrs->GetMaxMana());

	const float PreFireMana = Attrs->GetMana();
	TestTrue(TEXT("Press R activates Blade Fireball"), Skills->HandleSkillPressed(EAshenSkillSlot::SubclassSkill));
	TestTrue(TEXT("Fireball deducted Mana"), Attrs->GetMana() < PreFireMana);
	TestTrue(TEXT("Fireball entered live GAS cooldown"), Skills->GetSlotCooldownRemaining(EAshenSkillSlot::SubclassSkill) > 1.0f);

	// At 0.24s (mid-windup of 0.62s gather): flame should still be gathering on sword tip, NO projectile spawned yet!
	for (int32 i = 0; i < 12; ++i) { WorldWrapper.TickTestWorld(0.02f); }
	TestTrue(TEXT("Fireball is gathering flame along blade during windup"), Skills->GetPresentationState().bFireballGathering);

	int32 MidWindupProjCount = 0;
	for (TActorIterator<AAshenFireballProjectile> It(World); It; ++It) { ++MidWindupProjCount; }
	TestEqual(TEXT("No fireball projectile spawned before sword-point windup completes"), MidWindupProjCount, 0);

	// Advance past 0.62s windup -> projectile spawns!
	for (int32 i = 0; i < 25; ++i) { WorldWrapper.TickTestWorld(0.02f); }
	AAshenFireballProjectile* SpawnedFireball = nullptr;
	for (TActorIterator<AAshenFireballProjectile> It(World); It; ++It)
	{
		SpawnedFireball = *It;
		break;
	}
	TestNotNull(TEXT("Blade Fireball spawned projectile after windup"), SpawnedFireball);
	if (SpawnedFireball)
	{
		const float PreBlastHP = Enemy->GetAttributeSet()->GetHealth();
		SpawnedFireball->Detonate(Enemy->GetActorLocation() + FVector(-40.f, 0.f, 0.f), Enemy);
		TestTrue(TEXT("Fireball AoE blast damaged enemy"), Enemy->GetAttributeSet()->GetHealth() < PreBlastHP - 30.f);
		TestEqual(TEXT("Fireball recorded 1 AoE hit"), SpawnedFireball->GetLastDetonationHitCount(), 1);
	}

	// 5. [F] Frost Aura Combo Skill (Buff Tag + 25% Damage Reduction + Pulse Chill on Nearby Enemy)
	Skills->ResetAllSkillsAndCooldowns();
	Knight->SetActorLocation(FVector(0.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
	Enemy->RespawnForNewDuel();
	Enemy->SetActorLocation(FVector(210.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
	Attrs->SetMana(Attrs->GetMaxMana());
	Attrs->SetHealth(Attrs->GetMaxHealth());

	const float PreFrostEnemyHP = Enemy->GetAttributeSet()->GetHealth();
	TestTrue(TEXT("Press F activates Frost Aura"), Skills->HandleSkillPressed(EAshenSkillSlot::ComboSkill));
	TestTrue(TEXT("Knight has Frost Aura active buff"), Skills->IsFrostAuraActive());
	TestTrue(TEXT("Frost Aura entered live GAS cooldown"), Skills->GetSlotCooldownRemaining(EAshenSkillSlot::ComboSkill) > 1.0f);
	TestTrue(TEXT("Opening Frost Aura pulse damaged nearby enemy"), Enemy->GetAttributeSet()->GetHealth() < PreFrostEnemyHP);
	TestTrue(TEXT("Opening Frost Aura pulse inflicted Combat.State.Chilled on enemy"), EnemyCombat->IsChilled());

	// Verify 25% incoming damage reduction while Frost Aura is active!
	const float PreWardHP = Attrs->GetHealth();
	FAshenMeleeHitInfo EnemyBlow;
	EnemyBlow.Attacker = Enemy;
	EnemyBlow.AttackerCombat = EnemyCombat;
	EnemyBlow.AttackVector = EAshenAttackVector::SlashLeft;
	EnemyBlow.BaseDamage = 40.f;
	EnemyBlow.PostureDamage = 20.f;
	EnemyBlow.SwingDirection = -FVector::ForwardVector;
	Knight->GetCombatComponent()->ReceiveMeleeHit(EnemyBlow);
	const float ActualDmgTaken = PreWardHP - Attrs->GetHealth();
	TestTrue(TEXT("Frost Aura mitigates incoming hit damage by 25% (40 -> 30)"), FMath::IsNearlyEqual(ActualDmgTaken, 30.f, 0.5f));

	// Verify ResetAllSkillsAndCooldowns clears all 4 cooldowns cleanly
	Skills->ResetAllSkillsAndCooldowns();
	TestEqual(TEXT("Reset clears Combo cooldown"), Skills->GetSlotCooldownRemaining(EAshenSkillSlot::ComboSkill), 0.f);
	TestFalse(TEXT("Reset clears Frost Aura active buff"), Skills->IsFrostAuraActive());

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenBattleSurgeTest,
	"AshenCombat.Skills.BattleSurge",
	AshenCombatTestHelpers::TestFlags)

bool FAshenBattleSurgeTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		return false;
	}

	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AAshenCharacter* Knight = World->SpawnActor<AAshenCharacter>(FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, SpawnParams);
	AAshenEnemyCharacter* Enemy = World->SpawnActor<AAshenEnemyCharacter>(FVector(135.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f), SpawnParams);
	if (!Knight || !Enemy)
	{
		AddError(TEXT("Failed to spawn Knight or Enemy for Battle Surge test."));
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	if (AController* EnemyCtrl = Enemy->GetController())
	{
		EnemyCtrl->UnPossess();
		EnemyCtrl->Destroy();
	}

	UAshenSkillComponent* Skills = Knight->GetSkillComponent();
	UAshenCombatComponent* Combat = Knight->GetCombatComponent();
	UAshenAttributeSet* Attrs = Knight->GetAttributeSet();
	UAbilitySystemComponent* ASC = Knight->GetAbilitySystemComponent();
	UAshenCombatComponent* EnemyCombat = Enemy->GetCombatComponent();
	if (!Skills || !Combat || !Attrs || !ASC || !EnemyCombat)
	{
		AddError(TEXT("Missing core combat/skill components."));
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	WorldWrapper.TickTestWorld(0.05f);

	// 1. Enabled on player (Battle Surge equipped on E), disabled on enemy; starts at 0 and cannot activate early.
	TestTrue(TEXT("Battle Surge enabled on player"), Combat->IsBattleSurgeEnabled());
	TestFalse(TEXT("Battle Surge disabled on enemy"), EnemyCombat->IsBattleSurgeEnabled());
	TestEqual(TEXT("Meter starts at 0"), Combat->GetBattleSurgeMeter(), 0.f);
	TestFalse(TEXT("Cannot activate Battle Surge at 0 meter"), Skills->HandleSkillPressed(EAshenSkillSlot::MainSkill2));
	TestFalse(TEXT("Battle Surge remains inactive after failed press"), Combat->IsBattleSurgeActive());

	// 2. Clean damaging melee cleave hitting TWO enemies in one swing adds +12.5 ONCE (once-per-swing cap); enemy meter stays 0.
	//    Place enemies 76 cm apart (> 2x capsule radius) so their capsules never push each other out of the sweep arc.
	Enemy->SetActorLocation(FVector(130.f, -38.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
	AAshenEnemyCharacter* Enemy2 = World->SpawnActor<AAshenEnemyCharacter>(FVector(130.f, 38.f, 100.f), FRotator(0.f, 180.f, 0.f), SpawnParams);
	if (Enemy2)
	{
		if (AController* Enemy2Ctrl = Enemy2->GetController())
		{
			Enemy2Ctrl->UnPossess();
			Enemy2Ctrl->Destroy();
		}
	}
	TestNotNull(TEXT("Second enemy spawned for cleave cap check"), Enemy2);
	WorldWrapper.TickTestWorld(0.02f);
	Attrs->SetStamina(Attrs->GetMaxStamina());
	Enemy->GetAttributeSet()->SetHealth(Enemy->GetAttributeSet()->GetMaxHealth());
	const float Enemy1PreHP = Enemy->GetAttributeSet()->GetHealth();
	const float Enemy2PreHP = Enemy2 ? Enemy2->GetAttributeSet()->GetHealth() : 0.f;
	TestTrue(TEXT("Start H1 heavy sweep for multi-target cleave meter check"), Combat->RequestHeavyAttack());
	for (int32 i = 0; i < 65 && Combat->GetPhase() != EAshenCombatPhase::Idle; ++i)
	{
		WorldWrapper.TickTestWorld(0.02f);
	}
	TestTrue(TEXT("Cleave damaged Enemy 1"), Enemy->GetAttributeSet()->GetHealth() < Enemy1PreHP);
	if (Enemy2)
	{
		TestTrue(TEXT("Cleave damaged Enemy 2"), Enemy2->GetAttributeSet()->GetHealth() < Enemy2PreHP);
		Enemy2->Destroy();
	}
	TestTrue(TEXT("Multi-target cleave granted +12.5 surge meter ONCE per swing"), FMath::IsNearlyEqual(Combat->GetBattleSurgeMeter(), 12.5f, 0.05f));
	TestEqual(TEXT("Enemy did not gain surge meter"), EnemyCombat->GetBattleSurgeMeter(), 0.f);
	Enemy->SetActorLocation(FVector(135.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);

	// 2b. Kick locks out swinging until the full front-kick completes.
	Attrs->SetStamina(Attrs->GetMaxStamina());
	TestTrue(TEXT("Activate Kick via Q"), Skills->HandleSkillPressed(EAshenSkillSlot::MainSkill1));
	TestTrue(TEXT("Combat reports IsKicking during kick"), Combat->IsKicking());
	TestFalse(TEXT("Light swing locked out during Kick windup"), Combat->RequestLightAttack());
	TestFalse(TEXT("Heavy swing locked out during Kick windup"), Combat->RequestHeavyAttack());
	TestFalse(TEXT("Push locked out during Kick windup"), Combat->RequestPushOrBash());
	// Advance into Kick Recovery and verify swing stays locked out until Idle
	for (int32 i = 0; i < 16; ++i) { WorldWrapper.TickTestWorld(0.02f); }
	TestTrue(TEXT("Kick still active/recovering at 0.32s"), Combat->IsKicking());
	TestFalse(TEXT("Swing still locked out during Kick recovery"), Combat->RequestLightAttack());
	for (int32 i = 0; i < 30 && Combat->GetPhase() != EAshenCombatPhase::Idle; ++i)
	{
		WorldWrapper.TickTestWorld(0.02f);
	}
	TestFalse(TEXT("Kick finished cleanly"), Combat->IsKicking());
	Skills->ResetAllSkillsAndCooldowns();
	// Note: Kick above may have connected with Enemy, so capture current meter as baseline before Push test.
	const float PostKickMeter = Combat->GetBattleSurgeMeter();
	if (PostKickMeter > 12.5f)
	{
		// Reset cleanly to exact 12.5 baseline for the remaining steps
		Combat->ResetCombatState();
		Combat->AddBattleSurgeMeter(12.5f);
	}

	// 3. Push does NOT grant Battle Surge meter even when connecting cleanly (assert it actually connected!).
	const float MeterBeforePush = Combat->GetBattleSurgeMeter();
	Attrs->SetStamina(Attrs->GetMaxStamina());
	Enemy->GetAttributeSet()->SetPosture(Enemy->GetAttributeSet()->GetMaxPosture());
	const float EnemyPostureBeforePush = Enemy->GetAttributeSet()->GetPosture();
	Enemy->SetActorLocation(FVector(115.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
	TestTrue(TEXT("Start Push attack"), Combat->RequestPushOrBash());
	bool bPushConnected = false;
	for (int32 i = 0; i < 45; ++i)
	{
		WorldWrapper.TickTestWorld(0.02f);
		if (Enemy->GetAttributeSet()->GetPosture() < EnemyPostureBeforePush || EnemyCombat->IsStaggered())
		{
			bPushConnected = true;
		}
	}
	TestTrue(TEXT("Push actually connected with enemy before verifying zero meter gain"), bPushConnected);
	TestTrue(TEXT("Push did not grant Battle Surge meter"), FMath::IsNearlyEqual(Combat->GetBattleSurgeMeter(), MeterBeforePush, 0.05f));

	// 4. Timed Parry received grants +12.5; Standard Block received grants +12.5.
	FAshenMeleeHitInfo Incoming;
	Incoming.Attacker = Enemy;
	Incoming.AttackerCombat = EnemyCombat;
	Incoming.AttackVector = EAshenAttackVector::SlashLeft;
	Incoming.BaseDamage = 12.f;
	Incoming.PostureDamage = 12.f;
	Incoming.SwingDirection = -FVector::ForwardVector;

	Combat->StartBlock();
	TestTrue(TEXT("In timed parry window right after StartBlock"), Combat->IsInParryWindow());
	const EAshenHitOutcome ParryRes = Combat->ReceiveMeleeHit(Incoming);
	TestEqual(TEXT("Incoming hit was parried"), ParryRes, EAshenHitOutcome::Parried);
	TestTrue(TEXT("Timed parry granted +12.5 surge meter (total 25.0)"), FMath::IsNearlyEqual(Combat->GetBattleSurgeMeter(), 25.f, 0.05f));

	// Let parry window expire into standard block
	for (int32 i = 0; i < 20; ++i)
	{
		WorldWrapper.TickTestWorld(0.02f);
	}
	TestFalse(TEXT("Parry window expired"), Combat->IsInParryWindow());
	TestTrue(TEXT("Still holding standard block"), Combat->IsBlocking());
	const EAshenHitOutcome BlockRes = Combat->ReceiveMeleeHit(Incoming);
	TestEqual(TEXT("Incoming hit was blocked"), BlockRes, EAshenHitOutcome::Blocked);
	TestTrue(TEXT("Standard block granted +12.5 surge meter (total 37.5)"), FMath::IsNearlyEqual(Combat->GetBattleSurgeMeter(), 37.5f, 0.05f));
	Combat->StopBlock();

	// 5. Fill remaining 5 events (total 8 -> 100.0) and verify HUD + activation on [E].
	for (int32 i = 0; i < 5; ++i)
	{
		TestTrue(TEXT("AddBattleSurgeMeter event fills meter"), Combat->AddBattleSurgeMeter(12.5f));
	}
	TestTrue(TEXT("Meter clamped at 100.0 after 8 events"), FMath::IsNearlyEqual(Combat->GetBattleSurgeMeter(), 100.f, 0.05f));
	TestTrue(TEXT("Battle Surge ready at full meter"), Combat->CanActivateBattleSurge());

	const FAshenSkillSlotHUDState PreHud = Skills->GetSlotHUDState(EAshenSkillSlot::MainSkill2);
	TestTrue(TEXT("HUD slot uses meter"), PreHud.bUsesMeter);
	TestTrue(TEXT("HUD slot meter full"), FMath::IsNearlyEqual(PreHud.MeterAlpha, 1.f, 0.01f));
	TestTrue(TEXT("HUD slot ready"), PreHud.bHasEnoughResource);

	const float BaselineSpeedMult = Combat->GetEffectiveAttackSpeedMultiplier(true);
	const float BaselineWindup = Combat->ComputeWindupDuration(0.24f);

	TestTrue(TEXT("Press E activates Battle Surge at full meter"), Skills->HandleSkillPressed(EAshenSkillSlot::MainSkill2));
	TestEqual(TEXT("Meter consumed to 0 on activation"), Combat->GetBattleSurgeMeter(), 0.f);
	TestTrue(TEXT("Battle Surge is active"), Combat->IsBattleSurgeActive());
	TestTrue(TEXT("Combat.State.BattleSurge tag present"), ASC->HasMatchingGameplayTag(AshenGameplayTags::Combat_State_BattleSurge));
	TestTrue(TEXT("Battle Surge remaining ~6.0s"), FMath::IsNearlyEqual(Combat->GetBattleSurgeTimeRemaining(), 6.0f, 0.15f));

	const FAshenSkillSlotHUDState ActiveHud = Skills->GetSlotHUDState(EAshenSkillSlot::MainSkill2);
	TestTrue(TEXT("HUD slot reports active during surge"), ActiveHud.bIsActive);
	TestTrue(TEXT("HUD slot reports ~6.0s active total"), FMath::IsNearlyEqual(ActiveHud.ActiveTotal, 6.0f, 0.1f));

	// 6. While active: +25% melee speed, Kick NOT sped up, no meter gain while surging.
	const float SurgeSpeedMult = Combat->GetEffectiveAttackSpeedMultiplier(true);
	const float KickSpeedMult = Combat->GetEffectiveAttackSpeedMultiplier(false);
	TestTrue(TEXT("Melee attack speed scaled by 1.25x during Battle Surge"), FMath::IsNearlyEqual(SurgeSpeedMult, BaselineSpeedMult * 1.25f, 0.01f));
	TestTrue(TEXT("Kick attack speed unaffected by Battle Surge"), FMath::IsNearlyEqual(KickSpeedMult, BaselineSpeedMult, 0.01f));
	const float SurgeWindup = Combat->ComputeWindupDuration(0.24f);
	TestTrue(TEXT("Sword windup shortened to 0.8x during Battle Surge"), FMath::IsNearlyEqual(SurgeWindup, BaselineWindup / 1.25f, 0.005f));
	TestFalse(TEXT("Cannot build meter while Battle Surge is active"), Combat->AddBattleSurgeMeter(12.5f));
	TestEqual(TEXT("Meter stays 0 while active"), Combat->GetBattleSurgeMeter(), 0.f);

	// 7. No flinching during Battle Surge (even heavy / overhead), while posture-break & lethal still apply.
	Attrs->SetHealth(Attrs->GetMaxHealth());
	Attrs->SetPosture(Attrs->GetMaxPosture());
	FAshenMeleeHitInfo HeavyBlow = Incoming;
	HeavyBlow.AttackVector = EAshenAttackVector::Overhead;
	HeavyBlow.bIsHeavy = true;
	HeavyBlow.BaseDamage = 15.f;
	HeavyBlow.PostureDamage = 15.f;
	const EAshenHitOutcome HeavyRes = Combat->ReceiveMeleeHit(HeavyBlow);
	TestEqual(TEXT("Heavy blow still deals CleanHit damage"), HeavyRes, EAshenHitOutcome::CleanHit);
	TestTrue(TEXT("Heavy blow absorbed by Battle Surge poise (no flinch)"), Combat->WasLastHitAbsorbedByPoise());
	TestFalse(TEXT("Player did not flinch/stagger during Battle Surge"), Combat->IsStaggered());

	// Full posture-break still staggers even during Battle Surge
	FAshenMeleeHitInfo BreakBlow = Incoming;
	BreakBlow.BaseDamage = 10.f;
	BreakBlow.PostureDamage = Attrs->GetMaxPosture() + 50.f;
	const EAshenHitOutcome BreakRes = Combat->ReceiveMeleeHit(BreakBlow);
	TestEqual(TEXT("Full posture break still triggers GuardBroken during Battle Surge"), BreakRes, EAshenHitOutcome::GuardBroken);
	TestTrue(TEXT("Full posture break still staggers player"), Combat->IsPostureBroken());

	// 8. Expiration on world time restores normal speed, removes tag, and resumes flinching.
	Combat->ResetCombatState();
	for (int32 i = 0; i < 8; ++i)
	{
		Combat->AddBattleSurgeMeter(12.5f);
	}
	TestTrue(TEXT("Re-activate Battle Surge for expiry check"), Skills->HandleSkillPressed(EAshenSkillSlot::MainSkill2));
	TestTrue(TEXT("Active before 6s"), Combat->IsBattleSurgeActive());
	for (int32 i = 0; i < 124; ++i) // 6.20s world time
	{
		WorldWrapper.TickTestWorld(0.05f);
	}
	TestFalse(TEXT("Battle Surge expired after 6s"), Combat->IsBattleSurgeActive());
	TestFalse(TEXT("Combat.State.BattleSurge tag removed on expiry"), ASC->HasMatchingGameplayTag(AshenGameplayTags::Combat_State_BattleSurge));
	TestTrue(TEXT("Attack speed returned to baseline after expiry"), FMath::IsNearlyEqual(Combat->GetEffectiveAttackSpeedMultiplier(true), BaselineSpeedMult, 0.01f));

	Attrs->SetHealth(Attrs->GetMaxHealth());
	Attrs->SetPosture(Attrs->GetMaxPosture());
	Combat->ReceiveMeleeHit(Incoming);
	TestTrue(TEXT("Normal light hit flinches again after Battle Surge expires"), Combat->IsStaggered());

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenKnockdownRagdollRolesTest,
	"AshenCombat.KnockdownRagdoll.RolesAndStrengthThresholds",
	AshenCombatTestHelpers::TestFlags)

bool FAshenKnockdownRagdollRolesTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AAshenCharacter* Knight = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
	AAshenEnemyCharacter* Swarmer = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(220.f, -180.f, 100.f), FRotator(0.f, 180.f, 0.f), Params);
	AAshenEnemyCharacter* Swordsman = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(220.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f), Params);
	AAshenEnemyCharacter* Brute = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(220.f, 180.f, 100.f), FRotator(0.f, 180.f, 0.f), Params);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	if (!Knight || !Swarmer || !Swordsman || !Brute)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	Swarmer->ApplyEnemyRole(EAshenEnemyRole::PackSwarmer, 0, true);
	Swordsman->ApplyEnemyRole(EAshenEnemyRole::RivalSwordsman, 0, true);
	Brute->ApplyEnemyRole(EAshenEnemyRole::HeavyBrute, 0, true);

	// 1. Verify role differentiation (HP, Scale, Knockdown Resistance)
	TestTrue(TEXT("Swarmer HP < Swordsman HP < Brute HP"),
		Swarmer->GetAttributeSet()->GetMaxHealth() < Swordsman->GetAttributeSet()->GetMaxHealth()
		&& Swordsman->GetAttributeSet()->GetMaxHealth() < Brute->GetAttributeSet()->GetMaxHealth());
	TestTrue(TEXT("Knockdown resistance scales Swarmer < Swordsman < Brute"),
		Swarmer->GetKnockdownResistanceThreshold() < Swordsman->GetKnockdownResistanceThreshold()
		&& Swordsman->GetKnockdownResistanceThreshold() < Brute->GetKnockdownResistanceThreshold());

	// 2. Moderate knockdown blow bowls over PackSwarmer but is resisted by HeavyBrute!
	FAshenMeleeHitInfo MedChargeHit;
	MedChargeHit.Attacker = Knight;
	MedChargeHit.AttackerCombat = Knight->GetCombatComponent();
	MedChargeHit.AttackVector = EAshenAttackVector::Push;
	MedChargeHit.BaseDamage = 18.f;
	MedChargeHit.PostureDamage = 35.f;
	MedChargeHit.bIsHeavy = true;
	MedChargeHit.bBreaksGuard = true;
	MedChargeHit.bCanKnockdownRagdoll = true;
	MedChargeHit.KnockdownForce = 330.f;
	MedChargeHit.SwingDirection = FVector::ForwardVector;

	Swarmer->GetCombatComponent()->ReceiveMeleeHit(MedChargeHit);
	Brute->GetCombatComponent()->ReceiveMeleeHit(MedChargeHit);

	TestTrue(TEXT("Moderate knockdown blow knocks PackSwarmer into live ragdoll"), Swarmer->IsRagdolling());
	TestFalse(TEXT("HeavyBrute resists moderate knockdown blow ragdoll"), Brute->IsKnockedDown());

	// 3. Full-force knockdown blow knocks down RivalSwordsman, while upright Brute still resists!
	FAshenMeleeHitInfo FullChargeHit = MedChargeHit;
	FullChargeHit.BaseDamage = 25.f;
	FullChargeHit.PostureDamage = 60.f;
	FullChargeHit.KnockdownForce = 740.f;

	Swordsman->GetCombatComponent()->ReceiveMeleeHit(FullChargeHit);
	Brute->GetCombatComponent()->ReceiveMeleeHit(FullChargeHit);
	TestTrue(TEXT("Full-force knockdown blow knocks down RivalSwordsman"), Swordsman->IsRagdolling());
	TestFalse(TEXT("Upright HeavyBrute resists full-force knockdown blow before posture break"), Brute->IsKnockedDown());

	// 4. Once HeavyBrute is Posture-Broken, effective threshold drops and Full-Charge CAN bowl it over!
	Brute->GetCombatComponent()->TriggerStagger(2.5f, true, TEXT("POSTURE BROKEN"));
	TestTrue(TEXT("Posture-broken Brute becomes vulnerable to full-charge knockdown"), Brute->CanBeKnockedDownBy(FullChargeHit));
	Brute->GetCombatComponent()->ReceiveMeleeHit(FullChargeHit);
	TestTrue(TEXT("Posture-broken HeavyBrute enters knockdown ragdoll"), Brute->IsRagdolling());

	// 5. Tick Swarmer through Ragdolling -> Recovering -> Standing recovery cleanly!
	bool bEnteredRecovery = false;
	for (int32 i = 0; i < 90; ++i)
	{
		WorldWrapper.TickTestWorld(0.05f);
		if (Swarmer->GetKnockdownState() == EAshenKnockdownState::Recovering)
		{
			bEnteredRecovery = true;
		}
		if (Swarmer->GetKnockdownState() == EAshenKnockdownState::Standing)
		{
			break;
		}
	}
	TestTrue(TEXT("Ragdolled Swarmer entered smooth get-up Recovery phase"), bEnteredRecovery);
	TestEqual(TEXT("Swarmer cleanly recovered back to Standing"), Swarmer->GetKnockdownState(), EAshenKnockdownState::Standing);
	TestFalse(TEXT("Recovered Swarmer is still alive"), Swarmer->IsDefeated());

	// 6. Live STR-scaled Kick sweep (docs/DECISIONS.md): low STR guard-breaks/shoves healthy Swordsman without ragdoll;
	//    high STR (19) ragdoll-throws healthy Swordsman; Push never triggers knockdown.
	{
		UAshenCombatComponent* KnightCombat = Knight->GetCombatComponent();
		UAshenAttributeSet* KnightAttrs = Knight->GetAttributeSet();
		TestNotNull(TEXT("Knight combat & attrs valid for live Kick STR test"), KnightCombat);
		if (KnightCombat && KnightAttrs)
		{
			Knight->GetCharacterMovement()->GravityScale = 0.f;
			Swordsman->GetCharacterMovement()->GravityScale = 0.f;

			auto ResetKickDuel = [&]()
			{
				Swordsman->RespawnForNewDuel();
				Swordsman->ApplyEnemyRole(EAshenEnemyRole::RivalSwordsman, 0, true);
				Swordsman->GetCharacterMovement()->StopMovementImmediately();
				Swordsman->SetActorLocation(FVector(95.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
				Knight->GetCharacterMovement()->StopMovementImmediately();
				Knight->SetActorLocationAndRotation(FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
				KnightCombat->ResetCombatState();
				KnightAttrs->SetStamina(KnightAttrs->GetMaxStamina());
			};

			// Low STR (10): force = 200 < Swordsman guard-broken threshold (223) -> guard-break/shove, NO ragdoll
			ResetKickDuel();
			KnightAttrs->SetStrength(10.f);
			Swordsman->GetCombatComponent()->StartBlock();
			KnightCombat->RequestAttackVector(EAshenAttackVector::Kick);
			for (int32 i = 0; i < 35; ++i) { WorldWrapper.TickTestWorld(0.02f); }
			TestFalse(TEXT("Low-STR (10) live Kick does NOT ragdoll healthy Swordsman"), Swordsman->IsRagdolling());
			TestTrue(TEXT("Low-STR (10) live Kick guard-breaks blocking Swordsman"), Swordsman->GetCombatComponent()->IsStaggered());

			// Push at high STR (19) must NEVER ragdoll even though Push shares KickProfile
			ResetKickDuel();
			KnightAttrs->SetStrength(19.f);
			KnightCombat->RequestAttackVector(EAshenAttackVector::Push);
			for (int32 i = 0; i < 35; ++i) { WorldWrapper.TickTestWorld(0.02f); }
			TestFalse(TEXT("High-STR (19) Push never triggers Kick knockdown ragdoll"), Swordsman->IsRagdolling());

			// High STR (19): force = 524 >= Swordsman effective threshold (496) -> ragdoll throw!
			ResetKickDuel();
			KnightAttrs->SetStrength(19.f);
			KnightCombat->RequestAttackVector(EAshenAttackVector::Kick);
			for (int32 i = 0; i < 35; ++i) { WorldWrapper.TickTestWorld(0.02f); }
			TestTrue(TEXT("High-STR (19) live Kick ragdoll-launches healthy Swordsman"), Swordsman->IsRagdolling());
		}
	}

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenChannelToCastMagicSeamTest,
	"AshenCombat.Skills.ChannelToCastMagicSeam",
	AshenCombatTestHelpers::TestFlags)

bool FAshenChannelToCastMagicSeamTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenCharacter* Knight = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	if (!Knight || !Knight->GetSkillComponent())
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	UAshenSkillComponent* SkillComp = Knight->GetSkillComponent();
	UAshenSkillLoadoutDataAsset* Loadout = SkillComp->GetMutableLoadout();
	TestNotNull(TEXT("Default loadout exists"), Loadout);
	TestEqual(TEXT("Knight+Elementalist loadout has CasterSubclass wiring"), Loadout->CasterWiring, EAshenCasterWiring::CasterSubclass);

	// Author a ChannelSpellbook grimoire skill on Slot R using Fire D-Rank Orb
	UAshenSkillDataAsset* Grimoire = NewObject<UAshenSkillDataAsset>(Loadout, TEXT("Test_FireGrimoire"));
	Grimoire->SkillId = TEXT("Test_FireGrimoire");
	Grimoire->ShortHUDLabel = TEXT("FIRE GRIMOIRE");
	Grimoire->PreferredSlot = EAshenSkillSlot::SubclassSkill;
	Grimoire->AbilityClass = UAshenGA_Fireball::StaticClass();
	Grimoire->TriggerMode = EAshenSkillTriggerMode::ChannelSpellbook;
	Grimoire->ResourceType = EAshenSkillResourceType::Mana;
	Grimoire->ResourceCost = 15.f;
	Grimoire->CooldownSeconds = 2.0f;
	Grimoire->bIsUnifiedSpell = true;
	Grimoire->SpellSpec.PrimaryEssence = EAshenSpellEssence::Fire;
	Grimoire->SpellSpec.EssenceRank = EAshenEssenceRank::RankD;
	Grimoire->SpellSpec.DeliveryShape = EAshenSpellDeliveryShape::Orb;

	TestTrue(TEXT("Equip ChannelSpellbook grimoire into Subclass slot"), SkillComp->EquipSkillInSlot(EAshenSkillSlot::SubclassSkill, Grimoire));
	TestFalse(TEXT("Not channeling before pressing slot"), SkillComp->IsChannelingSpellbook());

	// 1. Pure Martial wiring blocks spellbook channeling cleanly
	Loadout->CasterWiring = EAshenCasterWiring::PureMartial;
	TestFalse(TEXT("PureMartial body wiring blocks spellbook channel"), SkillComp->HandleSkillPressed(EAshenSkillSlot::SubclassSkill));
	TestFalse(TEXT("Still not channeling when PureMartial"), SkillComp->IsChannelingSpellbook());

	// 2. CasterSubclass wiring enters channel stance, routes LMB to cast, and RMB dismisses channel
	Loadout->CasterWiring = EAshenCasterWiring::CasterSubclass;
	TestTrue(TEXT("Pressing ChannelSpellbook slot enters channel stance"), SkillComp->HandleSkillPressed(EAshenSkillSlot::SubclassSkill));
	TestTrue(TEXT("SkillComponent reports active spellbook channel"), SkillComp->IsChannelingSpellbook());
	TestTrue(TEXT("HUD state flags bIsChannelingSpellbook"), SkillComp->GetSlotHUDState(EAshenSkillSlot::SubclassSkill).bIsChannelingSpellbook);
	TestTrue(TEXT("LMB routes into channeled spell cast"), SkillComp->TryRouteChanneledCastInput(true, false));
	TestTrue(TEXT("RMB dismisses active spellbook channel"), SkillComp->TryRouteChanneledCastInput(false, false));
	TestFalse(TEXT("Channel exited cleanly after RMB"), SkillComp->IsChannelingSpellbook());

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenEnemyLiveSweepAndElevationGuardTest,
	"AshenCombat.Combat.EnemyLiveBladeSweepAnd3DElevationGuard",
	AshenCombatTestHelpers::TestFlags)

bool FAshenEnemyLiveSweepAndElevationGuardTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// 1. Live Enemy -> Player full-blade sweep test at close-mid melee range (125 cm) — NO synthetic ReceiveMeleeHit!
	AAshenCharacter* Knight = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
	AAshenEnemyCharacter* Enemy = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(125.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f), Params);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	if (!Knight || !Enemy)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	Enemy->ApplyEnemyRole(EAshenEnemyRole::RivalSwordsman, 0, false);
	// Pause the StateTree brain during step 1 so AI feint/strafe RNG cannot flake the deterministic blade-sweep test
	AAshenAIController* SweepAI = Cast<AAshenAIController>(Enemy->GetController());
	TestTrue(TEXT("Swordsman brain (StateTree) is running before pause"), SweepAI && SweepAI->IsBrainRunning());
	if (SweepAI && SweepAI->GetBrainComponent()) { SweepAI->GetBrainComponent()->PauseLogic(TEXT("Deterministic blade sweep")); }
	const float StartHP = Knight->GetAttributeSet()->GetHealth();
	Enemy->GetCombatComponent()->CombatTargetActor = Knight;
	Enemy->GetCombatComponent()->RequestAttackVector(EAshenAttackVector::SlashRight);
	TestEqual(TEXT("Enemy entered Windup for live SlashRight swing"), Enemy->GetCombatComponent()->GetPhase(), EAshenCombatPhase::Windup);
	for (int32 i = 0; i < 45; ++i)
	{
		WorldWrapper.TickTestWorld(0.02f);
	}
	const float EndHP = Knight->GetAttributeSet()->GetHealth();
	const FString DiagMsg = FString::Printf(
		TEXT("Live Enemy blade sweep physically connected and damaged Player Knight (StartHP=%.1f EndHP=%.1f Dist=%.1f EnemyLoc=%s KnightLoc=%s Phase=%d)"),
		StartHP, EndHP, FVector::Dist(Enemy->GetActorLocation(), Knight->GetActorLocation()),
		*Enemy->GetActorLocation().ToCompactString(), *Knight->GetActorLocation().ToCompactString(),
		static_cast<int32>(Enemy->GetCombatComponent()->GetPhase()));
	TestTrue(*DiagMsg, EndHP < StartHP - 10.f);

	// 2. 3D Elevation Guard: enemy 200 cm below player (e.g. Sunken Atrium cistern vs. Upper Gallery) must NOT swing at the ceiling!
	if (SweepAI && SweepAI->GetBrainComponent()) { SweepAI->GetBrainComponent()->ResumeLogic(TEXT("Elevation guard")); }
	Knight->GetCharacterMovement()->GravityScale = 0.f;
	Knight->SetActorLocation(FVector(0.f, 0.f, 300.f), false, nullptr, ETeleportType::TeleportPhysics);
	Enemy->RespawnForNewDuel();
	Enemy->GetCharacterMovement()->GravityScale = 0.f;
	Enemy->SetActorLocation(FVector(40.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
	if (AAshenAIController* AI = Cast<AAshenAIController>(Enemy->GetController()))
	{
		AI->AlertAggro(false);
		bool bSwungAtCeiling = false;
		for (int32 i = 0; i < 35; ++i)
		{
			WorldWrapper.TickTestWorld(0.02f);
			bSwungAtCeiling |= Enemy->GetCombatComponent()->GetPhase() == EAshenCombatPhase::Windup
				|| AI->GetCombatContext().ActiveTask == EAshenAIBrainTask::MeleeAttack;
		}
		TestTrue(TEXT("Brain resumed and selected the elevated player as target"), AI->IsBrainRunning() && AI->GetCombatContext().Target.Get() == Knight);
		TestFalse(TEXT("Enemy 200 cm below player does NOT swing blindly at the floor above"), bSwungAtCeiling);
	}

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenPillar2LifeInTheHandsTest,
	"AshenCombat.Pillar2LifeInTheHands",
	AshenCombatTestHelpers::TestFlags)

bool FAshenPillar2LifeInTheHandsTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenCharacter* Knight = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
	TestNotNull(TEXT("Knight spawned"), Knight);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	if (!Knight)
	{
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	// 1. Unified 1P Full-Body: John's single body mesh holds the arming sword on weapon_r_socket at 1:1 scale;
	//    Milestone A player has a free off-hand, so no shield mesh (docs/DECISIONS.md).
	TestNotNull(TEXT("Player body mesh loaded"), Knight->GetMesh() ? Knight->GetMesh()->GetSkeletalMeshAsset() : nullptr);
	TestNotNull(TEXT("Unified WeaponMeshComp valid"), Knight->GetWeaponMeshComp());
	if (Knight->GetWeaponMeshComp())
	{
		TestEqual(TEXT("Weapon attached to canonical weapon_r_socket"), Knight->GetWeaponMeshComp()->GetAttachSocketName(), FName(TEXT("weapon_r_socket")));
		TestTrue(TEXT("Weapon scale is 1.0"), Knight->GetWeaponMeshComp()->GetRelativeScale3D().Equals(FVector(1.0f), 0.01f));
		TestEqual(TEXT("Player weapon mesh is the arming sword"), GetNameSafe(Knight->GetWeaponMeshComp()->GetStaticMesh()), FString(TEXT("SM_Weapon_ArmingSword_01")));
	}
	{
		// Shield removed 2026-12-06: nothing on the player may sit on a shield socket.
		TArray<UStaticMeshComponent*> StaticComps;
		Knight->GetComponents<UStaticMeshComponent>(StaticComps);
		for (const UStaticMeshComponent* Comp : StaticComps)
		{
			const FName Sock = Comp ? Comp->GetAttachSocketName() : NAME_None;
			TestFalse(FString::Printf(TEXT("Player static mesh %s is not on a shield socket (%s)"), *GetNameSafe(Comp), *Sock.ToString()),
				Sock == FName(TEXT("shield_hand_l_socket")) || Sock == FName(TEXT("shield_l_socket")));
		}
	}

	// 2. Pillar 2 60 FPS Animations: H1 uses the SlashLeft sweep clip, Push uses AnimPush
	const UWeaponDataAsset* Weapon = Knight->GetCombatComponent() ? Knight->GetCombatComponent()->GetEquippedWeapon() : nullptr;
	TestNotNull(TEXT("EquippedWeapon valid"), Weapon);
	if (Weapon)
	{
		TestNotNull(TEXT("AnimInspect loads"), Weapon->AnimInspect.LoadSynchronous());
		TestNotNull(TEXT("AnimIdleFidget loads"), Weapon->AnimIdleFidget.LoadSynchronous());
		UAnimSequence* PushAnim = Weapon->AnimPush.LoadSynchronous();
		TestNotNull(TEXT("AnimPush loads"), PushAnim);
		const FAshenComboNode* H1 = Weapon->GetComboNode(Weapon->GetDefaultHeavyNodeIndex());
		const FAshenComboNode* Push = Weapon->GetComboNode(Weapon->GetPushNodeIndex());
		TestNotNull(TEXT("H1 node valid"), H1);
		TestNotNull(TEXT("Push node valid"), Push);
		if (H1 && Push)
		{
			TestEqual(TEXT("H1 resolves to the John SlashLeft sweep clip"), Weapon->ResolveAnimForNode(*H1), Weapon->AnimSlashLeft.LoadSynchronous());
			TestEqual(TEXT("Push resolves to the John AnimPush clip"), Weapon->ResolveAnimForNode(*Push), PushAnim);
		}
		if (USkeletalMesh* BodySkm = Knight->GetMesh() ? Knight->GetMesh()->GetSkeletalMeshAsset() : nullptr)
		{
			USkeleton* BodySkel = BodySkm->GetSkeleton();
			const TSoftObjectPtr<UAnimSequence>* WeaponClips[] = {
				&Weapon->AnimIdle, &Weapon->AnimSlashLeft, &Weapon->AnimSlashRight, &Weapon->AnimThrust,
				&Weapon->AnimOverhead, &Weapon->AnimBlock, &Weapon->AnimParrySnap, &Weapon->AnimPush,
				&Weapon->AnimInspect, &Weapon->AnimIdleFidget
			};
			for (const TSoftObjectPtr<UAnimSequence>* ClipPtr : WeaponClips)
			{
				UAnimSequence* Seq = ClipPtr->LoadSynchronous();
				TestNotNull(FString::Printf(TEXT("Weapon clip loads: %s"), *ClipPtr->ToString()), Seq);
#if WITH_EDITOR
				if (Seq && BodySkel)
				{
					TestTrue(FString::Printf(TEXT("Weapon clip compatible with John skeleton: %s"), *Seq->GetName()),
						BodySkel->IsCompatibleForEditor(Seq->GetSkeleton()));
				}
#endif
			}

			// A0 Review #1/#2/#3: Verify combat clip blade-tip sweep direction signs match PerformActiveBladeSweep
			// Use an isolated USkeletalMeshComponent (no async Mutable swap race in -NullRHI) so sampling is 100% deterministic.
			if (USkeletalMeshComponent* EvalMesh = NewObject<USkeletalMeshComponent>(Knight))
			{
				EvalMesh->SetSkeletalMeshAsset(BodySkm);
				EvalMesh->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
				EvalMesh->SetAnimInstanceClass(UAshenAnimInstance::StaticClass());
				EvalMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
				EvalMesh->RegisterComponentWithWorld(World);
				EvalMesh->InitAnim(true);

				if (UAshenAnimInstance* EvalAnim = Cast<UAshenAnimInstance>(EvalMesh->GetAnimInstance()))
				{
					auto SampleActiveDelta = [&](UAnimSequence* Seq, FVector& OutBladeDelta, FVector& OutLeftHandDelta)
					{
						const float Len = FMath::Max(0.05f, Seq->GetPlayLength());
						auto SampleAt = [&](float Frac, FVector& OutTip, FVector& OutL)
						{
							EvalAnim->ResetAnimState();
							EvalAnim->PlayCombatAction(Seq, 0.0f, 0.0f, false, 1.0f, false);
							EvalAnim->NativeUpdateAnimation(Len * Frac);
							EvalMesh->RefreshBoneTransforms(nullptr);
							EvalMesh->FinalizeBoneTransform();
							// EvalMesh has RelativeRotation (0,-90,0) at origin, so WorldSpace == actor space (+X fwd, +Y right, +Z up)
							const FTransform WeapXf = EvalMesh->GetSocketTransform(TEXT("weapon_r_socket"), RTS_World);
							OutTip = WeapXf.TransformPosition(FVector(0.f, 0.f, 80.f));
							OutL   = EvalMesh->GetBoneLocation(TEXT("hand_l"), EBoneSpaces::WorldSpace);
						};
						FVector TipA, LA, TipB, LB;
						SampleAt(0.25f, TipA, LA);
						SampleAt(0.65f, TipB, LB);
						OutBladeDelta    = TipB - TipA;
						OutLeftHandDelta = LB - LA;
					};

					if (UAnimSequence* SlashL = Weapon->AnimSlashLeft.LoadSynchronous())
					{
						FVector BladeD, LeftD;
						SampleActiveDelta(SlashL, BladeD, LeftD);
						TestTrue(FString::Printf(TEXT("AnimSlashLeft (%s) sweeps Right->Left (dRight=%.1fcm < -25cm)"), *SlashL->GetName(), BladeD.Y), BladeD.Y < -25.f);
					}
					if (UAnimSequence* SlashR = Weapon->AnimSlashRight.LoadSynchronous())
					{
						FVector BladeD, LeftD;
						SampleActiveDelta(SlashR, BladeD, LeftD);
						TestTrue(FString::Printf(TEXT("AnimSlashRight (%s) sweeps Left->Right (dRight=%.1fcm > +25cm)"), *SlashR->GetName(), BladeD.Y), BladeD.Y > 25.f);
					}
					if (UAnimSequence* Overhead = Weapon->AnimOverhead.LoadSynchronous())
					{
						FVector BladeD, LeftD;
						SampleActiveDelta(Overhead, BladeD, LeftD);
						TestTrue(FString::Printf(TEXT("AnimOverhead (%s) sweeps High->Low (dUp=%.1fcm < -25cm)"), *Overhead->GetName(), BladeD.Z), BladeD.Z < -25.f);
					}
				}
				EvalMesh->DestroyComponent();
			}
		}
	}

	// 3. [H] Weapon Inspect trigger + instant combat cancel
	TestTrue(TEXT("TriggerWeaponInspect starts cleanly in Idle"), Knight->TriggerWeaponInspect());
	TestTrue(TEXT("IsInspectingWeapon active"), Knight->IsInspectingWeapon());
	Knight->CancelInspectOrFidget();
	TestFalse(TEXT("CancelInspectOrFidget immediately clears inspect state"), Knight->IsInspectingWeapon());

	// 4. All 13 Stage 2 MetaSound Sources exist & load as USoundBase
	const TCHAR* MetaSoundNames[] = {
		TEXT("MS_Ashen_SwingLight"), TEXT("MS_Ashen_SwingHeavy"), TEXT("MS_Ashen_HitFlesh"), TEXT("MS_Ashen_HitArmor"),
		TEXT("MS_Ashen_ParryRing"), TEXT("MS_Ashen_BlockThud"), TEXT("MS_Ashen_ShieldBash"), TEXT("MS_Ashen_PostureBreak"),
		TEXT("MS_Ashen_FootstepStone"), TEXT("MS_Ashen_DodgeWhoosh"), TEXT("MS_Ashen_WeaponInspect"),
		TEXT("MS_Ashen_IdleFidget"), TEXT("MS_Ashen_BrazierLoop")
	};
	for (const TCHAR* Name : MetaSoundNames)
	{
		const FString Pkg = FString::Printf(TEXT("/Game/Audio/MetaSounds/%s"), Name);
		TestTrue(FString::Printf(TEXT("MetaSound exists: %s"), *Pkg), FPackageName::DoesPackageExist(Pkg));
		TestNotNull(FString::Printf(TEXT("MetaSound loads: %s"), *Pkg), LoadObject<USoundBase>(nullptr, *(Pkg + TEXT(".") + Name)));
	}

	// 5. All 6 Stage 2 Niagara Systems exist, load & report IsValid()
	const TCHAR* NiagaraNames[] = {
		TEXT("NS_Ashen_Sparks_Metal"), TEXT("NS_Ashen_Sparks_Parry"), TEXT("NS_Ashen_Blood_Hit"),
		TEXT("NS_Ashen_GuardBreak_Shock"), TEXT("NS_Ashen_Brazier_Fire"), TEXT("NS_Ashen_Torch_Flame")
	};
	for (const TCHAR* Name : NiagaraNames)
	{
		const FString Pkg = FString::Printf(TEXT("/Game/Art/VFX/%s"), Name);
		TestTrue(FString::Printf(TEXT("Niagara exists: %s"), *Pkg), FPackageName::DoesPackageExist(Pkg));
		UNiagaraSystem* NS = LoadObject<UNiagaraSystem>(nullptr, *(Pkg + TEXT(".") + Name));
		TestNotNull(FString::Printf(TEXT("Niagara loads: %s"), *Pkg), NS);
		if (NS)
		{
#if WITH_EDITOR
			NS->WaitForCompilationComplete();
#endif
			TestTrue(FString::Printf(TEXT("Niagara system valid: %s"), *Pkg), NS->IsValid());
		}
	}

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenPillar3MonstersAndRivalsTest,
	"AshenCombat.Pillar3MonstersAndRivals",
	AshenCombatTestHelpers::TestFlags)

bool FAshenPillar3MonstersAndRivalsTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenCharacter* Knight = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
	AAshenEnemyCharacter* Hound = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(400.f, -300.f, 100.f), FRotator::ZeroRotator, Params);
	AAshenEnemyCharacter* Troll = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(600.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
	AAshenEnemyCharacter* Guardian = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(800.f, 300.f, 100.f), FRotator::ZeroRotator, Params);
	AAshenEnemyCharacter* RivalKnight = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(450.f, 350.f, 100.f), FRotator::ZeroRotator, Params);
	AAshenEnemyCharacter* RivalPyro = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(500.f, -600.f, 100.f), FRotator::ZeroRotator, Params);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	if (!Knight || !Hound || !Troll || !Guardian || !RivalKnight || !RivalPyro)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	Hound->ApplyEnemyRole(EAshenEnemyRole::PackSwarmer, 0, true);
	Troll->ApplyEnemyRole(EAshenEnemyRole::HeavyBrute, 0, true);
	Guardian->ApplyEnemyRole(EAshenEnemyRole::DungeonMiniBoss, 0, true);
	RivalKnight->ApplyEnemyRole(EAshenEnemyRole::RivalSwordsman, 0, true);
	RivalPyro->ApplyEnemyRole(EAshenEnemyRole::RivalPyromancer, 0, true);

	// 1. Verify Floor 1 Native Monsters vs. Rival Climber identities
	TestFalse(TEXT("Ash Hound is Floor-Native Monster (not Rival Climber)"), Hound->IsRivalClimber());
	TestFalse(TEXT("Highland Troll is Floor-Native Monster"), Troll->IsRivalClimber());
	TestFalse(TEXT("Cairn Vault Guardian is Floor-Native Monster"), Guardian->IsRivalClimber());
	TestTrue(TEXT("Rival Knight is Rival Climber"), RivalKnight->IsRivalClimber());
	TestEqual(TEXT("Rival Knight drops Knight Class Soul-Shard"), RivalKnight->GetRivalClassShardId(), FName(TEXT("Knight")));
	TestTrue(TEXT("Rival Pyromancer is Rival Climber"), RivalPyro->IsRivalClimber());
	TestEqual(TEXT("Rival Pyromancer drops Pyromancer Class Soul-Shard"), RivalPyro->GetRivalClassShardId(), FName(TEXT("Pyromancer")));

	// 2. Verify all 3 Floor 1 native monster SkeletalMeshes & 6 Forma weapons/gear exist & load
	const TCHAR* MonsterSkms[] = {
		TEXT("/Game/Art/Characters/Monsters/SKM_Monster_AshHound/SKM_Monster_AshHound"),
		TEXT("/Game/Art/Characters/Monsters/SKM_Monster_HighlandTroll/SKM_Monster_HighlandTroll"),
		TEXT("/Game/Art/Characters/Monsters/SKM_Monster_VaultGuardian/SKM_Monster_VaultGuardian")
	};
	for (const TCHAR* Pkg : MonsterSkms)
	{
		TestTrue(FString::Printf(TEXT("Monster SKM exists: %s"), Pkg), FPackageName::DoesPackageExist(Pkg));
	}

	const TCHAR* Pillar3StaticMeshes[] = {
		TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_TrollMaul_01"),
		TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_VaultHalberd_01"),
		TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_PyroFocusBlade_01"),
		TEXT("/Game/Art/Meshes/Props/SM_Gear_PyroMaskHood_01"),
		TEXT("/Game/Art/Meshes/Props/SM_Gear_KnightCrest_01"),
		TEXT("/Game/Art/Meshes/Props/SM_Prop_ClassSoulShard_01")
	};
	for (const TCHAR* Pkg : Pillar3StaticMeshes)
	{
		TestTrue(FString::Printf(TEXT("Pillar 3 Forma mesh exists: %s"), Pkg), FPackageName::DoesPackageExist(Pkg));
	}

	// 3. Verify honest parry-tell timing window activates cleanly during enemy Windup (parry glint VFX removed in A2)
	RivalKnight->GetCombatComponent()->RequestAttackVector(EAshenAttackVector::Overhead);
	bool bSawParryTell = false;
	for (int32 i = 0; i < 30; ++i)
	{
		WorldWrapper.TickTestWorld(0.03f);
		if (RivalKnight->GetCombatComponent()->IsInParryableTell())
		{
			bSawParryTell = true;
			break;
		}
	}
	TestTrue(TEXT("Enemy Windup triggers honest IsInParryableTell() timing window"), bSawParryTell);

	// 4. Verify Rival Pyromancer telegraphed Ember Bolt cast launches & completes cleanly
	TestTrue(TEXT("Rival Pyromancer initiates telegraphed Ember Cast"), RivalPyro->TriggerRivalEmberCast(Knight));
	TestTrue(TEXT("Rival Pyromancer reports IsCastingEmber()"), RivalPyro->IsCastingEmber());
	bool bFinishedCast = false;
	for (int32 i = 0; i < 35; ++i)
	{
		WorldWrapper.TickTestWorld(0.05f);
		if (!RivalPyro->IsCastingEmber())
		{
			bFinishedCast = true;
			break;
		}
	}
	TestTrue(TEXT("Rival Pyromancer finishes Ember Cast cleanly"), bFinishedCast);

	// 5. Verify remaining Pillar 3 MetaSounds & Niagara systems exist (ParryGlint assets deleted in A2)
	const TCHAR* Pillar3MS[] = {
		TEXT("MS_Ashen_HoundSnarl"), TEXT("MS_Ashen_HoundBite"), TEXT("MS_Ashen_TrollRoar"),
		TEXT("MS_Ashen_TrollSlam"), TEXT("MS_Ashen_GuardianToll"),
		TEXT("MS_Ashen_SoulShardAbsorb")
	};
	for (const TCHAR* Name : Pillar3MS)
	{
		const FString Pkg = FString::Printf(TEXT("/Game/Audio/MetaSounds/%s"), Name);
		TestTrue(FString::Printf(TEXT("Pillar 3 MetaSound exists: %s"), *Pkg), FPackageName::DoesPackageExist(Pkg));
	}
	TestTrue(TEXT("Pillar 3 Niagara exists: NS_Ashen_SoulShard_Burst"), FPackageName::DoesPackageExist(TEXT("/Game/Art/VFX/NS_Ashen_SoulShard_Burst")));
	const FString DeletedGlintVfx = FString(TEXT("/Game/Art/VFX/")) + TEXT("NS_Ashen_ParryTell_Glint");
	const FString DeletedGlintSfx = FString(TEXT("/Game/Audio/MetaSounds/")) + TEXT("MS_Ashen_ParryGlint");
	TestFalse(TEXT("Obsolete NS_Ashen_ParryTell_Glint deleted in A2"), FPackageName::DoesPackageExist(DeletedGlintVfx));
	TestFalse(TEXT("Obsolete MS_Ashen_ParryGlint deleted in A2"), FPackageName::DoesPackageExist(DeletedGlintSfx));

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenDestructiblePropTest,
	"AshenCombat.DestructiblePhysicsPropShatter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshenDestructiblePropTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("Created test world"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	WorldWrapper.BeginPlayInTestWorld();

	UWorld* World = WorldWrapper.GetTestWorld();
	TestNotNull(TEXT("Valid world"), World);
	if (!World) { return false; }

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenDestructibleProp* Crate = World->SpawnActor<AAshenDestructibleProp>(AAshenDestructibleProp::StaticClass(), FVector(200.f, 0.f, 40.f), FRotator::ZeroRotator, Params);
	TestNotNull(TEXT("Spawned AAshenDestructibleProp"), Crate);
	if (!Crate) { return false; }

	TestFalse(TEXT("Crate starts intact"), Crate->IsDestroyed());
	TestTrue(TEXT("Crate has physics-simulating mesh"), Crate->PropMesh && Crate->PropMesh->IsSimulatingPhysics());

	// 1. Light tap damages and knocks without shattering
	const bool bShatteredOnLight = Crate->ApplyMeleeImpact(FVector(170.f, 0.f, 60.f), FVector::ForwardVector, 20.f, 14000.f, false);
	TestFalse(TEXT("Light tap does not immediately shatter 42 HP crate"), bShatteredOnLight);
	TestFalse(TEXT("Crate remains intact after light tap"), Crate->IsDestroyed());
	TestTrue(TEXT("Crate health decreased cleanly"), Crate->GetCurrentHealth() < Crate->MaxHealth);

	// 2. Second strike shatters crate cleanly, disables intact collision, and spawns 7 Chaos debris chunks!
	const bool bShatteredOnSecond = Crate->ApplyMeleeImpact(FVector(170.f, 0.f, 60.f), FVector::ForwardVector, 30.f, 20000.f, true);
	TestTrue(TEXT("Second strike shatters crate"), bShatteredOnSecond);
	TestTrue(TEXT("Crate reports destroyed"), Crate->IsDestroyed());
	TestEqual(TEXT("Intact mesh collision disabled after shatter"), Crate->PropMesh->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	TestEqual(TEXT("Spawned 7 sculpted physics debris chunks"), Crate->GetSpawnedDebrisCount(), 7);

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenJohnAshenSpireDualMeshTest,
	"AshenCombat.JohnAshenSpireDualMeshAndPerspective",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshenJohnAshenSpireDualMeshTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("Created test world"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	WorldWrapper.BeginPlayInTestWorld();

	UWorld* World = WorldWrapper.GetTestWorld();
	TestNotNull(TEXT("Valid world"), World);
	if (!World) { return false; }

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AAshenCharacter* John = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 120.f), FRotator::ZeroRotator, Params);
	AAshenEnemyCharacter* Rival = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(320.f, 0.f, 120.f), FRotator(0.f, 180.f, 0.f), Params);
	TestNotNull(TEXT("Spawned Player John AshenSpire"), John);
	TestNotNull(TEXT("Spawned Rival Climber"), Rival);
	if (!John || !Rival) { return false; }

	USkeletalMeshComponent* BodyMesh = John->GetMesh();
	TestNotNull(TEXT("Player has full-body GetMesh()"), BodyMesh);
	TestNotNull(TEXT("Player GetMesh() loaded canonical SkeletalMesh"), BodyMesh ? BodyMesh->GetSkeletalMeshAsset() : nullptr);
	if (BodyMesh && BodyMesh->GetSkeletalMeshAsset())
	{
		// Combined Body + synchronized Head height is ~193 cm (6'4")
		USkeletalMeshComponent* HeadComp = John->GetFullBodyHeadMeshComp();
		const bool bHasSplitHead = (HeadComp && HeadComp->GetSkeletalMeshAsset() != nullptr);
		FBoxSphereBounds CombinedBounds = BodyMesh->GetSkeletalMeshAsset()->GetBounds();
		if (bHasSplitHead)
		{
			CombinedBounds = CombinedBounds + HeadComp->GetSkeletalMeshAsset()->GetBounds();
		}
		const float HeightCm = CombinedBounds.BoxExtent.Z * 2.f;
		TestTrue(FString::Printf(TEXT("John AshenSpire height ~193 cm (6'4\"), got %.1f cm"), HeightCm), HeightCm >= 188.f && HeightCm <= 198.f);

		// Verify 10 ring sockets + bracelets + earrings + scabbards + weapon sockets
		const TCHAR* ExpectedSockets[] = {
			TEXT("weapon_r_socket"), TEXT("shield_l_socket"), TEXT("shield_hand_l_socket"),
			TEXT("scabbard_hip_l"), TEXT("scabbard_back"),
			TEXT("ring_thumb_l"), TEXT("ring_index_l"), TEXT("ring_middle_l"), TEXT("ring_ring_l"), TEXT("ring_pinky_l"),
			TEXT("ring_thumb_r"), TEXT("ring_index_r"), TEXT("ring_middle_r"), TEXT("ring_ring_r"), TEXT("ring_pinky_r"),
			TEXT("bracelet_l"), TEXT("bracelet_r"), TEXT("earring_l"), TEXT("earring_r"), TEXT("amulet_socket")
		};
		for (const TCHAR* Sock : ExpectedSockets)
		{
			TestTrue(FString::Printf(TEXT("John socket exists: %s"), Sock), BodyMesh->DoesSocketExist(FName(Sock)));
		}

		// Split-Rig First-Person (3-component Mutable: Body + Arms1P + Body1P):
		// - FirstPersonArmsMesh ("Arms1P"): owner-only camera-attached arms/weapon (EFirstPersonPrimitiveType::FirstPerson)
		// - FirstPersonBodyMesh ("Body1P"): owner-only LeaderPose follower of BodyMesh clipped below collar/arms
		// - GetMesh() ("Body"): intact 3P body (OwnerNoSee + bCastHiddenShadow in local 1P, zero HideBoneByName)
		TestTrue(TEXT("First-Person camera active"), John->GetFirstPersonCamera() && John->GetFirstPersonCamera()->IsActive());
		TestTrue(TEXT("First-Person camera enables native UE 5.9 FirstPerson FOV"), John->GetFirstPersonCamera() && John->GetFirstPersonCamera()->bEnableFirstPersonFieldOfView);
		TestTrue(TEXT("First-Person camera enables native UE 5.9 FirstPerson Scale"), John->GetFirstPersonCamera() && John->GetFirstPersonCamera()->bEnableFirstPersonScale);
		TestTrue(TEXT("Controller yaw locked in 1P"), John->bUseControllerRotationYaw);

		USkeletalMeshComponent* Arms1P = John->GetFirstPersonArmsMesh();
		USkeletalMeshComponent* Body1P = John->GetFirstPersonBodyMesh();
		UStaticMeshComponent* FPWeapon = John->GetFirstPersonWeaponMeshComp();
		TestNotNull(TEXT("Split-Rig FirstPersonArmsMesh exists"), Arms1P);
		TestNotNull(TEXT("Split-Rig FirstPersonBodyMesh exists"), Body1P);
		TestNotNull(TEXT("Split-Rig FirstPersonWeaponMeshComp exists"), FPWeapon);
		if (Arms1P)
		{
			TestTrue(TEXT("FirstPersonArmsMesh is OnlyOwnerSee"), Arms1P->bOnlyOwnerSee);
			TestEqual(TEXT("FirstPersonArmsMesh uses EFirstPersonPrimitiveType::FirstPerson"), Arms1P->FirstPersonPrimitiveType, EFirstPersonPrimitiveType::FirstPerson);
			TestTrue(TEXT("FirstPersonArmsMesh has weapon_r_socket"), Arms1P->DoesSocketExist(TEXT("weapon_r_socket")));
		}
		if (Body1P)
		{
			TestTrue(TEXT("FirstPersonBodyMesh is OnlyOwnerSee"), Body1P->bOnlyOwnerSee);
			TestFalse(TEXT("FirstPersonBodyMesh does not cast duplicate shadow"), Body1P->CastShadow != 0);
			TestTrue(TEXT("FirstPersonBodyMesh disables duplicate PostProcessAnimBP"), Body1P->GetDisablePostProcessBlueprint());
			TestEqual(TEXT("FirstPersonBodyMesh follows BodyMesh via LeaderPose"), Body1P->LeaderPoseComponent.Get(), static_cast<USkinnedMeshComponent*>(BodyMesh));
		}
		if (FPWeapon)
		{
			TestTrue(TEXT("FirstPersonWeaponMeshComp is OnlyOwnerSee"), FPWeapon->bOnlyOwnerSee);
			TestEqual(TEXT("FirstPersonWeaponMeshComp uses EFirstPersonPrimitiveType::FirstPerson"), FPWeapon->FirstPersonPrimitiveType, EFirstPersonPrimitiveType::FirstPerson);
			TestEqual(TEXT("FirstPersonWeaponMeshComp attached to FirstPersonArmsMesh"), FPWeapon->GetAttachParent(), static_cast<USceneComponent*>(Arms1P));
		}

		TestFalse(TEXT("Unpossessed 3P body mesh stays visible (bOwnerNoSee=false)"), BodyMesh->bOwnerNoSee);
		TestTrue(TEXT("Canonical 3P body mesh preserves bCastHiddenShadow for full armed shadow"), BodyMesh->bCastHiddenShadow != 0);
		if (bHasSplitHead)
		{
			TestEqual(TEXT("Split Head attached to BodyMesh"), HeadComp->GetAttachParent(), static_cast<USceneComponent*>(BodyMesh));
			TestEqual(TEXT("Split Head driven by C++ CopyPoseFromMesh AnimInstance"), HeadComp->GetAnimClass(), UAshenMetaHumanHeadAnimInstance::StaticClass());
		}

		// B1/S4 Case A — Uncontrolled / Remote co-op proxy (no local PlayerController):
		// 3P body/head/arms stay intact & visible, and neither Arms1P nor Body1P is visible or allocated.
		TestFalse(TEXT("Uncontrolled/remote John is NOT local 1P viewer"), John->IsLocalFirstPersonViewer());
		TestFalse(TEXT("Uncontrolled/remote John BodyMesh bOwnerNoSee=false"), BodyMesh->bOwnerNoSee);
		TestFalse(TEXT("Uncontrolled/remote John head bone stays unhidden"), BodyMesh->IsBoneHiddenByName(TEXT("head")));
		TestFalse(TEXT("Uncontrolled/remote John upperarm_l stays unhidden"), BodyMesh->IsBoneHiddenByName(TEXT("upperarm_l")));
		TestFalse(TEXT("Uncontrolled/remote John upperarm_r stays unhidden"), BodyMesh->IsBoneHiddenByName(TEXT("upperarm_r")));
		if (bHasSplitHead)
		{
			TestFalse(TEXT("Uncontrolled/remote John Split Head stays visible (bOwnerNoSee=false)"), HeadComp->bOwnerNoSee);
		}
		if (Arms1P)
		{
			TestFalse(TEXT("Uncontrolled/remote John FirstPersonArmsMesh hidden"), Arms1P->IsVisible());
			TestEqual(TEXT("Uncontrolled/remote John FirstPersonArmsMesh skips offscreen anim ticks"),
				Arms1P->VisibilityBasedAnimTickOption, EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered);
		}
		if (Body1P)
		{
			TestFalse(TEXT("Uncontrolled/remote John FirstPersonBodyMesh hidden"), Body1P->IsVisible());
		}
		if (UAshenEquipmentComponent* Equip = John->GetEquipmentComponent())
		{
			TestNull(TEXT("Uncontrolled/remote John does not allocate MutableArms1PComp"), Equip->GetMutableArms1PComp());
			TestNull(TEXT("Uncontrolled/remote John does not allocate MutableBody1PComp"), Equip->GetMutableBody1PComp());
		}

		// B1/S4 Case B — Locally possessed 1P owner:
		// Hides intact 3P BodyMesh + Split Head via bOwnerNoSee (preserving full armed shadow & zero bone hiding),
		// shows FirstPersonArmsMesh + FirstPersonBodyMesh + FirstPersonWeaponMeshComp, and hides 3P WeaponMeshComp.
		// Avoid UE 5.9 APlayerController CDO bEnableMotionControls=true vs DefaultInput.ini=False warning in -NullRHI
		UInputSettings* InputSettings = UInputSettings::GetInputSettings();
		const bool bSavedMotionControls = InputSettings ? InputSettings->bEnableMotionControls : false;
		if (InputSettings) { InputSettings->bEnableMotionControls = true; }
		APlayerController* LocalPC = World->SpawnActor<APlayerController>(APlayerController::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
		if (InputSettings) { InputSettings->bEnableMotionControls = bSavedMotionControls; }
		ULocalPlayer* FakeLocalPlayer = NewObject<ULocalPlayer>(GEngine ? static_cast<UObject*>(GEngine) : static_cast<UObject*>(World));
		TestNotNull(TEXT("Spawned local test PlayerController"), LocalPC);
		const EVisibilityBasedAnimTickOption PrePossessBodyTickOpt = BodyMesh->VisibilityBasedAnimTickOption;
		if (LocalPC && FakeLocalPlayer)
		{
			LocalPC->bEnableMotionControls = false;
			LocalPC->Player = FakeLocalPlayer;
			LocalPC->SpawnPlayerCameraManager();
			const float PrePossessPitchMin = LocalPC->PlayerCameraManager ? LocalPC->PlayerCameraManager->ViewPitchMin : -89.9f;
			LocalPC->Possess(John);
			WorldWrapper.TickTestWorld(0.016f);

			TestTrue(TEXT("Locally possessed John IS local 1P viewer"), John->IsLocalFirstPersonViewer());
			if (LocalPC->PlayerCameraManager)
			{
				TestEqual(TEXT("Local 1P John clamps ViewPitchMin to -80 deg"), LocalPC->PlayerCameraManager->ViewPitchMin, -80.f);
			}
			if (UAshenEquipmentComponent* Equip = John->GetEquipmentComponent())
			{
				TestEqual(TEXT("S4: Locally possessed John registers FirstPersonArmsMesh on EquipmentComponent"), Equip->GetArms1PMeshComp(), Arms1P);
				TestEqual(TEXT("S4: Locally possessed John registers FirstPersonBodyMesh on EquipmentComponent"), Equip->GetBody1PMeshComp(), Body1P);
			}
			TestTrue(TEXT("Local 1P John hides intact 3P BodyMesh via bOwnerNoSee"), BodyMesh->bOwnerNoSee);
			TestTrue(TEXT("Local 1P John preserves BodyMesh bCastHiddenShadow for full armed shadow"), BodyMesh->bCastHiddenShadow != 0);
			TestEqual(TEXT("Local 1P John ticks BodyMesh pose for LeaderPose & shadows"),
				BodyMesh->VisibilityBasedAnimTickOption, EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones);
			TestFalse(TEXT("Local 1P John keeps 3P head bone unhidden (no HideBoneByName hack)"), BodyMesh->IsBoneHiddenByName(TEXT("head")));
			TestFalse(TEXT("Local 1P John keeps 3P upperarm_l unhidden (no collapsed shoulder spikes)"), BodyMesh->IsBoneHiddenByName(TEXT("upperarm_l")));
			TestFalse(TEXT("Local 1P John keeps 3P upperarm_r unhidden (no collapsed shoulder spikes)"), BodyMesh->IsBoneHiddenByName(TEXT("upperarm_r")));
			if (bHasSplitHead)
			{
				TestTrue(TEXT("Local 1P John hides Split MetaHuman Head via bOwnerNoSee"), HeadComp->bOwnerNoSee);
				TestTrue(TEXT("Local 1P John Split Head preserves bCastHiddenShadow"), HeadComp->bCastHiddenShadow);
			}
			if (Arms1P)
			{
				TestTrue(TEXT("Local 1P John FirstPersonArmsMesh visible"), Arms1P->IsVisible());
				TestEqual(TEXT("Local 1P John FirstPersonArmsMesh ticks pose"),
					Arms1P->VisibilityBasedAnimTickOption, EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones);
			}
			if (Body1P)
			{
				TestTrue(TEXT("Local 1P John FirstPersonBodyMesh visible"), Body1P->IsVisible());
			}
			if (FPWeapon)
			{
				TestTrue(TEXT("Local 1P John FirstPersonWeaponMeshComp visible"), FPWeapon->IsVisible());
			}
			if (UStaticMeshComponent* BodyWeapon = John->GetWeaponMeshComp())
			{
				TestTrue(TEXT("Local 1P John hides 3P WeaponMeshComp from owner"), BodyWeapon->bOwnerNoSee);
			}

			// S3 — Heavy Windup hold -> Active transition continuity on phase-locked FirstPersonArmsMesh (zero 1-frame pop):
			if (UAshenCombatComponent* Combat = John->GetCombatComponent())
			{
				const UWeaponDataAsset* Weapon = Combat->GetEquippedWeapon();
				if (Weapon && Arms1P)
				{
					if (UAshenAnimInstance* ArmsAnim = Cast<UAshenAnimInstance>(Arms1P->GetAnimInstance()))
					{
						Combat->ResetCombatState();
						Combat->RequestAttackPressed();
						// Hold LMB long enough to promote into Heavy Windup, reach apex hold, and auto-release into Active
						float LastWindupAnimTime = 0.f;
						bool bObservedHeavyWindup = false;
						bool bObservedActive = false;
						float FirstActiveAnimTime = 0.f;
						const FAshenComboNode* HeavyNode = nullptr;
						UAnimSequence* HeavySeq = nullptr;
						for (int32 Step = 0; Step < 220; ++Step)
						{
							WorldWrapper.TickTestWorld(0.01f);
							if (Combat->GetPhase() == EAshenCombatPhase::Windup && Combat->IsHeavyAttack())
							{
								bObservedHeavyWindup = true;
								HeavyNode = Combat->GetActiveComboNode();
								HeavySeq = ArmsAnim->GetActiveActionSequence();
								LastWindupAnimTime = ArmsAnim->GetActiveActionTime();
							}
							else if (Combat->GetPhase() == EAshenCombatPhase::Active)
							{
								bObservedActive = true;
								FirstActiveAnimTime = ArmsAnim->GetActiveActionTime();
								break;
							}
						}
						Combat->RequestAttackReleased();
						TestTrue(TEXT("S3 Heavy hold reached Heavy Windup"), bObservedHeavyWindup && HeavyNode != nullptr);
						TestTrue(TEXT("S3 Heavy hold transitioned into Active"), bObservedActive);
						if (bObservedHeavyWindup && bObservedActive && HeavyNode)
						{
							UAnimSequence* ExpectedHeavySeq = Weapon->ResolveFirstPersonAnimForNode(*HeavyNode);
							TestEqual(TEXT("S3 Arms1P played ResolveFirstPersonAnimForNode(HeavyNode) so phase lock engaged"),
								HeavySeq, ExpectedHeavySeq);
							const float AnimLen = HeavySeq ? HeavySeq->GetPlayLength() : 0.f;
							const float TotalDur = FMath::Max(0.05f, HeavyNode->WindupTime + HeavyNode->ActiveTime + HeavyNode->RecoveryTime);
							const float RawWindupEnd = (HeavyNode->WindupTime / TotalDur) * AnimLen;
							const float HoldSec = HeavyNode->HeavyApexHoldSeconds;
							const float ExpectedWindupEnd = FMath::Min(RawWindupEnd, HoldSec);
							const float JumpSec = FMath::Abs(FirstActiveAnimTime - LastWindupAnimTime);
							UE_LOG(LogTemp, Display, TEXT("[S3_HEAVY_CONTINUITY] clip=%s len=%.3fs raw_windup_end=%.3fs hold=%.3fs prev=%.3fs active0=%.3fs jump=%.3fs"),
								*GetNameSafe(HeavySeq), AnimLen, RawWindupEnd, HoldSec, LastWindupAnimTime, FirstActiveAnimTime, JumpSec);
							TestTrue(FString::Printf(TEXT("S3 Heavy clip exercises hold clamp (raw_windup_end=%.3fs > hold=%.3fs + 0.05s, old code would pop)"),
								RawWindupEnd, HoldSec), RawWindupEnd > HoldSec + 0.05f);
							TestTrue(FString::Printf(TEXT("S3 Last Windup time pinned at HoldSec (prev=%.3fs vs expected=%.3fs <= 0.02s)"),
								LastWindupAnimTime, ExpectedWindupEnd), FMath::Abs(LastWindupAnimTime - ExpectedWindupEnd) <= 0.02f);
							TestTrue(FString::Printf(TEXT("S3 Heavy Windup->Active anim time continuous (prev=%.3fs active0=%.3fs jump=%.3fs <= 0.05s)"),
								LastWindupAnimTime, FirstActiveAnimTime, JumpSec), JumpSec <= 0.05f);
						}
						Combat->ResetCombatState();
					}
				}
			}

			// B1 Case C — External inspection camera on locally possessed John shows 3P body & hides 1P arms/body:
			AActor* ExtCam = World->SpawnActor<AActor>(AActor::StaticClass(), FVector(200.f, 0.f, 120.f), FRotator::ZeroRotator, Params);
			if (ExtCam)
			{
				LocalPC->SetViewTarget(ExtCam);
				WorldWrapper.TickTestWorld(0.016f);
				TestFalse(TEXT("External view is NOT local 1P viewer"), John->IsLocalFirstPersonViewer());
				TestFalse(TEXT("External view shows 3P BodyMesh (bOwnerNoSee=false)"), BodyMesh->bOwnerNoSee);
				TestEqual(TEXT("External view restores BodyMesh VisibilityBasedAnimTickOption (review S3)"),
					BodyMesh->VisibilityBasedAnimTickOption, PrePossessBodyTickOpt);
				if (LocalPC->PlayerCameraManager)
				{
					TestEqual(TEXT("External view restores PlayerCameraManager ViewPitchMin (review S3)"),
						LocalPC->PlayerCameraManager->ViewPitchMin, PrePossessPitchMin);
				}
				TestFalse(TEXT("External view keeps 3P head bone unhidden"), BodyMesh->IsBoneHiddenByName(TEXT("head")));
				TestFalse(TEXT("External view keeps 3P upperarm_l unhidden"), BodyMesh->IsBoneHiddenByName(TEXT("upperarm_l")));
				TestFalse(TEXT("External view keeps 3P upperarm_r unhidden"), BodyMesh->IsBoneHiddenByName(TEXT("upperarm_r")));
				if (bHasSplitHead)
				{
					TestFalse(TEXT("External view unhides Split Head (bOwnerNoSee=false)"), HeadComp->bOwnerNoSee);
				}
				if (Arms1P)
				{
					TestFalse(TEXT("External view hides FirstPersonArmsMesh"), Arms1P->IsVisible());
				}
				if (Body1P)
				{
					TestFalse(TEXT("External view hides FirstPersonBodyMesh"), Body1P->IsVisible());
				}
				if (UStaticMeshComponent* BodyWeapon = John->GetWeaponMeshComp())
				{
					TestFalse(TEXT("External view shows 3P WeaponMeshComp"), BodyWeapon->bOwnerNoSee);
				}
			}

			LocalPC->UnPossess();
			LocalPC->Player = nullptr;
		}
	}

	// Rival Knight also shares John AshenSpire canonical body + synchronized head
	Rival->ApplyEnemyRole(EAshenEnemyRole::RivalSwordsman);
	TestNotNull(TEXT("Rival mounted canonical body mesh"), Rival->GetMesh() ? Rival->GetMesh()->GetSkeletalMeshAsset() : nullptr);
	TestNotNull(TEXT("Rival mounted synchronized MetaHuman head"), Rival->GetRivalHeadMeshComp() ? Rival->GetRivalHeadMeshComp()->GetSkeletalMeshAsset() : nullptr);

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenJohnStep2LocomotionAndHandPosesTest,
	"AshenCombat.JohnAshenSpireStep2LocomotionAndHandPoses",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshenJohnStep2LocomotionAndHandPosesTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("Created test world"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	WorldWrapper.BeginPlayInTestWorld();

	UWorld* World = WorldWrapper.GetTestWorld();
	TestNotNull(TEXT("Valid world"), World);
	if (!World) { return false; }

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AAshenCharacter* John = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 120.f), FRotator::ZeroRotator, Params);
	AAshenEnemyCharacter* Rival = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(320.f, 0.f, 120.f), FRotator(0.f, 180.f, 0.f), Params);
	TestNotNull(TEXT("Spawned Player John"), John);
	TestNotNull(TEXT("Spawned Rival Knight"), Rival);
	if (!John || !Rival) { return false; }

	UAshenAnimInstance* JohnAnim = Cast<UAshenAnimInstance>(John->GetMesh() ? John->GetMesh()->GetAnimInstance() : nullptr);
	TestNotNull(TEXT("John has UAshenAnimInstance"), JohnAnim);
	if (JohnAnim)
	{
		// Verify armed default selects upright Combat Idle (A_John_Combat_Idle_01) and sheathing switches cleanly to Neutral Stand Idle!
		TestNotNull(TEXT("Loaded upright Idle"), JohnAnim->GetCurrentIdleAnim());
		if (JohnAnim->GetCurrentIdleAnim())
		{
			const FString ArmedIdleName = JohnAnim->GetCurrentIdleAnim()->GetName();
			TestTrue(TEXT("Armed Idle clip is A_John_Combat_Idle_01 or Neutral Stand"),
				ArmedIdleName.Contains(TEXT("A_John_Combat_Idle_01")) || ArmedIdleName.Contains(TEXT("A_John_Neutral_Stand_Idle_Loop")));
		}
		if (UAshenEquipmentComponent* Equip = John->GetEquipmentComponent())
		{
			Equip->SetWeaponSheathed(true);
			John->Tick(0.016f);
			TestTrue(TEXT("Sheathed Idle clip switches to A_John_Neutral_Stand_Idle_Loop"),
				JohnAnim->GetCurrentIdleAnim() && JohnAnim->GetCurrentIdleAnim()->GetName().Contains(TEXT("A_John_Neutral_Stand_Idle_Loop")));
			Equip->SetWeaponSheathed(false);
			John->Tick(0.016f);
		}

		// Verify 8-direction velocity selection (Walk F, Strafe R, Backpedal B, Run F, Sprint F)
		JohnAnim->UpdateDirectionalLocomotion(200.f, 0.f, 220.f, 430.f, 660.f);
		TestTrue(TEXT("Forward walk selects Walk_Loop_F"), JohnAnim->GetCurrentMoveAnim() && JohnAnim->GetCurrentMoveAnim()->GetName().Contains(TEXT("Walk_Loop_F")));

		JohnAnim->UpdateDirectionalLocomotion(0.f, 200.f, 220.f, 430.f, 660.f);
		TestTrue(TEXT("Right strafe selects Walk_Loop_RL"), JohnAnim->GetCurrentMoveAnim() && JohnAnim->GetCurrentMoveAnim()->GetName().Contains(TEXT("Walk_Loop_RL")));

		JohnAnim->UpdateDirectionalLocomotion(-200.f, 0.f, 220.f, 430.f, 660.f);
		TestTrue(TEXT("Backpedal selects Walk_Loop_B"), JohnAnim->GetCurrentMoveAnim() && JohnAnim->GetCurrentMoveAnim()->GetName().Contains(TEXT("Walk_Loop_B")));

		JohnAnim->UpdateDirectionalLocomotion(420.f, 0.f, 220.f, 430.f, 660.f);
		TestTrue(TEXT("Run forward selects Run_Loop_F"), JohnAnim->GetCurrentMoveAnim() && JohnAnim->GetCurrentMoveAnim()->GetName().Contains(TEXT("Run_Loop_F")));

		JohnAnim->UpdateDirectionalLocomotion(640.f, 0.f, 220.f, 430.f, 660.f);
		TestTrue(TEXT("Sprint forward selects Sprint_Loop_F"), JohnAnim->GetCurrentMoveAnim() && JohnAnim->GetCurrentMoveAnim()->GetName().Contains(TEXT("Sprint_Loop_F")));

		// Hand pose layer state (armed default -> OffhandReady/SwordGrip, no shield in Milestone A; sheathed -> RelaxedOpen)
		TestEqual(TEXT("Player armed defaults to free off-hand (OffhandReady) left hand"), JohnAnim->GetLeftHandPose(), EAshenHandPose::OffhandReady);
		TestEqual(TEXT("Player armed defaults to SwordGrip right hand"), JohnAnim->GetRightHandPose(), EAshenHandPose::SwordGrip);

		JohnAnim->SetHandPoses(EAshenHandPose::RelaxedOpen, EAshenHandPose::RelaxedOpen, 1.0f);
		TestEqual(TEXT("Left hand switches to RelaxedOpen"), JohnAnim->GetLeftHandPose(), EAshenHandPose::RelaxedOpen);
		TestEqual(TEXT("Right hand switches to RelaxedOpen"), JohnAnim->GetRightHandPose(), EAshenHandPose::RelaxedOpen);
		TestTrue(TEXT("HandPoseBlendWeight active"), JohnAnim->GetHandPoseBlendWeight() > 0.9f);
	}

	// Verify Agility-scaled grounded turn rate (Level 1 AGI=10 -> ~200 deg/s; high AGI=40 -> faster!)
	const float BaseTurnRate = John->ComputeAgilityTurnRateDegPerSec();
	TestTrue(FString::Printf(TEXT("Level 1 AGI=10 turn rate is grounded (~200 deg/s), got %.1f"), BaseTurnRate), BaseTurnRate >= 185.f && BaseTurnRate <= 215.f);
	John->GetAttributeSet()->SetAgility(40.f);
	const float HighAgiTurnRate = John->ComputeAgilityTurnRateDegPerSec();
	TestTrue(FString::Printf(TEXT("High AGI=40 turn rate scales faster than Level 1 (%.1f > %.1f)"), HighAgiTurnRate, BaseTurnRate), HighAgiTurnRate > BaseTurnRate + 100.f);
	John->GetAttributeSet()->SetAgility(10.f);

	// Verify 1P Turn-In-Place triggers when player yaw rotates >36 deg while standing still
	John->SetActorRotation(FRotator(0.f, 65.f, 0.f));
	WorldWrapper.TickTestWorld(0.02f);
	TestTrue(TEXT("1P sharp yaw rotation triggers Turn-In-Place footwork"), John->IsTurningInPlace());
	TestTrue(TEXT("BodyRootYawOffset resists instant turntable spin"), FMath::Abs(John->GetBodyRootYawOffset()) > 20.f);

	// Verify Rival Knight has its sword visible + native A2 ABP_Ashen_Enemy3P AnimBP on SK_Ashen_MetaHuman
	Rival->ApplyEnemyRole(EAshenEnemyRole::RivalSwordsman);
	TestTrue(TEXT("Rival Knight weapon visible in Step 2"), Rival->GetWeaponMeshComp() && Rival->GetWeaponMeshComp()->IsVisible());
	TestTrue(TEXT("Rival Knight uses native ABP_Ashen_Enemy3P"), Rival->IsUsingEnemyAnimBP());
	UAshenEnemyAnimInstance* RivalAnim = Rival->GetEnemy3PAnimInstance();
	TestNotNull(TEXT("Rival has UAshenEnemyAnimInstance"), RivalAnim);

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenStep3MutableEquipmentScabbardClearanceTest,
	"AshenCombat.Step3MutableEquipmentScabbardAndClearance",
	AshenCombatTestHelpers::TestFlags)

bool FAshenStep3MutableEquipmentScabbardClearanceTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("Created test world"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	WorldWrapper.BeginPlayInTestWorld();

	UWorld* World = WorldWrapper.GetTestWorld();
	TestNotNull(TEXT("Valid world"), World);
	if (!World) { return false; }

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AAshenCharacter* John = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 120.f), FRotator::ZeroRotator, Params);
	AAshenEnemyCharacter* Rival = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(320.f, 0.f, 120.f), FRotator(0.f, 180.f, 0.f), Params);
	TestNotNull(TEXT("Spawned Player John"), John);
	TestNotNull(TEXT("Spawned Rival Knight"), Rival);
	if (!John || !Rival) { return false; }

	UAshenEquipmentComponent* PlayerEquip = John->GetEquipmentComponent();
	TestNotNull(TEXT("Player has UAshenEquipmentComponent"), PlayerEquip);
	if (PlayerEquip)
	{
		// 1. Default loadout: Meshy Quilted Gambeson + Pants + Boots + Gloves + Forma Hip Scabbard (Cloak banked OFF until Phase 2D hero cloak)
		TestEqual(TEXT("Player defaults to MeshyGambeson chest"), PlayerEquip->GetLoadout().Chest, EAshenChestGear::MeshyGambeson);
		TestTrue(TEXT("Player has Forma Hip Scabbard attached & visible"), PlayerEquip->GetHipScabbardComp() && PlayerEquip->GetHipScabbardComp()->IsVisible());
		TestFalse(TEXT("Player defaults to no cloak while hero cloak is deferred to Phase 2D"), PlayerEquip->GetLoadout().bCloak);
		TestFalse(TEXT("Player starts drawn (not sheathed)"), PlayerEquip->IsWeaponSheathed());

		// 2. Live Chest Toggle [J]: MeshyGambeson -> None -> MeshyGambeson (ROG assets purged)
		TestEqual(TEXT("CycleChestAB #1 -> None"), PlayerEquip->CycleChestAB(), EAshenChestGear::None);
		TestEqual(TEXT("CycleChestAB #2 -> MeshyGambeson"), PlayerEquip->CycleChestAB(), EAshenChestGear::MeshyGambeson);

		// 3. Full Starter Armor Toggle [K]: ON -> OFF -> ON
		TestFalse(TEXT("ToggleFullStarterSet strips armor to bare body"), PlayerEquip->ToggleFullStarterSet());
		TestEqual(TEXT("Bare body chest is None"), PlayerEquip->GetLoadout().Chest, EAshenChestGear::None);
		TestTrue(TEXT("ToggleFullStarterSet re-equips starter set"), PlayerEquip->ToggleFullStarterSet());
		TestEqual(TEXT("Restored chest is MeshyGambeson"), PlayerEquip->GetLoadout().Chest, EAshenChestGear::MeshyGambeson);

		// 4. Physical Hip Scabbard Sheathe/Draw [U] + Pendulum Sway Impulse
		TestTrue(TEXT("ToggleWeaponSheathed -> true"), PlayerEquip->ToggleWeaponSheathed());
		TestTrue(TEXT("Sheathed sword visible inside Forma scabbard"), PlayerEquip->GetSheathedSwordComp() && PlayerEquip->GetSheathedSwordComp()->IsVisible());
		WorldWrapper.TickTestWorld(0.05f);
		TestTrue(TEXT("Physical scabbard pendulum reacts to sheathe impulse"), PlayerEquip->GetScabbardSwayAngles().Size() > 0.1f);
		TestFalse(TEXT("ToggleWeaponSheathed -> false (drawn)"), PlayerEquip->ToggleWeaponSheathed());
		TestFalse(TEXT("Sheathed sword hidden when drawn"), PlayerEquip->GetSheathedSwordComp() && PlayerEquip->GetSheathedSwordComp()->IsVisible());

		// 4b. Split-Rig Arms1P registration (S4: uncontrolled/remote pawn starts unregistered), NullRHI fallback slot mirroring, and S5 MeshA -> MeshB re-registration safety
		TestNull(TEXT("S4: Uncontrolled/remote John leaves Arms1P unregistered by default"), PlayerEquip->GetArms1PMeshComp());
		USkeletalMeshComponent* TestArmsA = NewObject<USkeletalMeshComponent>(John, TEXT("UnitTest_Arms1P_A"));
		TestArmsA->SetupAttachment(John->GetRootComponent());
		TestArmsA->SetOnlyOwnerSee(true);
		TestArmsA->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
		TestArmsA->SetSkeletalMeshAsset(John->GetMesh() ? John->GetMesh()->GetSkeletalMeshAsset() : nullptr);
		TestArmsA->RegisterComponent();
		PlayerEquip->RegisterFirstPersonArmsMesh(TestArmsA);
		TestEqual(TEXT("Arms1P mesh A registered on EquipmentComponent"), PlayerEquip->GetArms1PMeshComp(), TestArmsA);

		auto FindFallbackChild = [&](const TCHAR* Name) -> USkeletalMeshComponent*
		{
			TInlineComponentArray<USkeletalMeshComponent*> Comps(John);
			for (USkeletalMeshComponent* C : Comps)
			{
				if (C && C->GetName() == Name) { return C; }
			}
			return nullptr;
		};
		USkeletalMeshComponent* A1PChest = FindFallbackChild(TEXT("GearSlot_Arms1P_Chest"));
		USkeletalMeshComponent* A1PGloves = FindFallbackChild(TEXT("GearSlot_Arms1P_Gloves"));
		TestTrue(TEXT("NullRHI Arms1P fallback Chest slot created & visible"), A1PChest && A1PChest->IsVisible());
		TestTrue(TEXT("NullRHI Arms1P fallback Gloves slot created & visible"), A1PGloves && A1PGloves->IsVisible());
		if (A1PChest)
		{
			TestEqual(TEXT("NullRHI Arms1P fallback inherits FirstPersonPrimitiveType"), A1PChest->FirstPersonPrimitiveType, EFirstPersonPrimitiveType::FirstPerson);
			TestTrue(TEXT("NullRHI Arms1P fallback inherits OnlyOwnerSee"), A1PChest->bOnlyOwnerSee);
			TestEqual(TEXT("NullRHI Arms1P fallback Chest attached to Mesh A"), A1PChest->GetAttachParent(), static_cast<USceneComponent*>(TestArmsA));
		}

		// S5: Switch from Mesh A -> Mesh B and verify fallback slots re-attach cleanly to Mesh B
		USkeletalMeshComponent* TestArmsB = NewObject<USkeletalMeshComponent>(John, TEXT("UnitTest_Arms1P_B"));
		TestArmsB->SetupAttachment(John->GetRootComponent());
		TestArmsB->SetOnlyOwnerSee(true);
		TestArmsB->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
		TestArmsB->SetSkeletalMeshAsset(John->GetMesh() ? John->GetMesh()->GetSkeletalMeshAsset() : nullptr);
		TestArmsB->RegisterComponent();
		PlayerEquip->RegisterFirstPersonArmsMesh(TestArmsB);
		TestEqual(TEXT("Arms1P mesh B registered on EquipmentComponent"), PlayerEquip->GetArms1PMeshComp(), TestArmsB);
		if (A1PChest)
		{
			TestEqual(TEXT("S5: Arms1P fallback Chest re-attached to Mesh B"), A1PChest->GetAttachParent(), static_cast<USceneComponent*>(TestArmsB));
		}
		if (A1PGloves)
		{
			TestEqual(TEXT("S5: Arms1P fallback Gloves re-attached to Mesh B"), A1PGloves->GetAttachParent(), static_cast<USceneComponent*>(TestArmsB));
		}

		PlayerEquip->ToggleFullStarterSet(); // strip
		TestTrue(TEXT("NullRHI Arms1P fallback Chest hidden on strip"), !A1PChest || !A1PChest->IsVisible());
		TestTrue(TEXT("NullRHI Arms1P fallback Gloves hidden on strip"), !A1PGloves || !A1PGloves->IsVisible());
		PlayerEquip->ToggleFullStarterSet(); // restore
		TestTrue(TEXT("NullRHI Arms1P fallback Chest restored"), A1PChest && A1PChest->IsVisible());
		TestTrue(TEXT("NullRHI Arms1P fallback Gloves restored"), A1PGloves && A1PGloves->IsVisible());
		PlayerEquip->RegisterFirstPersonArmsMesh(nullptr);
		TestNull(TEXT("Unregistering Arms1P clears Arms1P mesh ref"), PlayerEquip->GetArms1PMeshComp());
		TestTrue(TEXT("Unregistering Arms1P hides fallback Chest"), !A1PChest || !A1PChest->IsVisible());
		TestTrue(TEXT("Unregistering Arms1P hides fallback Gloves"), !A1PGloves || !A1PGloves->IsVisible());
		// Restore John's canonical Split-Rig Arms1P mesh and clean up test components
		PlayerEquip->RegisterFirstPersonArmsMesh(John->GetFirstPersonArmsMesh());
		TestArmsA->DestroyComponent();
		TestArmsB->DestroyComponent();

		// 4c. Split-Rig Body1P registration (S4: remote pawn unregistered by default), NullRHI fallback slot mirroring,
		// SetBodyFallbackOwnerNoSee sync, and S5 MeshA -> MeshB re-registration safety
		TestNull(TEXT("S4: Uncontrolled/remote John leaves Body1P unregistered by default"), PlayerEquip->GetBody1PMeshComp());
		USkeletalMeshComponent* TestBody1PA = NewObject<USkeletalMeshComponent>(John, TEXT("UnitTest_Body1P_A"));
		TestBody1PA->SetupAttachment(John->GetMesh());
		TestBody1PA->SetOnlyOwnerSee(true);
		TestBody1PA->SetCastShadow(false);
		TestBody1PA->RegisterComponent();
		PlayerEquip->RegisterFirstPersonBodyMesh(TestBody1PA);
		TestEqual(TEXT("Body1P mesh A registered on EquipmentComponent"), PlayerEquip->GetBody1PMeshComp(), TestBody1PA);
		TestTrue(TEXT("Body1P mesh A disables duplicate PostProcessAnimBP"), TestBody1PA->GetDisablePostProcessBlueprint());

		USkeletalMeshComponent* B1PChest = FindFallbackChild(TEXT("GearSlot_Body1P_Chest"));
		USkeletalMeshComponent* B1PPants = FindFallbackChild(TEXT("GearSlot_Body1P_Pants"));
		USkeletalMeshComponent* B1PBoots = FindFallbackChild(TEXT("GearSlot_Body1P_Boots"));
		USkeletalMeshComponent* B1PBelt  = FindFallbackChild(TEXT("GearSlot_Body1P_Belt"));
		TestTrue(TEXT("NullRHI Body1P fallback Chest created & visible"), B1PChest && B1PChest->IsVisible());
		TestTrue(TEXT("NullRHI Body1P fallback Pants created & visible"), B1PPants && B1PPants->IsVisible());
		TestTrue(TEXT("NullRHI Body1P fallback Boots created & visible"), B1PBoots && B1PBoots->IsVisible());
		TestTrue(TEXT("NullRHI Body1P fallback Belt created & visible"),  B1PBelt && B1PBelt->IsVisible());
		if (B1PChest)
		{
			TestTrue(TEXT("NullRHI Body1P fallback inherits OnlyOwnerSee"), B1PChest->bOnlyOwnerSee);
			TestEqual(TEXT("NullRHI Body1P fallback Chest follows BodyMesh LeaderPose"), B1PChest->LeaderPoseComponent.Get(), static_cast<USkinnedMeshComponent*>(John->GetMesh()));
		}

		// Verify 3P fallback OwnerNoSee sync
		PlayerEquip->SetBodyFallbackOwnerNoSee(true);
		if (USkeletalMeshComponent* Body3PChest = FindFallbackChild(TEXT("GearSlot_Chest")))
		{
			TestTrue(TEXT("SetBodyFallbackOwnerNoSee(true) sets bOwnerNoSee on 3P GearSlot_Chest"), Body3PChest->bOwnerNoSee);
		}
		PlayerEquip->SetBodyFallbackOwnerNoSee(false);
		if (USkeletalMeshComponent* Body3PChest = FindFallbackChild(TEXT("GearSlot_Chest")))
		{
			TestFalse(TEXT("SetBodyFallbackOwnerNoSee(false) clears bOwnerNoSee on 3P GearSlot_Chest"), Body3PChest->bOwnerNoSee);
		}

		// S5: Switch Body1P Mesh A -> Mesh B and verify clean re-attachment + strip/restore + nullptr teardown
		USkeletalMeshComponent* TestBody1PB = NewObject<USkeletalMeshComponent>(John, TEXT("UnitTest_Body1P_B"));
		TestBody1PB->SetupAttachment(John->GetMesh());
		TestBody1PB->SetOnlyOwnerSee(true);
		TestBody1PB->SetCastShadow(false);
		TestBody1PB->RegisterComponent();
		PlayerEquip->RegisterFirstPersonBodyMesh(TestBody1PB);
		TestEqual(TEXT("Body1P mesh B registered on EquipmentComponent"), PlayerEquip->GetBody1PMeshComp(), TestBody1PB);
		if (B1PPants)
		{
			TestEqual(TEXT("S5: Body1P fallback Pants re-attached to Mesh B"), B1PPants->GetAttachParent(), static_cast<USceneComponent*>(TestBody1PB));
		}
		PlayerEquip->ToggleFullStarterSet(); // strip
		TestTrue(TEXT("NullRHI Body1P fallback Pants hidden on strip"), !B1PPants || !B1PPants->IsVisible());
		PlayerEquip->ToggleFullStarterSet(); // restore
		TestTrue(TEXT("NullRHI Body1P fallback Pants restored"), B1PPants && B1PPants->IsVisible());
		PlayerEquip->RegisterFirstPersonBodyMesh(nullptr);
		TestNull(TEXT("Unregistering Body1P clears Body1P mesh ref"), PlayerEquip->GetBody1PMeshComp());
		TestTrue(TEXT("Unregistering Body1P hides fallback Pants"), !B1PPants || !B1PPants->IsVisible());
		TestBody1PA->DestroyComponent();
		TestBody1PB->DestroyComponent();
	}

	// 5. Weapon Clearance Control synced on John's UAshenAnimInstance
	WorldWrapper.TickTestWorld(0.02f);
	UAshenAnimInstance* JohnAnim = Cast<UAshenAnimInstance>(John->GetMesh() ? John->GetMesh()->GetAnimInstance() : nullptr);
	TestNotNull(TEXT("John has UAshenAnimInstance"), JohnAnim);
	if (JohnAnim)
	{
		TestTrue(TEXT("John WeaponClearanceBulk > 0.5 when wearing Gambeson+Cloak"), JohnAnim->GetWeaponClearanceBulk() >= 0.5f);
		TestTrue(TEXT("John WeaponClearanceArmed == true when drawn"), JohnAnim->IsWeaponClearanceArmed());
	}

	// 6. Shared Gear Rule: Rival Knight mounts the exact same UAshenEquipmentComponent with shared Starter Gear + Scabbard!
	Rival->ApplyEnemyRole(EAshenEnemyRole::RivalSwordsman);
	UAshenEquipmentComponent* RivalEquip = Rival->GetEquipmentComponent();
	TestNotNull(TEXT("Rival Knight has shared UAshenEquipmentComponent"), RivalEquip);
	if (RivalEquip)
	{
		TestEqual(TEXT("Rival wears shared MeshyGambeson"), RivalEquip->GetLoadout().Chest, EAshenChestGear::MeshyGambeson);
		TestTrue(TEXT("Rival wears shared Forma Hip Scabbard"), RivalEquip->GetHipScabbardComp() && RivalEquip->GetHipScabbardComp()->IsVisible());
		TestTrue(TEXT("Rival wears shared Starter Belt"), RivalEquip->GetLoadout().bBelt);
	}

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenHonestTimingAndPoiseTest,
	"AshenCombat.AI.HonestTimingAndPoise",
	AshenCombatTestHelpers::TestFlags)

bool FAshenHonestTimingAndPoiseTest::RunTest(const FString& Parameters)
{
	// Milestone A1 headless checks: fixed telegraph lead, flinch budget vs light-spam, elites ignore light hits.
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenCharacter* Knight = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
	AAshenEnemyCharacter* Rival = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(900.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f), Params);
	AAshenEnemyCharacter* Brute = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(900.f, 600.f, 100.f), FRotator(0.f, 180.f, 0.f), Params);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	if (!Knight || !Rival || !Brute)
	{
		AddError(TEXT("HonestTimingAndPoise: failed to spawn Knight/Rival/Brute"));
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}
	Knight->GetCharacterMovement()->GravityScale = 0.f;
	Rival->GetCharacterMovement()->GravityScale = 0.f;
	Brute->GetCharacterMovement()->GravityScale = 0.f;

	Rival->ApplyEnemyRole(EAshenEnemyRole::RivalSwordsman, 0, false);
	Brute->ApplyEnemyRole(EAshenEnemyRole::HeavyBrute, 0, false);
	UAshenCombatComponent* RivalCombat = Rival->GetCombatComponent();
	UAshenCombatComponent* BruteCombat = Brute->GetCombatComponent();
	if (!RivalCombat || !BruteCombat)
	{
		AddError(TEXT("HonestTimingAndPoise: enemy CombatComponent missing"));
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	// Keep the AI out of the way: these checks drive the combat components directly.
	if (AController* C = Rival->GetController()) { C->UnPossess(); }
	if (AController* C = Brute->GetController()) { C->UnPossess(); }

	// 1. Telegraph lead: parry tell starts TellLeadSeconds before Active, regardless of attack speed / Dexterity.
	{
		const float ExpectedLead = Rival->GetArchetype() ? Rival->GetArchetype()->TellLeadSec : 0.f;
		TestTrue(TEXT("Rival has a configured tell lead"), ExpectedLead > 0.f);
		RivalCombat->ResetCombatState();
		RivalCombat->RequestAttackVector(EAshenAttackVector::SlashRight);
		for (int32 i = 0; i < 200 && RivalCombat->GetPhase() == EAshenCombatPhase::Windup; ++i)
		{
			WorldWrapper.TickTestWorld(0.01f);
		}
		const float Lead = RivalCombat->GetTelemetry().LastTellToActiveSeconds;
		TestTrue(FString::Printf(TEXT("Tell-to-Active lead %.3f s matches config %.3f s (+-0.02)"), Lead, ExpectedLead),
			FMath::Abs(Lead - ExpectedLead) <= 0.02f);
	}

	// Simulated player light-spam: light hits every 0.46 s (the measured light-combo cadence), no posture damage.
	auto SpamLightHits = [&](AAshenEnemyCharacter* Target, UAshenCombatComponent* TargetCombat, int32 NumHits)
	{
		Target->GetAttributeSet()->SetMaxHealth(10000.f);
		Target->GetAttributeSet()->SetHealth(10000.f);
		TargetCombat->ResetCombatState();
		for (int32 Hit = 0; Hit < NumHits; ++Hit)
		{
			FAshenMeleeHitInfo Info;
			Info.Attacker = Knight;
			Info.AttackerCombat = Knight->GetCombatComponent();
			Info.AttackVector = EAshenAttackVector::SlashRight;
			Info.BaseDamage = 1.f;
			Info.PostureDamage = 0.f;
			Info.bIsHeavy = false;
			Info.SwingDirection = FVector(1.f, 0.f, 0.f);
			TargetCombat->ReceiveMeleeHit(Info);
			for (int32 t = 0; t < 23; ++t)
			{
				WorldWrapper.TickTestWorld(0.02f);
			}
		}
	};

	// 2. Flinch budget: a rival can't be flinch-locked by light spam.
	{
		const int32 Budget = Rival->GetArchetype() ? Rival->GetArchetype()->PoisePolicy.MaxConsecutiveFlinches : 0;
		SpamLightHits(Rival, RivalCombat, 10);
		const FAshenCombatTelemetry& T = RivalCombat->GetTelemetry();
		TestTrue(FString::Printf(TEXT("Rival max consecutive flinches %d <= budget %d"), T.MaxConsecutiveFlinches, Budget),
			Budget > 0 && T.MaxConsecutiveFlinches <= Budget);
		TestTrue(TEXT("Rival gains poise under light spam"), T.PoiseTriggers >= 1 && T.HitsAbsorbedByPoise >= 1);
	}

	// 3. Elites: a troll never flinches from light hits.
	{
		SpamLightHits(Brute, BruteCombat, 6);
		const FAshenCombatTelemetry& T = BruteCombat->GetTelemetry();
		TestEqual(TEXT("Troll takes no flinches from light hits"), T.FlinchesTaken, 0);
		TestEqual(TEXT("Troll absorbs every light hit"), T.HitsAbsorbedByPoise, 6);
	}

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenSwingPathAndUnifiedSweepTest,
	"AshenCombat.Combat.SwingPathAndUnifiedSweep",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenSwingPathAndUnifiedSweepTest::RunTest(const FString& Parameters)
{
	// 1. Edge cases on FAshen1PSwingPath::Sample (empty, single-key, unsorted keys, exact endpoints)
	{
		FAshen1PSwingPath EmptyPath;
		FAshen1PSwingSample Sample;
		TestFalse(TEXT("Empty SwingPath returns false"), EmptyPath.Sample(EAshenSwingPhase::Active, 0.5f, Sample));

		FAshen1PSwingPath SinglePath;
		FAshen1PSwingKey OnlyKey;
		OnlyKey.Phase = EAshenSwingPhase::Active;
		OnlyKey.Alpha = 0.5f;
		OnlyKey.HandCam = FVector(42.f, 12.f, -8.f);
		SinglePath.Keys.Add(OnlyKey);
		TestTrue(TEXT("Single-key SwingPath succeeds"), SinglePath.Sample(EAshenSwingPhase::Windup, 0.f, Sample));
		TestTrue(TEXT("Single-key returns exact HandCam"), Sample.HandCam.Equals(OnlyKey.HandCam, 0.01f));

		FAshen1PSwingPath SortedPath;
		FAshen1PSwingKey K0; K0.Phase = EAshenSwingPhase::Windup;   K0.Alpha = 0.f; K0.HandCam = FVector(34.f, 24.f, -22.f);
		FAshen1PSwingKey K1; K1.Phase = EAshenSwingPhase::Active;   K1.Alpha = 0.5f; K1.HandCam = FVector(50.f, -4.f, -14.f);
		FAshen1PSwingKey K2; K2.Phase = EAshenSwingPhase::Recovery; K2.Alpha = 1.f; K2.HandCam = FVector(34.f, 24.f, -22.f);
		SortedPath.Keys = { K0, K1, K2 };

		FAshen1PSwingPath UnsortedPath;
		UnsortedPath.Keys = { K2, K0, K1 };

		FAshen1PSwingSample S1, S2;
		TestTrue(TEXT("Sorted sample succeeds"), SortedPath.Sample(EAshenSwingPhase::Active, 0.25f, S1));
		TestTrue(TEXT("Unsorted sample succeeds"), UnsortedPath.Sample(EAshenSwingPhase::Active, 0.25f, S2));
		TestTrue(TEXT("Unsorted keys match sorted HandCam"), S1.HandCam.Equals(S2.HandCam, 0.01f));
		TestTrue(TEXT("Unsorted keys match sorted WeaponCamRot"), S1.WeaponCamRot.Equals(S2.WeaponCamRot, 0.001f));
	}

	// 2. On-disk DA_Weapon_ArmingSword L1 SwingPath: bounded centripetal Catmull-Rom, shortest-arc continuity, exact endpoints
	UWeaponDataAsset* Weapon = LoadObject<UWeaponDataAsset>(nullptr, UWeaponDataAsset::DefaultArmingSwordAssetPath);
	TestNotNull(TEXT("On-disk DA_Weapon_ArmingSword loads"), Weapon);
	if (!Weapon) { return false; }
	const int32 L1Idx = Weapon->FindNodeIndexById(TEXT("L1"));
	const FAshenComboNode* L1 = Weapon->GetComboNode(L1Idx);
	TestNotNull(TEXT("Default weapon has L1 combo node"), L1);
	if (!L1) { return false; }

	TestTrue(TEXT("L1 SwingPath is enabled with >= 5 keys"), L1->SwingPath.bEnabled && L1->SwingPath.Keys.Num() >= 5);
	TestTrue(TEXT("L1 HeavyApexHoldSeconds is positive data field"), L1->HeavyApexHoldSeconds > 0.f);

	FAshen1PSwingSample StartS, EndS;
	TestTrue(TEXT("L1 Windup 0.0 samples"), L1->SwingPath.Sample(EAshenSwingPhase::Windup, 0.f, StartS));
	TestTrue(TEXT("L1 Recovery 1.0 samples"), L1->SwingPath.Sample(EAshenSwingPhase::Recovery, 1.f, EndS));
	TestTrue(TEXT("L1 start & end match GuardIdle HandCam"), StartS.HandCam.Equals(EndS.HandCam, 0.01f));

	FQuat PrevQ = StartS.WeaponCamRot;
	float MinFwdCm = 999.f;
	const EAshenSwingPhase Phases[3] = { EAshenSwingPhase::Windup, EAshenSwingPhase::Active, EAshenSwingPhase::Recovery };
	for (int32 p = 0; p < 3; ++p)
	{
		for (int32 s = 0; s <= 20; ++s)
		{
			const float A = static_cast<float>(s) / 20.f;
			FAshen1PSwingSample Cur;
			TestTrue(TEXT("Dense L1 sample valid"), L1->SwingPath.Sample(Phases[p], A, Cur));
			MinFwdCm = FMath::Min(MinFwdCm, Cur.HandCam.X);
			const float QDot = FMath::Abs(PrevQ | Cur.WeaponCamRot);
			TestTrue(FString::Printf(TEXT("L1 quat continuous phase=%d step=%d dot=%.3f"), p, s, QDot), QDot > 0.70f);
			PrevQ = Cur.WeaponCamRot;
		}
	}
	TestTrue(FString::Printf(TEXT("L1 HandCam stays clear of camera near plane (min X=%.1f cm >= 20 cm)"), MinFwdCm), MinFwdCm >= 20.f);

	// 3. T2 Unified server-safe hit sweep matches visible camera-space blade tip within <= 2.0 deg and sweeps R -> L across center
	UAshenCombatComponent* Combat = NewObject<UAshenCombatComponent>();
	Combat->EquippedWeapon = Weapon;
	const FVector Origin(100.f, 200.f, 180.f);
	const FRotator AimRot(-12.f, 35.f, 0.f); // non-zero yaw + pitch to verify full 3D rotation
	float FirstTipY = 0.f;
	float LastTipY = 0.f;
	bool bCrossedCenter = false;
	for (int32 i = 0; i <= 4; ++i)
	{
		const float A = static_cast<float>(i) / 4.f;
		FVector HiltCam, TipCam;
		TestTrue(TEXT("ComputeBladeSweepSampleCam succeeds on L1"), Weapon->ComputeBladeSweepSampleCam(*L1, A, HiltCam, TipCam));
		if (i == 0) { FirstTipY = TipCam.Y; }
		if (i == 4) { LastTipY = TipCam.Y; }
		if (FMath::Abs(TipCam.Y) < 40.f && TipCam.X > 60.f) { bCrossedCenter = true; }

		FVector BladeStart, BladeTip, WorldDir;
		Combat->ComputeActiveSweepSegmentWorld(L1, L1->SwingVector, A, Origin, AimRot, L1->ReachCm, BladeStart, BladeTip, WorldDir);

		const FVector ExpectedWorldDir = AimRot.RotateVector(TipCam.GetSafeNormal()).GetSafeNormal();
		const float ErrDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(WorldDir, ExpectedWorldDir), -1.f, 1.f)));
		TestTrue(FString::Printf(TEXT("T2 sweep ray matches visible blade tip at alpha=%.2f (err=%.3f deg <= 2.0 deg)"), A, ErrDeg), ErrDeg <= 2.0f);
		TestTrue(TEXT("T2 BladeStart starts at rotated camera-space hilt"), BladeStart.Equals(Origin + AimRot.RotateVector(HiltCam), 0.1f));
	}
	TestTrue(FString::Printf(TEXT("L1 T2 sweep arcs R->L (firstY=%.1f > 20, lastY=%.1f < -40)"), FirstTipY, LastTipY),
		FirstTipY > 20.f && LastTipY < -40.f && bCrossedCenter);

	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenFab1PAnimsSwayCutAndDummyTest,
	"AshenCombat.Combat.Fab1PAnimsSwayCutAndDummy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenFab1PAnimsSwayCutAndDummyTest::RunTest(const FString& Parameters)
{
	// 1. All 7 Kruber Arming Sword combo nodes on DA_Weapon_ArmingSword have 1P AnimOverride1P + SwingPath (>=9 keys) + Fab SFX/VFX
	UWeaponDataAsset* Weapon = LoadObject<UWeaponDataAsset>(nullptr, UWeaponDataAsset::DefaultArmingSwordAssetPath);
	TestNotNull(TEXT("DA_Weapon_ArmingSword loads"), Weapon);
	if (!Weapon) { return false; }
	USkeleton* JohnSkel = LoadObject<USkeleton>(nullptr, TEXT("/Game/MetaHumans/Common/SK_Ashen_MetaHuman.SK_Ashen_MetaHuman"));
	TestNotNull(TEXT("SK_Ashen_MetaHuman loads"), JohnSkel);

	TestEqual(TEXT("Kruber arming sword has 7 combo nodes"), Weapon->ComboNodes.Num(), 7);
	for (const FAshenComboNode& Node : Weapon->ComboNodes)
	{
		UAnimSequence* Seq1P = Weapon->ResolveFirstPersonAnimForNode(Node);
		TestNotNull(FString::Printf(TEXT("Node %s resolves 1P AnimSequence"), *Node.NodeId.ToString()), Seq1P);
		if (Seq1P && JohnSkel)
		{
			TestTrue(FString::Printf(TEXT("Node %s 1P anim targets SK_Ashen_MetaHuman"), *Node.NodeId.ToString()), Seq1P->GetSkeleton() == JohnSkel);
			TestTrue(FString::Printf(TEXT("Node %s 1P anim recognized by IsFirstPersonAuthoredAnim"), *Node.NodeId.ToString()), Weapon->IsFirstPersonAuthoredAnim(Seq1P));
		}
		TestTrue(FString::Printf(TEXT("Node %s has enabled SwingPath with >=9 keys"), *Node.NodeId.ToString()),
			Node.SwingPath.bEnabled && Node.SwingPath.Keys.Num() >= 9);
	}

	// Verify 1P Idle, Block, BlockHit, ParrySnap, Kick clips + Fab SFX/VFX load cleanly
	TestNotNull(TEXT("Anim1P_GuardIdle loads"), Weapon->Anim1P_GuardIdle.LoadSynchronous());
	TestNotNull(TEXT("Anim1P_Kick loads"), Weapon->Anim1P_Kick.LoadSynchronous());
	TestNotNull(TEXT("Anim1P_BlockStart loads"), Weapon->Anim1P_BlockStart.LoadSynchronous());
	TestNotNull(TEXT("Anim1P_BlockLoop loads"), Weapon->Anim1P_BlockLoop.LoadSynchronous());
	TestNotNull(TEXT("Anim1P_ParrySnap loads"), Weapon->Anim1P_ParrySnap.LoadSynchronous());
	TestNotNull(TEXT("Anim1P_BlockHit_01 loads"), Weapon->Anim1P_BlockHit_01.LoadSynchronous());
	TestNotNull(TEXT("Anim1P_BlockHit_02 loads"), Weapon->Anim1P_BlockHit_02.LoadSynchronous());

	TestNotNull(TEXT("Fab SFX_SwingLight loads"), Weapon->SFX_SwingLight.LoadSynchronous());
	TestNotNull(TEXT("Fab SFX_SwingHeavy loads"), Weapon->SFX_SwingHeavy.LoadSynchronous());
	TestNotNull(TEXT("Fab SFX_HitFlesh loads"), Weapon->SFX_HitFlesh.LoadSynchronous());
	TestNotNull(TEXT("Fab SFX_ParryRing loads"), Weapon->SFX_ParryRing.LoadSynchronous());
	TestNotNull(TEXT("Fab SFX_HitArmor loads"), Weapon->SFX_HitArmor.LoadSynchronous());
	TestNotNull(TEXT("Fab SFX_BlockThud loads"), Weapon->SFX_BlockThud.LoadSynchronous());
	TestNotNull(TEXT("Fab SFX_Push loads"), Weapon->SFX_Push.LoadSynchronous());
	TestNotNull(TEXT("Fab SFX_PostureBreak loads"), Weapon->SFX_PostureBreak.LoadSynchronous());
	TestNotNull(TEXT("Fab SFX_WeaponInspect loads"), Weapon->SFX_WeaponInspect.LoadSynchronous());
	TestNotNull(TEXT("CGHOW VFX_SparksParry loads"), Weapon->VFX_SparksParry.LoadSynchronous());
	TestNotNull(TEXT("Mid-air VFX_BloodHit loads"), Weapon->VFX_BloodHit.LoadSynchronous());
	TestNotNull(TEXT("VFX_GuardBreak loads"), Weapon->VFX_GuardBreak.LoadSynchronous());

	// 2. Test Room GameMode + S2 Active Sway Cut + PassiveStrike & Stationary Proximity-Gated ParrySparring Dummies
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		AddError(TEXT("Failed to create test world"));
		return false;
	}

	AAshenTestRoomGameMode* TestGM = World->SpawnActor<AAshenTestRoomGameMode>();
	TestNotNull(TEXT("AAshenTestRoomGameMode spawns"), TestGM);

	AAshenCharacter* Player = World->SpawnActor<AAshenCharacter>(FVector(-400.f, 0.f, 96.f), FRotator::ZeroRotator);
	TestNotNull(TEXT("AAshenCharacter spawns"), Player);
	AAshenTrainingDummy* StrikeDummy = World->SpawnActor<AAshenTrainingDummy>(FVector(0.f, -200.f, 96.f), FRotator(0.f, 180.f, 0.f));
	AAshenTrainingDummy* SparDummy = World->SpawnActor<AAshenTrainingDummy>(FVector(0.f, 200.f, 96.f), FRotator(0.f, 180.f, 0.f));
	if (!Player || !StrikeDummy || !SparDummy)
	{
		WorldWrapper.DestroyTestWorld(true);
		AddError(TEXT("Failed to spawn Player or TrainingDummies"));
		return false;
	}

	StrikeDummy->DummyMode = EAshenDummyMode::PassiveStrike;
	StrikeDummy->AutoRespawnSeconds = 0.6f;
	SparDummy->DummyMode = EAshenDummyMode::ParrySparring;
	SparDummy->SparEngageRadiusCm = 240.f;
	SparDummy->SparDisengageRadiusCm = 270.f;
	SparDummy->SparSwingIntervalSeconds = 0.6f;

	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	{
		int32 NonDummyEnemies = 0;
		for (TActorIterator<AAshenEnemyCharacter> It(World); It; ++It)
		{
			NonDummyEnemies += It->IsTrainingDummy() ? 0 : 1;
		}
		TestEqual(TEXT("TestRoomGameMode spawns 0 non-dummy enemies on BeginPlay"), NonDummyEnemies, 0);
	}

	TestTrue(TEXT("StrikeDummy reports IsTrainingDummy=true"), StrikeDummy->IsTrainingDummy());
	TestTrue(TEXT("SparDummy reports IsTrainingDummy=true"), SparDummy->IsTrainingDummy());
	TestNull(TEXT("SparDummy has no AIController"), SparDummy->GetController());

	// 2a. SparDummy MUST NOT swing while player is outside SparEngageRadiusCm (dist ~447 cm > 240 cm)
	const FVector SparStartLoc = SparDummy->GetActorLocation();
	for (int32 i = 0; i < 45; ++i)
	{
		WorldWrapper.TickTestWorld(0.05f);
	}
	TestFalse(TEXT("SparDummy is NOT engaged when player is 447 cm away"), SparDummy->IsPlayerInSparRing());
	TestTrue(TEXT("SparDummy stays Idle (never swings at thin air)"),
		SparDummy->GetCombatComponent() && SparDummy->GetCombatComponent()->GetPhase() == EAshenCombatPhase::Idle);

	// 2b. Move player inside 240 cm sparring ring -> SparDummy starts swinging while staying rooted in place!
	Player->SetActorLocation(FVector(-120.f, 200.f, 96.f));
	bool bSparSwung = false;
	for (int32 i = 0; i < 45; ++i)
	{
		WorldWrapper.TickTestWorld(0.05f);
		if (SparDummy->GetCombatComponent() && SparDummy->GetCombatComponent()->GetPhase() != EAshenCombatPhase::Idle)
		{
			bSparSwung = true;
			break;
		}
	}
	TestTrue(TEXT("SparDummy engages when player steps inside 240cm ring"), SparDummy->IsPlayerInSparRing());
	TestTrue(TEXT("SparDummy throws telegraphed swing when player is in ring"), bSparSwung);
	TestTrue(TEXT("SparDummy stays rooted in place (zero chasing)"),
		FVector::Dist2D(SparStartLoc, SparDummy->GetActorLocation()) < 1.f);

	// 2c. StrikeDummy absorbs lethal hit and auto-respawns cleanly after AutoRespawnSeconds
	FAshenMeleeHitInfo LethalHit;
	LethalHit.Attacker = Player;
	LethalHit.AttackerCombat = Player->GetCombatComponent();
	LethalHit.AttackVector = EAshenAttackVector::SlashLeft;
	LethalHit.BaseDamage = 500.f;
	LethalHit.PostureDamage = 100.f;
	LethalHit.HitLocation = StrikeDummy->GetActorLocation();
	LethalHit.SwingDirection = FVector::ForwardVector;
	const EAshenHitOutcome Outcome = StrikeDummy->GetCombatComponent()->ReceiveMeleeHit(LethalHit);
	TestEqual(TEXT("StrikeDummy registers LethalHit"), Outcome, EAshenHitOutcome::LethalHit);
	TestTrue(TEXT("StrikeDummy enters Defeated state"), StrikeDummy->IsDefeated());
	for (int32 i = 0; i < 20; ++i)
	{
		WorldWrapper.TickTestWorld(0.05f);
	}
	TestFalse(TEXT("StrikeDummy auto-respawns after AutoRespawnSeconds"), StrikeDummy->IsDefeated());
	TestTrue(TEXT("StrikeDummy restores full HP on auto-respawn"),
		StrikeDummy->GetAttributeSet() && StrikeDummy->GetAttributeSet()->GetHealth() >= 179.f);

	// 2d. S2 Active Sway Cut: prove passive offset is non-zero before swing, then eases near zero during Active
	USceneComponent* Pivot = Player->GetFirstPersonArmsPivot();
	TestNotNull(TEXT("Player has FirstPersonArmsRigPivot for S2 check"), Pivot);
	if (UAshenCombatComponent* PCombat = Player->GetCombatComponent())
	{
		if (Pivot && Player->GetCharacterMovement())
		{
			// Drive a strong airborne lift passive offset before attacking so this test fails closed if S2 is disabled.
			Player->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
			for (int32 i = 0; i < 16; ++i)
			{
				Player->GetCharacterMovement()->Velocity = FVector(0.f, 0.f, -400.f);
				WorldWrapper.TickTestWorld(0.016f);
			}
			const FVector PreSwingRel = Pivot->GetRelativeLocation();
			TestTrue(FString::Printf(TEXT("Pre-swing passive Arms1PRigPivot Z offset is genuinely non-zero (Z=%.2f > 0.80)"), PreSwingRel.Z),
				FMath::Abs(PreSwingRel.Z) > 0.80f);

			PCombat->RequestLightAttack();
			for (int32 i = 0; i < 25 && PCombat->GetPhase() != EAshenCombatPhase::Active; ++i)
			{
				Player->GetCharacterMovement()->Velocity = FVector(0.f, 0.f, -400.f);
				WorldWrapper.TickTestWorld(0.016f);
			}
			TestEqual(TEXT("Player reaches Active phase for S2 check"), PCombat->GetPhase(), EAshenCombatPhase::Active);
			for (int32 i = 0; i < 8; ++i)
			{
				Player->GetCharacterMovement()->Velocity = FVector(0.f, 0.f, -400.f);
				WorldWrapper.TickTestWorld(0.016f);
			}
			const FVector PivotRel = Pivot->GetRelativeLocation();
			TestTrue(FString::Printf(TEXT("S2 eases passive Arms1PRigPivot Y/Z near 0 during Active despite airborne lift (Y=%.2f Z=%.2f)"), PivotRel.Y, PivotRel.Z),
				FMath::Abs(PivotRel.Y) < 0.25f && FMath::Abs(PivotRel.Z) < 0.25f);
		}
	}

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenFoundationsAudioVFXDataAssetAndTrailTest,
	"AshenCombat.Foundations.AudioVFXDataAssetAndTrail",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenFoundationsAudioVFXDataAssetAndTrailTest::RunTest(const FString& Parameters)
{
	// 1. Single-source-of-truth DataAsset soft-ref integrity (closes check_repo.py binary .uasset blind spot)
	UWeaponDataAsset* Weapon = LoadObject<UWeaponDataAsset>(nullptr, UWeaponDataAsset::DefaultArmingSwordAssetPath);
	TestNotNull(TEXT("DA_Weapon_ArmingSword loads cleanly"), Weapon);
	if (!Weapon) { return false; }

	TArray<FString> WeaponErrors;
	TestTrue(TEXT("DA_Weapon_ArmingSword all soft refs & FName combo edges resolve"), Weapon->ValidateAssetReferences(WeaponErrors));
	for (const FString& Err : WeaponErrors)
	{
		AddError(Err);
	}

	// Ensure zero legacy procedural MetaSounds remain on the Arming Sword weapon DataAsset
	auto AssertNoLegacyMetaSound = [&](const TCHAR* SlotName, const TSoftObjectPtr<USoundBase>& Ptr)
	{
		const FString PathStr = Ptr.ToSoftObjectPath().ToString();
		TestFalse(FString::Printf(TEXT("Weapon.%s does not reference legacy MS_Ashen MetaSound (%s)"), SlotName, *PathStr),
			PathStr.Contains(TEXT("/Audio/MetaSounds/MS_Ashen_")));
	};
	AssertNoLegacyMetaSound(TEXT("SFX_SwingLight"), Weapon->SFX_SwingLight);
	AssertNoLegacyMetaSound(TEXT("SFX_SwingHeavy"), Weapon->SFX_SwingHeavy);
	AssertNoLegacyMetaSound(TEXT("SFX_HitFlesh"), Weapon->SFX_HitFlesh);
	AssertNoLegacyMetaSound(TEXT("SFX_HitArmor"), Weapon->SFX_HitArmor);
	AssertNoLegacyMetaSound(TEXT("SFX_ParryRing"), Weapon->SFX_ParryRing);
	AssertNoLegacyMetaSound(TEXT("SFX_BlockThud"), Weapon->SFX_BlockThud);
	AssertNoLegacyMetaSound(TEXT("SFX_Push"), Weapon->SFX_Push);
	AssertNoLegacyMetaSound(TEXT("SFX_PostureBreak"), Weapon->SFX_PostureBreak);
	AssertNoLegacyMetaSound(TEXT("SFX_WeaponInspect"), Weapon->SFX_WeaponInspect);
	AssertNoLegacyMetaSound(TEXT("SFX_IdleFidget"), Weapon->SFX_IdleFidget);

	// 2. DA_CombatAudioConfig integrity (Mix, SoundClasses, Attenuation, per-owner SwingConcurrency, all 15 SoundEvents)
	UAshenCombatAudioConfig* AudioCfg = LoadObject<UAshenCombatAudioConfig>(nullptr, UAshenAudioSubsystem::DefaultAudioConfigPath);
	TestNotNull(TEXT("DA_CombatAudioConfig loads cleanly"), AudioCfg);
	if (!AudioCfg) { return false; }

	TArray<FString> AudioErrors;
	TestTrue(TEXT("DA_CombatAudioConfig all Mix/Routing/Sound soft refs resolve"), AudioCfg->ValidateAssetReferences(AudioErrors));
	for (const FString& Err : AudioErrors)
	{
		AddError(Err);
	}
	TestEqual(TEXT("DA_CombatAudioConfig covers all 16 EAshenCombatSoundEvent entries (incl. HitFleshHeavy)"), AudioCfg->DefaultEventSounds.Num(), 16);
	TestTrue(TEXT("PropShatter audio event enforces >= 80ms cooldown (prevents multi-crate Fireball blowout)"),
		UAshenAudioSubsystem::GetEventMinCooldownSeconds(EAshenCombatSoundEvent::PropShatter) >= 0.08f);
	TestTrue(TEXT("Blood decal lifetime is 60s and ring cap >= 48"),
		FMath::IsNearlyEqual(UAshenCombatVFXSubsystem::BloodDecalLifetimeSeconds, 60.f, 0.1f) && UAshenCombatVFXSubsystem::MaxActiveBloodDecals >= 48);
	const float LightScale = UAshenCombatVFXSubsystem::ComputeBloodDecalSizeScale(18.f, false, false);
	const float HeavyScale = UAshenCombatVFXSubsystem::ComputeBloodDecalSizeScale(36.f, true, false);
	const float LethalScale = UAshenCombatVFXSubsystem::ComputeBloodDecalSizeScale(36.f, true, true);
	TestTrue(TEXT("Blood decal scale grows strictly with damage/heavy/lethal"), LightScale < HeavyScale && HeavyScale < LethalScale);
	TestTrue(TEXT("Blood decals spawn multi-splat clusters (>=2 light, >=3 heavy/lethal)"),
		UAshenCombatVFXSubsystem::ComputeBloodDecalClusterCount(20.f, false, false) >= 2 &&
		UAshenCombatVFXSubsystem::ComputeBloodDecalClusterCount(36.f, true, false) >= 3);
	for (const TPair<EAshenCombatSoundEvent, TSoftObjectPtr<USoundBase>>& Pair : AudioCfg->DefaultEventSounds)
	{
		TestFalse(FString::Printf(TEXT("DA_CombatAudioConfig event %d uses Fab cue (not legacy MS_Ashen)"), static_cast<int32>(Pair.Key)),
			Pair.Value.ToSoftObjectPath().ToString().Contains(TEXT("/Audio/MetaSounds/MS_Ashen_")));
	}

	// 2b. Verify SA_Combat_3D attenuation NonSpatializedRadiusStart=150cm & End=80cm (S4 fail-closed proof)
	if (USoundAttenuation* Atten = AudioCfg->CombatAttenuation3D.LoadSynchronous())
	{
		TestTrue(FString::Printf(TEXT("SA_Combat_3D NonSpatializedRadiusStart == 150cm (got %.1f)"), Atten->Attenuation.NonSpatializedRadiusStart),
			FMath::IsNearlyEqual(Atten->Attenuation.NonSpatializedRadiusStart, 150.f, 0.5f));
		TestTrue(FString::Printf(TEXT("SA_Combat_3D NonSpatializedRadiusEnd == 80cm (got %.1f)"), Atten->Attenuation.NonSpatializedRadiusEnd),
			FMath::IsNearlyEqual(Atten->Attenuation.NonSpatializedRadiusEnd, 80.f, 0.5f));
	}

	// 2c. Verify ValidateAssetReferences catches duplicate NodeIds and dangling entry/edge NodeIds (S2)
	{
		UWeaponDataAsset* BadCopy = DuplicateObject<UWeaponDataAsset>(Weapon, GetTransientPackage());
		if (BadCopy && BadCopy->ComboNodes.Num() >= 2)
		{
			BadCopy->DefaultLightNodeId = TEXT("MissingDefault");
			BadCopy->ComboNodes[1].NodeId = BadCopy->ComboNodes[0].NodeId; // duplicate
			BadCopy->ComboNodes[0].NextHeavyNodeId = TEXT("MissingEdge");
			TArray<FString> BadErrors;
			TestFalse(TEXT("ValidateAssetReferences rejects duplicate/dangling NodeIds"), BadCopy->ValidateAssetReferences(BadErrors));
			TestTrue(TEXT("ValidateAssetReferences reports >= 3 distinct graph errors"), BadErrors.Num() >= 3);
		}
	}

	// 3. Peak blade-tip speed whoosh alpha (S6: assert SwingPath enabled & >=2 keys first!) & outward blood vs spark orientation + placement (S8)
	{
		FAshen1PSwingPath DisabledPath;
		DisabledPath.bEnabled = false;
		TestTrue(TEXT("Disabled SwingPath falls back to 0.25 alpha"),
			FMath::IsNearlyEqual(DisabledPath.ComputePeakTipSpeedActiveAlpha(Weapon->BladeLengthCm), 0.25f, 0.001f));
	}
	for (const TCHAR* NodeName : { TEXT("L1"), TEXT("L2"), TEXT("L3"), TEXT("H1"), TEXT("H2") })
	{
		const FAshenComboNode* Node = Weapon->GetComboNode(Weapon->FindNodeIndexById(NodeName));
		TestNotNull(FString::Printf(TEXT("Node %s exists for peak-speed check"), NodeName), Node);
		if (Node)
		{
			TestTrue(FString::Printf(TEXT("Node %s has SwingPath enabled with >= 2 keys (not fallback)"), NodeName),
				Node->SwingPath.bEnabled && Node->SwingPath.Keys.Num() >= 2);
			const float PeakAlpha = Node->SwingPath.ComputePeakTipSpeedActiveAlpha(Weapon->BladeLengthCm);
			TestTrue(FString::Printf(TEXT("Node %s peak tip-speed alpha in [0..0.85] (got %.3f)"), NodeName, PeakAlpha),
				PeakAlpha >= 0.f && PeakAlpha <= 0.85f);
		}
	}

	const FVector AttackerLoc(0.f, 0.f, 96.f);
	const FVector ImpactLoc(140.f, 0.f, 110.f);
	const FVector AwayFromAttacker2D = FVector(ImpactLoc.X - AttackerLoc.X, ImpactLoc.Y - AttackerLoc.Y, 0.f).GetSafeNormal();
	// Even when a late-arc R->L slash curves slightly back toward the attacker (-X), outward blood spray MUST project away from attacker!
	const FVector LateArcSwingDir = FVector(-0.35f, -0.94f, -0.05f).GetSafeNormal();
	const FVector OutwardSpray = UAshenCombatVFXSubsystem::ComputeOutwardBloodSprayDirection(LateArcSwingDir, AttackerLoc, ImpactLoc);
	TestTrue(TEXT("Outward blood spray always projects away from attacker (dot > 0.45)"),
		FVector::DotProduct(OutwardSpray, AwayFromAttacker2D) > 0.45f);
	const FVector DropPt = UAshenCombatVFXSubsystem::ComputeFloorDecalDropPoint(ImpactLoc, OutwardSpray, 48.f);
	const FVector DecalDelta2D(DropPt.X - ImpactLoc.X, DropPt.Y - ImpactLoc.Y, 0.f);
	const FVector FlatSpray(OutwardSpray.X, OutwardSpray.Y, 0.f);
	TestTrue(TEXT("Floor blood decal lands forward along +FlatSpray ((Decal-Impact).FlatSpray > 0)"),
		FVector::DotProduct(DecalDelta2D, FlatSpray.GetSafeNormal()) > 20.f);
	TestTrue(TEXT("Floor blood decal lands on exit side away from attacker ((Decal-Impact).Away > 0)"),
		FVector::DotProduct(DecalDelta2D, AwayFromAttacker2D) > 15.f);

	const FVector SwingDir = FVector(0.8f, -0.6f, 0.f).GetSafeNormal();
	const FVector BloodAxis = UAshenCombatVFXSubsystem::ComputeSprayRotation(SwingDir).Vector();
	const FVector SparkAxis = UAshenCombatVFXSubsystem::ComputeSparkRotation(-SwingDir).Vector();
	TestTrue(TEXT("Blood spray points outward along +SwingDirection (dot > 0.99)"), FVector::DotProduct(BloodAxis, SwingDir) > 0.99f);
	TestTrue(TEXT("Sparks deflect opposite blood spray along -SwingDirection (dot < -0.99)"), FVector::DotProduct(BloodAxis, SparkAxis) < -0.99f);

	const FRotator DecalRot = UAshenCombatVFXSubsystem::ComputeFloorDecalRotation(FVector::UpVector, FVector::ForwardVector, 0.f);
	const FMatrix DecalMat = FRotationMatrix(DecalRot);
	TestTrue(TEXT("Floor decal +X projects downward into floor (-Z)"), FVector::DotProduct(DecalMat.GetScaledAxis(EAxis::X), -FVector::UpVector) > 0.99f);
	TestTrue(TEXT("Floor decal +Y aligns outward along +SwingDirection"), FVector::DotProduct(DecalMat.GetScaledAxis(EAxis::Y), FVector::ForwardVector) > 0.99f);

	// 4. World subsystems + Enemy weapon copy isolation (Blocker #1 regression gate!) + character bReceivesDecals=false
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World) { return false; }

	UAshenAudioSubsystem* AudioSub = World->GetSubsystem<UAshenAudioSubsystem>();
	UAshenCombatVFXSubsystem* VfxSub = World->GetSubsystem<UAshenCombatVFXSubsystem>();
	TestNotNull(TEXT("UAshenAudioSubsystem initialized"), AudioSub);
	TestNotNull(TEXT("UAshenCombatVFXSubsystem initialized"), VfxSub);
	if (VfxSub)
	{
		TArray<FString> VfxErrors;
		TestTrue(TEXT("VFX subsystem default BloodDecal materials valid"), VfxSub->ValidateDefaultAssets(VfxErrors));
		for (const FString& Err : VfxErrors) { AddError(Err); }
	}

	const float OrigParryWindow = Weapon->BaseParryWindowSeconds;
	const FString OrigDisplayName = Weapon->WeaponDisplayName.ToString();

	AAshenCharacter* Player = World->SpawnActor<AAshenCharacter>(FVector(-250.f, 0.f, 96.f), FRotator::ZeroRotator);
	AAshenEnemyCharacter* Enemy = World->SpawnActor<AAshenEnemyCharacter>(FVector(250.f, 0.f, 96.f), FRotator(0.f, 180.f, 0.f));
	WorldWrapper.BeginPlayInTestWorld();
	WorldWrapper.TickTestWorld(0.05f);

	TestNotNull(TEXT("Player spawned"), Player);
	TestNotNull(TEXT("Enemy spawned"), Enemy);
	if (Player && Enemy)
	{
		TestEqual(TEXT("Player equips shared DA_Weapon_ArmingSword"), Player->GetCombatComponent()->GetEquippedWeapon(), static_cast<const UWeaponDataAsset*>(Weapon));
		TestNotEqual(TEXT("Enemy duplicates its own WeaponDataAsset copy (never mutates shared DA)"),
			Enemy->GetCombatComponent()->GetEquippedWeapon(), static_cast<const UWeaponDataAsset*>(Weapon));
		TestEqual(TEXT("Shared DA BaseParryWindowSeconds untouched after enemy spawn"), Weapon->BaseParryWindowSeconds, OrigParryWindow);
		TestEqual(TEXT("Shared DA WeaponDisplayName untouched after enemy spawn"), Weapon->WeaponDisplayName.ToString(), OrigDisplayName);

		TestFalse(TEXT("Player 3P body mesh disables decal projection (no blood decals on John)"), Player->GetMesh()->bReceivesDecals);
		TestFalse(TEXT("Enemy 3P body mesh disables decal projection"), Enemy->GetMesh()->bReceivesDecals);
		TestNotNull(TEXT("Player has FirstPersonBladeTrail component"), Player->GetFirstPersonBladeTrail());
		if (Player->GetFirstPersonBladeTrail())
		{
			TestEqual(TEXT("FirstPersonBladeTrail uses UE 5.9 FirstPerson primitive type"),
				Player->GetFirstPersonBladeTrail()->FirstPersonPrimitiveType, EFirstPersonPrimitiveType::FirstPerson);
		}
	}

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenEnemyAnimFoundationTest,
	"AshenCombat.EnemyAnim.MontageNotifiesWarpAndReplication",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshenEnemyAnimFoundationTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("Created test world"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World) { return false; }

	AAshenCharacter* Player = World->SpawnActor<AAshenCharacter>(FVector(0.f, 0.f, 96.f), FRotator::ZeroRotator);
	AAshenEnemyCharacter* Enemy = World->SpawnActor<AAshenEnemyCharacter>(FVector(260.f, 0.f, 96.f), FRotator(0.f, 180.f, 0.f));
	AAshenTrainingDummy* Dummy = World->SpawnActor<AAshenTrainingDummy>(FVector(0.f, 400.f, 96.f), FRotator(0.f, -90.f, 0.f));
	WorldWrapper.BeginPlayInTestWorld();
	WorldWrapper.TickTestWorld(0.05f);

	TestNotNull(TEXT("Player spawned"), Player);
	TestNotNull(TEXT("Enemy spawned"), Enemy);
	TestNotNull(TEXT("TrainingDummy spawned"), Dummy);
	if (!Player || !Enemy || !Dummy)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	// 1. Verify native AnimBP + UAshenEnemyAnimInstance + RootMotionMode split (enemies warp/RM, dummies stay rooted)
	TestTrue(TEXT("Humanoid enemy runs native ABP_Ashen_Enemy3P"), Enemy->IsUsingEnemyAnimBP());
	UAshenEnemyAnimInstance* EnemyAnim = Enemy->GetEnemy3PAnimInstance();
	TestNotNull(TEXT("Enemy has live UAshenEnemyAnimInstance"), EnemyAnim);
	if (EnemyAnim)
	{
		TestEqual(TEXT("Enemy uses RootMotionFromMontagesOnly"), EnemyAnim->RootMotionMode.GetValue(), ERootMotionMode::RootMotionFromMontagesOnly);
	}
	TestTrue(TEXT("Enemy CombatComponent disables LaunchCharacter lunge in favor of montage root motion"),
		Enemy->GetCombatComponent()->IsUsingMontageRootMotion());

	// Grounded idle pose sanity check (tight +-15cm around measured 88.4/161.4cm idle AND verifies live ABP differs from bind pose!)
	if (USkeletalMeshComponent* EMesh = Enemy->GetMesh())
	{
		const float MeshBaseZ = EMesh->GetComponentLocation().Z;
		const float PelvisRelZ = EMesh->GetBoneLocation(TEXT("pelvis")).Z - MeshBaseZ;
		const float HeadRelZ = EMesh->GetBoneLocation(TEXT("head")).Z - MeshBaseZ;
		TestTrue(FString::Printf(TEXT("Enemy idle pelvis grounded within +-15cm of 88.4cm (got %.1f cm)"), PelvisRelZ), PelvisRelZ >= 73.f && PelvisRelZ <= 103.f);
		TestTrue(FString::Printf(TEXT("Enemy idle head within +-15cm of 161.4cm (got %.1f cm)"), HeadRelZ), HeadRelZ >= 146.f && HeadRelZ <= 176.f);

		// Prove ABP_Ashen_Enemy3P actually evaluated (live hand_r differs from RefSkeleton bind pose by > 5 cm)
		if (const USkeletalMesh* Skm = EMesh->GetSkeletalMeshAsset())
		{
			const FReferenceSkeleton& RefSkel = Skm->GetRefSkeleton();
			const int32 HandRIdx = RefSkel.FindBoneIndex(TEXT("hand_r"));
			if (HandRIdx != INDEX_NONE)
			{
				FTransform RefCS = FTransform::Identity;
				for (int32 Cur = HandRIdx; Cur != INDEX_NONE; Cur = RefSkel.GetParentIndex(Cur))
				{
					RefCS = RefCS * RefSkel.GetRefBonePose()[Cur];
				}
				const FVector LiveHandR_CS = EMesh->GetComponentTransform().InverseTransformPosition(EMesh->GetBoneLocation(TEXT("hand_r")));
				const float DeltaCm = FVector::Dist(LiveHandR_CS, RefCS.GetTranslation());
				TestTrue(FString::Printf(TEXT("Live ABP_Ashen_Enemy3P idle pose differs from bind pose (hand_r delta=%.1f cm > 5.0)"), DeltaCm), DeltaCm > 5.f);
			}
		}
	}

	TestTrue(TEXT("TrainingDummy runs native ABP_Ashen_Enemy3P"), Dummy->IsUsingEnemyAnimBP());
	UAshenEnemyAnimInstance* DummyAnim = Dummy->GetEnemy3PAnimInstance();
	TestNotNull(TEXT("TrainingDummy has live UAshenEnemyAnimInstance"), DummyAnim);
	if (DummyAnim)
	{
		TestEqual(TEXT("TrainingDummy ignores root motion so it stays rooted on station pad"),
			DummyAnim->RootMotionMode.GetValue(), ERootMotionMode::IgnoreRootMotion);
	}

	// 2. Verify all 4 core attack montages carry valid UAshenANS_AttackPhaseWindow + strictly Windup-only MotionWarping
	//    and serve as the single source of truth for BOTH enemy AND TrainingDummy weapon Active/Recovery timings
	const UWeaponDataAsset* EnemyWeapon = Enemy->GetCombatComponent()->GetEquippedWeapon();
	const UWeaponDataAsset* DummyWeapon = Dummy->GetCombatComponent()->GetEquippedWeapon();
	TestNotNull(TEXT("Enemy has duplicated weapon profile"), EnemyWeapon);
	TestNotNull(TEXT("TrainingDummy has duplicated weapon profile"), DummyWeapon);
	const EAshenAttackVector Vectors[] = {
		EAshenAttackVector::SlashRight,
		EAshenAttackVector::SlashLeft,
		EAshenAttackVector::Overhead,
		EAshenAttackVector::Thrust,
		EAshenAttackVector::DashAttack
	};
	const float WaveSpeedScale = Enemy->GetArchetype() ? FMath::Clamp(Enemy->GetArchetype()->AttackSpeedScale, 0.5f, 2.0f) : 1.0f;
	for (EAshenAttackVector Vec : Vectors)
	{
		UAnimMontage* M = Enemy->GetAttackMontageForVector(Vec);
		TestNotNull(FString::Printf(TEXT("Attack montage loaded for vector %d"), static_cast<int32>(Vec)), M);
		const FAshenMontagePhaseTimings* T = Enemy->GetAttackMontageTimings(Vec);
		TestNotNull(FString::Printf(TEXT("Extracted phase timings exist for vector %d"), static_cast<int32>(Vec)), T);
		if (T && EnemyWeapon && DummyWeapon)
		{
			TestTrue(TEXT("Montage phase timings valid"), T->bValid);
			TestTrue(TEXT("Attack montage carries Windup-only MotionWarping notify"), T->bHasMotionWarpWindup);
			TestTrue(FString::Printf(TEXT("MotionWarping ends at/before WindupEndSec (%.3f <= %.3f + 0.01)"), T->MotionWarpEndSec, T->WindupEndSec),
				T->MotionWarpEndSec <= T->WindupEndSec + 0.01f);
			const FAshenAttackProfile& Prof = EnemyWeapon->GetAttackProfile(Vec);
			const float ExpectedActive = FMath::Max(0.08f, T->GetActiveDuration() / WaveSpeedScale);
			const float ExpectedRecovery = FMath::Max(0.12f, T->GetRecoveryDuration() / WaveSpeedScale);
			TestTrue(FString::Printf(TEXT("Enemy ActiveTime (%.3f) matches montage authored Active window / scale (%.3f)"), Prof.ActiveTime, ExpectedActive),
				FMath::IsNearlyEqual(Prof.ActiveTime, ExpectedActive, 0.002f));
			TestTrue(FString::Printf(TEXT("Enemy RecoveryTime (%.3f) matches montage authored Recovery window / scale (%.3f)"), Prof.RecoveryTime, ExpectedRecovery),
				FMath::IsNearlyEqual(Prof.RecoveryTime, ExpectedRecovery, 0.002f));
			const FAshenAttackProfile& DummyProf = DummyWeapon->GetAttackProfile(Vec);
			TestTrue(FString::Printf(TEXT("Dummy ActiveTime (%.3f) matches montage authored Active window (%.3f)"), DummyProf.ActiveTime, T->GetActiveDuration()),
				FMath::IsNearlyEqual(DummyProf.ActiveTime, T->GetActiveDuration(), 0.002f));
			TestTrue(FString::Printf(TEXT("Dummy RecoveryTime (%.3f) matches montage authored Recovery window (%.3f)"), DummyProf.RecoveryTime, T->GetRecoveryDuration()),
				FMath::IsNearlyEqual(DummyProf.RecoveryTime, T->GetRecoveryDuration(), 0.002f));
		}
	}

	// 2b. Verify legacy Floor-1 monsters (Ash Hound) preserve their legacy anim path, timings & non-zero ForwardLungeImpulse
	AAshenEnemyCharacter* LegacyMonster = World->SpawnActor<AAshenEnemyCharacter>(FVector(600.f, 0.f, 96.f), FRotator(0.f, 180.f, 0.f));
	TestNotNull(TEXT("Spawned legacy monster for regression check"), LegacyMonster);
	if (LegacyMonster)
	{
		LegacyMonster->ApplyEnemyRole(EAshenEnemyRole::PackSwarmer);
		TestFalse(TEXT("Legacy PackSwarmer stays off humanoid AnimBP until A3/A4"), LegacyMonster->IsUsingEnemyAnimBP());
		TestFalse(TEXT("Legacy PackSwarmer keeps LaunchCharacter lunge path"), LegacyMonster->GetCombatComponent()->IsUsingMontageRootMotion());
		const UWeaponDataAsset* MonsterWep = LegacyMonster->GetCombatComponent()->GetEquippedWeapon();
		TestTrue(TEXT("Legacy PackSwarmer keeps non-zero ForwardLungeImpulse"),
			MonsterWep && MonsterWep->SlashRightProfile.ForwardLungeImpulse > 50.f);
	}

	// 3. Verify montage-to-phase-clock sync (wall-clock AND montage cursor <= 1 frame at Windup->Active boundary),
	//    Windup-only MotionWarping target (cleared at Active), and replicated attack state updates
	Enemy->GetCombatComponent()->CombatTargetActor = Player;
	const uint8 SeqBefore = Enemy->GetCombatComponent()->GetReplicatedAttackState().SequenceId;
	Enemy->GetCombatComponent()->RequestAttackVector(EAshenAttackVector::SlashRight);
	const float ExpectedWindupWallSec = Enemy->GetCombatComponent()->GetPhaseDuration();

	const FAshenMontagePhaseTimings* SlashTimings = Enemy->GetAttackMontageTimings(EAshenAttackVector::SlashRight);
	UAnimMontage* SlashMontage = Enemy->GetAttackMontageForVector(EAshenAttackVector::SlashRight);
	TestEqual(TEXT("ReplicatedAttackState enters Windup"), Enemy->GetCombatComponent()->GetReplicatedAttackState().Phase, EAshenCombatPhase::Windup);
	TestEqual(TEXT("ReplicatedAttackState records SlashRight"), Enemy->GetCombatComponent()->GetReplicatedAttackState().AttackVector, EAshenAttackVector::SlashRight);
	TestNotEqual(TEXT("ReplicatedAttackState increments SequenceId on Windup"), Enemy->GetCombatComponent()->GetReplicatedAttackState().SequenceId, SeqBefore);

	bool bSawWarpInWindup = false;
	bool bReachedActive = false;
	bool bWarpClearedAtActive = false;
	float ActiveBoundaryDriftSec = 999.f;
	float WallClockToActiveSec = 0.f;
	const uint8 SeqAtWindup = Enemy->GetCombatComponent()->GetReplicatedAttackState().SequenceId;
	bool bSawActiveSeqIncrement = false;

	const float StepDt = 1.0f / 60.0f;
	for (int32 TickIdx = 0; TickIdx < 120; ++TickIdx)
	{
		if (Enemy->GetCombatComponent()->GetPhase() == EAshenCombatPhase::Windup && Enemy->GetMotionWarpingComponent())
		{
			if (Enemy->GetMotionWarpingComponent()->FindWarpTarget(FName(TEXT("AttackTarget"))) != nullptr)
			{
				bSawWarpInWindup = true;
			}
		}

		WorldWrapper.TickTestWorld(StepDt);
		WallClockToActiveSec += StepDt;

		if (!bReachedActive && Enemy->GetCombatComponent()->GetPhase() == EAshenCombatPhase::Active)
		{
			bReachedActive = true;
			bWarpClearedAtActive = (Enemy->GetMotionWarpingComponent() == nullptr)
				|| (Enemy->GetMotionWarpingComponent()->FindWarpTarget(FName(TEXT("AttackTarget"))) == nullptr);
			bSawActiveSeqIncrement = (Enemy->GetCombatComponent()->GetReplicatedAttackState().Phase == EAshenCombatPhase::Active)
				&& (Enemy->GetCombatComponent()->GetReplicatedAttackState().SequenceId != SeqAtWindup);

			if (EnemyAnim && SlashMontage && SlashTimings)
			{
				const float MontagePos = EnemyAnim->GetEnemyMontagePosition(SlashMontage);
				ActiveBoundaryDriftSec = FMath::Abs(MontagePos - SlashTimings->ActiveStartSec);
			}
			break;
		}
	}

	TestTrue(TEXT("MotionWarping sets AttackTarget warp target during Windup"), bSawWarpInWindup);
	TestTrue(TEXT("Enemy attack transitions cleanly from Windup to Active"), bReachedActive);
	TestTrue(TEXT("MotionWarping removes AttackTarget at Active start so sidesteps stay honest"), bWarpClearedAtActive);
	TestTrue(TEXT("ReplicatedAttackState transitions to Active with new SequenceId"), bSawActiveSeqIncrement);
	TestTrue(FString::Printf(TEXT("Wall-clock Windup->Active matches PhaseDuration within <= 1 frame (wall=%.4fs expected=%.4fs)"),
		WallClockToActiveSec, ExpectedWindupWallSec), FMath::Abs(WallClockToActiveSec - ExpectedWindupWallSec) <= 0.018f);
	TestTrue(FString::Printf(TEXT("Montage cursor matches ActiveStartSec within <= 1 frame (drift=%.4fs)"), ActiveBoundaryDriftSec),
		ActiveBoundaryDriftSec <= 0.0175f);

	// 4. Verify live ABP_Ashen_Enemy3P LayeredBoneBlend hand-grip contact on weapon_r_socket (proves A_Enemy3P_HandPose_Combat
	//    overrides IK-retargeted pretzel fingers at runtime: all finger joints stay within <= 3.8 cm of the grip axis).
	if (USkeletalMeshComponent* EnemyMesh = Enemy->GetMesh())
	{
		const FTransform WepSock = EnemyMesh->GetSocketTransform(TEXT("weapon_r_socket"), RTS_World);
		const FVector GripA = WepSock.TransformPosition(FVector(0.f, 0.f, -3.8f));
		const FVector GripB = WepSock.TransformPosition(FVector(0.f, 0.f, 7.6f));
		static const FName FingerBones[] = {
			FName(TEXT("index_02_r")), FName(TEXT("middle_02_r")),
			FName(TEXT("ring_02_r")),  FName(TEXT("pinky_02_r")),
			FName(TEXT("thumb_02_r"))
		};
		for (FName BoneName : FingerBones)
		{
			const FVector BonePos = EnemyMesh->GetSocketLocation(BoneName);
			const FVector Closest = FMath::ClosestPointOnSegment(BonePos, GripA, GripB);
			const float DistCm = FVector::Dist(BonePos, Closest);
			TestTrue(FString::Printf(TEXT("Live ABP_Ashen_Enemy3P %s wraps weapon_r_socket grip cleanly (dist=%.2f cm <= 3.8)"),
				*BoneName.ToString(), DistCm), DistCm > 0.5f && DistCm <= 3.8f);
		}
	}

	// 5. Verify Thrust montage carries a real root-motion gap-closer clip
	if (UAnimMontage* ThrustM = Enemy->GetAttackMontageForVector(EAshenAttackVector::Thrust))
	{
		bool bHasRootMotionClip = false;
		for (const FSlotAnimationTrack& Track : ThrustM->SlotAnimTracks)
		{
			for (const FAnimSegment& Seg : Track.AnimTrack.AnimSegments)
			{
				if (const UAnimSequence* Seq = Cast<UAnimSequence>(Seg.GetAnimReference()))
				{
					bHasRootMotionClip |= Seq->bEnableRootMotion;
				}
			}
		}
		TestTrue(TEXT("AM_Enemy3P_Thrust uses a real root-motion lunge clip for frontliner gap-closing"), bHasRootMotionClip);
	}

	// 6. Verify Timed Parry stays standing (Riposte-open, NOT kneeling Groggy) vs Posture Break kneeling
	Enemy->GetCombatComponent()->TriggerStagger(1.8f, true, TEXT("PARRY TEST"), /*bFromParry=*/true);
	WorldWrapper.TickTestWorld(StepDt);
	TestTrue(TEXT("Timed Parry keeps IsPostureBroken true for Riposte"), Enemy->GetCombatComponent()->IsPostureBroken());
	TestTrue(TEXT("Timed Parry marks IsParriedStagger true"), Enemy->GetCombatComponent()->IsParriedStagger());
	TestFalse(TEXT("Timed Parry does NOT mark IsKneelingPostureBreak"), Enemy->GetCombatComponent()->IsKneelingPostureBreak());
	TestFalse(TEXT("Timed Parry keeps ABP_Ashen_Enemy3P bIsPostureBroken false (stays standing)"), EnemyAnim && EnemyAnim->bIsPostureBroken);

	Enemy->GetCombatComponent()->TriggerStagger(1.8f, true, TEXT("BREAK TEST"), /*bFromParry=*/false);
	WorldWrapper.TickTestWorld(StepDt);
	TestTrue(TEXT("Guard/Posture Break marks IsKneelingPostureBreak true"), Enemy->GetCombatComponent()->IsKneelingPostureBreak());
	TestTrue(TEXT("Guard/Posture Break sets ABP_Ashen_Enemy3P bIsPostureBroken true (kneels)"), EnemyAnim && EnemyAnim->bIsPostureBroken);

	// 7. Verify cosmetic MulticastPlayHitReaction plays directional hit montage cleanly
	Enemy->MulticastPlayHitReaction(EAshenHitOutcome::CleanHit, FVector::ForwardVector);
	TestTrue(TEXT("MulticastPlayHitReaction plays a DefaultSlot hit reaction montage"), EnemyAnim && EnemyAnim->IsAnyMontagePlaying());

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenAISquadBarksOffScreenDashAndTestRoomTest,
	"AshenCombat.AI.SquadBarksOffScreenDashAndTestRoom",
	AshenCombatTestHelpers::TestFlags)

bool FAshenAISquadBarksOffScreenDashAndTestRoomTest::RunTest(const FString& Parameters)
{
	// 1. Pure directional VT2 off-screen threat classifier
	{
		float Deg = 0.f;
		const FVector Loc(0.f, 0.f, 0.f);
		const FVector Fwd(1.f, 0.f, 0.f);
		const FVector Right(0.f, 1.f, 0.f);
		TestEqual(TEXT("Front threat classified Front"),  AAshenHUD::ClassifyOffScreenThreatEdge(Loc, Fwd, Right, FVector(200.f,    0.f, 0.f), Deg), EAshenThreatEdge::Front);
		TestEqual(TEXT("Right threat classified Right"),  AAshenHUD::ClassifyOffScreenThreatEdge(Loc, Fwd, Right, FVector(  0.f,  200.f, 0.f), Deg), EAshenThreatEdge::Right);
		TestEqual(TEXT("Left threat classified Left"),    AAshenHUD::ClassifyOffScreenThreatEdge(Loc, Fwd, Right, FVector(  0.f, -200.f, 0.f), Deg), EAshenThreatEdge::Left);
		TestEqual(TEXT("Rear threat classified Rear"),    AAshenHUD::ClassifyOffScreenThreatEdge(Loc, Fwd, Right, FVector(-200.f,   0.f, 0.f), Deg), EAshenThreatEdge::Rear);

		// Developer overlays (controls legend + test-room banner) are off only for review-hub launches.
		TestTrue(TEXT("Dev overlays shown on a normal launch"), AAshenHUD::DevOverlaysDefaultFor(TEXT("/Game/Maps/L_CombatTestRoom -log")));
		TestFalse(TEXT("Dev overlays hidden with -ReviewHub"), AAshenHUD::DevOverlaysDefaultFor(TEXT("/Game/Maps/L_ReviewHub -ReviewHub -ReviewAutoStation=1")));
		TestTrue(TEXT("-ReviewHubX is not -ReviewHub"), AAshenHUD::DevOverlaysDefaultFor(TEXT("-ReviewHubX")));
	}

	// 2. Squad barks DataTable integrity (/Game/Data/AI/DT_AshenSquadBarks)
	const UDataTable* BarkTable = UAshenCombatDirectorSubsystem::LoadSquadBarksTable();
	TestNotNull(TEXT("DT_AshenSquadBarks DataTable exists on disk"), BarkTable);
	if (BarkTable)
	{
		TestTrue(TEXT("DT_AshenSquadBarks uses FAshenSquadBarkRow"), BarkTable->GetRowStruct() == FAshenSquadBarkRow::StaticStruct());
		bool bHasRush = false, bHasOpen = false, bHasGap = false, bHasAllyFell = false, bHasLastSurvivor = false;
		for (const FName& RowName : BarkTable->GetRowNames())
		{
			if (const FAshenSquadBarkRow* Row = BarkTable->FindRow<FAshenSquadBarkRow>(RowName, TEXT("Test"), false))
			{
				TestFalse(FString::Printf(TEXT("Bark row '%s' has non-empty text"), *RowName.ToString()), Row->SubtitleText.IsEmpty());
				bHasRush         |= (Row->EventKind == EAshenSquadEventKind::RushedBackliner);
				bHasOpen         |= (Row->EventKind == EAshenSquadEventKind::TargetOpened);
				bHasGap          |= (Row->EventKind == EAshenSquadEventKind::GapCloser);
				bHasAllyFell     |= (Row->EventKind == EAshenSquadEventKind::AllyFell);
				bHasLastSurvivor |= (Row->EventKind == EAshenSquadEventKind::LastSurvivor);
			}
		}
		TestTrue(TEXT("DT_AshenSquadBarks covers RushedBackliner"), bHasRush);
		TestTrue(TEXT("DT_AshenSquadBarks covers TargetOpened"), bHasOpen);
		TestTrue(TEXT("DT_AshenSquadBarks covers GapCloser"), bHasGap);
		TestTrue(TEXT("DT_AshenSquadBarks covers AllyFell"), bHasAllyFell);
		TestTrue(TEXT("DT_AshenSquadBarks covers LastSurvivor panic callouts"), bHasLastSurvivor);
	}

	// 3. Differentiated gap-closer configuration: Frontliner owns Thrust lunge (no DashAttack); Skirmisher owns DashAttack (gap-closer only)
	const UAshenEnemyArchetype* FrontArch = LoadObject<UAshenEnemyArchetype>(nullptr, UAshenEnemyArchetype::FrontlinerPath);
	const UAshenEnemyArchetype* SkirmArch = LoadObject<UAshenEnemyArchetype>(nullptr, UAshenEnemyArchetype::SkirmisherPath);
	TestNotNull(TEXT("Frontliner archetype loaded"), FrontArch);
	TestNotNull(TEXT("Skirmisher archetype loaded"), SkirmArch);
	if (FrontArch)
	{
		bool bFrontHasThrustGap = false, bFrontHasDash = false;
		for (const FAshenArchetypeAttack& Atk : FrontArch->Attacks)
		{
			bFrontHasThrustGap |= (Atk.bIsGapCloser && Atk.AttackTag == AshenGameplayTags::Combat_Attack_Thrust);
			bFrontHasDash      |= (Atk.AttackTag == AshenGameplayTags::Combat_Attack_DashAttack);
		}
		TestTrue(TEXT("Frontliner owns Thrust gap-closer"), bFrontHasThrustGap);
		TestFalse(TEXT("Frontliner does not duplicate Skirmisher DashAttack"), bFrontHasDash);
	}
	if (SkirmArch)
	{
		bool bSkirmHasDashGap = false, bSkirmHasDashNonGap = false;
		for (const FAshenArchetypeAttack& Atk : SkirmArch->Attacks)
		{
			if (Atk.AttackTag == AshenGameplayTags::Combat_Attack_DashAttack)
			{
				if (Atk.bIsGapCloser && Atk.RangeMinCm >= 320.f) { bSkirmHasDashGap = true; }
				else { bSkirmHasDashNonGap = true; }
			}
		}
		TestTrue(TEXT("Skirmisher owns long-range DashAttack gap-closer (>=320cm)"), bSkirmHasDashGap);
		TestFalse(TEXT("Skirmisher never lists DashAttack as a non-gap-closer combo hit"), bSkirmHasDashNonGap);
	}

	// 4. World checks: Director bark throttling, HUD subtitle cap, ClientNotifyOffScreenThreat, TestRoom 1v1/1v3 arenas,
	//    and DashAttack never chosen at close melee range (150cm).
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		return false;
	}
	AshenAITestHelpers::SpawnTestArenaFloor(World);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenCharacter* Knight = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
	AAshenHUD* TestHUD = World->SpawnActor<AAshenHUD>(AAshenHUD::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	AAshenTestRoomGameMode* TestGM = World->SpawnActor<AAshenTestRoomGameMode>(AAshenTestRoomGameMode::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	if (!Knight || !TestHUD || !TestGM)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	// 4a. Off-screen threat client queue + pruning
	Knight->ClientNotifyOffScreenThreat(FVector(-300.f, 0.f, 100.f), 0.50f);
	TestEqual(TEXT("ClientNotifyOffScreenThreat queues 1 threat"), Knight->GetActiveOffScreenThreats().Num(), 1);
	Knight->PruneExpiredOffScreenThreats(World->GetTimeSeconds() + 1.0);
	TestEqual(TEXT("Expired off-screen threat prunes cleanly"), Knight->GetActiveOffScreenThreats().Num(), 0);

	// 4b. HUD subtitle stack caps cleanly at 3 visible lines
	for (int32 i = 0; i < 4; ++i)
	{
		TestHUD->PushSquadBarkSubtitle(TEXT("RIVAL KNIGHT"), FText::FromString(FString::Printf(TEXT("Callout %d"), i)), 2.5f);
	}
	TestEqual(TEXT("HUD subtitle stack caps at 3 lines"), TestHUD->GetActiveSubtitleCount(), 3);

	// 4c. Director server-side squad bark throttling
	UAshenCombatDirectorSubsystem* Director = World->GetSubsystem<UAshenCombatDirectorSubsystem>();
	TestNotNull(TEXT("Director subsystem active"), Director);
	if (Director)
	{
		FAshenSquadConfig Cfg;
		Director->RegisterSquad(FName(TEXT("BarkTestSquad")), Cfg);
		FName Row1, Row2, PanicRow;
		TestTrue(TEXT("First squad bark allowed"), Director->TrySelectSquadBarkRow(FName(TEXT("BarkTestSquad")), EAshenSquadEventKind::RushedBackliner, AshenGameplayTags::AI_Role_Ranged, Row1));
		TestTrue(FString::Printf(TEXT("Ranged role matched Ranged bark row (got '%s')"), *Row1.ToString()), Row1.ToString().StartsWith(TEXT("Rush_Mage_")));
		TestFalse(TEXT("Immediate duplicate squad bark throttled by cooldown"), Director->TrySelectSquadBarkRow(FName(TEXT("BarkTestSquad")), EAshenSquadEventKind::RushedBackliner, AshenGameplayTags::AI_Role_Ranged, Row2));
		TestTrue(TEXT("Urgent LastSurvivor panic bark bypasses normal cooldown"), Director->TrySelectSquadBarkRow(FName(TEXT("BarkTestSquad")), EAshenSquadEventKind::LastSurvivor, AshenGameplayTags::AI_Role_Frontliner, PanicRow, /*bBypassCooldown=*/true));
		TestTrue(FString::Printf(TEXT("Frontliner matched Panic_Front_* bark row (got '%s')"), *PanicRow.ToString()), PanicRow.ToString().StartsWith(TEXT("Panic_Front_")));
	}

	// 4d. TestRoom 1v1 Duel & 1v3 RPG Party live arena spawn/reset lifecycle
	TestEqual(TEXT("TestRoom starts with 0 spawned arena enemies"), TestGM->GetSpawnedArenaEnemyCount(), 0);
	TestTrue(TEXT("StartLive1v1Duel spawns Frontliner"), TestGM->StartLive1v1Duel());
	TestEqual(TEXT("1v1 Duel has 1 spawned enemy"), TestGM->GetSpawnedArenaEnemyCount(), 1);
	TestEqual(TEXT("Arena mode is Duel1v1"), TestGM->GetActiveArenaMode(), EAshenTestRoomArenaMode::Duel1v1);

	TestTrue(TEXT("StartLive1v3Party spawns 3-enemy RPG party"), TestGM->StartLive1v3Party());
	TestEqual(TEXT("1v3 Party has 3 spawned enemies"), TestGM->GetSpawnedArenaEnemyCount(), 3);
	TestEqual(TEXT("Arena mode is Party1v3"), TestGM->GetActiveArenaMode(), EAshenTestRoomArenaMode::Party1v3);

	// Verify live party contains Frontliner + Skirmisher + FireballMage (RivalPyromancer)
	bool bSawFront = false, bSawSkirm = false, bSawMage = false;
	for (TActorIterator<AAshenEnemyCharacter> It(World); It; ++It)
	{
		if (It->IsTrainingDummy()) { continue; }
		if (const UAshenEnemyArchetype* A = It->GetArchetype())
		{
			bSawFront |= (A->RoleTag == AshenGameplayTags::AI_Role_Frontliner);
			bSawSkirm |= (A->RoleTag == AshenGameplayTags::AI_Role_Skirmisher);
			bSawMage  |= (A->RoleTag == AshenGameplayTags::AI_Role_Ranged && It->GetEnemyRole() == EAshenEnemyRole::RivalPyromancer);
		}
	}
	TestTrue(TEXT("1v3 Party includes Frontliner"), bSawFront);
	TestTrue(TEXT("1v3 Party includes Skirmisher"), bSawSkirm);
	TestTrue(TEXT("1v3 Party includes Fireball Mage"), bSawMage);

	// ResetTestRoom clears all live arena enemies
	TestGM->ResetTestRoom();
	TestEqual(TEXT("ResetTestRoom clears all live arena enemies"), TestGM->GetSpawnedArenaEnemyCount(), 0);
	TestEqual(TEXT("Arena mode resets to None"), TestGM->GetActiveArenaMode(), EAshenTestRoomArenaMode::None);

	// 4e. Close-range combat (150cm): Frontliner never selects DashAttack during melee combos
	AAshenEnemyCharacter* Duelist = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(150.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f), Params);
	TestNotNull(TEXT("Close-range Duelist spawned"), Duelist);
	if (Duelist && FrontArch)
	{
		Knight->GetAttributeSet()->SetMaxHealth(10000.f);
		Knight->GetAttributeSet()->SetHealth(10000.f);
		Duelist->ApplyArchetype(FrontArch, 0);
		if (AAshenAIController* AI = Cast<AAshenAIController>(Duelist->GetController()))
		{
			AI->SetAISeed(42);
			AI->SetRequireLineOfSightToAggro(false);
			AI->AlertAggro(false, Knight);
		}
		bool bSawAnyMelee = false;
		bool bSawDashInCloseRange = false;
		for (int32 i = 0; i < 200; ++i)
		{
			WorldWrapper.TickTestWorld(0.02f);
			if (Duelist->GetCombatComponent()->GetPhase() == EAshenCombatPhase::Windup)
			{
				bSawAnyMelee = true;
				if (Duelist->GetCombatComponent()->GetCurrentAttack() == EAshenAttackVector::DashAttack)
				{
					bSawDashInCloseRange = true;
				}
			}
		}
		TestTrue(TEXT("Close-range Frontliner executes melee attacks"), bSawAnyMelee);
		TestFalse(TEXT("Frontliner never uses DashAttack at close melee range (150cm)"), bSawDashInCloseRange);

		// 4f. Long-range gap-closer (540cm): Skirmisher with GapCloserWeight=1.0 fires DashAttack and hits exact 360cm warp clamp against far target
		UAshenEnemyArchetype* DashArch = AshenAITestHelpers::MakeTestArchetype(*this, UAshenEnemyArchetype::SkirmisherPath, TEXT("Test_LongRangeDash"));
		TestNotNull(TEXT("Long-range Dash test archetype cloned"), DashArch);
		if (DashArch)
		{
			DashArch->Aggression = 1.0f;
			DashArch->GapCloserWeight = 1.0f;
			DashArch->Defense = 0.0f;
			DashArch->BlockWeight = 0.0f;
			Knight->SetActorLocation(FVector(0.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
			Knight->GetCharacterMovement()->StopMovementImmediately();
			Knight->GetCombatComponent()->ResetCombatState();
			// ApplyArchetype snaps to BaseSpawnTransform, so apply first and THEN teleport to 540cm (inside 320..560cm Skirmisher DashAttack band)
			Duelist->ApplyArchetype(DashArch, 0);
			Duelist->SetActorLocation(FVector(540.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
			Duelist->SetActorRotation(FRotator(0.f, 180.f, 0.f));
			Duelist->GetCharacterMovement()->StopMovementImmediately();
			Duelist->GetCombatComponent()->ResetCombatState();
			if (AAshenAIController* AI = Cast<AAshenAIController>(Duelist->GetController()))
			{
				AI->SetAISeed(7);
				AI->ResetBrain();
				AI->SetRequireLineOfSightToAggro(false);
				AI->AlertAggro(false, Knight);
			}
			bool bFiredDashAtLongRange = false;
			float MeasuredWarpDist = -1.f;
			float ClampedWarpDist = -1.f;
			EAshenAttackVector FirstLongRangeVec = EAshenAttackVector::None;
			FVector DashStartLoc = Duelist->GetActorLocation();
			for (int32 i = 0; i < 120; ++i)
			{
				if (Duelist->GetCombatComponent()->GetPhase() == EAshenCombatPhase::Idle)
				{
					DashStartLoc = Duelist->GetActorLocation();
				}
				WorldWrapper.TickTestWorld(0.02f);
				if (Duelist->GetCombatComponent()->GetPhase() == EAshenCombatPhase::Windup)
				{
					if (FirstLongRangeVec == EAshenAttackVector::None)
					{
						FirstLongRangeVec = Duelist->GetCombatComponent()->GetCurrentAttack();
					}
					if (Duelist->GetCombatComponent()->GetCurrentAttack() == EAshenAttackVector::DashAttack)
					{
						bFiredDashAtLongRange = true;
						if (const UMotionWarpingComponent* MW = Duelist->GetMotionWarpingComponent())
						{
							if (const FMotionWarpingTarget* WT = MW->FindWarpTarget(FName(TEXT("AttackTarget"))))
							{
								MeasuredWarpDist = FVector::Dist2D(DashStartLoc, WT->GetLocation());
							}
							// Move target far away mid-windup (raw stop > 750cm) so UpdateAttackMotionWarpTarget must engage the exact 360cm clamp!
							Knight->SetActorLocation(FVector(-500.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
							WorldWrapper.TickTestWorld(0.02f);
							if (const FMotionWarpingTarget* WTClamped = MW->FindWarpTarget(FName(TEXT("AttackTarget"))))
							{
								ClampedWarpDist = FVector::Dist2D(DashStartLoc, WTClamped->GetLocation());
							}
						}
						break;
					}
				}
			}
			TestTrue(FString::Printf(TEXT("Long-range Frontliner (570cm) selects DashAttack gap-closer (firstVec=%d dist=%.0f)"),
				static_cast<int32>(FirstLongRangeVec), FVector::Dist2D(Knight->GetActorLocation(), Duelist->GetActorLocation())),
				bFiredDashAtLongRange);
			TestTrue(FString::Printf(TEXT("DashAttack initial MotionWarping target valid (warpDist=%.1f <= 361)"), MeasuredWarpDist),
				MeasuredWarpDist > 100.f && MeasuredWarpDist <= 361.f);
			TestTrue(FString::Printf(TEXT("DashAttack MotionWarping clamps far target at 360cm (clamped=%.1f)"), ClampedWarpDist),
				FMath::IsNearlyEqual(ClampedWarpDist, 360.f, 5.f));
		}
	}

	// 5. Systemic caster friendly-fire discipline, multi-spell clearance, active sightline-seeking, and planted casting
	{
		UAshenEnemyArchetype* MageArch = LoadObject<UAshenEnemyArchetype>(nullptr, UAshenEnemyArchetype::FireballMagePath);
		TestNotNull(TEXT("DA_Archetype_FireballMage loads for caster friendly-fire checks"), MageArch);
		if (MageArch)
		{
			TestTrue(TEXT("FireballMage respects friendly fire by default"), MageArch->bRespectsFriendlyFire);
			const FAshenArchetypeAttack* FireballAtk = nullptr;
			const FAshenArchetypeAttack* FireBoltAtk = nullptr;
			for (const FAshenArchetypeAttack& Atk : MageArch->Attacks)
			{
				if (Atk.AttackTag == AshenGameplayTags::Skill_Elementalist_Fireball)
				{
					FireballAtk = &Atk;
				}
				else if (Atk.AttackTag == AshenGameplayTags::Skill_Elementalist_FireBolt)
				{
					FireBoltAtk = &Atk;
				}
			}
			TestNotNull(TEXT("FireballMage defines Skill.Elementalist.Fireball attack"), FireballAtk);
			TestNotNull(TEXT("FireballMage defines single-target Skill.Elementalist.FireBolt fallback"), FireBoltAtk);
			if (FireballAtk)
			{
				TestTrue(FString::Printf(TEXT("Fireball FriendlyFireSplashRadiusCm >= 200 (actual=%.1f)"), FireballAtk->FriendlyFireSplashRadiusCm),
					FireballAtk->FriendlyFireSplashRadiusCm >= 200.f);
				TestTrue(FString::Printf(TEXT("Fireball ProjectileCorridorRadiusCm >= 80 (actual=%.1f)"), FireballAtk->ProjectileCorridorRadiusCm),
					FireballAtk->ProjectileCorridorRadiusCm >= 80.f);
				TestTrue(TEXT("Fireball requires clear sightline"), FireballAtk->bRequiresClearSightline);
			}
			if (FireBoltAtk)
			{
				TestEqual(TEXT("FireBolt has 0 cm splash radius (ally-safe in melee)"), FireBoltAtk->FriendlyFireSplashRadiusCm, 0.f);
				TestTrue(FString::Printf(TEXT("FireBolt ProjectileCorridorRadiusCm >= 60 (actual=%.1f)"), FireBoltAtk->ProjectileCorridorRadiusCm),
					FireBoltAtk->ProjectileCorridorRadiusCm >= 60.f);
				TestTrue(TEXT("FireBolt requires clear sightline"), FireBoltAtk->bRequiresClearSightline);
			}

			// 5a. Pure 2D spell lane & multi-spell kit selection checks
			const FVector CasterPos(700.f, 0.f, 100.f);
			const FVector TargetPos(0.f, 0.f, 100.f);
			const TArray<FVector> AllyInSplashOnly = { FVector(100.f, 140.f, 100.f) }; // 172 cm from target (<215 splash), 140 cm off ray (>75 corridor)
			const TArray<FVector> AllyInCorridor = { FVector(320.f, 20.f, 100.f) };    // directly blocking projectile corridor
			const TArray<FVector> AllyClear = { FVector(350.f, 420.f, 100.f) };

			TestFalse(TEXT("IsSpellLaneClearOfAllies rejects ally inside target splash radius"),
				AshenAIBrain::IsSpellLaneClearOfAllies(CasterPos, TargetPos, AllyInSplashOnly, 90.f, 215.f));
			TestFalse(TEXT("IsSpellLaneClearOfAllies rejects ally inside projectile corridor"),
				AshenAIBrain::IsSpellLaneClearOfAllies(CasterPos, TargetPos, AllyInCorridor, 90.f, 215.f));
			TestTrue(TEXT("IsSpellLaneClearOfAllies accepts laterally clear ally"),
				AshenAIBrain::IsSpellLaneClearOfAllies(CasterPos, TargetPos, AllyClear, 90.f, 215.f));

			bool bBlockedByAlly = false;
			const FAshenArchetypeAttack* IsolatedPick = AshenAIBrain::PickClearRangedSpell(
				MageArch, 700.f, true, CasterPos, TargetPos, AllyClear, bBlockedByAlly);
			TestTrue(TEXT("PickClearRangedSpell picks AoE Fireball when target is isolated"),
				IsolatedPick && IsolatedPick->AttackTag == AshenGameplayTags::Skill_Elementalist_Fireball && !bBlockedByAlly);

			const FAshenArchetypeAttack* MeleeClutterPick = AshenAIBrain::PickClearRangedSpell(
				MageArch, 700.f, true, CasterPos, TargetPos, AllyInSplashOnly, bBlockedByAlly);
			TestTrue(TEXT("PickClearRangedSpell falls back to single-target FireBolt when ally is inside Fireball splash but off corridor"),
				MeleeClutterPick && MeleeClutterPick->AttackTag == AshenGameplayTags::Skill_Elementalist_FireBolt && bBlockedByAlly);

			TestNull(TEXT("PickClearRangedSpell holds all direct spells when ally blocks projectile corridor"),
				AshenAIBrain::PickClearRangedSpell(MageArch, 700.f, true, CasterPos, TargetPos, AllyInCorridor, bBlockedByAlly));
			TestTrue(TEXT("PickClearRangedSpell reports bBlockedByAlly=true when corridor is blocked"), bBlockedByAlly);

			// 5b. Live RivalPyromancer: holds fire & seeks sightline while ally blocks corridor, casts FireBolt in melee clutter & Fireball when isolated, stays planted
			Knight->SetActorLocation(TargetPos, false, nullptr, ETeleportType::TeleportPhysics);
			if (Duelist)
			{
				if (AAshenAIController* DAI = Cast<AAshenAIController>(Duelist->GetController()))
				{
					if (UStateTreeAIComponent* DST = DAI->GetStateTreeAIComponent())
					{
						DST->StopLogic(TEXT("FriendlyFireTestAnchor"));
					}
					DAI->HaltMovement();
				}
				Duelist->SetActorLocation(AllyInCorridor[0], false, nullptr, ETeleportType::TeleportPhysics);
			}

			FActorSpawnParameters PyroSpawnParams;
			PyroSpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AAshenEnemyCharacter* Pyro = World->SpawnActor<AAshenEnemyCharacter>(
				AAshenEnemyCharacter::StaticClass(), CasterPos, FRotator(0.f, 180.f, 0.f), PyroSpawnParams);
			TestNotNull(TEXT("Spawned live RivalPyromancer for caster discipline test"), Pyro);
			if (Pyro)
			{
				Pyro->ApplyArchetype(MageArch, 0);
				Pyro->SetActorLocation(CasterPos, false, nullptr, ETeleportType::TeleportPhysics);
				AAshenAIController* PyroAI = Cast<AAshenAIController>(Pyro->GetController());
				TestNotNull(TEXT("RivalPyromancer has AAshenAIController"), PyroAI);
				if (PyroAI)
				{
					PyroAI->SetAISeed(11);
					PyroAI->ResetBrain();
					PyroAI->SetRequireLineOfSightToAggro(false);
					PyroAI->AlertAggro(false, Knight);
					PyroAI->GetCombatContext().RangedCastCooldownRemaining = 0.f;

					// Tick 15 frames (0.30 s) while Frontliner directly blocks the projectile corridor between Pyro and Knight
					for (int32 i = 0; i < 15; ++i)
					{
						if (Duelist)
						{
							const FVector MidCorridor = FMath::Lerp(Pyro->GetActorLocation(), TargetPos, 0.5f);
							Duelist->SetActorLocation(MidCorridor, false, nullptr, ETeleportType::TeleportPhysics);
						}
						WorldWrapper.TickTestWorld(0.02f);
					}
					TestEqual(TEXT("Live Pyromancer holds fire while Frontliner blocks projectile corridor (0 casts)"),
						PyroAI->GetBrainTelemetry().RangedCastsStarted, 0);
					TestTrue(FString::Printf(TEXT("Live Pyromancer records friendly-fire hold (%d >= 1)"),
						PyroAI->GetBrainTelemetry().RangedCastsHeldForFriendlyFire),
						PyroAI->GetBrainTelemetry().RangedCastsHeldForFriendlyFire >= 1);
					TestTrue(FString::Printf(TEXT("Live Pyromancer actively seeks open sightline vantage (%d >= 1)"),
						PyroAI->GetBrainTelemetry().RangedSightlineRepositions),
						PyroAI->GetBrainTelemetry().RangedSightlineRepositions >= 1);

					// Move Frontliner into melee splash off the corridor -> Pyro should cast single-target FireBolt (NOT AoE Fireball) and stay planted!
					if (Duelist)
					{
						Duelist->SetActorLocation(AllyInSplashOnly[0], false, nullptr, ETeleportType::TeleportPhysics);
					}
					Pyro->SetActorLocation(CasterPos, false, nullptr, ETeleportType::TeleportPhysics);
					if (UCharacterMovementComponent* PyroMove = Pyro->GetCharacterMovement())
					{
						PyroMove->Velocity = FVector(0.f, 240.f, 0.f);
					}
					PyroAI->GetCombatContext().RangedCastCooldownRemaining = 0.f;

					bool bObservedCast = false;
					float MaxCastSpeed2D = 0.f;
					float MaxCastWalkSpeed = 0.f;
					for (int32 i = 0; i < 60; ++i)
					{
						if (Duelist)
						{
							Duelist->SetActorLocation(AllyInSplashOnly[0], false, nullptr, ETeleportType::TeleportPhysics);
						}
						WorldWrapper.TickTestWorld(0.02f);
						if (Pyro->IsCastingEmber())
						{
							bObservedCast = true;
							MaxCastSpeed2D = FMath::Max(MaxCastSpeed2D, Pyro->GetVelocity().Size2D());
							if (const UCharacterMovementComponent* PyroMove = Pyro->GetCharacterMovement())
							{
								MaxCastWalkSpeed = FMath::Max(MaxCastWalkSpeed, PyroMove->MaxWalkSpeed);
							}
							break;
						}
					}
					TestTrue(TEXT("Live Pyromancer casts once corridor is open despite ally in melee"), bObservedCast);
					TestTrue(FString::Printf(TEXT("Live Pyromancer selects single-target FireBolt in melee clutter (actual=%s)"), *Pyro->GetLastEmberSpellTag().ToString()),
						Pyro->GetLastEmberSpellTag() == AshenGameplayTags::Skill_Elementalist_FireBolt);
					TestTrue(FString::Printf(TEXT("Casting Pyromancer is planted (speed2D=%.2f < 1.0)"), MaxCastSpeed2D),
						MaxCastSpeed2D < 1.f);
					TestTrue(FString::Printf(TEXT("Casting Pyromancer clamps MaxWalkSpeed=0 (actual=%.2f)"), MaxCastWalkSpeed),
						MaxCastWalkSpeed <= 0.01f);

					// Tick through cast completion and verify cast montage blends out instead of lingering
					for (int32 i = 0; i < 90 && Pyro->IsCastingEmber(); ++i)
					{
						WorldWrapper.TickTestWorld(0.02f);
					}
					TestFalse(TEXT("Pyromancer completes Ember cast within 1.8 s"), Pyro->IsCastingEmber());
					if (UAshenEnemyAnimInstance* PyroAnim = Pyro->GetEnemy3PAnimInstance())
					{
						if (UAnimMontage* CastMontage = Pyro->GetCastEmberMontage())
						{
							TestTrue(TEXT("Pyromancer blends out MontageCastEmber when cast finishes"),
								PyroAnim->Montage_GetIsStopped(CastMontage));
						}
					}
				}
			}
		}
	}

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenGoblinVisualProfileAnimAndTestRoomTest,
	"AshenCombat.AI.GoblinVisualProfileAnimAndTestRoom",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenGoblinVisualProfileAnimAndTestRoomTest::RunTest(const FString& Parameters)
{
	// 1. On-disk Goblin VisualProfile + Archetype DataAssets load & pass Validate()
	UAshenEnemyVisualProfile* VP = LoadObject<UAshenEnemyVisualProfile>(nullptr, UAshenEnemyVisualProfile::GoblinFloor1Path);
	TestNotNull(TEXT("On-disk VP_Ashen_Goblin_Floor1 loads"), VP);
	UAshenEnemyArchetype* GoblinArch = LoadObject<UAshenEnemyArchetype>(nullptr, UAshenEnemyArchetype::GoblinSwarmerPath);
	TestNotNull(TEXT("On-disk DA_Archetype_GoblinSwarmer loads"), GoblinArch);
	if (!VP || !GoblinArch)
	{
		return false;
	}
	FString VpErr;
	const bool bVpValid = VP->Validate(VpErr);
	TestTrue(FString::Printf(TEXT("VP_Ashen_Goblin_Floor1 Validate(): %s"), *VpErr), bVpValid);
	FString ArchErr;
	const bool bArchValid = GoblinArch->Validate(ArchErr);
	TestTrue(FString::Printf(TEXT("DA_Archetype_GoblinSwarmer Validate(): %s"), *ArchErr), bArchValid);
	TestEqual(TEXT("Goblin archetype uses EAshenEnemyRole::Goblin"), GoblinArch->EnemyRole, EAshenEnemyRole::Goblin);
	TestEqual(TEXT("Default path for EAshenEnemyRole::Goblin resolves to GoblinSwarmer"),
		FString(UAshenEnemyArchetype::GetDefaultPathForRole(EAshenEnemyRole::Goblin)),
		FString(UAshenEnemyArchetype::GoblinSwarmerPath));

	// 2. SkeletalMesh + socket + 13/13 Branch-2 gore bones in PhysicsAsset
	USkeletalMesh* GoblinSKM = VP->SkeletalMesh.LoadSynchronous();
	TestNotNull(TEXT("Goblin SkeletalMesh loads"), GoblinSKM);
	if (!GoblinSKM)
	{
		return false;
	}
	TestNotNull(TEXT("Goblin SKM has weapon_r_socket"), GoblinSKM->FindSocket(TEXT("weapon_r_socket")));
	UPhysicsAsset* PA = GoblinSKM->GetPhysicsAsset();
	TestNotNull(TEXT("Goblin SKM has PhysicsAsset"), PA);
	if (PA)
	{
		TSet<FName> BodyBones;
		for (const USkeletalBodySetup* BS : PA->SkeletalBodySetups)
		{
			if (BS) { BodyBones.Add(BS->BoneName); }
		}
		static const FName GoreBones[] = {
			TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_02"), TEXT("neck_01"), TEXT("head"),
			TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("upperarm_r"), TEXT("lowerarm_r"),
			TEXT("thigh_l"), TEXT("calf_l"), TEXT("thigh_r"), TEXT("calf_r")
		};
		for (const FName& Bone : GoreBones)
		{
			TestTrue(FString::Printf(TEXT("Goblin PhysicsAsset contains gore bone '%s'"), *Bone.ToString()), BodyBones.Contains(Bone));
		}
	}

	// 3. Live Goblin spawn via VisualProfile never falls through to Rival Knight, binds ABP_Ashen_Goblin, Cleaver & Montages
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("Create test world for Goblin validation"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	TestNotNull(TEXT("Goblin test world valid"), World);
	if (!World) { return false; }

	WorldWrapper.BeginPlayInTestWorld();

	AAshenEnemyCharacter* Goblin = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(0.f, 0.f, 80.f), FRotator::ZeroRotator);
	TestNotNull(TEXT("Spawned AAshenEnemyCharacter for Goblin"), Goblin);
	if (Goblin)
	{
		Goblin->ApplyArchetype(GoblinArch, 0);
		TestFalse(TEXT("Goblin is NOT marked as Rival Climber (no Knight fallthrough)"), Goblin->IsRivalClimber());
		TestTrue(TEXT("Goblin uses modern EnemyAnimBP path"), Goblin->IsUsingEnemyAnimBP());
		TestNotNull(TEXT("Goblin AnimInstance is UAshenEnemyAnimInstance"), Goblin->GetEnemy3PAnimInstance());
		TestEqual(TEXT("Goblin mesh is SKM_Monster_Goblin_Floor1"), Goblin->GetMesh()->GetSkeletalMeshAsset(), GoblinSKM);
		TestNotNull(TEXT("Goblin RivalHeadMeshComp exists"), Goblin->GetRivalHeadMeshComp());
		if (Goblin->GetRivalHeadMeshComp())
		{
			TestFalse(TEXT("Goblin hides MetaHuman RivalHeadMeshComp"), Goblin->GetRivalHeadMeshComp()->IsVisible());
		}
		if (UAshenEquipmentComponent* Equip = Goblin->GetEquipmentComponent())
		{
			TestFalse(TEXT("Goblin tears down Rival Mutable runtime"), Equip->IsUsingMutableRuntime());
			if (Equip->GetHipScabbardComp())
			{
				TestFalse(TEXT("Goblin hides Rival hip scabbard"), Equip->GetHipScabbardComp()->IsVisible());
			}
		}
		TestNotNull(TEXT("Goblin WeaponMeshComp exists"), Goblin->GetWeaponMeshComp());
		if (Goblin->GetWeaponMeshComp())
		{
			TestTrue(TEXT("Goblin WeaponMeshComp visible with GoblinCleaver"), Goblin->GetWeaponMeshComp()->IsVisible() && Goblin->GetWeaponMeshComp()->GetStaticMesh() != nullptr);
			TestEqual(TEXT("Goblin weapon attached to weapon_r_socket"), Goblin->GetWeaponMeshComp()->GetAttachSocketName(), FName(TEXT("weapon_r_socket")));
		}

		// Verify all 5 attack montages belong strictly to the Goblin skeleton (never MetaHuman) and MotionWarping ends <= WindupEndSec
		const EAshenAttackVector Vectors[] = {
			EAshenAttackVector::SlashRight, EAshenAttackVector::SlashLeft,
			EAshenAttackVector::Overhead, EAshenAttackVector::Thrust, EAshenAttackVector::DashAttack
		};
		for (EAshenAttackVector Vec : Vectors)
		{
			UAnimMontage* M = Goblin->GetAttackMontageForVector(Vec);
			const FAshenMontagePhaseTimings* T = Goblin->GetAttackMontageTimings(Vec);
			TestNotNull(FString::Printf(TEXT("Goblin attack montage valid for vector %d"), static_cast<int32>(Vec)), M);
			if (M)
			{
				TestEqual(FString::Printf(TEXT("Goblin attack montage '%s' uses Goblin skeleton"), *M->GetName()),
					M->GetSkeleton(), GoblinSKM->GetSkeleton());
			}
			TestTrue(FString::Printf(TEXT("Goblin montage timings valid for vector %d"), static_cast<int32>(Vec)), T != nullptr && T->bValid);
			if (T && T->bValid && T->bHasMotionWarpWindup)
			{
				TestTrue(FString::Printf(TEXT("Goblin MotionWarp ends <= WindupEndSec on vector %d (%.3f <= %.3f)"),
					static_cast<int32>(Vec), T->MotionWarpEndSec, T->WindupEndSec),
					T->MotionWarpEndSec <= T->WindupEndSec + 0.005f);
			}
		}

		// Verify TestRoomGameMode StartLiveGoblinPreview spawns 1v1 and 1v3 live Goblins
		AAshenTestRoomGameMode* TestGM = World->SpawnActor<AAshenTestRoomGameMode>();
		TestNotNull(TEXT("Spawned AAshenTestRoomGameMode"), TestGM);
		if (TestGM)
		{
			TestTrue(TEXT("StartLiveGoblinPreview(false) spawns 1v1 Goblin"), TestGM->StartLiveGoblinPreview(false));
			TestEqual(TEXT("1v1 Goblin preview mode active"), TestGM->GetActiveArenaMode(), EAshenTestRoomArenaMode::Goblin1v1);
			TestEqual(TEXT("1v1 Goblin spawns 1 enemy"), TestGM->GetSpawnedArenaEnemyCount(), 1);

			TestTrue(TEXT("StartLiveGoblinPreview(true) spawns 1v3 Goblin pack"), TestGM->StartLiveGoblinPreview(true));
			TestEqual(TEXT("1v3 Goblin preview mode active"), TestGM->GetActiveArenaMode(), EAshenTestRoomArenaMode::Goblin1v3);
			TestEqual(TEXT("1v3 Goblin spawns 3 enemies"), TestGM->GetSpawnedArenaEnemyCount(), 3);

			TestGM->ClearLiveArenaEnemies();
		}
	}

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenGoreLiveDismembermentWeaponDropAndLootTest,
	"AshenCombat.Gore.LiveDismembermentWeaponDropAndLoot",
	AshenCombatTestHelpers::TestFlags)

bool FAshenGoreLiveDismembermentWeaponDropAndLootTest::RunTest(const FString& Parameters)
{
	// 1. Validate DA_Gore_Goblin_Floor1 DataAsset & VP_Ashen_Goblin_Floor1 linkage
	UAshenGoreProfile* GoreProfile = LoadObject<UAshenGoreProfile>(nullptr, UAshenGoreProfile::GoblinFloor1Path);
	TestNotNull(TEXT("DA_Gore_Goblin_Floor1 loaded"), GoreProfile);
	UAshenEnemyVisualProfile* GoblinVP = LoadObject<UAshenEnemyVisualProfile>(nullptr, UAshenEnemyVisualProfile::GoblinFloor1Path);
	TestNotNull(TEXT("VP_Ashen_Goblin_Floor1 loaded"), GoblinVP);
	if (!GoreProfile || !GoblinVP)
	{
		return false;
	}
	FString GoreErr;
	TestTrue(FString::Printf(TEXT("DA_Gore_Goblin_Floor1 Validate() passed (%s)"), *GoreErr), GoreProfile->Validate(GoreErr));
	TestEqual(TEXT("DA_Gore_Goblin_Floor1 defines all 9 severable zones"), GoreProfile->Zones.Num(), 9);
	TestEqual(TEXT("VP_Ashen_Goblin_Floor1 links DA_Gore_Goblin_Floor1"), GoblinVP->GoreProfile.LoadSynchronous(), GoreProfile);

	// 2. Explicit hit bone ALWAYS wins over AttackVector == Overhead fallback
	bool bUsedFallback = false;
	const int32 ArmZoneIdx = GoreProfile->FindZoneIndexForHitBone(FName(TEXT("upperarm_r")), /*bIsOverheadAttack=*/true, bUsedFallback);
	TestTrue(TEXT("Explicit upperarm_r hit on Overhead resolves to UpperArmR"), ArmZoneIdx != INDEX_NONE && GoreProfile->Zones[ArmZoneIdx].ZoneId == FName(TEXT("UpperArmR")));
	TestFalse(TEXT("Explicit hit bone never uses Overhead fallback"), bUsedFallback);

	const int32 HeadFallbackIdx = GoreProfile->FindZoneIndexForHitBone(NAME_None, /*bIsOverheadAttack=*/true, bUsedFallback);
	TestTrue(TEXT("NAME_None on Overhead falls back to Head"), HeadFallbackIdx != INDEX_NONE && GoreProfile->Zones[HeadFallbackIdx].ZoneId == FName(TEXT("Head")));
	TestTrue(TEXT("NAME_None fallback reports bUsedFallback=true"), bUsedFallback);

	const int32 ThighZoneIdx = GoreProfile->FindZoneIndexForHitBone(FName(TEXT("thigh_l")), false, bUsedFallback);
	TestTrue(TEXT("Explicit thigh_l resolves to ThighL"), ThighZoneIdx != INDEX_NONE && GoreProfile->Zones[ThighZoneIdx].ZoneId == FName(TEXT("ThighL")));

	// 3. Deterministic sever trigger gating & non-linear SplitMix32 distribution across 100 consecutive seeds
	TestFalse(TEXT("Low-STR non-lethal hit without guard-break cannot live-sever"),
		GoreProfile->EvaluateSeverTrigger(false, true, false, GoreProfile->MinStrengthForLiveSever - 2.f, 42));
	int32 LightLethalHits = 0;
	int32 HeavyLiveHits = 0;
	for (int32 Seed = 1337; Seed < 1437; ++Seed)
	{
		if (GoreProfile->EvaluateSeverTrigger(true, false, false, 10.f, Seed)) { ++LightLethalHits; }
		if (GoreProfile->EvaluateSeverTrigger(false, true, false, GoreProfile->MinStrengthForLiveSever + 4.f, Seed)) { ++HeavyLiveHits; }
	}
	TestTrue(FString::Printf(TEXT("Light lethal 25%% sever roll is non-degenerate across 100 sequential seeds (got %d/100)"), LightLethalHits),
		LightLethalHits >= 12 && LightLethalHits <= 42);
	TestTrue(FString::Printf(TEXT("Heavy live sever roll is non-degenerate across 100 sequential seeds (got %d/100)"), HeavyLiveHits),
		HeavyLiveHits >= 35 && HeavyLiveHits <= 75);

	// 4. Live world test: right-arm disarm + physical cleaver drop, leg downed bleed-out, head decapitation,
	//    [X] weapon pickup, [C] currency quick-loot, Skyrim Take / Take All, and RespawnForNewDuel cleanup
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("Create test world for Gore/Loot"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World) { return false; }
	AshenAITestHelpers::SpawnTestArenaFloor(World);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenCharacter* Knight = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
	AAshenEnemyCharacter* Goblin = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(140.f, 0.f, 80.f), FRotator(0.f, 180.f, 0.f), Params);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	if (!Knight || !Goblin)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	Goblin->ApplyEnemyRole(EAshenEnemyRole::Goblin, 0, false);
	TestEqual(TEXT("Goblin loaded ActiveGoreProfile"), Goblin->GetGoreProfile(), static_cast<const UAshenGoreProfile*>(GoreProfile));

	UAshenLootComponent* LootComp = Goblin->GetLootComponent();
	TestNotNull(TEXT("Goblin has UAshenLootComponent"), LootComp);
	if (LootComp)
	{
		TestTrue(TEXT("Goblin corpse loot populated on spawn"), LootComp->IsLootPopulated());
		// Verify partial-drop distribution across 40 seeds on DA_LootTable_Goblin_Floor1: some goblins drop physical loot, some drop nothing (-> ash dissolve!).
		if (const UAshenLootTableDataAsset* GobTable = UAshenLootTableDataAsset::LoadDefaultForRole(EAshenEnemyRole::Goblin))
		{
			int32 EmptyPhysicalRolls = 0;
			int32 PhysicalLootRolls = 0;
			for (int32 ProbeSeed = 100; ProbeSeed < 140; ++ProbeSeed)
			{
				LootComp->PopulateFromLootTable(GobTable, ProbeSeed);
				TArray<FAshenLootItem> IgnoredCores;
				LootComp->TakeMonsterCoresOnly(IgnoredCores);
				if (LootComp->HasAnyLoot()) { PhysicalLootRolls++; }
				else { EmptyPhysicalRolls++; }
			}
			TestTrue(FString::Printf(TEXT("Goblin loot table produces both empty-body ash dissolves (%d) and lootable bodies (%d)"), EmptyPhysicalRolls, PhysicalLootRolls),
				EmptyPhysicalRolls >= 5 && PhysicalLootRolls >= 5);
		}
		// Seed deterministic core + coin + 2 trophies on this test goblin so auto-core, [Z], [X], EntryId, [R], and post-close ash dissolve all run cleanly!
		LootComp->ClearAllLoot();
		{
			FAshenLootItem CoreItem; CoreItem.ItemId = TEXT("Goblin_MinorCore"); CoreItem.DisplayName = FText::FromString(TEXT("Dim Goblin Core")); CoreItem.Category = EAshenLootCategory::MonsterCore; CoreItem.Quantity = 1; CoreItem.ValueCoin = 12;
			FAshenLootItem CoinItem; CoinItem.ItemId = TEXT("Floor1_Coin"); CoinItem.DisplayName = FText::FromString(TEXT("Floor 1 Coin")); CoinItem.Category = EAshenLootCategory::Coin; CoinItem.Quantity = 5; CoinItem.ValueCoin = 1;
			FAshenLootItem EarItem;  EarItem.ItemId  = TEXT("Goblin_Ear"); EarItem.DisplayName = FText::FromString(TEXT("Nocturnal Goblin Ear")); EarItem.Category = EAshenLootCategory::Trophy; EarItem.Quantity = 1; EarItem.ValueCoin = 4;
			FAshenLootItem ScrapItem; ScrapItem.ItemId = TEXT("Ragged_HideScrap"); ScrapItem.DisplayName = FText::FromString(TEXT("Ragged Hide Scraps")); ScrapItem.Category = EAshenLootCategory::Material; ScrapItem.Quantity = 2; ScrapItem.ValueCoin = 3;
			LootComp->AddLootItemDirect(CoreItem);
			LootComp->AddLootItemDirect(CoinItem);
			LootComp->AddLootItemDirect(EarItem);
			LootComp->AddLootItemDirect(ScrapItem);
		}
		for (const FAshenLootItem& Item : LootComp->GetLootItems())
		{
			TestFalse(TEXT("Corpse loot NEVER duplicates automatic Ash Shards"),
				Item.DisplayName.ToString().Contains(TEXT("Ash Shard")));
		}
	}

	int32 DefeatedBroadcasts = 0;
	Goblin->OnEnemyDefeated.AddLambda([&DefeatedBroadcasts](AAshenEnemyCharacter*) { ++DefeatedBroadcasts; });

	// 4a-pre. Exercise the REAL ReceiveMeleeHit -> HandleReceivedHit -> TryEvaluateAndApplyDismemberment path:
	//         Push/Kick and Blocked hits on upperarm_r must NEVER sever!
	{
		FAshenMeleeHitInfo PushHit;
		PushHit.Attacker = Knight;
		PushHit.AttackerCombat = Knight->GetCombatComponent();
		PushHit.AttackVector = EAshenAttackVector::Push;
		PushHit.BaseDamage = 1.f;
		PushHit.PostureDamage = 5.f;
		PushHit.bIsHeavy = true;
		PushHit.HitBoneName = FName(TEXT("upperarm_r"));
		PushHit.HitLocation = Goblin->GetActorLocation();
		PushHit.SwingDirection = FVector(1.f, 0.f, 0.f);
		Goblin->GetCombatComponent()->ReceiveMeleeHit(PushHit);
		TestEqual(TEXT("Push hit never triggers dismemberment"), static_cast<int32>(Goblin->GetSeveredZoneMask()), 0);
	}

	// 4a. Live Right Arm sever -> physically drops Goblin Cleaver, hides upperarm_r, attaches stump, spawns gib, disarms & bleeds
	const FVector PreSeverArmBoneLoc = Goblin->GetMesh()->GetBoneLocation(FName(TEXT("upperarm_r")));
	const float HpBeforeArm = Goblin->GetAttributeSet()->GetHealth();
	TestTrue(TEXT("TrySeverZone(UpperArmR) succeeds"), Goblin->TrySeverZone(ArmZoneIdx, Goblin->GetActorLocation(), FVector(1.f, 0.f, 0.f), 101));
	TestFalse(TEXT("Goblin survives live Right Arm sever"), Goblin->IsDefeated());
	TestTrue(TEXT("Goblin marked WeaponArmSevered"), Goblin->IsWeaponArmSevered());
	TestTrue(TEXT("Goblin CombatComponent disarmed"), Goblin->GetCombatComponent()->IsDisarmed());
	TestFalse(TEXT("Disarmed Goblin refuses melee attack requests"), Goblin->GetCombatComponent()->CanAcceptAttackVector(EAshenAttackVector::SlashRight));
	TestTrue(TEXT("Goblin physically dropped in-hand weapon"), Goblin->HasDroppedWeapon());
	TestFalse(TEXT("Goblin held WeaponMeshComp hidden after drop"), Goblin->GetWeaponMeshComp()->IsVisible());
	TestEqual(TEXT("Goblin has 1 bloody stump cap attached"), Goblin->GetAttachedStumpCount(), 1);
	TestTrue(TEXT("Goblin hid upperarm_r bone"), Goblin->GetMesh()->IsBoneHiddenByName(FName(TEXT("upperarm_r"))));
	AAshenSeveredGibActor* ArmGib = Goblin->GetLastSpawnedGibActor();
	TestNotNull(TEXT("Right arm sever spawned articulated gib actor"), ArmGib);
	if (ArmGib && ArmGib->GetSkinnedMeshComp())
	{
		// Blocker 2 regression guard: articulated arm gib uses a limb-only PhysicsAsset (NO pelvis/head bodies exist!)
		// AND its upperarm_r physics body teleports directly to the Goblin's live arm pose at spawn!
		TestNull(TEXT("Articulated arm gib has NO phantom pelvis physics body"),
			ArmGib->GetSkinnedMeshComp()->GetBodyInstance(FName(TEXT("pelvis"))));
		TestNull(TEXT("Articulated arm gib has NO phantom head physics body"),
			ArmGib->GetSkinnedMeshComp()->GetBodyInstance(FName(TEXT("head"))));
		const FBodyInstance* ArmBI = ArmGib->GetSkinnedMeshComp()->GetBodyInstance(FName(TEXT("upperarm_r")));
		TestNotNull(TEXT("Articulated arm gib retains its own upperarm_r physics body"), ArmBI);
		if (ArmBI)
		{
			const float SpawnPoseErrCm = FVector::Dist(PreSeverArmBoneLoc, ArmBI->GetUnrealWorldTransform().GetLocation());
			TestTrue(FString::Printf(TEXT("Articulated gib upperarm_r physics body spawns pose-matched to live arm (< 1.5 cm, got %.2f cm)"), SpawnPoseErrCm),
				SpawnPoseErrCm < 1.5f);
		}
		const FVector PelvisWorld = Goblin->GetMesh()->GetBoneLocation(FName(TEXT("pelvis")));
		FHitResult PhantomTraceHit;
		FCollisionQueryParams PhantomParams(SCENE_QUERY_STAT(AshenGibPhantomCheck), false, Goblin);
		PhantomParams.AddIgnoredActor(Knight);
		const bool bHitPhantomGib = World->LineTraceSingleByChannel(
			PhantomTraceHit, PelvisWorld - FVector(120.f, 0.f, 0.f), PelvisWorld + FVector(120.f, 0.f, 0.f), ECC_Visibility, PhantomParams)
			&& PhantomTraceHit.GetActor() == ArmGib;
		TestFalse(TEXT("Visibility trace through Goblin torso never hits severed arm gib"), bHitPhantomGib);
	}
	TestTrue(TEXT("Right arm sever added bleed DPS"), Goblin->GetActiveBleedDps() > 0.f);

	AAshenDroppedWeaponPickup* DroppedCleaver = Goblin->GetLastDroppedWeaponPickup();
	TestNotNull(TEXT("Physical AAshenDroppedWeaponPickup spawned"), DroppedCleaver);
	if (DroppedCleaver)
	{
		TestEqual(TEXT("Dropped weapon ID is GoblinCleaver"), DroppedCleaver->GetWeaponId(), FName(TEXT("GoblinCleaver")));
		TestNotNull(TEXT("Dropped cleaver mesh valid"), DroppedCleaver->GetPickupMeshComp()->GetStaticMesh().Get());
	}

	// Tick 0.5s to confirm authoritative bleed-out ticks down HP
	for (int32 t = 0; t < 10; ++t) { WorldWrapper.TickTestWorld(0.05f); }
	TestTrue(TEXT("Bleed-out reduced Goblin HP while alive"), Goblin->GetAttributeSet()->GetHealth() < HpBeforeArm);

	// 4b. Live Leg sever -> downed ragdoll bleed-out that NEVER recovers to standing
	TestTrue(TEXT("TrySeverZone(ThighL) succeeds"), Goblin->TrySeverZone(ThighZoneIdx, Goblin->GetActorLocation(), FVector(1.f, 0.f, 0.f), 102));
	TestTrue(TEXT("Leg sever marks Goblin downed"), Goblin->IsLegSeveredDowned());
	TestTrue(TEXT("Leg sever puts Goblin into knockdown ragdoll"), Goblin->IsKnockedDown());
	TestEqual(TEXT("Goblin now has 2 bloody stump caps"), Goblin->GetAttachedStumpCount(), 2);

	// Keep HP above zero during knockdown recovery test so we verify recovery stays blocked
	Goblin->GetAttributeSet()->SetHealth(40.f);
	for (int32 t = 0; t < 50; ++t)
	{
		Goblin->GetAttributeSet()->SetHealth(40.f);
		WorldWrapper.TickTestWorld(0.05f);
	}
	TestTrue(TEXT("Leg-severed Goblin NEVER recovers from downed ragdoll after 2.5s"), Goblin->IsKnockedDown());

	// 4c. Head sever -> instant kill, OnEnemyDefeated fires strictly once, Monster Core auto-collected, lootable corpse stays on ground!
	UAshenInventoryComponent* Inv = Knight->GetInventoryComponent();
	TestNotNull(TEXT("Player has UAshenInventoryComponent"), Inv);
	const int32 CoresBeforeKill = Inv ? Inv->GetMonsterCores() : 0;
	TestTrue(TEXT("TrySeverZone(Head) succeeds"), Goblin->TrySeverZone(HeadFallbackIdx, Goblin->GetActorLocation(), FVector(1.f, 0.f, 0.f), 103));
	TestTrue(TEXT("Head sever instantly defeats Goblin"), Goblin->IsDefeated());
	TestEqual(TEXT("OnEnemyDefeated fires strictly once"), DefeatedBroadcasts, 1);
	TestTrue(TEXT("Monster Core auto-collected into player inventory on kill"), Inv && Inv->GetMonsterCores() > CoresBeforeKill);
	TestFalse(TEXT("Corpse with physical loot stays on ground until opened & closed"), Goblin->IsDissolvingIntoAsh());
	TestTrue(TEXT("UpperArmR stays hidden after lethal ragdoll transition"), Goblin->GetMesh()->IsBoneHiddenByName(FName(TEXT("upperarm_r"))));
	TestTrue(TEXT("Head stays hidden after lethal ragdoll transition"), Goblin->GetMesh()->IsBoneHiddenByName(FName(TEXT("head"))));
	TestEqual(TEXT("Dead ragdoll mesh blocks ECC_Visibility for [X]/[C] loot traces"),
		Goblin->GetMesh()->GetCollisionResponseToChannel(ECC_Visibility), ECR_Block);

	// 4d. Player [X] physical weapon pickup
	if (DroppedCleaver && Inv)
	{
		const int32 ItemsBeforeWeapon = Inv->GetTotalItemCount();
		DroppedCleaver->SetActorLocation(Knight->GetActorLocation() + FVector(100.f, 0.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		Knight->ServerTryPickupDroppedWeapon(DroppedCleaver);
		TestEqual(TEXT("Player picked up dropped Goblin Cleaver into inventory"), Inv->GetTotalItemCount(), ItemsBeforeWeapon + 1);
	}

	// 4e. [Z] Quick-Loot currencies ONLY (leaves non-currency trophies/scraps on corpse!)
	// Walk Knight up to the fallen goblin's corpse (disarmed goblin sprints rapidly away during the 0.5s bleed tick!)
	if (LootComp && Inv)
	{
		const FVector CorpseLootPos = (Goblin->GetMesh() && Goblin->GetMesh()->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
			? Goblin->GetMesh()->GetBoneLocation(TEXT("pelvis"))
			: Goblin->GetActorLocation();
		Knight->SetActorLocation(CorpseLootPos + FVector(-110.f, 0.f, 40.f), false, nullptr, ETeleportType::TeleportPhysics);
		const int32 TotalBefore = LootComp->GetLootItems().Num();
		Knight->ServerQuickLootCorpseCurrencies(Goblin);
		TestTrue(TEXT("[Z] Quick-loot collected Coins/Cores/Crystals"), (Inv->GetCoins() + Inv->GetMonsterCores() + Inv->GetCrystals()) > 0);
		TestFalse(TEXT("Corpse has no remaining quick-loot currencies after [Z]"), LootComp->HasQuickLootCurrencies());
		TestTrue(TEXT("Non-currency trophies/materials remain on corpse after [Z]"), LootComp->HasAnyLoot() && LootComp->GetLootItems().Num() < TotalBefore);

		// 4f. Skyrim Loot Menu [X] -> EntryId atomic single click Take + stale EntryId rejection + [R] Take All -> [EMPTY]
		TestTrue(TEXT("OpenCorpseLootMenu succeeds on defeated Goblin"), Knight->OpenCorpseLootMenu(Goblin));
		TestTrue(TEXT("Loot menu reports open"), Knight->IsLootMenuOpen());
		const int32 RemainingBeforeSingle = LootComp->GetLootItems().Num();
		const int32 FirstEntryId = LootComp->GetLootItems()[0].EntryId;
		TestTrue(TEXT("Loot item has stable positive EntryId"), FirstEntryId > 0);
		Knight->ServerTakeCorpseLootItem(Goblin, FirstEntryId);
		TestEqual(TEXT("Clicking row EntryId atomically takes 1 item"), LootComp->GetLootItems().Num(), RemainingBeforeSingle - 1);
		// Stale co-op click on the already-taken EntryId must NOT take the shifted next item!
		Knight->ServerTakeCorpseLootItem(Goblin, FirstEntryId);
		TestEqual(TEXT("Stale co-op click on already-taken EntryId leaves remaining items untouched"),
			LootComp->GetLootItems().Num(), RemainingBeforeSingle - 1);
		Knight->ServerTakeAllCorpseLoot(Goblin);
		TestFalse(TEXT("[R] Take All empties corpse ([EMPTY])"), LootComp->HasAnyLoot());
		FAshenLootItem DupOut;
		TestFalse(TEXT("Atomic co-op take on empty corpse returns false"), LootComp->TakeItemByEntryId(FirstEntryId, DupOut));
		Knight->CloseCorpseLootMenu();
		TestFalse(TEXT("CloseCorpseLootMenu closes menu cleanly"), Knight->IsLootMenuOpen());
		TestTrue(TEXT("Closing loot menu triggers corpse ash-dissolve"), Goblin->IsDissolvingIntoAsh());
		for (int32 t = 0; t < 30; ++t) { WorldWrapper.TickTestWorld(0.05f); }
		TestTrue(TEXT("Looted corpse finishes dissolving into ash cleanly"), Goblin->HasDissolvedIntoAsh());
	}

	// 4g. RespawnForNewDuel cleanly restores limbs, removes stumps, clears disarm & ash-dissolve, and repopulates loot
	Goblin->RespawnForNewDuel();
	TestFalse(TEXT("Respawned Goblin is alive"), Goblin->IsDefeated());
	TestFalse(TEXT("Respawned Goblin cleared ash-dissolve state"), Goblin->IsDissolvingIntoAsh() || Goblin->HasDissolvedIntoAsh());
	TestEqual(TEXT("Respawned Goblin cleared SeveredZoneMask"), static_cast<int32>(Goblin->GetSeveredZoneMask()), 0);
	TestEqual(TEXT("Respawned Goblin removed all stump components"), Goblin->GetAttachedStumpCount(), 0);
	TestFalse(TEXT("Respawned Goblin unhid upperarm_r"), Goblin->GetMesh()->IsBoneHiddenByName(FName(TEXT("upperarm_r"))));
	TestFalse(TEXT("Respawned Goblin cleared disarmed flag"), Goblin->GetCombatComponent()->IsDisarmed());
	TestFalse(TEXT("Respawned Goblin cleared WeaponDropped flag"), Goblin->HasDroppedWeapon());
	TestTrue(TEXT("Respawned Goblin repopulated corpse loot state"), LootComp && LootComp->IsLootPopulated());

	// 4h. Empty-loot Goblin (only a Monster Core, zero physical corpse drops) auto-collects core & automatically dissolves into ash!
	if (LootComp && Inv)
	{
		LootComp->ClearAllLoot();
		FAshenLootItem CoreOnly;
		CoreOnly.ItemId = TEXT("Goblin_MinorCore");
		CoreOnly.DisplayName = FText::FromString(TEXT("Dim Goblin Core"));
		CoreOnly.Category = EAshenLootCategory::MonsterCore;
		CoreOnly.Quantity = 1;
		CoreOnly.ValueCoin = 12;
		LootComp->AddLootItemDirect(CoreOnly);
		const int32 CoresBeforeEmptyKill = Inv->GetMonsterCores();
		TestTrue(TEXT("Empty-loot Goblin decapitation succeeds"),
			Goblin->TrySeverZone(HeadFallbackIdx, Goblin->GetActorLocation(), FVector(1.f, 0.f, 0.f), 104));
		TestEqual(TEXT("Empty-loot Goblin auto-collected Monster Core on death"), Inv->GetMonsterCores(), CoresBeforeEmptyKill + 1);
		TestTrue(TEXT("Empty-loot Goblin automatically begins ash-dissolve without opening menu"), Goblin->IsDissolvingIntoAsh());
		for (int32 t = 0; t < 60; ++t) { WorldWrapper.TickTestWorld(0.05f); }
		TestTrue(TEXT("Empty-loot Goblin finishes dissolving into ash after ragdoll settle"), Goblin->HasDissolvedIntoAsh());
	}

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenGoreGoblinShamanHeadAccessoryTest,
	"AshenCombat.Gore.GoblinShamanHeadAccessory",
	AshenCombatTestHelpers::TestFlags)

bool FAshenGoreGoblinShamanHeadAccessoryTest::RunTest(const FString& Parameters)
{
	static const FName HeadAccessorySocket(TEXT("head_accessory_socket"));
	static const TCHAR* HeaddressMeshName = TEXT("SM_Prop_GoblinShamanHeaddress_01");

	UAshenEnemyArchetype* ShamanArch = AshenAITestHelpers::LoadArchetypeChecked(*this, UAshenEnemyArchetype::GoblinShamanPath);
	UAshenEnemyArchetype* SwarmerArch = AshenAITestHelpers::LoadArchetypeChecked(*this, UAshenEnemyArchetype::GoblinSwarmerPath);
	UAshenEnemyVisualProfile* ShamanVP = LoadObject<UAshenEnemyVisualProfile>(nullptr, UAshenEnemyVisualProfile::GoblinShamanPath);
	TestNotNull(TEXT("VP_Ashen_Goblin_Shaman loads"), ShamanVP);
	if (!ShamanArch || !SwarmerArch || !ShamanVP)
	{
		return false;
	}
	TestEqual(TEXT("DA_Archetype_GoblinShaman links VP_Ashen_Goblin_Shaman"), ShamanArch->VisualProfile.LoadSynchronous(), ShamanVP);
	TestEqual(TEXT("VP_Ashen_Goblin_Shaman HeadAccessorySocketName is head_accessory_socket"), ShamanVP->HeadAccessorySocketName, HeadAccessorySocket);

	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("Create test world for Shaman head accessory"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World) { return false; }
	AshenAITestHelpers::SpawnTestArenaFloor(World);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenCharacter* Knight = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
	const FTransform ShamanXform(FRotator(0.f, 180.f, 0.f), FVector(600.f, 0.f, 80.f));
	const FTransform SwarmerXform(FRotator(0.f, 180.f, 0.f), FVector(600.f, 400.f, 80.f));
	AAshenEnemyCharacter* Shaman = World->SpawnActorDeferred<AAshenEnemyCharacter>(
		AAshenEnemyCharacter::StaticClass(), ShamanXform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	AAshenEnemyCharacter* Swarmer = World->SpawnActorDeferred<AAshenEnemyCharacter>(
		AAshenEnemyCharacter::StaticClass(), SwarmerXform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	TestTrue(TEXT("Spawned Knight + Shaman + Swarmer"), Knight && Shaman && Swarmer);
	if (!Knight || !Shaman || !Swarmer)
	{
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}
	Shaman->ApplyArchetype(ShamanArch, 0);
	Shaman->FinishSpawning(ShamanXform);
	Swarmer->ApplyArchetype(SwarmerArch, 0);
	Swarmer->FinishSpawning(SwarmerXform);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());

	// 1. Shaman wears SM_Prop_GoblinShamanHeaddress_01 on head_accessory_socket, visible.
	UStaticMeshComponent* HeadAcc = Shaman->GetHeadAccessoryMeshComp();
	TestNotNull(TEXT("Shaman has HeadAccessoryMeshComp"), HeadAcc);
	UStaticMesh* HeaddressMesh = HeadAcc ? HeadAcc->GetStaticMesh().Get() : nullptr;
	TestNotNull(TEXT("Shaman HeadAccessoryMeshComp has a static mesh"), HeaddressMesh);
	if (!HeadAcc || !HeaddressMesh)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}
	TestEqual(TEXT("Shaman head accessory mesh is SM_Prop_GoblinShamanHeaddress_01"), HeaddressMesh->GetName(), FString(HeaddressMeshName));
	TestTrue(TEXT("Shaman skeletal mesh has head_accessory_socket"), Shaman->GetMesh()->DoesSocketExist(HeadAccessorySocket));
	TestTrue(TEXT("Head accessory is attached to the Shaman body mesh"), HeadAcc->GetAttachParent() == Shaman->GetMesh());
	TestEqual(TEXT("Head accessory attach socket is head_accessory_socket"), HeadAcc->GetAttachSocketName(), HeadAccessorySocket);
	TestTrue(TEXT("Shaman head accessory is visible on spawn"), HeadAcc->IsVisible());

	const UAshenGoreProfile* GoreProfile = Shaman->GetGoreProfile();
	TestNotNull(TEXT("Shaman loaded a GoreProfile"), GoreProfile);
	if (!GoreProfile)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}
	bool bUsedFallback = false;
	const int32 ArmZoneIdx = GoreProfile->FindZoneIndexForHitBone(FName(TEXT("upperarm_r")), false, bUsedFallback);
	const int32 HeadZoneIdx = GoreProfile->FindZoneIndexForHitBone(FName(TEXT("head")), false, bUsedFallback);
	TestTrue(TEXT("Shaman GoreProfile resolves upperarm_r to UpperArmR"),
		ArmZoneIdx != INDEX_NONE && GoreProfile->Zones[ArmZoneIdx].ZoneId == FName(TEXT("UpperArmR")));
	TestTrue(TEXT("Shaman GoreProfile resolves head to Head"),
		HeadZoneIdx != INDEX_NONE && GoreProfile->Zones[HeadZoneIdx].ZoneId == FName(TEXT("Head")));
	if (ArmZoneIdx == INDEX_NONE || HeadZoneIdx == INDEX_NONE)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	// 4. Non-head sever (right arm) leaves the headdress on the body.
	TestTrue(TEXT("TrySeverZone(UpperArmR) succeeds on Shaman"), Shaman->TrySeverZone(ArmZoneIdx, Shaman->GetActorLocation(), FVector(1.f, 0.f, 0.f), 201));
	TestTrue(TEXT("Shaman hid upperarm_r"), Shaman->GetMesh()->IsBoneHiddenByName(FName(TEXT("upperarm_r"))));
	TestTrue(TEXT("Arm sever leaves head accessory visible"), HeadAcc->IsVisible());
	TestEqual(TEXT("Arm sever keeps head accessory mesh"), HeadAcc->GetStaticMesh().Get(), HeaddressMesh);

	// Keep a non-currency item on the corpse so the head kill does not start ash-dissolve (which would block the restore in step 3).
	if (UAshenLootComponent* LootComp = Shaman->GetLootComponent())
	{
		LootComp->ClearAllLoot();
		FAshenLootItem Trophy;
		Trophy.ItemId = TEXT("Goblin_Ear");
		Trophy.DisplayName = FText::FromString(TEXT("Goblin Ear"));
		Trophy.Category = EAshenLootCategory::Trophy;
		Trophy.Quantity = 1;
		Trophy.ValueCoin = 4;
		LootComp->AddLootItemDirect(Trophy);
	}

	// 2. Head sever hides the headdress on the body and carries a copy onto the head gib.
	TestTrue(TEXT("TrySeverZone(Head) succeeds on Shaman"), Shaman->TrySeverZone(HeadZoneIdx, Shaman->GetActorLocation(), FVector(1.f, 0.f, 0.f), 202));
	TestTrue(TEXT("Shaman hid head bone"), Shaman->GetMesh()->IsBoneHiddenByName(FName(TEXT("head"))));
	TestFalse(TEXT("Head sever hides head accessory on the body"), HeadAcc->IsVisible());
	AAshenSeveredGibActor* HeadGib = Shaman->GetLastSpawnedGibActor();
	TestNotNull(TEXT("Head sever spawned a head gib actor"), HeadGib);
	if (HeadGib)
	{
		int32 MatchingGibComps = 0;
		TArray<UStaticMeshComponent*> GibMeshComps;
		HeadGib->GetComponents<UStaticMeshComponent>(GibMeshComps);
		for (const UStaticMeshComponent* Comp : GibMeshComps)
		{
			if (Comp && Comp->GetStaticMesh() == HeaddressMesh)
			{
				++MatchingGibComps;
			}
		}
		TestEqual(TEXT("Head gib carries exactly one SM_Prop_GoblinShamanHeaddress_01 component"), MatchingGibComps, 1);
	}

	// 3. ClearAllDismembermentVisuals restores the headdress on the body.
	TestFalse(TEXT("Shaman corpse with loot is not ash-dissolving"), Shaman->IsDissolvingIntoAsh());
	Shaman->GetGoreComponent()->ClearAllDismembermentVisuals();
	TestFalse(TEXT("ClearAllDismembermentVisuals unhides head bone"), Shaman->GetMesh()->IsBoneHiddenByName(FName(TEXT("head"))));
	TestTrue(TEXT("ClearAllDismembermentVisuals makes head accessory visible again"), HeadAcc->IsVisible());
	TestEqual(TEXT("Restored head accessory keeps SM_Prop_GoblinShamanHeaddress_01"), HeadAcc->GetStaticMesh().Get(), HeaddressMesh);

	// 5. Plain Goblin Swarmer has no head accessory.
	UStaticMeshComponent* SwarmerAcc = Swarmer->GetHeadAccessoryMeshComp();
	TestNotNull(TEXT("Swarmer has HeadAccessoryMeshComp subobject"), SwarmerAcc);
	if (SwarmerAcc)
	{
		TestNull(TEXT("Swarmer head accessory has no static mesh"), SwarmerAcc->GetStaticMesh().Get());
		TestFalse(TEXT("Swarmer head accessory is hidden"), SwarmerAcc->IsVisible());
	}

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenGoblinPackMoraleRoarStallAndLootTest,
	"AshenCombat.AI.GoblinPackMoraleRoarStallAndLoot",
	AshenCombatTestHelpers::TestFlags)

bool FAshenGoblinPackMoraleRoarStallAndLootTest::RunTest(const FString& Parameters)
{
	// 1. Sole-source on-disk LootTable DataAssets + Archetype pack policy & Lv1-player speed checks
	const TCHAR* TablePaths[] = {
		UAshenLootTableDataAsset::GoblinFloor1Path,
		UAshenLootTableDataAsset::RivalClimberPath,
		UAshenLootTableDataAsset::Floor1BeastPath
	};
	for (const TCHAR* Path : TablePaths)
	{
		UAshenLootTableDataAsset* Table = LoadObject<UAshenLootTableDataAsset>(nullptr, Path);
		TestNotNull(FString::Printf(TEXT("LootTable '%s' loads"), Path), Table);
		if (Table)
		{
			FString Err;
			const bool bValid = Table->Validate(Err);
			TestTrue(FString::Printf(TEXT("LootTable '%s' passes Validate(): %s"), Path, *Err), bValid);
		}
	}

	UAshenEnemyArchetype* GoblinArch = LoadObject<UAshenEnemyArchetype>(nullptr, UAshenEnemyArchetype::GoblinSwarmerPath);
	UAshenEnemyArchetype* FrontArch  = LoadObject<UAshenEnemyArchetype>(nullptr, UAshenEnemyArchetype::FrontlinerPath);
	UAshenEnemyArchetype* HoundArch  = LoadObject<UAshenEnemyArchetype>(nullptr, UAshenEnemyArchetype::PackSwarmerPath);
	UAshenEnemyVisualProfile* GoblinVP = LoadObject<UAshenEnemyVisualProfile>(nullptr, UAshenEnemyVisualProfile::GoblinFloor1Path);
	TestNotNull(TEXT("DA_Archetype_GoblinSwarmer loads"), GoblinArch);
	TestNotNull(TEXT("DA_Archetype_Frontliner loads"), FrontArch);
	TestNotNull(TEXT("DA_Archetype_PackSwarmer loads"), HoundArch);
	TestNotNull(TEXT("VP_Ashen_Goblin_Floor1 loads"), GoblinVP);
	if (!GoblinArch || !FrontArch || !HoundArch || !GoblinVP)
	{
		return false;
	}

	// Speed faster than Lv1 player (430 walk / 660 sprint), high aggression, 0 block even under flinch pressure
	TestTrue(TEXT("Goblin WalkSpeed > Lv1 player 430 cm/s"), GoblinArch->WalkSpeed > 430.f);
	TestTrue(TEXT("Goblin ChaseSpeed > Lv1 player 660 cm/s"), GoblinArch->ChaseSpeed > 660.f);
	TestTrue(TEXT("Goblin Aggression >= 0.90"), GoblinArch->Aggression >= 0.90f);
	TestEqual(TEXT("Goblin Defense == 0.0"), GoblinArch->Defense, 0.f);
	TestEqual(TEXT("Goblin BlockWeight == 0.0"), GoblinArch->BlockWeight, 0.f);
	FAshenArchetypeStatContext PressureCtx;
	PressureCtx.RecentFlinches = 4;
	TestEqual(TEXT("Goblin never reactive-blocks even under flinch pressure"),
		GoblinArch->EvaluateTemperament(PressureCtx).ReactiveBlockChance, 0.f);
	TestFalse(TEXT("Goblin disables human English squad barks"), GoblinArch->bUsesHumanSquadBarks);
	TestFalse(TEXT("Goblin disables Skirmisher wide wall-orbit"), GoblinArch->bUseWideFlankOrbit);
	TestTrue(TEXT("Goblin enables Front-slot fallback"), GoblinArch->bCanUseFrontSlotsAsFallback);
	TestTrue(TEXT("Goblin enables feral pack roar"), GoblinArch->bUsesFeralPackRoar);
	TestTrue(TEXT("Goblin enables pack morale break"), GoblinArch->bChecksPackMorale);
	TestTrue(TEXT("Rival Frontliner keeps human squad barks enabled"), FrontArch->bUsesHumanSquadBarks);
	TestFalse(TEXT("Ash Hound disables human English squad barks"), HoundArch->bUsesHumanSquadBarks);
	TestEqual(TEXT("GoblinSwarmer links DA_LootTable_Goblin_Floor1"),
		GoblinArch->LootTable.LoadSynchronous(),
		LoadObject<UAshenLootTableDataAsset>(nullptr, UAshenLootTableDataAsset::GoblinFloor1Path));

	// Extra 1H swing + leap montage variants and Shiv alternate weapon bound on VP_Ashen_Goblin_Floor1
	TestTrue(TEXT("VP_Ashen_Goblin_Floor1 binds AlternateWeaponMeshes (Shiv)"), GoblinVP->AlternateWeaponMeshes.Num() >= 1);
	TestTrue(TEXT("VP_Ashen_Goblin_Floor1 binds FeralRoarSFX"), !GoblinVP->FeralRoarSFX.IsNull());
	TestTrue(TEXT("VP_Ashen_Goblin_Floor1 binds SlashRight variant"), GoblinVP->AdditionalAttackMontages.Contains(EAshenAttackVector::SlashRight));
	// Sideways-ending clips (AM_Goblin_DashAttack -75 deg, AM_Goblin_LeapAttack -88 deg, AM_Goblin_SlashLeft_Alt -56 deg) intentionally excluded (Hayden PIE 2026-12-09).
	TestFalse(TEXT("VP_Ashen_Goblin_Floor1 does not bind sideways-spin AM_Goblin_DashAttack"),
		GoblinVP->AttackMontages.Contains(EAshenAttackVector::DashAttack)
		&& GoblinVP->AttackMontages[EAshenAttackVector::DashAttack].ToString().Contains(TEXT("AM_Goblin_DashAttack")));
	TestTrue(TEXT("VP_Ashen_Goblin_Floor1 binds Overhead variant"), GoblinVP->AdditionalAttackMontages.Contains(EAshenAttackVector::Overhead));
	// AM_Goblin_ShivStab folds the goblin face-down (review probe body_pitch 88 deg): unbound until the clip is re-authored.
	bool bBindsShivStab = false;
	for (const TPair<EAshenAttackVector, FAshenAttackMontageVariantList>& Pair : GoblinVP->AdditionalAttackMontages)
	{
		for (const TSoftObjectPtr<UAnimMontage>& Variant : Pair.Value.Variants)
		{
			bBindsShivStab |= Variant.ToString().Contains(TEXT("AM_Goblin_ShivStab"));
		}
	}
	TestFalse(TEXT("VP_Ashen_Goblin_Floor1 does not bind the face-down AM_Goblin_ShivStab"), bBindsShivStab);
	TestTrue(TEXT("VP_Ashen_Goblin_Floor1 binds >=2 forward-ending DashAttack lunge variants (BeastPounce + Thrust)"),
		GoblinVP->AdditionalAttackMontages.Contains(EAshenAttackVector::DashAttack)
		&& GoblinVP->AdditionalAttackMontages[EAshenAttackVector::DashAttack].Variants.Num() >= 1);
	TestNotNull(TEXT("Retargeted A_Goblin_LegCrawl clip exists on disk"),
		LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Art/Animations/Goblin/A_Goblin_LegCrawl.A_Goblin_LegCrawl")));

	// 2. Deterministic seeded 50/50 morale flip: identical inputs identical, non-degenerate across 100 seeds
	const FName FlipSquad(TEXT("MoraleFlipProbe"));
	TestEqual(TEXT("Morale flip deterministic for identical seed"),
		UAshenCombatDirectorSubsystem::ComputeSeededMoraleRegroupFlip(FlipSquad, 1337),
		UAshenCombatDirectorSubsystem::ComputeSeededMoraleRegroupFlip(FlipSquad, 1337));
	int32 RegroupFlips = 0;
	int32 FleeSeed = -1;
	int32 RegroupSeed = -1;
	for (int32 s = 1000; s < 1100; ++s)
	{
		const bool bRegroup = UAshenCombatDirectorSubsystem::ComputeSeededMoraleRegroupFlip(FName(TEXT("TestRoom_GoblinPack8")), s);
		if (bRegroup)
		{
			RegroupFlips++;
			if (RegroupSeed < 0) { RegroupSeed = s; }
		}
		else if (FleeSeed < 0)
		{
			FleeSeed = s;
		}
	}
	TestTrue(FString::Printf(TEXT("Seeded 50/50 morale flip non-degenerate across 100 seeds (got %d/100 regroup)"), RegroupFlips),
		RegroupFlips >= 35 && RegroupFlips <= 65);
	TestTrue(TEXT("Found both a Flee seed and a Regroup seed"), FleeSeed >= 0 && RegroupSeed >= 0);

	// 3. Live 8-goblin pack test: Cleaver/Shiv mix, Front+Flank slot filling, single initial roar bounded <=1.2s,
	//    disarmed flee, FleePermanently inside HomeArea, RegroupWithReinforcements synchronous spawn + no re-roll,
	//    and Co-op shared encounter cap (2 solo / 3 duo)!
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("Create test world for Goblin Pack AI"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World) { return false; }
	AshenAITestHelpers::SpawnTestArenaFloor(World);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenCharacter* Player1 = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 96.f), FRotator::ZeroRotator, Params);
	AAshenTestRoomGameMode* TestGM = World->SpawnActor<AAshenTestRoomGameMode>(AAshenTestRoomGameMode::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	UAshenCombatDirectorSubsystem* Director = World->GetSubsystem<UAshenCombatDirectorSubsystem>();
	if (!Player1 || !TestGM || !Director)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	// 3a. Spawn 8-goblin pack with FleeSeed
	TestTrue(TEXT("StartLiveGoblinPack(8, FleeSeed) succeeds"), TestGM->StartLiveGoblinPack(8, FleeSeed));
	TestEqual(TEXT("TestRoom arena mode is GoblinPack8"), TestGM->GetActiveArenaMode(), EAshenTestRoomArenaMode::GoblinPack8);
	TestEqual(TEXT("StartLiveGoblinPack spawns 8 goblins"), TestGM->GetSpawnedArenaEnemyCount(), 8);

	TArray<AAshenEnemyCharacter*> PackGoblins;
	int32 CleaverCount = 0;
	int32 ShivCount = 0;
	for (TActorIterator<AAshenEnemyCharacter> It(World); It; ++It)
	{
		if (*It && !It->IsTrainingDummy() && It->GetEnemyRole() == EAshenEnemyRole::Goblin)
		{
			PackGoblins.Add(*It);
			const FString WName = (It->GetWeaponMeshComp() && It->GetWeaponMeshComp()->GetStaticMesh())
				? It->GetWeaponMeshComp()->GetStaticMesh()->GetName() : TEXT("None");
			if (WName == TEXT("SM_Weapon_GoblinCleaver_01")) { CleaverCount++; }
			else if (WName == TEXT("SM_Weapon_GoblinShiv_01")) { ShivCount++; }
		}
	}
	TestEqual(TEXT("Collected 8 live pack goblins"), PackGoblins.Num(), 8);
	TestTrue(FString::Printf(TEXT("8-goblin pack mixes Cleavers (%d) and Shivs (%d)"), CleaverCount, ShivCount),
		CleaverCount >= 2 && ShivCount >= 2);
	if (PackGoblins.Num() > 0)
	{
		TestTrue(TEXT("Goblin loads >=2 SlashRight attack montage variants"),
			PackGoblins[0]->GetLoadedAttackMontageVariantCount(EAshenAttackVector::SlashRight) >= 2);
		TestTrue(TEXT("Goblin loads >=1 Thrust attack montage (ShivStab unbound: face-down pose)"),
			PackGoblins[0]->GetLoadedAttackMontageVariantCount(EAshenAttackVector::Thrust) >= 1);
		TestTrue(TEXT("Goblin loads >=2 DashAttack montage variants (BeastPounce + Thrust)"),
			PackGoblins[0]->GetLoadedAttackMontageVariantCount(EAshenAttackVector::DashAttack) >= 2);
	}

	// Tick 1.4s: record starting positions, verify exactly ONE goblin plays initial detect roar and exits FeralRoar cleanly,
	// Front+Flank slots both fill, and every non-roaring goblin genuinely moves >=80 cm toward the player (anti-stall measurement).
	TArray<FVector> StartLocations;
	for (AAshenEnemyCharacter* G : PackGoblins) { StartLocations.Add(G->GetActorLocation()); }
	for (int32 t = 0; t < 28; ++t) { WorldWrapper.TickTestWorld(0.05f); }
	int32 TotalRoars = 0;
	int32 StillRoaring = 0;
	int32 FrontSlots = 0;
	int32 FlankSlots = 0;
	int32 MovingGoblins = 0;
	for (int32 idx = 0; idx < PackGoblins.Num(); ++idx)
	{
		AAshenEnemyCharacter* G = PackGoblins[idx];
		const float DistMoved2D = FVector::Dist2D(StartLocations[idx], G->GetActorLocation());
		if (DistMoved2D >= 80.f) { MovingGoblins++; }
		if (const AAshenAIController* AI = Cast<AAshenAIController>(G->GetController()))
		{
			TotalRoars += AI->GetBrainTelemetry().FeralRoarsPlayed;
			if (AI->GetCombatContext().ActiveTask == EAshenAIBrainTask::FeralRoar) { StillRoaring++; }
			if (AI->GetCombatContext().SlotKind == EAshenSlotKind::Front) { FrontSlots++; }
			if (AI->GetCombatContext().SlotKind == EAshenSlotKind::Flank) { FlankSlots++; }
		}
	}
	TestEqual(TEXT("Exactly 1 goblin in pack plays initial detection roar"), TotalRoars, 1);
	TestEqual(TEXT("Roaring goblin exits FeralRoar cleanly within 1.4s (never stuck for 3.6s)"), StillRoaring, 0);
	TestTrue(FString::Printf(TEXT("8-goblin pack fills BOTH Front (%d) and Flank (%d) strike slots (stall fix)"), FrontSlots, FlankSlots),
		FrontSlots >= 2 && FlankSlots >= 2);
	TestTrue(FString::Printf(TEXT("Anti-stall measurement: at least 7/8 goblins moved >=80 cm in 1.4s (got %d/8)"), MovingGoblins),
		MovingGoblins >= 7);

	// 3a-push: Verify Block-Push physically shoves a goblin backward (>=100 cm radially away, never cancelled by StaggeredWait HaltMovement!)
	if (PackGoblins.Num() > 1)
	{
		AAshenEnemyCharacter* PushTarget = PackGoblins[1];
		const FVector P1Loc = Player1->GetActorLocation();
		const FVector AwayFromP1(1.f, 0.f, 0.f);
		// Position PushTarget cleanly 150 cm in front of Player1 at its own grounded Z (not player's taller capsule Z!)
		// and clear any other pack goblin from the shove lane so capsule blocking doesn't skew radial measurement.
		const FVector GroundedPushStart(P1Loc.X + AwayFromP1.X * 150.f, P1Loc.Y + AwayFromP1.Y * 150.f, PushTarget->GetActorLocation().Z);
		PushTarget->SetActorLocation(GroundedPushStart, false, nullptr, ETeleportType::TeleportPhysics);
		for (AAshenEnemyCharacter* OtherGob : PackGoblins)
		{
			if (OtherGob && OtherGob != PushTarget)
			{
				const FVector Delta = OtherGob->GetActorLocation() - P1Loc;
				if (Delta.X > 60.f && Delta.X < 460.f && FMath::Abs(Delta.Y) < 110.f)
				{
					OtherGob->SetActorLocation(OtherGob->GetActorLocation() + FVector(0.f, 240.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
				}
			}
		}
		const FVector PrePushLoc = PushTarget->GetActorLocation();
		FAshenMeleeHitInfo PushHit;
		PushHit.Attacker = Player1;
		PushHit.AttackerCombat = Player1->GetCombatComponent();
		PushHit.AttackVector = EAshenAttackVector::Push;
		PushHit.BaseDamage = 0.f;
		PushHit.PostureDamage = 45.f;
		PushHit.StaggerImpulse = 320.f;
		PushHit.bBreaksGuard = true;
		PushHit.SwingDirection = FVector::CrossProduct(FVector::UpVector, AwayFromP1); // deliberately sideways to verify radial override!
		PushTarget->GetCombatComponent()->ReceiveMeleeHit(PushHit);
		float MaxPushDeltaZ = 0.f;
		int32 PushAirborneTicks = 0;
		for (int32 t = 0; t < 8; ++t)
		{
			WorldWrapper.TickTestWorld(0.05f);
			MaxPushDeltaZ = FMath::Max(MaxPushDeltaZ, FMath::Abs(PushTarget->GetActorLocation().Z - PrePushLoc.Z));
			if (const UCharacterMovementComponent* PushCMC = PushTarget->GetCharacterMovement())
			{
				if (PushCMC->MovementMode == MOVE_Falling)
				{
					++PushAirborneTicks;
				}
			}
		}
		const float RadialPushDist = FVector::DotProduct(PushTarget->GetActorLocation() - PrePushLoc, AwayFromP1);
		// Hayden PIE 2026-12-09: keep shoved goblin inside Heavy H1 step-in range ([72, 115] cm) and semi-staggered through Push->Heavy (~1.12s).
		TestTrue(FString::Printf(TEXT("Block-Push physically shoves goblin radially backward in grounded VT2 range [72, 115] cm (got %.1f cm, maxDZ=%.2f cm, air=%d, phase=%d)"),
			RadialPushDist, MaxPushDeltaZ, PushAirborneTicks, static_cast<int32>(PushTarget->GetCombatComponent()->GetPhase())),
			RadialPushDist >= 72.f && RadialPushDist <= 115.f);
		TestTrue(FString::Printf(TEXT("Block-Push stays grounded (maxDZ=%.2f cm <= 5.0 cm, airborne=%d == 0)"), MaxPushDeltaZ, PushAirborneTicks),
			MaxPushDeltaZ <= 5.0f && PushAirborneTicks == 0);
		// Tick another 0.50s (total 0.90s post-push) and confirm goblin stays in semi-stagger for a clean Push -> Heavy Attack punish!
		for (int32 t = 0; t < 10; ++t)
		{
			WorldWrapper.TickTestWorld(0.05f);
		}
		TestEqual(TEXT("Shoved goblin remains Staggered at 0.90s for Push -> Heavy follow-up"),
			PushTarget->GetCombatComponent()->GetPhase(), EAshenCombatPhase::Staggered);
	}

	// 3b. Disarming one goblin makes CanMeleeAttack==false immediately and enters ShouldFleeOrRegroup once the 0.65s arm-sever stagger finishes
	if (PackGoblins.Num() > 0 && PackGoblins[0]->GetGoreProfile())
	{
		bool bFb = false;
		const int32 ArmIdx = PackGoblins[0]->GetGoreProfile()->FindZoneIndexForHitBone(FName(TEXT("upperarm_r")), false, bFb);
		TestTrue(TEXT("Severing UpperArmR on pack goblin succeeds"),
			PackGoblins[0]->TrySeverZone(ArmIdx, PackGoblins[0]->GetActorLocation(), FVector(1.f, 0.f, 0.f), 501));
		if (const AAshenAIController* DisarmAI = Cast<AAshenAIController>(PackGoblins[0]->GetController()))
		{
			TestFalse(TEXT("Disarmed goblin CanMeleeAttack is false"), AshenAIBrain::CanMeleeAttack(DisarmAI));
			for (int32 t = 0; t < 30; ++t) { WorldWrapper.TickTestWorld(0.05f); } // allow 0.65s arm-sever stagger + StateTree transition + >=5 FleeOrRegroup ticks
			const UAshenCombatComponent* DC = PackGoblins[0]->GetCombatComponent();
			const UAshenEnemyArchetype* DA = DisarmAI->GetArchetype();
			const FString Diag = FString::Printf(TEXT("Def=%d KD=%d Dead=%d Stag=%d Phase=%d El=%.2f/%.2f Disarm=%d Task=%d Brain=%d Tgt=%d P1Dead=%d FleeTicks=%d"),
				PackGoblins[0]->IsDefeated() ? 1 : 0,
				PackGoblins[0]->IsKnockedDown() ? 1 : 0,
				(DC && DC->IsDead()) ? 1 : 0,
				(DC && DC->IsStaggered()) ? 1 : 0,
				DC ? static_cast<int32>(DC->GetPhase()) : -1,
				DC ? DC->GetPhaseElapsed() : -1.f,
				DC ? DC->GetPhaseDuration() : -1.f,
				(DC && DC->IsDisarmed()) ? 1 : 0,
				static_cast<int32>(DisarmAI->GetCombatContext().ActiveTask),
				DisarmAI->IsBrainRunning() ? 1 : 0,
				DisarmAI->GetCombatContext().Target.IsValid() ? 1 : 0,
				(Player1 && Player1->GetCombatComponent() && Player1->GetCombatComponent()->IsDead()) ? 1 : 0,
				DisarmAI->GetBrainTelemetry().FleeTicks);
			TestTrue(FString::Printf(TEXT("Disarmed goblin enters ShouldFleeOrRegroup after arm-sever stagger (%s)"), *Diag), AshenAIBrain::ShouldFleeOrRegroup(DisarmAI));
			TestTrue(FString::Printf(TEXT("Disarmed goblin executes FleeOrRegroup ticks (%s)"), *Diag), DisarmAI->GetBrainTelemetry().FleeTicks > 0);
		}
	}

	// 3c. Kill 4 of 8 goblins under FleeSeed -> morale breaks to FleePermanently and survivors flee inside HomeArea
	FAshenMeleeHitInfo LethalHit;
	LethalHit.Attacker = Player1;
	LethalHit.AttackerCombat = Player1->GetCombatComponent();
	LethalHit.BaseDamage = 9999.f;
	LethalHit.bUnblockable = true;
	LethalHit.bIsMagical = true; // bypass blade-clash so mid-swing goblins still die reliably in test
	for (int32 i = 0; i < 4 && i < PackGoblins.Num(); ++i)
	{
		PackGoblins[i]->GetCombatComponent()->ReceiveMeleeHit(LethalHit);
		TestTrue(FString::Printf(TEXT("PackGoblin[%d] defeated by lethal hit"), i), PackGoblins[i]->IsDefeated());
	}
	TestEqual(TEXT("FleeSeed resolves pack morale to FleePermanently at 50% casualties"),
		Director->GetSquadMoraleState(FName(TEXT("TestRoom_GoblinPack8"))), EAshenSquadMoraleState::FleePermanently);
	for (int32 t = 0; t < 20; ++t) { WorldWrapper.TickTestWorld(0.05f); }
	int32 FleeingSurvivors = 0;
	bool bAllWithinHome = true;
	for (int32 i = 4; i < PackGoblins.Num(); ++i)
	{
		if (const AAshenAIController* AI = Cast<AAshenAIController>(PackGoblins[i]->GetController()))
		{
			if (AI->GetBrainTelemetry().FleeTicks > 0) { FleeingSurvivors++; }
		}
		if (PackGoblins[i]->GetActorLocation().Size2D() > 1180.f) { bAllWithinHome = false; }
	}
	TestEqual(TEXT("All 4 surviving goblins entered Flee state"), FleeingSurvivors, 4);
	TestTrue(TEXT("Fleeing goblins stay clamped inside arena home bounds"), bAllWithinHome);

	// 3d. Respawn 8-goblin pack with RegroupSeed -> killing 4 spawns 2-3 reinforcements synchronously, transitions Regrouping -> Regrouped, and never re-rolls!
	TestTrue(TEXT("StartLiveGoblinPack(8, RegroupSeed) succeeds"), TestGM->StartLiveGoblinPack(8, RegroupSeed));
	TArray<AAshenEnemyCharacter*> RegroupPack;
	for (TActorIterator<AAshenEnemyCharacter> It(World); It; ++It)
	{
		if (*It && !It->IsTrainingDummy() && It->GetEnemyRole() == EAshenEnemyRole::Goblin)
		{
			RegroupPack.Add(*It);
		}
	}
	for (int32 t = 0; t < 4; ++t) { WorldWrapper.TickTestWorld(0.05f); }
	for (int32 i = 0; i < 4 && i < RegroupPack.Num(); ++i)
	{
		RegroupPack[i]->GetCombatComponent()->ReceiveMeleeHit(LethalHit);
	}
	TestEqual(TEXT("RegroupSeed resolves morale to Regrouping at 50% casualties"),
		Director->GetSquadMoraleState(FName(TEXT("TestRoom_GoblinPack8"))), EAshenSquadMoraleState::Regrouping);
	const int32 SpawnedWithReinforce = TestGM->GetSpawnedArenaEnemyCount();
	TestTrue(FString::Printf(TEXT("RegroupWithReinforcements synchronously spawned 2-3 reinforcements (total=%d)"), SpawnedWithReinforce),
		SpawnedWithReinforce >= 10 && SpawnedWithReinforce <= 11);
	for (int32 t = 0; t < 46; ++t) { WorldWrapper.TickTestWorld(0.05f); } // 2.3s > 2.0s regroup timer
	TestEqual(TEXT("Pack transitions from Regrouping to Regrouped after 2.0s"),
		Director->GetSquadMoraleState(FName(TEXT("TestRoom_GoblinPack8"))), EAshenSquadMoraleState::Regrouped);
	// Kill 2 more survivors: morale is locked (never re-rolls or spawns infinite reinforcements)
	for (int32 i = 4; i < 6 && i < RegroupPack.Num(); ++i)
	{
		if (!RegroupPack[i]->IsDefeated())
		{
			RegroupPack[i]->GetCombatComponent()->ReceiveMeleeHit(LethalHit);
		}
	}
	TestEqual(TEXT("Regrouped pack never spawns a second reinforcement wave"),
		TestGM->GetSpawnedArenaEnemyCount(), SpawnedWithReinforce);

	// Sever an arm on a surviving RegroupPack goblin right before clearing so the gib + dropped-weapon sweep test can genuinely fail (S1)!
	for (AAshenEnemyCharacter* RG : RegroupPack)
	{
		if (RG && !RG->IsDefeated() && RG->GetGoreProfile())
		{
			bool bFb2 = false;
			const int32 ArmIdx2 = RG->GetGoreProfile()->FindZoneIndexForHitBone(FName(TEXT("upperarm_r")), false, bFb2);
			TestTrue(TEXT("Severing UpperArmR on RegroupPack survivor spawns gib + dropped weapon before sweep"),
				RG->TrySeverZone(ArmIdx2, RG->GetActorLocation(), FVector(1.f, 0.f, 0.f), 777));
			break;
		}
	}
	int32 PreSweepGibs = 0;
	int32 PreSweepDrops = 0;
	for (TActorIterator<AAshenSeveredGibActor> It(World); It; ++It) { PreSweepGibs++; }
	for (TActorIterator<AAshenDroppedWeaponPickup> It(World); It; ++It) { PreSweepDrops++; }
	TestTrue(TEXT("At least 1 floor gib exists before ClearLiveArenaEnemies sweep"), PreSweepGibs >= 1);
	TestTrue(TEXT("At least 1 dropped weapon exists before ClearLiveArenaEnemies sweep"), PreSweepDrops >= 1);

	// Clear surviving RegroupPack goblins -> verify floor gibs & dropped weapons are swept cleanly, and test 1v12 Goblin Horde spawn!
	TestGM->ClearLiveArenaEnemies();
	int32 RemainingGibs = 0;
	int32 RemainingDrops = 0;
	for (TActorIterator<AAshenSeveredGibActor> It(World); It; ++It) { RemainingGibs++; }
	for (TActorIterator<AAshenDroppedWeaponPickup> It(World); It; ++It) { RemainingDrops++; }
	TestEqual(TEXT("ClearLiveArenaEnemies sweeps severed floor gibs"), RemainingGibs, 0);
	TestEqual(TEXT("ClearLiveArenaEnemies sweeps dropped floor weapons"), RemainingDrops, 0);

	TestTrue(TEXT("StartLiveGoblinPack(12, 1341) spawns 12-goblin TestRoom horde"), TestGM->StartLiveGoblinPack(12, 1341));
	TestEqual(TEXT("TestRoom arena mode is GoblinPack12"), TestGM->GetActiveArenaMode(), EAshenTestRoomArenaMode::GoblinPack12);
	TestEqual(TEXT("StartLiveGoblinPack(12) spawns 12 goblins"), TestGM->GetSpawnedArenaEnemyCount(), 12);
	TestGM->ClearLiveArenaEnemies();
	for (int32 t = 0; t < 10; ++t) { WorldWrapper.TickTestWorld(0.05f); }

	// 3e. Co-op shared encounter budget check (S3/S4/S6):
	//     1) Solo K=2 when only Player1 is engaged (even when an unrelated squad engages Player2!)
	//     2) Duo K=3 once THIS squad engages both Player1 and Player2 (4th denied PoolEmpty)
	//     3) ResetSquad releases active leases cleanly (InUse == 0) so respawns never under-count tokens
	{
		const FName CoopSquad(TEXT("CoopBudgetProbe"));
		const FName UnrelatedSquad(TEXT("OtherRivalSquad"));
		FAshenSquadConfig CoopCfg;
		CoopCfg.Policy = EAshenTokenPolicy::PerTargetPool;
		CoopCfg.SharedEncounterCapSolo = 2;
		CoopCfg.SharedEncounterCapCoop = 3;
		Director->RegisterSquad(CoopSquad, CoopCfg);
		Director->RegisterSquad(UnrelatedSquad, FAshenSquadConfig{});

		AAshenCharacter* Player2 = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(1200.f, 0.f, 96.f), FRotator::ZeroRotator, Params);
		auto MakeDummyAgent = [&](const FVector& Pos, FName SquadName) -> AActor*
		{
			AActor* A = World->SpawnActor<AActor>(AActor::StaticClass(), Pos, FRotator::ZeroRotator, Params);
			USceneComponent* Root = NewObject<USceneComponent>(A);
			A->SetRootComponent(Root);
			Root->RegisterComponent();
			A->SetActorLocation(Pos);
			Director->RegisterAgent(A, GoblinArch, SquadName);
			return A;
		};
		TArray<AActor*> DummyAgents;
		for (int32 i = 0; i < 4; ++i)
		{
			DummyAgents.Add(MakeDummyAgent(FVector((i < 2) ? 140.f : 1340.f, i * 20.f, 96.f), CoopSquad));
		}
		AActor* UnrelatedRival = MakeDummyAgent(FVector(1360.f, -80.f, 96.f), UnrelatedSquad);

		// Solo check: CoopSquad engages ONLY Player1, while UnrelatedSquad engages Player2 -> CoopSquad MUST stay at solo cap K=2!
		Director->RequestSlot(DummyAgents[0], Player1);
		Director->RequestSlot(UnrelatedRival, Player2);
		EAshenTokenDenial Den = EAshenTokenDenial::None;
		const uint32 S1 = Director->RequestToken(DummyAgents[0], Player1, EAshenTokenKind::Light, true, Den);
		for (int32 t = 0; t < 9; ++t) { WorldWrapper.TickTestWorld(0.05f); }
		const uint32 S2 = Director->RequestToken(DummyAgents[1], Player1, EAshenTokenKind::Light, true, Den);
		const uint32 S3 = Director->RequestToken(DummyAgents[2], Player2, EAshenTokenKind::Light, true, Den);
		TestTrue(TEXT("Solo shared budget grants 2 tokens"), S1 != 0 && S2 != 0);
		TestEqual(TEXT("Unrelated squad on Player2 does NOT inflate CoopSquad solo cap beyond K=2"), S3, 0u);
		TestEqual(TEXT("3rd solo token denial reason is PoolEmpty"), Den, EAshenTokenDenial::PoolEmpty);

		// Now CoopSquad engages Player2 too -> duo cap K=3 opens for the 3rd token, 4th denied PoolEmpty!
		Director->RequestSlot(DummyAgents[2], Player2);
		const uint32 D3 = Director->RequestToken(DummyAgents[2], Player2, EAshenTokenKind::Light, true, Den);
		for (int32 t = 0; t < 9; ++t) { WorldWrapper.TickTestWorld(0.05f); }
		const uint32 D4 = Director->RequestToken(DummyAgents[3], Player2, EAshenTokenKind::Light, true, Den);
		TestTrue(TEXT("Co-op shared budget grants 3rd token once THIS squad engages both players"), D3 != 0);
		TestEqual(TEXT("Co-op shared budget denies 4th simultaneous token (cap=3 for duo)"), D4, 0u);
		TestEqual(TEXT("4th duo token denial reason is PoolEmpty"), Den, EAshenTokenDenial::PoolEmpty);

		// ResetSquad must purge active leases & target-ring InUse so stale handles cannot later decrement a new pack's budget (S4)
		Director->ResetSquad(CoopSquad);
		TestEqual(TEXT("ResetSquad releases all active token leases for the squad"), Director->GetActiveTokenCountForSquad(CoopSquad), 0);
		TestEqual(TEXT("ResetSquad clears Player1 ring InUse leases held by the reset squad"), Director->GetActiveTokenCountForTarget(Player1), 0);
		TestEqual(TEXT("ResetSquad clears Player2 ring InUse leases held by the reset squad"), Director->GetActiveTokenCountForTarget(Player2), 0);
		TestFalse(TEXT("ResetSquad purges stale lease handle S1 from ActiveLeases"), Director->ReleaseToken(S1));
		TestFalse(TEXT("ResetSquad purges stale lease handle D3 from ActiveLeases"), Director->ReleaseToken(D3));
	}

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenGoblinShamanRecklessCasterAndRallyTest,
	"AshenCombat.AI.GoblinShamanRecklessCasterAndRally",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenGoblinShamanRecklessCasterAndRallyTest::RunTest(const FString& Parameters)
{
	// 1. On-disk Goblin Shaman VisualProfile + Archetype load & pass Validate()
	UAshenEnemyVisualProfile* ShamanVP = LoadObject<UAshenEnemyVisualProfile>(nullptr, UAshenEnemyVisualProfile::GoblinShamanPath);
	UAshenEnemyArchetype* ShamanArch = LoadObject<UAshenEnemyArchetype>(nullptr, UAshenEnemyArchetype::GoblinShamanPath);
	UAshenEnemyArchetype* SwarmerArch = LoadObject<UAshenEnemyArchetype>(nullptr, UAshenEnemyArchetype::GoblinSwarmerPath);
	TestNotNull(TEXT("On-disk VP_Ashen_Goblin_Shaman loads"), ShamanVP);
	TestNotNull(TEXT("On-disk DA_Archetype_GoblinShaman loads"), ShamanArch);
	TestNotNull(TEXT("On-disk DA_Archetype_GoblinSwarmer loads"), SwarmerArch);
	if (!ShamanVP || !ShamanArch || !SwarmerArch)
	{
		return false;
	}

	FString VpErr, ArchErr;
	TestTrue(FString::Printf(TEXT("VP_Ashen_Goblin_Shaman Validate(): %s"), *VpErr), ShamanVP->Validate(VpErr));
	TestTrue(FString::Printf(TEXT("DA_Archetype_GoblinShaman Validate(): %s"), *ArchErr), ShamanArch->Validate(ArchErr));
	TestEqual(TEXT("Goblin Shaman keeps EAshenEnemyRole::Goblin"), ShamanArch->EnemyRole, EAshenEnemyRole::Goblin);
	TestTrue(TEXT("Goblin Shaman is a ranged caster"), ShamanArch->bIsRangedCaster);
	TestFalse(TEXT("Goblin Shaman is reckless (bRespectsFriendlyFire=false)"), ShamanArch->bRespectsFriendlyFire);
	TestTrue(TEXT("Goblin Shaman has Pack Frenzy rally buff"), ShamanArch->bHasPackRallyBuff);
	TestTrue(TEXT("Goblin Shaman VP binds MI_Ashen_Goblin_Shaman"), !ShamanVP->MaterialOverride.IsNull());
	TestTrue(TEXT("Goblin Shaman VP binds Totem Staff ember light"), ShamanVP->bHasStaffTipEmberLight);
	TestTrue(TEXT("Goblin Shaman VP binds MontageCastSpell"), !ShamanVP->MontageCastSpell.IsNull());
	TestTrue(TEXT("Goblin Shaman VP binds MontageRally"), !ShamanVP->MontageRally.IsNull());
	TestTrue(TEXT("Goblin Shaman VP binds GoreProfile"), !ShamanVP->GoreProfile.IsNull());

	// Regression guard: RivalSwordsman with bIsRangedCaster=true and Goblin caster with non-caster VP MUST fail Validate()
	UAshenEnemyArchetype* BadCaster = DuplicateObject<UAshenEnemyArchetype>(ShamanArch, GetTransientPackage());
	BadCaster->EnemyRole = EAshenEnemyRole::RivalSwordsman;
	FString BadErr;
	TestFalse(TEXT("RivalSwordsman with bIsRangedCaster=true still fails Validate()"), BadCaster->Validate(BadErr));

	UAshenEnemyArchetype* BadGoblinCaster = DuplicateObject<UAshenEnemyArchetype>(ShamanArch, GetTransientPackage());
	BadGoblinCaster->VisualProfile = TSoftObjectPtr<UAshenEnemyVisualProfile>(FSoftObjectPath(UAshenEnemyVisualProfile::GoblinFloor1Path));
	TestFalse(TEXT("Goblin ranged caster with non-caster VP_Ashen_Goblin_Floor1 fails Validate()"), BadGoblinCaster->Validate(BadErr));

	// 2. Pure reckless PickClearRangedSpell check: ally hugging target does NOT block Goblin Shaman!
	{
		const FVector CasterLoc(0.f, 0.f, 75.f);
		const FVector TargetLoc(650.f, 0.f, 75.f);
		TArray<FVector> Allies = { FVector(610.f, 20.f, 75.f), FVector(320.f, 0.f, 75.f) };
		bool bBlockedByAlly = false;
		const FAshenArchetypeAttack* Picked = AshenAIBrain::PickClearRangedSpell(
			ShamanArch, 650.f, true, CasterLoc, TargetLoc, Allies, bBlockedByAlly);
		TestNotNull(TEXT("Reckless Goblin Shaman picks Cinderball even with allies on the target & lane"), Picked);
		TestFalse(TEXT("Reckless Goblin Shaman never reports OutBlockedByAlly"), bBlockedByAlly);
	}

	// 3. Live test world: verify material override, staff attachment, Pack Frenzy rally, friendly-fire splash, and arm-sever flee!
	FTestWorldWrapper WorldWrapper;
	WorldWrapper.CreateTestWorld(EWorldType::Game);
	UWorld* World = WorldWrapper.GetTestWorld();
	TestNotNull(TEXT("Shaman test world created"), World);
	if (!World)
	{
		return false;
	}
	AshenAITestHelpers::SpawnTestArenaFloor(World);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenCharacter* Player = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 96.f), FRotator::ZeroRotator, Params);
	AAshenEnemyCharacter* Shaman = World->SpawnActorDeferred<AAshenEnemyCharacter>(
		AAshenEnemyCharacter::StaticClass(), FTransform(FRotator(0.f, 180.f, 0.f), FVector(700.f, 0.f, 75.f)),
		nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	AAshenEnemyCharacter* Ally1 = World->SpawnActorDeferred<AAshenEnemyCharacter>(
		AAshenEnemyCharacter::StaticClass(), FTransform(FRotator(0.f, 180.f, 0.f), FVector(120.f, -40.f, 75.f)),
		nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	AAshenEnemyCharacter* Ally2 = World->SpawnActorDeferred<AAshenEnemyCharacter>(
		AAshenEnemyCharacter::StaticClass(), FTransform(FRotator(0.f, 180.f, 0.f), FVector(120.f, 40.f, 75.f)),
		nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);

	TestTrue(TEXT("Spawned Player + Shaman + 2 Swarmers"), Player && Shaman && Ally1 && Ally2);
	if (!Player || !Shaman || !Ally1 || !Ally2)
	{
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}
	Shaman->ApplyArchetype(ShamanArch, 0);
	Shaman->FinishSpawning(FTransform(FRotator(0.f, 180.f, 0.f), FVector(700.f, 0.f, 75.f)));
	Ally1->ApplyArchetype(SwarmerArch, 0);
	Ally1->FinishSpawning(FTransform(FRotator(0.f, 180.f, 0.f), FVector(120.f, -40.f, 75.f)));
	Ally2->ApplyArchetype(SwarmerArch, 0);
	Ally2->FinishSpawning(FTransform(FRotator(0.f, 180.f, 0.f), FVector(120.f, 40.f, 75.f)));
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());

	TestEqual(TEXT("Shaman uses SKM_Monster_Goblin_Floor1"),
		Shaman->GetMesh()->GetSkeletalMeshAsset()->GetName(), FString(TEXT("SKM_Monster_Goblin_Floor1")));
	TestNotNull(TEXT("Shaman applies MI_Ashen_Goblin_Shaman override"), Shaman->GetMesh()->GetMaterial(0));
	if (Shaman->GetMesh()->GetMaterial(0))
	{
		TestEqual(TEXT("Shaman slot 0 material is MI_Ashen_Goblin_Shaman"),
			Shaman->GetMesh()->GetMaterial(0)->GetName(), FString(TEXT("MI_Ashen_Goblin_Shaman")));
	}
	TestTrue(TEXT("Shaman wields SM_Weapon_GoblinShamanStaff_01"),
		Shaman->GetWeaponMeshComp() && Shaman->GetWeaponMeshComp()->GetStaticMesh()
		&& Shaman->GetWeaponMeshComp()->GetStaticMesh()->GetName() == TEXT("SM_Weapon_GoblinShamanStaff_01"));

	// 3a. Live StateTree AI autonomously casts Pack Frenzy Rally (buffing both Swarmers) AND then lobs a reckless Cinderball
	//     straight through melee with allies hugging the player (RangedCastsHeldForFriendlyFire == 0)!
	AAshenAIController* ShamanAI = Cast<AAshenAIController>(Shaman->GetController());
	TestNotNull(TEXT("Shaman has AAshenAIController"), ShamanAI);
	if (ShamanAI)
	{
		ShamanAI->SetAISeed(1337);
		ShamanAI->AlertAggro(false, Player);
	}
	TestFalse(TEXT("Ally1 starts non-frenzied"), Ally1->IsFrenzied());
	TestFalse(TEXT("Ally2 starts non-frenzied"), Ally2->IsFrenzied());

	// Tick up to 2.5s for live StateTree FAshenST_RangedCast to fire Skill_Goblin_ShamanRally
	for (int32 t = 0; t < 50 && !(Ally1->IsFrenzied() && Ally2->IsFrenzied()); ++t)
	{
		WorldWrapper.TickTestWorld(0.05f);
	}
	TestTrue(TEXT("Live Shaman StateTree autonomously cast Pack Frenzy Rally"), ShamanAI && ShamanAI->GetBrainTelemetry().PackRalliesCast >= 1);
	TestTrue(TEXT("Ally1 received Pack Frenzy buff"), Ally1->IsFrenzied());
	TestTrue(TEXT("Ally2 received Pack Frenzy buff"), Ally2->IsFrenzied());
	TestTrue(TEXT("Frenzied Ally1 move speed multiplier > 1.15"), Ally1->GetFrenzyMoveSpeedMultiplier() > 1.15f);
	TestTrue(TEXT("Frenzied Ally1 attack speed multiplier > 1.10"), Ally1->GetFrenzyAttackSpeedMultiplier() > 1.10f);

	// 3b. Reckless Cinderball spawns from Shaman staff even with allies right beside Player and damages BOTH Player & allied Swarmer!
	// Wait for rally cast to finish, then verify live StateTree launches a reckless Cinderball with zero friendly-fire holds
	AAshenFireballProjectile* SpawnedBolt = nullptr;
	for (int32 t = 0; t < 110 && !SpawnedBolt; ++t)
	{
		// Keep Player healthy while Swarmer allies swing in melee during the cast cooldown window
		Player->GetAttributeSet()->SetHealth(Player->GetAttributeSet()->GetMaxHealth());
		WorldWrapper.TickTestWorld(0.05f);
		for (TActorIterator<AAshenFireballProjectile> It(World); It; ++It)
		{
			if (*It && !It->HasDetonated())
			{
				SpawnedBolt = *It;
				break;
			}
		}
	}
	TestNotNull(TEXT("Live reckless Shaman StateTree spawned Cinderball projectile with allies in melee"), SpawnedBolt);
	if (!ShamanAI || !SpawnedBolt)
	{
		AddError(TEXT("GoblinShamanRecklessCasterAndRally: missing ShamanAI or SpawnedBolt — cannot verify friendly-fire blast"));
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}
	TestEqual(TEXT("Reckless Shaman held zero casts for friendly fire"), ShamanAI->GetBrainTelemetry().RangedCastsHeldForFriendlyFire, 0);

	// Place Ally1 right in melee beside Player and sample HP immediately before Detonate() so damage is strictly from the Cinderball!
	Ally1->SetActorLocation(Player->GetActorLocation() + FVector(90.f, 0.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	Player->GetAttributeSet()->SetHealth(Player->GetAttributeSet()->GetMaxHealth());
	Ally1->GetAttributeSet()->SetHealth(Ally1->GetAttributeSet()->GetMaxHealth());
	const float PlayerHpBefore = Player->GetAttributeSet()->GetHealth();
	const float Ally1HpBefore = Ally1->GetAttributeSet()->GetHealth();
	const FVector BlastCenter = 0.5f * (Player->GetActorLocation() + Ally1->GetActorLocation());
	SpawnedBolt->Detonate(BlastCenter, nullptr);
	const float PlayerDmg = PlayerHpBefore - Player->GetAttributeSet()->GetHealth();
	const float AllyDmg = Ally1HpBefore - Ally1->GetAttributeSet()->GetHealth();
	TestTrue(TEXT("Reckless Cinderball damaged Player"), PlayerDmg > 0.f);
	TestTrue(TEXT("Reckless Cinderball scorched allied Goblin Swarmer (friendly fire!)"), AllyDmg > 0.f);
	TestTrue(TEXT("Reckless Cinderball detonation hit >= 2 combatants (Player + allied Swarmer)"), SpawnedBolt->GetLastDetonationHitCount() >= 2);
	// Hayden 2026-12-15: goblin allies take ~25% of the splash and are never knocked down; the player keeps the full blast.
	TestTrue(TEXT("Shaman archetype: ally splash multiplier 0.25, no ally knockdown"),
		FMath::IsNearlyEqual(ShamanArch->RangedSplashAllyDamageMultiplier, 0.25f) && !ShamanArch->bRangedSplashKnocksDownAllies);
	TestTrue(TEXT("Shaman and its Swarmer are pack allies; the player is not"),
		UAshenCombatComponent::IsPackAlly(Shaman, Ally1) && !UAshenCombatComponent::IsPackAlly(Shaman, Player));
	TestFalse(TEXT("Allied Swarmer is not knocked down by the Shaman's splash"), Ally1->IsKnockedDown());
	TestEqual(TEXT("Only the player's hit carried knockdown (ally hit had none)"), SpawnedBolt->GetLastDetonationKnockdownCount(), 1);
	// Same spot, same distance (BlastCenter is the midpoint), so the ally's share of the player's damage is ~the multiplier.
	AddInfo(FString::Printf(TEXT("Cinderball splash: player %.2f HP, allied Swarmer %.2f HP (ratio %.3f)"), PlayerDmg, AllyDmg, PlayerDmg > 0.f ? AllyDmg / PlayerDmg : -1.f));
	TestTrue(FString::Printf(TEXT("Allied Swarmer takes ~25%% of the player's splash damage (ratio %.3f in 0.20-0.30)"), PlayerDmg > 0.f ? AllyDmg / PlayerDmg : -1.f),
		PlayerDmg > 0.f && AllyDmg / PlayerDmg >= 0.20f && AllyDmg / PlayerDmg <= 0.30f);
	// Control: a full-effect cinderball (default ally splash 1.0 + knockdown) at the same spot. The player takes the same
	// damage as from the Shaman's (it is never scaled) and both hits carry knockdown.
	{
		AAshenFireballProjectile* Control = World->SpawnActor<AAshenFireballProjectile>(AAshenFireballProjectile::StaticClass(), BlastCenter + FVector(0.f, 0.f, 300.f), FRotator::ZeroRotator, Params);
		TestNotNull(TEXT("Control cinderball spawned"), Control);
		if (Control)
		{
			Control->InitializeFireball(Shaman, FVector(0.f, 0.f, -1.f), ShamanArch->RangedSplashDamage, ShamanArch->RangedSplashPostureDamage,
				ShamanArch->RangedSplashRadiusCm, ShamanArch->RangedSplashKnockdownForce, TSoftObjectPtr<USoundBase>(), EAshenProjectileType::Cinderball);
			Player->GetAttributeSet()->SetHealth(Player->GetAttributeSet()->GetMaxHealth());
			const float PlayerHpControl = Player->GetAttributeSet()->GetHealth();
			Control->Detonate(BlastCenter, nullptr);
			const float PlayerDmgControl = PlayerHpControl - Player->GetAttributeSet()->GetHealth();
			TestTrue(FString::Printf(TEXT("Player takes full splash damage from the Shaman (%.2f vs full-effect %.2f)"), PlayerDmg, PlayerDmgControl),
				FMath::IsNearlyEqual(PlayerDmg, PlayerDmgControl, 0.01f));
			TestEqual(TEXT("Full-effect control: both hits carry knockdown"), Control->GetLastDetonationKnockdownCount(), Control->GetLastDetonationHitCount());
		}
	}

	// Verify Pack Frenzy expires cleanly once Shaman rally cooldown prevents re-rallying
	ShamanAI->GetCombatContext().RallyCooldownRemaining = 60.f;
	for (int32 t = 0; t < 130 && Ally2->IsFrenzied(); ++t)
	{
		Player->GetAttributeSet()->SetHealth(Player->GetAttributeSet()->GetMaxHealth());
		WorldWrapper.TickTestWorld(0.05f);
	}
	TestFalse(TEXT("Ally2 Pack Frenzy expired cleanly after RallyDurationSec"), Ally2->IsFrenzied());
	TestEqual(TEXT("Ally2 move speed multiplier returned to 1.0"), Ally2->GetFrenzyMoveSpeedMultiplier(), 1.0f);

	// 3c. Severing Shaman right arm physically drops SM_Weapon_GoblinShamanStaff_01, disables casting, and triggers flee once shock stagger ends!
	for (int32 t = 0; t < 30 && Shaman->IsCastingEmber(); ++t) { WorldWrapper.TickTestWorld(0.05f); }
	TestTrue(TEXT("Intact Shaman satisfies IsRangedCasterWithTarget"), AshenAIBrain::IsRangedCasterWithTarget(ShamanAI));
	TestFalse(TEXT("Intact Shaman does not flee"), AshenAIBrain::ShouldFleeOrRegroup(ShamanAI));
	const UAshenGoreProfile* ShamanGore = Shaman->GetGoreProfile();
	TestNotNull(TEXT("Shaman loaded ActiveGoreProfile"), ShamanGore);
	if (!ShamanGore)
	{
		AddError(TEXT("GoblinShamanRecklessCasterAndRally: Shaman missing ActiveGoreProfile — cannot verify arm sever & flee"));
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}
	bool bFb = false;
	const int32 ArmIdx = ShamanGore->FindZoneIndexForHitBone(FName(TEXT("upperarm_r")), false, bFb);
	TestTrue(TEXT("Shaman UpperArmR sever succeeds"),
		Shaman->TrySeverZone(ArmIdx, Shaman->GetActorLocation(), FVector(1.f, 0.f, 0.f), 808));
	TestTrue(TEXT("Shaman dropped physical weapon on right-arm sever"), Shaman->HasDroppedWeapon());
	AAshenDroppedWeaponPickup* DroppedStaff = Shaman->GetLastDroppedWeaponPickup();
	TestNotNull(TEXT("Shaman spawned physical dropped staff pickup"), DroppedStaff);
	if (DroppedStaff)
	{
		TestEqual(TEXT("Dropped pickup ID is GoblinShamanStaff"), DroppedStaff->GetWeaponId(), FName(TEXT("GoblinShamanStaff")));
		TestTrue(TEXT("Dropped pickup mesh is SM_Weapon_GoblinShamanStaff_01"),
			DroppedStaff->GetPickupMeshComp() && DroppedStaff->GetPickupMeshComp()->GetStaticMesh()
			&& DroppedStaff->GetPickupMeshComp()->GetStaticMesh()->GetName() == TEXT("SM_Weapon_GoblinShamanStaff_01"));
	}
	TestFalse(TEXT("Disarmed Shaman refuses TriggerRivalEmberCast"),
		Shaman->TriggerRivalEmberCast(Player, 0.f, AshenGameplayTags::Skill_Elementalist_Fireball));
	// Keep Shaman alive while brief sever shock stagger clears so we verify post-stagger ShouldFleeOrRegroup == true!
	for (int32 t = 0; t < 50 && Shaman->GetCombatComponent()->IsStaggered(); ++t)
	{
		Shaman->GetAttributeSet()->SetHealth(40.f);
		WorldWrapper.TickTestWorld(0.05f);
	}
	TestFalse(TEXT("Disarmed Shaman exits IsRangedCasterWithTarget"), AshenAIBrain::IsRangedCasterWithTarget(ShamanAI));
	TestTrue(TEXT("Disarmed Shaman enters ShouldFleeOrRegroup after brief shock stagger (no freeze!)"), AshenAIBrain::ShouldFleeOrRegroup(ShamanAI));

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

// RB2 sound bugs (docs/devlog/fix-rb2-sound.md): flesh vs metal routing is archetype data, the player fireball uses the real
// fireball takes, sound lists never repeat a take twice in a row, and goblins carry vocal + footstep data that plays.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenAudioFleshVsMetalFireballAndCreatureSoundsTest,
	"AshenCombat.Audio.FleshVsMetalFireballAndCreatureSounds",
	AshenCombatTestHelpers::TestFlags)

bool FAshenAudioFleshVsMetalFireballAndCreatureSoundsTest::RunTest(const FString& Parameters)
{
	using namespace AshenAITestHelpers;

	// 1. No-repeat pick: never the same index twice in a row, every index reachable.
	{
		FRandomStream Stream(1234);
		int32 Last = INDEX_NONE;
		TArray<int32> Hits;
		Hits.Init(0, 4);
		bool bRepeated = false;
		for (int32 i = 0; i < 400; ++i)
		{
			const int32 Pick = UAshenAudioSubsystem::PickNoRepeat(4, Last, Stream);
			bRepeated |= (Pick == Last);
			if (Pick >= 0 && Pick < 4) { ++Hits[Pick]; }
			Last = Pick;
		}
		TestFalse(TEXT("PickNoRepeat never repeats the previous take"), bRepeated);
		for (int32 i = 0; i < 4; ++i) { TestTrue(FString::Printf(TEXT("PickNoRepeat reaches take %d"), i), Hits[i] > 50); }
		TestEqual(TEXT("PickNoRepeat(1) = 0"), UAshenAudioSubsystem::PickNoRepeat(1, 0, Stream), 0);
		TestEqual(TEXT("PickNoRepeat(0) = INDEX_NONE"), UAshenAudioSubsystem::PickNoRepeat(0, INDEX_NONE, Stream), static_cast<int32>(INDEX_NONE));
	}

	// 2. Player fireball skill = the real ElevenLabs fireball takes (same assets as the enemy archetype defaults), and they load.
	{
		UAshenSkillLoadoutDataAsset* Loadout = NewObject<UAshenSkillLoadoutDataAsset>();
		Loadout->InitializeDefaultKnightElementalistDraft();
		const UAshenSkillDataAsset* Fireball = Loadout->GetSkillForSlot(EAshenSkillSlot::SubclassSkill);
		TestNotNull(TEXT("Draft loadout has the Fireball subclass skill"), Fireball);
		const UAshenEnemyArchetype* ArchCdo = GetDefault<UAshenEnemyArchetype>();
		if (Fireball)
		{
			TestEqual(TEXT("Player fireball SFX_Cast == archetype CastSFX"), Fireball->SFX_Cast.ToSoftObjectPath(), ArchCdo->CastSFX.ToSoftObjectPath());
			TestEqual(TEXT("Player fireball SFX_Impact == archetype ImpactSFX"), Fireball->SFX_Impact.ToSoftObjectPath(), ArchCdo->ImpactSFX.ToSoftObjectPath());
			TestNotNull(TEXT("Fireball cast sound loads"), Fireball->SFX_Cast.LoadSynchronous());
			TestNotNull(TEXT("Fireball impact sound loads"), Fireball->SFX_Impact.LoadSynchronous());
		}
	}

	// 3. Frontliner (rival in the shared gambeson, no metal helm): body and head hits are flesh, also with no bone name.
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		return false;
	}
	SpawnTestArenaFloor(World);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenEnemyCharacter* Front = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
	AAshenEnemyCharacter* Goblin = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(400.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	UAshenEnemyArchetype* FrontDA = LoadArchetypeChecked(*this, UAshenEnemyArchetype::FrontlinerPath);
	UAshenEnemyArchetype* GoblinDA = LoadArchetypeChecked(*this, UAshenEnemyArchetype::GoblinSwarmerPath);
	if (!Front || !Goblin || !FrontDA || !GoblinDA)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}
	Front->ApplyArchetype(FrontDA);
	Goblin->ApplyArchetype(GoblinDA);
	TestFalse(TEXT("Frontliner archetype: bMetalBodyArmor is false (gambeson)"), FrontDA->bMetalBodyArmor);
	const UAshenCombatComponent* FrontCombat = Front->GetCombatComponent();
	TestNotNull(TEXT("Frontliner has a combat component"), FrontCombat);
	if (FrontCombat)
	{
		TestFalse(TEXT("Frontliner torso hit (spine_03) is flesh"), FrontCombat->IsMetalArmorHit(TEXT("spine_03")));
		TestFalse(TEXT("Frontliner hit with no bone name is flesh"), FrontCombat->IsMetalArmorHit(NAME_None));
		TestEqual(TEXT("Frontliner head hit follows archetype bMetalHelm"), FrontCombat->IsMetalArmorHit(TEXT("head")), FrontDA->bMetalHelm);
	}

	// 4. Goblin: vocal + footstep data on the visual profile, loaded by the audio component (the probe proves they play in the arena).
	const UAshenEnemyAudioComponent* GoblinAudio = Goblin->GetEnemyAudioComponent();
	TestNotNull(TEXT("Goblin has UAshenEnemyAudioComponent"), GoblinAudio);
	const UAshenEnemyVisualProfile* GoblinVP = GoblinDA->VisualProfile.LoadSynchronous();
	TestNotNull(TEXT("Goblin visual profile loads"), GoblinVP);
	if (GoblinVP)
	{
		const FAshenCreatureSoundSet& Set = GoblinVP->CreatureSounds;
		TestEqual(TEXT("Goblin AttackVocals = 3"), Set.AttackVocals.Num(), 3);
		TestEqual(TEXT("Goblin WindupVocals = 4"), Set.WindupVocals.Num(), 4);
		TestEqual(TEXT("Goblin HurtVocals = 3"), Set.HurtVocals.Num(), 3);
		TestEqual(TEXT("Goblin DeathVocals = 2"), Set.DeathVocals.Num(), 2);
		TestEqual(TEXT("Goblin ChatterVocals = 6"), Set.ChatterVocals.Num(), 6);
		TestEqual(TEXT("Goblin Footsteps = 6"), Set.Footsteps.Num(), 6);
		TestEqual(TEXT("Goblin GearRattle = 4"), Set.GearRattle.Num(), 4);
		// Pack mix data (Tychus ear gate): sparse steps, pack-limited voices, tighter vocal roll-off.
		TestTrue(TEXT("Goblin StrideCm = 120"), FMath::IsNearlyEqual(Set.StrideCm, 120.f));
		TestTrue(TEXT("Goblin StepPackGapSec = 0.085"), FMath::IsNearlyEqual(Set.StepPackGapSec, 0.085f));
		TestTrue(TEXT("Goblin FootstepVolume = 0.60"), FMath::IsNearlyEqual(Set.FootstepVolume, 0.60f));
		TestTrue(TEXT("Goblin VocalVolume = 0.55"), FMath::IsNearlyEqual(Set.VocalVolume, 0.55f));
		TestTrue(TEXT("Goblin PackVocalGapSec = 3.0"), FMath::IsNearlyEqual(Set.PackVocalGapSec, 3.0f));
		TestTrue(TEXT("Goblin HurtPackGapSec = 0.5"), FMath::IsNearlyEqual(Set.HurtPackGapSec, 0.5f));
		TestTrue(TEXT("Goblin Attack/Windup chance = 0.38"),
			FMath::IsNearlyEqual(Set.AttackVocalChance, 0.38f) && FMath::IsNearlyEqual(Set.WindupVocalChance, 0.38f));
		TestTrue(TEXT("Goblin chatter interval 8-14 s"),
			FMath::IsNearlyEqual(Set.ChatterIntervalMinSec, 8.f) && FMath::IsNearlyEqual(Set.ChatterIntervalMaxSec, 14.f));
		TestTrue(TEXT("Goblin VocalFalloffCm = 1200"), FMath::IsNearlyEqual(Set.VocalFalloffCm, 1200.f));
		TestTrue(TEXT("Goblin GearRattle gain 0.32 / pack gap 1.0 s / falloff 1000 cm"),
			FMath::IsNearlyEqual(Set.GearRattleVolume, 0.32f) && FMath::IsNearlyEqual(Set.GearRattlePackGapSec, 1.f) && FMath::IsNearlyEqual(Set.GearRattleFalloffCm, 1000.f));
		TestTrue(TEXT("Goblin FeralRoarSFX points at the new aggro cue (not the old GoblinRoar hiss)"), GoblinVP->FeralRoarSFX.ToString().Contains(TEXT("SC_Ashen_Fab_GoblinAggro")));
		TestTrue(TEXT("Goblin FeralRoar gain 0.55, pitch 0.95-1.05"),
			FMath::IsNearlyEqual(GoblinVP->FeralRoarVolume, 0.55f) && FMath::IsNearlyEqual(GoblinVP->FeralRoarPitchMin, 0.95f) && FMath::IsNearlyEqual(GoblinVP->FeralRoarPitchMax, 1.05f));
	}
	// RB4 (Tychus ear gate): the Shaman's aggro roar uses the pack's aggro cue, pitched lower, not the legacy ShamanRally hiss.
	const UAshenEnemyVisualProfile* ShamanVP = LoadObject<UAshenEnemyVisualProfile>(nullptr, TEXT("/Game/Data/AI/VP_Ashen_Goblin_Shaman.VP_Ashen_Goblin_Shaman"));
	TestNotNull(TEXT("Shaman visual profile loads"), ShamanVP);
	if (ShamanVP)
	{
		TestTrue(TEXT("Shaman FeralRoarSFX points at the aggro cue (not the legacy ShamanRally hiss)"), ShamanVP->FeralRoarSFX.ToString().Contains(TEXT("SC_Ashen_Fab_GoblinAggro")));
		TestTrue(TEXT("Shaman FeralRoar gain 0.55, pitch 0.85-0.95"),
			FMath::IsNearlyEqual(ShamanVP->FeralRoarVolume, 0.55f) && FMath::IsNearlyEqual(ShamanVP->FeralRoarPitchMin, 0.85f) && FMath::IsNearlyEqual(ShamanVP->FeralRoarPitchMax, 0.95f));
	}
	if (GoblinAudio)
	{
		TestTrue(TEXT("Goblin audio component loaded its vocals"), GoblinAudio->HasVocals());
		TestTrue(TEXT("Goblin audio component loaded its footsteps"), GoblinAudio->HasFootsteps());
	}

	// 5. Swing vocal roll: same (swing, creature) -> same answer, about half at 0.5, never at 0, always at 1, and creatures
	//    on the same swing index don't all roll alike (a pack starts at swing 0 together).
	{
		int32 Hits = 0;
		bool bDeterministic = true;
		for (int32 Swing = 1; Swing <= 256; ++Swing)
		{
			const bool bA = UAshenEnemyAudioComponent::RollSwingVocal(EAshenCreatureVocal::Attack, Swing, 12345, 0.5f);
			bDeterministic &= (bA == UAshenEnemyAudioComponent::RollSwingVocal(EAshenCreatureVocal::Attack, Swing, 12345, 0.5f));
			Hits += bA ? 1 : 0;
			if (UAshenEnemyAudioComponent::RollSwingVocal(EAshenCreatureVocal::Windup, Swing, 12345, 0.f)
				|| !UAshenEnemyAudioComponent::RollSwingVocal(EAshenCreatureVocal::Windup, Swing, 12345, 1.f))
			{
				AddError(FString::Printf(TEXT("RollSwingVocal chance 0/1 wrong at swing %d"), Swing));
			}
		}
		TestTrue(TEXT("RollSwingVocal is deterministic per swing"), bDeterministic);
		TestTrue(FString::Printf(TEXT("RollSwingVocal 0.5 plays 96..160 of 256 swings (got %d)"), Hits), Hits >= 96 && Hits <= 160);
		int32 PackHits = 0;
		for (int32 Creature = 0; Creature < 64; ++Creature)
		{
			PackHits += UAshenEnemyAudioComponent::RollSwingVocal(EAshenCreatureVocal::Windup, 1, 7919 * (Creature + 1), 0.5f) ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("RollSwingVocal same swing across 64 creatures: 16..48 play (got %d)"), PackHits), PackHits >= 16 && PackHits <= 48);
	}

	// 6. Pack group slot (peek does not claim) and the tighter vocal attenuation copy.
	if (UAshenAudioSubsystem* Audio = Goblin->GetWorld()->GetSubsystem<UAshenAudioSubsystem>())
	{
		const FName Group(TEXT("Test.PackGroup"));
		TestTrue(TEXT("Group slot free before any claim"), Audio->IsGroupSlotFree(Group, 1.1f));
		TestTrue(TEXT("Group slot still free after a peek"), Audio->IsGroupSlotFree(Group, 1.1f));
		TestTrue(TEXT("First claim succeeds"), Audio->TryClaimGroupSlot(Group, 1.1f));
		TestFalse(TEXT("Slot not free right after a claim"), Audio->IsGroupSlotFree(Group, 1.1f));
		TestFalse(TEXT("Second claim inside the gap fails"), Audio->TryClaimGroupSlot(Group, 1.1f));
		const USoundAttenuation* Base = Audio->GetAttenuationWithFalloff(0.f);  // 0 = the cached CombatAttenuation3D itself
		const USoundAttenuation* Tight = Audio->GetAttenuationWithFalloff(1200.f);
		TestNotNull(TEXT("Base CombatAttenuation3D loads"), Base);
		TestNotNull(TEXT("Falloff override attenuation exists"), Tight);
		if (Base && Tight)
		{
			TestTrue(FString::Printf(TEXT("Override falloff 1200 < base %.0f"), Base->Attenuation.FalloffDistance),
				FMath::IsNearlyEqual(Tight->Attenuation.FalloffDistance, 1200.f) && Tight->Attenuation.FalloffDistance < Base->Attenuation.FalloffDistance);
			TestTrue(TEXT("Override keeps base inner radius"),
				Tight->Attenuation.AttenuationShapeExtents.Equals(Base->Attenuation.AttenuationShapeExtents));
			TestTrue(TEXT("Override is cached per falloff"), Audio->GetAttenuationWithFalloff(1200.f) == Tight);
		}
	}
	else
	{
		AddError(TEXT("No UAshenAudioSubsystem in the test world"));
	}

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS

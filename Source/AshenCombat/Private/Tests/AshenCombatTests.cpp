// Copyright Ashen Spire. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "Animation/AnimSequence.h"
#include "AshenAIController.h"
#include "AshenAnimInstance.h"
#include "AshenAttributeSet.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "AshenDuelWaveDataAsset.h"
#include "AshenEnemyCharacter.h"
#include "AshenGameMode.h"
#include "Components/SkeletalMeshComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Tests/AutomationCommon.h"
#include "WeaponDataAsset.h"

namespace AshenCombatTestHelpers
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenDuelWavesConfigValidationTest,
	"AshenCombat.DuelWaves.DefaultConfigValidation",
	AshenCombatTestHelpers::TestFlags)

bool FAshenDuelWavesConfigValidationTest::RunTest(const FString& Parameters)
{
	UAshenDuelWaveDataAsset* WaveData = NewObject<UAshenDuelWaveDataAsset>();
	TestNotNull(TEXT("WaveData asset should construct cleanly"), WaveData);
	if (!WaveData)
	{
		return false;
	}

	TestEqual(TEXT("Default gauntlet has 3 waves"), WaveData->GetNumWaves(), 3);
	const FAshenDuelWaveConfig* W1 = WaveData->GetWaveConfig(0);
	const FAshenDuelWaveConfig* W2 = WaveData->GetWaveConfig(1);
	const FAshenDuelWaveConfig* W3 = WaveData->GetWaveConfig(2);
	TestNotNull(TEXT("Wave 1 valid"), W1);
	TestNotNull(TEXT("Wave 2 valid"), W2);
	TestNotNull(TEXT("Wave 3 valid"), W3);
	if (!W1 || !W2 || !W3)
	{
		return false;
	}

	TestEqual(TEXT("Wave 1 number"), W1->WaveNumber, 1);
	TestEqual(TEXT("Wave 2 number"), W2->WaveNumber, 2);
	TestEqual(TEXT("Wave 3 number"), W3->WaveNumber, 3);
	TestEqual(TEXT("Wave 1 title"), W1->WaveTitle, FString(TEXT("SQUIRE")));
	TestEqual(TEXT("Wave 2 title"), W2->WaveTitle, FString(TEXT("IRON SWORDSMAN")));
	TestEqual(TEXT("Wave 3 title"), W3->WaveTitle, FString(TEXT("GREAT-HELM CHAMPION")));

	TestTrue(TEXT("MaxHealth escalates W1 < W2 < W3"), W1->MaxHealth < W2->MaxHealth && W2->MaxHealth < W3->MaxHealth);
	TestTrue(TEXT("MaxPosture escalates W1 < W2 < W3"), W1->MaxPosture < W2->MaxPosture && W2->MaxPosture < W3->MaxPosture);
	TestTrue(TEXT("DamageMultiplier escalates W1 < W2 < W3"), W1->DamageMultiplier < W2->DamageMultiplier && W2->DamageMultiplier < W3->DamageMultiplier);
	TestTrue(TEXT("AttackSpeedScale escalates W1 < W2 < W3"), W1->AttackSpeedScale < W2->AttackSpeedScale && W2->AttackSpeedScale < W3->AttackSpeedScale);
	TestTrue(TEXT("ReactiveBlockChance escalates W1 < W2 < W3"), W1->ReactiveBlockChance < W2->ReactiveBlockChance && W2->ReactiveBlockChance < W3->ReactiveBlockChance);
	TestTrue(TEXT("MaxComboLength escalates 1, 2, 3"), W1->MaxComboLength == 1 && W2->MaxComboLength == 2 && W3->MaxComboLength == 3);
	TestTrue(TEXT("Feints unlock in W2 and intensify in W3"), W1->FeintChance <= 0.f && W2->FeintChance > 0.f && W3->FeintChance > W2->FeintChance);
	TestFalse(TEXT("Wave 1 Squire has bShowHelm == false"), W1->bShowHelm);
	TestTrue(TEXT("Waves 2 & 3 show helm"), W2->bShowHelm && W3->bShowHelm);
	TestTrue(TEXT("MeshScale escalates W1 < W2 < W3"), W1->MeshScale < W2->MeshScale && W2->MeshScale < W3->MeshScale);

	return true;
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

	// 1. Shield Block & Kick Guard-Break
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
	TestEqual(TEXT("Slash against shield is Blocked"), BlockOutcome, EAshenHitOutcome::Blocked);
	TestTrue(TEXT("Shield block reduces posture"), Enemy->GetAttributeSet()->GetPosture() < PreBlockPosture);

	FAshenMeleeHitInfo KickHit = SlashHit;
	KickHit.AttackVector = EAshenAttackVector::Kick;
	KickHit.BaseDamage = 8.f;
	KickHit.PostureDamage = 60.f;
	const EAshenHitOutcome KickOutcome = EnemyCombat->ReceiveMeleeHit(KickHit);
	TestEqual(TEXT("Kick breaks shield block"), KickOutcome, EAshenHitOutcome::GuardBroken);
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

	// 3. Simultaneous Active Steel Clash
	Enemy->RespawnForNewDuel();
	KnightCombat->ResetCombatState();
	// Place slightly out of premature sweep reach while winding up into simultaneous Active frames
	Enemy->SetActorLocation(FVector(320.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
	EnemyCombat->RequestAttackVector(EAshenAttackVector::SlashLeft);
	for (int32 i = 0; i < 7; ++i)
	{
		WorldWrapper.TickTestWorld(0.02f); // 0.14s head start so Enemy (0.47s windup) & Knight (0.33s windup) overlap Active
	}
	KnightCombat->RequestAttackVector(EAshenAttackVector::SlashRight);

	// Advance past windup into Active on both combatants
	for (int32 Step = 0; Step < 40; ++Step)
	{
		WorldWrapper.TickTestWorld(0.02f);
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
		AddError(TEXT("Combatants did not reach simultaneous Active phase for Clash test"));
	}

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

	UAnimSequence* IdleSeq = FPackageName::DoesPackageExist(TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_IdleGuard"))
		? LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_IdleGuard.A_Enemy_IdleGuard"))
		: NewObject<UAnimSequence>();
	UAnimSequence* WalkSeq = FPackageName::DoesPackageExist(TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_WalkCombat"))
		? LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_WalkCombat.A_Enemy_WalkCombat"))
		: NewObject<UAnimSequence>();
	UAnimSequence* SlashSeq = FPackageName::DoesPackageExist(TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_SlashRight"))
		? LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_SlashRight.A_Enemy_SlashRight"))
		: NewObject<UAnimSequence>();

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
	FAshenDismembermentBodyTermAndRespawnTest,
	"AshenCombat.Dismemberment.BodyTermAndRespawn",
	AshenCombatTestHelpers::TestFlags)

bool FAshenDismembermentBodyTermAndRespawnTest::RunTest(const FString& Parameters)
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

	// Verify modular slot components exist
	TestNotNull(TEXT("HelmMeshComp exists"), Enemy->GetHelmMeshComp());
	TestNotNull(TEXT("CuirassMeshComp exists"), Enemy->GetCuirassMeshComp());
	TestNotNull(TEXT("ArmsMeshComp exists"), Enemy->GetArmsMeshComp());
	TestNotNull(TEXT("GreavesMeshComp exists"), Enemy->GetGreavesMeshComp());

	if (Enemy->GetMesh()->GetSkeletalMeshAsset())
	{
		TestNotNull(TEXT("Enemy uses UAshenAnimInstance"), Cast<UAshenAnimInstance>(Enemy->GetMesh()->GetAnimInstance()));
		TestTrue(TEXT("head bone exists on Enemy SKM"), Enemy->GetMesh()->GetBoneIndex(TEXT("head")) != INDEX_NONE);
		TestTrue(TEXT("lowerarm_r bone exists on Enemy SKM"), Enemy->GetMesh()->GetBoneIndex(TEXT("lowerarm_r")) != INDEX_NONE);
	}

	// 1. Trigger lethal decapitation
	FAshenMeleeHitInfo DecapHit;
	DecapHit.AttackVector = EAshenAttackVector::Overhead;
	DecapHit.BaseDamage = 999.f;
	DecapHit.PostureDamage = 50.f;
	DecapHit.bIsHeavy = true;
	DecapHit.HitBoneName = TEXT("head");
	DecapHit.HitLocation = Enemy->GetActorLocation() + FVector(0.f, 0.f, 70.f);
	DecapHit.SwingDirection = FVector::ForwardVector;

	const EAshenHitOutcome Outcome1 = Enemy->GetCombatComponent()->ReceiveMeleeHit(DecapHit);
	TestEqual(TEXT("Decapitation registers LethalHit"), Outcome1, EAshenHitOutcome::LethalHit);
	TestTrue(TEXT("Enemy marked defeated"), Enemy->IsDefeated());
	TestTrue(TEXT("Ragdoll physics active on torso"), Enemy->GetMesh()->IsSimulatingPhysics());

	if (Enemy->GetMesh()->GetBoneIndex(TEXT("head")) != INDEX_NONE)
	{
		TestEqual(TEXT("Last severed bone is head"), Enemy->GetLastSeveredBone(), FName(TEXT("head")));
		TestTrue(TEXT("head bone is hidden after decapitation"), Enemy->GetMesh()->IsBoneHiddenByName(TEXT("head")));
		if (Enemy->GetHelmMeshComp() && Enemy->GetHelmMeshComp()->GetSkeletalMeshAsset())
		{
			TestFalse(TEXT("HelmMeshComp hidden on decapitation"), Enemy->GetHelmMeshComp()->IsVisible());
		}

		// Verify any physics body bound to head was terminated by TermBodiesBelow
		if (UPhysicsAsset* PhysAsset = Enemy->GetMesh()->GetPhysicsAsset())
		{
			for (int32 Idx = 0; Idx < Enemy->GetMesh()->Bodies.Num(); ++Idx)
			{
				const FBodyInstance* BI = Enemy->GetMesh()->Bodies[Idx];
				if (BI && PhysAsset->SkeletalBodySetups.IsValidIndex(Idx) && PhysAsset->SkeletalBodySetups[Idx]->BoneName == TEXT("head"))
				{
					TestFalse(TEXT("head physics body terminated via TermBodiesBelow"), BI->IsValidBodyInstance());
				}
			}
		}
	}
	TestTrue(TEXT("Debris chunks spawned"), Enemy->GetSpawnedDebrisCount() >= 1);

	// 2. Respawn cleanly and verify full physics + bone restoration
	Enemy->RespawnForNewDuel();
	TestFalse(TEXT("Respawn clears bIsDefeated"), Enemy->IsDefeated());
	TestFalse(TEXT("Respawn disables ragdoll simulation"), Enemy->GetMesh()->IsSimulatingPhysics());
	TestEqual(TEXT("Respawn destroys previous debris"), Enemy->GetSpawnedDebrisCount(), 0);
	TestTrue(TEXT("Respawn recreates valid physics state"), Enemy->GetMesh()->HasValidPhysicsState());
	if (Enemy->GetMesh()->GetBoneIndex(TEXT("head")) != INDEX_NONE)
	{
		TestFalse(TEXT("head bone unhidden on respawn"), Enemy->GetMesh()->IsBoneHiddenByName(TEXT("head")));
	}
	if (Enemy->GetMesh()->GetBoneIndex(TEXT("lowerarm_r")) != INDEX_NONE)
	{
		TestFalse(TEXT("lowerarm_r bone unhidden on respawn"), Enemy->GetMesh()->IsBoneHiddenByName(TEXT("lowerarm_r")));
	}
	TestEqual(TEXT("Health restored to MaxHealth on respawn"), Enemy->GetAttributeSet()->GetHealth(), Enemy->GetAttributeSet()->GetMaxHealth());

	// 3. Trigger right-arm sever and verify clean restoration on second respawn
	FAshenMeleeHitInfo ArmSeverHit;
	ArmSeverHit.AttackVector = EAshenAttackVector::SlashRight;
	ArmSeverHit.BaseDamage = 999.f;
	ArmSeverHit.bIsHeavy = true;
	ArmSeverHit.HitBoneName = TEXT("lowerarm_r");
	ArmSeverHit.HitLocation = Enemy->GetActorLocation();
	ArmSeverHit.SwingDirection = FVector::ForwardVector;

	Enemy->GetCombatComponent()->ReceiveMeleeHit(ArmSeverHit);
	if (Enemy->GetMesh()->GetBoneIndex(TEXT("lowerarm_r")) != INDEX_NONE)
	{
		TestEqual(TEXT("Last severed bone is lowerarm_r"), Enemy->GetLastSeveredBone(), FName(TEXT("lowerarm_r")));
		TestTrue(TEXT("lowerarm_r bone hidden after arm sever"), Enemy->GetMesh()->IsBoneHiddenByName(TEXT("lowerarm_r")));
	}
	Enemy->RespawnForNewDuel();
	if (Enemy->GetMesh()->GetBoneIndex(TEXT("lowerarm_r")) != INDEX_NONE)
	{
		TestFalse(TEXT("lowerarm_r bone restored on second respawn"), Enemy->GetMesh()->IsBoneHiddenByName(TEXT("lowerarm_r")));
	}

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenGauntletThreeWaveProgressionTest,
	"AshenCombat.Gauntlet.ThreeWaveProgressionAndVictory",
	AshenCombatTestHelpers::TestFlags)

bool FAshenGauntletThreeWaveProgressionTest::RunTest(const FString& Parameters)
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
	AAshenCharacter* Knight = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, -300.f, 100.f), FRotator(0.f, 90.f, 0.f), Params);
	AAshenGameMode* GM = World->SpawnActor<AAshenGameMode>(AAshenGameMode::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	TestNotNull(TEXT("Knight spawned"), Knight);
	TestNotNull(TEXT("GameMode spawned"), GM);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	if (!Knight || !GM)
	{
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	if (UAshenDuelWaveDataAsset* WaveData = GM->GetDuelWaveData())
	{
		WaveData->WaveTransitionDelaySeconds = 0.25f;
	}

	AAshenEnemyCharacter* Duelist = GM->GetActiveDuelist();
	TestNotNull(TEXT("GameMode spawned or found ActiveDuelist"), Duelist);
	if (!Duelist)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	// Wave 1 check
	TestEqual(TEXT("Starts on Wave 1"), GM->GetCurrentWaveNumber(), 1);
	TestEqual(TEXT("WaveActive state"), GM->GetGauntletState(), EAshenGauntletState::WaveActive);
	TestTrue(TEXT("Wave 1 MaxHealth == 110"), FMath::IsNearlyEqual(Duelist->GetAttributeSet()->GetMaxHealth(), 110.f, 0.1f));
	TestTrue(TEXT("Wave 1 MeshScale == 0.95"), FMath::IsNearlyEqual(Duelist->GetActorScale3D().X, 0.95f, 0.01f));

	auto DefeatDuelist = [&]()
	{
		FAshenMeleeHitInfo KillHit;
		KillHit.Attacker = Knight;
		KillHit.AttackerCombat = Knight->GetCombatComponent();
		KillHit.AttackVector = EAshenAttackVector::Overhead;
		KillHit.BaseDamage = 999.f;
		KillHit.bIsHeavy = true;
		KillHit.SwingDirection = FVector::ForwardVector;
		Duelist->GetCombatComponent()->ReceiveMeleeHit(KillHit);
	};

	// Defeat Wave 1 -> Transition -> Wave 2
	DefeatDuelist();
	WorldWrapper.TickTestWorld(0.05f);
	TestEqual(TEXT("Enters WaveTransition after Wave 1 kill"), GM->GetGauntletState(), EAshenGauntletState::WaveTransition);
	for (int32 i = 0; i < 8; ++i)
	{
		WorldWrapper.TickTestWorld(0.05f);
	}
	TestEqual(TEXT("Advances to Wave 2"), GM->GetCurrentWaveNumber(), 2);
	TestEqual(TEXT("Wave 2 is WaveActive"), GM->GetGauntletState(), EAshenGauntletState::WaveActive);
	TestFalse(TEXT("Duelist respawned alive for Wave 2"), Duelist->IsDefeated());
	TestTrue(TEXT("Wave 2 MaxHealth == 155"), FMath::IsNearlyEqual(Duelist->GetAttributeSet()->GetMaxHealth(), 155.f, 0.1f));
	TestTrue(TEXT("Wave 2 MeshScale == 1.00"), FMath::IsNearlyEqual(Duelist->GetActorScale3D().X, 1.00f, 0.01f));

	// Defeat Wave 2 -> Transition -> Wave 3
	DefeatDuelist();
	WorldWrapper.TickTestWorld(0.05f);
	TestEqual(TEXT("Enters WaveTransition after Wave 2 kill"), GM->GetGauntletState(), EAshenGauntletState::WaveTransition);
	for (int32 i = 0; i < 8; ++i)
	{
		WorldWrapper.TickTestWorld(0.05f);
	}
	TestEqual(TEXT("Advances to Wave 3"), GM->GetCurrentWaveNumber(), 3);
	TestEqual(TEXT("Wave 3 is WaveActive"), GM->GetGauntletState(), EAshenGauntletState::WaveActive);
	TestFalse(TEXT("Duelist respawned alive for Wave 3"), Duelist->IsDefeated());
	TestTrue(TEXT("Wave 3 MaxHealth == 220"), FMath::IsNearlyEqual(Duelist->GetAttributeSet()->GetMaxHealth(), 220.f, 0.1f));
	TestTrue(TEXT("Wave 3 MeshScale == 1.08"), FMath::IsNearlyEqual(Duelist->GetActorScale3D().X, 1.08f, 0.01f));

	// Defeat Wave 3 -> GauntletVictory -> RestartGauntlet resets to Wave 1
	DefeatDuelist();
	WorldWrapper.TickTestWorld(0.05f);
	TestEqual(TEXT("Enters GauntletVictory after Wave 3 kill"), GM->GetGauntletState(), EAshenGauntletState::GauntletVictory);

	GM->RestartGauntlet();
	TestEqual(TEXT("RestartGauntlet resets to Wave 1"), GM->GetCurrentWaveNumber(), 1);
	TestEqual(TEXT("RestartGauntlet sets WaveActive"), GM->GetGauntletState(), EAshenGauntletState::WaveActive);
	TestFalse(TEXT("Duelist alive after RestartGauntlet"), Duelist->IsDefeated());
	TestTrue(TEXT("Wave 1 MaxHealth restored after RestartGauntlet"), FMath::IsNearlyEqual(Duelist->GetAttributeSet()->GetMaxHealth(), 110.f, 0.1f));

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

	// 1. Deterministic Reactive Block against Player Windup
	{
		FAshenDuelWaveConfig BlockTestCfg;
		BlockTestCfg.ReactiveBlockChance = 1.0f;
		BlockTestCfg.IdealDuelRangeCm = 180.f;
		BlockTestCfg.MaxAttackRangeCm = 220.f;
		BlockTestCfg.AttackCooldownMin = 2.5f;
		BlockTestCfg.AttackCooldownMax = 2.5f;
		Enemy->ApplyWaveConfig(BlockTestCfg, 2);
		Enemy->RespawnForNewDuel();

		// Tick briefly so AI moves from Idle -> CircleAndSpace
		for (int32 i = 0; i < 20; ++i)
		{
			WorldWrapper.TickTestWorld(0.02f);
		}

		Knight->GetCombatComponent()->RequestAttackVector(EAshenAttackVector::SlashRight);
		WorldWrapper.TickTestWorld(0.02f);
		TestTrue(TEXT("AI reacts to player windup with Shield Block"), Enemy->GetCombatComponent()->IsBlocking());
		TestEqual(TEXT("AI state transitions to GuardBlock"), AI->GetDuelState(), EAshenDuelAIState::GuardBlock);
	}

	// 2. Multi-hit Combo Chaining
	{
		Knight->GetCombatComponent()->ResetCombatState();
		FAshenDuelWaveConfig ComboTestCfg;
		ComboTestCfg.ReactiveBlockChance = 0.0f;
		ComboTestCfg.PostAttackBlockChance = 0.0f;
		ComboTestCfg.FeintChance = 0.0f;
		ComboTestCfg.MaxComboLength = 3;
		ComboTestCfg.ComboChainChance = 1.0f;
		ComboTestCfg.AttackCooldownMin = 0.05f;
		ComboTestCfg.AttackCooldownMax = 0.05f;
		ComboTestCfg.AttackSpeedScale = 1.6f;
		ComboTestCfg.IdealDuelRangeCm = 180.f;
		ComboTestCfg.MaxAttackRangeCm = 240.f;
		Enemy->ApplyWaveConfig(ComboTestCfg, 3);
		Enemy->RespawnForNewDuel();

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

		for (int32 i = 0; i < 150; ++i)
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
		FAshenDuelWaveConfig FeintTestCfg;
		FeintTestCfg.ReactiveBlockChance = 0.0f;
		FeintTestCfg.PostAttackBlockChance = 0.0f;
		FeintTestCfg.FeintChance = 1.0f;
		FeintTestCfg.FeintWindupFraction = 0.35f;
		FeintTestCfg.MaxComboLength = 1;
		FeintTestCfg.AttackCooldownMin = 0.05f;
		FeintTestCfg.AttackCooldownMax = 0.05f;
		FeintTestCfg.AttackSpeedScale = 1.2f;
		FeintTestCfg.IdealDuelRangeCm = 180.f;
		FeintTestCfg.MaxAttackRangeCm = 240.f;
		Enemy->ApplyWaveConfig(FeintTestCfg, 3);
		Enemy->RespawnForNewDuel();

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
		TestTrue(TEXT("AI executes RequestFeint during windup"), bSawFeintCancel);
		TestTrue(TEXT("AI launches follow-up attack after feint cancel"), bSawFollowupActiveAfterFeint);
	}

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS

// Copyright Ashen Spire. All Rights Reserved.
// Co-op networking contract checks (docs/COOP_NET_CONTRACT.md). Logic-only: no NetDriver, so RPC thunks run locally
// (the Standalone / ListenServer-host path). Real client->server delivery is NOT proven here; see the contract doc.

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "AshenAIController.h"
#include "AshenAttributeSet.h"
#include "AshenAudioSubsystem.h"
#include "AshenCharacter.h"
#include "AshenCombatAudioConfig.h"
#include "AshenCombatComponent.h"
#include "AshenEnemyCharacter.h"
#include "AshenGoreComponent.h"
#include "AshenLootTypes.h"
#include "BrainComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/AutomationTest.h"
#include "Serialization/BitReader.h"
#include "Serialization/BitWriter.h"
#include "Tests/AutomationCommon.h"
#include "WeaponDataAsset.h"

namespace AshenNetTestHelpers
{
	/** Every CPF_Net property a class declares must be registered in GetLifetimeReplicatedProps (UE asserts at runtime otherwise). */
	void CheckReplicatedClass(FAutomationTestBase& Test, UClass* Class, const UObject* Cdo, bool bRequireOwnNetProps)
	{
		const FString Name = GetNameSafe(Class);
		if (!Class || !Cdo)
		{
			Test.AddError(FString::Printf(TEXT("Missing class/CDO for replication check (%s)"), *Name));
			return;
		}
		if (!Class->HasAnyClassFlags(CLASS_ReplicationDataIsSetUp))
		{
			Class->SetUpRuntimeReplicationData();
		}
		TArray<FLifetimeProperty> Lifetime;
		Cdo->GetLifetimeReplicatedProps(Lifetime);
		Test.TestTrue(FString::Printf(TEXT("%s GetLifetimeReplicatedProps is non-empty (%d)"), *Name, Lifetime.Num()), Lifetime.Num() > 0);

		int32 OwnNetProps = 0;
		for (TFieldIterator<FProperty> It(Class, EFieldIteratorFlags::ExcludeSuper); It; ++It)
		{
			if (!It->HasAnyPropertyFlags(CPF_Net))
			{
				continue;
			}
			++OwnNetProps;
			const uint16 RepIndex = It->RepIndex;
			const bool bRegistered = Lifetime.ContainsByPredicate([RepIndex](const FLifetimeProperty& P) { return P.RepIndex == RepIndex; });
			Test.TestTrue(FString::Printf(TEXT("%s::%s is registered in GetLifetimeReplicatedProps"), *Name, *It->GetName()), bRegistered);
		}
		if (bRequireOwnNetProps)
		{
			Test.TestTrue(FString::Printf(TEXT("%s declares at least one replicated property (%d)"), *Name, OwnNetProps), OwnNetProps > 0);
		}
	}

	void CheckRpcFlags(FAutomationTestBase& Test, UClass* Class, const TCHAR* FuncName, EFunctionFlags Required, EFunctionFlags Forbidden)
	{
		const UFunction* Func = Class->FindFunctionByName(FuncName);
		if (!Func)
		{
			Test.AddError(FString::Printf(TEXT("UFunction %s::%s not found (RPC missing or not a UFUNCTION)"), *GetNameSafe(Class), FuncName));
			return;
		}
		Test.TestTrue(FString::Printf(TEXT("%s has required net flags"), FuncName), Func->HasAllFunctionFlags(Required));
		Test.TestFalse(FString::Printf(TEXT("%s has no forbidden net flags"), FuncName), Func->HasAnyFunctionFlags(Forbidden));
	}

	void SpawnFloor(UWorld* World)
	{
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		FActorSpawnParameters FloorParams;
		FloorParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Floor = World->SpawnActor<AActor>(AActor::StaticClass(), FVector(0.f, 0.f, -50.f), FRotator::ZeroRotator, FloorParams);
		if (!Cube || !Floor)
		{
			return;
		}
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Floor, TEXT("NetTestFloorMesh"));
		Mesh->SetStaticMesh(Cube);
		Mesh->SetWorldLocation(FVector(0.f, 0.f, -50.f));
		Mesh->SetWorldScale3D(FVector(120.f, 120.f, 1.f));
		Mesh->SetCollisionProfileName(TEXT("BlockAll"));
		Floor->SetRootComponent(Mesh);
		Mesh->RegisterComponent();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenCoopAuthorityAndReplicationContractTest,
	"AshenCombat.Net.CoopAuthorityAndReplicationContract",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FAshenCoopAuthorityAndReplicationContractTest::RunTest(const FString& Parameters)
{
	using namespace AshenNetTestHelpers;

	// 1. Replication registration (CDO level, no world needed).
	{
		const AAshenCharacter* PlayerCdo = GetDefault<AAshenCharacter>();
		const AAshenEnemyCharacter* EnemyCdo = GetDefault<AAshenEnemyCharacter>();
		const AAshenDroppedWeaponPickup* PickupCdo = GetDefault<AAshenDroppedWeaponPickup>();
		TestTrue(TEXT("AAshenCharacter bReplicates"), PlayerCdo->GetIsReplicated());
		TestTrue(TEXT("AAshenCharacter replicates movement"), PlayerCdo->IsReplicatingMovement());
		TestTrue(TEXT("AAshenEnemyCharacter bReplicates"), EnemyCdo->GetIsReplicated());
		TestTrue(TEXT("AAshenEnemyCharacter replicates movement"), EnemyCdo->IsReplicatingMovement());
		TestTrue(TEXT("AAshenDroppedWeaponPickup bReplicates"), PickupCdo->GetIsReplicated());
		TestTrue(TEXT("AAshenDroppedWeaponPickup replicates movement"), PickupCdo->IsReplicatingMovement());

		TestTrue(TEXT("UAshenCombatComponent replicated by default"), GetDefault<UAshenCombatComponent>()->GetIsReplicated());
		TestTrue(TEXT("UAshenGoreComponent replicated by default"), GetDefault<UAshenGoreComponent>()->GetIsReplicated());
		TestTrue(TEXT("UAshenLootComponent replicated by default"), GetDefault<UAshenLootComponent>()->GetIsReplicated());
		TestTrue(TEXT("UAshenInventoryComponent replicated by default"), GetDefault<UAshenInventoryComponent>()->GetIsReplicated());
		TestTrue(TEXT("Player CombatComponent instance replicates"), PlayerCdo->GetCombatComponent() && PlayerCdo->GetCombatComponent()->GetIsReplicated());
		TestTrue(TEXT("Enemy CombatComponent instance replicates"), EnemyCdo->GetCombatComponent() && EnemyCdo->GetCombatComponent()->GetIsReplicated());

		// AAshenCharacter declares no replicated properties of its own (inherits ACharacter's); the rest must.
		CheckReplicatedClass(*this, AAshenCharacter::StaticClass(), PlayerCdo, false);
		CheckReplicatedClass(*this, AAshenEnemyCharacter::StaticClass(), EnemyCdo, true);
		CheckReplicatedClass(*this, UAshenCombatComponent::StaticClass(), GetDefault<UAshenCombatComponent>(), true);
		CheckReplicatedClass(*this, UAshenGoreComponent::StaticClass(), GetDefault<UAshenGoreComponent>(), true);
		CheckReplicatedClass(*this, UAshenLootComponent::StaticClass(), GetDefault<UAshenLootComponent>(), true);
		CheckReplicatedClass(*this, UAshenInventoryComponent::StaticClass(), GetDefault<UAshenInventoryComponent>(), true);
		CheckReplicatedClass(*this, AAshenDroppedWeaponPickup::StaticClass(), PickupCdo, true);
	}

	// 2. RPC declarations on UAshenCombatComponent.
	{
		UClass* Combat = UAshenCombatComponent::StaticClass();
		const EFunctionFlags ServerReliable = EFunctionFlags(FUNC_Net | FUNC_NetServer | FUNC_NetReliable);
		const EFunctionFlags NotServerRpc = EFunctionFlags(FUNC_NetMulticast | FUNC_NetClient);
		for (const TCHAR* Rpc : { TEXT("ServerRequestAttackPressed"), TEXT("ServerRequestAttackReleased"), TEXT("ServerStartBlock"),
			TEXT("ServerStopBlock"), TEXT("ServerRequestPushOrBash"), TEXT("ServerRequestDodgeStep") })
		{
			CheckRpcFlags(*this, Combat, Rpc, ServerReliable, NotServerRpc);
		}
		CheckRpcFlags(*this, Combat, TEXT("MulticastPlayCombatImpactFX"), EFunctionFlags(FUNC_Net | FUNC_NetMulticast),
			EFunctionFlags(FUNC_NetServer | FUNC_NetClient | FUNC_NetReliable));
	}

	// 3. Wire format: quantization round-trip, size cap, dodge direction sanitizing.
	{
		FAshenImpactCue Cue;
		Cue.SoundEvent = EAshenCombatSoundEvent::HitFleshHeavy;
		Cue.Location = FVector(1234.4f, -987.6f, 321.2f);
		Cue.SprayDirection = FVector(0.3f, 0.9f, 0.1f).GetSafeNormal();
		Cue.SparkNormal = FVector(-0.7f, 0.1f, 0.7f).GetSafeNormal();
		Cue.RandomSeed = 424242;
		Cue.bIsHeavy = true;
		Cue.bIsLethal = true;
		Cue.DamageAmount = 61.f;
		Cue.IntensityScale = 1.04f;

		FAshenImpactCueNet Net = FAshenImpactCueNet::FromCue(Cue);
		FBitWriter Writer(1024, true);
		bool bOk = true;
		Net.Location.NetSerialize(Writer, nullptr, bOk);
		Net.SprayDirection.NetSerialize(Writer, nullptr, bOk);
		Net.SparkNormal.NetSerialize(Writer, nullptr, bOk);
		Writer << Net.RandomSeed;
		Writer << Net.SoundEvent;
		Writer << Net.Flags;
		Writer << Net.IntensityQ;
		Writer << Net.DamageQ;
		TestTrue(TEXT("Impact cue serializes"), bOk && !Writer.IsError());
		TestTrue(FString::Printf(TEXT("Impact cue wire size <= 32 bytes (%d bits)"), static_cast<int32>(Writer.GetNumBits())), Writer.GetNumBits() <= 256);

		FAshenImpactCueNet Back;
		FBitReader Reader(Writer.GetData(), Writer.GetNumBits());
		Back.Location.NetSerialize(Reader, nullptr, bOk);
		Back.SprayDirection.NetSerialize(Reader, nullptr, bOk);
		Back.SparkNormal.NetSerialize(Reader, nullptr, bOk);
		Reader << Back.RandomSeed;
		Reader << Back.SoundEvent;
		Reader << Back.Flags;
		Reader << Back.IntensityQ;
		Reader << Back.DamageQ;
		const FAshenImpactCue Out = Back.ToCue();
		TestTrue(TEXT("Cue location survives quantization within 1 cm"), FVector::Dist(Out.Location, Cue.Location) <= 1.0f);
		TestTrue(TEXT("Cue spray direction survives quantization"), FVector::DotProduct(Out.SprayDirection, Cue.SprayDirection) > 0.999f);
		TestTrue(TEXT("Cue spark normal survives quantization"), FVector::DotProduct(Out.SparkNormal, Cue.SparkNormal) > 0.999f);
		TestEqual(TEXT("Cue seed is carried verbatim"), Out.RandomSeed, 424242);
		TestEqual(TEXT("Cue sound event is carried"), Out.SoundEvent, EAshenCombatSoundEvent::HitFleshHeavy);
		TestTrue(TEXT("Cue flags carried (heavy+lethal set, others clear)"),
			Out.bIsHeavy && Out.bIsLethal && !Out.bIsGuardBreak && !Out.bIsPostureBreak && !Out.bIsParry && !Out.bIsBlocked);
		TestTrue(TEXT("Cue damage / intensity quantize to 1 unit / 0.01"),
			FMath::IsNearlyEqual(Out.DamageAmount, 61.f, 0.5f) && FMath::IsNearlyEqual(Out.IntensityScale, 1.04f, 0.006f));

		TestTrue(TEXT("Dodge sanitizer rejects NaN"), UAshenCombatComponent::SanitizeDodgeDirection(FVector(NAN, 1.f, 0.f)).IsZero());
		TestTrue(TEXT("Dodge sanitizer rejects pure-vertical"), UAshenCombatComponent::SanitizeDodgeDirection(FVector(0.f, 0.f, 9.f)).IsZero());
		const FVector Flat = UAshenCombatComponent::SanitizeDodgeDirection(FVector(300.f, 400.f, 99.f));
		TestTrue(TEXT("Dodge sanitizer flattens Z and normalizes (3,4,99)->(0.6,0.8,0)"),
			FMath::IsNearlyEqual(Flat.X, 0.6f, 1e-4f) && FMath::IsNearlyEqual(Flat.Y, 0.8f, 1e-4f) && Flat.Z == 0.f);
	}

	// 4. Behaviour in a Standalone world (authority == local): RPC thunks run once, locally, with zero added latency.
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		return false;
	}
	SpawnFloor(World);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenCharacter* Knight = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
	AAshenEnemyCharacter* Enemy = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), FVector(125.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f), Params);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	if (!Knight || !Enemy)
	{
		AddError(TEXT("Knight/Enemy failed to spawn"));
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}
	WorldWrapper.TickTestWorld(0.1f); // settle on the floor
	TestTrue(TEXT("Test world is Standalone (authority is local)"), World->GetNetMode() == NM_Standalone && Knight->HasAuthority());

	UAshenCombatComponent* KnightCombat = Knight->GetCombatComponent();
	UAshenCombatComponent* EnemyCombat = Enemy->GetCombatComponent();
	TestTrue(TEXT("Combat components exist"), KnightCombat && EnemyCombat && KnightCombat->GetEquippedWeapon());
	if (!KnightCombat || !EnemyCombat || !KnightCombat->GetEquippedWeapon())
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}
	Enemy->ApplyEnemyRole(EAshenEnemyRole::RivalSwordsman, 0, false);
	if (AAshenAIController* AI = Cast<AAshenAIController>(Enemy->GetController()))
	{
		if (AI->GetBrainComponent())
		{
			AI->GetBrainComponent()->PauseLogic(TEXT("Net contract determinism"));
		}
	}

	// 4a. Server RPC thunks execute exactly once (Standalone == ListenServer host: authority runs the implementation directly).
	{
		const int32 Before = KnightCombat->GetTelemetry().AttacksStarted;
		KnightCombat->ServerRequestAttackPressed();
		TestEqual(TEXT("ServerRequestAttackPressed starts exactly one swing"), KnightCombat->GetTelemetry().AttacksStarted, Before + 1);
		TestEqual(TEXT("Replicated attack state published Windup for the swing"), KnightCombat->GetReplicatedAttackState().Phase, EAshenCombatPhase::Windup);
		KnightCombat->ServerRequestAttackReleased();
		KnightCombat->ResetCombatState();

		KnightCombat->ServerStartBlock();
		TestTrue(TEXT("ServerStartBlock enters Blocking"), KnightCombat->IsBlocking());
		KnightCombat->ServerStopBlock();
		TestFalse(TEXT("ServerStopBlock leaves Blocking"), KnightCombat->IsBlocking());

		KnightCombat->ResetCombatState();
		const int32 PushBefore = KnightCombat->GetTelemetry().AttacksStarted;
		KnightCombat->ServerRequestPushOrBash();
		TestEqual(TEXT("ServerRequestPushOrBash starts exactly one push"), KnightCombat->GetTelemetry().AttacksStarted, PushBefore + 1);
		KnightCombat->ResetCombatState();

		const float StaminaBefore = Knight->GetAttributeSet()->GetStamina();
		KnightCombat->ServerRequestDodgeStep(FVector_NetQuantizeNormal(0.f, 1.f, 0.6f));
		WorldWrapper.TickTestWorld(0.016f); // LaunchCharacter applies on the next CMC tick
		const FVector Vel = Knight->GetCharacterMovement()->Velocity;
		TestTrue(FString::Printf(TEXT("ServerRequestDodgeStep launches along the flattened +Y dir (vel=%s)"), *Vel.ToCompactString()), Vel.Y > 400.f && FMath::Abs(Vel.X) < 50.f);
		TestTrue(TEXT("Dodge spent stamina exactly once"), FMath::IsNearlyEqual(StaminaBefore - Knight->GetAttributeSet()->GetStamina(), 14.f, 0.5f));
		KnightCombat->ResetCombatState();
	}

	// 4b. Impact cue multicast plays locally exactly once (no double play on the host), same as one direct subsystem call.
	{
		UAshenAudioSubsystem* AudioSub = World->GetSubsystem<UAshenAudioSubsystem>();
		TestNotNull(TEXT("Audio subsystem exists"), AudioSub);
		if (AudioSub)
		{
			// VFX playback is not measurable here (the VFX subsystem records nothing under -NullRHI); audio telemetry is.
			AudioSub->SetTelemetryRecordingEnabled(true);
			FAshenImpactCue Cue;
			Cue.SoundEvent = EAshenCombatSoundEvent::HitFlesh;
			Cue.Location = FVector(60.f, 0.f, 120.f);
			Cue.RandomSeed = 77;

			AudioSub->ResetTelemetryLog();
			AudioSub->PlayImpactCue(KnightCombat->GetEquippedWeapon(), Cue);
			const int32 DirectAudio = AudioSub->GetTelemetryLog().Num();
			TestTrue(FString::Printf(TEXT("Direct cue produced audio telemetry (%d) so the comparison can fail"), DirectAudio), DirectAudio > 0);

			AudioSub->ResetTelemetryLog();
			KnightCombat->MulticastPlayCombatImpactFX(FAshenImpactCueNet::FromCue(Cue));
			TestEqual(TEXT("Multicast cue plays audio exactly once locally"), AudioSub->GetTelemetryLog().Num(), DirectAudio);
			AudioSub->SetTelemetryRecordingEnabled(false);
		}
	}

	// 4c. Non-authority guard: a SimulatedProxy attacker traces/damages nothing; its input is inert; ReceiveMeleeHit is inert.
	{
		Enemy->GetCombatComponent()->CombatTargetActor = Knight;
		auto RunSwing = [&](bool bAuthority, bool& bOutSawActive) -> float
		{
			KnightCombat->ResetCombatState();
			EnemyCombat->ResetCombatState();
			Enemy->SetActorLocation(FVector(125.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
			Enemy->SetActorRotation(FRotator(0.f, 180.f, 0.f));
			WorldWrapper.TickTestWorld(0.05f);
			const float StartHp = Knight->GetAttributeSet()->GetHealth();
			EnemyCombat->RequestAttackVector(EAshenAttackVector::SlashRight);
			TestEqual(TEXT("Swing started under authority"), EnemyCombat->GetPhase(), EAshenCombatPhase::Windup);
			Enemy->SetRole(bAuthority ? ROLE_Authority : ROLE_SimulatedProxy);
			bOutSawActive = false;
			for (int32 i = 0; i < 60; ++i)
			{
				WorldWrapper.TickTestWorld(0.02f);
				bOutSawActive |= (EnemyCombat->GetPhase() == EAshenCombatPhase::Active);
			}
			Enemy->SetRole(ROLE_Authority);
			return StartHp - Knight->GetAttributeSet()->GetHealth();
		};

		bool bProxyActive = false;
		const float ProxyDamage = RunSwing(false, bProxyActive);
		TestTrue(TEXT("Simulated-proxy swing still advanced through Active (the sweep path was reachable)"), bProxyActive);
		TestTrue(FString::Printf(TEXT("Simulated-proxy swing dealt no damage (%.1f)"), ProxyDamage), ProxyDamage <= KINDA_SMALL_NUMBER);

		bool bAuthActive = false;
		const float AuthDamage = RunSwing(true, bAuthActive);
		TestTrue(FString::Printf(TEXT("Positive control: the same swing under authority damages the knight (%.1f)"), AuthDamage), bAuthActive && AuthDamage > 10.f);

		// Input + direct hit resolution on a non-authority owner.
		KnightCombat->ResetCombatState();
		Knight->SetRole(ROLE_SimulatedProxy);
		const int32 Started = KnightCombat->GetTelemetry().AttacksStarted;
		KnightCombat->RequestAttackPressed();
		KnightCombat->StartBlock();
		KnightCombat->RequestPushOrBash();
		// A pawn counts as locally controlled in Standalone, so the dodge may be forwarded (absorbed: no NetDriver) but must never run here.
		const float StaminaPre = Knight->GetAttributeSet()->GetStamina();
		KnightCombat->RequestDodgeStep(FVector::RightVector);
		WorldWrapper.TickTestWorld(0.016f);
		TestEqual(TEXT("Non-authority dodge spends no stamina locally"), Knight->GetAttributeSet()->GetStamina(), StaminaPre);
		TestTrue(TEXT("Non-authority dodge does not launch the pawn locally"), FMath::Abs(Knight->GetCharacterMovement()->Velocity.Y) < 50.f);
		TestEqual(TEXT("Non-authority input starts no swing"), KnightCombat->GetTelemetry().AttacksStarted, Started);
		TestEqual(TEXT("Non-authority input leaves the phase Idle"), KnightCombat->GetPhase(), EAshenCombatPhase::Idle);

		AddExpectedMessage(TEXT("ReceiveMeleeHit ignored on non-authority"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		FAshenMeleeHitInfo Hit;
		Hit.Attacker = Enemy;
		Hit.AttackerCombat = EnemyCombat;
		Hit.AttackVector = EAshenAttackVector::SlashRight;
		Hit.BaseDamage = 40.f;
		Hit.PostureDamage = 30.f;
		const float HpBefore = Knight->GetAttributeSet()->GetHealth();
		const EAshenHitOutcome Outcome = KnightCombat->ReceiveMeleeHit(Hit);
		TestEqual(TEXT("ReceiveMeleeHit on a non-authority combatant is inert"), Outcome, EAshenHitOutcome::CleanHit);
		TestEqual(TEXT("ReceiveMeleeHit on a non-authority combatant leaves health untouched"), Knight->GetAttributeSet()->GetHealth(), HpBefore);
		Knight->SetRole(ROLE_Authority);
	}

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS

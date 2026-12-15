// Copyright Ashen Spire. All Rights Reserved.

#include "AshenEnemyAudioComponent.h"
#include "AshenAudioSubsystem.h"
#include "AshenCombatModule.h"
#include "AshenEnemyCharacter.h"
#include "AshenEnemyVisualProfile.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"

namespace
{
	constexpr int32 NumVocalKinds = static_cast<int32>(EAshenCreatureVocal::Chatter) + 1;
	const FName HurtGroup(TEXT("Creature.Vocal.Hurt"));
	const FName ChatterGroup(TEXT("Creature.Vocal.Chatter"));
	const FName PackVocalGroup(TEXT("Creature.Vocal.Pack"));
	const FName StepGroup(TEXT("Creature.Step"));
	const FName GearRattleGroup(TEXT("Creature.GearRattle"));

	bool UsesPackVocalSlot(EAshenCreatureVocal Kind)
	{
		return Kind == EAshenCreatureVocal::Windup || Kind == EAshenCreatureVocal::Attack || Kind == EAshenCreatureVocal::Chatter;
	}

	void LoadList(const TArray<TSoftObjectPtr<USoundBase>>& In, TArray<TObjectPtr<USoundBase>>& Out, const TCHAR* Label, const AActor* Owner)
	{
		Out.Reset();
		for (const TSoftObjectPtr<USoundBase>& Ptr : In)
		{
			if (Ptr.IsNull())
			{
				continue;
			}
			if (USoundBase* Sound = Ptr.LoadSynchronous())
			{
				Out.Add(Sound);
			}
			else
			{
				UE_LOG(LogAshenCombat, Error, TEXT("UAshenEnemyAudioComponent(%s): %s sound '%s' failed to load (Rule 6)."),
					*GetNameSafe(Owner), Label, *Ptr.ToString());
			}
		}
	}
}

UAshenEnemyAudioComponent::UAshenEnemyAudioComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	SetIsReplicatedByDefault(true);
	LastVocalIndex.Init(INDEX_NONE, NumVocalKinds);
}

AAshenEnemyCharacter* UAshenEnemyAudioComponent::GetEnemyOwner() const
{
	return Cast<AAshenEnemyCharacter>(GetOwner());
}

const TCHAR* UAshenEnemyAudioComponent::VocalLabel(EAshenCreatureVocal Kind)
{
	switch (Kind)
	{
	case EAshenCreatureVocal::Attack:  return TEXT("Creature.Vocal.Attack");
	case EAshenCreatureVocal::Windup:  return TEXT("Creature.Vocal.Windup");
	case EAshenCreatureVocal::Hurt:    return TEXT("Creature.Vocal.Hurt");
	case EAshenCreatureVocal::Death:   return TEXT("Creature.Vocal.Death");
	case EAshenCreatureVocal::Chatter: return TEXT("Creature.Vocal.Chatter");
	default:                           return TEXT("Creature.Vocal");
	}
}

void UAshenEnemyAudioComponent::Configure(const FAshenCreatureSoundSet* Set)
{
	const AActor* Owner = GetOwner();
	if (!Set)
	{
		for (TArray<TObjectPtr<USoundBase>>* L : { &AttackVocals, &WindupVocals, &HurtVocals, &DeathVocals, &ChatterVocals, &Footsteps, &GearRattle })
		{
			L->Reset();
		}
		return;
	}
	LoadList(Set->AttackVocals, AttackVocals, TEXT("AttackVocals"), Owner);
	LoadList(Set->WindupVocals, WindupVocals, TEXT("WindupVocals"), Owner);
	LoadList(Set->HurtVocals, HurtVocals, TEXT("HurtVocals"), Owner);
	LoadList(Set->DeathVocals, DeathVocals, TEXT("DeathVocals"), Owner);
	LoadList(Set->ChatterVocals, ChatterVocals, TEXT("ChatterVocals"), Owner);
	LoadList(Set->Footsteps, Footsteps, TEXT("Footsteps"), Owner);
	LoadList(Set->GearRattle, GearRattle, TEXT("GearRattle"), Owner);
	GearRattleVolume = Set->GearRattleVolume;
	GearRattlePackGapSec = FMath::Max(0.f, Set->GearRattlePackGapSec);
	GearRattleFalloffCm = FMath::Max(0.f, Set->GearRattleFalloffCm);
	StrideCm = FMath::Max(20.f, Set->StrideCm);
	FootstepVolume = Set->FootstepVolume;
	VocalVolume = Set->VocalVolume;
	VocalPitchMin = Set->VocalPitchMin;
	VocalPitchMax = Set->VocalPitchMax;
	HurtCooldownSec = Set->HurtCooldownSec;
	HurtPackGapSec = Set->HurtPackGapSec;
	ChatterIntervalMinSec = FMath::Max(0.5f, Set->ChatterIntervalMinSec);
	ChatterIntervalMaxSec = FMath::Max(ChatterIntervalMinSec, Set->ChatterIntervalMaxSec);
	ChatterPackGapSec = Set->ChatterPackGapSec;
	PackVocalGapSec = FMath::Max(0.f, Set->PackVocalGapSec);
	AttackVocalChance = FMath::Clamp(Set->AttackVocalChance, 0.f, 1.f);
	WindupVocalChance = FMath::Clamp(Set->WindupVocalChance, 0.f, 1.f);
	VocalFalloffCm = FMath::Max(0.f, Set->VocalFalloffCm);
	StepPackGapSec = FMath::Max(0.f, Set->StepPackGapSec);
	LastWindupVocalSeed = INDEX_NONE;
	Stream.Initialize(static_cast<int32>(GetTypeHash(GetNameSafe(Owner))));
	ChatterCountdownSec = Stream.FRandRange(ChatterIntervalMinSec * 0.5f, ChatterIntervalMaxSec);
	bDeathVocalPlayed = false;
}

bool UAshenEnemyAudioComponent::RollSwingVocal(EAshenCreatureVocal Kind, int32 SwingSeed, int32 CreatureSeed, float Chance)
{
	if (Chance >= 1.f)
	{
		return true;
	}
	if (Chance <= 0.f)
	{
		return false;
	}
	const uint32 H = HashCombine(HashCombine(GetTypeHash(SwingSeed), GetTypeHash(CreatureSeed)), GetTypeHash(static_cast<int32>(Kind) + 0x5A17));
	FRandomStream Roll(static_cast<int32>(H));
	return Roll.FRand() < Chance;
}

bool UAshenEnemyAudioComponent::HasVocals() const
{
	return AttackVocals.Num() + WindupVocals.Num() + HurtVocals.Num() + DeathVocals.Num() + ChatterVocals.Num() > 0;
}

void UAshenEnemyAudioComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UAshenEnemyAudioComponent, VocalSeed, COND_InitialOnly);
}

void UAshenEnemyAudioComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		VocalSeed = static_cast<int32>(HashCombine(GetTypeHash(GetNameSafe(GetOwner())), GetTypeHash(GetOwner()->GetActorLocation())));
	}
	if (AAshenEnemyCharacter* E = GetEnemyOwner())
	{
		if (UAshenCombatComponent* Combat = E->GetCombatComponent())
		{
			Combat->OnCombatPhaseChanged.AddUObject(this, &UAshenEnemyAudioComponent::HandlePhaseChanged);
			Combat->OnReceivedHit.AddUObject(this, &UAshenEnemyAudioComponent::HandleReceivedHit);
		}
	}
}

TArray<TObjectPtr<USoundBase>>* UAshenEnemyAudioComponent::VocalList(EAshenCreatureVocal Kind)
{
	switch (Kind)
	{
	case EAshenCreatureVocal::Attack:  return &AttackVocals;
	case EAshenCreatureVocal::Windup:  return &WindupVocals;
	case EAshenCreatureVocal::Hurt:    return &HurtVocals;
	case EAshenCreatureVocal::Death:   return &DeathVocals;
	case EAshenCreatureVocal::Chatter: return &ChatterVocals;
	default:                           return nullptr;
	}
}

void UAshenEnemyAudioComponent::HandlePhaseChanged(EAshenCombatPhase NewPhase, EAshenAttackVector AttackVector)
{
	const AAshenEnemyCharacter* E = GetEnemyOwner();
	if (!E || E->IsDefeated())
	{
		return;
	}
	// Seeded from the replicated swing index so every machine picks the same take for the same swing.
	const UAshenCombatComponent* Combat = E->GetCombatComponent();
	const int32 Seed = 1 + (Combat ? static_cast<int32>(Combat->GetReplicatedAttackSwingIndex()) : 0);
	if (NewPhase == EAshenCombatPhase::Windup)
	{
		PlayGearRattle();
		if (RollSwingVocal(EAshenCreatureVocal::Windup, Seed, VocalSeed, WindupVocalChance) && PlayVocalLocal(EAshenCreatureVocal::Windup, Seed))
		{
			LastWindupVocalSeed = Seed;
		}
	}
	else if (NewPhase == EAshenCombatPhase::Active)
	{
		// One vocal per swing: the Attack bark is skipped when this creature's Windup hiss played for the same swing.
		if (Seed != LastWindupVocalSeed && RollSwingVocal(EAshenCreatureVocal::Attack, Seed, VocalSeed, AttackVocalChance))
		{
			PlayVocalLocal(EAshenCreatureVocal::Attack, Seed);
		}
	}
}

void UAshenEnemyAudioComponent::HandleReceivedHit(const FAshenMeleeHitInfo& HitInfo, EAshenHitOutcome Outcome)
{
	AActor* Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority())
	{
		return;
	}
	const int32 Seed = 1 + static_cast<int32>(Stream.RandHelper(1 << 20));
	if (Outcome == EAshenHitOutcome::LethalHit)
	{
		if (!bDeathVocalPlayed && DeathVocals.Num() > 0)
		{
			bDeathVocalPlayed = true;
			MulticastPlayVocal(EAshenCreatureVocal::Death, Seed);
		}
		return;
	}
	if (Outcome != EAshenHitOutcome::CleanHit && Outcome != EAshenHitOutcome::RiposteHit)
	{
		return;
	}
	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	if (HurtVocals.Num() == 0 || Now - LastHurtTimeSec < HurtCooldownSec)
	{
		return;
	}
	UAshenAudioSubsystem* Audio = World ? World->GetSubsystem<UAshenAudioSubsystem>() : nullptr;
	if (Audio && Audio->TryClaimGroupSlot(HurtGroup, HurtPackGapSec))
	{
		LastHurtTimeSec = Now;
		MulticastPlayVocal(EAshenCreatureVocal::Hurt, Seed);
	}
}

void UAshenEnemyAudioComponent::MulticastPlayVocal_Implementation(EAshenCreatureVocal Kind, int32 Seed)
{
	PlayVocalLocal(Kind, Seed);
}

bool UAshenEnemyAudioComponent::PlayVocalLocal(EAshenCreatureVocal Kind, int32 Seed)
{
	AAshenEnemyCharacter* E = GetEnemyOwner();
	UWorld* World = GetWorld();
	TArray<TObjectPtr<USoundBase>>* List = VocalList(Kind);
	if (!E || !World || !List || List->Num() == 0 || World->GetNetMode() == NM_DedicatedServer)
	{
		return false;
	}
	if (E->IsDefeated() && Kind != EAshenCreatureVocal::Death)
	{
		return false;
	}
	UAshenAudioSubsystem* Audio = World->GetSubsystem<UAshenAudioSubsystem>();
	if (!Audio)
	{
		return false;
	}
	// Cosmetic pack limiter, claimed on each machine that plays the sound (Windup/Attack/Chatter share it; Hurt/Death exempt).
	if (PackVocalGapSec > 0.f && UsesPackVocalSlot(Kind) && !Audio->TryClaimGroupSlot(PackVocalGroup, PackVocalGapSec))
	{
		return false;
	}
	const int32 KindIdx = static_cast<int32>(Kind);
	FRandomStream PickStream(Seed);
	const int32 Pick = UAshenAudioSubsystem::PickNoRepeat(List->Num(), LastVocalIndex[KindIdx], PickStream);
	LastVocalIndex[KindIdx] = Pick;
	const float Volume = VocalVolume * (Kind == EAshenCreatureVocal::Chatter ? 0.7f : 1.f);
	return Audio->PlayLabeledSound((*List)[Pick], E->GetActorLocation() + FVector(0.f, 0.f, 40.f), VocalLabel(Kind), Volume,
		VocalPitchMin, VocalPitchMax, Seed, E, VocalFalloffCm);
}

void UAshenEnemyAudioComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	TickFootsteps(DeltaTime);
	TickChatter(DeltaTime);
}

void UAshenEnemyAudioComponent::PlayGearRattle()
{
	AAshenEnemyCharacter* E = GetEnemyOwner();
	UWorld* World = GetWorld();
	if (GearRattle.Num() == 0 || !E || !World || E->IsDefeated() || World->GetNetMode() == NM_DedicatedServer)
	{
		return;  // empty set = silent, by design (no log)
	}
	UAshenAudioSubsystem* Audio = World->GetSubsystem<UAshenAudioSubsystem>();
	if (Audio && (GearRattlePackGapSec <= 0.f || Audio->TryClaimGroupSlot(GearRattleGroup, GearRattlePackGapSec)))
	{
		LastGearRattleIndex = UAshenAudioSubsystem::PickNoRepeat(GearRattle.Num(), LastGearRattleIndex, Stream);
		Audio->PlayLabeledSound(GearRattle[LastGearRattleIndex], E->GetActorLocation() + FVector(0.f, 0.f, 20.f), TEXT("Creature.GearRattle"),
			GearRattleVolume, 0.95f, 1.05f, 0, nullptr, GearRattleFalloffCm);
	}
}

void UAshenEnemyAudioComponent::TickFootsteps(float DeltaTime)
{
	AAshenEnemyCharacter* E = GetEnemyOwner();
	UWorld* World = GetWorld();
	if (!E || !World || Footsteps.Num() == 0 || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const UCharacterMovementComponent* Move = E->GetCharacterMovement();
	if (E->IsDefeated() || E->IsKnockedDown() || !Move || !Move->IsMovingOnGround())
	{
		StrideAccumCm = 0.f;
		return;
	}
	const float Speed2D = E->GetVelocity().Size2D();
	if (Speed2D < 25.f)
	{
		StrideAccumCm = FMath::Min(StrideAccumCm, StrideCm * 0.5f);  // first step lands half a stride after starting to move
		return;
	}
	StrideAccumCm += Speed2D * DeltaTime;
	if (StrideAccumCm < StrideCm)
	{
		return;
	}
	StrideAccumCm = FMath::Fmod(StrideAccumCm, StrideCm);
	UAshenAudioSubsystem* Audio = World->GetSubsystem<UAshenAudioSubsystem>();
	if (Audio && (StepPackGapSec <= 0.f || Audio->TryClaimGroupSlot(StepGroup, StepPackGapSec)))
	{
		PlayGearRattle();
		LastFootstepIndex = UAshenAudioSubsystem::PickNoRepeat(Footsteps.Num(), LastFootstepIndex, Stream);
		const float HalfHeight = E->GetCapsuleComponent() ? E->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 70.f;
		// Faster strides land harder: +0..20 % volume from a walk to a full sprint.
		const float Vol = FootstepVolume * FMath::GetMappedRangeValueClamped(FVector2D(150.f, 600.f), FVector2D(0.85f, 1.05f), Speed2D);
		Audio->PlayLabeledSound(Footsteps[LastFootstepIndex], E->GetActorLocation() - FVector(0.f, 0.f, HalfHeight), TEXT("Creature.Step"),
			Vol, 0.94f, 1.08f, 0, nullptr);
	}
}

void UAshenEnemyAudioComponent::TickChatter(float DeltaTime)
{
	AAshenEnemyCharacter* E = GetEnemyOwner();
	UWorld* World = GetWorld();
	if (!E || !World || !E->HasAuthority() || ChatterVocals.Num() == 0 || E->IsDefeated() || E->IsKnockedDown())
	{
		return;
	}
	const UAshenCombatComponent* Combat = E->GetCombatComponent();
	const bool bMovingOutOfAttack = Combat && Combat->GetPhase() == EAshenCombatPhase::Idle && E->GetVelocity().Size2D() > 60.f;
	if (!bMovingOutOfAttack)
	{
		return;
	}
	ChatterCountdownSec -= DeltaTime;
	if (ChatterCountdownSec > 0.f)
	{
		return;
	}
	UAshenAudioSubsystem* Audio = World->GetSubsystem<UAshenAudioSubsystem>();
	// The shared pack vocal slot is claimed when the multicast plays; here the server only checks it is free.
	if (Audio && (PackVocalGapSec <= 0.f || Audio->IsGroupSlotFree(PackVocalGroup, PackVocalGapSec))
		&& Audio->TryClaimGroupSlot(ChatterGroup, ChatterPackGapSec))
	{
		MulticastPlayVocal(EAshenCreatureVocal::Chatter, 1 + static_cast<int32>(Stream.RandHelper(1 << 20)));
		ChatterCountdownSec = Stream.FRandRange(ChatterIntervalMinSec, ChatterIntervalMaxSec);
	}
	else
	{
		ChatterCountdownSec = Stream.FRandRange(0.4f, 1.2f);  // pack slot taken: try again shortly
	}
}

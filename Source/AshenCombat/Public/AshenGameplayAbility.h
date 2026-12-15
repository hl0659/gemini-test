// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "AshenSkillDataAsset.h"
#include "AshenGameplayAbility.generated.h"

class AAshenCharacter;
class AAshenFireballProjectile;
class UAshenAttributeSet;
class UAshenCombatComponent;
class UAshenSkillComponent;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * Base GAS GameplayAbility for all Ashen Spire active skills.
 * Integrates directly with UAshenSkillDataAsset, UAshenAttributeSet (Stamina/Mana),
 * native GAS duration GameplayEffects for cooldowns, and deterministic SkillComponent ticking.
 */
UCLASS(Abstract)
class ASHENCOMBAT_API UAshenGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UAshenGameplayAbility();

	/** Returns the UAshenSkillDataAsset bound via Spec.SourceObject. */
	const UAshenSkillDataAsset* GetSkillData() const;

	/** Returns the slot this ability instance is bound to. */
	EAshenSkillSlot GetAssignedSlot() const;

	/** Deterministic per-frame tick invoked by UAshenSkillComponent while this ability is active. */
	virtual void TickSkill(float DeltaTime) {}

	/** Query hooks for HUD & FP Viewmodel kinesthetics. */
	virtual bool IsChargingSkill() const { return false; }
	virtual float GetChargeAlpha() const { return 0.f; }
	virtual bool IsInActiveDuration() const { return false; }
	virtual float GetActiveDurationRemaining() const { return 0.f; }
	virtual float GetActiveDurationTotal() const { return 0.f; }

	// --- GAS Overrides ---
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual bool CheckCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void ApplyCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const override;
	virtual bool CheckCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void ApplyCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	AAshenCharacter* GetAshenCharacter() const;
	UAshenAttributeSet* GetAshenAttributes() const;
	UAshenCombatComponent* GetAshenCombatComponent() const;
	UAshenSkillComponent* GetAshenSkillComponent() const;
	FGameplayTag ResolveCooldownTag() const;

	/** Cancels current melee windup/recovery/block cleanly so active skills feel responsive mid-combo. */
	void InterruptMeleeForSkill() const;

	/** Plays a functional skill sound safely (guarded against headless commandlets/tests). */
	void PlaySkillSFX(const TSoftObjectPtr<USoundBase>& SoundPtr, float Volume = 0.85f, float PitchMin = 0.94f, float PitchMax = 1.06f) const;
};

/**
 * [Q] Base warrior skill: KICK. A posture-breaking boot to the chest that works with any one-handed weapon.
 * Instant: it starts the combat component's Kick attack (KickProfile), which owns timing, stamina and hit logic.
 */
UCLASS()
class ASHENCOMBAT_API UAshenGA_Kick : public UAshenGameplayAbility
{
	GENERATED_BODY()

public:
	UAshenGA_Kick();

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual bool CheckCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
};

/**
 * [E] Base warrior skill: BATTLE SURGE (docs/DECISIONS.md).
 * Clean melee hits, blocks, and parries fill a server-authoritative meter on UAshenCombatComponent;
 * spending a full meter grants faster melee attacks and no flinching for EffectDuration seconds.
 */
UCLASS()
class ASHENCOMBAT_API UAshenGA_BattleSurge : public UAshenGameplayAbility
{
	GENERATED_BODY()

public:
	UAshenGA_BattleSurge();

	virtual bool CheckCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void ApplyCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
};

/**
 * [E] Knight Main Skill 2 (Draft): DEVASTATING OVERHEAD STRIKE.
 * Heavy telegraphed overhead execution cleave that breaks guard, pierces armor,
 * and shatters enemy posture in a front cleave corridor.
 */
UCLASS()
class ASHENCOMBAT_API UAshenGA_OverheadStrike : public UAshenGameplayAbility
{
	GENERATED_BODY()

public:
	UAshenGA_OverheadStrike();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void TickSkill(float DeltaTime) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	virtual bool IsInActiveDuration() const override { return bActive; }
	virtual float GetActiveDurationRemaining() const override { return FMath::Max(0.f, TotalDuration - Elapsed); }
	virtual float GetActiveDurationTotal() const override { return TotalDuration; }

	float GetOverheadPhaseNormalized() const;
	bool IsInWindupPhase() const { return bActive && !bHasStruck; }

protected:
	void ExecuteOverheadCleave();

	bool bActive = false;
	bool bHasStruck = false;
	float Elapsed = 0.f;
	float WindupDur = 0.34f;
	float ActiveDur = 0.16f;
	float RecoveryDur = 0.24f;
	float TotalDuration = 0.74f;
};

/**
 * [R] Elementalist Subclass Skill (Draft): SWORD-POINT FIREBALL.
 * Points the sword straight forward while flames gather up the blade into a concentrated
 * orb at the tip (~0.34s weighty windup), then fires a glowing AoE fireball projectile!
 */
UCLASS()
class ASHENCOMBAT_API UAshenGA_Fireball : public UAshenGameplayAbility
{
	GENERATED_BODY()

public:
	UAshenGA_Fireball();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void TickSkill(float DeltaTime) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	virtual bool IsInActiveDuration() const override { return bActive; }
	virtual float GetActiveDurationRemaining() const override { return FMath::Max(0.f, TotalDuration - Elapsed); }
	virtual float GetActiveDurationTotal() const override { return TotalDuration; }

	bool IsGatheringFlame() const { return bActive && !bHasFired; }
	float GetGatherAlpha() const { return WindupDur > KINDA_SMALL_NUMBER ? FMath::Clamp(Elapsed / WindupDur, 0.f, 1.f) : 1.f; }

protected:
	void FireProjectileFromSwordTip();
	/** Cosmetic, local player only: NS_Ashen_Fireball_CastFlash on the 1P camera, CastFlashGatherSeconds before release. */
	void SpawnCastFlash();

	bool bActive = false;
	bool bHasFired = false;
	bool bCastFlashSpawned = false;
	float Elapsed = 0.f;
	float WindupDur = 0.34f;
	float RecoveryDur = 0.20f;
	float TotalDuration = 0.54f;
};

/**
 * [F] Knight + Elementalist Combo Skill (Draft): FROST AURA.
 * Envelops the Knight in a pulsing glacial ring (6.0s): deals periodic frost damage &
 * posture chill, inflicts Combat.State.Chilled (40% move slow, 25% swing slow) on nearby
 * enemies, and grants Skill.Buff.FrostAura (25% incoming damage reduction).
 */
UCLASS()
class ASHENCOMBAT_API UAshenGA_FrostAura : public UAshenGameplayAbility
{
	GENERATED_BODY()

public:
	UAshenGA_FrostAura();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void TickSkill(float DeltaTime) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	virtual bool IsInActiveDuration() const override { return bAuraActive; }
	virtual float GetActiveDurationRemaining() const override { return FMath::Max(0.f, AuraDuration - AuraElapsed); }
	virtual float GetActiveDurationTotal() const override { return AuraDuration; }

protected:
	void TriggerFrostPulse();

	bool bAuraActive = false;
	float AuraElapsed = 0.f;
	float AuraDuration = 6.0f;
	float PulseInterval = 0.75f;
	float PulseAccumulator = 0.f;
	float AuraRadius = 340.f;
};

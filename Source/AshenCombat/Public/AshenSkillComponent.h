// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayAbilitySpecHandle.h"
#include "AshenSkillDataAsset.h"
#include "AshenSkillComponent.generated.h"

class UAbilitySystemComponent;
class UAshenAttributeSet;
class UAshenCombatComponent;
class UAshenGameplayAbility;

/**
 * Compact HUD snapshot for a single active skill slot (Q / E / R / F).
 */
USTRUCT(BlueprintType)
struct FAshenSkillSlotHUDState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	EAshenSkillSlot Slot = EAshenSkillSlot::MainSkill1;

	UPROPERTY(BlueprintReadOnly)
	bool bHasSkill = false;

	UPROPERTY(BlueprintReadOnly)
	FString KeyLabel;

	UPROPERTY(BlueprintReadOnly)
	FString RoleLabel;

	UPROPERTY(BlueprintReadOnly)
	FString SkillName;

	UPROPERTY(BlueprintReadOnly)
	FLinearColor AccentColor = FLinearColor::White;

	UPROPERTY(BlueprintReadOnly)
	EAshenSkillResourceType ResourceType = EAshenSkillResourceType::Stamina;

	UPROPERTY(BlueprintReadOnly)
	float ResourceCost = 0.f;

	UPROPERTY(BlueprintReadOnly)
	bool bHasEnoughResource = true;

	UPROPERTY(BlueprintReadOnly)
	float CooldownRemaining = 0.f;

	UPROPERTY(BlueprintReadOnly)
	float CooldownTotal = 0.f;

	UPROPERTY(BlueprintReadOnly)
	bool bIsCharging = false;

	UPROPERTY(BlueprintReadOnly)
	float ChargeAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly)
	bool bIsActive = false;

	UPROPERTY(BlueprintReadOnly)
	bool bIsChannelingSpellbook = false;

	UPROPERTY(BlueprintReadOnly)
	float ActiveRemaining = 0.f;

	UPROPERTY(BlueprintReadOnly)
	float ActiveTotal = 0.f;

	UPROPERTY(BlueprintReadOnly)
	bool bUsesMeter = false;

	UPROPERTY(BlueprintReadOnly)
	float MeterAlpha = 0.f;
};

/**
 * Procedural First-Person visual pose request pushed by active skills into AAshenCharacter's
 * Viewmodel / Camera / Ember-tip / Frost-aura presentation layers.
 */
USTRUCT(BlueprintType)
struct FAshenSkillPresentationState
{
	GENERATED_BODY()

	bool bOverheadWindingUp = false;
	float OverheadAlpha = 0.f;

	bool bFireballGathering = false;
	float FireballGatherAlpha = 0.f;

	bool bFrostAuraActive = false;
	float FrostAuraRemaining = 0.f;
	float FrostAuraRadius = 340.f;
};

DECLARE_MULTICAST_DELEGATE_ThreeParams(FAshenSkillCameraImpulseEvent, float /*PitchDeg*/, float /*RollDeg*/, float /*FOVImpulse*/);

/**
 * Manages the 4-Slot GAS Active Skill Loadout (Q / E Main, R Subclass, F Combo),
 * grants/swaps GAS GameplayAbilitySpecs, routes Pressed/Released inputs for Instant
 * and Hold-to-Charge skills, and exposes clean HUD + FP presentation queries.
 */
UCLASS(ClassGroup = (AshenCombat), meta = (BlueprintSpawnableComponent))
class ASHENCOMBAT_API UAshenSkillComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshenSkillComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Initializes GAS bindings and grants the active 4-slot skill loadout. */
	void InitializeSkills(UAbilitySystemComponent* InASC, UAshenAttributeSet* InAttributes, UAshenCombatComponent* InCombat);

	/** Hot-swaps a skill into the requested slot (re-grants its GAS GameplayAbilitySpec cleanly). */
	bool EquipSkillInSlot(EAshenSkillSlot Slot, UAshenSkillDataAsset* NewSkill);

	/** Rebuilds all 4 GAS ability specs from ActiveLoadout. */
	void RefreshGrantedAbilities();

	/** Clears active cooldown effects and cancels running skills (e.g., on Duel Reset). */
	void ResetAllSkillsAndCooldowns();

	// --- Input Routing ---
	bool HandleSkillPressed(EAshenSkillSlot Slot);
	void HandleSkillReleased(EAshenSkillSlot Slot);

	// --- Unified Magic Channel-to-Cast Seam ---
	/** Enters/exits Channel-to-Cast stance for a slot equipped with a ChannelSpellbook grimoire. */
	bool EnterSpellbookChannel(EAshenSkillSlot Slot);
	void ExitSpellbookChannel();
	bool IsChannelingSpellbook() const { return bIsChannelingSpellbook; }
	EAshenSkillSlot GetChanneledSpellSlot() const { return ChanneledSpellSlot; }
	/** Routes LMB (primary) or RMB (secondary/alt) while channeling a grimoire; returns true if consumed by magic. */
	bool TryRouteChanneledCastInput(bool bPrimaryCast, bool bIsHeavyOrHeld = false);

	// --- Active Ability Registration (internal hook called by UAshenGameplayAbility) ---
	void RegisterActiveAbility(UAshenGameplayAbility* Ability);
	void UnregisterActiveAbility(UAshenGameplayAbility* Ability);
	void NotifyCameraImpulse(float PitchDeg, float RollDeg, float FOVImpulse = 0.f);
	void RecordSkillEvent(const FString& Banner);

	// --- Queries ---
	const UAshenSkillLoadoutDataAsset* GetActiveLoadout() const { return ActiveLoadout; }
	UAshenSkillLoadoutDataAsset* GetMutableLoadout() const { return ActiveLoadout; }
	UAshenSkillDataAsset* GetEquippedSkill(EAshenSkillSlot Slot) const;
	FGameplayAbilitySpecHandle GetAbilityHandle(EAshenSkillSlot Slot) const;
	FAshenSkillSlotHUDState GetSlotHUDState(EAshenSkillSlot Slot) const;
	FAshenSkillPresentationState GetPresentationState() const;

	bool IsAnyBlockingSkillActive() const;
	bool IsFrostAuraActive() const;
	float GetSlotCooldownRemaining(EAshenSkillSlot Slot, float* OutTotalDuration = nullptr) const;
	FString GetLastSkillEventText() const { return LastSkillEventText; }
	float GetLastSkillEventAge() const { return LastSkillEventAge; }

	FAshenSkillCameraImpulseEvent OnSkillCameraImpulse;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skills|Loadout")
	TObjectPtr<UAshenSkillLoadoutDataAsset> ActiveLoadout;

protected:
	void GrantSlotAbility(EAshenSkillSlot Slot, UAshenSkillDataAsset* SkillData);
	void ClearSlotAbility(EAshenSkillSlot Slot);
	void SyncBattleSurgeConfig();
	UAshenGameplayAbility* FindActiveInstanceForSlot(EAshenSkillSlot Slot) const;

	UPROPERTY()
	TObjectPtr<UAbilitySystemComponent> ASC;

	UPROPERTY()
	TObjectPtr<UAshenAttributeSet> Attributes;

	UPROPERTY()
	TObjectPtr<UAshenCombatComponent> CombatComponent;

	TMap<EAshenSkillSlot, FGameplayAbilitySpecHandle> SlotAbilityHandles;

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<UAshenGameplayAbility>> ActiveTickingAbilities;

	FString LastSkillEventText;
	float LastSkillEventAge = 99.f;

	bool bIsChannelingSpellbook = false;
	EAshenSkillSlot ChanneledSpellSlot = EAshenSkillSlot::SubclassSkill;
};

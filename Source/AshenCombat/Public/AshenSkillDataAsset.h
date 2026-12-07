// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "AshenSkillDataAsset.generated.h"

class UAshenGameplayAbility;
class USoundBase;

/**
 * 4-Slot Active Skill Loadout layout:
 * - MainSkill1 (Q) & MainSkill2 (E): Swappable active skills from the player's Main Class
 * - SubclassSkill (R): Swappable active skill from the player's equipped Subclass
 * - ComboSkill (F): Unique Main + Subclass synergy skill
 */
UENUM(BlueprintType)
enum class EAshenSkillSlot : uint8
{
	MainSkill1    UMETA(DisplayName = "Main Skill 1 (Q)"),
	MainSkill2    UMETA(DisplayName = "Main Skill 2 (E)"),
	SubclassSkill UMETA(DisplayName = "Subclass Skill (R)"),
	ComboSkill    UMETA(DisplayName = "Combo Skill (F)")
};

UENUM(BlueprintType)
enum class EAshenSkillTriggerMode : uint8
{
	Instant          UMETA(DisplayName = "Instant Cast"),
	HoldToCharge     UMETA(DisplayName = "Hold To Charge & Release"),
	ChannelSpellbook UMETA(DisplayName = "Channel Spellbook / Grimoire (LMB/RMB Cast)")
};

UENUM(BlueprintType)
enum class EAshenCasterWiring : uint8
{
	PureMartial    UMETA(DisplayName = "Pure Martial (Unwired)"),
	CasterSubclass UMETA(DisplayName = "Caster Subclass (Cracked Open)"),
	CasterMain     UMETA(DisplayName = "Caster Main (Open Channel)"),
	DualCaster     UMETA(DisplayName = "Dual Caster (Full Spellcraft)")
};

UENUM(BlueprintType)
enum class EAshenSpellEssence : uint8
{
	None      UMETA(DisplayName = "None"),
	Fire      UMETA(DisplayName = "Fire"),
	Frost     UMETA(DisplayName = "Frost"),
	Lightning UMETA(DisplayName = "Lightning"),
	Force     UMETA(DisplayName = "Force"),
	Space     UMETA(DisplayName = "Space")
};

UENUM(BlueprintType)
enum class EAshenEssenceRank : uint8
{
	RankD UMETA(DisplayName = "D-Rank"),
	RankC UMETA(DisplayName = "C-Rank"),
	RankB UMETA(DisplayName = "B-Rank"),
	RankA UMETA(DisplayName = "A-Rank"),
	RankS UMETA(DisplayName = "S-Rank (Pinnacle)")
};

UENUM(BlueprintType)
enum class EAshenSpellDeliveryShape : uint8
{
	Bolt       UMETA(DisplayName = "Bolt / Lance"),
	Orb        UMETA(DisplayName = "Orb / Projectile"),
	Aura       UMETA(DisplayName = "Aura / Ward"),
	WeaponCoat UMETA(DisplayName = "Weapon Conduit"),
	Zone       UMETA(DisplayName = "Ground Zone"),
	Mobility   UMETA(DisplayName = "Traversal / Mobility")
};

/**
 * Unified Magic & Spellcrafting data seam (docs/DECISIONS.md "Magic"; essence ranks in docs/WORLD_BIBLE.md):
 * Essences scale D -> S via teachers, guilds, and biome breakthroughs;
 * Delivery Shapes unlock via overall Spellcasting proficiency.
 */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenSpellCraftSpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Magic")
	EAshenSpellEssence PrimaryEssence = EAshenSpellEssence::None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Magic")
	EAshenEssenceRank EssenceRank = EAshenEssenceRank::RankD;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Magic")
	EAshenSpellDeliveryShape DeliveryShape = EAshenSpellDeliveryShape::Orb;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Magic")
	EAshenSpellEssence SecondaryEssence = EAshenSpellEssence::None;
};

UENUM(BlueprintType)
enum class EAshenSkillResourceType : uint8
{
	Stamina UMETA(DisplayName = "Stamina"),
	Mana    UMETA(DisplayName = "Mana"),
	None    UMETA(DisplayName = "Free")
};

/**
 * Data-driven definition for any active class, subclass, or synergy combo skill.
 * Classes own pools of UAshenSkillDataAsset choices so players can swap which
 * skills occupy Q / E / R / F at safe rest points.
 */
UCLASS(BlueprintType)
class ASHENCOMBAT_API UAshenSkillDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Identity")
	FName SkillId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Identity")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Identity")
	FString ShortHUDLabel = TEXT("SKILL");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Identity", meta = (MultiLine = true))
	FText Description;

	/** Owning class or pairing id (e.g. "Knight", "Elementalist", "Knight_Elementalist"). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Class")
	FName OwningClassId = NAME_None;

	/** Default slot this skill belongs to. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Class")
	EAshenSkillSlot PreferredSlot = EAshenSkillSlot::MainSkill1;

	/** True if this Main Class skill may be equipped into either MainSkill1 (Q) or MainSkill2 (E). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Class")
	bool bAllowInEitherMainSlot = false;

	/** Concrete GAS GameplayAbility class instantiated when this skill is equipped. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|GAS")
	TSubclassOf<UAshenGameplayAbility> AbilityClass;

	/** Unique GameplayTag identifying this skill. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|GAS")
	FGameplayTag SkillTag;

	/** Optional explicit cooldown tag; if empty, UAshenSkillComponent assigns the slot cooldown tag. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|GAS")
	FGameplayTag CooldownTag;

	// --- Activation & Cost ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Timing")
	EAshenSkillTriggerMode TriggerMode = EAshenSkillTriggerMode::Instant;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Timing", meta = (ClampMin = "0.05"))
	float MinChargeSeconds = 0.12f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Timing", meta = (ClampMin = "0.1"))
	float MaxChargeSeconds = 1.15f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Timing", meta = (ClampMin = "0.0"))
	float WindupSeconds = 0.32f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Timing", meta = (ClampMin = "0.05"))
	float ActiveSeconds = 0.22f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Timing", meta = (ClampMin = "0.0"))
	float RecoverySeconds = 0.24f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Cost", meta = (ClampMin = "0.0"))
	float CooldownSeconds = 6.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Cost")
	EAshenSkillResourceType ResourceType = EAshenSkillResourceType::Stamina;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Cost", meta = (ClampMin = "0.0"))
	float ResourceCost = 18.f;

	// --- Tunable Combat Payload ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Payload")
	float BaseDamage = 40.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Payload")
	float BasePostureDamage = 50.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Payload")
	float RangeOrRadius = 240.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Payload")
	float EffectDuration = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Payload")
	float ImpulseStrength = 480.f;

	// --- Battle Surge Meter & Buff Tuning (data-driven for Skill_Warrior_BattleSurge) ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|BattleSurge", meta = (ClampMin = "1.0"))
	float BattleSurgeMaxMeter = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|BattleSurge", meta = (ClampMin = "0.5"))
	float BattleSurgeGainPerEvent = 12.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|BattleSurge", meta = (ClampMin = "0.0"))
	float BattleSurgeSpeedBonus = 0.25f;

	// --- Unified Magic / Spellcrafting Seam ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Magic")
	bool bIsUnifiedSpell = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Magic")
	FAshenSpellCraftSpec SpellSpec;

	// --- Presentation ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Presentation")
	FLinearColor AccentColor = FLinearColor(0.88f, 0.72f, 0.36f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Audio")
	TSoftObjectPtr<USoundBase> SFX_Cast;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Audio")
	TSoftObjectPtr<USoundBase> SFX_Impact;
};

/**
 * Class + Subclass 4-slot loadout asset with swappable skill pools per slot category.
 * Supports multiple selectable skills per class/slot at safe rest points.
 */
UCLASS(BlueprintType)
class ASHENCOMBAT_API UAshenSkillLoadoutDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UAshenSkillLoadoutDataAsset();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loadout|Classes")
	FName MainClassId = TEXT("Knight");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loadout|Classes")
	FName SubclassId = TEXT("Elementalist");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loadout|Classes")
	EAshenCasterWiring CasterWiring = EAshenCasterWiring::CasterSubclass;

	// --- Selectable Skill Pools per Slot Category ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loadout|Pools")
	TArray<TObjectPtr<UAshenSkillDataAsset>> AvailableMainSkills;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loadout|Pools")
	TArray<TObjectPtr<UAshenSkillDataAsset>> AvailableSubclassSkills;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loadout|Pools")
	TArray<TObjectPtr<UAshenSkillDataAsset>> AvailableComboSkills;

	// --- Active Equipped 4-Slot Loadout ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loadout|Equipped")
	TObjectPtr<UAshenSkillDataAsset> EquippedMainSkill1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loadout|Equipped")
	TObjectPtr<UAshenSkillDataAsset> EquippedMainSkill2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loadout|Equipped")
	TObjectPtr<UAshenSkillDataAsset> EquippedSubclassSkill;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loadout|Equipped")
	TObjectPtr<UAshenSkillDataAsset> EquippedComboSkill;

	/** Populates the Stage 1 draft Knight + Elementalist test loadout & selectable pools. */
	void InitializeDefaultKnightElementalistDraft();

	UAshenSkillDataAsset* GetSkillForSlot(EAshenSkillSlot Slot) const;
	bool SetSkillForSlot(EAshenSkillSlot Slot, UAshenSkillDataAsset* SkillAsset);
	bool CanEquipSkillInSlot(EAshenSkillSlot Slot, const UAshenSkillDataAsset* SkillAsset) const;

	static FGameplayTag GetDefaultCooldownTagForSlot(EAshenSkillSlot Slot);
	static FString GetKeyLabelForSlot(EAshenSkillSlot Slot);
	static FString GetRoleLabelForSlot(EAshenSkillSlot Slot);
};

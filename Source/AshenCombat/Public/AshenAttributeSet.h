// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "AshenAttributeSet.generated.h"

#define ASHEN_ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

DECLARE_MULTICAST_DELEGATE_OneParam(FAshenAttributeEvent, AActor* /*Instigator*/);

/**
 * Core 10-Stat + Vitals/Posture GAS AttributeSet for Ashen Spire.
 * Physical: Strength, Agility, Dexterity, Vitality, Endurance
 * Mental:   Intelligence, Willpower
 * Sensory:  Sight, Hearing, Perception
 */
UCLASS()
class ASHENCOMBAT_API UAshenAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UAshenAttributeSet();

	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

	/** Initializes starting Knight baseline stats and vitals cleanly. */
	void InitializeKnightDefaults();

	/** Computes deterministic attack speed multiplier from Dexterity (baseline 10 = 1.0x). */
	float GetAttackSpeedMultiplier() const;

	/** Computes deterministic parry window bonus in seconds from Perception (baseline 10 = +0.0s). */
	float GetParryWindowBonusSeconds() const;

	/** Computes dodge-step distance multiplier from Agility (baseline 10 = 1.0x). */
	float GetDodgeDistanceMultiplier() const;

	FAshenAttributeEvent OnHealthDepleted;
	FAshenAttributeEvent OnPostureBroken;

	// --- Physical Core Attributes ---
	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Physical")
	FGameplayAttributeData Strength;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, Strength);

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Physical")
	FGameplayAttributeData Agility;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, Agility);

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Physical")
	FGameplayAttributeData Dexterity;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, Dexterity);

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Physical")
	FGameplayAttributeData Vitality;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, Vitality);

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Physical")
	FGameplayAttributeData Endurance;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, Endurance);

	// --- Mental Core Attributes ---
	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Mental")
	FGameplayAttributeData Intelligence;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, Intelligence);

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Mental")
	FGameplayAttributeData Willpower;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, Willpower);

	// --- Sensory Core Attributes ---
	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Sensory")
	FGameplayAttributeData Sight;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, Sight);

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Sensory")
	FGameplayAttributeData Hearing;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, Hearing);

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Sensory")
	FGameplayAttributeData Perception;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, Perception);

	// --- Vitals & Combat Pools ---
	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Vitals")
	FGameplayAttributeData Health;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, Health);

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Vitals")
	FGameplayAttributeData MaxHealth;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, MaxHealth);

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Vitals")
	FGameplayAttributeData HealthRegen;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, HealthRegen);

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Vitals")
	FGameplayAttributeData Stamina;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, Stamina);

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Vitals")
	FGameplayAttributeData MaxStamina;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, MaxStamina);

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Vitals")
	FGameplayAttributeData StaminaRegen;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, StaminaRegen);

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Vitals")
	FGameplayAttributeData Mana;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, Mana);

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Vitals")
	FGameplayAttributeData MaxMana;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, MaxMana);

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Vitals")
	FGameplayAttributeData ManaRegen;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, ManaRegen);

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Vitals")
	FGameplayAttributeData Posture;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, Posture);

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Vitals")
	FGameplayAttributeData MaxPosture;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, MaxPosture);

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Vitals")
	FGameplayAttributeData PostureRegen;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, PostureRegen);

	// --- Meta Damage Attributes ---
	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Meta")
	FGameplayAttributeData IncomingDamage;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, IncomingDamage);

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Meta")
	FGameplayAttributeData IncomingPostureDamage;
	ASHEN_ATTRIBUTE_ACCESSORS(UAshenAttributeSet, IncomingPostureDamage);
};

// Copyright Ashen Spire. All Rights Reserved.

#include "AshenAttributeSet.h"
#include "GameplayEffectExtension.h"

UAshenAttributeSet::UAshenAttributeSet()
{
	InitializeKnightDefaults();
}

void UAshenAttributeSet::InitializeKnightDefaults()
{
	// Starting Knight 10-Stat Profile
	InitStrength(14.f);
	InitAgility(11.f);
	InitDexterity(12.f);
	InitVitality(14.f);
	InitEndurance(14.f);

	InitIntelligence(8.f);
	InitWillpower(12.f);

	InitSight(10.f);
	InitHearing(10.f);
	InitPerception(12.f);

	// Vitals & Combat Pools
	InitMaxHealth(140.f);
	InitHealth(140.f);
	InitHealthRegen(1.5f);

	InitMaxStamina(120.f);
	InitStamina(120.f);
	InitStaminaRegen(26.f);

	InitMaxMana(60.f);
	InitMana(60.f);
	InitManaRegen(4.f);

	InitMaxPosture(100.f);
	InitPosture(100.f);
	InitPostureRegen(18.f);

	InitIncomingDamage(0.f);
	InitIncomingPostureDamage(0.f);
}

void UAshenAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);

	if (Attribute == GetHealthAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxHealth());
	}
	else if (Attribute == GetStaminaAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxStamina());
	}
	else if (Attribute == GetManaAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxMana());
	}
	else if (Attribute == GetPostureAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxPosture());
	}
}

void UAshenAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);

	AActor* InstigatorActor = Data.EffectSpec.GetContext().GetOriginalInstigator();

	if (Data.EvaluatedData.Attribute == GetIncomingDamageAttribute())
	{
		const float DamageToApply = GetIncomingDamage();
		SetIncomingDamage(0.f);

		if (DamageToApply > 0.f)
		{
			const float NewHealth = FMath::Clamp(GetHealth() - DamageToApply, 0.f, GetMaxHealth());
			SetHealth(NewHealth);
			if (NewHealth <= 0.f)
			{
				OnHealthDepleted.Broadcast(InstigatorActor);
			}
		}
	}
	else if (Data.EvaluatedData.Attribute == GetIncomingPostureDamageAttribute())
	{
		const float PostureDmg = GetIncomingPostureDamage();
		SetIncomingPostureDamage(0.f);

		if (PostureDmg > 0.f)
		{
			const float NewPosture = FMath::Clamp(GetPosture() - PostureDmg, 0.f, GetMaxPosture());
			SetPosture(NewPosture);
			if (NewPosture <= 0.f)
			{
				OnPostureBroken.Broadcast(InstigatorActor);
			}
		}
	}
	else if (Data.EvaluatedData.Attribute == GetHealthAttribute())
	{
		SetHealth(FMath::Clamp(GetHealth(), 0.f, GetMaxHealth()));
	}
	else if (Data.EvaluatedData.Attribute == GetStaminaAttribute())
	{
		SetStamina(FMath::Clamp(GetStamina(), 0.f, GetMaxStamina()));
	}
	else if (Data.EvaluatedData.Attribute == GetPostureAttribute())
	{
		SetPosture(FMath::Clamp(GetPosture(), 0.f, GetMaxPosture()));
	}
}

float UAshenAttributeSet::GetAttackSpeedMultiplier() const
{
	// 10 Dex = 1.0x; scales smoothly up to ~1.75x at godlike Dexterity
	const float Delta = FMath::Max(0.f, GetDexterity() - 10.f);
	return FMath::Clamp(1.0f + Delta * 0.025f, 0.75f, 1.85f);
}

float UAshenAttributeSet::GetParryWindowBonusSeconds() const
{
	// Deterministic Perception scaling: +12ms per point above 10 (no RNG!)
	const float Delta = FMath::Max(0.f, GetPerception() - 10.f);
	return FMath::Clamp(Delta * 0.012f, 0.f, 0.24f);
}

float UAshenAttributeSet::GetDodgeDistanceMultiplier() const
{
	const float Delta = FMath::Max(0.f, GetAgility() - 10.f);
	return FMath::Clamp(1.0f + Delta * 0.03f, 0.8f, 1.75f);
}

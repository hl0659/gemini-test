// Copyright Ashen Spire. All Rights Reserved.

#include "AshenSkillDataAsset.h"
#include "AshenGameplayAbility.h"
#include "AshenGameplayTags.h"
#include "Sound/SoundBase.h"

UAshenSkillLoadoutDataAsset::UAshenSkillLoadoutDataAsset()
{
	InitializeDefaultKnightElementalistDraft();
}

void UAshenSkillLoadoutDataAsset::InitializeDefaultKnightElementalistDraft()
{
	MainClassId = TEXT("Knight");
	SubclassId = TEXT("Elementalist");
	CasterWiring = EAshenCasterWiring::CasterSubclass;

	AvailableMainSkills.Reset();
	AvailableSubclassSkills.Reset();
	AvailableComboSkills.Reset();

	// 1. [Q] Base warrior skill: KICK (docs/DECISIONS.md). Damage, posture, timing and stamina live on the
	//    weapon's KickProfile (the combat component runs the kick), so this asset only sets slot and cooldown.
	UAshenSkillDataAsset* Kick = NewObject<UAshenSkillDataAsset>(this, TEXT("Skill_Warrior_Kick"));
	Kick->SkillId = TEXT("Warrior_Kick");
	Kick->DisplayName = FText::FromString(TEXT("Kick"));
	Kick->ShortHUDLabel = TEXT("KICK");
	Kick->Description = FText::FromString(TEXT("A boot to the chest that breaks posture and bashes a raised guard open. Works with any weapon in hand."));
	Kick->OwningClassId = TEXT("Warrior");
	Kick->PreferredSlot = EAshenSkillSlot::MainSkill1;
	Kick->bAllowInEitherMainSlot = true;
	Kick->AbilityClass = UAshenGA_Kick::StaticClass();
	Kick->SkillTag = AshenGameplayTags::Skill_Warrior_Kick;
	Kick->CooldownTag = AshenGameplayTags::Cooldown_Skill_Main1;
	Kick->TriggerMode = EAshenSkillTriggerMode::Instant;
	Kick->CooldownSeconds = 1.5f;
	Kick->ResourceType = EAshenSkillResourceType::None; // stamina is charged once, by KickProfile.StaminaCost
	Kick->ResourceCost = 0.f;
	Kick->AccentColor = FLinearColor(0.92f, 0.72f, 0.28f, 1.0f);

	// 2. [E] Base warrior skill: BATTLE SURGE (docs/DECISIONS.md).
	//    Clean melee hits, blocks, and parries build a server-authoritative meter (~8 events -> 100);
	//    spending it grants 6 s of +25% melee attack speed and no flinching.
	UAshenSkillDataAsset* BattleSurge = NewObject<UAshenSkillDataAsset>(this, TEXT("Skill_Warrior_BattleSurge"));
	BattleSurge->SkillId = TEXT("Warrior_BattleSurge");
	BattleSurge->DisplayName = FText::FromString(TEXT("Battle Surge"));
	BattleSurge->ShortHUDLabel = TEXT("BATTLE SURGE");
	BattleSurge->Description = FText::FromString(TEXT("Clean melee hits, blocks, and parries build a surge meter. Spend a full meter for 6 s of faster sword attacks and no flinching."));
	BattleSurge->OwningClassId = TEXT("Warrior");
	BattleSurge->PreferredSlot = EAshenSkillSlot::MainSkill2;
	BattleSurge->bAllowInEitherMainSlot = true;
	BattleSurge->AbilityClass = UAshenGA_BattleSurge::StaticClass();
	BattleSurge->SkillTag = AshenGameplayTags::Skill_Warrior_BattleSurge;
	BattleSurge->CooldownTag = AshenGameplayTags::Cooldown_Skill_Main2;
	BattleSurge->TriggerMode = EAshenSkillTriggerMode::Instant;
	BattleSurge->CooldownSeconds = 0.f;
	BattleSurge->ResourceType = EAshenSkillResourceType::None; // gated and consumed via Battle Surge meter
	BattleSurge->ResourceCost = 0.f;
	BattleSurge->EffectDuration = 6.0f;
	BattleSurge->BattleSurgeMaxMeter = 100.f;
	BattleSurge->BattleSurgeGainPerEvent = 12.5f;
	BattleSurge->BattleSurgeSpeedBonus = 0.25f;
	BattleSurge->AccentColor = FLinearColor(0.96f, 0.42f, 0.18f, 1.0f);
	BattleSurge->SFX_Cast = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/Combat/SFX_Dodge_Whoosh.SFX_Dodge_Whoosh")));

	// 2b. Knight Main Skill (available in pool): DEVASTATING OVERHEAD STRIKE (High-Risk, Massive Execution Slam)
	UAshenSkillDataAsset* OverheadStrike = NewObject<UAshenSkillDataAsset>(this, TEXT("Skill_Knight_OverheadStrike"));
	OverheadStrike->SkillId = TEXT("Knight_OverheadStrike");
	OverheadStrike->DisplayName = FText::FromString(TEXT("Overhead Cleave"));
	OverheadStrike->ShortHUDLabel = TEXT("OVERHEAD SLAM");
	OverheadStrike->Description = FText::FromString(TEXT("Slow, high-commitment overhead execution slam that crushes guards, pierces armor, and annihilates staggered foes."));
	OverheadStrike->OwningClassId = TEXT("Knight");
	OverheadStrike->PreferredSlot = EAshenSkillSlot::MainSkill2;
	OverheadStrike->bAllowInEitherMainSlot = true;
	OverheadStrike->AbilityClass = UAshenGA_OverheadStrike::StaticClass();
	OverheadStrike->SkillTag = AshenGameplayTags::Skill_Knight_OverheadStrike;
	OverheadStrike->CooldownTag = AshenGameplayTags::Cooldown_Skill_Main2;
	OverheadStrike->TriggerMode = EAshenSkillTriggerMode::Instant;
	OverheadStrike->WindupSeconds = 0.56f;
	OverheadStrike->ActiveSeconds = 0.18f;
	OverheadStrike->RecoverySeconds = 0.42f;
	OverheadStrike->CooldownSeconds = 10.5f;
	OverheadStrike->ResourceType = EAshenSkillResourceType::Stamina;
	OverheadStrike->ResourceCost = 30.f;
	OverheadStrike->BaseDamage = 52.f;      // Level 1 baseline (~117 Riposte payoff)
	OverheadStrike->BasePostureDamage = 90.f;
	OverheadStrike->RangeOrRadius = 255.f;
	OverheadStrike->ImpulseStrength = 440.f;
	OverheadStrike->AccentColor = FLinearColor(0.95f, 0.36f, 0.18f, 1.0f);
	OverheadStrike->SFX_Cast = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/Combat/SFX_Swing_Heavy.SFX_Swing_Heavy")));
	OverheadStrike->SFX_Impact = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/Combat/SFX_Posture_Break.SFX_Posture_Break")));

	// 3. [R] Elementalist Subclass Skill (Draft): SWORD-POINT FIREBALL (Weighty Gather Windup -> AoE Orb)
	UAshenSkillDataAsset* Fireball = NewObject<UAshenSkillDataAsset>(this, TEXT("Skill_Elementalist_Fireball"));
	Fireball->SkillId = TEXT("Elementalist_Fireball");
	Fireball->DisplayName = FText::FromString(TEXT("Blade Fireball"));
	Fireball->ShortHUDLabel = TEXT("FIREBALL");
	Fireball->Description = FText::FromString(TEXT("Point your sword straight ahead to gather flames along the blade, then launch an explosive AoE fireball from the tip. Cast speed scales with Intelligence."));
	Fireball->OwningClassId = TEXT("Elementalist");
	Fireball->PreferredSlot = EAshenSkillSlot::SubclassSkill;
	Fireball->bAllowInEitherMainSlot = false;
	Fireball->AbilityClass = UAshenGA_Fireball::StaticClass();
	Fireball->SkillTag = AshenGameplayTags::Skill_Elementalist_Fireball;
	Fireball->CooldownTag = AshenGameplayTags::Cooldown_Skill_Subclass;
	Fireball->TriggerMode = EAshenSkillTriggerMode::Instant;
	Fireball->WindupSeconds = 0.62f;
	Fireball->ActiveSeconds = 0.10f;
	Fireball->RecoverySeconds = 0.28f;
	Fireball->CooldownSeconds = 8.5f;
	Fireball->ResourceType = EAshenSkillResourceType::Mana;
	Fireball->ResourceCost = 24.f;
	Fireball->BaseDamage = 36.f;
	Fireball->BasePostureDamage = 32.f;
	Fireball->RangeOrRadius = 290.f; // Explosion AoE radius
	Fireball->ImpulseStrength = 430.f;
	Fireball->bIsUnifiedSpell = true;
	Fireball->SpellSpec.PrimaryEssence = EAshenSpellEssence::Fire;
	Fireball->SpellSpec.EssenceRank = EAshenEssenceRank::RankD;
	Fireball->SpellSpec.DeliveryShape = EAshenSpellDeliveryShape::Orb;
	Fireball->AccentColor = FLinearColor(1.0f, 0.48f, 0.12f, 1.0f);
	// Same assets as UAshenEnemyArchetype::CastSFX/ImpactSFX defaults (Tychus's ElevenLabs Fireball_Cast/Fireball_Impact, Config/Audio/ElevenLabsCues.json).
	Fireball->SFX_Cast = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/Combat/SFX_Ashen_Fireball_Cast.SFX_Ashen_Fireball_Cast")));
	Fireball->SFX_Impact = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/Combat/SFX_Ashen_Fireball_Impact.SFX_Ashen_Fireball_Impact")));

	// 4. [F] Knight + Elementalist Synergy Combo Skill (Draft): FROST AURA
	UAshenSkillDataAsset* FrostAura = NewObject<UAshenSkillDataAsset>(this, TEXT("Skill_Combo_FrostAura"));
	FrostAura->SkillId = TEXT("Combo_FrostAura");
	FrostAura->DisplayName = FText::FromString(TEXT("Frost Aura"));
	FrostAura->ShortHUDLabel = TEXT("FROST AURA");
	FrostAura->Description = FText::FromString(TEXT("Surround yourself in a glacial ward for 6s: pulses chill & frost damage to nearby foes (-40% move, -25% swing speed) and reduces incoming damage by 25%."));
	FrostAura->OwningClassId = TEXT("Knight_Elementalist");
	FrostAura->PreferredSlot = EAshenSkillSlot::ComboSkill;
	FrostAura->bAllowInEitherMainSlot = false;
	FrostAura->AbilityClass = UAshenGA_FrostAura::StaticClass();
	FrostAura->SkillTag = AshenGameplayTags::Skill_Combo_FrostAura;
	FrostAura->CooldownTag = AshenGameplayTags::Cooldown_Skill_Combo;
	FrostAura->TriggerMode = EAshenSkillTriggerMode::Instant;
	FrostAura->WindupSeconds = 0.08f;
	FrostAura->ActiveSeconds = 4.5f;
	FrostAura->RecoverySeconds = 0.f;
	FrostAura->CooldownSeconds = 18.0f;
	FrostAura->ResourceType = EAshenSkillResourceType::Mana;
	FrostAura->ResourceCost = 28.f;
	FrostAura->BaseDamage = 7.f;         // Per 0.75s frost pulse
	FrostAura->BasePostureDamage = 8.f;
	FrostAura->RangeOrRadius = 400.f;
	FrostAura->EffectDuration = 4.5f;
	FrostAura->ImpulseStrength = 0.f;
	FrostAura->bIsUnifiedSpell = true;
	FrostAura->SpellSpec.PrimaryEssence = EAshenSpellEssence::Frost;
	FrostAura->SpellSpec.EssenceRank = EAshenEssenceRank::RankC;
	FrostAura->SpellSpec.DeliveryShape = EAshenSpellDeliveryShape::Aura;
	FrostAura->AccentColor = FLinearColor(0.38f, 0.84f, 1.0f, 1.0f);
	FrostAura->SFX_Cast = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/Combat/SFX_Parry_SteelRing.SFX_Parry_SteelRing")));
	FrostAura->SFX_Impact = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/Combat/SFX_Dodge_Whoosh.SFX_Dodge_Whoosh")));

	// Populate selectable pools & default active 4-slot loadout
	AvailableMainSkills.Add(Kick);
	AvailableMainSkills.Add(BattleSurge);
	AvailableMainSkills.Add(OverheadStrike);
	AvailableSubclassSkills.Add(Fireball);
	AvailableComboSkills.Add(FrostAura);

	EquippedMainSkill1 = Kick;
	EquippedMainSkill2 = BattleSurge;
	EquippedSubclassSkill = Fireball;
	EquippedComboSkill = FrostAura;
}

UAshenSkillDataAsset* UAshenSkillLoadoutDataAsset::GetSkillForSlot(EAshenSkillSlot Slot) const
{
	switch (Slot)
	{
	case EAshenSkillSlot::MainSkill1:    return EquippedMainSkill1;
	case EAshenSkillSlot::MainSkill2:    return EquippedMainSkill2;
	case EAshenSkillSlot::SubclassSkill: return EquippedSubclassSkill;
	case EAshenSkillSlot::ComboSkill:    return EquippedComboSkill;
	default: return nullptr;
	}
}

bool UAshenSkillLoadoutDataAsset::CanEquipSkillInSlot(EAshenSkillSlot Slot, const UAshenSkillDataAsset* SkillAsset) const
{
	if (!SkillAsset || !SkillAsset->AbilityClass)
	{
		return false;
	}

	if (SkillAsset->PreferredSlot == Slot)
	{
		return true;
	}

	const bool bTargetIsMain = (Slot == EAshenSkillSlot::MainSkill1 || Slot == EAshenSkillSlot::MainSkill2);
	const bool bSkillIsMain = (SkillAsset->PreferredSlot == EAshenSkillSlot::MainSkill1 || SkillAsset->PreferredSlot == EAshenSkillSlot::MainSkill2);
	return bTargetIsMain && bSkillIsMain && SkillAsset->bAllowInEitherMainSlot;
}

bool UAshenSkillLoadoutDataAsset::SetSkillForSlot(EAshenSkillSlot Slot, UAshenSkillDataAsset* SkillAsset)
{
	if (SkillAsset && !CanEquipSkillInSlot(Slot, SkillAsset))
	{
		return false;
	}

	switch (Slot)
	{
	case EAshenSkillSlot::MainSkill1:    EquippedMainSkill1 = SkillAsset; return true;
	case EAshenSkillSlot::MainSkill2:    EquippedMainSkill2 = SkillAsset; return true;
	case EAshenSkillSlot::SubclassSkill: EquippedSubclassSkill = SkillAsset; return true;
	case EAshenSkillSlot::ComboSkill:    EquippedComboSkill = SkillAsset; return true;
	default: return false;
	}
}

FGameplayTag UAshenSkillLoadoutDataAsset::GetDefaultCooldownTagForSlot(EAshenSkillSlot Slot)
{
	switch (Slot)
	{
	case EAshenSkillSlot::MainSkill1:    return AshenGameplayTags::Cooldown_Skill_Main1;
	case EAshenSkillSlot::MainSkill2:    return AshenGameplayTags::Cooldown_Skill_Main2;
	case EAshenSkillSlot::SubclassSkill: return AshenGameplayTags::Cooldown_Skill_Subclass;
	case EAshenSkillSlot::ComboSkill:    return AshenGameplayTags::Cooldown_Skill_Combo;
	default: return AshenGameplayTags::Cooldown_Skill_Main1;
	}
}

FString UAshenSkillLoadoutDataAsset::GetKeyLabelForSlot(EAshenSkillSlot Slot)
{
	switch (Slot)
	{
	case EAshenSkillSlot::MainSkill1:    return TEXT("Q");
	case EAshenSkillSlot::MainSkill2:    return TEXT("E");
	case EAshenSkillSlot::SubclassSkill: return TEXT("R");
	case EAshenSkillSlot::ComboSkill:    return TEXT("F");
	default: return TEXT("?");
	}
}

FString UAshenSkillLoadoutDataAsset::GetRoleLabelForSlot(EAshenSkillSlot Slot)
{
	switch (Slot)
	{
	case EAshenSkillSlot::MainSkill1:    return TEXT("MAIN 1");
	case EAshenSkillSlot::MainSkill2:    return TEXT("MAIN 2");
	case EAshenSkillSlot::SubclassSkill: return TEXT("SUBCLASS");
	case EAshenSkillSlot::ComboSkill:    return TEXT("COMBO");
	default: return TEXT("SKILL");
	}
}

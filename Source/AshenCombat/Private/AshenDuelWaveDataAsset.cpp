// Copyright Ashen Spire. All Rights Reserved.

#include "AshenDuelWaveDataAsset.h"

UAshenDuelWaveDataAsset::UAshenDuelWaveDataAsset()
{
	Waves = CreateDefaultWaves();
}

TArray<FAshenDuelWaveConfig> UAshenDuelWaveDataAsset::CreateDefaultWaves()
{
	TArray<FAshenDuelWaveConfig> Out;
	Out.Reserve(3);

	// Wave 1: Squire — measured cadence, single strikes, forgiving guard & posture-break window
	{
		FAshenDuelWaveConfig Wave1;
		Wave1.WaveNumber = 1;
		Wave1.WaveTitle = TEXT("SQUIRE");
		Wave1.EnemyDisplayName = TEXT("WAVE 1: ASHEN SQUIRE");
		Wave1.TacticalHint = TEXT("Measured strikes & forgiving guard. Practice Timed Parry & Riposte.");

		Wave1.MaxHealth = 185.f;
		Wave1.MaxPosture = 75.f;
		Wave1.PostureRegen = 6.f;
		Wave1.Strength = 9.f;
		Wave1.Dexterity = 9.f;
		Wave1.DamageMultiplier = 0.78f;
		Wave1.PostureDamageMultiplier = 0.80f;
		Wave1.AttackSpeedScale = 0.92f;
		Wave1.PostureBreakDuration = 2.40f;

		Wave1.ApproachSpeed = 320.f;
		Wave1.CircleSpeed = 200.f;
		Wave1.IdealDuelRangeCm = 175.f;
		Wave1.MaxAttackRangeCm = 215.f;
		Wave1.AttackCooldownMin = 0.45f;
		Wave1.AttackCooldownMax = 0.80f;
		Wave1.MaxComboLength = 1;
		Wave1.ComboChainChance = 0.0f;
		Wave1.ReactiveBlockChance = 0.18f;
		Wave1.PostAttackBlockChance = 0.12f;
		Wave1.BlockDurationMin = 0.60f;
		Wave1.BlockDurationMax = 0.90f;
		Wave1.FeintChance = 0.0f;
		Wave1.FeintWindupFraction = 0.45f;
		Wave1.AggressiveCloseChance = 0.20f;

		Wave1.MeshScale = 0.95f;
		Wave1.bShowHelm = true; // Keep helm visible until a dedicated bare-head/coif Rival mesh exists
		Wave1.ArmorTint = FLinearColor(0.72f, 0.70f, 0.66f, 1.f);
		Wave1.TrimTint = FLinearColor(0.78f, 0.72f, 0.62f, 1.f);
		Wave1.bUseArmorTint = true;

		Out.Add(MoveTemp(Wave1));
	}

	// Wave 2: Iron Swordsman — tighter spacing, 2-hit combos, reactive blocks, occasional feints
	{
		FAshenDuelWaveConfig Wave2;
		Wave2.WaveNumber = 2;
		Wave2.WaveTitle = TEXT("IRON SWORDSMAN");
		Wave2.EnemyDisplayName = TEXT("WAVE 2: IRON SWORDSMAN");
		Wave2.TacticalHint = TEXT("2-hit combos & reactive shield blocks. Shield Push (RMB+LMB) or Push-Attack pierces guard!");

		Wave2.MaxHealth = 260.f;
		Wave2.MaxPosture = 95.f;
		Wave2.PostureRegen = 10.f;
		Wave2.Strength = 11.f;
		Wave2.Dexterity = 11.f;
		Wave2.DamageMultiplier = 1.00f;
		Wave2.PostureDamageMultiplier = 1.00f;
		Wave2.AttackSpeedScale = 1.00f;
		Wave2.PostureBreakDuration = 2.15f;

		Wave2.ApproachSpeed = 350.f;
		Wave2.CircleSpeed = 235.f;
		Wave2.IdealDuelRangeCm = 168.f;
		Wave2.MaxAttackRangeCm = 215.f;
		Wave2.AttackCooldownMin = 0.35f;
		Wave2.AttackCooldownMax = 0.65f;
		Wave2.MaxComboLength = 2;
		Wave2.ComboChainChance = 0.58f;
		Wave2.ReactiveBlockChance = 0.48f;
		Wave2.PostAttackBlockChance = 0.35f;
		Wave2.BlockDurationMin = 0.68f;
		Wave2.BlockDurationMax = 1.05f;
		Wave2.FeintChance = 0.22f;
		Wave2.FeintWindupFraction = 0.45f;
		Wave2.AggressiveCloseChance = 0.45f;

		Wave2.MeshScale = 1.00f;
		Wave2.bShowHelm = true;
		Wave2.ArmorTint = FLinearColor(0.95f, 0.98f, 1.05f, 1.f);
		Wave2.TrimTint = FLinearColor(1.00f, 0.92f, 0.76f, 1.f);
		Wave2.bUseArmorTint = true;

		Out.Add(MoveTemp(Wave2));
	}

	// Wave 3: Great-Helm Champion — aggressive footwork, 3-hit combos, frequent feints, gilded obsidian plate
	{
		FAshenDuelWaveConfig Wave3;
		Wave3.WaveNumber = 3;
		Wave3.WaveTitle = TEXT("GREAT-HELM CHAMPION");
		Wave3.EnemyDisplayName = TEXT("WAVE 3: GREAT-HELM CHAMPION");
		Wave3.TacticalHint = TEXT("Relentless 3-hit pressure, feint mixups & strong parry discipline!");

		Wave3.MaxHealth = 350.f;
		Wave3.MaxPosture = 125.f;
		Wave3.PostureRegen = 13.f;
		Wave3.Strength = 14.f;
		Wave3.Dexterity = 13.f;
		Wave3.DamageMultiplier = 1.18f;
		Wave3.PostureDamageMultiplier = 1.20f;
		Wave3.AttackSpeedScale = 1.12f;
		Wave3.PostureBreakDuration = 2.10f;

		Wave3.ApproachSpeed = 395.f;
		Wave3.CircleSpeed = 275.f;
		Wave3.IdealDuelRangeCm = 158.f;
		Wave3.MaxAttackRangeCm = 220.f;
		Wave3.AttackCooldownMin = 0.25f;
		Wave3.AttackCooldownMax = 0.50f;
		Wave3.MaxComboLength = 3;
		Wave3.ComboChainChance = 0.78f;
		Wave3.ReactiveBlockChance = 0.68f;
		Wave3.PostAttackBlockChance = 0.48f;
		Wave3.BlockDurationMin = 0.72f;
		Wave3.BlockDurationMax = 1.15f;
		Wave3.FeintChance = 0.38f;
		Wave3.FeintWindupFraction = 0.45f;
		Wave3.AggressiveCloseChance = 0.72f;

		Wave3.MeshScale = 1.08f;
		Wave3.bShowHelm = true;
		Wave3.ArmorTint = FLinearColor(0.32f, 0.30f, 0.34f, 1.f);
		Wave3.TrimTint = FLinearColor(1.35f, 0.92f, 0.28f, 1.f);
		Wave3.bUseArmorTint = true;

		Out.Add(MoveTemp(Wave3));
	}

	return Out;
}

const FAshenDuelWaveConfig* UAshenDuelWaveDataAsset::GetWaveConfig(int32 ZeroBasedIndex) const
{
	return Waves.IsValidIndex(ZeroBasedIndex) ? &Waves[ZeroBasedIndex] : nullptr;
}

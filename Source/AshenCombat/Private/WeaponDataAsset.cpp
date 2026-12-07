// Copyright Ashen Spire. All Rights Reserved.

#include "WeaponDataAsset.h"
#include "AshenCombatModule.h"
#include "Animation/AnimSequence.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"

UWeaponDataAsset::UWeaponDataAsset()
{
	WeaponDisplayName = FText::FromString(TEXT("Knight's Longsword"));
	WeaponMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_01.SM_Weapon_KnightLongsword_01")));

	// Unified John AshenSpire SK_Ashen_MetaHuman Combat Animations (/Game/Art/Animations/JohnAshenSpire/Combat/)
	AnimIdle       = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Idle_01.A_John_Combat_Idle_01")));
	AnimSlashLeft  = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Slash_05.A_John_Combat_Slash_05")));
	AnimSlashRight = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Slash_03.A_John_Combat_Slash_03")));
	AnimThrust     = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Attack_04.A_John_Combat_Attack_04")));
	AnimOverhead   = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Slash_01.A_John_Combat_Slash_01")));
	AnimBlock      = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_BlockIdle.A_John_Combat_BlockIdle")));
	AnimParrySnap  = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Block_01.A_John_Combat_Block_01")));
	AnimPush       = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Attack_02.A_John_Combat_Attack_02")));
	AnimInspect    = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Idle_04.A_John_Combat_Idle_04")));
	AnimIdleFidget = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Idle_02.A_John_Combat_Idle_02")));

	// Local-viewer-only First-Person Authored Combat Clips (/Game/Art/Animations/JohnAshenSpire/FirstPerson/)
	Anim1P_GuardIdle     = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_GuardIdle.A_John_1P_GuardIdle")));
	Anim1P_LightSlash_L1 = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_LightSlash_L1.A_John_1P_LightSlash_L1")));
	Anim1P_Kick          = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Kick.A_John_1P_Kick")));

	// Stage 2 MetaSound Combat Foley (/Game/Audio/MetaSounds/)
	SFX_SwingLight    = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/MetaSounds/MS_Ashen_SwingLight.MS_Ashen_SwingLight")));
	SFX_SwingHeavy    = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/MetaSounds/MS_Ashen_SwingHeavy.MS_Ashen_SwingHeavy")));
	SFX_HitFlesh      = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/MetaSounds/MS_Ashen_HitFlesh.MS_Ashen_HitFlesh")));
	SFX_HitArmor      = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/MetaSounds/MS_Ashen_HitArmor.MS_Ashen_HitArmor")));
	SFX_ParryRing     = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/MetaSounds/MS_Ashen_ParryRing.MS_Ashen_ParryRing")));
	SFX_BlockThud     = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/MetaSounds/MS_Ashen_BlockThud.MS_Ashen_BlockThud")));
	SFX_Push          = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/MetaSounds/MS_Ashen_ShieldBash.MS_Ashen_ShieldBash")));
	SFX_PostureBreak  = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/MetaSounds/MS_Ashen_PostureBreak.MS_Ashen_PostureBreak")));
	SFX_WeaponInspect = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/MetaSounds/MS_Ashen_WeaponInspect.MS_Ashen_WeaponInspect")));
	SFX_IdleFidget    = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/MetaSounds/MS_Ashen_IdleFidget.MS_Ashen_IdleFidget")));

	// Stage 2 Niagara Combat Impact VFX (/Game/Art/VFX/)
	VFX_SparksMetal = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Art/VFX/NS_Ashen_Sparks_Metal.NS_Ashen_Sparks_Metal")));
	VFX_SparksParry = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Art/VFX/NS_Ashen_Sparks_Parry.NS_Ashen_Sparks_Parry")));
	VFX_BloodHit    = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Art/VFX/NS_Ashen_Blood_Hit.NS_Ashen_Blood_Hit")));
	VFX_GuardBreak  = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Art/VFX/NS_Ashen_GuardBreak_Shock.NS_Ashen_GuardBreak_Shock")));

	ProceduralSwayWeight = 1.05f;

	// =========================================================================
	// VERMINTIDE 2 ONE-HANDED SWORD BRANCHING COMBO GRAPH (Hayden 2026-12-06: Sword moveset, no shield)
	//   [0] L1         : Diagonal Slash (R->L)  | Light->L2 (1), Heavy->H2 (4)
	//   [1] L2         : Diagonal Slash (L->R)  | Light->L3 (2), Heavy->H3 (5)
	//   [2] L3         : Horizontal Sweep       | Light->L1 (0), Heavy->H1 (3)
	//   [3] H1         : Heavy Sweep (Cleave)   | Light->L2 (1), Heavy->H2 (4)
	//   [4] H2         : Armor-Piercing Stab    | Light->L3 (2), Heavy->H3 (5)
	//   [5] H3         : Heavy Cleaving Sweep   | Light->L1 (0), Heavy->-1 (Reset to H1!)
	//   [6] Push       : RMB+LMB guard shove    | Light->PushAttack (7), Heavy->PushAttack (7)
	//   [7] PushAttack : Push-Stab              | Light->L3 (2), Heavy->H3 (5)
	// =========================================================================
	ComboNodes.Reserve(8);

	// [0] L1 — Downward-Diagonal Slash R->L
	{
		FAshenComboNode N;
		N.NodeId = TEXT("L1");
		N.DisplayName = TEXT("L1: DIAGONAL SLASH");
		N.bIsHeavyNode = false;
		N.SwingVector = EAshenAttackVector::SlashLeft;
		N.NextLightIndex = 1; // L2
		N.NextHeavyIndex = 4; // H2 (Armor-Piercing Stab) — iconic L1 -> H2 -> L3!
		N.WindupTime = 0.21f;
		N.ActiveTime = 0.16f;
		N.RecoveryTime = 0.24f;
		N.ChainCancelFraction = 0.40f;
		N.StaminaCost = 10.f;
		N.BaseDamage = 18.f;
		N.PostureDamage = 18.f;
		N.MaxCleaveTargets = 3;
		N.ArmorPierceRatio = 0.60f;
		N.StaggerImpulse = 155.f;
		N.ReachCm = 165.f;
		N.SweepRadiusCm = 28.f;
		N.HitstopSeconds = 0.044f;
		N.ForwardLungeImpulse = 135.f;
		N.ProceduralWeightScale = 0.95f;
		// T2 Server-safe 1P hit-sweep path exported directly from A_John_1P_LightSlash_L1 via tools/ue5_export_1p_swing_path.py
		// (UE camera space: +X fwd, +Y right, +Z up, cm; linear phase-time parity with Split-Rig FirstPersonArmsMesh playback).
		N.SwingPath.bEnabled = true;
		N.SwingPath.PosWeight = 1.0f;
		N.SwingPath.RotWeight = 1.0f;
		N.SwingPath.WindupEase = 1.0f;
		N.SwingPath.ActiveEase = 1.0f;
		N.SwingPath.RecoveryEase = 1.0f;
		N.SwingPath.EntryBlendAlpha = 0.14f;
		N.SwingPath.ExitBlendAlpha = 0.84f;
		auto AddL1Key = [&N](EAshenSwingPhase Ph, float Al, FVector Hand, FVector Pole, FVector Up, FVector Edge)
		{
			FAshen1PSwingKey K;
			K.Phase = Ph;
			K.Alpha = Al;
			K.HandCam = Hand;
			K.ElbowPoleCam = Pole;
			K.BladeUpCam = Up.GetSafeNormal();
			K.BladeEdgeCam = Edge.GetSafeNormal();
			N.SwingPath.Keys.Add(K);
		};
		// Exported from /Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_LightSlash_L1 (0.60s) at FirstPersonArmsBaseOffsetCm=(-17, 0, -178)
		AddL1Key(EAshenSwingPhase::Windup,   0.00f, FVector( 34.00f,  24.00f, -22.00f), FVector(  5.22f,  43.25f, -31.40f), FVector(-0.0299f,  0.1400f,  0.9897f), FVector( 0.8972f, -0.4326f,  0.0884f));
		AddL1Key(EAshenSwingPhase::Windup,   0.50f, FVector( 38.44f,  23.84f, -24.28f), FVector(  9.01f,  31.33f, -43.74f), FVector(-0.0789f,  0.7925f,  0.6048f), FVector( 0.9037f, -0.1992f,  0.3790f));
		AddL1Key(EAshenSwingPhase::Windup,   1.00f, FVector( 38.62f,  20.62f, -15.13f), FVector( 10.57f,  29.73f, -36.17f), FVector(-0.2236f,  0.6657f,  0.7119f), FVector( 0.8857f, -0.1661f,  0.4335f));
		AddL1Key(EAshenSwingPhase::Active,   0.25f, FVector( 51.51f,  20.63f, -21.79f), FVector( 18.24f,  27.20f, -32.32f), FVector( 0.0667f,  0.3780f,  0.9234f), FVector( 0.9885f, -0.1510f, -0.0096f));
		AddL1Key(EAshenSwingPhase::Active,   0.50f, FVector( 57.30f,   3.51f, -31.63f), FVector( 26.43f,  15.51f, -31.50f), FVector( 0.5779f, -0.3905f,  0.7166f), FVector( 0.8065f,  0.1392f, -0.5746f));
		AddL1Key(EAshenSwingPhase::Active,   0.75f, FVector( 51.42f, -14.30f, -44.09f), FVector( 27.33f,   3.80f, -36.81f), FVector( 0.5803f, -0.7884f,  0.2041f), FVector( 0.7433f,  0.4103f, -0.5283f));
		AddL1Key(EAshenSwingPhase::Active,   1.00f, FVector( 38.75f, -19.76f, -60.13f), FVector( 22.24f,   2.38f, -46.14f), FVector( 0.4688f, -0.8827f,  0.0329f), FVector( 0.5708f,  0.2744f, -0.7739f));
		AddL1Key(EAshenSwingPhase::Recovery, 0.50f, FVector( 39.91f,   9.64f, -56.37f), FVector( 10.82f,  25.77f, -54.90f), FVector( 0.8304f,  0.0971f,  0.5486f), FVector( 0.5134f, -0.5159f, -0.6858f));
		AddL1Key(EAshenSwingPhase::Recovery, 1.00f, FVector( 34.00f,  24.00f, -22.00f), FVector(  5.22f,  43.25f, -31.40f), FVector(-0.0299f,  0.1400f,  0.9897f), FVector( 0.8972f, -0.4326f,  0.0884f));
		ComboNodes.Add(MoveTemp(N));
	}

	// [1] L2 — Downward-Diagonal Slash L->R
	{
		FAshenComboNode N;
		N.NodeId = TEXT("L2");
		N.DisplayName = TEXT("L2: REVERSE SLASH");
		N.bIsHeavyNode = false;
		N.SwingVector = EAshenAttackVector::SlashRight;
		N.NextLightIndex = 2; // L3
		N.NextHeavyIndex = 5; // H3 (Heavy Sweep)
		N.WindupTime = 0.20f;
		N.ActiveTime = 0.16f;
		N.RecoveryTime = 0.24f;
		N.ChainCancelFraction = 0.40f;
		N.StaminaCost = 10.f;
		N.BaseDamage = 20.f;
		N.PostureDamage = 20.f;
		N.MaxCleaveTargets = 3;
		N.ArmorPierceRatio = 0.60f;
		N.StaggerImpulse = 165.f;
		N.ReachCm = 165.f;
		N.SweepRadiusCm = 28.f;
		N.HitstopSeconds = 0.046f;
		N.ForwardLungeImpulse = 140.f;
		N.ProceduralWeightScale = 1.00f;
		ComboNodes.Add(MoveTemp(N));
	}

	// [2] L3 — Wide Horizontal Sweep
	{
		FAshenComboNode N;
		N.NodeId = TEXT("L3");
		N.DisplayName = TEXT("L3: HORIZONTAL SWEEP");
		N.bIsHeavyNode = false;
		N.SwingVector = EAshenAttackVector::SlashLeft;
		N.NextLightIndex = 0; // L1 loop
		N.NextHeavyIndex = 3; // H1 (Heavy Sweep)
		N.WindupTime = 0.23f;
		N.ActiveTime = 0.18f;
		N.RecoveryTime = 0.28f;
		N.ChainCancelFraction = 0.45f;
		N.StaminaCost = 12.f;
		N.BaseDamage = 24.f;
		N.PostureDamage = 24.f;
		N.MaxCleaveTargets = 5;
		N.ArmorPierceRatio = 0.65f;
		N.StaggerImpulse = 200.f;
		N.ReachCm = 172.f;
		N.SweepRadiusCm = 34.f;
		N.HitstopSeconds = 0.052f;
		N.ForwardLungeImpulse = 155.f;
		N.ProceduralWeightScale = 1.15f;
		ComboNodes.Add(MoveTemp(N));
	}

	// [3] H1 — Heavy Horizontal Sweep (VT2 Sword heavy 1: wide cleave, alternates direction with H3)
	{
		FAshenComboNode N;
		N.NodeId = TEXT("H1");
		N.DisplayName = TEXT("H1: HEAVY SWEEP");
		N.bIsHeavyNode = true;
		N.SwingVector = EAshenAttackVector::SlashLeft;
		N.NextLightIndex = 1; // L2
		N.NextHeavyIndex = 4; // H2 (Armor-Piercing Stab)
		N.WindupTime = 0.30f;
		N.ActiveTime = 0.20f;
		N.RecoveryTime = 0.32f;
		N.ChainCancelFraction = 0.46f;
		N.StaminaCost = 16.f;
		N.BaseDamage = 30.f;
		N.PostureDamage = 32.f;
		N.MaxCleaveTargets = 5;
		N.ArmorPierceRatio = 0.80f;
		N.StaggerImpulse = 260.f;
		N.ReachCm = 176.f;
		N.SweepRadiusCm = 36.f;
		N.HitstopSeconds = 0.066f;
		N.ForwardLungeImpulse = 180.f;
		N.ProceduralWeightScale = 1.35f;
		ComboNodes.Add(MoveTemp(N));
	}

	// [4] H2 — Heavy Armor-Piercing Stab (Elite Killer)
	{
		FAshenComboNode N;
		N.NodeId = TEXT("H2");
		N.DisplayName = TEXT("H2: ARMOR-PIERCE STAB");
		N.bIsHeavyNode = true;
		N.SwingVector = EAshenAttackVector::Thrust;
		N.NextLightIndex = 2; // L3 (Horizontal Sweep) — iconic L1 -> H2 -> L3!
		N.NextHeavyIndex = 5; // H3 (Heavy Sweep)
		N.WindupTime = 0.28f;
		N.ActiveTime = 0.18f;
		N.RecoveryTime = 0.30f;
		N.ChainCancelFraction = 0.42f;
		N.StaminaCost = 16.f;
		N.BaseDamage = 36.f;
		N.PostureDamage = 34.f;
		N.MaxCleaveTargets = 1;
		N.ArmorPierceRatio = 1.45f;
		N.StaggerImpulse = 230.f;
		N.ReachCm = 202.f;
		N.SweepRadiusCm = 20.f;
		N.HitstopSeconds = 0.068f;
		N.ForwardLungeImpulse = 250.f;
		N.ProceduralWeightScale = 1.35f;
		ComboNodes.Add(MoveTemp(N));
	}

	// [5] H3 — Heavy Cleaving Sweep (Intentional -1 Heavy Reset back to H1!)
	{
		FAshenComboNode N;
		N.NodeId = TEXT("H3");
		N.DisplayName = TEXT("H3: HEAVY CLEAVE SWEEP");
		N.bIsHeavyNode = true;
		N.SwingVector = EAshenAttackVector::SlashRight;
		N.NextLightIndex = 0;          // L1
		N.NextHeavyIndex = INDEX_NONE; // -1 intentional reset -> neutral H1!
		N.WindupTime = 0.32f;
		N.ActiveTime = 0.20f;
		N.RecoveryTime = 0.34f;
		N.ChainCancelFraction = 0.48f;
		N.StaminaCost = 18.f;
		N.BaseDamage = 32.f;
		N.PostureDamage = 36.f;
		N.MaxCleaveTargets = 6;
		N.ArmorPierceRatio = 0.90f;
		N.StaggerImpulse = 290.f;
		N.ReachCm = 178.f;
		N.SweepRadiusCm = 36.f;
		N.HitstopSeconds = 0.072f;
		N.ForwardLungeImpulse = 185.f;
		N.ProceduralWeightScale = 1.40f;
		ComboNodes.Add(MoveTemp(N));
	}

	// [6] Push — Shove out from the raised sword guard (RMB + LMB Tap while Blocking; scales faster with Dexterity!)
	{
		FAshenComboNode N;
		N.NodeId = TEXT("Push");
		N.DisplayName = TEXT("PUSH");
		N.bIsHeavyNode = false;
		N.SwingVector = EAshenAttackVector::Push;
		N.AnimOverride = AnimPush;
		N.NextLightIndex = 7; // PushAttack
		N.NextHeavyIndex = 7; // PushAttack
		N.WindupTime = 0.17f;
		N.ActiveTime = 0.14f;
		N.RecoveryTime = 0.30f;
		N.ChainCancelFraction = 0.45f;
		N.StaminaCost = 14.f;
		N.BaseDamage = 6.f;
		N.PostureDamage = 55.f;
		N.MaxCleaveTargets = 8;
		N.ArmorPierceRatio = 0.35f;
		N.StaggerImpulse = 340.f;
		N.bBreaksGuard = true;
		N.ReachCm = 138.f;
		N.SweepRadiusCm = 60.f;
		N.HitstopSeconds = 0.050f;
		N.ForwardLungeImpulse = 120.f;
		N.ProceduralWeightScale = 1.30f;
		ComboNodes.Add(MoveTemp(N));
	}

	// [7] PushAttack — Lunge Stab out of the Push (RMB + Hold LMB -> chains to L3 Light Slash or H3 Heavy Slash!)
	{
		FAshenComboNode N;
		N.NodeId = TEXT("PushAttack");
		N.DisplayName = TEXT("PUSH-ATTACK: STAB");
		N.bIsHeavyNode = false;
		N.SwingVector = EAshenAttackVector::Thrust;
		N.NextLightIndex = 2; // L3 (Light Horizontal Slash)
		N.NextHeavyIndex = 5; // H3 (Heavy Cleaving Slash)
		N.WindupTime = 0.25f;
		N.ActiveTime = 0.18f;
		N.RecoveryTime = 0.32f;
		N.ChainCancelFraction = 0.48f;
		N.StaminaCost = 10.f;
		N.BaseDamage = 38.f;
		N.PostureDamage = 30.f;
		N.MaxCleaveTargets = 1;
		N.ArmorPierceRatio = 1.35f;
		N.StaggerImpulse = 210.f;
		N.ReachCm = 196.f;
		N.SweepRadiusCm = 20.f;
		N.HitstopSeconds = 0.058f;
		N.ForwardLungeImpulse = 225.f; // Deliberate forward step-in lunge at base stats
		N.ProceduralWeightScale = 1.25f;
		ComboNodes.Add(MoveTemp(N));
	}

	DefaultLightNodeIndex = 0; // L1
	DefaultHeavyNodeIndex = 3; // H1
	PushNodeIndex = 6;         // Push
	PushAttackNodeIndex = 7;   // PushAttack

	// --- Legacy / AI Vector Profiles (preserved cleanly for Enemy Swordsman waves) ---
	SlashLeftProfile.WindupTime = 0.35f;
	SlashLeftProfile.ActiveTime = 0.23f;
	SlashLeftProfile.RecoveryTime = 0.35f;
	SlashLeftProfile.StaminaCost = 16.f;
	SlashLeftProfile.BaseDamage = 32.f;
	SlashLeftProfile.PostureDamage = 24.f;
	SlashLeftProfile.HitstopSeconds = 0.055f;
	SlashLeftProfile.ReachCm = 158.f;
	SlashLeftProfile.SweepRadiusCm = 26.f;
	SlashLeftProfile.ForwardLungeImpulse = 150.f;

	SlashRightProfile = SlashLeftProfile;

	ThrustProfile.WindupTime = 0.23f;
	ThrustProfile.ActiveTime = 0.23f;
	ThrustProfile.RecoveryTime = 0.37f;
	ThrustProfile.StaminaCost = 14.f;
	ThrustProfile.BaseDamage = 28.f;
	ThrustProfile.PostureDamage = 20.f;
	ThrustProfile.HitstopSeconds = 0.048f;
	ThrustProfile.ReachCm = 186.f;
	ThrustProfile.SweepRadiusCm = 16.f;
	ThrustProfile.ForwardLungeImpulse = 220.f;

	OverheadProfile.WindupTime = 0.45f;
	OverheadProfile.ActiveTime = 0.22f;
	OverheadProfile.RecoveryTime = 0.40f;
	OverheadProfile.StaminaCost = 24.f;
	OverheadProfile.BaseDamage = 46.f;
	OverheadProfile.PostureDamage = 42.f;
	OverheadProfile.HitstopSeconds = 0.075f;
	OverheadProfile.ReachCm = 162.f;
	OverheadProfile.SweepRadiusCm = 22.f;
	OverheadProfile.ForwardLungeImpulse = 180.f;

	// Left-leg Teep front kick (Hayden 2026-12-07): readable knee-lift chamber (0.18s) -> horizontal push (0.12s) ->
	// weighted hold + retract (0.45s, total 0.75s); swings locked out until complete.
	KickProfile.WindupTime = 0.18f;
	KickProfile.ActiveTime = 0.12f;
	KickProfile.RecoveryTime = 0.45f;
	KickProfile.StaminaCost = 12.f;
	KickProfile.BaseDamage = 8.f;
	KickProfile.PostureDamage = 48.f;
	KickProfile.HitstopSeconds = 0.050f;
	KickProfile.ReachCm = 115.f;
	KickProfile.SweepRadiusCm = 28.f;
	KickProfile.ForwardLungeImpulse = 120.f;
	// Kick STR-scaled impact (docs/DECISIONS.md): solid boot shove + STR check into CanBeKnockedDownBy.
	// At STR 10: force=200 (guard-breaks/shoves blocking Swordsman=223 without ragdoll; ragdolls posture-broken swarmers).
	// At high STR (19+): force=524+ (ragdoll-launches healthy Swordsman=496; upright HeavyBrute=946 still resists).
	KickProfile.StaggerImpulse = 280.f;
	KickProfile.StaggerImpulsePerStrength = 14.f;
	KickProfile.bCanKnockdownRagdoll = true;
	KickProfile.BaseKnockdownForce = 200.f;
	KickProfile.KnockdownForcePerStrength = 36.f;
}

const FAshenAttackProfile& UWeaponDataAsset::GetAttackProfile(EAshenAttackVector Vector) const
{
	switch (Vector)
	{
	case EAshenAttackVector::SlashLeft:  return SlashLeftProfile;
	case EAshenAttackVector::SlashRight: return SlashRightProfile;
	case EAshenAttackVector::Thrust:     return ThrustProfile;
	case EAshenAttackVector::Overhead:   return OverheadProfile;
	case EAshenAttackVector::Kick:       return KickProfile;
	case EAshenAttackVector::Push:       return KickProfile;
	default:                             return SlashLeftProfile;
	}
}

const FAshenComboNode* UWeaponDataAsset::GetComboNode(int32 NodeIndex) const
{
	return ComboNodes.IsValidIndex(NodeIndex) ? &ComboNodes[NodeIndex] : nullptr;
}

int32 UWeaponDataAsset::ResolveNextNodeIndex(int32 FromNodeIndex, bool bHeavy) const
{
	const int32 NeutralFallback = bHeavy ? DefaultHeavyNodeIndex : DefaultLightNodeIndex;
	if (!ComboNodes.IsValidIndex(FromNodeIndex))
	{
		return ComboNodes.IsValidIndex(NeutralFallback) ? NeutralFallback : INDEX_NONE;
	}

	const FAshenComboNode& Node = ComboNodes[FromNodeIndex];
	const int32 EdgeTarget = bHeavy ? Node.NextHeavyIndex : Node.NextLightIndex;
	if (EdgeTarget == INDEX_NONE || !ComboNodes.IsValidIndex(EdgeTarget))
	{
		return ComboNodes.IsValidIndex(NeutralFallback) ? NeutralFallback : INDEX_NONE;
	}
	return EdgeTarget;
}

int32 UWeaponDataAsset::FindNodeIndexById(FName NodeId) const
{
	for (int32 Idx = 0; Idx < ComboNodes.Num(); ++Idx)
	{
		if (ComboNodes[Idx].NodeId == NodeId)
		{
			return Idx;
		}
	}
	return INDEX_NONE;
}

UAnimSequence* UWeaponDataAsset::ResolveAnimForNode(const FAshenComboNode& Node) const
{
	if (!Node.AnimOverride.IsNull())
	{
		if (UAnimSequence* OverrideAnim = Node.AnimOverride.LoadSynchronous())
		{
			return OverrideAnim;
		}
	}

	switch (Node.SwingVector)
	{
	case EAshenAttackVector::SlashRight: return AnimSlashRight.LoadSynchronous();
	case EAshenAttackVector::SlashLeft:  return AnimSlashLeft.LoadSynchronous();
	case EAshenAttackVector::Thrust:     return AnimThrust.LoadSynchronous();
	case EAshenAttackVector::Overhead:   return AnimOverhead.LoadSynchronous();
	case EAshenAttackVector::Push:       return AnimPush.LoadSynchronous() ? AnimPush.LoadSynchronous() : AnimParrySnap.LoadSynchronous();
	default:                             return AnimSlashRight.LoadSynchronous();
	}
}

UAnimSequence* UWeaponDataAsset::ResolveFirstPersonAnimForNode(const FAshenComboNode& Node) const
{
	if (Node.NodeId == TEXT("L1") && !Anim1P_LightSlash_L1.IsNull())
	{
		if (UAnimSequence* Seq1P = Anim1P_LightSlash_L1.LoadSynchronous())
		{
			return Seq1P;
		}
		UE_LOG(LogAshenCombat, Error, TEXT("UWeaponDataAsset::ResolveFirstPersonAnimForNode: Failed to load Anim1P_LightSlash_L1 (%s)"),
			*Anim1P_LightSlash_L1.ToString());
	}
	return ResolveAnimForNode(Node);
}

bool UWeaponDataAsset::IsFirstPersonAuthoredAnim(const UAnimSequence* Sequence) const
{
	if (!Sequence)
	{
		return false;
	}
	const FSoftObjectPath SeqPath(Sequence);
	return (Anim1P_GuardIdle.ToSoftObjectPath() == SeqPath)
		|| (Anim1P_LightSlash_L1.ToSoftObjectPath() == SeqPath)
		|| (Anim1P_Kick.ToSoftObjectPath() == SeqPath);
}

namespace AshenSwingPathInternal
{
	static float PhaseBaseT(EAshenSwingPhase Phase)
	{
		switch (Phase)
		{
		case EAshenSwingPhase::Windup:   return 0.f;
		case EAshenSwingPhase::Active:   return 1.f;
		case EAshenSwingPhase::Recovery: return 2.f;
		default:                         return 0.f;
		}
	}

	static FQuat MakeWeaponQuatFromKey(const FAshen1PSwingKey& K)
	{
		const FVector Z = K.BladeUpCam.GetSafeNormal(SMALL_NUMBER, FVector::UpVector);
		FVector X = K.BladeEdgeCam.GetSafeNormal(SMALL_NUMBER, FVector::ForwardVector);
		if (FMath::Abs(FVector::DotProduct(Z, X)) > 0.999f)
		{
			X = (FMath::Abs(Z.X) < 0.9f) ? FVector::ForwardVector : FVector::RightVector;
		}
		return FRotationMatrix::MakeFromZX(Z, X).ToQuat().GetNormalized();
	}

	static FVector EvalCentripetalCatmullRom(const FVector& P0, const FVector& P1, const FVector& P2, const FVector& P3, float U)
	{
		auto Step = [](float PrevT, const FVector& A, const FVector& B) -> float
		{
			const float Dist = FVector::Dist(A, B);
			return PrevT + FMath::Max(1e-3f, FMath::Sqrt(Dist));
		};
		const float T0 = 0.f;
		const float T1 = Step(T0, P0, P1);
		const float T2 = Step(T1, P1, P2);
		const float T3 = Step(T2, P2, P3);
		const float T = FMath::Lerp(T1, T2, FMath::Clamp(U, 0.f, 1.f));

		auto LerpKnot = [](const FVector& A, const FVector& B, float Ta, float Tb, float TCur) -> FVector
		{
			const float Denom = Tb - Ta;
			return (Denom > KINDA_SMALL_NUMBER) ? (((Tb - TCur) / Denom) * A + ((TCur - Ta) / Denom) * B) : A;
		};

		const FVector A1 = LerpKnot(P0, P1, T0, T1, T);
		const FVector A2 = LerpKnot(P1, P2, T1, T2, T);
		const FVector A3 = LerpKnot(P2, P3, T2, T3, T);
		const FVector B1 = LerpKnot(A1, A2, T0, T2, T);
		const FVector B2 = LerpKnot(A2, A3, T1, T3, T);
		return LerpKnot(B1, B2, T1, T2, T);
	}
}

float FAshen1PSwingPath::EvalTimelineT(EAshenSwingPhase Phase, float PhaseAlpha) const
{
	const float ClampedA = FMath::Clamp(PhaseAlpha, 0.f, 1.f);
	float Exp = 1.f;
	switch (Phase)
	{
	case EAshenSwingPhase::Windup:   Exp = FMath::Clamp(WindupEase,   0.1f, 4.f); break;
	case EAshenSwingPhase::Active:   Exp = FMath::Clamp(ActiveEase,   0.1f, 4.f); break;
	case EAshenSwingPhase::Recovery: Exp = FMath::Clamp(RecoveryEase, 0.1f, 4.f); break;
	default: return 0.f;
	}
	return AshenSwingPathInternal::PhaseBaseT(Phase) + FMath::Pow(ClampedA, Exp);
}

float FAshen1PSwingPath::ComputeBlendFactor(EAshenSwingPhase Phase, float PhaseAlpha) const
{
	const float ClampedA = FMath::Clamp(PhaseAlpha, 0.f, 1.f);
	if (Phase == EAshenSwingPhase::Windup)
	{
		if (EntryBlendAlpha <= KINDA_SMALL_NUMBER) { return 1.f; }
		return FMath::SmoothStep(0.f, EntryBlendAlpha, ClampedA);
	}
	if (Phase == EAshenSwingPhase::Active)
	{
		return 1.f;
	}
	if (Phase == EAshenSwingPhase::Recovery)
	{
		if (ExitBlendAlpha >= 1.f - KINDA_SMALL_NUMBER) { return 1.f; }
		return 1.f - FMath::SmoothStep(ExitBlendAlpha, 1.f, ClampedA);
	}
	return 0.f;
}

bool FAshen1PSwingPath::Sample(EAshenSwingPhase Phase, float PhaseAlpha, FAshen1PSwingSample& OutSample) const
{
	if (Keys.Num() == 0)
	{
		return false;
	}

	struct FOrderedKey
	{
		float KeyT;
		const FAshen1PSwingKey* Key;
	};
	TArray<FOrderedKey, TInlineAllocator<12>> Ordered;
	Ordered.Reserve(Keys.Num());
	for (const FAshen1PSwingKey& K : Keys)
	{
		const float KT = AshenSwingPathInternal::PhaseBaseT(K.Phase) + FMath::Clamp(K.Alpha, 0.f, 1.f);
		Ordered.Add({ KT, &K });
	}
	Ordered.Sort([](const FOrderedKey& A, const FOrderedKey& B) { return A.KeyT < B.KeyT; });

	auto FillFromSingle = [&](const FAshen1PSwingKey& K)
	{
		OutSample.HandCam = K.HandCam;
		OutSample.ElbowPoleCam = K.ElbowPoleCam;
		OutSample.WeaponCamRot = AshenSwingPathInternal::MakeWeaponQuatFromKey(K);
		OutSample.BladeUpCam = OutSample.WeaponCamRot.GetAxisZ().GetSafeNormal();
		OutSample.BladeEdgeCam = OutSample.WeaponCamRot.GetAxisX().GetSafeNormal();
	};

	if (Ordered.Num() == 1)
	{
		FillFromSingle(*Ordered[0].Key);
		return true;
	}

	const float QueryT = EvalTimelineT(Phase, PhaseAlpha);
	if (QueryT <= Ordered[0].KeyT)
	{
		FillFromSingle(*Ordered[0].Key);
		return true;
	}
	if (QueryT >= Ordered.Last().KeyT)
	{
		FillFromSingle(*Ordered.Last().Key);
		return true;
	}

	int32 Seg = 0;
	for (int32 i = 0; i < Ordered.Num() - 1; ++i)
	{
		if (QueryT <= Ordered[i + 1].KeyT)
		{
			Seg = i;
			break;
		}
	}

	const float T1 = Ordered[Seg].KeyT;
	const float T2 = Ordered[Seg + 1].KeyT;
	const float Span = T2 - T1;
	const float U = (Span > KINDA_SMALL_NUMBER) ? FMath::Clamp((QueryT - T1) / Span, 0.f, 1.f) : 0.f;

	const FAshen1PSwingKey& K1 = *Ordered[Seg].Key;
	const FAshen1PSwingKey& K2 = *Ordered[Seg + 1].Key;

	const FVector P1 = K1.HandCam;
	const FVector P2 = K2.HandCam;
	const FVector P0 = (Seg > 0) ? Ordered[Seg - 1].Key->HandCam : (P1 - (P2 - P1));
	const FVector P3 = (Seg + 2 < Ordered.Num()) ? Ordered[Seg + 2].Key->HandCam : (P2 + (P2 - P1));

	const FVector E1 = K1.ElbowPoleCam;
	const FVector E2 = K2.ElbowPoleCam;
	const FVector E0 = (Seg > 0) ? Ordered[Seg - 1].Key->ElbowPoleCam : (E1 - (E2 - E1));
	const FVector E3 = (Seg + 2 < Ordered.Num()) ? Ordered[Seg + 2].Key->ElbowPoleCam : (E2 + (E2 - E1));

	OutSample.HandCam = AshenSwingPathInternal::EvalCentripetalCatmullRom(P0, P1, P2, P3, U);
	OutSample.ElbowPoleCam = AshenSwingPathInternal::EvalCentripetalCatmullRom(E0, E1, E2, E3, U);

	const FQuat Q1 = AshenSwingPathInternal::MakeWeaponQuatFromKey(K1);
	FQuat Q2 = AshenSwingPathInternal::MakeWeaponQuatFromKey(K2);
	Q2.EnforceShortestArcWith(Q1);
	OutSample.WeaponCamRot = FQuat::Slerp(Q1, Q2, U).GetNormalized();
	OutSample.BladeUpCam = OutSample.WeaponCamRot.GetAxisZ().GetSafeNormal();
	OutSample.BladeEdgeCam = OutSample.WeaponCamRot.GetAxisX().GetSafeNormal();
	return true;
}

bool UWeaponDataAsset::ComputeBladeSweepSampleCam(const FAshenComboNode& Node, float ActiveAlpha, FVector& OutHiltCam, FVector& OutTipCam) const
{
	if (!Node.SwingPath.bEnabled)
	{
		return false;
	}
	FAshen1PSwingSample Sample;
	if (!Node.SwingPath.Sample(EAshenSwingPhase::Active, ActiveAlpha, Sample))
	{
		return false;
	}
	OutHiltCam = Sample.HandCam;
	OutTipCam = Sample.HandCam + Sample.BladeUpCam * FMath::Max(10.f, BladeLengthCm);
	return true;
}

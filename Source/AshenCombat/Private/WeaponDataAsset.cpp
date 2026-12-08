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

	// Local-viewer-only First-Person Exouch 1P Sword & Motifect Kick Clips (/Game/Art/Animations/JohnAshenSpire/FirstPerson/)
	Anim1P_GuardIdle     = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_GuardIdle.A_John_1P_Exouch_GuardIdle")));
	Anim1P_LightSlash_L1 = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_L1_SlashRL.A_John_1P_Exouch_L1_SlashRL")));
	Anim1P_Kick          = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Kick.A_John_1P_Kick")));
	Anim1P_BlockStart    = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_BlockStart.A_John_1P_Exouch_BlockStart")));
	Anim1P_BlockLoop     = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_BlockLoop.A_John_1P_Exouch_BlockLoop")));
	Anim1P_ParrySnap     = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_ParrySnap.A_John_1P_Exouch_ParrySnap")));
	Anim1P_BlockHit_01   = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_BlockHit_01.A_John_1P_Exouch_BlockHit_01")));
	Anim1P_BlockHit_02   = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_BlockHit_02.A_John_1P_Exouch_BlockHit_02")));

	// Fab cplomedia Combat SFX SoundCues (randomized multi-WAV) + existing MetaSound fallbacks where cplomedia has no category
	SFX_SwingLight    = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/Combat/Fab/SC_Ashen_Fab_SwingLight.SC_Ashen_Fab_SwingLight")));
	SFX_SwingHeavy    = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/Combat/Fab/SC_Ashen_Fab_SwingHeavy.SC_Ashen_Fab_SwingHeavy")));
	SFX_HitFlesh      = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/MetaSounds/MS_Ashen_HitFlesh.MS_Ashen_HitFlesh")));
	SFX_HitArmor      = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/Combat/Fab/SC_Ashen_Fab_HitArmor.SC_Ashen_Fab_HitArmor")));
	SFX_ParryRing     = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/Combat/Fab/SC_Ashen_Fab_ParryClash.SC_Ashen_Fab_ParryClash")));
	SFX_BlockThud     = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/Combat/Fab/SC_Ashen_Fab_BlockThud.SC_Ashen_Fab_BlockThud")));
	SFX_Push          = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/MetaSounds/MS_Ashen_ShieldBash.MS_Ashen_ShieldBash")));
	SFX_PostureBreak  = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/MetaSounds/MS_Ashen_PostureBreak.MS_Ashen_PostureBreak")));
	SFX_WeaponInspect = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/Combat/Fab/SC_Ashen_Fab_SwordDraw.SC_Ashen_Fab_SwordDraw")));
	SFX_IdleFidget    = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/MetaSounds/MS_Ashen_IdleFidget.MS_Ashen_IdleFidget")));

	// Combat Impact VFX: CGHOW bouncing sparks (no demo mesh) + mid-air blood spray paired with Vefects directional blood splat
	VFX_SparksMetal = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Sparks_Embers/Niagara/NS_Sparks08.NS_Sparks08")));
	VFX_SparksParry = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Sparks_Embers/Niagara/NS_Sparks08.NS_Sparks08")));
	VFX_BloodHit    = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Art/VFX/NS_Ashen_Blood_Hit.NS_Ashen_Blood_Hit")));
	VFX_BloodSplat  = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Vefects/VFX_Free_Blood/VFX/Particles/Once/NS_Blood_Splat_Directional_01_Floor_Once.NS_Blood_Splat_Directional_01_Floor_Once")));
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

	auto EnableLinearSwingPath = [](FAshenComboNode& Node)
	{
		Node.SwingPath.bEnabled = true;
		Node.SwingPath.PosWeight = 1.0f;
		Node.SwingPath.RotWeight = 1.0f;
		Node.SwingPath.WindupEase = 1.0f;
		Node.SwingPath.ActiveEase = 1.0f;
		Node.SwingPath.RecoveryEase = 1.0f;
		Node.SwingPath.EntryBlendAlpha = 0.14f;
		Node.SwingPath.ExitBlendAlpha = 0.84f;
	};
	auto AddSwingKey = [](FAshenComboNode& Node, EAshenSwingPhase Ph, float Al, FVector Hand, FVector Pole, FVector Up, FVector Edge)
	{
		FAshen1PSwingKey K;
		K.Phase = Ph;
		K.Alpha = Al;
		K.HandCam = Hand;
		K.ElbowPoleCam = Pole;
		K.BladeUpCam = Up.GetSafeNormal();
		K.BladeEdgeCam = Edge.GetSafeNormal();
		Node.SwingPath.Keys.Add(K);
	};

	// [0] L1 — Downward-Diagonal Slash R->L (Exouch Swing_RightTop_Full)
	{
		FAshenComboNode N;
		N.NodeId = TEXT("L1");
		N.DisplayName = TEXT("L1: DIAGONAL SLASH");
		N.bIsHeavyNode = false;
		N.SwingVector = EAshenAttackVector::SlashLeft;
		N.AnimOverride1P = Anim1P_LightSlash_L1;
		N.NextLightNodeId = TEXT("L2");
		N.NextHeavyNodeId = TEXT("H2"); // Armor-Piercing Stab — iconic L1 -> H2 -> L3!
		N.WindupTime = 0.21f;
		N.ActiveTime = 0.14f;
		N.RecoveryTime = 0.31f;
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
		// Exported from A_John_1P_Exouch_L1_SlashRL (1.30s) at FirstPersonArmsBaseOffsetCm=(-9, 0, -163)
		EnableLinearSwingPath(N);
		AddSwingKey(N, EAshenSwingPhase::Windup,   0.00f, FVector( 41.99f,  29.55f, -16.25f), FVector( 10.67f,  45.33f, -27.51f), FVector(-0.1951f,  0.3817f,  0.9035f), FVector( 0.9679f, -0.0739f,  0.2402f));
		AddSwingKey(N, EAshenSwingPhase::Windup,   0.50f, FVector( 41.07f,  31.38f, -18.02f), FVector(  9.02f,  46.65f, -26.96f), FVector(-0.1990f,  0.1476f,  0.9688f), FVector( 0.9649f, -0.1431f,  0.2200f));
		AddSwingKey(N, EAshenSwingPhase::Windup,   1.00f, FVector( 40.27f,  24.60f,  17.59f), FVector( 22.52f,  40.94f, -10.11f), FVector(-0.3545f,  0.7398f,  0.5718f), FVector( 0.8759f,  0.0487f,  0.4800f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.25f, FVector( 57.40f,   3.90f,   1.63f), FVector( 32.51f,  29.81f,  -3.20f), FVector( 0.6077f,  0.4680f,  0.6416f), FVector( 0.7926f, -0.4081f, -0.4530f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.50f, FVector( 51.65f, -14.21f, -17.37f), FVector( 36.62f,  17.65f,  -8.46f), FVector( 0.9516f,  0.2884f,  0.1067f), FVector( 0.2481f, -0.5152f, -0.8204f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.75f, FVector( 29.70f, -30.35f, -31.31f), FVector( 33.52f,   3.39f, -17.76f), FVector( 0.8958f, -0.0242f, -0.4438f), FVector(-0.3817f, -0.5534f, -0.7403f));
		AddSwingKey(N, EAshenSwingPhase::Active,   1.00f, FVector( 21.71f, -34.47f, -32.52f), FVector( 30.87f,  -1.82f, -18.85f), FVector( 0.7948f, -0.0792f, -0.6017f), FVector(-0.5521f, -0.5062f, -0.6626f));
		AddSwingKey(N, EAshenSwingPhase::Recovery, 0.50f, FVector( 32.13f,  24.93f,  -6.17f), FVector( 10.17f,  49.38f, -19.72f), FVector(-0.0644f,  0.0611f,  0.9961f), FVector( 0.9950f, -0.0723f,  0.0688f));
		AddSwingKey(N, EAshenSwingPhase::Recovery, 1.00f, FVector( 41.99f,  29.55f, -16.25f), FVector( 10.67f,  45.33f, -27.51f), FVector(-0.1951f,  0.3817f,  0.9035f), FVector( 0.9679f, -0.0739f,  0.2402f));
		ComboNodes.Add(MoveTemp(N));
	}

	// [1] L2 — Downward-Diagonal Slash L->R (Exouch Swing_LeftTop_Full)
	{
		FAshenComboNode N;
		N.NodeId = TEXT("L2");
		N.DisplayName = TEXT("L2: REVERSE SLASH");
		N.bIsHeavyNode = false;
		N.SwingVector = EAshenAttackVector::SlashRight;
		N.AnimOverride1P = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_L2_SlashLR.A_John_1P_Exouch_L2_SlashLR")));
		N.NextLightNodeId = TEXT("L3");
		N.NextHeavyNodeId = TEXT("H3"); // Heavy Sweep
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
		EnableLinearSwingPath(N);
		AddSwingKey(N, EAshenSwingPhase::Windup,   0.00f, FVector( 41.99f,  29.55f, -16.24f), FVector( 10.68f,  45.33f, -27.52f), FVector(-0.1951f,  0.3818f,  0.9034f), FVector( 0.9679f, -0.0740f,  0.2403f));
		AddSwingKey(N, EAshenSwingPhase::Windup,   0.50f, FVector( 31.68f,  -6.03f,   3.46f), FVector( 30.94f,  27.35f,  -7.21f), FVector(-0.5027f, -0.1901f,  0.8433f), FVector( 0.7142f, -0.6409f,  0.2813f));
		AddSwingKey(N, EAshenSwingPhase::Windup,   1.00f, FVector( 41.53f, -20.69f,  14.63f), FVector( 32.09f,  12.48f,   7.98f), FVector(-0.5725f, -0.4543f,  0.6825f), FVector( 0.8122f, -0.4280f,  0.3964f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.25f, FVector( 63.38f,  20.82f,  -9.33f), FVector( 31.81f,  34.28f,  -9.19f), FVector( 0.2784f, -0.6360f,  0.7197f), FVector( 0.8629f,  0.4947f,  0.1033f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.50f, FVector( 11.38f,  63.37f, -51.73f), FVector(-11.75f,  45.66f, -30.95f), FVector( 0.8179f,  0.1641f,  0.5514f), FVector( 0.2757f,  0.7294f, -0.6261f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.75f, FVector(-17.43f,  58.30f, -59.62f), FVector(-26.44f,  37.30f, -31.81f), FVector( 0.7569f,  0.4879f,  0.4347f), FVector( 0.0341f,  0.6348f, -0.7719f));
		AddSwingKey(N, EAshenSwingPhase::Active,   1.00f, FVector( -4.71f,  62.50f, -54.63f), FVector(-21.98f,  41.16f, -31.60f), FVector( 0.8212f,  0.2998f,  0.4855f), FVector( 0.1188f,  0.7424f, -0.6594f));
		AddSwingKey(N, EAshenSwingPhase::Recovery, 0.50f, FVector( 32.99f,  23.17f,  -5.73f), FVector( 11.73f,  47.77f, -21.29f), FVector(-0.0421f,  0.2217f,  0.9742f), FVector( 0.9500f, -0.2930f,  0.1077f));
		AddSwingKey(N, EAshenSwingPhase::Recovery, 1.00f, FVector( 41.99f,  29.55f, -16.25f), FVector( 10.67f,  45.33f, -27.51f), FVector(-0.1951f,  0.3817f,  0.9035f), FVector( 0.9679f, -0.0739f,  0.2402f));
		ComboNodes.Add(MoveTemp(N));
	}

	// [2] L3 — Wide Horizontal Sweep (Exouch Swing_RightMid_Full)
	{
		FAshenComboNode N;
		N.NodeId = TEXT("L3");
		N.DisplayName = TEXT("L3: HORIZONTAL SWEEP");
		N.bIsHeavyNode = false;
		N.SwingVector = EAshenAttackVector::SlashLeft;
		N.AnimOverride1P = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_L3_SweepRL.A_John_1P_Exouch_L3_SweepRL")));
		N.NextLightNodeId = TEXT("L1");
		N.NextHeavyNodeId = TEXT("H1"); // Heavy Sweep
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
		EnableLinearSwingPath(N);
		AddSwingKey(N, EAshenSwingPhase::Windup,   0.00f, FVector( 41.99f,  29.55f, -16.24f), FVector( 10.68f,  45.33f, -27.52f), FVector(-0.1951f,  0.3818f,  0.9034f), FVector( 0.9679f, -0.0740f,  0.2403f));
		AddSwingKey(N, EAshenSwingPhase::Windup,   0.50f, FVector( 39.48f,  33.28f, -16.12f), FVector(  7.37f,  47.24f, -27.11f), FVector(-0.2675f,  0.2733f,  0.9240f), FVector( 0.9475f, -0.0998f,  0.3038f));
		AddSwingKey(N, EAshenSwingPhase::Windup,   1.00f, FVector( 46.04f,  41.96f, -14.96f), FVector( 12.63f,  47.06f, -23.10f), FVector( 0.3327f,  0.9413f, -0.0581f), FVector( 0.8882f, -0.2920f,  0.3548f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.25f, FVector( 57.30f,   6.28f, -11.18f), FVector( 31.77f,  30.37f, -13.77f), FVector( 0.8989f,  0.3658f, -0.2411f), FVector( 0.3562f, -0.9306f, -0.0837f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.50f, FVector( 33.18f, -23.93f, -12.05f), FVector( 33.22f,  11.16f, -16.43f), FVector( 0.9002f, -0.4120f, -0.1410f), FVector(-0.4350f, -0.8659f, -0.2468f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.75f, FVector( 20.69f, -29.54f, -10.22f), FVector( 30.20f,   3.73f, -17.50f), FVector( 0.7428f, -0.6570f, -0.1288f), FVector(-0.6677f, -0.7129f, -0.2143f));
		AddSwingKey(N, EAshenSwingPhase::Active,   1.00f, FVector( 25.50f, -26.62f, -12.97f), FVector( 31.73f,   7.77f, -17.81f), FVector( 0.8113f, -0.5773f, -0.0921f), FVector(-0.5781f, -0.7688f, -0.2736f));
		AddSwingKey(N, EAshenSwingPhase::Recovery, 0.50f, FVector( 30.42f,  28.07f,   4.00f), FVector( 10.93f,  47.81f, -19.52f), FVector(-0.3862f,  0.4268f,  0.8177f), FVector( 0.9090f,  0.0254f,  0.4160f));
		AddSwingKey(N, EAshenSwingPhase::Recovery, 1.00f, FVector( 41.99f,  29.56f, -16.25f), FVector( 10.67f,  45.34f, -27.51f), FVector(-0.1951f,  0.3817f,  0.9035f), FVector( 0.9679f, -0.0738f,  0.2402f));
		ComboNodes.Add(MoveTemp(N));
	}

	// [3] H1 — Heavy Rising/Horizontal Sweep (Exouch Swing_RightBottom_Full)
	{
		FAshenComboNode N;
		N.NodeId = TEXT("H1");
		N.DisplayName = TEXT("H1: HEAVY SWEEP");
		N.bIsHeavyNode = true;
		N.SwingVector = EAshenAttackVector::SlashLeft;
		N.AnimOverride1P = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_H1_HeavySweepRL.A_John_1P_Exouch_H1_HeavySweepRL")));
		N.NextLightNodeId = TEXT("L2");
		N.NextHeavyNodeId = TEXT("H2"); // Armor-Piercing Stab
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
		N.HeavyApexHoldSeconds = 0.30f;
		EnableLinearSwingPath(N);
		AddSwingKey(N, EAshenSwingPhase::Windup,   0.00f, FVector( 41.99f,  29.55f, -16.24f), FVector( 10.68f,  45.33f, -27.52f), FVector(-0.1951f,  0.3818f,  0.9034f), FVector( 0.9679f, -0.0740f,  0.2403f));
		AddSwingKey(N, EAshenSwingPhase::Windup,   0.50f, FVector( 36.37f,  39.98f,  -8.57f), FVector(  5.40f,  48.04f, -26.19f), FVector(-0.5833f,  0.2431f,  0.7751f), FVector( 0.7975f, -0.0099f,  0.6033f));
		AddSwingKey(N, EAshenSwingPhase::Windup,   1.00f, FVector( 21.88f,  54.73f,  -8.75f), FVector( -7.81f,  49.77f, -26.43f), FVector(-0.3986f,  0.8982f,  0.1854f), FVector( 0.7130f,  0.1763f,  0.6787f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.25f, FVector( 39.02f,  36.69f, -38.31f), FVector(  7.13f,  48.10f, -27.41f), FVector( 0.3197f,  0.5774f, -0.7512f), FVector( 0.6427f, -0.7148f, -0.2759f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.50f, FVector( 46.64f,  -8.75f,  15.27f), FVector( 32.03f,  18.48f,   3.86f), FVector( 0.9673f, -0.2510f,  0.0369f), FVector(-0.2477f, -0.9027f,  0.3518f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.75f, FVector(  9.31f, -35.57f,  29.09f), FVector( 14.84f,  -2.66f,  23.32f), FVector( 0.7140f, -0.6826f,  0.1560f), FVector(-0.6739f, -0.7304f, -0.1114f));
		AddSwingKey(N, EAshenSwingPhase::Active,   1.00f, FVector( 20.27f, -27.35f,  33.27f), FVector( 20.06f,   5.59f,  22.86f), FVector( 0.8638f, -0.3381f,  0.3735f), FVector(-0.3764f, -0.9259f,  0.0322f));
		AddSwingKey(N, EAshenSwingPhase::Recovery, 0.50f, FVector( 29.74f,  26.32f, -10.69f), FVector(  5.27f,  48.66f, -25.37f), FVector(-0.1358f,  0.2263f,  0.9646f), FVector( 0.9865f, -0.0586f,  0.1526f));
		AddSwingKey(N, EAshenSwingPhase::Recovery, 1.00f, FVector( 41.99f,  29.55f, -16.25f), FVector( 10.67f,  45.33f, -27.51f), FVector(-0.1951f,  0.3817f,  0.9035f), FVector( 0.9679f, -0.0738f,  0.2402f));
		ComboNodes.Add(MoveTemp(N));
	}

	// [4] H2 — Heavy Armor-Piercing Stab (Exouch Stab_Right_Full)
	{
		FAshenComboNode N;
		N.NodeId = TEXT("H2");
		N.DisplayName = TEXT("H2: ARMOR-PIERCE STAB");
		N.bIsHeavyNode = true;
		N.SwingVector = EAshenAttackVector::Thrust;
		N.AnimOverride1P = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_H2_HeavyStab.A_John_1P_Exouch_H2_HeavyStab")));
		N.NextLightNodeId = TEXT("L3"); // Horizontal Sweep — iconic L1 -> H2 -> L3!
		N.NextHeavyNodeId = TEXT("H3"); // Heavy Sweep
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
		N.HeavyApexHoldSeconds = 0.28f;
		EnableLinearSwingPath(N);
		AddSwingKey(N, EAshenSwingPhase::Windup,   0.00f, FVector( 41.99f,  29.55f, -16.24f), FVector( 10.68f,  45.33f, -27.52f), FVector(-0.1951f,  0.3818f,  0.9034f), FVector( 0.9679f, -0.0740f,  0.2403f));
		AddSwingKey(N, EAshenSwingPhase::Windup,   0.50f, FVector( 41.32f,  27.80f, -19.88f), FVector( 10.29f,  44.91f, -28.41f), FVector(-0.0855f,  0.0641f,  0.9943f), FVector( 0.9896f, -0.1101f,  0.0922f));
		AddSwingKey(N, EAshenSwingPhase::Windup,   1.00f, FVector( 29.68f,  15.77f, -34.75f), FVector(  1.83f,  32.21f, -40.06f), FVector( 0.6808f,  0.1960f,  0.7058f), FVector( 0.6786f,  0.1938f, -0.7084f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.25f, FVector( 25.09f,  11.66f, -41.16f), FVector( -3.58f,  26.88f, -42.07f), FVector( 0.7969f,  0.2197f,  0.5627f), FVector( 0.5199f,  0.2247f, -0.8241f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.50f, FVector( 65.53f,   8.86f, -26.84f), FVector( 38.51f,  27.80f, -18.11f), FVector( 0.7991f,  0.2218f,  0.5588f), FVector( 0.4915f,  0.2943f, -0.8196f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.75f, FVector( 70.06f,   4.75f, -18.67f), FVector( 42.33f,  23.57f, -11.31f), FVector( 0.7740f,  0.2380f,  0.5867f), FVector( 0.5359f,  0.2471f, -0.8073f));
		AddSwingKey(N, EAshenSwingPhase::Active,   1.00f, FVector( 69.63f,   5.32f, -19.71f), FVector( 41.98f,  24.13f, -12.14f), FVector( 0.7776f,  0.2399f,  0.5812f), FVector( 0.5276f,  0.2539f, -0.8106f));
		AddSwingKey(N, EAshenSwingPhase::Recovery, 0.50f, FVector( 25.10f,  32.26f,  -5.41f), FVector( -1.09f,  50.53f, -23.49f), FVector(-0.3774f,  0.2404f,  0.8943f), FVector( 0.9048f, -0.1100f,  0.4114f));
		AddSwingKey(N, EAshenSwingPhase::Recovery, 1.00f, FVector( 41.99f,  29.55f, -16.25f), FVector( 10.67f,  45.33f, -27.51f), FVector(-0.1951f,  0.3817f,  0.9035f), FVector( 0.9679f, -0.0739f,  0.2402f));
		ComboNodes.Add(MoveTemp(N));
	}

	// [5] H3 — Heavy Cleaving Sweep L->R (Exouch Swing_LeftMid_Full; Intentional -1 Heavy Reset back to H1!)
	{
		FAshenComboNode N;
		N.NodeId = TEXT("H3");
		N.DisplayName = TEXT("H3: HEAVY CLEAVE SWEEP");
		N.bIsHeavyNode = true;
		N.SwingVector = EAshenAttackVector::SlashRight;
		N.AnimOverride1P = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_H3_HeavySweepLR.A_John_1P_Exouch_H3_HeavySweepLR")));
		N.NextLightNodeId = TEXT("L1");
		N.NextHeavyNodeId = NAME_None; // intentional reset -> neutral H1!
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
		N.HeavyApexHoldSeconds = 0.30f;
		EnableLinearSwingPath(N);
		AddSwingKey(N, EAshenSwingPhase::Windup,   0.00f, FVector( 41.99f,  29.55f, -16.24f), FVector( 10.68f,  45.33f, -27.52f), FVector(-0.1951f,  0.3818f,  0.9034f), FVector( 0.9679f, -0.0740f,  0.2403f));
		AddSwingKey(N, EAshenSwingPhase::Windup,   0.50f, FVector( 37.17f,   6.57f, -17.63f), FVector( 21.14f,  37.72f, -25.65f), FVector(-0.4095f, -0.3086f,  0.8585f), FVector( 0.8515f, -0.4671f,  0.2382f));
		AddSwingKey(N, EAshenSwingPhase::Windup,   1.00f, FVector( 27.51f, -20.15f, -16.93f), FVector( 31.08f,  14.07f, -17.91f), FVector(-0.7904f, -0.4465f,  0.4194f), FVector( 0.5707f, -0.7856f,  0.2391f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.25f, FVector( 44.52f, -16.29f, -16.81f), FVector( 34.61f,  16.17f, -13.00f), FVector(-0.4949f, -0.7913f,  0.3590f), FVector( 0.8683f, -0.4667f,  0.1682f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.50f, FVector( 63.90f,  34.91f,  -6.58f), FVector( 29.46f,  36.54f,  -2.82f), FVector( 0.5017f, -0.7929f,  0.3460f), FVector( 0.7795f,  0.5878f,  0.2167f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.75f, FVector( 20.76f,  83.66f, -11.96f), FVector( -0.35f,  54.54f,  -6.54f), FVector( 0.8189f, -0.3806f,  0.4297f), FVector( 0.3930f,  0.9173f,  0.0636f));
		AddSwingKey(N, EAshenSwingPhase::Active,   1.00f, FVector( 18.47f,  82.26f, -18.63f), FVector( -4.85f,  55.00f, -11.80f), FVector( 0.8095f, -0.4407f,  0.3879f), FVector( 0.4124f,  0.8971f,  0.1587f));
		AddSwingKey(N, EAshenSwingPhase::Recovery, 0.50f, FVector( 33.77f,  23.62f,  -4.48f), FVector( 12.19f,  48.08f, -20.20f), FVector(-0.0931f,  0.2258f,  0.9697f), FVector( 0.9341f, -0.3174f,  0.1636f));
		AddSwingKey(N, EAshenSwingPhase::Recovery, 1.00f, FVector( 41.99f,  29.55f, -16.25f), FVector( 10.67f,  45.33f, -27.51f), FVector(-0.1951f,  0.3817f,  0.9035f), FVector( 0.9679f, -0.0739f,  0.2402f));
		ComboNodes.Add(MoveTemp(N));
	}

	// [6] Push — Shove out from the raised sword guard (Exouch BlockLoop guard shove)
	{
		FAshenComboNode N;
		N.NodeId = TEXT("Push");
		N.DisplayName = TEXT("PUSH");
		N.bIsHeavyNode = false;
		N.SwingVector = EAshenAttackVector::Push;
		N.AnimOverride = AnimPush;
		N.AnimOverride1P = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_Push.A_John_1P_Exouch_Push")));
		N.NextLightNodeId = TEXT("PushAttack");
		N.NextHeavyNodeId = TEXT("PushAttack");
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
		EnableLinearSwingPath(N);
		AddSwingKey(N, EAshenSwingPhase::Windup,   0.00f, FVector( 28.62f, -10.95f, -19.07f), FVector( 15.50f,  18.02f, -25.25f), FVector( 0.3600f,  0.8838f,  0.2987f), FVector( 0.3395f, -0.4224f,  0.8404f));
		AddSwingKey(N, EAshenSwingPhase::Windup,   0.50f, FVector( 26.19f, -12.31f, -19.05f), FVector( 14.94f,  17.64f, -24.14f), FVector( 0.4101f,  0.8471f,  0.3380f), FVector( 0.3039f, -0.4764f,  0.8251f));
		AddSwingKey(N, EAshenSwingPhase::Windup,   1.00f, FVector( 25.16f, -12.83f, -19.04f), FVector( 14.70f,  17.47f, -23.67f), FVector( 0.4297f,  0.8305f,  0.3543f), FVector( 0.2879f, -0.4980f,  0.8180f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.25f, FVector( 27.87f, -11.37f, -19.02f), FVector( 15.33f,  17.91f, -24.87f), FVector( 0.3758f,  0.8729f,  0.3112f), FVector( 0.3287f, -0.4395f,  0.8359f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.50f, FVector( 33.81f,  -7.50f, -18.60f), FVector( 16.67f,  18.67f, -27.02f), FVector( 0.2356f,  0.9490f,  0.2095f), FVector( 0.4058f, -0.2920f,  0.8661f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.75f, FVector( 39.45f,  -2.77f, -18.47f), FVector( 17.96f,  19.00f, -29.11f), FVector( 0.0700f,  0.9925f,  0.1005f), FVector( 0.4594f, -0.1215f,  0.8799f));
		AddSwingKey(N, EAshenSwingPhase::Active,   1.00f, FVector( 42.38f,   0.20f, -18.64f), FVector( 18.68f,  18.96f, -30.30f), FVector(-0.0316f,  0.9988f,  0.0379f), FVector( 0.4763f, -0.0183f,  0.8791f));
		AddSwingKey(N, EAshenSwingPhase::Recovery, 0.50f, FVector( 36.39f,  -5.49f, -18.48f), FVector( 17.25f,  18.87f, -27.95f), FVector( 0.1643f,  0.9731f,  0.1614f), FVector( 0.4332f, -0.2182f,  0.8745f));
		AddSwingKey(N, EAshenSwingPhase::Recovery, 1.00f, FVector( 28.63f, -10.93f, -19.06f), FVector( 15.50f,  18.03f, -25.24f), FVector( 0.3595f,  0.8839f,  0.2991f), FVector( 0.3394f, -0.4224f,  0.8405f));
		ComboNodes.Add(MoveTemp(N));
	}

	// [7] PushAttack — Lunge Stab out of the Push (Exouch Stab_Left_Full)
	{
		FAshenComboNode N;
		N.NodeId = TEXT("PushAttack");
		N.DisplayName = TEXT("PUSH-ATTACK: STAB");
		N.bIsHeavyNode = false;
		N.SwingVector = EAshenAttackVector::Thrust;
		N.AnimOverride1P = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_PushAttack_Stab.A_John_1P_Exouch_PushAttack_Stab")));
		N.NextLightNodeId = TEXT("L3"); // Light Horizontal Slash
		N.NextHeavyNodeId = TEXT("H3"); // Heavy Cleaving Slash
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
		N.ForwardLungeImpulse = 225.f;
		N.ProceduralWeightScale = 1.25f;
		EnableLinearSwingPath(N);
		AddSwingKey(N, EAshenSwingPhase::Windup,   0.00f, FVector( 41.99f,  29.55f, -16.24f), FVector( 10.68f,  45.33f, -27.52f), FVector(-0.1951f,  0.3818f,  0.9034f), FVector( 0.9679f, -0.0740f,  0.2403f));
		AddSwingKey(N, EAshenSwingPhase::Windup,   0.50f, FVector( 43.10f,  32.75f, -17.70f), FVector( 10.13f,  46.41f, -26.24f), FVector(-0.2298f,  0.0676f,  0.9709f), FVector( 0.9708f, -0.0540f,  0.2335f));
		AddSwingKey(N, EAshenSwingPhase::Windup,   1.00f, FVector( 27.66f, -20.12f, -15.42f), FVector( 35.09f,  15.38f, -16.65f), FVector( 0.9396f,  0.3224f, -0.1145f), FVector( 0.2739f, -0.9094f, -0.3130f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.25f, FVector( 51.51f,  -7.72f, -14.83f), FVector( 39.08f,  26.80f, -15.05f), FVector( 0.9410f,  0.3269f, -0.0871f), FVector( 0.2810f, -0.8986f, -0.3371f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.50f, FVector( 69.17f,   7.37f, -12.42f), FVector( 42.12f,  27.94f, -10.21f), FVector( 0.9441f,  0.3090f, -0.1146f), FVector( 0.2627f, -0.9155f, -0.3049f));
		AddSwingKey(N, EAshenSwingPhase::Active,   0.75f, FVector( 68.99f,   7.15f, -12.57f), FVector( 42.05f,  28.00f, -10.36f), FVector( 0.9429f,  0.3134f, -0.1129f), FVector( 0.2666f, -0.9131f, -0.3086f));
		AddSwingKey(N, EAshenSwingPhase::Active,   1.00f, FVector( 68.82f,   6.80f, -12.73f), FVector( 41.89f,  27.56f,  -9.78f), FVector( 0.9403f,  0.3222f, -0.1099f), FVector( 0.2745f, -0.9086f, -0.3148f));
		AddSwingKey(N, EAshenSwingPhase::Recovery, 0.50f, FVector( 24.24f,  32.24f,  -4.01f), FVector( -0.16f,  49.86f, -23.38f), FVector(-0.3267f,  0.1694f,  0.9298f), FVector( 0.9277f,  0.2456f,  0.2813f));
		AddSwingKey(N, EAshenSwingPhase::Recovery, 1.00f, FVector( 41.99f,  29.55f, -16.25f), FVector( 10.67f,  45.33f, -27.51f), FVector(-0.1951f,  0.3817f,  0.9035f), FVector( 0.9679f, -0.0739f,  0.2402f));
		ComboNodes.Add(MoveTemp(N));
	}

	DefaultLightNodeId = TEXT("L1");
	DefaultHeavyNodeId = TEXT("H1");
	PushNodeId = TEXT("Push");
	PushAttackNodeId = TEXT("PushAttack");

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

FPrimaryAssetId UWeaponDataAsset::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(TEXT("Weapon"), GetFName());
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

int32 UWeaponDataAsset::GetDefaultLightNodeIndex() const
{
	return FindNodeIndexById(DefaultLightNodeId);
}

int32 UWeaponDataAsset::GetDefaultHeavyNodeIndex() const
{
	return FindNodeIndexById(DefaultHeavyNodeId);
}

int32 UWeaponDataAsset::GetPushNodeIndex() const
{
	return FindNodeIndexById(PushNodeId);
}

int32 UWeaponDataAsset::GetPushAttackNodeIndex() const
{
	return FindNodeIndexById(PushAttackNodeId);
}

int32 UWeaponDataAsset::ResolveNextNodeIndex(int32 FromNodeIndex, bool bHeavy) const
{
	const int32 NeutralFallback = bHeavy ? GetDefaultHeavyNodeIndex() : GetDefaultLightNodeIndex();
	if (!ComboNodes.IsValidIndex(FromNodeIndex))
	{
		return ComboNodes.IsValidIndex(NeutralFallback) ? NeutralFallback : INDEX_NONE;
	}

	const FAshenComboNode& Node = ComboNodes[FromNodeIndex];
	const FName EdgeNodeId = bHeavy ? Node.NextHeavyNodeId : Node.NextLightNodeId;
	if (EdgeNodeId.IsNone())
	{
		return ComboNodes.IsValidIndex(NeutralFallback) ? NeutralFallback : INDEX_NONE;
	}
	const int32 EdgeTarget = FindNodeIndexById(EdgeNodeId);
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
	if (!Node.AnimOverride1P.IsNull())
	{
		if (UAnimSequence* Seq1P = Node.AnimOverride1P.LoadSynchronous())
		{
			return Seq1P;
		}
		UE_LOG(LogAshenCombat, Error, TEXT("UWeaponDataAsset::ResolveFirstPersonAnimForNode: Failed to load AnimOverride1P (%s) for node %s"),
			*Node.AnimOverride1P.ToString(), *Node.NodeId.ToString());
	}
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
	if ((Anim1P_GuardIdle.ToSoftObjectPath() == SeqPath)
		|| (Anim1P_LightSlash_L1.ToSoftObjectPath() == SeqPath)
		|| (Anim1P_Kick.ToSoftObjectPath() == SeqPath)
		|| (Anim1P_BlockStart.ToSoftObjectPath() == SeqPath)
		|| (Anim1P_BlockLoop.ToSoftObjectPath() == SeqPath)
		|| (Anim1P_ParrySnap.ToSoftObjectPath() == SeqPath)
		|| (Anim1P_BlockHit_01.ToSoftObjectPath() == SeqPath)
		|| (Anim1P_BlockHit_02.ToSoftObjectPath() == SeqPath))
	{
		return true;
	}
	for (const FAshenComboNode& Node : ComboNodes)
	{
		if (!Node.AnimOverride1P.IsNull() && Node.AnimOverride1P.ToSoftObjectPath() == SeqPath)
		{
			return true;
		}
	}
	return false;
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

float FAshen1PSwingPath::ComputePeakTipSpeedActiveAlpha(float BladeLengthCm) const
{
	if (!bEnabled || Keys.Num() < 2)
	{
		return 0.25f;
	}
	const float SafeLen = FMath::Max(10.f, BladeLengthCm);
	constexpr int32 Steps = 20;
	FAshen1PSwingSample PrevSample;
	if (!Sample(EAshenSwingPhase::Active, 0.f, PrevSample))
	{
		return 0.25f;
	}
	FVector PrevTip = PrevSample.HandCam + PrevSample.BladeUpCam * SafeLen;
	float BestSpeedSq = -1.f;
	float BestAlpha = 0.25f;
	for (int32 Step = 1; Step <= Steps; ++Step)
	{
		const float A = static_cast<float>(Step) / static_cast<float>(Steps);
		FAshen1PSwingSample CurSample;
		if (!Sample(EAshenSwingPhase::Active, A, CurSample))
		{
			continue;
		}
		const FVector CurTip = CurSample.HandCam + CurSample.BladeUpCam * SafeLen;
		const float SpeedSq = (CurTip - PrevTip).SizeSquared();
		if (SpeedSq > BestSpeedSq)
		{
			BestSpeedSq = SpeedSq;
			BestAlpha = (static_cast<float>(Step) - 0.5f) / static_cast<float>(Steps);
		}
		PrevTip = CurTip;
	}
	return FMath::Clamp(BestAlpha, 0.f, 0.85f);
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

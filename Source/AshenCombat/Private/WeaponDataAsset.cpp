// Copyright Ashen Spire. All Rights Reserved.

#include "WeaponDataAsset.h"

UWeaponDataAsset::UWeaponDataAsset()
{
	WeaponDisplayName = FText::FromString(TEXT("Knight's Longsword & Heater Shield"));
	WeaponMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_01.SM_Weapon_KnightLongsword_01")));
	OffhandShieldMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Art/Meshes/Weapons/SM_Shield_KnightHeater_01.SM_Shield_KnightHeater_01")));
	bHasOffhandShield = true;

	// Default FP Skeletal Combat Animations (imported from Blender 5.2 into /Game/Art/Animations/FP_Knight/)
	AnimIdle       = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/FP_Knight/A_FP_Knight_Idle.A_FP_Knight_Idle")));
	AnimSlashLeft  = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/FP_Knight/A_FP_Knight_SlashLeft.A_FP_Knight_SlashLeft")));
	AnimSlashRight = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/FP_Knight/A_FP_Knight_SlashRight.A_FP_Knight_SlashRight")));
	AnimThrust     = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/FP_Knight/A_FP_Knight_Thrust.A_FP_Knight_Thrust")));
	AnimOverhead   = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/FP_Knight/A_FP_Knight_Overhead.A_FP_Knight_Overhead")));
	AnimBlock      = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/FP_Knight/A_FP_Knight_Block.A_FP_Knight_Block")));
	AnimParrySnap  = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Art/Animations/FP_Knight/A_FP_Knight_ParrySnap.A_FP_Knight_ParrySnap")));

	// Slash Left (56f @ 60fps = 0.93s: chambered left <, sweeping horizontal cleave left-to-right)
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

	// Slash Right (56f @ 60fps = 0.93s: chambered right >, sweeping horizontal cleave right-to-left)
	SlashRightProfile = SlashLeftProfile;

	// Thrust (50f @ 60fps = 0.83s: linear armor-gap piercing lunge dead-center down crosshair)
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

	// Overhead (64f @ 60fps = 1.07s: towering Vom Tag crown hoist -> crushing vertical chop)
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

	// Kick (fast close-quarters guard break)
	KickProfile.WindupTime = 0.14f;
	KickProfile.ActiveTime = 0.11f;
	KickProfile.RecoveryTime = 0.24f;
	KickProfile.StaminaCost = 12.f;
	KickProfile.BaseDamage = 8.f;
	KickProfile.PostureDamage = 48.f;
	KickProfile.HitstopSeconds = 0.050f;
	KickProfile.ReachCm = 115.f;
	KickProfile.SweepRadiusCm = 28.f;
	KickProfile.ForwardLungeImpulse = 120.f;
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
	default:                             return SlashLeftProfile;
	}
}

// Copyright Ashen Spire. All Rights Reserved.

#include "AshenEnemyArchetype.h"
#include "Animation/AnimMontage.h"
#include "AshenCombatModule.h"
#include "AshenEnemyVisualProfile.h"
#include "AshenGameplayTags.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

const TCHAR* UAshenEnemyArchetype::FrontlinerPath      = TEXT("/Game/Data/AI/DA_Archetype_Frontliner.DA_Archetype_Frontliner");
const TCHAR* UAshenEnemyArchetype::SkirmisherPath      = TEXT("/Game/Data/AI/DA_Archetype_Skirmisher.DA_Archetype_Skirmisher");
const TCHAR* UAshenEnemyArchetype::FireballMagePath    = TEXT("/Game/Data/AI/DA_Archetype_FireballMage.DA_Archetype_FireballMage");
const TCHAR* UAshenEnemyArchetype::PackSwarmerPath     = TEXT("/Game/Data/AI/DA_Archetype_PackSwarmer.DA_Archetype_PackSwarmer");
const TCHAR* UAshenEnemyArchetype::HeavyBrutePath      = TEXT("/Game/Data/AI/DA_Archetype_HeavyBrute.DA_Archetype_HeavyBrute");
const TCHAR* UAshenEnemyArchetype::DungeonMiniBossPath = TEXT("/Game/Data/AI/DA_Archetype_DungeonMiniBoss.DA_Archetype_DungeonMiniBoss");
const TCHAR* UAshenEnemyArchetype::GoblinSwarmerPath   = TEXT("/Game/Data/AI/DA_Archetype_GoblinSwarmer.DA_Archetype_GoblinSwarmer");
const TCHAR* UAshenEnemyArchetype::GoblinShamanPath    = TEXT("/Game/Data/AI/DA_Archetype_GoblinShaman.DA_Archetype_GoblinShaman");

namespace
{
	constexpr float MinHumanReactionDelaySec = 0.15f;

	bool IsValidAIRoleTag(const FGameplayTag& Tag)
	{
		return Tag == AshenGameplayTags::AI_Role_Frontliner
			|| Tag == AshenGameplayTags::AI_Role_Skirmisher
			|| Tag == AshenGameplayTags::AI_Role_Ranged
			|| Tag == AshenGameplayTags::AI_Role_Support;
	}

	bool IsUnitInterval(float V)
	{
		return V >= 0.f && V <= 1.f;
	}
}

bool FAshenArchetypeStatContext::IsNeutral() const
{
	return FMath::IsNearlyZero(AggressionBonus) && FMath::IsNearlyZero(DefenseBonus)
		&& FMath::IsNearlyEqual(AttackCadenceMultiplier, 1.f) && FMath::IsNearlyZero(ComboChanceBonus)
		&& FMath::IsNearlyZero(FeintChanceBonus) && RecentFlinches == 0;
}

FAshenEffectiveTemperament UAshenEnemyArchetype::EvaluateTemperament(const FAshenArchetypeStatContext& StatCtx) const
{
	FAshenEffectiveTemperament Out;
	const float A = FMath::Clamp(Aggression + StatCtx.AggressionBonus, 0.f, 1.f);
	const float D = FMath::Clamp(Defense + StatCtx.DefenseBonus, 0.f, 1.f);
	Out.Aggression = A;
	Out.Defense = D;

	// Cadence: relentless (A=1) fighters re-engage in 0.25-0.50 s, patient (A=0) ones in 1.30-2.00 s.
	const float Cadence = FMath::Max(0.25f, StatCtx.AttackCadenceMultiplier);
	Out.AttackCooldownMinSec = FMath::Lerp(1.30f, 0.25f, A) / Cadence;
	Out.AttackCooldownMaxSec = FMath::Lerp(2.00f, 0.50f, A) / Cadence;

	// Offense scales with Aggression (floor keeps authored weights meaningful for calm fighters).
	const float OffenseScale = 0.4f + 0.6f * A;
	Out.MaxComboLength = FMath::Clamp(MaxComboLength, 1, 4);
	Out.ComboContinueChance = (Out.MaxComboLength > 1) ? FMath::Clamp(ComboWeight * OffenseScale + StatCtx.ComboChanceBonus, 0.f, 1.f) : 0.f;
	Out.FeintChance = FMath::Clamp(FeintWeight * OffenseScale + StatCtx.FeintChanceBonus, 0.f, 1.f);
	Out.GapCloserEagerness = FMath::Clamp(GapCloserWeight * (0.3f + 0.7f * A), 0.f, 1.f);

	// Defense scales with Defense. Fighters with BlockWeight 0 (trolls, hounds) never block, even under pressure.
	const float DefenseScale = 0.3f + 0.7f * D;
	const float BaseBlock = BlockWeight * DefenseScale;
	const float Pressure = (BlockWeight > 0.f) ? PressureBlockChancePerFlinch * static_cast<float>(FMath::Max(0, StatCtx.RecentFlinches)) : 0.f;
	Out.ReactiveBlockChance = FMath::Clamp(BaseBlock + Pressure, 0.f, 1.f);
	Out.PostAttackBlockChance = FMath::Clamp(BlockWeight * 0.6f * D, 0.f, 1.f);
	Out.DodgeChance = FMath::Clamp(DodgeWeight * DefenseScale, 0.f, 1.f);
	Out.BlockHoldSec = FMath::Lerp(0.55f, 1.10f, D);
	return Out;
}

float UAshenEnemyArchetype::GetMeleeReachCm() const
{
	float Reach = 0.f;
	for (const FAshenArchetypeAttack& Atk : Attacks)
	{
		if (!Atk.bIsGapCloser)
		{
			Reach = FMath::Max(Reach, Atk.RangeMaxCm);
		}
	}
	return Reach;
}

bool UAshenEnemyArchetype::Validate(FString& OutError) const
{
	if (!RoleTag.IsValid() || !IsValidAIRoleTag(RoleTag))
	{
		OutError = FString::Printf(TEXT("Invalid RoleTag '%s' (expected AI.Role.Frontliner|Skirmisher|Ranged|Support)"),
			*RoleTag.ToString());
		return false;
	}

	if (PreferredSpacingMinCm < 0.f || PreferredSpacingMaxCm <= PreferredSpacingMinCm)
	{
		OutError = FString::Printf(TEXT("Invalid spacing range [%.1f, %.1f] cm"),
			PreferredSpacingMinCm, PreferredSpacingMaxCm);
		return false;
	}

	if (ReactionDelayMinSec < MinHumanReactionDelaySec)
	{
		OutError = FString::Printf(TEXT("ReactionDelayMinSec (%.3f s) must be >= %.2f s (no frame-1 input reading)"),
			ReactionDelayMinSec, MinHumanReactionDelaySec);
		return false;
	}

	if (ReactionDelayMaxSec < ReactionDelayMinSec)
	{
		OutError = FString::Printf(TEXT("ReactionDelayMaxSec (%.3f s) < ReactionDelayMinSec (%.3f s)"),
			ReactionDelayMaxSec, ReactionDelayMinSec);
		return false;
	}

	if (PackSkirmish.bEnabled)
	{
		const FAshenPackSkirmishTuning& K = PackSkirmish;
		const struct { const TCHAR* Name; float Min; float Max; } Ranges[] = {
			{ TEXT("RingRadiusCm"), K.RingRadiusMinCm, K.RingRadiusMaxCm }, { TEXT("RingRerollSec"), K.RingRerollSecMin, K.RingRerollSecMax },
			{ TEXT("OrbitFlipSec"), K.OrbitFlipSecMin, K.OrbitFlipSecMax }, { TEXT("FeintIntervalSec"), K.FeintIntervalSecMin, K.FeintIntervalSecMax },
			{ TEXT("FacingOffsetDeg"), K.FacingOffsetDegMin, K.FacingOffsetDegMax }, { TEXT("FacingRerollSec"), K.FacingRerollSecMin, K.FacingRerollSecMax },
			{ TEXT("EngageStrikes"), static_cast<float>(K.EngageStrikesMin), static_cast<float>(K.EngageStrikesMax) },
			{ TEXT("EngageCooldownSec"), K.EngageCooldownSecMin, K.EngageCooldownSecMax } };
		for (const auto& R : Ranges)
		{
			if (R.Min > R.Max)
			{
				OutError = FString::Printf(TEXT("PackSkirmish %s min %.2f > max %.2f"), R.Name, R.Min, R.Max);
				return false;
			}
		}
		if (K.RingRadiusMinCm <= PreferredSpacingMaxCm)
		{
			OutError = FString::Printf(TEXT("PackSkirmish ring (%.0f cm) must sit outside the strike spacing (%.0f cm)"), K.RingRadiusMinCm, PreferredSpacingMaxCm);
			return false;
		}
	}

	if (!IsUnitInterval(Courage))
	{
		OutError = FString::Printf(TEXT("Courage (%.2f) out of [0, 1]"), Courage);
		return false;
	}

	const struct { const TCHAR* Name; float Value; } UnitFields[] = {
		{ TEXT("Aggression"), Aggression }, { TEXT("Defense"), Defense },
		{ TEXT("ComboWeight"), ComboWeight }, { TEXT("FeintWeight"), FeintWeight },
		{ TEXT("GapCloserWeight"), GapCloserWeight }, { TEXT("BlockWeight"), BlockWeight },
		{ TEXT("DodgeWeight"), DodgeWeight }, { TEXT("PressureBlockChancePerFlinch"), PressureBlockChancePerFlinch }
	};
	for (const auto& Field : UnitFields)
	{
		if (!IsUnitInterval(Field.Value))
		{
			OutError = FString::Printf(TEXT("%s (%.3f) out of [0, 1]"), Field.Name, Field.Value);
			return false;
		}
	}

	if (MaxComboLength < 1 || MaxComboLength > 4)
	{
		OutError = FString::Printf(TEXT("MaxComboLength (%d) out of [1, 4]"), MaxComboLength);
		return false;
	}

	if (PoisePolicy.MaxConsecutiveFlinches < 0 || PoisePolicy.FlinchWindowSec <= 0.f || PoisePolicy.PoiseSec < 0.f
		|| (PoisePolicy.bFlinchesOnLight && PoisePolicy.MaxConsecutiveFlinches < 1))
	{
		OutError = TEXT("Invalid PoisePolicy (FlinchWindowSec > 0, PoiseSec >= 0, and MaxConsecutiveFlinches >= 1 whenever light hits flinch)");
		return false;
	}

	if (TellLeadSec < 0.f || FeintWindupFraction <= 0.f || FeintWindupFraction >= 1.f)
	{
		OutError = FString::Printf(TEXT("Invalid timing (TellLeadSec %.3f >= 0, FeintWindupFraction %.3f in (0,1))"), TellLeadSec, FeintWindupFraction);
		return false;
	}

	if (MaxHealth <= 0.f || MaxPosture <= 0.f || MaxStamina <= 0.f || Strength <= 0.f || Dexterity <= 0.f
		|| PostureRegen < 0.f || PostureBreakDuration <= 0.f)
	{
		OutError = TEXT("Vitals must be positive (MaxHealth, MaxPosture, MaxStamina, Strength, Dexterity, PostureBreakDuration; PostureRegen >= 0)");
		return false;
	}

	if (TurnInPlace.bEnabled)
	{
		const FAshenTurnInPlaceTuning& T = TurnInPlace;
		if (!(T.ThresholdDeg > 0.f && T.ThresholdDeg < T.Use180AboveDeg && T.Use180AboveDeg < 180.f) || !(T.MaxSpeedCmS > 0.f)
			|| T.Left90.IsNull() || T.Right90.IsNull() || T.Left180.IsNull() || T.Right180.IsNull())
		{
			OutError = FString::Printf(TEXT("TurnInPlace needs 0 < ThresholdDeg (%.1f) < Use180AboveDeg (%.1f) < 180, MaxSpeedCmS > 0 (%.1f) and all four montages"),
				T.ThresholdDeg, T.Use180AboveDeg, T.MaxSpeedCmS);
			return false;
		}
	}

	if (WalkSpeed <= 0.f || ChaseSpeed < WalkSpeed)
	{
		OutError = FString::Printf(TEXT("Invalid movement speeds (WalkSpeed %.1f > 0, ChaseSpeed %.1f >= WalkSpeed)"), WalkSpeed, ChaseSpeed);
		return false;
	}

	if (AttackSpeedScale < 0.5f || AttackSpeedScale > 2.f || DamageMultiplier < 0.f || PostureDamageMultiplier < 0.f)
	{
		OutError = FString::Printf(TEXT("Invalid combat scaling (AttackSpeedScale %.2f in [0.5, 2], multipliers >= 0)"), AttackSpeedScale);
		return false;
	}

	if (MeshScale < 0.75f || MeshScale > 1.35f)
	{
		OutError = FString::Printf(TEXT("MeshScale (%.2f) out of [0.75, 1.35]"), MeshScale);
		return false;
	}

	if (bIsRangedCaster)
	{
		const bool bAllowedCasterRole = (EnemyRole == EAshenEnemyRole::RivalPyromancer)
			|| (EnemyRole == EAshenEnemyRole::Goblin && !VisualProfile.IsNull());
		if (!bAllowedCasterRole || PreferredSlot != EAshenSlotKind::Ranged)
		{
			OutError = TEXT("bIsRangedCaster requires RivalPyromancer or VisualProfile-backed Goblin and PreferredSlot=Ranged");
			return false;
		}
		if (EnemyRole == EAshenEnemyRole::Goblin)
		{
			const UAshenEnemyVisualProfile* VP = VisualProfile.LoadSynchronous();
			if (!VP || !VP->bHasStaffTipEmberLight || VP->MontageCastSpell.IsNull())
			{
				OutError = TEXT("Goblin ranged caster VisualProfile must enable bHasStaffTipEmberLight and bind MontageCastSpell");
				return false;
			}
			if (bHasPackRallyBuff && VP->MontageRally.IsNull())
			{
				OutError = TEXT("Goblin caster with bHasPackRallyBuff=true must bind MontageRally on its VisualProfile");
				return false;
			}
		}
		if (RangedCastMinCm <= RushDistanceCm * 0.5f || RangedCastMaxCm <= RangedCastMinCm
			|| RangedCastCooldownMinSec <= 0.f || RangedCastCooldownMaxSec < RangedCastCooldownMinSec
			|| RangedSpreadDeg < 0.f || RangedSplashDamage < 0.f || RangedSplashPostureDamage < 0.f
			|| RangedSplashRadiusCm < 0.f || RangedSplashKnockdownForce < 0.f
			|| RangedSplashAllyDamageMultiplier < 0.f || RangedSplashAllyDamageMultiplier > 1.f)
		{
			OutError = FString::Printf(TEXT("Invalid ranged band (Min %.1f, Max %.1f, Rush %.1f, Cooldown [%.2f, %.2f], Spread %.1f)"),
				RangedCastMinCm, RangedCastMaxCm, RushDistanceCm, RangedCastCooldownMinSec, RangedCastCooldownMaxSec, RangedSpreadDeg);
			return false;
		}
	}

	if (bHasPackRallyBuff)
	{
		if (RallyCooldownSec <= 0.f || RallyRadiusCm < 100.f || RallyDurationSec <= 0.f
			|| RallyMoveSpeedMultiplier < 1.f || RallyAttackSpeedMultiplier < 1.f)
		{
			OutError = FString::Printf(TEXT("Invalid PackRally config (Cooldown %.2f, Radius %.1f, Dur %.2f, Mults %.2f/%.2f)"),
				RallyCooldownSec, RallyRadiusCm, RallyDurationSec, RallyMoveSpeedMultiplier, RallyAttackSpeedMultiplier);
			return false;
		}
	}

	if (Attacks.Num() == 0)
	{
		OutError = TEXT("Archetype must define at least one attack");
		return false;
	}

	for (int32 i = 0; i < Attacks.Num(); ++i)
	{
		const FAshenArchetypeAttack& Atk = Attacks[i];
		if (!Atk.AttackTag.IsValid())
		{
			OutError = FString::Printf(TEXT("Attack[%d] has invalid AttackTag"), i);
			return false;
		}
		if (Atk.RangeMinCm < 0.f || Atk.RangeMaxCm <= Atk.RangeMinCm)
		{
			OutError = FString::Printf(TEXT("Attack[%d] '%s' has invalid range [%.1f, %.1f]"),
				i, *Atk.AttackTag.ToString(), Atk.RangeMinCm, Atk.RangeMaxCm);
			return false;
		}
		if (Atk.CooldownSec <= 0.f)
		{
			OutError = FString::Printf(TEXT("Attack[%d] '%s' must have CooldownSec > 0"),
				i, *Atk.AttackTag.ToString());
			return false;
		}
		if (Atk.SelectionWeight < 0.f)
		{
			OutError = FString::Printf(TEXT("Attack[%d] '%s' must have SelectionWeight >= 0"),
				i, *Atk.AttackTag.ToString());
			return false;
		}
		if (Atk.FriendlyFireSplashRadiusCm < 0.f || Atk.ProjectileCorridorRadiusCm < 0.f)
		{
			OutError = FString::Printf(TEXT("Attack[%d] '%s' must have non-negative FriendlyFireSplashRadiusCm (%.1f) and ProjectileCorridorRadiusCm (%.1f)"),
				i, *Atk.AttackTag.ToString(), Atk.FriendlyFireSplashRadiusCm, Atk.ProjectileCorridorRadiusCm);
			return false;
		}
	}

	OutError.Empty();
	return true;
}

FPrimaryAssetId UAshenEnemyArchetype::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(TEXT("EnemyArchetype"), GetFName());
}

const TCHAR* UAshenEnemyArchetype::GetDefaultPathForRole(EAshenEnemyRole Role)
{
	switch (Role)
	{
	case EAshenEnemyRole::RivalSwordsman:  return FrontlinerPath;
	case EAshenEnemyRole::RivalPyromancer: return FireballMagePath;
	case EAshenEnemyRole::PackSwarmer:     return PackSwarmerPath;
	case EAshenEnemyRole::HeavyBrute:      return HeavyBrutePath;
	case EAshenEnemyRole::DungeonMiniBoss: return DungeonMiniBossPath;
	case EAshenEnemyRole::Goblin:          return GoblinSwarmerPath;
	default:
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenEnemyArchetype::GetDefaultPathForRole: unhandled EAshenEnemyRole %d (no silent fallback)."), static_cast<int32>(Role));
		return TEXT("");
	}
}

UAshenEnemyArchetype* UAshenEnemyArchetype::LoadDefaultForRole(EAshenEnemyRole Role)
{
	const TCHAR* Path = GetDefaultPathForRole(Role);
	if (!Path || !Path[0])
	{
		return nullptr;
	}
	UAshenEnemyArchetype* Arch = LoadObject<UAshenEnemyArchetype>(nullptr, Path);
	if (!Arch)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenEnemyArchetype: missing required archetype DataAsset '%s' for role %d (run tools/ue5_build_enemy_ai_assets.py; no silent fallback)."),
			Path, static_cast<int32>(Role));
		return nullptr;
	}
	FString Err;
	if (!Arch->Validate(Err))
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenEnemyArchetype: on-disk archetype '%s' failed Validate(): %s"), Path, *Err);
		return nullptr;
	}
	return Arch;
}

#if WITH_EDITOR
EDataValidationResult UAshenEnemyArchetype::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	FString Err;
	if (!Validate(Err))
	{
		Context.AddError(FText::FromString(Err));
		return EDataValidationResult::Invalid;
	}
	return Result;
}
#endif

EAshenTurnInPlaceChoice FAshenTurnInPlaceTuning::Select(float DeltaYawDeg) const
{
	const float Delta = FRotator::NormalizeAxis(DeltaYawDeg);
	const float Abs = FMath::Abs(Delta);
	if (!bEnabled || Abs <= ThresholdDeg)
	{
		return EAshenTurnInPlaceChoice::None;
	}
	if (Abs >= Use180AboveDeg)
	{
		return Delta > 0.f ? EAshenTurnInPlaceChoice::Right180 : EAshenTurnInPlaceChoice::Left180;
	}
	return Delta > 0.f ? EAshenTurnInPlaceChoice::Right90 : EAshenTurnInPlaceChoice::Left90;
}

const TSoftObjectPtr<UAnimMontage>& FAshenTurnInPlaceTuning::MontageFor(EAshenTurnInPlaceChoice Choice) const
{
	static const TSoftObjectPtr<UAnimMontage> NoMontage;
	switch (Choice)
	{
	case EAshenTurnInPlaceChoice::Left90:   return Left90;
	case EAshenTurnInPlaceChoice::Right90:  return Right90;
	case EAshenTurnInPlaceChoice::Left180:  return Left180;
	case EAshenTurnInPlaceChoice::Right180: return Right180;
	default:                                return NoMontage;
	}
}

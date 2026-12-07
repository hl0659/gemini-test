// Copyright Ashen Spire. All Rights Reserved.

#include "AshenEnemyArchetype.h"
#include "AshenGameplayTags.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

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

	if (Courage < 0.f || Courage > 1.f)
	{
		OutError = FString::Printf(TEXT("Courage (%.2f) out of [0, 1]"), Courage);
		return false;
	}

	if (PoisePolicy.MaxConsecutiveFlinches < 1 || PoisePolicy.FlinchWindowSec <= 0.f)
	{
		OutError = TEXT("Invalid PoisePolicy (MaxConsecutiveFlinches >= 1 and FlinchWindowSec > 0 required)");
		return false;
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
	}

	OutError.Empty();
	return true;
}

FPrimaryAssetId UAshenEnemyArchetype::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(TEXT("EnemyArchetype"), GetFName());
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

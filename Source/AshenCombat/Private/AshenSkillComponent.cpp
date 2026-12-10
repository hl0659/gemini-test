// Copyright Ashen Spire. All Rights Reserved.

#include "AshenSkillComponent.h"
#include "AbilitySystemComponent.h"
#include "AshenAttributeSet.h"
#include "AshenCombatComponent.h"
#include "AshenGameplayAbility.h"
#include "AshenGameplayTags.h"
#include "GameplayEffect.h"

UAshenSkillComponent::UAshenSkillComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UAshenSkillComponent::InitializeSkills(UAbilitySystemComponent* InASC, UAshenAttributeSet* InAttributes, UAshenCombatComponent* InCombat)
{
	ASC = InASC;
	Attributes = InAttributes;
	CombatComponent = InCombat;

	if (!ActiveLoadout)
	{
		ActiveLoadout = NewObject<UAshenSkillLoadoutDataAsset>(this, TEXT("DefaultKnightElementalistLoadout"));
		ActiveLoadout->InitializeDefaultKnightElementalistDraft();
	}

	RefreshGrantedAbilities();
}

void UAshenSkillComponent::RefreshGrantedAbilities()
{
	if (!ASC || !ActiveLoadout)
	{
		return;
	}

	const EAshenSkillSlot AllSlots[] =
	{
		EAshenSkillSlot::MainSkill1,
		EAshenSkillSlot::MainSkill2,
		EAshenSkillSlot::SubclassSkill,
		EAshenSkillSlot::ComboSkill
	};

	for (EAshenSkillSlot Slot : AllSlots)
	{
		GrantSlotAbility(Slot, ActiveLoadout->GetSkillForSlot(Slot));
	}
	SyncBattleSurgeConfig();
}

bool UAshenSkillComponent::EquipSkillInSlot(EAshenSkillSlot Slot, UAshenSkillDataAsset* NewSkill)
{
	if (!ActiveLoadout)
	{
		ActiveLoadout = NewObject<UAshenSkillLoadoutDataAsset>(this, TEXT("RuntimeSkillLoadout"));
	}

	if (!ActiveLoadout->SetSkillForSlot(Slot, NewSkill))
	{
		return false;
	}

	if (ASC)
	{
		GrantSlotAbility(Slot, NewSkill);
	}
	SyncBattleSurgeConfig();
	return true;
}

void UAshenSkillComponent::SyncBattleSurgeConfig()
{
	if (!CombatComponent)
	{
		return;
	}

	const UAshenSkillDataAsset* SurgeSkill = nullptr;
	if (ActiveLoadout)
	{
		const EAshenSkillSlot AllSlots[] =
		{
			EAshenSkillSlot::MainSkill1,
			EAshenSkillSlot::MainSkill2,
			EAshenSkillSlot::SubclassSkill,
			EAshenSkillSlot::ComboSkill
		};
		for (EAshenSkillSlot Slot : AllSlots)
		{
			const UAshenSkillDataAsset* Candidate = ActiveLoadout->GetSkillForSlot(Slot);
			if (Candidate && Candidate->AbilityClass == UAshenGA_BattleSurge::StaticClass())
			{
				SurgeSkill = Candidate;
				break;
			}
		}
	}

	if (SurgeSkill)
	{
		CombatComponent->ConfigureBattleSurge(
			true,
			SurgeSkill->BattleSurgeMaxMeter,
			SurgeSkill->BattleSurgeGainPerEvent,
			SurgeSkill->EffectDuration,
			SurgeSkill->BattleSurgeSpeedBonus);
	}
	else
	{
		CombatComponent->ConfigureBattleSurge(false);
	}
}

void UAshenSkillComponent::GrantSlotAbility(EAshenSkillSlot Slot, UAshenSkillDataAsset* SkillData)
{
	ClearSlotAbility(Slot);

	// Ability specs are granted by the server and replicated by the ASC; a client-side GiveAbility is an engine error.
	if (!ASC || !SkillData || !SkillData->AbilityClass || !ASC->IsOwnerActorAuthoritative())
	{
		return;
	}

	FGameplayAbilitySpec Spec(SkillData->AbilityClass, 1, static_cast<int32>(Slot), SkillData);
	const FGameplayAbilitySpecHandle Handle = ASC->GiveAbility(Spec);
	if (Handle.IsValid())
	{
		SlotAbilityHandles.Add(Slot, Handle);
	}
}

void UAshenSkillComponent::ClearSlotAbility(EAshenSkillSlot Slot)
{
	if (!ASC)
	{
		SlotAbilityHandles.Remove(Slot);
		return;
	}

	if (const FGameplayAbilitySpecHandle* Existing = SlotAbilityHandles.Find(Slot))
	{
		if (Existing->IsValid())
		{
			ASC->ClearAbility(*Existing);
		}
		SlotAbilityHandles.Remove(Slot);
	}
}

void UAshenSkillComponent::ResetAllSkillsAndCooldowns()
{
	if (ASC)
	{
		// Cancel any active abilities from our 4 slots
		for (const TPair<EAshenSkillSlot, FGameplayAbilitySpecHandle>& Pair : SlotAbilityHandles)
		{
			if (Pair.Value.IsValid())
			{
				ASC->CancelAbilityHandle(Pair.Value);
			}
		}

		// Clear all 4 slot cooldown GameplayEffects
		FGameplayTagContainer CooldownTags;
		CooldownTags.AddTag(AshenGameplayTags::Cooldown_Skill_Main1);
		CooldownTags.AddTag(AshenGameplayTags::Cooldown_Skill_Main2);
		CooldownTags.AddTag(AshenGameplayTags::Cooldown_Skill_Subclass);
		CooldownTags.AddTag(AshenGameplayTags::Cooldown_Skill_Combo);
		if (ActiveLoadout)
		{
			const EAshenSkillSlot AllSlots[] = { EAshenSkillSlot::MainSkill1, EAshenSkillSlot::MainSkill2, EAshenSkillSlot::SubclassSkill, EAshenSkillSlot::ComboSkill };
			for (EAshenSkillSlot Slot : AllSlots)
			{
				if (const UAshenSkillDataAsset* Skill = ActiveLoadout->GetSkillForSlot(Slot))
				{
					if (Skill->CooldownTag.IsValid())
					{
						CooldownTags.AddTag(Skill->CooldownTag);
					}
				}
			}
		}
		ASC->RemoveActiveEffectsWithGrantedTags(CooldownTags);
	}

	ActiveTickingAbilities.Reset();
	ExitSpellbookChannel();
	LastSkillEventText.Reset();
	LastSkillEventAge = 99.f;
}

bool UAshenSkillComponent::EnterSpellbookChannel(EAshenSkillSlot Slot)
{
	const UAshenSkillDataAsset* Skill = GetEquippedSkill(Slot);
	if (!Skill || Skill->TriggerMode != EAshenSkillTriggerMode::ChannelSpellbook)
	{
		return false;
	}

	if (ActiveLoadout && ActiveLoadout->CasterWiring == EAshenCasterWiring::PureMartial)
	{
		RecordSkillEvent(TEXT("NOT WIRED FOR SPELLCASTING"));
		return false;
	}

	bIsChannelingSpellbook = true;
	ChanneledSpellSlot = Slot;
	RecordSkillEvent(FString::Printf(TEXT("CHANNELING %s (LMB/RMB TO CAST)"), *Skill->ShortHUDLabel));
	return true;
}

void UAshenSkillComponent::ExitSpellbookChannel()
{
	bIsChannelingSpellbook = false;
}

bool UAshenSkillComponent::TryRouteChanneledCastInput(bool bPrimaryCast, bool /*bIsHeavyOrHeld*/)
{
	if (!bIsChannelingSpellbook || !ASC)
	{
		return false;
	}

	// RMB exits channel if the slot doesn't consume secondary casts; LMB fires the channeled grimoire ability
	const FGameplayAbilitySpecHandle* Handle = SlotAbilityHandles.Find(ChanneledSpellSlot);
	if (!Handle || !Handle->IsValid())
	{
		ExitSpellbookChannel();
		return false;
	}

	if (!bPrimaryCast)
	{
		ExitSpellbookChannel();
		RecordSkillEvent(TEXT("CHANNEL DISMISSED"));
		return true;
	}

	return ASC->TryActivateAbility(*Handle);
}

bool UAshenSkillComponent::HandleSkillPressed(EAshenSkillSlot Slot)
{
	if (!ASC)
	{
		return false;
	}

	if (const UAshenSkillDataAsset* Skill = GetEquippedSkill(Slot))
	{
		if (Skill->TriggerMode == EAshenSkillTriggerMode::ChannelSpellbook)
		{
			if (bIsChannelingSpellbook && ChanneledSpellSlot == Slot)
			{
				ExitSpellbookChannel();
				RecordSkillEvent(TEXT("CHANNEL DISMISSED"));
				return true;
			}
			return EnterSpellbookChannel(Slot);
		}
	}

	// Activating a direct martial/active skill cleanly drops any open spellbook stance
	if (bIsChannelingSpellbook)
	{
		ExitSpellbookChannel();
	}

	const FGameplayAbilitySpecHandle* Handle = SlotAbilityHandles.Find(Slot);
	if (!Handle || !Handle->IsValid())
	{
		return false;
	}

	FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(*Handle);
	if (!Spec)
	{
		return false;
	}

	Spec->InputPressed = true;
	if (Spec->IsActive())
	{
		ASC->AbilitySpecInputPressed(*Spec);
		return false;
	}

	const bool bActivated = ASC->TryActivateAbility(*Handle);
	if (!bActivated)
	{
		Spec->InputPressed = false;
		if (const UAshenSkillDataAsset* Skill = GetEquippedSkill(Slot))
		{
			const float CdRem = GetSlotCooldownRemaining(Slot);
			if (CdRem > 0.05f)
			{
				RecordSkillEvent(FString::Printf(TEXT("%s ON COOLDOWN (%.1fs)"), *Skill->ShortHUDLabel, CdRem));
			}
			else if (Attributes)
			{
				if (Skill->ResourceType == EAshenSkillResourceType::Mana && Attributes->GetMana() < Skill->ResourceCost)
				{
					RecordSkillEvent(TEXT("NOT ENOUGH MANA"));
				}
				else if (Skill->ResourceType == EAshenSkillResourceType::Stamina && Attributes->GetStamina() < Skill->ResourceCost)
				{
					RecordSkillEvent(TEXT("NOT ENOUGH STAMINA"));
				}
			}
		}
	}
	return bActivated;
}

void UAshenSkillComponent::HandleSkillReleased(EAshenSkillSlot Slot)
{
	if (!ASC)
	{
		return;
	}

	const FGameplayAbilitySpecHandle* Handle = SlotAbilityHandles.Find(Slot);
	if (!Handle || !Handle->IsValid())
	{
		return;
	}

	if (FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(*Handle))
	{
		Spec->InputPressed = false;
		if (Spec->IsActive())
		{
			ASC->AbilitySpecInputReleased(*Spec);
		}
	}
}

void UAshenSkillComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	LastSkillEventAge += DeltaTime;

	// Copy list before ticking so EndAbility -> UnregisterActiveAbility is always safe
	TArray<TWeakObjectPtr<UAshenGameplayAbility>> Snapshot = ActiveTickingAbilities;
	for (const TWeakObjectPtr<UAshenGameplayAbility>& WeakAbility : Snapshot)
	{
		if (UAshenGameplayAbility* Ability = WeakAbility.Get())
		{
			if (Ability->IsActive())
			{
				Ability->TickSkill(DeltaTime);
			}
		}
	}

	ActiveTickingAbilities.RemoveAll([](const TWeakObjectPtr<UAshenGameplayAbility>& WeakAbility)
	{
		return !WeakAbility.IsValid() || !WeakAbility->IsActive();
	});
}

void UAshenSkillComponent::RegisterActiveAbility(UAshenGameplayAbility* Ability)
{
	if (Ability && !ActiveTickingAbilities.Contains(Ability))
	{
		ActiveTickingAbilities.Add(Ability);
	}
}

void UAshenSkillComponent::UnregisterActiveAbility(UAshenGameplayAbility* Ability)
{
	ActiveTickingAbilities.Remove(Ability);
}

void UAshenSkillComponent::NotifyCameraImpulse(float PitchDeg, float RollDeg, float FOVImpulse)
{
	OnSkillCameraImpulse.Broadcast(PitchDeg, RollDeg, FOVImpulse);
}

void UAshenSkillComponent::RecordSkillEvent(const FString& Banner)
{
	LastSkillEventText = Banner;
	LastSkillEventAge = 0.f;
	if (CombatComponent)
	{
		CombatComponent->RecordCombatEvent(Banner);
	}
}

UAshenSkillDataAsset* UAshenSkillComponent::GetEquippedSkill(EAshenSkillSlot Slot) const
{
	return ActiveLoadout ? ActiveLoadout->GetSkillForSlot(Slot) : nullptr;
}

FGameplayAbilitySpecHandle UAshenSkillComponent::GetAbilityHandle(EAshenSkillSlot Slot) const
{
	if (const FGameplayAbilitySpecHandle* Found = SlotAbilityHandles.Find(Slot))
	{
		return *Found;
	}
	return FGameplayAbilitySpecHandle();
}

UAshenGameplayAbility* UAshenSkillComponent::FindActiveInstanceForSlot(EAshenSkillSlot Slot) const
{
	if (!ASC)
	{
		return nullptr;
	}
	const FGameplayAbilitySpecHandle* Handle = SlotAbilityHandles.Find(Slot);
	if (!Handle || !Handle->IsValid())
	{
		return nullptr;
	}
	const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(*Handle);
	if (!Spec || !Spec->IsActive())
	{
		return nullptr;
	}
	return Cast<UAshenGameplayAbility>(Spec->GetPrimaryInstance());
}

float UAshenSkillComponent::GetSlotCooldownRemaining(EAshenSkillSlot Slot, float* OutTotalDuration) const
{
	if (OutTotalDuration)
	{
		*OutTotalDuration = 0.f;
	}
	if (!ASC)
	{
		return 0.f;
	}

	const UAshenSkillDataAsset* Skill = GetEquippedSkill(Slot);
	const FGameplayTag CdTag = (Skill && Skill->CooldownTag.IsValid())
		? Skill->CooldownTag
		: UAshenSkillLoadoutDataAsset::GetDefaultCooldownTagForSlot(Slot);

	const FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(FGameplayTagContainer(CdTag));
	const TArray<TPair<float, float>> RemainingAndDuration = ASC->GetActiveEffectsTimeRemainingAndDuration(Query);

	float MaxRemaining = 0.f;
	float MatchingDuration = Skill ? Skill->CooldownSeconds : 0.f;
	for (const TPair<float, float>& Entry : RemainingAndDuration)
	{
		if (Entry.Key > MaxRemaining)
		{
			MaxRemaining = Entry.Key;
			MatchingDuration = FMath::Max(Entry.Value, MatchingDuration);
		}
	}

	if (OutTotalDuration)
	{
		*OutTotalDuration = MatchingDuration;
	}
	return MaxRemaining;
}

FAshenSkillSlotHUDState UAshenSkillComponent::GetSlotHUDState(EAshenSkillSlot Slot) const
{
	FAshenSkillSlotHUDState State;
	State.Slot = Slot;
	State.KeyLabel = UAshenSkillLoadoutDataAsset::GetKeyLabelForSlot(Slot);
	State.RoleLabel = UAshenSkillLoadoutDataAsset::GetRoleLabelForSlot(Slot);

	const UAshenSkillDataAsset* Skill = GetEquippedSkill(Slot);
	if (!Skill)
	{
		return State;
	}

	State.bHasSkill = true;
	State.SkillName = Skill->ShortHUDLabel.IsEmpty() ? Skill->DisplayName.ToString() : Skill->ShortHUDLabel;
	State.AccentColor = Skill->AccentColor;
	State.ResourceType = Skill->ResourceType;
	State.ResourceCost = Skill->ResourceCost;

	if (Attributes)
	{
		if (Skill->ResourceType == EAshenSkillResourceType::Stamina)
		{
			State.bHasEnoughResource = Attributes->GetStamina() >= Skill->ResourceCost;
		}
		else if (Skill->ResourceType == EAshenSkillResourceType::Mana)
		{
			State.bHasEnoughResource = Attributes->GetMana() >= Skill->ResourceCost;
		}
	}

	float CdTotal = Skill->CooldownSeconds;
	State.CooldownRemaining = GetSlotCooldownRemaining(Slot, &CdTotal);
	State.CooldownTotal = FMath::Max(CdTotal, Skill->CooldownSeconds);

	State.bIsChannelingSpellbook = (bIsChannelingSpellbook && ChanneledSpellSlot == Slot);

	if (const UAshenGameplayAbility* ActiveInst = FindActiveInstanceForSlot(Slot))
	{
		State.bIsCharging = ActiveInst->IsChargingSkill();
		State.ChargeAlpha = ActiveInst->GetChargeAlpha();
		State.bIsActive = ActiveInst->IsInActiveDuration();
		State.ActiveRemaining = ActiveInst->GetActiveDurationRemaining();
		State.ActiveTotal = ActiveInst->GetActiveDurationTotal();
	}

	if (Skill->AbilityClass == UAshenGA_BattleSurge::StaticClass() && CombatComponent)
	{
		State.bUsesMeter = true;
		State.MeterAlpha = CombatComponent->GetBattleSurgeMeterAlpha();
		State.bHasEnoughResource = CombatComponent->CanActivateBattleSurge();
		if (CombatComponent->IsBattleSurgeActive())
		{
			State.bIsActive = true;
			State.ActiveRemaining = CombatComponent->GetBattleSurgeTimeRemaining();
			State.ActiveTotal = CombatComponent->GetBattleSurgeActiveDuration();
		}
	}

	return State;
}

FAshenSkillPresentationState UAshenSkillComponent::GetPresentationState() const
{
	FAshenSkillPresentationState Pres;

	for (const TWeakObjectPtr<UAshenGameplayAbility>& WeakAbility : ActiveTickingAbilities)
	{
		const UAshenGameplayAbility* Ability = WeakAbility.Get();
		if (!Ability || !Ability->IsActive())
		{
			continue;
		}

		if (const UAshenGA_OverheadStrike* Overhead = Cast<UAshenGA_OverheadStrike>(Ability))
		{
			Pres.bOverheadWindingUp = Overhead->IsInWindupPhase();
			Pres.OverheadAlpha = Overhead->GetOverheadPhaseNormalized();
		}
		else if (const UAshenGA_Fireball* Fireball = Cast<UAshenGA_Fireball>(Ability))
		{
			Pres.bFireballGathering = Fireball->IsGatheringFlame();
			Pres.FireballGatherAlpha = Fireball->GetGatherAlpha();
		}
		else if (const UAshenGA_FrostAura* Frost = Cast<UAshenGA_FrostAura>(Ability))
		{
			Pres.bFrostAuraActive = Frost->IsInActiveDuration();
			Pres.FrostAuraRemaining = Frost->GetActiveDurationRemaining();
			if (const UAshenSkillDataAsset* Data = Frost->GetSkillData())
			{
				Pres.FrostAuraRadius = Data->RangeOrRadius;
			}
		}
	}

	return Pres;
}

bool UAshenSkillComponent::IsAnyBlockingSkillActive() const
{
	for (const TWeakObjectPtr<UAshenGameplayAbility>& WeakAbility : ActiveTickingAbilities)
	{
		const UAshenGameplayAbility* Ability = WeakAbility.Get();
		if (!Ability || !Ability->IsActive())
		{
			continue;
		}
		// Frost Aura is a background ward aura — you can freely swing, block, and cast other skills while it pulses!
		if (!Ability->IsA<UAshenGA_FrostAura>())
		{
			return true;
		}
	}
	return false;
}

bool UAshenSkillComponent::IsFrostAuraActive() const
{
	return ASC && ASC->HasMatchingGameplayTag(AshenGameplayTags::Skill_Buff_FrostAura);
}

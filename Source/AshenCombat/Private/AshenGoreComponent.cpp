// Copyright Ashen Spire. All Rights Reserved.

#include "AshenGoreComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "AshenAttributeSet.h"
#include "AshenCombatModule.h"
#include "AshenCombatVFXSubsystem.h"
#include "AshenEnemyCharacter.h"
#include "AshenLootTypes.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraSystem.h"

UAshenGoreComponent::UAshenGoreComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UAshenGoreComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UAshenGoreComponent, SeveredZoneMask);
	DOREPLIFETIME(UAshenGoreComponent, LastSeverEvent);
}

AAshenEnemyCharacter* UAshenGoreComponent::GetEnemyOwner() const
{
	return Cast<AAshenEnemyCharacter>(GetOwner());
}

void UAshenGoreComponent::SeedSeverCounter(uint32 OwnerUniqueId)
{
	SeverSeedCounter = 1337 + static_cast<int32>(OwnerUniqueId * 2654435761u & 0x7FFFFFFFu);
}

void UAshenGoreComponent::ResetForRespawn()
{
	ClearAllDismembermentVisuals();
	SeveredZoneMask = 0;
	LastAppliedSeverSequence = 0;
	bWeaponArmSevered = false;
	bLegSeveredDowned = false;
	ActiveBleedDps = 0.f;
	BleedDecalTimer = 0.f;
	LastSpawnedGibActor.Reset();
}

void UAshenGoreComponent::OnRep_SeveredZoneMask()
{
	if (SeveredZoneMask == 0 && AppliedSeveredZoneMask != 0)
	{
		ClearAllDismembermentVisuals();
		LastAppliedSeverSequence = 0;
		return;
	}
	if (!ActiveGoreProfile)
	{
		return;
	}
	const bool bFreshSeverEvent = (LastSeverEvent.SequenceCounter != 0 && LastSeverEvent.SequenceCounter != LastAppliedSeverSequence);
	const int32 ZoneCount = FMath::Min(ActiveGoreProfile->Zones.Num(), 16);
	for (int32 i = 0; i < ZoneCount; ++i)
	{
		const uint16 Bit = static_cast<uint16>(1u << i);
		if ((SeveredZoneMask & Bit) != 0 && (AppliedSeveredZoneMask & Bit) == 0)
		{
			const bool bIsNewestEventZone = bFreshSeverEvent && (LastSeverEvent.ZoneIndex == i);
			FAshenSeveredImpulseEvent Evt = bIsNewestEventZone ? LastSeverEvent : FAshenSeveredImpulseEvent();
			if (!bIsNewestEventZone)
			{
				Evt.ZoneIndex = static_cast<int8>(i);
				Evt.ImpulseDir = GetOwner() ? GetOwner()->GetActorForwardVector() : FVector::ForwardVector;
			}
			// Late-join / relevancy re-entry hides bone + attaches stump silently (no phantom flying gibs!).
			ApplySeveredZoneVisuals(i, Evt, bIsNewestEventZone);
		}
	}
	if (bFreshSeverEvent)
	{
		LastAppliedSeverSequence = LastSeverEvent.SequenceCounter;
	}
}

bool UAshenGoreComponent::IsBoneOrAncestorSevered(FName BoneName) const
{
	const AAshenEnemyCharacter* Owner = GetEnemyOwner();
	if (!ActiveGoreProfile || !Owner || !Owner->GetMesh() || BoneName.IsNone() || SeveredZoneMask == 0)
	{
		return false;
	}
	const int32 ZoneCount = FMath::Min(ActiveGoreProfile->Zones.Num(), 16);
	for (int32 i = 0; i < ZoneCount; ++i)
	{
		if ((SeveredZoneMask & static_cast<uint16>(1u << i)) == 0)
		{
			continue;
		}
		const FName Hidden = ActiveGoreProfile->Zones[i].HideBone;
		if (Hidden == BoneName || Owner->GetMesh()->BoneIsChildOf(BoneName, Hidden))
		{
			return true;
		}
	}
	return false;
}

void UAshenGoreComponent::ReapplyHiddenSeveredBones()
{
	const AAshenEnemyCharacter* Owner = GetEnemyOwner();
	if (!ActiveGoreProfile || !Owner || !Owner->GetMesh() || SeveredZoneMask == 0)
	{
		return;
	}
	USkeletalMeshComponent* Mesh = Owner->GetMesh();
	const int32 ZoneCount = FMath::Min(ActiveGoreProfile->Zones.Num(), 16);
	for (int32 i = 0; i < ZoneCount; ++i)
	{
		if ((SeveredZoneMask & static_cast<uint16>(1u << i)) != 0)
		{
			const FName HideBone = ActiveGoreProfile->Zones[i].HideBone;
			if (!HideBone.IsNone() && Mesh->GetBoneIndex(HideBone) != INDEX_NONE)
			{
				Mesh->HideBoneByName(HideBone, PBO_Term);
			}
		}
	}
}

void UAshenGoreComponent::ClearAllDismembermentVisuals()
{
	for (TObjectPtr<UStaticMeshComponent>& Comp : AttachedStumpComps)
	{
		if (Comp)
		{
			Comp->DestroyComponent();
		}
	}
	AttachedStumpComps.Reset();
	ZoneToStumpComp.Reset();

	AAshenEnemyCharacter* Owner = GetEnemyOwner();
	if (ActiveGoreProfile && Owner && Owner->GetMesh())
	{
		USkeletalMeshComponent* Mesh = Owner->GetMesh();
		const int32 ZoneCount = FMath::Min(ActiveGoreProfile->Zones.Num(), 16);
		for (int32 i = 0; i < ZoneCount; ++i)
		{
			const FName HideBone = ActiveGoreProfile->Zones[i].HideBone;
			if (!HideBone.IsNone() && Mesh->GetBoneIndex(HideBone) != INDEX_NONE)
			{
				Mesh->UnHideBoneByName(HideBone);
			}
		}
	}
	if (Owner && !Owner->bAshDissolveStarted && Owner->HeadAccessoryMeshComp && Owner->HeadAccessoryMeshComp->GetStaticMesh())
	{
		Owner->HeadAccessoryMeshComp->SetVisibility(true);
	}
	AppliedSeveredZoneMask = 0;
}

bool UAshenGoreComponent::TryEvaluateAndApplyDismemberment(const FAshenMeleeHitInfo& HitInfo, EAshenHitOutcome Outcome)
{
	AAshenEnemyCharacter* Owner = GetEnemyOwner();
	if (!Owner || !Owner->HasAuthority() || Owner->IsTrainingDummy() || !ActiveGoreProfile)
	{
		return false;
	}
	if (Outcome == EAshenHitOutcome::Blocked || Outcome == EAshenHitOutcome::Parried || Outcome == EAshenHitOutcome::Clashed)
	{
		return false;
	}
	if (HitInfo.AttackVector == EAshenAttackVector::Push || HitInfo.AttackVector == EAshenAttackVector::Kick)
	{
		return false;
	}

	bool bUsedFallback = false;
	const bool bIsOverhead = (HitInfo.AttackVector == EAshenAttackVector::Overhead);
	const int32 ZoneIdx = ActiveGoreProfile->FindZoneIndexForHitBone(HitInfo.HitBoneName, bIsOverhead, bUsedFallback);
	if (ZoneIdx == INDEX_NONE || !ActiveGoreProfile->Zones.IsValidIndex(ZoneIdx))
	{
		return false;
	}
	if (bUsedFallback)
	{
		UE_LOG(LogAshenCombat, Warning, TEXT("AAshenEnemyCharacter::TryEvaluateAndApplyDismemberment: HitBoneName was NAME_None on Overhead strike against '%s'; using Head fallback."), *Owner->GetName());
	}

	const FAshenGoreZoneConfig& Zone = ActiveGoreProfile->Zones[ZoneIdx];
	if (IsBoneOrAncestorSevered(Zone.HideBone))
	{
		return false;
	}

	float AttackerStr = 12.f;
	if (HitInfo.Attacker)
	{
		if (const IAbilitySystemInterface* ASI = Cast<IAbilitySystemInterface>(HitInfo.Attacker))
		{
			if (const UAbilitySystemComponent* AttASC = ASI->GetAbilitySystemComponent())
			{
				if (const UAshenAttributeSet* AttAttrs = AttASC->GetSet<UAshenAttributeSet>())
				{
					AttackerStr = AttAttrs->GetStrength();
				}
			}
		}
	}

	const bool bIsLethal = (Outcome == EAshenHitOutcome::LethalHit);
	const bool bTargetVulnerable = (Outcome == EAshenHitOutcome::RiposteHit
		|| Outcome == EAshenHitOutcome::GuardBroken
		|| (Owner->CombatComponent && Owner->CombatComponent->IsPostureBroken()));
	const int32 Seed = ++SeverSeedCounter;

	if (!ActiveGoreProfile->EvaluateSeverTrigger(bIsLethal, HitInfo.bIsHeavy, bTargetVulnerable, AttackerStr, Seed))
	{
		return false;
	}

	return TrySeverZone(ZoneIdx, HitInfo.HitLocation, HitInfo.SwingDirection, Seed, &HitInfo);
}

bool UAshenGoreComponent::TrySeverZone(int32 ZoneIndex, const FVector& ImpactPoint, const FVector& ImpulseDir, int32 RandomSeed, const FAshenMeleeHitInfo* OptionalHitInfo)
{
	AAshenEnemyCharacter* Owner = GetEnemyOwner();
	if (!Owner || !Owner->HasAuthority() || Owner->IsTrainingDummy() || !ActiveGoreProfile || !Owner->GetMesh())
	{
		return false;
	}
	if (ZoneIndex < 0 || ZoneIndex >= ActiveGoreProfile->Zones.Num() || ZoneIndex >= 16)
	{
		return false;
	}
	const FAshenGoreZoneConfig& Zone = ActiveGoreProfile->Zones[ZoneIndex];
	if (IsBoneOrAncestorSevered(Zone.HideBone))
	{
		return false;
	}

	// Fail-closed asset & bone check BEFORE mutating replicated mask or hiding bones (Rule 6)
	if (Owner->GetMesh()->GetBoneIndex(Zone.HideBone) == INDEX_NONE || Owner->GetMesh()->GetBoneIndex(Zone.ParentBone) == INDEX_NONE)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::TrySeverZone: Missing bone '%s' or parent '%s' on '%s'."),
			*Zone.HideBone.ToString(), *Zone.ParentBone.ToString(), *Owner->GetName());
		return false;
	}
	if (!Zone.StumpMesh.LoadSynchronous() || (Zone.RigidGibMesh.LoadSynchronous() == nullptr && Zone.SkinnedGibMesh.LoadSynchronous() == nullptr))
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::TrySeverZone: Missing stump or gib mesh for zone '%s' on '%s' (refusing to hide bone)."),
			*Zone.ZoneId.ToString(), *Owner->GetName());
		return false;
	}

	const FVector SafeDir = ImpulseDir.IsNearlyZero() ? -Owner->GetActorForwardVector() : ImpulseDir.GetSafeNormal();

	// Drop in-hand weapon BEFORE hiding the weapon arm so socket world transform stays exact!
	if (Zone.GameplayEffect == EAshenGoreEffect::DropWeaponAndDisarm && !Owner->bWeaponDropped)
	{
		Owner->DropHeldWeaponPhysically(SafeDir * 240.f + FVector(0.f, 0.f, 120.f));
	}

	FAshenSeveredImpulseEvent Evt;
	Evt.ZoneIndex = static_cast<int8>(ZoneIndex);
	Evt.ImpactPoint = ImpactPoint.IsNearlyZero() ? Owner->GetMesh()->GetBoneLocation(Zone.HideBone) : ImpactPoint;
	Evt.ImpulseDir = SafeDir;
	Evt.RandomSeed = RandomSeed;
	Evt.SequenceCounter = ++SeverSequenceCounter;
	LastSeverEvent = Evt;
	LastAppliedSeverSequence = Evt.SequenceCounter;
	SeveredZoneMask |= static_cast<uint16>(1u << ZoneIndex);

	ApplySeveredZoneVisuals(ZoneIndex, Evt, /*bSpawnFlyingGibAndBurst=*/true);

	// Authoritative gameplay consequences of survivable & lethal limb loss
	FAshenMeleeHitInfo SynthHit;
	if (OptionalHitInfo)
	{
		SynthHit = *OptionalHitInfo;
	}
	else
	{
		SynthHit.SwingDirection = SafeDir;
		SynthHit.HitLocation = Evt.ImpactPoint;
		SynthHit.HitBoneName = Zone.HideBone;
		SynthHit.bCanKnockdownRagdoll = true;
		SynthHit.KnockdownForce = Owner->KnockdownResistanceThreshold + 180.f;
	}

	UAshenCombatComponent* Combat = Owner->CombatComponent;
	UAshenAttributeSet* Attrs = Owner->AttributeSet;
	switch (Zone.GameplayEffect)
	{
	case EAshenGoreEffect::InstantKill:
		if (Attrs && Attrs->GetHealth() > 0.f)
		{
			Attrs->SetHealth(0.f);
			if (Combat)
			{
				Combat->SetDead(true);
				Combat->RecordCombatEvent(TEXT("DECAPITATED!"));
			}
			Attrs->OnHealthDepleted.Broadcast(SynthHit.Attacker);
		}
		if (!Owner->bIsDefeated)
		{
			Owner->TriggerLethalRagdoll(SynthHit);
		}
		break;

	case EAshenGoreEffect::DropWeaponAndDisarm:
		bWeaponArmSevered = true;
		ActiveBleedDps += Zone.BleedDps;
		if (Combat)
		{
			Combat->SetDisarmed(true);
			if (!Owner->bIsDefeated && Owner->KnockdownState == EAshenKnockdownState::Standing)
			{
				Combat->TriggerStagger(0.65f, false, TEXT("ARM SEVERED — DISARMED!"));
			}
		}
		break;

	case EAshenGoreEffect::BleedStagger:
		ActiveBleedDps += Zone.BleedDps;
		if (Combat && !Owner->bIsDefeated && Owner->KnockdownState == EAshenKnockdownState::Standing)
		{
			Combat->TriggerStagger(0.55f, false, TEXT("LIMB SEVERED — BLEEDING!"));
		}
		break;

	case EAshenGoreEffect::DownedBleedOut:
		bLegSeveredDowned = true;
		ActiveBleedDps += Zone.BleedDps;
		if (Combat)
		{
			Combat->RecordCombatEvent(TEXT("LEG SEVERED — DOWNED!"));
		}
		if (!Owner->bIsDefeated && Attrs && Attrs->GetHealth() > 0.f && Owner->KnockdownState == EAshenKnockdownState::Standing)
		{
			SynthHit.bCanKnockdownRagdoll = true;
			SynthHit.KnockdownForce = FMath::Max(SynthHit.KnockdownForce, Owner->KnockdownResistanceThreshold + 200.f);
			Owner->TriggerKnockdownRagdoll(SynthHit);
		}
		break;
	}

	return true;
}

bool UAshenGoreComponent::ApplySeveredZoneVisuals(int32 ZoneIndex, const FAshenSeveredImpulseEvent& Evt, bool bSpawnFlyingGibAndBurst)
{
	AAshenEnemyCharacter* Owner = GetEnemyOwner();
	if (!ActiveGoreProfile || !Owner || !Owner->GetMesh() || !ActiveGoreProfile->Zones.IsValidIndex(ZoneIndex) || ZoneIndex >= 16)
	{
		return false;
	}
	USkeletalMeshComponent* Mesh = Owner->GetMesh();
	const uint16 Bit = static_cast<uint16>(1u << ZoneIndex);
	if ((AppliedSeveredZoneMask & Bit) != 0)
	{
		return true;
	}

	const FAshenGoreZoneConfig& Zone = ActiveGoreProfile->Zones[ZoneIndex];
	UStaticMesh* StumpSM = Zone.StumpMesh.LoadSynchronous();
	UStaticMesh* RigidGibSM = Zone.RigidGibMesh.LoadSynchronous();
	USkeletalMesh* SkinnedGibSKM = Zone.SkinnedGibMesh.LoadSynchronous();
	if (!StumpSM || (!RigidGibSM && !SkinnedGibSKM))
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::ApplySeveredZoneVisuals: Missing stump/gib mesh for zone '%s' on '%s'."),
			*Zone.ZoneId.ToString(), *Owner->GetName());
		return false;
	}
	if (Mesh->GetBoneIndex(Zone.HideBone) == INDEX_NONE || Mesh->GetBoneIndex(Zone.ParentBone) == INDEX_NONE)
	{
		return false;
	}

	// Sample exact bone world transform & any head/limb accessory attached under Zone.HideBone BEFORE hiding the bone!
	const FTransform HideBoneWorldXform = Mesh->GetSocketTransform(Zone.HideBone, RTS_World);
	UStaticMeshComponent* SeveredHeadAccessoryComp = nullptr;
	FTransform HeadAccessoryWorldXform = FTransform::Identity;
	if (UStaticMeshComponent* HeadAcc = Owner->GetHeadAccessoryMeshComp())
	{
		if (HeadAcc->GetStaticMesh() && HeadAcc->IsVisible())
		{
			const FName AttachSocket = HeadAcc->GetAttachSocketName();
			const FName AttachBone = !AttachSocket.IsNone() ? Mesh->GetSocketBoneName(AttachSocket) : NAME_None;
			if (AttachBone == Zone.HideBone || (!AttachBone.IsNone() && Mesh->BoneIsChildOf(AttachBone, Zone.HideBone)))
			{
				SeveredHeadAccessoryComp = HeadAcc;
				HeadAccessoryWorldXform = HeadAcc->GetComponentTransform();
			}
		}
	}

	const FVector SafeDir = FVector(Evt.ImpulseDir).IsNearlyZero() ? -Owner->GetActorForwardVector() : FVector(Evt.ImpulseDir).GetSafeNormal();
	const FVector GibImpulse = (SafeDir + FVector(0.f, 0.f, 0.35f)).GetSafeNormal() * Zone.SeverImpulse;

	if (bSpawnFlyingGibAndBurst)
	{
		if (UWorld* World = GetWorld())
		{
			if (SkinnedGibSKM)
			{
				LastSpawnedGibActor = AAshenSeveredGibActor::SpawnSkinnedGib(
					World, SkinnedGibSKM, Mesh, Zone.HideBone, GibImpulse,
					Evt.RandomSeed, ActiveGoreProfile->MaxWorldGibs, ActiveGoreProfile->GibLifetimeSec);
			}
			else if (RigidGibSM)
			{
				const FTransform GibWorldXform = Zone.RigidGibLocalTransform * HideBoneWorldXform;
				LastSpawnedGibActor = AAshenSeveredGibActor::SpawnRigidGib(
					World, RigidGibSM, GibWorldXform, GibImpulse,
					Evt.RandomSeed, ActiveGoreProfile->MaxWorldGibs, ActiveGoreProfile->GibLifetimeSec);
				// Carry any attached head accessory (e.g. Goblin Shaman skull headdress) onto the tumbling severed head gib!
				if (SeveredHeadAccessoryComp && LastSpawnedGibActor.IsValid() && LastSpawnedGibActor->GetRigidMeshComp())
				{
					AAshenSeveredGibActor* GibActor = LastSpawnedGibActor.Get();
					UStaticMeshComponent* GibRoot = GibActor->GetRigidMeshComp();
					UStaticMeshComponent* GibAccessory = NewObject<UStaticMeshComponent>(
						GibActor, MakeUniqueObjectName(GibActor, UStaticMeshComponent::StaticClass(), TEXT("SeveredHeadAccessory")));
					if (GibAccessory)
					{
						GibAccessory->SetStaticMesh(SeveredHeadAccessoryComp->GetStaticMesh());
						for (int32 MatIdx = 0; MatIdx < SeveredHeadAccessoryComp->GetNumOverrideMaterials(); ++MatIdx)
						{
							if (UMaterialInterface* OverrideMat = SeveredHeadAccessoryComp->GetMaterial(MatIdx))
							{
								GibAccessory->SetMaterial(MatIdx, OverrideMat);
							}
						}
						GibAccessory->SetCollisionEnabled(ECollisionEnabled::NoCollision);
						GibAccessory->SetCastShadow(true);
						GibAccessory->bReceivesDecals = false;
						GibAccessory->SetupAttachment(GibRoot);
						GibAccessory->SetRelativeTransform(HeadAccessoryWorldXform.GetRelativeTransform(GibWorldXform));
						GibAccessory->RegisterComponent();
					}
				}
			}
		}
	}

	// Hide severed head accessory on the decapitated body immediately (also covers late-join / relevancy catch-up)
	if (SeveredHeadAccessoryComp)
	{
		SeveredHeadAccessoryComp->SetVisibility(false);
	}

	// Remove any descendant stump caps attached under Zone.HideBone so severing UpperArm after LowerArm leaves zero floating stumps.
	TArray<int32> StaleChildZones;
	for (const TPair<int32, TObjectPtr<UStaticMeshComponent>>& Pair : ZoneToStumpComp)
	{
		if (ActiveGoreProfile->Zones.IsValidIndex(Pair.Key))
		{
			const FName ChildParent = ActiveGoreProfile->Zones[Pair.Key].ParentBone;
			if (ChildParent == Zone.HideBone || Mesh->BoneIsChildOf(ChildParent, Zone.HideBone))
			{
				StaleChildZones.Add(Pair.Key);
			}
		}
	}
	for (const int32 ChildIdx : StaleChildZones)
	{
		if (TObjectPtr<UStaticMeshComponent>* Found = ZoneToStumpComp.Find(ChildIdx))
		{
			if (*Found)
			{
				AttachedStumpComps.Remove(*Found);
				(*Found)->DestroyComponent();
			}
		}
		ZoneToStumpComp.Remove(ChildIdx);
	}

	// Hide severed limb and terminate its physics bodies
	Mesh->HideBoneByName(Zone.HideBone, PBO_Term);

	// Attach watertight bloody stump cap + protruding bone stub directly to the intact parent bone
	UStaticMeshComponent* StumpComp = NewObject<UStaticMeshComponent>(Owner, MakeUniqueObjectName(Owner, UStaticMeshComponent::StaticClass(), *FString::Printf(TEXT("Stump_%s"), *Zone.ZoneId.ToString())));
	if (StumpComp)
	{
		StumpComp->SetStaticMesh(StumpSM);
		StumpComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		StumpComp->SetCastShadow(true);
		StumpComp->bReceivesDecals = false;
		StumpComp->SetupAttachment(Mesh, Zone.ParentBone);
		StumpComp->SetRelativeTransform(Zone.StumpLocalTransform);
		StumpComp->RegisterComponent();
		AttachedStumpComps.Add(StumpComp);
		ZoneToStumpComp.Add(ZoneIndex, StumpComp);
	}

	// Arterial blood burst & floor pool decal at the stump (only on live sever, never on late-join catch-up)
	if (bSpawnFlyingGibAndBurst)
	{
		if (UWorld* World = GetWorld())
		{
			if (UAshenCombatVFXSubsystem* VfxSub = World->GetSubsystem<UAshenCombatVFXSubsystem>())
			{
				const FVector CutWorldLoc = StumpComp ? StumpComp->GetComponentLocation() : HideBoneWorldXform.GetLocation();
				const FVector SprayDir = (SafeDir + FVector(0.f, 0.f, 0.25f)).GetSafeNormal();
				VfxSub->SpawnNiagaraBurst(
					TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Art/VFX/NS_Ashen_Blood_Hit.NS_Ashen_Blood_Hit"))),
					CutWorldLoc, SprayDir, 0.35f);
				VfxSub->SpawnPersistentBloodDecal(CutWorldLoc, SprayDir, Evt.RandomSeed, true, Owner, 48.f, true);
			}
		}
	}

	AppliedSeveredZoneMask |= Bit;
	return true;
}

void UAshenGoreComponent::TickBleedOut(float DeltaTime)
{
	AAshenEnemyCharacter* Owner = GetEnemyOwner();
	UAshenAttributeSet* Attrs = Owner ? Owner->AttributeSet.Get() : nullptr;
	if (!Owner || !Owner->HasAuthority() || Owner->bIsDefeated || ActiveBleedDps <= 0.f || !Attrs)
	{
		return;
	}

	const float NewHp = FMath::Max(0.f, Attrs->GetHealth() - ActiveBleedDps * DeltaTime);
	Attrs->SetHealth(NewHp);

	BleedDecalTimer -= DeltaTime;
	if (BleedDecalTimer <= 0.f)
	{
		BleedDecalTimer = 0.85f;
		if (UWorld* World = GetWorld())
		{
			if (UAshenCombatVFXSubsystem* VfxSub = World->GetSubsystem<UAshenCombatVFXSubsystem>())
			{
				const FVector BleedLoc = (Owner->KnockdownState != EAshenKnockdownState::Standing)
					? Owner->GetRagdollPelvisLocation()
					: (Owner->GetActorLocation() + FVector(0.f, 0.f, 20.f));
				VfxSub->SpawnPersistentBloodDecal(BleedLoc, FVector(0.f, 0.f, -1.f), ++SeverSeedCounter, false, Owner, 18.f, false);
			}
		}
	}

	if (NewHp <= 0.f)
	{
		if (Owner->CombatComponent)
		{
			Owner->CombatComponent->SetDead(true);
			Owner->CombatComponent->RecordCombatEvent(TEXT("BLED OUT!"));
		}
		Attrs->OnHealthDepleted.Broadcast(nullptr);

		FAshenMeleeHitInfo BleedKill;
		BleedKill.SwingDirection = FVector(0.f, 0.f, -1.f);
		Owner->TriggerLethalRagdoll(BleedKill);
	}
}

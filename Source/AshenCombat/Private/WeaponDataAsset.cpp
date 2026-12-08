// Copyright Ashen Spire. All Rights Reserved.

#include "WeaponDataAsset.h"
#include "AshenCombatModule.h"
#include "Animation/AnimSequence.h"
#include "Engine/StaticMesh.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"

const TCHAR* UWeaponDataAsset::DefaultArmingSwordAssetPath = TEXT("/Game/Data/Weapons/DA_Weapon_ArmingSword.DA_Weapon_ArmingSword");

UWeaponDataAsset::UWeaponDataAsset()
{
	// Engine-neutral schema defaults only.
	// Single source of truth for gameplay weapon data lives in on-disk DataAssets (/Game/Data/Weapons/DA_Weapon_*).
	WeaponDisplayName = FText::FromString(TEXT("Unnamed Weapon"));
	BladeLengthCm = 76.f;
	ProceduralSwayWeight = 1.0f;
	DefaultLightNodeId = TEXT("L1");
	DefaultHeavyNodeId = TEXT("H1");
	PushNodeId = TEXT("Push");
	PushAttackNodeId = TEXT("PushAttack");
}

FPrimaryAssetId UWeaponDataAsset::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(TEXT("Weapon"), GetFName());
}

bool UWeaponDataAsset::ValidateAssetReferences(TArray<FString>& OutErrors) const
{
	bool bAllOk = true;
	auto CheckRef = [&](const TCHAR* FieldName, const FSoftObjectPath& Path, UObject* Loaded)
	{
		if (Path.IsNull())
		{
			OutErrors.Add(FString::Printf(TEXT("%s.%s is unset"), *GetName(), FieldName));
			bAllOk = false;
		}
		else if (!Loaded)
		{
			OutErrors.Add(FString::Printf(TEXT("%s.%s failed to load: %s"), *GetName(), FieldName, *Path.ToString()));
			bAllOk = false;
		}
	};

	CheckRef(TEXT("WeaponMesh"), WeaponMesh.ToSoftObjectPath(), WeaponMesh.LoadSynchronous());
	CheckRef(TEXT("AnimIdle"), AnimIdle.ToSoftObjectPath(), AnimIdle.LoadSynchronous());
	CheckRef(TEXT("AnimSlashLeft"), AnimSlashLeft.ToSoftObjectPath(), AnimSlashLeft.LoadSynchronous());
	CheckRef(TEXT("AnimSlashRight"), AnimSlashRight.ToSoftObjectPath(), AnimSlashRight.LoadSynchronous());
	CheckRef(TEXT("AnimThrust"), AnimThrust.ToSoftObjectPath(), AnimThrust.LoadSynchronous());
	CheckRef(TEXT("AnimOverhead"), AnimOverhead.ToSoftObjectPath(), AnimOverhead.LoadSynchronous());
	CheckRef(TEXT("AnimBlock"), AnimBlock.ToSoftObjectPath(), AnimBlock.LoadSynchronous());
	CheckRef(TEXT("AnimParrySnap"), AnimParrySnap.ToSoftObjectPath(), AnimParrySnap.LoadSynchronous());
	CheckRef(TEXT("AnimPush"), AnimPush.ToSoftObjectPath(), AnimPush.LoadSynchronous());
	CheckRef(TEXT("AnimInspect"), AnimInspect.ToSoftObjectPath(), AnimInspect.LoadSynchronous());
	CheckRef(TEXT("AnimIdleFidget"), AnimIdleFidget.ToSoftObjectPath(), AnimIdleFidget.LoadSynchronous());

	CheckRef(TEXT("Anim1P_GuardIdle"), Anim1P_GuardIdle.ToSoftObjectPath(), Anim1P_GuardIdle.LoadSynchronous());
	CheckRef(TEXT("Anim1P_LightSlash_L1"), Anim1P_LightSlash_L1.ToSoftObjectPath(), Anim1P_LightSlash_L1.LoadSynchronous());
	CheckRef(TEXT("Anim1P_Kick"), Anim1P_Kick.ToSoftObjectPath(), Anim1P_Kick.LoadSynchronous());
	CheckRef(TEXT("Anim1P_BlockStart"), Anim1P_BlockStart.ToSoftObjectPath(), Anim1P_BlockStart.LoadSynchronous());
	CheckRef(TEXT("Anim1P_BlockLoop"), Anim1P_BlockLoop.ToSoftObjectPath(), Anim1P_BlockLoop.LoadSynchronous());
	CheckRef(TEXT("Anim1P_ParrySnap"), Anim1P_ParrySnap.ToSoftObjectPath(), Anim1P_ParrySnap.LoadSynchronous());
	CheckRef(TEXT("Anim1P_BlockHit_01"), Anim1P_BlockHit_01.ToSoftObjectPath(), Anim1P_BlockHit_01.LoadSynchronous());
	CheckRef(TEXT("Anim1P_BlockHit_02"), Anim1P_BlockHit_02.ToSoftObjectPath(), Anim1P_BlockHit_02.LoadSynchronous());

	CheckRef(TEXT("SFX_SwingLight"), SFX_SwingLight.ToSoftObjectPath(), SFX_SwingLight.LoadSynchronous());
	CheckRef(TEXT("SFX_SwingHeavy"), SFX_SwingHeavy.ToSoftObjectPath(), SFX_SwingHeavy.LoadSynchronous());
	CheckRef(TEXT("SFX_HitFlesh"), SFX_HitFlesh.ToSoftObjectPath(), SFX_HitFlesh.LoadSynchronous());
	CheckRef(TEXT("SFX_HitArmor"), SFX_HitArmor.ToSoftObjectPath(), SFX_HitArmor.LoadSynchronous());
	CheckRef(TEXT("SFX_ParryRing"), SFX_ParryRing.ToSoftObjectPath(), SFX_ParryRing.LoadSynchronous());
	CheckRef(TEXT("SFX_BlockThud"), SFX_BlockThud.ToSoftObjectPath(), SFX_BlockThud.LoadSynchronous());
	CheckRef(TEXT("SFX_Push"), SFX_Push.ToSoftObjectPath(), SFX_Push.LoadSynchronous());
	CheckRef(TEXT("SFX_PostureBreak"), SFX_PostureBreak.ToSoftObjectPath(), SFX_PostureBreak.LoadSynchronous());
	CheckRef(TEXT("SFX_WeaponInspect"), SFX_WeaponInspect.ToSoftObjectPath(), SFX_WeaponInspect.LoadSynchronous());
	CheckRef(TEXT("SFX_IdleFidget"), SFX_IdleFidget.ToSoftObjectPath(), SFX_IdleFidget.LoadSynchronous());

	CheckRef(TEXT("VFX_SparksMetal"), VFX_SparksMetal.ToSoftObjectPath(), VFX_SparksMetal.LoadSynchronous());
	CheckRef(TEXT("VFX_SparksParry"), VFX_SparksParry.ToSoftObjectPath(), VFX_SparksParry.LoadSynchronous());
	CheckRef(TEXT("VFX_BloodHit"), VFX_BloodHit.ToSoftObjectPath(), VFX_BloodHit.LoadSynchronous());
	CheckRef(TEXT("VFX_GuardBreak"), VFX_GuardBreak.ToSoftObjectPath(), VFX_GuardBreak.LoadSynchronous());

	if (ComboNodes.Num() == 0)
	{
		OutErrors.Add(FString::Printf(TEXT("%s.ComboNodes is empty"), *GetName()));
		bAllOk = false;
	}
	auto CheckEntryId = [&](const TCHAR* SlotName, FName TargetId)
	{
		if (TargetId.IsNone())
		{
			OutErrors.Add(FString::Printf(TEXT("%s.%s is None"), *GetName(), SlotName));
			bAllOk = false;
		}
		else if (FindNodeIndexById(TargetId) == INDEX_NONE)
		{
			OutErrors.Add(FString::Printf(TEXT("%s.%s '%s' does not match any ComboNode"), *GetName(), SlotName, *TargetId.ToString()));
			bAllOk = false;
		}
	};
	CheckEntryId(TEXT("DefaultLightNodeId"), DefaultLightNodeId);
	CheckEntryId(TEXT("DefaultHeavyNodeId"), DefaultHeavyNodeId);
	CheckEntryId(TEXT("PushNodeId"), PushNodeId);
	CheckEntryId(TEXT("PushAttackNodeId"), PushAttackNodeId);

	TSet<FName> SeenNodeIds;
	for (const FAshenComboNode& Node : ComboNodes)
	{
		if (Node.NodeId.IsNone())
		{
			OutErrors.Add(FString::Printf(TEXT("%s contains a ComboNode with None NodeId"), *GetName()));
			bAllOk = false;
		}
		else if (SeenNodeIds.Contains(Node.NodeId))
		{
			OutErrors.Add(FString::Printf(TEXT("%s contains duplicate ComboNode NodeId '%s'"), *GetName(), *Node.NodeId.ToString()));
			bAllOk = false;
		}
		else
		{
			SeenNodeIds.Add(Node.NodeId);
		}
		const FString NLabel = FString::Printf(TEXT("ComboNode[%s].AnimOverride1P"), *Node.NodeId.ToString());
		CheckRef(*NLabel, Node.AnimOverride1P.ToSoftObjectPath(), Node.AnimOverride1P.LoadSynchronous());
		if (!Node.NextLightNodeId.IsNone() && FindNodeIndexById(Node.NextLightNodeId) == INDEX_NONE)
		{
			OutErrors.Add(FString::Printf(TEXT("%s.ComboNode[%s].NextLightNodeId '%s' does not match any node"), *GetName(), *Node.NodeId.ToString(), *Node.NextLightNodeId.ToString()));
			bAllOk = false;
		}
		if (!Node.NextHeavyNodeId.IsNone() && FindNodeIndexById(Node.NextHeavyNodeId) == INDEX_NONE)
		{
			OutErrors.Add(FString::Printf(TEXT("%s.ComboNode[%s].NextHeavyNodeId '%s' does not match any node"), *GetName(), *Node.NodeId.ToString(), *Node.NextHeavyNodeId.ToString()));
			bAllOk = false;
		}
	}

	return bAllOk;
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
	case EAshenAttackVector::DashAttack: return DashAttackProfile;
	default:
		UE_LOG(LogAshenCombat, Error, TEXT("UWeaponDataAsset::GetAttackProfile: unhandled EAshenAttackVector %d on '%s'."),
			static_cast<int32>(Vector), *GetName());
		return SlashLeftProfile;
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
		UE_LOG(LogAshenCombat, Error, TEXT("UWeaponDataAsset::ResolveNextNodeIndex(%s): Dangling %s edge '%s' from node '%s' (no matching ComboNode)."),
			*GetName(), bHeavy ? TEXT("NextHeavyNodeId") : TEXT("NextLightNodeId"), *EdgeNodeId.ToString(), *Node.NodeId.ToString());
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

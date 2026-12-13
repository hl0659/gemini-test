// Copyright Ashen Spire. All Rights Reserved.

#include "AshenEnemyAnimBuilder.h"

#include "AnimGraphNode_BlendListByBool.h"
#include "AnimGraphNode_BlendSpacePlayer.h"
#include "AnimGraphNode_Inertialization.h"
#include "AnimGraphNode_LayeredBoneBlend.h"
#include "AnimGraphNode_Root.h"
#include "AnimGraphNode_SequencePlayer.h"
#include "AnimGraphNode_Slot.h"
#include "AnimNotifyState_MotionWarping.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "Animation/Skeleton.h"
#include "AnimationGraph.h"
#include "AshenAnimNotifies.h"
#include "AshenEnemyAnimInstance.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/SkeletalMesh.h"
#include "Factories/AnimBlueprintFactory.h"
#include "Factories/AnimMontageFactory.h"
#include "Factories/AnimSequenceFactory.h"
#include "Factories/BlendSpaceFactoryNew.h"
#include "K2Node_VariableGet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "PhysicsAssetUtils.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/PhysicsConstraintTemplate.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "RootMotionModifier_SkewWarp.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogAshenEnemyAnimBuilder, Log, All);

namespace AshenEnemyAnimBuilderInternal
{
	static constexpr const TCHAR* BaseDir         = TEXT("/Game/Art/Animations/Enemy3P");
	static constexpr const TCHAR* MontageDir      = TEXT("/Game/Art/Animations/Enemy3P/Montages");
	static constexpr const TCHAR* SkelPath        = TEXT("/Game/MetaHumans/Common/SK_Ashen_MetaHuman.SK_Ashen_MetaHuman");
	static constexpr const TCHAR* BodyMeshPath    = TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body.MHC_JohnAshenSpire_Body");
	static constexpr const TCHAR* SwordGripPath   = TEXT("/Game/Art/Animations/JohnAshenSpire/HandPoses/A_John_Grip_ArmingSword");
	static constexpr const TCHAR* OffhandReadyPath= TEXT("/Game/Art/Animations/JohnAshenSpire/HandPoses/A_John_Hand_OffhandReady");

	bool SaveAssetPackage(UObject* Asset)
	{
		if (!Asset)
		{
			return false;
		}
		UPackage* Pkg = Asset->GetOutermost();
		if (!Pkg)
		{
			return false;
		}
		Pkg->MarkPackageDirty();
		const FString Filename = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Pkg, Asset, *Filename, Args);
		if (!bSaved)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Failed to save package %s"), *Pkg->GetName());
		}
		return bSaved;
	}

	UAnimSequence* LoadClip(const TCHAR* PkgPath)
	{
		const FString Name = FPackageName::GetLongPackageAssetName(PkgPath);
		const FString ObjPath = FString::Printf(TEXT("%s.%s"), PkgPath, *Name);
		UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *ObjPath);
		if (!Seq)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Missing required AnimSequence: %s"), *ObjPath);
		}
		return Seq;
	}

	struct FBlendSampleSpec
	{
		const TCHAR* Clip;
		float DirDeg;
		float Speed;
	};

	UBlendSpace* BuildLocomotionBlendSpace(
		const TCHAR* OutBaseDir, const TCHAR* OutBSName,
		USkeleton* Skel, USkeletalMesh* PreviewMesh,
		float MaxSpeed, const TArray<FBlendSampleSpec>& Specs)
	{
		const FString PkgPath = FString::Printf(TEXT("%s/%s"), OutBaseDir, OutBSName);
		const FString ObjPath = FString::Printf(TEXT("%s.%s"), *PkgPath, OutBSName);
		UBlendSpace* BS = LoadObject<UBlendSpace>(nullptr, *ObjPath);
		if (!BS)
		{
			UPackage* Pkg = CreatePackage(*PkgPath);
			if (!Pkg) { return nullptr; }
			UBlendSpaceFactoryNew* Factory = NewObject<UBlendSpaceFactoryNew>();
			Factory->TargetSkeleton = Skel;
			Factory->PreviewSkeletalMesh = PreviewMesh;
			BS = Cast<UBlendSpace>(Factory->FactoryCreateNew(
				UBlendSpace::StaticClass(), Pkg, OutBSName,
				RF_Public | RF_Standalone, nullptr, GWarn));
			if (BS)
			{
				FAssetRegistryModule::AssetCreated(BS);
			}
		}
		if (!BS)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Failed creating %s"), OutBSName);
			return nullptr;
		}

		BS->Modify();
		BS->SetSkeleton(Skel);
		BS->SetPreviewMesh(PreviewMesh, false);

		FBlendParameter& ParamX = const_cast<FBlendParameter&>(BS->GetBlendParameter(0));
		ParamX.DisplayName = TEXT("DirectionDeg");
		ParamX.Min = -180.f;
		ParamX.Max = 180.f;
		ParamX.GridNum = 8;
		ParamX.bSnapToGrid = false;
		ParamX.bWrapInput = true;

		FBlendParameter& ParamY = const_cast<FBlendParameter&>(BS->GetBlendParameter(1));
		ParamY.DisplayName = TEXT("GroundSpeed");
		ParamY.Min = 0.f;
		ParamY.Max = MaxSpeed;
		ParamY.GridNum = 4;
		ParamY.bSnapToGrid = false;
		ParamY.bWrapInput = false;

		BS->InterpolationParam[0].InterpolationTime = 0.18f;
		BS->InterpolationParam[1].InterpolationTime = 0.16f;

		while (BS->GetNumberOfBlendSamples() > 0)
		{
			BS->DeleteSample(BS->GetNumberOfBlendSamples() - 1);
		}

		for (const FBlendSampleSpec& S : Specs)
		{
			UAnimSequence* Seq = LoadClip(S.Clip);
			if (!Seq)
			{
				return nullptr;
			}
			const int32 Idx = BS->AddSample(Seq, FVector(S.DirDeg, S.Speed, 0.f));
			if (Idx == INDEX_NONE)
			{
				UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("BlendSpace AddSample failed for %s at (%.0f, %.0f)"), S.Clip, S.DirDeg, S.Speed);
				return nullptr;
			}
		}

		BS->ValidateSampleData();
		BS->ResampleData();
		BS->PostEditChange();

		if (!SaveAssetPackage(BS))
		{
			return nullptr;
		}
		UE_LOG(LogAshenEnemyAnimBuilder, Display, TEXT("ENEMY_ANIM_BS_OK name=%s samples=%d"), OutBSName, BS->GetNumberOfBlendSamples());
		return BS;
	}

	UBlendSpace* BuildCombatLocomotionBlendSpace(USkeleton* Skel, USkeletalMesh* PreviewMesh)
	{
		const TArray<FBlendSampleSpec> Specs = {
			// Speed 0: 1H sword-only combat idle across full heading ring (Hayden 2026-12-08)
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Idle_01"), -180.f, 0.f },
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Idle_01"),  -90.f, 0.f },
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Idle_01"),    0.f, 0.f },
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Idle_01"),   90.f, 0.f },
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Idle_01"),  180.f, 0.f },
			// Speed 180: Athletic 8-direction mocap Walk (replaces AniBearlee crouched shield-walk; upper body layered with sword-ready idle in ABP)
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Locomotion/A_John_Neutral_Walk_Loop_B"),  -180.f, 180.f },
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Locomotion/A_John_Neutral_Walk_Loop_BL"), -135.f, 180.f },
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Locomotion/A_John_Neutral_Walk_Loop_LL"),  -90.f, 180.f },
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Locomotion/A_John_Neutral_Walk_Loop_FL"),  -45.f, 180.f },
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Locomotion/A_John_Neutral_Walk_Loop_F"),     0.f, 180.f },
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Locomotion/A_John_Neutral_Walk_Loop_FR"),   45.f, 180.f },
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Locomotion/A_John_Neutral_Walk_Loop_RL"),   90.f, 180.f },
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Locomotion/A_John_Neutral_Walk_Loop_BR"),  135.f, 180.f },
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Locomotion/A_John_Neutral_Walk_Loop_B"),   180.f, 180.f },
			// Speed 430: Athletic 8-direction mocap Run (upper body layered with sword-ready idle in ABP)
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Locomotion/A_John_Neutral_Run_Loop_B"),  -180.f, 430.f },
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Locomotion/A_John_Neutral_Run_Loop_BL"), -135.f, 430.f },
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Locomotion/A_John_Neutral_Run_Loop_LL"),  -90.f, 430.f },
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Locomotion/A_John_Neutral_Run_Loop_FL"),  -45.f, 430.f },
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Locomotion/A_John_Neutral_Run_Loop_F"),     0.f, 430.f },
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Locomotion/A_John_Neutral_Run_Loop_FR"),   45.f, 430.f },
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Locomotion/A_John_Neutral_Run_Loop_RL"),   90.f, 430.f },
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Locomotion/A_John_Neutral_Run_Loop_BR"),  135.f, 430.f },
			{ TEXT("/Game/Art/Animations/JohnAshenSpire/Locomotion/A_John_Neutral_Run_Loop_B"),   180.f, 430.f },
		};
		return BuildLocomotionBlendSpace(BaseDir, TEXT("BS_Enemy3P_CombatLocomotion"), Skel, PreviewMesh, 430.f, Specs);
	}

	struct FMontageSpec
	{
		FString Name;
		FString ClipPkg;
		bool bIsAttack = false;
		bool bAddMotionWarpWindup = false;
		float WindupEndSec = 0.f;
		float ActiveEndSec = 0.f;
		float RecoveryEndSec = 0.f;
		float BlendInSec = 0.12f;
		float BlendOutSec = 0.18f;
	};

	bool LoadMontageSpecsFromJsonFile(const TCHAR* JsonFileName, TArray<FMontageSpec>& OutSpecs)
	{
		OutSpecs.Reset();
		const FString JsonPath = FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("Animation"), JsonFileName);
		FString Raw;
		if (!FFileHelper::LoadFileToString(Raw, *JsonPath))
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Missing montage timing source of truth: %s"), *JsonPath);
			return false;
		}
		TSharedPtr<FJsonObject> RootObj;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Raw);
		if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Failed parsing JSON: %s"), *JsonPath);
			return false;
		}
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (!RootObj->TryGetArrayField(TEXT("montages"), Arr) || !Arr || Arr->Num() == 0)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Missing or empty 'montages' array in %s"), *JsonPath);
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Val : *Arr)
		{
			const TSharedPtr<FJsonObject> Obj = Val.IsValid() ? Val->AsObject() : nullptr;
			if (!Obj.IsValid()) { return false; }
			FMontageSpec S;
			S.Name = Obj->GetStringField(TEXT("name"));
			S.ClipPkg = Obj->GetStringField(TEXT("clip"));
			S.bIsAttack = Obj->GetBoolField(TEXT("is_attack"));
			S.bAddMotionWarpWindup = Obj->GetBoolField(TEXT("motion_warp_windup"));
			S.WindupEndSec = static_cast<float>(Obj->GetNumberField(TEXT("windup_end_s")));
			S.ActiveEndSec = static_cast<float>(Obj->GetNumberField(TEXT("active_end_s")));
			S.RecoveryEndSec = static_cast<float>(Obj->GetNumberField(TEXT("recovery_end_s")));
			S.BlendInSec = static_cast<float>(Obj->GetNumberField(TEXT("blend_in_s")));
			S.BlendOutSec = static_cast<float>(Obj->GetNumberField(TEXT("blend_out_s")));
			if (S.Name.IsEmpty() || S.ClipPkg.IsEmpty()) { return false; }
			OutSpecs.Add(MoveTemp(S));
		}
		return OutSpecs.Num() > 0;
	}

	void AddPhaseNotifyState(UAnimMontage* Montage, int32 TrackIdx, EAshenCombatPhase Phase, float StartSec, float EndSec)
	{
		FAnimNotifyEvent Event;
		Event.TriggerTimeOffset = GetTriggerTimeOffsetForType(EAnimEventTriggerOffsets::NoOffset);
		Event.EndTriggerTimeOffset = GetTriggerTimeOffsetForType(EAnimEventTriggerOffsets::NoOffset);
		Event.TrackIndex = TrackIdx;

		UAshenANS_AttackPhaseWindow* StateObj = NewObject<UAshenANS_AttackPhaseWindow>(Montage, NAME_None, RF_Transactional);
		StateObj->Phase = Phase;
		Event.NotifyStateClass = StateObj;
		Event.NotifyName = FName(*StateObj->GetNotifyName_Implementation());
		Event.Link(Montage, StartSec);
		Event.EndLink.Link(Montage, EndSec);
		Event.SetDuration(FMath::Max(0.02f, EndSec - StartSec));
		Montage->Notifies.Add(Event);
	}

	void AddMotionWarpWindupNotify(UAnimMontage* Montage, int32 TrackIdx, float StartSec, float EndSec)
	{
		FAnimNotifyEvent Event;
		Event.TriggerTimeOffset = GetTriggerTimeOffsetForType(EAnimEventTriggerOffsets::NoOffset);
		Event.EndTriggerTimeOffset = GetTriggerTimeOffsetForType(EAnimEventTriggerOffsets::NoOffset);
		Event.TrackIndex = TrackIdx;

		UAnimNotifyState_MotionWarping* WarpState = NewObject<UAnimNotifyState_MotionWarping>(Montage, NAME_None, RF_Transactional);
		URootMotionModifier_SkewWarp* SkewMod = NewObject<URootMotionModifier_SkewWarp>(WarpState, NAME_None, RF_Transactional);
		SkewMod->WarpTargetName = FName(TEXT("AttackTarget"));
		SkewMod->bWarpTranslation = true;
		SkewMod->bIgnoreZAxis = true;
		SkewMod->bWarpRotation = true;
		SkewMod->RotationType = EMotionWarpRotationType::Facing;
		WarpState->RootMotionModifier = SkewMod;

		Event.NotifyStateClass = WarpState;
		Event.NotifyName = FName(TEXT("MotionWarping:AttackTarget"));
		Event.Link(Montage, StartSec);
		Event.EndLink.Link(Montage, EndSec);
		Event.SetDuration(FMath::Max(0.05f, EndSec - StartSec));
		Montage->Notifies.Add(Event);
	}

	UAnimMontage* BuildSingleMontageInDir(const TCHAR* OutMontageDir, const FMontageSpec& Spec, USkeleton* Skel, USkeletalMesh* PreviewMesh)
	{
		UAnimSequence* Seq = LoadClip(*Spec.ClipPkg);
		if (!Seq)
		{
			return nullptr;
		}

		const FString PkgPath = FString::Printf(TEXT("%s/%s"), OutMontageDir, *Spec.Name);
		const FString ObjPath = FString::Printf(TEXT("%s.%s"), *PkgPath, *Spec.Name);
		UAnimMontage* Montage = LoadObject<UAnimMontage>(nullptr, *ObjPath);
		if (!Montage)
		{
			UPackage* Pkg = CreatePackage(*PkgPath);
			if (!Pkg) { return nullptr; }
			UAnimMontageFactory* Factory = NewObject<UAnimMontageFactory>();
			Factory->TargetSkeleton = Skel;
			Factory->SourceAnimation = Seq;
			Montage = Cast<UAnimMontage>(Factory->FactoryCreateNew(
				UAnimMontage::StaticClass(), Pkg, *Spec.Name,
				RF_Public | RF_Standalone, nullptr, GWarn));
			if (Montage)
			{
				FAssetRegistryModule::AssetCreated(Montage);
			}
		}
		if (!Montage)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Failed creating montage %s"), *Spec.Name);
			return nullptr;
		}

		Montage->Modify();
		Montage->SetSkeleton(Skel);
		Montage->SetPreviewMesh(PreviewMesh, false);

		// Ensure DefaultSlot track has exact single AnimSegment pointing to Seq
		const float SeqLen = FMath::Max(0.1f, Seq->GetPlayLength());
		Montage->SlotAnimTracks.Reset();
		FSlotAnimationTrack& SlotTrack = Montage->SlotAnimTracks.AddDefaulted_GetRef();
		SlotTrack.SlotName = FName(TEXT("DefaultSlot"));
		FAnimSegment Seg;
		Seg.SetAnimReference(Seq, true);
		Seg.StartPos = 0.f;
		Seg.AnimStartTime = 0.f;
		Seg.AnimEndTime = SeqLen;
		Seg.AnimPlayRate = 1.f;
		Seg.LoopingCount = 1;
		SlotTrack.AnimTrack.AnimSegments.Add(Seg);

		// Ensure clean Default composite section at 0.0
		Montage->CompositeSections.Reset();
		FCompositeSection DefaultSec;
		DefaultSec.SectionName = FName(TEXT("Default"));
		DefaultSec.Link(Montage, 0.f);
		Montage->CompositeSections.Add(DefaultSec);

		Montage->SetCompositeLength(SeqLen);
		Montage->BlendIn.SetBlendTime(Spec.BlendInSec);
		Montage->BlendIn.SetBlendOption(EAlphaBlendOption::HermiteCubic);
		Montage->BlendOut.SetBlendTime(Spec.BlendOutSec);
		Montage->BlendOut.SetBlendOption(EAlphaBlendOption::HermiteCubic);
		Montage->BlendOutTriggerTime = -1.f;
		Montage->bEnableAutoBlendOut = true;

		// Rebuild notify tracks deterministically
		Montage->AnimNotifyTracks.Reset();
		Montage->Notifies.Reset();
		FAnimNotifyTrack PhaseTrack;
		PhaseTrack.TrackName = FName(TEXT("CombatPhases"));
		PhaseTrack.TrackColor = FLinearColor(0.95f, 0.55f, 0.15f, 1.f);
		Montage->AnimNotifyTracks.Add(PhaseTrack);

		if (Spec.bIsAttack)
		{
			const float WEnd = FMath::Clamp(Spec.WindupEndSec, 0.08f, SeqLen - 0.15f);
			const float AEnd = FMath::Clamp(Spec.ActiveEndSec, WEnd + 0.08f, SeqLen - 0.06f);
			const float REnd = FMath::Clamp(Spec.RecoveryEndSec, AEnd + 0.12f, SeqLen);

			AddPhaseNotifyState(Montage, 0, EAshenCombatPhase::Windup,   0.f,  WEnd);
			AddPhaseNotifyState(Montage, 0, EAshenCombatPhase::Active,   WEnd, AEnd);
			AddPhaseNotifyState(Montage, 0, EAshenCombatPhase::Recovery, AEnd, REnd);

			if (Spec.bAddMotionWarpWindup)
			{
				FAnimNotifyTrack WarpTrack;
				WarpTrack.TrackName = FName(TEXT("MotionWarping"));
				WarpTrack.TrackColor = FLinearColor(0.20f, 0.72f, 0.98f, 1.f);
				Montage->AnimNotifyTracks.Add(WarpTrack);
				// Warp strictly during Windup (0 .. WEnd); ends right when Active starts so sidesteps stay honest!
				AddMotionWarpWindupNotify(Montage, 1, 0.02f, WEnd);
			}
		}

		Montage->RefreshCacheData();
		Montage->PostEditChange();

		// Fail-closed self-check on attack montages
		if (Spec.bIsAttack)
		{
			FAshenMontagePhaseTimings Extracted;
			if (!UAshenANS_AttackPhaseWindow::ExtractMontagePhaseTimings(Montage, Extracted))
			{
				UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Self-check FAILED: ExtractMontagePhaseTimings rejected %s"), *Spec.Name);
				return nullptr;
			}
			if (Spec.bAddMotionWarpWindup && !Extracted.bHasMotionWarpWindup)
			{
				UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Self-check FAILED: Missing Windup-only MotionWarping notify on %s"), *Spec.Name);
				return nullptr;
			}
		}

		if (!SaveAssetPackage(Montage))
		{
			return nullptr;
		}
		UE_LOG(LogAshenEnemyAnimBuilder, Display, TEXT("ENEMY_ANIM_MONTAGE_OK %s len=%.3fs attack=%d warp=%d"),
			*Spec.Name, SeqLen, Spec.bIsAttack ? 1 : 0, Spec.bAddMotionWarpWindup ? 1 : 0);
		return Montage;
	}

	UEdGraphPin* FindPinContaining(UEdGraphNode* Node, EEdGraphPinDirection Dir, const TCHAR* NameSubstr)
	{
		if (!Node) { return nullptr; }
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin && Pin->Direction == Dir && Pin->PinName.ToString().Contains(NameSubstr))
			{
				return Pin;
			}
		}
		return nullptr;
	}

	UEdGraphPin* FindPosePin(UEdGraphNode* Node, EEdGraphPinDirection Dir, int32 Index = 0)
	{
		if (!Node) { return nullptr; }
		int32 Seen = 0;
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin && Pin->Direction == Dir && Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Struct)
			{
				if (Seen == Index)
				{
					return Pin;
				}
				Seen++;
			}
		}
		return nullptr;
	}

	UK2Node_VariableGet* SpawnMemberVarGet(UAnimationGraph* Graph, FName VarName, int32 PosX, int32 PosY)
	{
		FGraphNodeCreator<UK2Node_VariableGet> Creator(*Graph);
		UK2Node_VariableGet* Node = Creator.CreateNode();
		Node->VariableReference.SetSelfMember(VarName);
		Node->NodePosX = PosX;
		Node->NodePosY = PosY;
		Creator.Finalize();
		return Node;
	}

	/**
	 * Builds a deterministic 1-frame dual-hand MetaHuman pose (A_Enemy3P_HandPose_Combat):
	 *  - Right hand descendants (hand_r children): Hayden-approved A_John_Grip_ArmingSword local rotations + RefSkeleton translations.
	 *  - Left hand descendants (hand_l children): mirrored A_John_Hand_OffhandReady (_r -> _l) local rotations + RefSkeleton translations.
	 * Layered after DefaultSlot in ABP_Ashen_Enemy3P so IK-retargeted finger twists from Fab clips never deform MetaHuman hands.
	 */
	UAnimSequence* BuildCombatHandPoseSequence(USkeleton* Skel, USkeletalMesh* PreviewMesh)
	{
		UAnimSequence* SwordGripSeq = LoadClip(SwordGripPath);
		UAnimSequence* OffhandSeq   = LoadClip(OffhandReadyPath);
		if (!SwordGripSeq || !OffhandSeq || !Skel || !PreviewMesh)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Missing hand pose source(s): %s or %s"), SwordGripPath, OffhandReadyPath);
			return nullptr;
		}
		const IAnimationDataModel* SwordModel   = SwordGripSeq->GetDataModel();
		const IAnimationDataModel* OffhandModel = OffhandSeq->GetDataModel();
		if (!SwordModel || !OffhandModel)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Hand pose source AnimSequence has null DataModel"));
			return nullptr;
		}

		const FString PkgPath = FString::Printf(TEXT("%s/A_Enemy3P_HandPose_Combat"), BaseDir);
		const FString ObjPath = FString::Printf(TEXT("%s.A_Enemy3P_HandPose_Combat"), *PkgPath);
		UAnimSequence* HandSeq = LoadObject<UAnimSequence>(nullptr, *ObjPath);
		if (!HandSeq)
		{
			UPackage* Pkg = CreatePackage(*PkgPath);
			if (!Pkg) { return nullptr; }
			UAnimSequenceFactory* Factory = NewObject<UAnimSequenceFactory>();
			Factory->TargetSkeleton = Skel;
			Factory->PreviewSkeletalMesh = PreviewMesh;
			HandSeq = Cast<UAnimSequence>(Factory->FactoryCreateNew(
				UAnimSequence::StaticClass(), Pkg, TEXT("A_Enemy3P_HandPose_Combat"),
				RF_Public | RF_Standalone, nullptr, GWarn));
			if (HandSeq)
			{
				FAssetRegistryModule::AssetCreated(HandSeq);
			}
		}
		if (!HandSeq)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Failed creating A_Enemy3P_HandPose_Combat"));
			return nullptr;
		}

		HandSeq->Modify();
		HandSeq->SetSkeleton(Skel);
		HandSeq->SetPreviewMesh(PreviewMesh, false);
		HandSeq->SetRetargetSourceAsset(PreviewMesh);
		HandSeq->bEnableRootMotion = false;
		HandSeq->bForceRootLock = true;

		const FReferenceSkeleton& RefSkel = PreviewMesh->GetRefSkeleton();
		const TArray<FTransform>& RefPose = RefSkel.GetRefBonePose();
		const int32 HandRIdx = RefSkel.FindBoneIndex(FName(TEXT("hand_r")));
		const int32 HandLIdx = RefSkel.FindBoneIndex(FName(TEXT("hand_l")));
		if (HandRIdx == INDEX_NONE || HandLIdx == INDEX_NONE)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Missing hand_r or hand_l on PreviewMesh RefSkeleton"));
			return nullptr;
		}

		auto IsDescendantOf = [&](int32 BoneIdx, int32 AncestorIdx) -> bool
		{
			for (int32 P = RefSkel.GetParentIndex(BoneIdx), Guard = 0; P != INDEX_NONE && Guard < 16; P = RefSkel.GetParentIndex(P), ++Guard)
			{
				if (P == AncestorIdx)
				{
					return true;
				}
			}
			return false;
		};

		IAnimationDataController& Ctrl = HandSeq->GetController();
		Ctrl.OpenBracket(FText::FromString(TEXT("Build Enemy3P Combat Hand Pose")), false);
		Ctrl.InitializeModel();
		Ctrl.ResetModel(false);
		Ctrl.SetFrameRate(FFrameRate(30, 1), false);
		Ctrl.SetNumberOfFrames(FFrameNumber(1), false);

		int32 PosedRightCount = 0;
		int32 PosedLeftCount = 0;
		for (int32 BoneIdx = 0; BoneIdx < RefSkel.GetNum(); ++BoneIdx)
		{
			const FName BoneName = RefSkel.GetBoneName(BoneIdx);
			const FTransform& RefTm = RefPose[BoneIdx];
			FQuat OutRot = RefTm.GetRotation();
			const FVector OutPos = RefTm.GetTranslation();
			const FVector OutScale = FVector::OneVector;

			if (IsDescendantOf(BoneIdx, HandRIdx))
			{
				if (SwordModel->IsValidBoneTrackName(BoneName))
				{
					OutRot = SwordModel->GetBoneTrackTransform(BoneName, FFrameNumber(0)).GetRotation().GetNormalized();
					PosedRightCount++;
				}
			}
			else if (IsDescendantOf(BoneIdx, HandLIdx))
			{
				// Mirror right-hand authored A_John_Hand_OffhandReady onto left hand bones (_l -> _r), matching UAshenAnimInstance
				FString NameStr = BoneName.ToString();
				if (NameStr.EndsWith(TEXT("_l")))
				{
					NameStr.LeftChopInline(2);
					const FName MirrorSrcName(*(NameStr + TEXT("_r")));
					if (OffhandModel->IsValidBoneTrackName(MirrorSrcName))
					{
						OutRot = OffhandModel->GetBoneTrackTransform(MirrorSrcName, FFrameNumber(0)).GetRotation().GetNormalized();
						PosedLeftCount++;
					}
				}
			}

			Ctrl.AddBoneCurve(BoneName, false);
			const TArray<FVector> PosKeys = { OutPos, OutPos };
			const TArray<FQuat> RotKeys = { OutRot, OutRot };
			const TArray<FVector> ScaleKeys = { OutScale, OutScale };
			Ctrl.SetBoneTrackKeys(BoneName, PosKeys, RotKeys, ScaleKeys, false);
		}

		Ctrl.NotifyPopulated();
		Ctrl.CloseBracket(false);
		HandSeq->PostEditChange();

		if (PosedRightCount < 15 || PosedLeftCount < 15)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Hand pose build incomplete: right=%d left=%d (expected >=15 each)"),
				PosedRightCount, PosedLeftCount);
			return nullptr;
		}
		if (!SaveAssetPackage(HandSeq))
		{
			return nullptr;
		}
		UE_LOG(LogAshenEnemyAnimBuilder, Display, TEXT("ENEMY_ANIM_HANDPOSE_OK right=%d left=%d"), PosedRightCount, PosedLeftCount);
		return HandSeq;
	}

	UAnimBlueprint* BuildEnemyAnimBlueprintFromSpec(
		const TCHAR* OutBaseDir, const TCHAR* OutABPName,
		USkeleton* Skel, USkeletalMesh* PreviewMesh, UBlendSpace* LocoBS, UAnimSequence* HandPoseSeq,
		const TCHAR* GuardLoopPkg, const TCHAR* GroggyLoopPkg, const TCHAR* OptionalUpperReadyIdlePkg,
		bool bArmOnlyUpperReadyBlend = false)
	{
		UAnimSequence* GuardLoop = LoadClip(GuardLoopPkg);
		UAnimSequence* GroggyLoop = LoadClip(GroggyLoopPkg);
		UAnimSequence* SwordReadyIdle = OptionalUpperReadyIdlePkg ? LoadClip(OptionalUpperReadyIdlePkg) : nullptr;
		if (!LocoBS || !GuardLoop || !GroggyLoop || (OptionalUpperReadyIdlePkg && !SwordReadyIdle))
		{
			return nullptr;
		}

		const FString PkgPath = FString::Printf(TEXT("%s/%s"), OutBaseDir, OutABPName);
		const FString ObjPath = FString::Printf(TEXT("%s.%s"), *PkgPath, OutABPName);
		UAnimBlueprint* AnimBP = LoadObject<UAnimBlueprint>(nullptr, *ObjPath);
		if (!AnimBP)
		{
			UPackage* Pkg = CreatePackage(*PkgPath);
			if (!Pkg) { return nullptr; }
			UAnimBlueprintFactory* Factory = NewObject<UAnimBlueprintFactory>();
			Factory->TargetSkeleton = Skel;
			Factory->ParentClass = UAshenEnemyAnimInstance::StaticClass();
			Factory->BlueprintType = BPTYPE_Normal;
			AnimBP = Cast<UAnimBlueprint>(Factory->FactoryCreateNew(
				UAnimBlueprint::StaticClass(), Pkg, OutABPName,
				RF_Public | RF_Standalone, nullptr, GWarn));
			if (AnimBP)
			{
				FAssetRegistryModule::AssetCreated(AnimBP);
			}
		}
		if (!AnimBP)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Failed creating %s"), OutABPName);
			return nullptr;
		}

		AnimBP->Modify();
		AnimBP->ParentClass = UAshenEnemyAnimInstance::StaticClass();
		AnimBP->TargetSkeleton = Skel;
		AnimBP->SetPreviewMesh(PreviewMesh, false);

		// Locate AnimGraph
		UAnimationGraph* AnimGraph = nullptr;
		for (UEdGraph* Graph : AnimBP->FunctionGraphs)
		{
			if (UAnimationGraph* AG = Cast<UAnimationGraph>(Graph))
			{
				AnimGraph = AG;
				break;
			}
		}
		if (!AnimGraph)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("ABP_Ashen_Enemy3P has no UAnimationGraph"));
			return nullptr;
		}

		// Keep the Root node, delete any previous non-root nodes so rebuilds are 100% idempotent
		UAnimGraphNode_Root* RootNode = nullptr;
		TArray<UEdGraphNode*> ToRemove;
		for (UEdGraphNode* Node : AnimGraph->Nodes)
		{
			if (UAnimGraphNode_Root* R = Cast<UAnimGraphNode_Root>(Node))
			{
				RootNode = R;
			}
			else if (Node)
			{
				ToRemove.Add(Node);
			}
		}
		for (UEdGraphNode* N : ToRemove)
		{
			AnimGraph->RemoveNode(N);
		}
		if (!RootNode)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("ABP_Ashen_Enemy3P has no UAnimGraphNode_Root"));
			return nullptr;
		}
		RootNode->NodePosX = 800;
		RootNode->NodePosY = 0;

		// 1. BlendSpace Player (BS_Enemy3P_CombatLocomotion)
		FGraphNodeCreator<UAnimGraphNode_BlendSpacePlayer> BSCreator(*AnimGraph);
		UAnimGraphNode_BlendSpacePlayer* BSNode = BSCreator.CreateNode();
		BSNode->SetAnimationAsset(LocoBS);
		BSNode->NodePosX = -520;
		BSNode->NodePosY = -120;
		BSCreator.Finalize();
		BSNode->ReconstructNode();

		UK2Node_VariableGet* DirVar = SpawnMemberVarGet(AnimGraph, FName(TEXT("DirectionDeg")), -780, -140);
		UK2Node_VariableGet* SpdVar = SpawnMemberVarGet(AnimGraph, FName(TEXT("GroundSpeed")),  -780, -40);
		UEdGraphPin* BSXPin = FindPinContaining(BSNode, EGPD_Input, TEXT("X"));
		UEdGraphPin* BSYPin = FindPinContaining(BSNode, EGPD_Input, TEXT("Y"));
		if (!BSXPin || !BSYPin || !DirVar->GetValuePin() || !SpdVar->GetValuePin())
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Failed locating BlendSpace X/Y pins on ABP_Ashen_Enemy3P"));
			return nullptr;
		}
		DirVar->GetValuePin()->MakeLinkTo(BSXPin);
		SpdVar->GetValuePin()->MakeLinkTo(BSYPin);

		// 1b. Optional upper-body weapon-ready layer:
		//     - Rival Climbers (bArmOnlyUpperReadyBlend=false): blend onto spine_02 for upright sword-ready stance.
		//     - Floor 1 Goblins (bArmOnlyUpperReadyBlend=true): blend onto clavicle_r/clavicle_l ONLY so locomotion's
		//       hunched torso and straight-ahead neck/head stare stay laser-locked on the player while chasing!
		UEdGraphNode* LocoOutNode = BSNode;
		if (SwordReadyIdle)
		{
			FGraphNodeCreator<UAnimGraphNode_SequencePlayer> SwordReadyCreator(*AnimGraph);
			UAnimGraphNode_SequencePlayer* SwordReadyNode = SwordReadyCreator.CreateNode();
			SwordReadyNode->SetAnimationAsset(SwordReadyIdle);
			SwordReadyNode->NodePosX = -520;
			SwordReadyNode->NodePosY = -320;
			SwordReadyCreator.Finalize();
			SwordReadyNode->ReconstructNode();

			FGraphNodeCreator<UAnimGraphNode_LayeredBoneBlend> UpperReadyCreator(*AnimGraph);
			UAnimGraphNode_LayeredBoneBlend* UpperReadyNode = UpperReadyCreator.CreateNode();
			UpperReadyNode->NodePosX = -320;
			UpperReadyNode->NodePosY = -140;
			UpperReadyNode->Node.BlendMode = ELayeredBoneBlendMode::BranchFilter;
			UpperReadyNode->Node.bMeshSpaceRotationBlend = true;
			UpperReadyNode->Node.LayerSetup.SetNum(1);
			if (bArmOnlyUpperReadyBlend)
			{
				FBranchFilter RightArmFilter;
				RightArmFilter.BoneName = FName(TEXT("clavicle_r"));
				RightArmFilter.BlendDepth = 0;
				UpperReadyNode->Node.LayerSetup[0].BranchFilters.Add(RightArmFilter);

				FBranchFilter LeftArmFilter;
				LeftArmFilter.BoneName = FName(TEXT("clavicle_l"));
				LeftArmFilter.BlendDepth = 0;
				UpperReadyNode->Node.LayerSetup[0].BranchFilters.Add(LeftArmFilter);
			}
			else
			{
				FBranchFilter SpineFilter;
				SpineFilter.BoneName = FName(TEXT("spine_02"));
				SpineFilter.BlendDepth = 0;
				UpperReadyNode->Node.LayerSetup[0].BranchFilters.Add(SpineFilter);
			}
			UpperReadyNode->Node.BlendWeights.SetNum(1);
			UpperReadyNode->Node.BlendWeights[0] = 0.78f;
			UpperReadyCreator.Finalize();
			UpperReadyNode->ReconstructNode();

			// Link dynamic UpperReadyWeight so idle clavicle pose fades out cleanly while sprinting/staggered!
			UK2Node_VariableGet* UpperWeightVar = SpawnMemberVarGet(AnimGraph, FName(TEXT("UpperReadyWeight")), -560, -240);
			UEdGraphPin* UpperWeightPin = FindPinContaining(UpperReadyNode, EGPD_Input, TEXT("BlendWeights"));
			if (!UpperWeightVar || !UpperWeightVar->GetValuePin() || !UpperWeightPin)
			{
				UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Failed locating UpperReadyWeight pin on UpperReadyNode"));
				return nullptr;
			}
			UpperWeightVar->GetValuePin()->MakeLinkTo(UpperWeightPin);

			UEdGraphPin* UpperBasePin = FindPosePin(UpperReadyNode, EGPD_Input, 0);
			UEdGraphPin* UpperLayerPin = FindPosePin(UpperReadyNode, EGPD_Input, 1);
			if (!UpperBasePin || !UpperLayerPin)
			{
				UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Failed locating UpperBodySwordReady LayeredBoneBlend pins"));
				return nullptr;
			}
			FindPosePin(BSNode, EGPD_Output, 0)->MakeLinkTo(UpperBasePin);
			FindPosePin(SwordReadyNode, EGPD_Output, 0)->MakeLinkTo(UpperLayerPin);
			LocoOutNode = UpperReadyNode;
		}

		// 2. Guard Loop Sequence Player
		FGraphNodeCreator<UAnimGraphNode_SequencePlayer> GuardCreator(*AnimGraph);
		UAnimGraphNode_SequencePlayer* GuardNode = GuardCreator.CreateNode();
		GuardNode->SetAnimationAsset(GuardLoop);
		GuardNode->NodePosX = -520;
		GuardNode->NodePosY = 120;
		GuardCreator.Finalize();
		GuardNode->ReconstructNode();

		// 3. Groggy Loop Sequence Player
		FGraphNodeCreator<UAnimGraphNode_SequencePlayer> GroggyCreator(*AnimGraph);
		UAnimGraphNode_SequencePlayer* GroggyNode = GroggyCreator.CreateNode();
		GroggyNode->SetAnimationAsset(GroggyLoop);
		GroggyNode->NodePosX = -120;
		GroggyNode->NodePosY = 240;
		GroggyCreator.Finalize();
		GroggyNode->ReconstructNode();

		auto ConfigureInertialBlendList = [](UAnimGraphNode_BlendListByBool* BlendNode, float TrueTime, float FalseTime) -> bool
		{
			if (!BlendNode) { return false; }
			UScriptStruct* BaseStruct = FAnimNode_BlendListBase::StaticStruct();
			FProperty* TransProp = BaseStruct->FindPropertyByName(TEXT("TransitionType"));
			FProperty* OptProp   = BaseStruct->FindPropertyByName(TEXT("BlendType"));
			FProperty* TimeProp  = BaseStruct->FindPropertyByName(TEXT("BlendTime"));
			if (!TransProp || !OptProp || !TimeProp)
			{
				UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("ConfigureInertialBlendList: missing reflected FAnimNode_BlendListBase property (Trans=%d Opt=%d Time=%d)"),
					TransProp != nullptr, OptProp != nullptr, TimeProp != nullptr);
				return false;
			}
			*TransProp->ContainerPtrToValuePtr<EBlendListTransitionType>(&BlendNode->Node) = EBlendListTransitionType::Inertialization;
			*OptProp->ContainerPtrToValuePtr<EAlphaBlendOption>(&BlendNode->Node) = EAlphaBlendOption::HermiteCubic;
			TArray<float>* Times = TimeProp->ContainerPtrToValuePtr<TArray<float>>(&BlendNode->Node);
			Times->SetNum(2);
			(*Times)[0] = TrueTime;
			(*Times)[1] = FalseTime;
			const TArray<float>& ReadTimes = BlendNode->Node.GetBlendTimes();
			return BlendNode->Node.GetTransitionType() == EBlendListTransitionType::Inertialization
				&& BlendNode->Node.GetBlendType() == EAlphaBlendOption::HermiteCubic
				&& ReadTimes.Num() == 2
				&& FMath::IsNearlyEqual(ReadTimes[0], TrueTime, 0.001f)
				&& FMath::IsNearlyEqual(ReadTimes[1], FalseTime, 0.001f);
		};

		// 4. BlendListByBool #1: bIsBlocking ? GuardLoop : LocomotionBS (Inertialized!)
		FGraphNodeCreator<UAnimGraphNode_BlendListByBool> BlockBlendCreator(*AnimGraph);
		UAnimGraphNode_BlendListByBool* BlockBlend = BlockBlendCreator.CreateNode();
		BlockBlend->NodePosX = -120;
		BlockBlend->NodePosY = -40;
		BlockBlendCreator.Finalize();
		if (!ConfigureInertialBlendList(BlockBlend, 0.14f, 0.16f))
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Failed enabling Inertialization on BlockBlend"));
			return nullptr;
		}
		BlockBlend->ReconstructNode();

		UK2Node_VariableGet* BlockVar = SpawnMemberVarGet(AnimGraph, FName(TEXT("bIsBlocking")), -380, -240);
		UEdGraphPin* BlockCondPin = FindPinContaining(BlockBlend, EGPD_Input, TEXT("ActiveValue"));
		UEdGraphPin* BlockTruePin = FindPosePin(BlockBlend, EGPD_Input, 0);
		UEdGraphPin* BlockFalsePin = FindPosePin(BlockBlend, EGPD_Input, 1);
		if (!BlockCondPin || !BlockTruePin || !BlockFalsePin)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Failed locating BlockBlend pins"));
			return nullptr;
		}
		BlockVar->GetValuePin()->MakeLinkTo(BlockCondPin);
		FindPosePin(GuardNode, EGPD_Output, 0)->MakeLinkTo(BlockTruePin);
		FindPosePin(LocoOutNode, EGPD_Output, 0)->MakeLinkTo(BlockFalsePin);

		// 5. BlendListByBool #2: bIsPostureBroken ? GroggyLoop : BlockBlend (Inertialized!)
		FGraphNodeCreator<UAnimGraphNode_BlendListByBool> GroggyBlendCreator(*AnimGraph);
		UAnimGraphNode_BlendListByBool* GroggyBlend = GroggyBlendCreator.CreateNode();
		GroggyBlend->NodePosX = 200;
		GroggyBlend->NodePosY = 0;
		GroggyBlendCreator.Finalize();
		if (!ConfigureInertialBlendList(GroggyBlend, 0.14f, 0.18f))
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Failed enabling Inertialization on GroggyBlend"));
			return nullptr;
		}
		GroggyBlend->ReconstructNode();

		UK2Node_VariableGet* GroggyVar = SpawnMemberVarGet(AnimGraph, FName(TEXT("bIsPostureBroken")), -40, -180);
		UEdGraphPin* GroggyCondPin = FindPinContaining(GroggyBlend, EGPD_Input, TEXT("ActiveValue"));
		UEdGraphPin* GroggyTruePin = FindPosePin(GroggyBlend, EGPD_Input, 0);
		UEdGraphPin* GroggyFalsePin = FindPosePin(GroggyBlend, EGPD_Input, 1);
		if (!GroggyCondPin || !GroggyTruePin || !GroggyFalsePin)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Failed locating GroggyBlend pins"));
			return nullptr;
		}
		GroggyVar->GetValuePin()->MakeLinkTo(GroggyCondPin);
		FindPosePin(GroggyNode, EGPD_Output, 0)->MakeLinkTo(GroggyTruePin);
		FindPosePin(BlockBlend, EGPD_Output, 0)->MakeLinkTo(GroggyFalsePin);

		// 6. DefaultSlot Node
		FGraphNodeCreator<UAnimGraphNode_Slot> SlotCreator(*AnimGraph);
		UAnimGraphNode_Slot* SlotNode = SlotCreator.CreateNode();
		SlotNode->Node.SlotName = FName(TEXT("DefaultSlot"));
		SlotNode->NodePosX = 480;
		SlotNode->NodePosY = 0;
		SlotCreator.Finalize();
		SlotNode->ReconstructNode();

		// 7-8. Optional Combat Hand Pose + LayeredBoneBlend (bipeds with hand_r/hand_l only; quadrupeds/beasts pass HandPoseSeq=nullptr)
		UEdGraphNode* PreInertialOutNode = SlotNode;
		if (HandPoseSeq)
		{
			FGraphNodeCreator<UAnimGraphNode_SequencePlayer> HandPoseCreator(*AnimGraph);
			UAnimGraphNode_SequencePlayer* HandPoseNode = HandPoseCreator.CreateNode();
			HandPoseNode->SetAnimationAsset(HandPoseSeq);
			HandPoseNode->NodePosX = 480;
			HandPoseNode->NodePosY = 220;
			HandPoseCreator.Finalize();
			HandPoseNode->ReconstructNode();

			FGraphNodeCreator<UAnimGraphNode_LayeredBoneBlend> HandBlendCreator(*AnimGraph);
			UAnimGraphNode_LayeredBoneBlend* HandBlend = HandBlendCreator.CreateNode();
			HandBlend->NodePosX = 820;
			HandBlend->NodePosY = 0;
			HandBlendCreator.Finalize();

			HandBlend->Node.BlendMode = ELayeredBoneBlendMode::BranchFilter;
			HandBlend->Node.bMeshSpaceRotationBlend = false;
			HandBlend->Node.bMeshSpaceScaleBlend = false;
			HandBlend->Node.bBlendRootMotionBasedOnRootBone = true;
			HandBlend->Node.CurveBlendOption = ECurveBlendOption::UseBasePose;
			HandBlend->Node.LayerSetup.SetNum(1);
			HandBlend->Node.LayerSetup[0].BranchFilters.Reset();

			const FReferenceSkeleton& RefSkel = PreviewMesh->GetRefSkeleton();
			const int32 HandRIdx = RefSkel.FindBoneIndex(FName(TEXT("hand_r")));
			const int32 HandLIdx = RefSkel.FindBoneIndex(FName(TEXT("hand_l")));
			for (int32 BoneIdx = 0; BoneIdx < RefSkel.GetNum(); ++BoneIdx)
			{
				const int32 ParentIdx = RefSkel.GetParentIndex(BoneIdx);
				if (ParentIdx == HandRIdx || ParentIdx == HandLIdx)
				{
					FBranchFilter Filter;
					Filter.BoneName = RefSkel.GetBoneName(BoneIdx);
					Filter.BlendDepth = 0;
					HandBlend->Node.LayerSetup[0].BranchFilters.Add(Filter);
				}
			}
			if (HandBlend->Node.LayerSetup[0].BranchFilters.Num() < 10)
			{
				UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Expected >=10 hand child branch filters, got %d"),
					HandBlend->Node.LayerSetup[0].BranchFilters.Num());
				return nullptr;
			}
			HandBlend->Node.BlendWeights = { 1.0f };
			HandBlend->Node.InvalidatePerBoneBlendWeights();
			HandBlend->ReconstructNode();

			UEdGraphPin* HandBlendBaseIn = FindPosePin(HandBlend, EGPD_Input, 0);
			UEdGraphPin* HandBlendLayerIn = FindPosePin(HandBlend, EGPD_Input, 1);
			UEdGraphPin* HandPoseOut = FindPosePin(HandPoseNode, EGPD_Output, 0);
			UEdGraphPin* SlotOut = FindPosePin(SlotNode, EGPD_Output, 0);
			if (!SlotOut || !HandBlendBaseIn || !HandBlendLayerIn || !HandPoseOut)
			{
				UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Failed locating HandBlend pose pins"));
				return nullptr;
			}
			SlotOut->MakeLinkTo(HandBlendBaseIn);
			HandPoseOut->MakeLinkTo(HandBlendLayerIn);
			PreInertialOutNode = HandBlend;
		}

		// 9. Single top-level Inertialization node right before Root (handles all upstream BlendListByBool + Montage inertial requests!)
		FGraphNodeCreator<UAnimGraphNode_Inertialization> InertialCreator(*AnimGraph);
		UAnimGraphNode_Inertialization* InertialNode = InertialCreator.CreateNode();
		InertialNode->NodePosX = 1120;
		InertialNode->NodePosY = 0;
		InertialCreator.Finalize();
		InertialNode->ReconstructNode();

		RootNode->NodePosX = 1420;
		RootNode->NodePosY = 0;

		UEdGraphPin* SlotIn = FindPosePin(SlotNode, EGPD_Input, 0);
		UEdGraphPin* PreInertialOut = FindPosePin(PreInertialOutNode, EGPD_Output, 0);
		UEdGraphPin* InertialIn = FindPosePin(InertialNode, EGPD_Input, 0);
		UEdGraphPin* InertialOut = FindPosePin(InertialNode, EGPD_Output, 0);
		UEdGraphPin* RootIn = FindPosePin(RootNode, EGPD_Input, 0);
		if (!SlotIn || !PreInertialOut || !InertialIn || !InertialOut || !RootIn)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Failed locating DefaultSlot/Inertialization/Root pose pins"));
			return nullptr;
		}
		FindPosePin(GroggyBlend, EGPD_Output, 0)->MakeLinkTo(SlotIn);
		PreInertialOut->MakeLinkTo(InertialIn);
		InertialOut->MakeLinkTo(RootIn);

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(AnimBP);
		FKismetEditorUtilities::CompileBlueprint(AnimBP, EBlueprintCompileOptions::SkipGarbageCollection);

		if (AnimBP->Status == BS_Error || !AnimBP->GeneratedClass)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("ABP_Ashen_Enemy3P compile FAILED (Status=%d)"), static_cast<int32>(AnimBP->Status));
			return nullptr;
		}

		if (!SaveAssetPackage(AnimBP))
		{
			return nullptr;
		}
		UE_LOG(LogAshenEnemyAnimBuilder, Display, TEXT("ENEMY_ANIM_ABP_OK class=%s status=%d"),
			*GetNameSafe(AnimBP->GeneratedClass), static_cast<int32>(AnimBP->Status));
		return AnimBP;
	}
}

bool UAshenEnemyAnimBuilder::BuildEnemy3PAnimFoundation()
{
	using namespace AshenEnemyAnimBuilderInternal;

	USkeleton* Skel = LoadObject<USkeleton>(nullptr, SkelPath);
	USkeletalMesh* PreviewMesh = LoadObject<USkeletalMesh>(nullptr, BodyMeshPath);
	if (!Skel || !PreviewMesh)
	{
		UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Missing SK_Ashen_MetaHuman (%s) or BodyMesh (%s)"), SkelPath, BodyMeshPath);
		return false;
	}

	UBlendSpace* LocoBS = BuildCombatLocomotionBlendSpace(Skel, PreviewMesh);
	if (!LocoBS)
	{
		return false;
	}

	// Read montage specs directly from Config/Animation/Enemy3P_MontageTimings.json (emitted by ue5_retarget_enemy_3p.py)
	TArray<FMontageSpec> MontageSpecs;
	if (!LoadMontageSpecsFromJsonFile(TEXT("Enemy3P_MontageTimings.json"), MontageSpecs))
	{
		return false;
	}

	for (const FMontageSpec& Spec : MontageSpecs)
	{
		if (!BuildSingleMontageInDir(MontageDir, Spec, Skel, PreviewMesh))
		{
			return false;
		}
	}

	UAnimSequence* HandPoseSeq = BuildCombatHandPoseSequence(Skel, PreviewMesh);
	if (!HandPoseSeq)
	{
		return false;
	}

	UAnimBlueprint* AnimBP = BuildEnemyAnimBlueprintFromSpec(
		BaseDir, TEXT("ABP_Ashen_Enemy3P"),
		Skel, PreviewMesh, LocoBS, HandPoseSeq,
		TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Guard_Loop"),
		TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Groggy_Loop"),
		TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Idle_01"));
	if (!AnimBP)
	{
		return false;
	}

	UE_LOG(LogAshenEnemyAnimBuilder, Display, TEXT("ENEMY_ANIM_FOUNDATION_ALL_OK montages=%d"), MontageSpecs.Num());
	return true;
}

bool UAshenEnemyAnimBuilder::BuildGoblinAnimFoundation()
{
	using namespace AshenEnemyAnimBuilderInternal;

	static constexpr const TCHAR* GoblinBaseDir    = TEXT("/Game/Art/Animations/Goblin");
	static constexpr const TCHAR* GoblinMontageDir = TEXT("/Game/Art/Animations/Goblin/Montages");
	static constexpr const TCHAR* GoblinMeshPath   = TEXT("/Game/Art/Characters/Monsters/Goblin_Floor1/SKM_Monster_Goblin_Floor1.SKM_Monster_Goblin_Floor1");

	USkeletalMesh* PreviewMesh = LoadObject<USkeletalMesh>(nullptr, GoblinMeshPath);
	USkeleton* Skel = PreviewMesh ? PreviewMesh->GetSkeleton() : nullptr;
	if (!Skel || !PreviewMesh)
	{
		UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("BuildGoblinAnimFoundation: missing Goblin SkeletalMesh or Skeleton (%s)"), GoblinMeshPath);
		return false;
	}

	const TArray<FBlendSampleSpec> GoblinLocoSpecs = {
		// Speed 0: feral hunched goblin combat idle across heading ring
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Idle"), -180.f, 0.f },
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Idle"),  -90.f, 0.f },
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Idle"),    0.f, 0.f },
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Idle"),   90.f, 0.f },
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Idle"),  180.f, 0.f },
		// Speed 280: hunched 8-dir prowling walk
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Walk_B"),  -180.f, 280.f },
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Walk_BL"), -135.f, 280.f },
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Walk_L"),   -90.f, 280.f },
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Walk_FL"),  -45.f, 280.f },
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Walk_F"),     0.f, 280.f },
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Walk_FR"),   45.f, 280.f },
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Walk_R"),    90.f, 280.f },
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Walk_BR"),  135.f, 280.f },
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Walk_B"),   180.f, 280.f },
		// Speed 690: fast hunched 8-dir feral sprint (faster than Lv1 player 660 cm/s)
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Run_B"),  -180.f, 690.f },
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Run_BL"), -135.f, 690.f },
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Run_L"),   -90.f, 690.f },
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Run_FL"),  -45.f, 690.f },
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Run_F"),     0.f, 690.f },
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Run_FR"),   45.f, 690.f },
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Run_R"),    90.f, 690.f },
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Run_BR"),  135.f, 690.f },
		{ TEXT("/Game/Art/Animations/Goblin/A_Goblin_Run_B"),   180.f, 690.f },
	};

	UBlendSpace* LocoBS = BuildLocomotionBlendSpace(GoblinBaseDir, TEXT("BS_Goblin_CombatLocomotion"), Skel, PreviewMesh, 690.f, GoblinLocoSpecs);
	if (!LocoBS)
	{
		return false;
	}

	TArray<FMontageSpec> MontageSpecs;
	if (!LoadMontageSpecsFromJsonFile(TEXT("Goblin_MontageTimings.json"), MontageSpecs))
	{
		return false;
	}

	for (const FMontageSpec& Spec : MontageSpecs)
	{
		if (!BuildSingleMontageInDir(GoblinMontageDir, Spec, Skel, PreviewMesh))
		{
			return false;
		}
	}

	UAnimSequence* HandPoseSeq = LoadClip(TEXT("/Game/Art/Animations/Goblin/A_Goblin_HandPose_Combat"));
	if (!HandPoseSeq)
	{
		UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("BuildGoblinAnimFoundation: missing A_Goblin_HandPose_Combat"));
		return false;
	}

	UAnimBlueprint* AnimBP = BuildEnemyAnimBlueprintFromSpec(
		GoblinBaseDir, TEXT("ABP_Ashen_Goblin"),
		Skel, PreviewMesh, LocoBS, HandPoseSeq,
		TEXT("/Game/Art/Animations/Goblin/A_Goblin_Guard_Loop"),
		TEXT("/Game/Art/Animations/Goblin/A_Goblin_Groggy_Loop"),
		TEXT("/Game/Art/Animations/Goblin/A_Goblin_Idle"),
		/*bArmOnlyUpperReadyBlend=*/true);
	if (!AnimBP)
	{
		return false;
	}

	UE_LOG(LogAshenEnemyAnimBuilder, Display, TEXT("GOBLIN_ANIM_FOUNDATION_ALL_OK montages=%d"), MontageSpecs.Num());
	return true;
}

bool UAshenEnemyAnimBuilder::BuildAshHoundAnimFoundation()
{
	using namespace AshenEnemyAnimBuilderInternal;

	static constexpr const TCHAR* HoundBaseDir    = TEXT("/Game/Art/Animations/AshHound");
	static constexpr const TCHAR* HoundMontageDir = TEXT("/Game/Art/Animations/AshHound/Montages");
	static constexpr const TCHAR* HoundMeshPath   = TEXT("/Game/Art/Characters/Monsters/SKM_Monster_AshHound/SKM_Monster_AshHound.SKM_Monster_AshHound");

	USkeletalMesh* PreviewMesh = LoadObject<USkeletalMesh>(nullptr, HoundMeshPath);
	USkeleton* Skel = PreviewMesh ? PreviewMesh->GetSkeleton() : nullptr;
	if (!Skel || !PreviewMesh)
	{
		UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("BuildAshHoundAnimFoundation: missing AshHound SkeletalMesh or Skeleton (%s)"), HoundMeshPath);
		return false;
	}

	const TArray<FBlendSampleSpec> HoundLocoSpecs = {
		// Speed 0: snarling aggressive idle across heading ring
		{ TEXT("/Game/Art/Animations/AshHound/A_AshHound_Idle"), -180.f, 0.f },
		{ TEXT("/Game/Art/Animations/AshHound/A_AshHound_Idle"),  -90.f, 0.f },
		{ TEXT("/Game/Art/Animations/AshHound/A_AshHound_Idle"),    0.f, 0.f },
		{ TEXT("/Game/Art/Animations/AshHound/A_AshHound_Idle"),   90.f, 0.f },
		{ TEXT("/Game/Art/Animations/AshHound/A_AshHound_Idle"),  180.f, 0.f },
		// Speed 240: stalking prowling walk + turn banking
		{ TEXT("/Game/Art/Animations/AshHound/A_AshHound_Walk_F"), -180.f, 240.f },
		{ TEXT("/Game/Art/Animations/AshHound/A_AshHound_Walk_L"),  -90.f, 240.f },
		{ TEXT("/Game/Art/Animations/AshHound/A_AshHound_Walk_F"),    0.f, 240.f },
		{ TEXT("/Game/Art/Animations/AshHound/A_AshHound_Walk_R"),   90.f, 240.f },
		{ TEXT("/Game/Art/Animations/AshHound/A_AshHound_Walk_F"),  180.f, 240.f },
		// Speed 580: fast bounding gallop + turn leans
		{ TEXT("/Game/Art/Animations/AshHound/A_AshHound_Run_F"), -180.f, 580.f },
		{ TEXT("/Game/Art/Animations/AshHound/A_AshHound_Run_L"),  -90.f, 580.f },
		{ TEXT("/Game/Art/Animations/AshHound/A_AshHound_Run_F"),    0.f, 580.f },
		{ TEXT("/Game/Art/Animations/AshHound/A_AshHound_Run_R"),   90.f, 580.f },
		{ TEXT("/Game/Art/Animations/AshHound/A_AshHound_Run_F"),  180.f, 580.f },
	};

	UBlendSpace* LocoBS = BuildLocomotionBlendSpace(HoundBaseDir, TEXT("BS_AshHound_Locomotion"), Skel, PreviewMesh, 580.f, HoundLocoSpecs);
	if (!LocoBS)
	{
		return false;
	}

	TArray<FMontageSpec> MontageSpecs;
	if (!LoadMontageSpecsFromJsonFile(TEXT("AshHound_MontageTimings.json"), MontageSpecs))
	{
		return false;
	}

	for (const FMontageSpec& Spec : MontageSpecs)
	{
		if (!BuildSingleMontageInDir(HoundMontageDir, Spec, Skel, PreviewMesh))
		{
			return false;
		}
	}

	UAnimBlueprint* AnimBP = BuildEnemyAnimBlueprintFromSpec(
		HoundBaseDir, TEXT("ABP_Ashen_AshHound"),
		Skel, PreviewMesh, LocoBS, /*HandPoseSeq=*/nullptr,
		TEXT("/Game/Art/Animations/AshHound/A_AshHound_Idle"),
		TEXT("/Game/Art/Animations/AshHound/A_AshHound_Groggy_Loop"),
		/*OptionalUpperReadyIdlePkg=*/nullptr,
		/*bArmOnlyUpperReadyBlend=*/false);
	if (!AnimBP)
	{
		return false;
	}

	UE_LOG(LogAshenEnemyAnimBuilder, Display, TEXT("ASHHOUND_ANIM_FOUNDATION_ALL_OK montages=%d"), MontageSpecs.Num());
	return true;
}

bool UAshenEnemyAnimBuilder::BuildGoblinPhysicsAssetAndVerifyGoreBones(USkeletalMesh* SkelMesh)
{
	using namespace AshenEnemyAnimBuilderInternal;
	if (!SkelMesh || !SkelMesh->GetSkeleton())
	{
		UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("BuildGoblinPhysicsAssetAndVerifyGoreBones: null SkelMesh or Skeleton"));
		return false;
	}

	const FString SkmPkg = SkelMesh->GetOutermost()->GetName();
	const FString AssetName = FPackageName::GetShortName(SkmPkg);
	const FString PaPkgName = FString::Printf(TEXT("%s_PhysicsAsset"), *SkmPkg);
	const FString PaAssetName = FString::Printf(TEXT("%s_PhysicsAsset"), *AssetName);

	UPackage* Pkg = CreatePackage(*PaPkgName);
	if (!Pkg)
	{
		return false;
	}
	UPhysicsAsset* PhysAsset = FindObject<UPhysicsAsset>(Pkg, *PaAssetName);
	if (!PhysAsset)
	{
		PhysAsset = NewObject<UPhysicsAsset>(Pkg, FName(*PaAssetName), RF_Public | RF_Standalone | RF_Transactional);
		FAssetRegistryModule::AssetCreated(PhysAsset);
	}

	// MinBoneSize=2.0cm and bWalkPastSmall=false ensure small goblin gore bones (neck_01, lowerarm, calf) are never skipped!
	FPhysAssetCreateParams Params;
	Params.MinBoneSize = 2.0f;
	Params.GeomType = EFG_Sphyl;
	Params.VertWeight = EVW_DominantWeight;
	Params.bAutoOrientToBone = true;
	Params.bCreateConstraints = true;
	Params.bWalkPastSmall = false;
	Params.bBodyForAll = false;
	Params.AngularConstraintMode = ACM_Limited;

	FText ErrMsg;
	if (!FPhysicsAssetUtils::CreateFromSkeletalMesh(PhysAsset, SkelMesh, Params, ErrMsg, true, false))
	{
		UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("BuildGoblinPhysicsAssetAndVerifyGoreBones: CreateFromSkeletalMesh failed: %s"), *ErrMsg.ToString());
		return false;
	}

	// Verify all 13 core + Branch 2 gore bones have bodies and (for non-pelvis) parent constraints!
	static const FName RequiredGoreBones[] = {
		TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_02"), TEXT("neck_01"), TEXT("head"),
		TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("upperarm_r"), TEXT("lowerarm_r"),
		TEXT("thigh_l"), TEXT("calf_l"), TEXT("thigh_r"), TEXT("calf_r")
	};
	TSet<FName> PresentBodies;
	for (const USkeletalBodySetup* BS : PhysAsset->SkeletalBodySetups)
	{
		if (BS)
		{
			PresentBodies.Add(BS->BoneName);
		}
	}
	TSet<FName> ConstrainedChildBones;
	for (const UPhysicsConstraintTemplate* CT : PhysAsset->ConstraintSetup)
	{
		if (CT)
		{
			// ConstraintBone1 is the child body joined to its parent (ConstraintBone2) in UE PhysicsAssets
			ConstrainedChildBones.Add(CT->DefaultInstance.ConstraintBone1);
		}
	}

	TArray<FString> MissingBodies;
	TArray<FString> MissingConstraints;
	for (const FName& Bone : RequiredGoreBones)
	{
		if (!PresentBodies.Contains(Bone))
		{
			MissingBodies.Add(Bone.ToString());
		}
		if (Bone != TEXT("pelvis") && !ConstrainedChildBones.Contains(Bone))
		{
			MissingConstraints.Add(Bone.ToString());
		}
	}
	if (MissingBodies.Num() > 0 || MissingConstraints.Num() > 0)
	{
		UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("GOBLIN_PHYS_GORE_GATE_FAIL missing_bodies=[%s] missing_constraints=[%s] total_bodies=%d"),
			*FString::Join(MissingBodies, TEXT(",")), *FString::Join(MissingConstraints, TEXT(",")), PhysAsset->SkeletalBodySetups.Num());
		return false;
	}

	PhysAsset->MarkPackageDirty();
	SkelMesh->SetPhysicsAsset(PhysAsset);
	SkelMesh->MarkPackageDirty();

	// Lock Skeleton bone translation retargeting (root=Animation, pelvis=AnimationScaled, all other bones=Skeleton)
	USkeleton* Skeleton = SkelMesh->GetSkeleton();
	const FReferenceSkeleton& RefSkel = Skeleton->GetReferenceSkeleton();
	for (int32 BoneIdx = 0; BoneIdx < RefSkel.GetNum(); ++BoneIdx)
	{
		const FName BName = RefSkel.GetBoneName(BoneIdx);
		EBoneTranslationRetargetingMode::Type Mode = EBoneTranslationRetargetingMode::Skeleton;
		if (BoneIdx == 0 || BName == TEXT("root"))
		{
			Mode = EBoneTranslationRetargetingMode::Animation;
		}
		else if (BName == TEXT("pelvis"))
		{
			Mode = EBoneTranslationRetargetingMode::AnimationScaled;
		}
		Skeleton->SetBoneTranslationRetargetingMode(BoneIdx, Mode, false);
	}
	Skeleton->MarkPackageDirty();

	if (!SaveAssetPackage(PhysAsset) || !SaveAssetPackage(SkelMesh) || !SaveAssetPackage(Skeleton))
	{
		return false;
	}
	UE_LOG(LogAshenEnemyAnimBuilder, Display, TEXT("GOBLIN_PHYS_GORE_GATE_OK bodies=%d constraints=%d verified_gore_bones=13/13"),
		PhysAsset->SkeletalBodySetups.Num(), PhysAsset->ConstraintSetup.Num());
	return true;
}

bool UAshenEnemyAnimBuilder::BuildGoblinGibPhysicsAsset(USkeletalMesh* GibSkelMesh, FName RootLimbBone)
{
	using namespace AshenEnemyAnimBuilderInternal;
	if (!GibSkelMesh || !GibSkelMesh->GetSkeleton() || RootLimbBone.IsNone())
	{
		UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("BuildGoblinGibPhysicsAsset: invalid GibSkelMesh or RootLimbBone"));
		return false;
	}

	const FString SkmPkg = GibSkelMesh->GetOutermost()->GetName();
	const FString AssetName = FPackageName::GetShortName(SkmPkg);
	const FString PaPkgName = FString::Printf(TEXT("%s_PhysicsAsset"), *SkmPkg);
	const FString PaAssetName = FString::Printf(TEXT("%s_PhysicsAsset"), *AssetName);

	UPackage* Pkg = CreatePackage(*PaPkgName);
	if (!Pkg) { return false; }
	UPhysicsAsset* PhysAsset = FindObject<UPhysicsAsset>(Pkg, *PaAssetName);
	if (!PhysAsset)
	{
		PhysAsset = NewObject<UPhysicsAsset>(Pkg, FName(*PaAssetName), RF_Public | RF_Standalone | RF_Transactional);
		FAssetRegistryModule::AssetCreated(PhysAsset);
	}

	FPhysAssetCreateParams Params;
	Params.MinBoneSize = 2.0f;
	Params.GeomType = EFG_Sphyl;
	Params.VertWeight = EVW_DominantWeight;
	Params.bAutoOrientToBone = true;
	Params.bCreateConstraints = true;
	Params.bWalkPastSmall = false;
	Params.bBodyForAll = false;
	Params.AngularConstraintMode = ACM_Limited;

	FText ErrMsg;
	if (!FPhysicsAssetUtils::CreateFromSkeletalMesh(PhysAsset, GibSkelMesh, Params, ErrMsg, true, false))
	{
		UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("BuildGoblinGibPhysicsAsset(%s): CreateFromSkeletalMesh failed: %s"), *AssetName, *ErrMsg.ToString());
		return false;
	}

	// Strictly prune any body or constraint outside RootLimbBone's subtree so zero phantom torso/head bodies can exist!
	const FReferenceSkeleton& RefSkel = GibSkelMesh->GetRefSkeleton();
	const int32 RootIdx = RefSkel.FindBoneIndex(RootLimbBone);
	TSet<FName> AllowedBones;
	if (RootIdx != INDEX_NONE)
	{
		for (int32 i = 0; i < RefSkel.GetNum(); ++i)
		{
			int32 Cur = i;
			while (Cur != INDEX_NONE)
			{
				if (Cur == RootIdx)
				{
					AllowedBones.Add(RefSkel.GetBoneName(i));
					break;
				}
				Cur = RefSkel.GetParentIndex(Cur);
			}
		}
	}

	for (int32 i = PhysAsset->SkeletalBodySetups.Num() - 1; i >= 0; --i)
	{
		const USkeletalBodySetup* BS = PhysAsset->SkeletalBodySetups[i];
		if (!BS || !AllowedBones.Contains(BS->BoneName))
		{
			FPhysicsAssetUtils::DestroyBody(PhysAsset, i);
		}
	}
	for (int32 i = PhysAsset->ConstraintSetup.Num() - 1; i >= 0; --i)
	{
		const UPhysicsConstraintTemplate* CT = PhysAsset->ConstraintSetup[i];
		if (!CT || !AllowedBones.Contains(CT->DefaultInstance.ConstraintBone1) || !AllowedBones.Contains(CT->DefaultInstance.ConstraintBone2))
		{
			PhysAsset->ConstraintSetup.RemoveAt(i);
		}
	}
	PhysAsset->UpdateBodySetupIndexMap();
	PhysAsset->UpdateBoundsBodiesArray();

	if (PhysAsset->SkeletalBodySetups.Num() == 0)
	{
		UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("BuildGoblinGibPhysicsAsset(%s): 0 bodies left for subtree '%s'"), *AssetName, *RootLimbBone.ToString());
		return false;
	}

	PhysAsset->MarkPackageDirty();
	GibSkelMesh->SetPhysicsAsset(PhysAsset);
	GibSkelMesh->MarkPackageDirty();
	if (!SaveAssetPackage(PhysAsset) || !SaveAssetPackage(GibSkelMesh))
	{
		return false;
	}
	UE_LOG(LogAshenEnemyAnimBuilder, Display, TEXT("GOBLIN_GIB_PHYS_OK %s root=%s bodies=%d constraints=%d"),
		*AssetName, *RootLimbBone.ToString(), PhysAsset->SkeletalBodySetups.Num(), PhysAsset->ConstraintSetup.Num());
	return true;
}

bool UAshenEnemyAnimBuilder::BakeWindupRootMotionLunge(UAnimSequence* Sequence, float StartSec, float EndSec, float ForwardDistCm)
{
	using namespace AshenEnemyAnimBuilderInternal;
	if (!Sequence || ForwardDistCm <= 0.f || EndSec <= StartSec)
	{
		UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("BakeWindupRootMotionLunge: invalid arguments"));
		return false;
	}
	const IAnimationDataModel* Model = Sequence->GetDataModel();
	if (!Model)
	{
		UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("BakeWindupRootMotionLunge: null DataModel on %s"), *GetNameSafe(Sequence));
		return false;
	}

	const int32 NumKeys = Model->GetNumberOfKeys();
	const FFrameRate Rate = Model->GetFrameRate();
	if (NumKeys < 2 || Rate.AsDecimal() <= 0.0)
	{
		UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("BakeWindupRootMotionLunge: invalid key count/rate on %s"), *GetNameSafe(Sequence));
		return false;
	}

	const FName RootBoneName(TEXT("root"));
	TArray<FVector> PosKeys;
	TArray<FQuat> RotKeys;
	TArray<FVector> ScaleKeys;
	PosKeys.Reserve(NumKeys);
	RotKeys.Reserve(NumKeys);
	ScaleKeys.Reserve(NumKeys);

	const bool bHasRootTrack = Model->IsValidBoneTrackName(RootBoneName);
	// Always anchor frame-0 root translation to ZeroVector so trimmed clips (e.g. BeastPounce/ShivStab) never carry
	// stale non-zero r0 offsets that teleport the mesh out of its capsule when EnableRootMotion=true!
	const FVector BasePos = FVector::ZeroVector;
	const FQuat BaseRot   = bHasRootTrack ? Model->GetBoneTrackTransform(RootBoneName, FFrameNumber(0)).GetRotation().GetNormalized() : FQuat::Identity;

	for (int32 K = 0; K < NumKeys; ++K)
	{
		const float TimeSec = static_cast<float>(Rate.AsSeconds(FFrameTime(K)));
		float Alpha = 0.f;
		if (TimeSec >= EndSec)
		{
			Alpha = 1.f;
		}
		else if (TimeSec > StartSec)
		{
			const float U = FMath::Clamp((TimeSec - StartSec) / FMath::Max(0.01f, EndSec - StartSec), 0.f, 1.f);
			Alpha = U * U * (3.f - 2.f * U); // Smooth Hermite cubic ease-in-out
		}
		// On SK_Ashen_MetaHuman (-90 deg mesh yaw), +Y mesh space is +X actor forward
		PosKeys.Add(BasePos + FVector(0.f, ForwardDistCm * Alpha, 0.f));
		RotKeys.Add(BaseRot);
		ScaleKeys.Add(FVector::OneVector);
	}

	Sequence->Modify();
	IAnimationDataController& Ctrl = Sequence->GetController();
	Ctrl.OpenBracket(FText::FromString(TEXT("Bake Windup Root-Motion Lunge")), false);
	if (!bHasRootTrack)
	{
		Ctrl.AddBoneCurve(RootBoneName, false);
	}
	const bool bOk = Ctrl.SetBoneTrackKeys(RootBoneName, PosKeys, RotKeys, ScaleKeys, false);
	Ctrl.CloseBracket(false);

	Sequence->bEnableRootMotion = true;
	Sequence->bForceRootLock = false;
	Sequence->RootMotionRootLock = ERootMotionRootLock::AnimFirstFrame;
	Sequence->PostEditChange();

	if (!bOk || !SaveAssetPackage(Sequence))
	{
		UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("BakeWindupRootMotionLunge: failed saving %s"), *GetNameSafe(Sequence));
		return false;
	}
	UE_LOG(LogAshenEnemyAnimBuilder, Display, TEXT("ENEMY_ANIM_LUNGE_BAKED %s dist=%.1fcm window=[%.2f..%.2fs] keys=%d"),
		*GetNameSafe(Sequence), ForwardDistCm, StartSec, EndSec, NumKeys);
	return true;
}

bool UAshenEnemyAnimBuilder::TrimAnimSequenceWindow(UAnimSequence* Sequence, float StartSec, float EndSec)
{
	using namespace AshenEnemyAnimBuilderInternal;
	if (!Sequence || EndSec <= StartSec + 0.1f)
	{
		UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("TrimAnimSequenceWindow: invalid arguments"));
		return false;
	}
	const IAnimationDataModel* Model = Sequence->GetDataModel();
	if (!Model)
	{
		return false;
	}
	const int32 OrigKeys = Model->GetNumberOfKeys();
	const FFrameRate Rate = Model->GetFrameRate();
	if (OrigKeys < 3 || Rate.AsDecimal() <= 0.0)
	{
		return false;
	}
	const double OrigDurSec = Rate.AsSeconds(FFrameTime(OrigKeys - 1));
	if (StartSec < 0.f || static_cast<double>(EndSec) > OrigDurSec + 0.05)
	{
		UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("TrimAnimSequenceWindow: window [%.2f..%.2fs] exceeds clip '%s' duration %.2fs (fail-closed)."),
			StartSec, EndSec, *GetNameSafe(Sequence), OrigDurSec);
		return false;
	}

	const int32 StartIdx = FMath::Clamp(FMath::RoundToInt(static_cast<double>(StartSec) * Rate.AsDecimal()), 0, OrigKeys - 2);
	const int32 EndIdx = FMath::Clamp(FMath::RoundToInt(static_cast<double>(EndSec) * Rate.AsDecimal()), StartIdx + 2, OrigKeys - 1);
	const int32 NewNumKeys = (EndIdx - StartIdx) + 1;

	TArray<FName> TrackNames;
	Model->GetBoneTrackNames(TrackNames);
	struct FSlicedTrack
	{
		FName Name;
		TArray<FVector> Pos;
		TArray<FQuat> Rot;
		TArray<FVector> Scl;
	};
	TArray<FSlicedTrack> Sliced;
	Sliced.Reserve(TrackNames.Num());
	for (const FName& TName : TrackNames)
	{
		FSlicedTrack ST;
		ST.Name = TName;
		ST.Pos.Reserve(NewNumKeys);
		ST.Rot.Reserve(NewNumKeys);
		ST.Scl.Reserve(NewNumKeys);
		for (int32 K = StartIdx; K <= EndIdx; ++K)
		{
			const FTransform Xf = Model->GetBoneTrackTransform(TName, FFrameNumber(K));
			ST.Pos.Add(Xf.GetTranslation());
			ST.Rot.Add(Xf.GetRotation().GetNormalized());
			ST.Scl.Add(Xf.GetScale3D());
		}
		Sliced.Add(MoveTemp(ST));
	}

	Sequence->Modify();
	Sequence->Notifies.Reset();
	IAnimationDataController& Ctrl = Sequence->GetController();
	Ctrl.OpenBracket(FText::FromString(TEXT("Trim AnimSequence Window")), false);
	Ctrl.RemoveAllCurvesOfType(ERawCurveTrackTypes::RCT_Float, false);
	Ctrl.SetNumberOfFrames(FFrameNumber(NewNumKeys - 1), false);
	for (const FSlicedTrack& ST : Sliced)
	{
		Ctrl.SetBoneTrackKeys(ST.Name, ST.Pos, ST.Rot, ST.Scl, false);
	}
	Ctrl.CloseBracket(false);

	Sequence->PostEditChange();
	if (!SaveAssetPackage(Sequence))
	{
		return false;
	}
	UE_LOG(LogAshenEnemyAnimBuilder, Display, TEXT("ENEMY_ANIM_TRIMMED %s [%.2f..%.2fs] -> keys=%d (dur=%.3fs)"),
		*GetNameSafe(Sequence), StartSec, EndSec, NewNumKeys, Sequence->GetPlayLength());
	return true;
}

bool UAshenEnemyAnimBuilder::OffsetBoneTrackZ(UAnimSequence* Sequence, FName BoneName, float DeltaZCm)
{
	using namespace AshenEnemyAnimBuilderInternal;
	if (!Sequence || BoneName.IsNone())
	{
		return false;
	}
	const IAnimationDataModel* Model = Sequence->GetDataModel();
	if (!Model || !Model->IsValidBoneTrackName(BoneName))
	{
		UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("OffsetBoneTrackZ: missing bone track '%s' on %s"), *BoneName.ToString(), *GetNameSafe(Sequence));
		return false;
	}
	const int32 NumKeys = Model->GetNumberOfKeys();
	TArray<FVector> Pos;
	TArray<FQuat> Rot;
	TArray<FVector> Scl;
	Pos.Reserve(NumKeys);
	Rot.Reserve(NumKeys);
	Scl.Reserve(NumKeys);
	for (int32 K = 0; K < NumKeys; ++K)
	{
		const FTransform Xf = Model->GetBoneTrackTransform(BoneName, FFrameNumber(K));
		Pos.Add(Xf.GetTranslation() + FVector(0.f, 0.f, DeltaZCm));
		Rot.Add(Xf.GetRotation().GetNormalized());
		Scl.Add(Xf.GetScale3D());
	}

	Sequence->Modify();
	IAnimationDataController& Ctrl = Sequence->GetController();
	Ctrl.OpenBracket(FText::FromString(TEXT("Offset Bone Track Z")), false);
	const bool bOk = Ctrl.SetBoneTrackKeys(BoneName, Pos, Rot, Scl, false);
	Ctrl.CloseBracket(false);

	Sequence->PostEditChange();
	if (!bOk || !SaveAssetPackage(Sequence))
	{
		return false;
	}
	UE_LOG(LogAshenEnemyAnimBuilder, Display, TEXT("ENEMY_ANIM_OFFSET_Z %s bone=%s dz=%+.1fcm keys=%d"),
		*GetNameSafe(Sequence), *BoneName.ToString(), DeltaZCm, NumKeys);
	return true;
}

bool UAshenEnemyAnimBuilder::PrependQuadrupedCoilWindup(
	UAnimSequence* Sequence,
	FName RootMotionBone,
	FName PelvisBone,
	FName JawBone,
	float CoilDurationSec,
	float PelvisDropCm,
	float PelvisPullBackCm,
	float RootMotionScale,
	float MinForwardLungeCm)
{
	using namespace AshenEnemyAnimBuilderInternal;
	if (!Sequence || RootMotionBone.IsNone() || PelvisBone.IsNone() || CoilDurationSec < 0.10f)
	{
		UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("PrependQuadrupedCoilWindup: invalid arguments"));
		return false;
	}
	const IAnimationDataModel* Model = Sequence->GetDataModel();
	if (!Model)
	{
		return false;
	}
	const int32 OrigKeys = Model->GetNumberOfKeys();
	const FFrameRate Rate = Model->GetFrameRate();
	if (OrigKeys < 3 || Rate.AsDecimal() <= 0.0)
	{
		return false;
	}

	const int32 CoilKeys = FMath::Max(4, FMath::RoundToInt(static_cast<double>(CoilDurationSec) * Rate.AsDecimal()));
	const int32 NewNumKeys = CoilKeys + OrigKeys;

	// Measure existing forward (+Y) root motion on RootMotionBone so we can scale or inject explosive lunge travel cleanly
	const bool bHasRM = Model->IsValidBoneTrackName(RootMotionBone);
	FVector RmStart = FVector::ZeroVector;
	FVector RmEnd = FVector::ZeroVector;
	if (bHasRM)
	{
		RmStart = Model->GetBoneTrackTransform(RootMotionBone, FFrameNumber(0)).GetTranslation();
		RmEnd   = Model->GetBoneTrackTransform(RootMotionBone, FFrameNumber(OrigKeys - 1)).GetTranslation();
	}
	const float OrigFwdY = RmEnd.Y - RmStart.Y;
	const bool bInjectLunge = (MinForwardLungeCm > 1.f && OrigFwdY < 10.f);

	// Compute frame-0 component-space rotation for every bone in the skeleton so sagittal (+X) crouch-coil
	// rotations convert cleanly into each bone's parent space regardless of mirrored L/R joint orientations.
	const FReferenceSkeleton& RefSkel = Sequence->GetSkeleton()->GetReferenceSkeleton();
	const int32 NumRefBones = RefSkel.GetNum();
	TArray<FTransform> RefCS0;
	RefCS0.SetNum(NumRefBones);
	for (int32 BIdx = 0; BIdx < NumRefBones; ++BIdx)
	{
		const FName BName = RefSkel.GetBoneName(BIdx);
		const FTransform Local0 = Model->IsValidBoneTrackName(BName)
			? Model->GetBoneTrackTransform(BName, FFrameNumber(0))
			: RefSkel.GetRefBonePose()[BIdx];
		const int32 ParentIdx = RefSkel.GetParentIndex(BIdx);
		RefCS0[BIdx] = (ParentIdx != INDEX_NONE) ? (Local0 * RefCS0[ParentIdx]) : Local0;
	}
	auto MakeLocalSagittalPitch = [&RefSkel, &RefCS0](FName BoneName, float DegAroundCompX) -> FQuat
	{
		const int32 BIdx = RefSkel.FindBoneIndex(BoneName);
		const int32 ParentIdx = (BIdx != INDEX_NONE) ? RefSkel.GetParentIndex(BIdx) : INDEX_NONE;
		const FQuat ParentCSRot = (ParentIdx != INDEX_NONE) ? RefCS0[ParentIdx].GetRotation().GetNormalized() : FQuat::Identity;
		const FQuat DeltaCS(FVector(1.f, 0.f, 0.f), FMath::DegreesToRadians(DegAroundCompX));
		return (ParentCSRot.Inverse() * DeltaCS * ParentCSRot).GetNormalized();
	};

	// Determine Pelvis parent frame-0 rotation so pelvis local offset maps accurately into component space (+Y fwd, +Z up)
	const int32 PelvisIdx = RefSkel.FindBoneIndex(PelvisBone);
	const int32 PelvisParentIdx = (PelvisIdx != INDEX_NONE) ? RefSkel.GetParentIndex(PelvisIdx) : INDEX_NONE;
	const FQuat PelvisParentCSRot = (PelvisParentIdx != INDEX_NONE)
		? RefCS0[PelvisParentIdx].GetRotation().GetNormalized()
		: FQuat::Identity;
	const FVector PelvisCoilDeltaLocal = PelvisParentCSRot.UnrotateVector(FVector(0.f, -PelvisPullBackCm, -PelvisDropCm));

	TArray<FName> TrackNames;
	Model->GetBoneTrackNames(TrackNames);
	struct FBuiltTrack
	{
		FName Name;
		TArray<FVector> Pos;
		TArray<FQuat> Rot;
		TArray<FVector> Scl;
	};
	TArray<FBuiltTrack> Built;
	Built.Reserve(TrackNames.Num());

	for (const FName& TName : TrackNames)
	{
		FBuiltTrack BT;
		BT.Name = TName;
		BT.Pos.Reserve(NewNumKeys);
		BT.Rot.Reserve(NewNumKeys);
		BT.Scl.Reserve(NewNumKeys);

		const FTransform Xf0 = Model->GetBoneTrackTransform(TName, FFrameNumber(0));
		const FString BStr = TName.ToString().ToLower();

		// 1. Prepended predatory crouch-coil windup [0 .. CoilKeys-1]
		for (int32 K = 0; K < CoilKeys; ++K)
		{
			const float U = static_cast<float>(K) / static_cast<float>(CoilKeys); // [0 .. <1]
			// Smooth ramp into deep crouch (0..0.38), tense hold (0.38..0.76), explosive uncoil release (0.76..1.0)
			float Env = 0.f;
			if (U < 0.38f)
			{
				const float T = U / 0.38f;
				Env = T * T * (3.f - 2.f * T);
			}
			else if (U < 0.76f)
			{
				Env = 1.f;
			}
			else
			{
				const float T = (U - 0.76f) / 0.24f;
				Env = 1.f - (T * T * (3.f - 2.f * T));
			}

			FVector P = Xf0.GetTranslation();
			FQuat R = Xf0.GetRotation().GetNormalized();
			if (TName == RootMotionBone)
			{
				// Zero forward drift during coil (rock-solid anticipation read!)
				P = Xf0.GetTranslation();
			}
			else if (TName == PelvisBone)
			{
				P = Xf0.GetTranslation() + PelvisCoilDeltaLocal * Env;
				// Predatory pounce-bow: bow shoulders down while pulling weight back onto haunches
				R = (MakeLocalSagittalPitch(TName, -4.f * Env) * R).GetNormalized();
			}
			else if (!JawBone.IsNone() && TName == JawBone)
			{
				// Bare fangs wide open during the snarl windup (positive local Roll opens jaw_01 on AshHound)
				const FQuat OpenQ = FRotator(0.f, 0.f, 28.f * Env).Quaternion();
				R = (R * OpenQ).GetNormalized();
			}
			else if (BStr.Contains(TEXT("spine2")) || BStr.Contains(TEXT("spine_03")) || BStr.Contains(TEXT("chest")))
			{
				// Bow shoulders low into a coiled predator crouch without slamming chest into the floor
				R = (MakeLocalSagittalPitch(TName, -3.5f * Env) * R).GetNormalized();
			}
			else if (BStr.Contains(TEXT("neck1")) || BStr.Contains(TEXT("head")))
			{
				// Lock eyes and snarling muzzle UP onto the player while shoulders crouch low
				R = (MakeLocalSagittalPitch(TName, 14.f * Env) * R).GetNormalized();
			}
			else if (BStr == TEXT("tail2") || BStr == TEXT("tail_02"))
			{
				// Flare tail upward for an aggressive predator silhouette (-X rotates -Y backward toward +Z up)
				R = (MakeLocalSagittalPitch(TName, -18.f * Env) * R).GetNormalized();
			}
			else if (BStr.Contains(TEXT("clavicle_")))
			{
				// Swing elbows far back so front legs compress cleanly to match the bowed shoulder height
				R = (MakeLocalSagittalPitch(TName, -46.f * Env) * R).GetNormalized();
			}
			else if (BStr.Contains(TEXT("frontupr_")))
			{
				// Deep elbow bend forward so paws stay planted near Z=0
				R = (MakeLocalSagittalPitch(TName, 86.f * Env) * R).GetNormalized();
			}
			else if (BStr.Contains(TEXT("frontlwr_")))
			{
				// Counter-rotate wrist/carpus so front paws rest flat on the floor
				R = (MakeLocalSagittalPitch(TName, -40.f * Env) * R).GetNormalized();
			}
			else if (BStr.Contains(TEXT("rearleg_")) || BStr.Contains(TEXT("rearupr_")))
			{
				// Fold hind thighs forward under coiled haunches
				R = (MakeLocalSagittalPitch(TName, 26.f * Env) * R).GetNormalized();
			}
			else if (BStr.Contains(TEXT("rearlwr_")))
			{
				// Compress hind shins/hocks back like a spring ready to launch
				R = (MakeLocalSagittalPitch(TName, -48.f * Env) * R).GetNormalized();
			}
			else if (BStr.Contains(TEXT("rearhorselink_")))
			{
				// Keep hind paws planted near Z=0
				R = (MakeLocalSagittalPitch(TName, 22.f * Env) * R).GetNormalized();
			}

			BT.Pos.Add(P);
			BT.Rot.Add(R);
			BT.Scl.Add(Xf0.GetScale3D());
		}

		// 2. Original animation frames [CoilKeys .. NewNumKeys-1] with scaled or injected explosive forward lunge
		for (int32 K = 0; K < OrigKeys; ++K)
		{
			const FTransform Xf = Model->GetBoneTrackTransform(TName, FFrameNumber(K));
			FVector P = Xf.GetTranslation();
			if (TName == RootMotionBone)
			{
				if (bInjectLunge)
				{
					const float Frac = static_cast<float>(K) / static_cast<float>(FMath::Max(1, OrigKeys - 1));
					const float LungeAlpha = FMath::Clamp((Frac - 0.05f) / 0.55f, 0.f, 1.f);
					const float Smooth = LungeAlpha * LungeAlpha * (3.f - 2.f * LungeAlpha);
					P = Xf0.GetTranslation() + FVector(0.f, MinForwardLungeCm * Smooth, 0.f);
				}
				else if (!FMath::IsNearlyEqual(RootMotionScale, 1.f, 0.001f))
				{
					const FVector Delta = P - RmStart;
					P = RmStart + FVector(Delta.X * RootMotionScale, Delta.Y * RootMotionScale, Delta.Z);
				}
			}
			BT.Pos.Add(P);
			BT.Rot.Add(Xf.GetRotation().GetNormalized());
			BT.Scl.Add(Xf.GetScale3D());
		}
		Built.Add(MoveTemp(BT));
	}

	Sequence->Modify();
	Sequence->Notifies.Reset();
	IAnimationDataController& Ctrl = Sequence->GetController();
	Ctrl.OpenBracket(FText::FromString(TEXT("Prepend Quadruped Coil Windup")), false);
	Ctrl.RemoveAllCurvesOfType(ERawCurveTrackTypes::RCT_Float, false);
	Ctrl.SetNumberOfFrames(FFrameNumber(NewNumKeys - 1), false);
	for (const FBuiltTrack& BT : Built)
	{
		Ctrl.SetBoneTrackKeys(BT.Name, BT.Pos, BT.Rot, BT.Scl, false);
	}
	Ctrl.CloseBracket(false);

	if (bInjectLunge || OrigFwdY > 10.f)
	{
		Sequence->bEnableRootMotion = true;
		Sequence->bForceRootLock = false;
		Sequence->RootMotionRootLock = ERootMotionRootLock::AnimFirstFrame;
	}
	Sequence->PostEditChange();

	if (!SaveAssetPackage(Sequence))
	{
		return false;
	}
	const float FinalFwdY = bInjectLunge ? MinForwardLungeCm : (OrigFwdY * RootMotionScale);
	UE_LOG(LogAshenEnemyAnimBuilder, Display,
		TEXT("QUADRUPED_COIL_WINDUP_OK %s coil=%.2fs total_dur=%.3fs keys=%d fwd_rm=%.1fcm"),
		*GetNameSafe(Sequence), CoilDurationSec, Sequence->GetPlayLength(), NewNumKeys, FinalFwdY);
	return true;
}

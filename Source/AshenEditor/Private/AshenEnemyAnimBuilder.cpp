// Copyright Ashen Spire. All Rights Reserved.

#include "AshenEnemyAnimBuilder.h"

#include "AnimGraphNode_BlendListByBool.h"
#include "AnimGraphNode_BlendSpacePlayer.h"
#include "AnimGraphNode_Root.h"
#include "AnimGraphNode_SequencePlayer.h"
#include "AnimGraphNode_Slot.h"
#include "AnimNotifyState_MotionWarping.h"
#include "Animation/AnimBlueprint.h"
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
#include "Factories/BlendSpaceFactoryNew.h"
#include "K2Node_VariableGet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "RootMotionModifier_SkewWarp.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogAshenEnemyAnimBuilder, Log, All);

namespace AshenEnemyAnimBuilderInternal
{
	static constexpr const TCHAR* BaseDir      = TEXT("/Game/Art/Animations/Enemy3P");
	static constexpr const TCHAR* MontageDir   = TEXT("/Game/Art/Animations/Enemy3P/Montages");
	static constexpr const TCHAR* SkelPath     = TEXT("/Game/MetaHumans/Common/SK_Ashen_MetaHuman.SK_Ashen_MetaHuman");
	static constexpr const TCHAR* BodyMeshPath = TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body.MHC_JohnAshenSpire_Body");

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

	UBlendSpace* BuildCombatLocomotionBlendSpace(USkeleton* Skel, USkeletalMesh* PreviewMesh)
	{
		const FString PkgPath = FString::Printf(TEXT("%s/BS_Enemy3P_CombatLocomotion"), BaseDir);
		const FString ObjPath = FString::Printf(TEXT("%s.BS_Enemy3P_CombatLocomotion"), *PkgPath);
		UBlendSpace* BS = LoadObject<UBlendSpace>(nullptr, *ObjPath);
		if (!BS)
		{
			UPackage* Pkg = CreatePackage(*PkgPath);
			if (!Pkg) { return nullptr; }
			UBlendSpaceFactoryNew* Factory = NewObject<UBlendSpaceFactoryNew>();
			Factory->TargetSkeleton = Skel;
			Factory->PreviewSkeletalMesh = PreviewMesh;
			BS = Cast<UBlendSpace>(Factory->FactoryCreateNew(
				UBlendSpace::StaticClass(), Pkg, TEXT("BS_Enemy3P_CombatLocomotion"),
				RF_Public | RF_Standalone, nullptr, GWarn));
			if (BS)
			{
				FAssetRegistryModule::AssetCreated(BS);
			}
		}
		if (!BS)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Failed creating BS_Enemy3P_CombatLocomotion"));
			return nullptr;
		}

		BS->Modify();
		BS->SetSkeleton(Skel);
		BS->SetPreviewMesh(PreviewMesh, false);

		// Configure X = DirectionDeg [-180..180] (wrapping), Y = GroundSpeed [0..430]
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
		ParamY.Max = 430.f;
		ParamY.GridNum = 4;
		ParamY.bSnapToGrid = false;
		ParamY.bWrapInput = false;

		BS->InterpolationParam[0].InterpolationTime = 0.14f;
		BS->InterpolationParam[1].InterpolationTime = 0.14f;

		// Clear existing samples safely
		while (BS->GetNumberOfBlendSamples() > 0)
		{
			BS->DeleteSample(BS->GetNumberOfBlendSamples() - 1);
		}

		struct FSampleSpec { const TCHAR* Clip; float DirDeg; float Speed; };
		const TArray<FSampleSpec> Specs = {
			// Speed 0: Idle across heading ring
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Idle"), -180.f, 0.f },
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Idle"),  -90.f, 0.f },
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Idle"),    0.f, 0.f },
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Idle"),   90.f, 0.f },
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Idle"),  180.f, 0.f },
			// Speed 180: 8-direction Combat Walk
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Walk_B"),  -180.f, 180.f },
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Walk_BL"), -135.f, 180.f },
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Walk_L"),   -90.f, 180.f },
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Walk_FL"),  -45.f, 180.f },
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Walk_F"),     0.f, 180.f },
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Walk_FR"),   45.f, 180.f },
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Walk_R"),    90.f, 180.f },
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Walk_BR"),  135.f, 180.f },
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Walk_B"),   180.f, 180.f },
			// Speed 430: 8-direction Combat Run
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Run_B"),  -180.f, 430.f },
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Run_BL"), -135.f, 430.f },
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Run_L"),   -90.f, 430.f },
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Run_FL"),  -45.f, 430.f },
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Run_F"),     0.f, 430.f },
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Run_FR"),   45.f, 430.f },
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Run_R"),    90.f, 430.f },
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Run_BR"),  135.f, 430.f },
			{ TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Run_B"),   180.f, 430.f },
		};

		for (const FSampleSpec& S : Specs)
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
		UE_LOG(LogAshenEnemyAnimBuilder, Display, TEXT("ENEMY_ANIM_BS_OK samples=%d"), BS->GetNumberOfBlendSamples());
		return BS;
	}

	struct FMontageSpec
	{
		const TCHAR* Name;
		const TCHAR* ClipPkg;
		bool bIsAttack;
		bool bAddMotionWarpWindup;
		float WindupEndSec;
		float ActiveEndSec;
		float RecoveryEndSec;
		float BlendInSec;
		float BlendOutSec;
	};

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

	UAnimMontage* BuildSingleMontage(const FMontageSpec& Spec, USkeleton* Skel, USkeletalMesh* PreviewMesh)
	{
		UAnimSequence* Seq = LoadClip(Spec.ClipPkg);
		if (!Seq)
		{
			return nullptr;
		}

		const FString PkgPath = FString::Printf(TEXT("%s/%s"), MontageDir, Spec.Name);
		const FString ObjPath = FString::Printf(TEXT("%s.%s"), *PkgPath, Spec.Name);
		UAnimMontage* Montage = LoadObject<UAnimMontage>(nullptr, *ObjPath);
		if (!Montage)
		{
			UPackage* Pkg = CreatePackage(*PkgPath);
			if (!Pkg) { return nullptr; }
			UAnimMontageFactory* Factory = NewObject<UAnimMontageFactory>();
			Factory->TargetSkeleton = Skel;
			Factory->SourceAnimation = Seq;
			Montage = Cast<UAnimMontage>(Factory->FactoryCreateNew(
				UAnimMontage::StaticClass(), Pkg, Spec.Name,
				RF_Public | RF_Standalone, nullptr, GWarn));
			if (Montage)
			{
				FAssetRegistryModule::AssetCreated(Montage);
			}
		}
		if (!Montage)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Failed creating montage %s"), Spec.Name);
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
		Montage->BlendOut.SetBlendTime(Spec.BlendOutSec);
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
				UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Self-check FAILED: ExtractMontagePhaseTimings rejected %s"), Spec.Name);
				return nullptr;
			}
			if (Spec.bAddMotionWarpWindup && !Extracted.bHasMotionWarpWindup)
			{
				UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Self-check FAILED: Missing MotionWarping notify on %s"), Spec.Name);
				return nullptr;
			}
		}

		if (!SaveAssetPackage(Montage))
		{
			return nullptr;
		}
		UE_LOG(LogAshenEnemyAnimBuilder, Display, TEXT("ENEMY_ANIM_MONTAGE_OK %s len=%.3fs attack=%d warp=%d"),
			Spec.Name, SeqLen, Spec.bIsAttack ? 1 : 0, Spec.bAddMotionWarpWindup ? 1 : 0);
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

	UAnimBlueprint* BuildEnemyAnimBlueprint(USkeleton* Skel, USkeletalMesh* PreviewMesh, UBlendSpace* LocoBS)
	{
		UAnimSequence* GuardLoop = LoadClip(TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Guard_Loop"));
		UAnimSequence* GroggyLoop = LoadClip(TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Groggy_Loop"));
		if (!LocoBS || !GuardLoop || !GroggyLoop)
		{
			return nullptr;
		}

		const FString PkgPath = FString::Printf(TEXT("%s/ABP_Ashen_Enemy3P"), BaseDir);
		const FString ObjPath = FString::Printf(TEXT("%s.ABP_Ashen_Enemy3P"), *PkgPath);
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
				UAnimBlueprint::StaticClass(), Pkg, TEXT("ABP_Ashen_Enemy3P"),
				RF_Public | RF_Standalone, nullptr, GWarn));
			if (AnimBP)
			{
				FAssetRegistryModule::AssetCreated(AnimBP);
			}
		}
		if (!AnimBP)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Failed creating ABP_Ashen_Enemy3P"));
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

		// 4. BlendListByBool #1: bIsBlocking ? GuardLoop : LocomotionBS
		FGraphNodeCreator<UAnimGraphNode_BlendListByBool> BlockBlendCreator(*AnimGraph);
		UAnimGraphNode_BlendListByBool* BlockBlend = BlockBlendCreator.CreateNode();
		BlockBlend->NodePosX = -120;
		BlockBlend->NodePosY = -40;
		BlockBlendCreator.Finalize();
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
		FindPosePin(BSNode, EGPD_Output, 0)->MakeLinkTo(BlockFalsePin);

		// 5. BlendListByBool #2: bIsPostureBroken ? GroggyLoop : BlockBlend
		FGraphNodeCreator<UAnimGraphNode_BlendListByBool> GroggyBlendCreator(*AnimGraph);
		UAnimGraphNode_BlendListByBool* GroggyBlend = GroggyBlendCreator.CreateNode();
		GroggyBlend->NodePosX = 200;
		GroggyBlend->NodePosY = 0;
		GroggyBlendCreator.Finalize();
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

		// 6. DefaultSlot Node -> OutputPose
		FGraphNodeCreator<UAnimGraphNode_Slot> SlotCreator(*AnimGraph);
		UAnimGraphNode_Slot* SlotNode = SlotCreator.CreateNode();
		SlotNode->Node.SlotName = FName(TEXT("DefaultSlot"));
		SlotNode->NodePosX = 520;
		SlotNode->NodePosY = 0;
		SlotCreator.Finalize();
		SlotNode->ReconstructNode();

		UEdGraphPin* SlotIn = FindPosePin(SlotNode, EGPD_Input, 0);
		UEdGraphPin* SlotOut = FindPosePin(SlotNode, EGPD_Output, 0);
		UEdGraphPin* RootIn = FindPosePin(RootNode, EGPD_Input, 0);
		if (!SlotIn || !SlotOut || !RootIn)
		{
			UE_LOG(LogAshenEnemyAnimBuilder, Error, TEXT("Failed locating DefaultSlot/Root pose pins"));
			return nullptr;
		}
		FindPosePin(GroggyBlend, EGPD_Output, 0)->MakeLinkTo(SlotIn);
		SlotOut->MakeLinkTo(RootIn);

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

	// Authoring windows measured directly from Saved/QA/Enemy3P/enemy3p_retarget_report.json
	const TArray<FMontageSpec> MontageSpecs = {
		// Core 1H Sword Attacks (real root motion + Windup-only MotionWarping)
		{ TEXT("AM_Enemy3P_SlashRight"),   TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_SlashRight"),   true,  true,  0.313f, 0.453f, 0.96f, 0.12f, 0.18f },
		{ TEXT("AM_Enemy3P_SlashLeft"),    TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_SlashLeft"),    true,  true,  0.187f, 0.327f, 0.84f, 0.12f, 0.18f },
		{ TEXT("AM_Enemy3P_Overhead"),     TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Overhead"),     true,  true,  0.464f, 0.604f, 1.15f, 0.14f, 0.20f },
		{ TEXT("AM_Enemy3P_Thrust"),       TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Thrust"),       true,  true,  1.185f, 1.325f, 1.85f, 0.14f, 0.20f },
		{ TEXT("AM_Enemy3P_HeavySlash"),   TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_HeavySlash"),   true,  true,  0.338f, 0.478f, 1.05f, 0.14f, 0.20f },
		{ TEXT("AM_Enemy3P_DashAttack"),   TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_DashAttack"),   true,  true,  0.538f, 0.713f, 1.25f, 0.14f, 0.20f },
		// 4-Way Hit Reacts, Parry, Posture Break, Shout, Mage Cast (in-place)
		{ TEXT("AM_Enemy3P_Hit_Front"),    TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Hit_Front"),    false, false, 0.f,    0.f,    0.f,   0.06f, 0.14f },
		{ TEXT("AM_Enemy3P_Hit_Back"),     TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Hit_Back"),     false, false, 0.f,    0.f,    0.f,   0.06f, 0.14f },
		{ TEXT("AM_Enemy3P_Hit_Left"),     TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Hit_Left"),     false, false, 0.f,    0.f,    0.f,   0.06f, 0.14f },
		{ TEXT("AM_Enemy3P_Hit_Right"),    TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Hit_Right"),    false, false, 0.f,    0.f,    0.f,   0.06f, 0.14f },
		{ TEXT("AM_Enemy3P_Parry"),        TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Parry"),        false, false, 0.f,    0.f,    0.f,   0.06f, 0.14f },
		{ TEXT("AM_Enemy3P_Groggy_Start"), TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Groggy_Start"), false, false, 0.f,    0.f,    0.f,   0.08f, 0.18f },
		{ TEXT("AM_Enemy3P_Shout"),        TEXT("/Game/Art/Animations/Enemy3P/A_Enemy3P_Shout"),        false, false, 0.f,    0.f,    0.f,   0.10f, 0.18f },
		{ TEXT("AM_Enemy3P_Cast_Ember"),   TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Cast_01"), false, false, 0.f, 0.f, 0.f, 0.10f, 0.18f },
	};

	for (const FMontageSpec& Spec : MontageSpecs)
	{
		if (!BuildSingleMontage(Spec, Skel, PreviewMesh))
		{
			return false;
		}
	}

	UAnimBlueprint* AnimBP = BuildEnemyAnimBlueprint(Skel, PreviewMesh, LocoBS);
	if (!AnimBP)
	{
		return false;
	}

	UE_LOG(LogAshenEnemyAnimBuilder, Display, TEXT("ENEMY_ANIM_FOUNDATION_ALL_OK montages=%d"), MontageSpecs.Num());
	return true;
}

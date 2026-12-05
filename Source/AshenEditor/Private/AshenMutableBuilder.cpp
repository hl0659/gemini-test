// Copyright Ashen Spire. All Rights Reserved.

#include "AshenPillar2AssetBuilder.h"
#include "AshenGearTypes.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "ChaosCloth/ChaosClothConfig.h"
#include "ClothLODData.h"
#include "ClothingAsset.h"
#include "ClothingAssetFactory.h"
#include "Dom/JsonObject.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EditorAssetLibrary.h"
#include "Engine/DataTable.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "MuCO/CustomizableObject.h"
#include "MuCO/CustomizableObjectSystem.h"
#include "MuCOE/CustomizableObjectEditorFunctionLibrary.h"
#include "MuCOE/EdGraphSchema_CustomizableObject.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "PhysicsEngine/SphylElem.h"
#include "Rendering/SkeletalMeshModel.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "SkeletalMeshAttributes.h"
#include "UObject/UnrealType.h"

namespace AshenMutableBuilderHelpers
{
	UClass* FindMutableNodeClass(const TCHAR* ShortName)
	{
		const FString Path = FString::Printf(TEXT("/Script/CustomizableObjectEditor.%s"), ShortName);
		return FindObject<UClass>(nullptr, *Path);
	}

	UEdGraphNode* SpawnMutableNode(UEdGraph* Graph, const TCHAR* ClassName, int32 PosX, int32 PosY)
	{
		if (!Graph)
		{
			return nullptr;
		}
		UClass* Cls = FindMutableNodeClass(ClassName);
		if (!Cls)
		{
			UE_LOG(LogTemp, Error, TEXT("[AshenMutableBuilder] Missing UE 5.9 Mutable node class: %s"), ClassName);
			return nullptr;
		}
		UEdGraphNode* Node = NewObject<UEdGraphNode>(Graph, Cls, NAME_None, RF_Transactional);
		if (!Node)
		{
			return nullptr;
		}
		Node->CreateNewGuid();
		Node->NodePosX = PosX;
		Node->NodePosY = PosY;
		Graph->AddNode(Node, false, false);
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	bool SetStringProp(UObject* Obj, const TCHAR* PropName, const FString& Value)
	{
		if (!Obj) return false;
		if (FStrProperty* Prop = FindFProperty<FStrProperty>(Obj->GetClass(), PropName))
		{
			Prop->SetPropertyValue_InContainer(Obj, Value);
			return true;
		}
		return false;
	}

	bool SetNameProp(UObject* Obj, const TCHAR* PropName, const FName Value)
	{
		if (!Obj) return false;
		if (FNameProperty* Prop = FindFProperty<FNameProperty>(Obj->GetClass(), PropName))
		{
			Prop->SetPropertyValue_InContainer(Obj, Value);
			return true;
		}
		return false;
	}

	bool SetByteOrEnumProp(UObject* Obj, const TCHAR* PropName, uint8 RawVal)
	{
		if (!Obj) return false;
		if (FEnumProperty* EProp = FindFProperty<FEnumProperty>(Obj->GetClass(), PropName))
		{
			EProp->GetUnderlyingProperty()->SetIntPropertyValue(EProp->ContainerPtrToValuePtr<void>(Obj), static_cast<int64>(RawVal));
			return true;
		}
		if (FByteProperty* BProp = FindFProperty<FByteProperty>(Obj->GetClass(), PropName))
		{
			BProp->SetPropertyValue_InContainer(Obj, RawVal);
			return true;
		}
		return false;
	}

	bool SetObjectOrSoftObjectProp(UObject* Obj, const TCHAR* PropName, UObject* Value)
	{
		if (!Obj) return false;
		if (FObjectPropertyBase* OProp = FindFProperty<FObjectPropertyBase>(Obj->GetClass(), PropName))
		{
			OProp->SetObjectPropertyValue_InContainer(Obj, Value);
			return true;
		}
		if (FSoftObjectProperty* SProp = FindFProperty<FSoftObjectProperty>(Obj->GetClass(), PropName))
		{
			SProp->SetPropertyValue_InContainer(Obj, FSoftObjectPtr(Value));
			return true;
		}
		return false;
	}

	bool SetStringArrayProp(UObject* Obj, const TCHAR* PropName, const TArray<FString>& Values)
	{
		if (!Obj) return false;
		if (FArrayProperty* AProp = FindFProperty<FArrayProperty>(Obj->GetClass(), PropName))
		{
			FScriptArrayHelper Helper(AProp, AProp->ContainerPtrToValuePtr<void>(Obj));
			Helper.EmptyValues();
			if (FStrProperty* Inner = CastField<FStrProperty>(AProp->Inner))
			{
				for (const FString& Val : Values)
				{
					const int32 Idx = Helper.AddValue();
					Inner->SetPropertyValue(Helper.GetRawPtr(Idx), Val);
				}
				return true;
			}
		}
		return false;
	}

	UEdGraphPin* FindPinByDirAndCategory(UEdGraphNode* Node, EEdGraphPinDirection Dir, FName Category = NAME_None, FName ExactName = NAME_None)
	{
		if (!Node) return nullptr;
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (!Pin || Pin->Direction != Dir) continue;
			if (!ExactName.IsNone() && Pin->PinName != ExactName) continue;
			if (!Category.IsNone() && Pin->PinType.PinCategory != Category) continue;
			return Pin;
		}
		return nullptr;
	}

	UEdGraphPin* FindFirstPinByDir(UEdGraphNode* Node, EEdGraphPinDirection Dir, const TCHAR* NameContains = nullptr)
	{
		if (!Node) return nullptr;
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (!Pin || Pin->Direction != Dir) continue;
			if (NameContains && !Pin->PinName.ToString().Contains(NameContains)) continue;
			return Pin;
		}
		return nullptr;
	}

	void LogNodePins(UEdGraphNode* Node, const TCHAR* Label)
	{
		if (!Node) return;
		FString Dump;
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (!Pin) continue;
			Dump += FString::Printf(TEXT("[%s dir=%s cat=%s] "),
				*Pin->PinName.ToString(),
				Pin->Direction == EGPD_Input ? TEXT("IN") : TEXT("OUT"),
				*Pin->PinType.PinCategory.ToString());
		}
		UE_LOG(LogTemp, Display, TEXT("[AshenMutableBuilder] %s (%s) pins: %s"), Label, *Node->GetClass()->GetName(), *Dump);
	}
}

bool UAshenPillar2AssetBuilder::SyncGearDataTableFromJson()
{
	const FString JsonPath = FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("Equipment"), TEXT("GearCatalog.json"));
	FString JsonStr;
	if (!FFileHelper::LoadFileToString(JsonStr, *JsonPath))
	{
		UE_LOG(LogTemp, Error, TEXT("[AshenMutableBuilder] Failed to read GearCatalog.json at %s"), *JsonPath);
		return false;
	}

	TSharedPtr<FJsonObject> RootObj;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonStr);
	if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("[AshenMutableBuilder] Invalid JSON in %s"), *JsonPath);
		return false;
	}

	const FString PkgPath = TEXT("/Game/Data/DT_AshenGear");
	UPackage* Pkg = CreatePackage(*PkgPath);
	Pkg->FullyLoad();
	UDataTable* DT = FindObject<UDataTable>(Pkg, TEXT("DT_AshenGear"));
	if (!DT)
	{
		DT = NewObject<UDataTable>(Pkg, TEXT("DT_AshenGear"), RF_Public | RF_Standalone);
	}
	DT->RowStruct = FAshenGearTableRow::StaticStruct();
	DT->EmptyTable();

	auto ParseSlot = [](const FString& S) -> EAshenGearSlot
	{
		if (S.Equals(TEXT("Chest"), ESearchCase::IgnoreCase)) return EAshenGearSlot::Chest;
		if (S.Equals(TEXT("Legs"), ESearchCase::IgnoreCase)) return EAshenGearSlot::Legs;
		if (S.Equals(TEXT("Feet"), ESearchCase::IgnoreCase)) return EAshenGearSlot::Feet;
		if (S.Equals(TEXT("Hands"), ESearchCase::IgnoreCase)) return EAshenGearSlot::Hands;
		if (S.Equals(TEXT("Waist"), ESearchCase::IgnoreCase)) return EAshenGearSlot::Waist;
		if (S.Equals(TEXT("Shoulders"), ESearchCase::IgnoreCase)) return EAshenGearSlot::Shoulders;
		if (S.Equals(TEXT("Cloak"), ESearchCase::IgnoreCase)) return EAshenGearSlot::Cloak;
		if (S.Equals(TEXT("Helm"), ESearchCase::IgnoreCase)) return EAshenGearSlot::Helm;
		return EAshenGearSlot::Chest;
	};

	const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
	int32 RowCount = 0;
	if (RootObj->TryGetArrayField(TEXT("items"), Items) && Items)
	{
		for (const TSharedPtr<FJsonValue>& Val : *Items)
		{
			const TSharedPtr<FJsonObject> Item = Val->AsObject();
			if (!Item.IsValid()) { continue; }
			const FName RowName(*Item->GetStringField(TEXT("row_name")));
			FAshenGearTableRow Row;
			Row.Slot = ParseSlot(Item->GetStringField(TEXT("slot")));
			Row.MutableGroupName = Item->GetStringField(TEXT("mutable_group"));
			Row.MutableOptionName = Item->GetStringField(TEXT("mutable_option"));
			const FString EqPath = Item->GetStringField(TEXT("equipped_mesh"));
			if (!EqPath.IsEmpty()) { Row.EquippedMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(EqPath)); }
			const FString DropPath = Item->GetStringField(TEXT("world_drop_mesh"));
			if (!DropPath.IsEmpty()) { Row.WorldDropMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(DropPath)); }
			const FString ClipPath = Item->GetStringField(TEXT("clip_hull_mesh"));
			if (!ClipPath.IsEmpty()) { Row.ClipHullMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(ClipPath)); }
			const TArray<TSharedPtr<FJsonValue>>* OwnArr = nullptr;
			if (Item->TryGetArrayField(TEXT("own_tags"), OwnArr) && OwnArr)
			{
				for (const auto& V : *OwnArr) { Row.OwnMutableTags.Add(V->AsString()); }
			}
			const TArray<TSharedPtr<FJsonValue>>* ClipArr = nullptr;
			if (Item->TryGetArrayField(TEXT("clip_target_tags"), ClipArr) && ClipArr)
			{
				for (const auto& V : *ClipArr) { Row.ClipTargetTags.Add(V->AsString()); }
			}
			Row.ShoulderBulk = static_cast<float>(Item->GetNumberField(TEXT("shoulder_bulk")));
			Row.bDefaultOption = Item->GetBoolField(TEXT("default_option"));

			DT->AddRow(RowName, Row);
			++RowCount;
		}
	}

	DT->MarkPackageDirty();
	FAssetRegistryModule::AssetCreated(DT);
	const bool bSaved = UEditorAssetLibrary::SaveLoadedAsset(DT, false);
	UE_LOG(LogTemp, Display, TEXT("GEAR_DT_SYNC: path=%s rows=%d saved=%d"), *PkgPath, RowCount, bSaved ? 1 : 0);
	return bSaved && RowCount > 0;
}

bool UAshenPillar2AssetBuilder::BuildHeroMutableObject()
{
	using namespace AshenMutableBuilderHelpers;

	// Sync Single-Source-of-Truth GearCatalog.json -> /Game/Data/DT_AshenGear first!
	SyncGearDataTableFromJson();
	UDataTable* GearDT = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_AshenGear.DT_AshenGear"));
	if (!GearDT)
	{
		UE_LOG(LogTemp, Error, TEXT("[AshenMutableBuilder] Missing /Game/Data/DT_AshenGear DataTable."));
		return false;
	}

	const FString PackageDir = TEXT("/Game/Art/Gear/Mutable");
	const FString AssetName  = TEXT("CO_Ashen_Hero_Base");
	const FString FullPath   = PackageDir + TEXT("/") + AssetName;

	USkeletalMesh* BaseBodySKM = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body.MHC_JohnAshenSpire_Body"));
	if (!BaseBodySKM)
	{
		UE_LOG(LogTemp, Error, TEXT("[AshenMutableBuilder] Missing canonical BaseBodySKM."));
		return false;
	}

	if (UEditorAssetLibrary::DoesAssetExist(FullPath))
	{
		UEditorAssetLibrary::DeleteAsset(FullPath);
	}

	FNewCustomizableObjectParameters Params;
	Params.PackagePath = PackageDir;
	Params.AssetName   = AssetName;
	UCustomizableObject* CO = UCustomizableObjectEditorFunctionLibrary::NewCustomizableObject(Params);
	if (!CO)
	{
		UE_LOG(LogTemp, Error, TEXT("[AshenMutableBuilder] NewCustomizableObject failed for %s"), *FullPath);
		return false;
	}

	// Enable Twelve (unlimited) bone influences matching MetaHuman GPU skinning
	SetByteOrEnumProp(CO, TEXT("NumBoneInfluences"), static_cast<uint8>(ECustomizableObjectNumBoneInfluences::Twelve));

	// Locate auto-created EdGraph & Root CustomizableObjectNodeObject via reflection
	UEdGraph* SourceGraph = nullptr;
	if (FObjectPropertyBase* SrcProp = FindFProperty<FObjectPropertyBase>(CO->GetClass(), TEXT("Source")))
	{
		SourceGraph = Cast<UEdGraph>(SrcProp->GetObjectPropertyValue_InContainer(CO));
	}
	if (!SourceGraph)
	{
		UE_LOG(LogTemp, Error, TEXT("[AshenMutableBuilder] Could not retrieve Source UEdGraph from UCustomizableObject."));
		return false;
	}

	UEdGraphNode* RootObjNode = nullptr;
	for (UEdGraphNode* N : SourceGraph->Nodes)
	{
		if (N && N->GetClass()->GetName() == TEXT("CustomizableObjectNodeObject"))
		{
			RootObjNode = N;
			break;
		}
	}
	if (!RootObjNode)
	{
		RootObjNode = SpawnMutableNode(SourceGraph, TEXT("CustomizableObjectNodeObject"), 0, 0);
	}
	SetStringProp(RootObjNode, TEXT("ObjectName"), TEXT("AshenHero"));
	LogNodePins(RootObjNode, TEXT("RootObject"));

	// 1. Create UE 5.9 V2 Base Body Component node (CONodeComponentSkeletalMesh -> RootObject Components pin)
	UEdGraphNode* CompNode = SpawnMutableNode(SourceGraph, TEXT("CONodeComponentSkeletalMesh"), -420, -240);
	SetNameProp(CompNode, TEXT("ComponentName"), TEXT("Body"));
	SetNameProp(CompNode, TEXT("Name"), TEXT("Body"));
	SetObjectOrSoftObjectProp(CompNode, TEXT("ReferenceSkeletalMesh"), BaseBodySKM);
	CompNode->ReconstructNode();
	LogNodePins(CompNode, TEXT("BodyComponentV2"));

	// Also set ComponentName input pin default value if exposed as a string/name pin
	if (UEdGraphPin* NamePin = FindPinByDirAndCategory(CompNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_String))
	{
		NamePin->DefaultValue = TEXT("Body");
	}

	// Link BodyComponent -> RootObject Components pin
	if (UEdGraphPin* CompOut = FindPinByDirAndCategory(CompNode, EGPD_Output, UEdGraphSchema_CustomizableObject::PC_Component))
	{
		if (UEdGraphPin* RootCompIn = FindPinByDirAndCategory(RootObjNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Component))
		{
			CompOut->MakeLinkTo(RootCompIn);
		}
	}

	// Helper: wire SkeletalMesh (ALL material sections 0..N-1!) -> CONodeSkeletalMeshSection -> CONodeSkeletalMeshMake_V2 -> Target PC_SkeletalMesh pin!
	auto WireSkeletalMeshV2 = [&](USkeletalMesh* MeshAsset, const TArray<FString>& SectionTags, UEdGraphPin* TargetSkmPin, int32 X, int32 Y, UEdGraphNode** OutRawSkmNode = nullptr) -> UEdGraphNode*
	{
		UEdGraphNode* SkmNode = SpawnMutableNode(SourceGraph, TEXT("CustomizableObjectNodeSkeletalMesh"), X - 680, Y);
		SetObjectOrSoftObjectProp(SkmNode, TEXT("SkeletalMesh"), MeshAsset);
		SkmNode->ReconstructNode();
		if (OutRawSkmNode) *OutRawSkmNode = SkmNode;

		UEdGraphNode* MakeNode = SpawnMutableNode(SourceGraph, TEXT("CONodeSkeletalMeshMake_V2"), X - 140, Y);
		MakeNode->ReconstructNode();

		if (X == -460)
		{
			LogNodePins(MakeNode, TEXT("BaseMakeV2"));
		}

		// Collect all LOD 0 PC_Mesh output pins (1 per material section!)
		TArray<UEdGraphPin*> MeshOutPins;
		for (UEdGraphPin* Pin : SkmNode->Pins)
		{
			if (Pin && Pin->Direction == EGPD_Output && Pin->PinType.PinCategory == UEdGraphSchema_CustomizableObject::PC_Mesh)
			{
				if (Pin->PinName.ToString().Contains(TEXT("LOD 0")) || MeshOutPins.Num() == 0)
				{
					MeshOutPins.Add(Pin);
				}
			}
		}
		if (MeshOutPins.Num() == 0)
		{
			if (UEdGraphPin* FallbackOut = FindFirstPinByDir(SkmNode, EGPD_Output))
			{
				MeshOutPins.Add(FallbackOut);
			}
		}

		UEdGraphPin* MakeLod0In = FindPinByDirAndCategory(MakeNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_MeshSection);
		if (!MakeLod0In) MakeLod0In = FindPinByDirAndCategory(MakeNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Material);
		if (!MakeLod0In) MakeLod0In = FindFirstPinByDir(MakeNode, EGPD_Input);

		const int32 NumMats = FMath::Max(1, MeshAsset->GetMaterials().Num());
		const int32 NumSections = FMath::Min(NumMats, MeshOutPins.Num());
		for (int32 SecIdx = 0; SecIdx < NumSections; ++SecIdx)
		{
			UEdGraphNode* SecNode = SpawnMutableNode(SourceGraph, TEXT("CONodeSkeletalMeshSection"), X - 400, Y + SecIdx * 95);
			UMaterialInterface* Mat = MeshAsset->GetMaterials().IsValidIndex(SecIdx) ? MeshAsset->GetMaterials()[SecIdx].MaterialInterface.Get() : nullptr;
			if (Mat)
			{
				SetObjectOrSoftObjectProp(SecNode, TEXT("Material"), Mat);
			}
			if (SectionTags.Num() > 0)
			{
				SetStringArrayProp(SecNode, TEXT("Tags"), SectionTags);
			}
			SecNode->ReconstructNode();

			UEdGraphPin* SecMeshIn = FindPinByDirAndCategory(SecNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Mesh);
			if (MeshOutPins[SecIdx] && SecMeshIn)
			{
				MeshOutPins[SecIdx]->MakeLinkTo(SecMeshIn);
			}

			UEdGraphPin* SecOut = FindPinByDirAndCategory(SecNode, EGPD_Output, UEdGraphSchema_CustomizableObject::PC_MeshSection);
			if (!SecOut) SecOut = FindPinByDirAndCategory(SecNode, EGPD_Output, UEdGraphSchema_CustomizableObject::PC_Material);
			if (!SecOut) SecOut = FindFirstPinByDir(SecNode, EGPD_Output);
			if (SecOut && MakeLod0In)
			{
				SecOut->MakeLinkTo(MakeLod0In);
			}
		}

		// Link MakeNode output (cat=skeletalMesh) -> Target pin (PC_SkeletalMesh or PC_SkeletalMesh_Passthrough)
		UEdGraphPin* MakeOut = FindPinByDirAndCategory(MakeNode, EGPD_Output, UEdGraphSchema_CustomizableObject::PC_SkeletalMesh);
		if (!MakeOut) MakeOut = FindFirstPinByDir(MakeNode, EGPD_Output);
		if (MakeOut && TargetSkmPin)
		{
			MakeOut->MakeLinkTo(TargetSkmPin);
		}
		return MakeNode;
	};

	// Wire Base John Body Mesh -> CONodeSkeletalMeshMake_V2 -> CONodeSkeletalMeshObjectMake ("Body") -> BodyComponentV2!
	UEdGraphNode* ObjMakeNode = SpawnMutableNode(SourceGraph, TEXT("CONodeSkeletalMeshObjectMake"), -560, -240);
	SetStringProp(ObjMakeNode, TEXT("SkeletalMeshName"), TEXT("Body"));
	ObjMakeNode->ReconstructNode();
	if (UEdGraphPin* ObjNamePin = FindPinByDirAndCategory(ObjMakeNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_String))
	{
		ObjNamePin->DefaultValue = TEXT("Body");
	}
	LogNodePins(ObjMakeNode, TEXT("BaseObjMake"));

	UEdGraphPin* ObjMakeSkmIn = FindPinByDirAndCategory(ObjMakeNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_SkeletalMesh);
	WireSkeletalMeshV2(BaseBodySKM, { TEXT("BaseSkin") }, ObjMakeSkmIn, -720, -240);

	UEdGraphPin* ObjMakeOut = FindPinByDirAndCategory(ObjMakeNode, EGPD_Output, UEdGraphSchema_CustomizableObject::PC_SkeletalMesh_Passthrough);
	if (!ObjMakeOut) ObjMakeOut = FindFirstPinByDir(ObjMakeNode, EGPD_Output);
	UEdGraphPin* CompSkmIn = FindPinByDirAndCategory(CompNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_SkeletalMesh_Passthrough);
	if (!CompSkmIn) CompSkmIn = FindFirstPinByDir(CompNode, EGPD_Input, TEXT("Skeletal Mesh"));
	if (ObjMakeOut && CompSkmIn)
	{
		ObjMakeOut->MakeLinkTo(CompSkmIn);
	}

	// 2. Helper to build a Granular RPG Slot Group (ONE_OR_NONE) dynamically from DT_AshenGear!
	UEdGraphPin* RootChildrenIn = FindPinByDirAndCategory(RootObjNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Object);
	if (!RootChildrenIn)
	{
		RootChildrenIn = FindFirstPinByDir(RootObjNode, EGPD_Input, TEXT("Children"));
	}

	struct FSlotOptionSpec
	{
		FString OptionName;
		USkeletalMesh* Mesh = nullptr;
		UStaticMesh* ClipHullSM = nullptr;
		TArray<FString> OwnTags;
		TArray<FString> ClipTargetTags; // Tags to cull using the watertight ClipHullSM volume!
	};

	int32 GroupY = 120;
	auto AddSlotGroup = [&](const FString& GroupName, const FString& DefaultOption, const TArray<FSlotOptionSpec>& Options)
	{
		UEdGraphNode* GroupNode = SpawnMutableNode(SourceGraph, TEXT("CustomizableObjectNodeObjectGroup"), -320, GroupY);
		SetStringProp(GroupNode, TEXT("GroupName"), GroupName);
		// ECustomizableObjectGroupType::COGT_ONE_OR_NONE = 3 (0=TOGGLE, 1=ALL, 2=ONE, 3=ONE_OR_NONE!)
		SetByteOrEnumProp(GroupNode, TEXT("GroupType"), static_cast<uint8>(ECustomizableObjectGroupType::COGT_ONE_OR_NONE));
		SetStringProp(GroupNode, TEXT("DefaultValue"), DefaultOption);
		GroupNode->ReconstructNode();

		if (UEdGraphPin* GrpOut = FindPinByDirAndCategory(GroupNode, EGPD_Output, UEdGraphSchema_CustomizableObject::PC_Object))
		{
			if (RootChildrenIn)
			{
				GrpOut->MakeLinkTo(RootChildrenIn);
			}
		}
		UEdGraphPin* GrpObjectsIn = FindPinByDirAndCategory(GroupNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Object);
		if (GroupY == 120)
		{
			LogNodePins(GroupNode, TEXT("FirstGroupNode"));
		}

		int32 OptY = GroupY;
		for (const FSlotOptionSpec& Opt : Options)
		{
			UEdGraphNode* ChildObj = SpawnMutableNode(SourceGraph, TEXT("CustomizableObjectNodeObject"), -720, OptY);
			SetStringProp(ChildObj, TEXT("ObjectName"), Opt.OptionName);
			ChildObj->ReconstructNode();

			if (UEdGraphPin* ChildOut = FindPinByDirAndCategory(ChildObj, EGPD_Output, UEdGraphSchema_CustomizableObject::PC_Object))
			{
				if (GrpObjectsIn)
				{
					ChildOut->MakeLinkTo(GrpObjectsIn);
				}
			}

			// UE 5.9 V2: CONodeModifierMutableSkeletalMeshMerge merges this armor SkeletalMesh into the "Body" component (1-draw-call output!)
			UEdGraphNode* MergeMod = SpawnMutableNode(SourceGraph, TEXT("CONodeModifierMutableSkeletalMeshMerge"), -1080, OptY);
			if (MergeMod)
			{
				SetNameProp(MergeMod, TEXT("ParentSkeletalMeshName"), TEXT("Body"));
				MergeMod->ReconstructNode();
				if (UEdGraphPin* ParentNamePin = FindPinByDirAndCategory(MergeMod, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_String))
				{
					ParentNamePin->DefaultValue = TEXT("Body");
				}
				if (OptY == 120)
				{
					LogNodePins(MergeMod, TEXT("MergeModV2"));
				}

				if (UEdGraphPin* MergeOut = FindFirstPinByDir(MergeMod, EGPD_Output))
				{
					// Match output category (PC_Modifier or PC_Component) automatically onto ChildObj
					UEdGraphPin* ChildTargetIn = FindPinByDirAndCategory(ChildObj, EGPD_Input, MergeOut->PinType.PinCategory);
					if (!ChildTargetIn)
					{
						ChildTargetIn = FindPinByDirAndCategory(ChildObj, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Modifier);
					}
					if (ChildTargetIn)
					{
						MergeOut->MakeLinkTo(ChildTargetIn);
					}
				}
				UEdGraphPin* MergeSkmIn = FindPinByDirAndCategory(MergeMod, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_SkeletalMesh);
				UEdGraphNode* SkmNode = nullptr;
				WireSkeletalMeshV2(Opt.Mesh, Opt.OwnTags, MergeSkmIn, -1120, OptY, &SkmNode);

				// Wire watertight ClipWithMesh Modifier (1 node per single tag for 100% unambiguous culling!)
				if (Opt.ClipTargetTags.Num() > 0 && Opt.ClipHullSM)
				{
					UEdGraphNode* ClipSmNode = SpawnMutableNode(SourceGraph, TEXT("CustomizableObjectNodeStaticMesh"), -1420, OptY + 130);
					if (ClipSmNode)
					{
						SetObjectOrSoftObjectProp(ClipSmNode, TEXT("StaticMesh"), Opt.ClipHullSM);
						ClipSmNode->ReconstructNode();
						UEdGraphPin* ClipSmOut = FindPinByDirAndCategory(ClipSmNode, EGPD_Output, UEdGraphSchema_CustomizableObject::PC_Mesh);
						if (!ClipSmOut) ClipSmOut = FindFirstPinByDir(ClipSmNode, EGPD_Output);

						int32 TagIdx = 0;
						for (const FString& Tag : Opt.ClipTargetTags)
						{
							UEdGraphNode* ClipMod = SpawnMutableNode(SourceGraph, TEXT("CustomizableObjectNodeModifierClipWithMesh"), -1080, OptY + 130 + TagIdx * 90);
							if (ClipMod)
							{
								SetStringArrayProp(ClipMod, TEXT("RequiredTags"), { Tag });
								ClipMod->ReconstructNode();

								UEdGraphPin* ClipMeshIn = FindPinByDirAndCategory(ClipMod, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Mesh);
								if (ClipSmOut && ClipMeshIn)
								{
									ClipSmOut->MakeLinkTo(ClipMeshIn);
								}
								if (UEdGraphPin* ModOut = FindFirstPinByDir(ClipMod, EGPD_Output))
								{
									if (UEdGraphPin* ChildModIn = FindPinByDirAndCategory(ChildObj, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Modifier))
									{
										ModOut->MakeLinkTo(ChildModIn);
									}
								}
							}
							++TagIdx;
						}
					}
				}
			}
			OptY += 320;
		}
		GroupY = OptY + 120;
	};

	// Build ALL granular Mutable armor groups dynamically from /Game/Data/DT_AshenGear (ZERO hardcoded item paths!)
	TArray<FString> GroupOrder;
	TMap<FString, TArray<FSlotOptionSpec>> GroupedSpecs;
	TMap<FString, FString> GroupDefaults;

	TArray<FAshenGearTableRow*> AllRows;
	GearDT->GetAllRows<FAshenGearTableRow>(TEXT("BuildHeroMutableObject"), AllRows);
	for (const FAshenGearTableRow* Row : AllRows)
	{
		if (!Row || Row->MutableGroupName.IsEmpty() || Row->MutableOptionName.IsEmpty())
		{
			continue;
		}
		USkeletalMesh* MeshAsset = Row->EquippedMesh.LoadSynchronous();
		if (!MeshAsset)
		{
			UE_LOG(LogTemp, Warning, TEXT("[AshenMutableBuilder] Skipping DT row '%s' — missing EquippedMesh %s"),
				*Row->MutableOptionName, *Row->EquippedMesh.ToString());
			continue;
		}
		if (!GroupedSpecs.Contains(Row->MutableGroupName))
		{
			GroupOrder.Add(Row->MutableGroupName);
			GroupedSpecs.Add(Row->MutableGroupName);
			GroupDefaults.Add(Row->MutableGroupName, TEXT("None"));
		}
		FSlotOptionSpec Spec;
		Spec.OptionName = Row->MutableOptionName;
		Spec.Mesh = MeshAsset;
		Spec.ClipHullSM = Row->ClipHullMesh.IsNull() ? nullptr : Row->ClipHullMesh.LoadSynchronous();
		Spec.OwnTags = Row->OwnMutableTags;
		Spec.ClipTargetTags = Row->ClipTargetTags;
		GroupedSpecs.FindOrAdd(Row->MutableGroupName).Add(MoveTemp(Spec));
		if (Row->bDefaultOption)
		{
			GroupDefaults[Row->MutableGroupName] = Row->MutableOptionName;
		}
	}

	for (const FString& GroupName : GroupOrder)
	{
		const FString DefaultOpt = GroupDefaults.FindRef(GroupName);
		AddSlotGroup(GroupName, DefaultOpt, GroupedSpecs[GroupName]);
		UE_LOG(LogTemp, Display, TEXT("[AshenMutableBuilder] Data-driven Mutable group '%s' options=%d default='%s'"),
			*GroupName, GroupedSpecs[GroupName].Num(), *DefaultOpt);
	}

	CO->MarkPackageDirty();
	if (const UEdGraphSchema* Schema = SourceGraph->GetSchema())
	{
		// Verify pins are cleanly linked before compiling
		UE_LOG(LogTemp, Display, TEXT("[AshenMutableBuilder] BaseComp Linked=%d RootComp Linked=%d RootChildren Linked=%d"),
			CompSkmIn ? CompSkmIn->LinkedTo.Num() : -1,
			FindPinByDirAndCategory(RootObjNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Component) ? FindPinByDirAndCategory(RootObjNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Component)->LinkedTo.Num() : -1,
			RootChildrenIn ? RootChildrenIn->LinkedTo.Num() : -1);
	}
	const ECustomizableObjectCompilationState State = UCustomizableObjectEditorFunctionLibrary::CompileCustomizableObjectSynchronously(
		CO,
		ECustomizableObjectOptimizationLevel::None,
		ECustomizableObjectTextureCompression::Fast,
		false);

	const bool bSaved = UEditorAssetLibrary::SaveLoadedAsset(CO, false);
	UE_LOG(LogTemp, Display, TEXT("MUTABLE_BUILD_RESULT: path=%s state=%d compiled=%d saved=%d"),
		*FullPath, static_cast<int32>(State), CO->IsCompiled() ? 1 : 0, bSaved ? 1 : 0);
	return (State == ECustomizableObjectCompilationState::Completed) && CO->IsCompiled();
}

bool UAshenPillar2AssetBuilder::AttachChaosClothToCloak()
{
	const FString CloakPath     = TEXT("/Game/Art/Gear/StarterROG/SKM_Gear_ROG_Cloak_John.SKM_Gear_ROG_Cloak_John");
	const FString ProxyPkgPath  = TEXT("/Game/MetaHumans/Common/PA_Ashen_ClothProxy");

	USkeletalMesh* CloakMesh = LoadObject<USkeletalMesh>(nullptr, *CloakPath);
	if (!CloakMesh)
	{
		UE_LOG(LogTemp, Error, TEXT("[AshenMutableBuilder] Missing cloak mesh %s for Chaos Cloth binding."), *CloakPath);
		return false;
	}

	// Build a dedicated SLIM cloth-only PhysicsAsset (PA_Ashen_ClothProxy) with 5 inset torso/pelvis/thigh capsules
	// (ZERO thick ragdoll spine/arm/shoulder capsules that crush upper-back cloth or inflate a mid-back dome!).
	UPackage* ProxyPkg = CreatePackage(*ProxyPkgPath);
	ProxyPkg->FullyLoad();
	UPhysicsAsset* ClothProxyPA = FindObject<UPhysicsAsset>(ProxyPkg, TEXT("PA_Ashen_ClothProxy"));
	if (!ClothProxyPA)
	{
		ClothProxyPA = NewObject<UPhysicsAsset>(ProxyPkg, TEXT("PA_Ashen_ClothProxy"), RF_Public | RF_Standalone);
	}
	ClothProxyPA->SkeletalBodySetups.Reset();
	ClothProxyPA->ConstraintSetup.Reset();
	ClothProxyPA->SetPreviewMesh(CloakMesh, false);

	const FReferenceSkeleton& RefSkel = CloakMesh->GetRefSkeleton();
	const TArray<FTransform>& LocalPose = RefSkel.GetRefBonePose();
	TArray<FTransform> CompPose;
	CompPose.SetNum(RefSkel.GetNum());
	for (int32 i = 0; i < RefSkel.GetNum(); ++i)
	{
		const int32 ParentIdx = RefSkel.GetParentIndex(i);
		CompPose[i] = (ParentIdx >= 0) ? (LocalPose[i] * CompPose[ParentIdx]) : LocalPose[i];
	}

	// Note: In SK_Ashen_MetaHuman component space, +Y = FRONT, -Y = BACK, +Z = UP.
	// Cloak hangs at Y ~= -18..-22 cm; placing slim inset capsules with back edge at Y >= -13 cm guarantees
	// ZERO resting push/tenting while cleanly blocking torso/leg interpenetration during sprints & turns!
	auto AddClothCapsule = [&](const FName BoneName, const FVector& CompCenter, const FVector& CompAxisZ, float Radius, float Length)
	{
		const int32 BoneIdx = RefSkel.FindBoneIndex(BoneName);
		if (BoneIdx == INDEX_NONE) { return; }
		USkeletalBodySetup* BS = NewObject<USkeletalBodySetup>(ClothProxyPA, NAME_None, RF_Transactional);
		BS->BoneName = BoneName;
		BS->PhysicsType = EPhysicsType::PhysType_Kinematic;
		BS->CollisionReponse = EBodyCollisionResponse::BodyCollision_Enabled;

		const FTransform InvBone = CompPose[BoneIdx].Inverse();
		const FVector LocalCenter = InvBone.TransformPosition(CompCenter);
		const FVector LocalAxisZ  = InvBone.TransformVectorNoScale(CompAxisZ.GetSafeNormal()).GetSafeNormal();
		const FQuat LocalRot      = FQuat::FindBetweenNormals(FVector::UpVector, LocalAxisZ);

		FKSphylElem Cap;
		Cap.Center   = LocalCenter;
		Cap.Rotation = LocalRot.Rotator();
		Cap.Radius   = Radius;
		Cap.Length   = Length;
		BS->AggGeom.SphylElems.Add(Cap);
		ClothProxyPA->SkeletalBodySetups.Add(BS);
	};

	AddClothCapsule(TEXT("spine_04"), FVector(  0.0f, +1.5f, 134.0f), FVector::UpVector, 11.5f, 12.0f);
	AddClothCapsule(TEXT("spine_02"), FVector(  0.0f, +1.0f, 114.0f), FVector::UpVector, 12.5f, 14.0f);
	AddClothCapsule(TEXT("pelvis"),   FVector(  0.0f, -1.5f,  92.0f), FVector::UpVector, 14.0f, 12.0f);
	AddClothCapsule(TEXT("thigh_l"),  FVector(+10.5f, -1.0f,  74.0f), FVector::UpVector,  9.0f, 30.0f);
	AddClothCapsule(TEXT("thigh_r"),  FVector(-10.5f, -1.0f,  74.0f), FVector::UpVector,  9.0f, 30.0f);

	ClothProxyPA->UpdateBodySetupIndexMap();
	ClothProxyPA->UpdateBoundsBodiesArray();
	ClothProxyPA->MarkPackageDirty();
	FAssetRegistryModule::AssetCreated(ClothProxyPA);
	UEditorAssetLibrary::SaveLoadedAsset(ClothProxyPA, false);
	UE_LOG(LogTemp, Display, TEXT("CLOTH_PROXY_PA_OK: bodies=%d path=%s"), ClothProxyPA->SkeletalBodySetups.Num(), *ProxyPkgPath);

	// Bind dedicated slim cloth proxy physics asset (NOT ragdoll PA_Ashen_MetaHuman!)
	CloakMesh->SetPhysicsAsset(ClothProxyPA);

	// Clear any previous clothing assets so rebuilds are cleanly idempotent
	const TArray<UClothingAssetBase*> ExistingAssets = CloakMesh->GetMeshClothingAssets();
	for (UClothingAssetBase* OldAsset : ExistingAssets)
	{
		if (UClothingAssetCommon* OldCommon = Cast<UClothingAssetCommon>(OldAsset))
		{
			OldCommon->UnbindFromSkeletalMesh(CloakMesh, INDEX_NONE, INDEX_NONE);
		}
	}
	CloakMesh->GetMeshClothingAssets().Reset();

	// Create real UClothingAssetCommon via UE 5.9 UClothingAssetFactory from LOD 0 Section 0
	UClothingAssetFactory* Factory = NewObject<UClothingAssetFactory>();
	FSkeletalMeshClothBuildParams BuildParams;
	BuildParams.TargetAsset = nullptr;
	BuildParams.TargetLod = 0;
	BuildParams.bRemapParameters = false;
	BuildParams.AssetName = TEXT("Cloth_Ashen_WoolCloak");
	BuildParams.LodIndex = 0;
	BuildParams.SourceSection = 0;
	BuildParams.bRemoveFromMesh = false;
	BuildParams.PhysicsAsset = ClothProxyPA;

	UClothingAssetCommon* ClothAsset = Cast<UClothingAssetCommon>(Factory->CreateFromSkeletalMesh(CloakMesh, BuildParams));
	if (!ClothAsset || ClothAsset->LodData.Num() == 0)
	{
		UE_LOG(LogTemp, Error, TEXT("[AshenMutableBuilder] UClothingAssetFactory::CreateFromSkeletalMesh failed on %s"), *CloakPath);
		return false;
	}

	// Paint expressive physical MaxDistance cloth mask into BOTH Lod0.PointWeightMaps (authoritative editor mask!)
	// AND PhysicalMeshData, then call ApplyParameterMasks(true, true) AFTER BindToSkeletalMesh so UE 5.9 never
	// overwrites our dynamic weights with the default all-zero MaxDistance mask!
	FClothLODDataCommon& Lod0 = ClothAsset->LodData[0];
	const TArray<FVector3f>& SimPositions = Lod0.PhysicalMeshData.Vertices;
	const int32 NumSimVerts = SimPositions.Num();
	int32 PinnedCount = 0;
	if (NumSimVerts > 0)
	{
		TArray<float> ComputedMaxDist;
		ComputedMaxDist.SetNumZeroed(NumSimVerts);

		float MinZ = FLT_MAX, MaxZ = -FLT_MAX;
		float MinY = FLT_MAX, MaxY = -FLT_MAX;
		for (const FVector3f& P : SimPositions)
		{
			MinZ = FMath::Min(MinZ, P.Z);
			MaxZ = FMath::Max(MaxZ, P.Z);
			MinY = FMath::Min(MinY, P.Y);
			MaxY = FMath::Max(MaxY, P.Y);
		}

		// Pin ONLY the flush trapezius collar & shoulder crest (Z >= MaxZ - 16 cm ~= 147 cm) + front collar wrap (Y > -2 cm),
		// then ramp MaxDistance smoothly with a gentle power curve down to 26 cm at the calf hem!
		const float PinZ = FMath::Clamp(MaxZ - 16.0f, MinZ + 25.0f, MaxZ - 12.0f);
		int32 FrontClaspCount = 0;
		for (int32 i = 0; i < NumSimVerts; ++i)
		{
			const float Z = SimPositions[i].Z;
			const float Y = SimPositions[i].Y;
			const bool bFrontCollar = (Y > -2.0f);
			if (bFrontCollar)
			{
				++FrontClaspCount;
			}
			if (Z >= PinZ || bFrontCollar)
			{
				ComputedMaxDist[i] = 0.0f;
				++PinnedCount;
			}
			else
			{
				const float NormDrop = FMath::Clamp((PinZ - Z) / FMath::Max(1.0f, PinZ - MinZ), 0.f, 1.f);
				// Ultra-smooth heavy wool ramp: 0 at shoulder crest -> ~1 cm upper scapula -> ~7 cm waist -> 22 cm hem
				ComputedMaxDist[i] = FMath::Pow(NormDrop, 1.85f) * 22.0f;
			}
		}

		// Update or create authoritative editor PointWeightMap for MaxDistance
		FPointWeightMap* EditorMaxDistMask = nullptr;
		for (FPointWeightMap& Mask : Lod0.PointWeightMaps)
		{
			if (Mask.CurrentTarget == static_cast<uint8>(EWeightMapTargetCommon::MaxDistance))
			{
				EditorMaxDistMask = &Mask;
				break;
			}
		}
		if (!EditorMaxDistMask)
		{
			EditorMaxDistMask = &Lod0.PointWeightMaps.AddDefaulted_GetRef();
			EditorMaxDistMask->Name = TEXT("MaxDistance");
			EditorMaxDistMask->CurrentTarget = static_cast<uint8>(EWeightMapTargetCommon::MaxDistance);
		}
		EditorMaxDistMask->bEnabled = true;
		EditorMaxDistMask->Values = ComputedMaxDist;

		FPointWeightMap& PhysMaxDistMap = Lod0.PhysicalMeshData.AddWeightMap(static_cast<uint32>(EWeightMapTargetCommon::MaxDistance));
		PhysMaxDistMap.Values = ComputedMaxDist;

		// Disable Backstop wall (Radius=0) so gravity pulls the wool straight down cleanly at rest instead of freezing
		// outward in a rear tent; PA_Ashen_MetaHuman tapered capsules handle real-time back/hip/leg collision!
		TArray<float> BackstopDist;
		TArray<float> BackstopRad;
		BackstopDist.Init(0.0f, NumSimVerts);
		BackstopRad.Init(0.0f, NumSimVerts);
		auto UpsertMask = [&](const TCHAR* MaskName, EWeightMapTargetCommon Target, const TArray<float>& Vals)
		{
			FPointWeightMap* M = nullptr;
			for (FPointWeightMap& Existing : Lod0.PointWeightMaps)
			{
				if (Existing.CurrentTarget == static_cast<uint8>(Target))
				{
					M = &Existing;
					break;
				}
			}
			if (!M)
			{
				M = &Lod0.PointWeightMaps.AddDefaulted_GetRef();
				M->Name = MaskName;
				M->CurrentTarget = static_cast<uint8>(Target);
			}
			M->bEnabled = false;
			M->Values = Vals;
			Lod0.PhysicalMeshData.AddWeightMap(static_cast<uint32>(Target)).Values = Vals;
		};
		UpsertMask(TEXT("BackstopDistance"), EWeightMapTargetCommon::BackstopDistance, BackstopDist);
		UpsertMask(TEXT("BackstopRadius"),   EWeightMapTargetCommon::BackstopRadius,   BackstopRad);

		UE_LOG(LogTemp, Display, TEXT("CHAOS_CLOTH_MASK: verts=%d pinned=%d front_hw=%d dynamic=%d z_range=[%.1f, %.1f] y_range=[%.1f, %.1f] pin_z=%.1f"),
			NumSimVerts, PinnedCount, FrontClaspCount, NumSimVerts - PinnedCount, MinZ, MaxZ, MinY, MaxY, PinZ);
	}

	// Tune grounded heavy woven medieval wool Chaos Cloth physics:
	// - Low global DampingCoefficient (0.06) so gravity pulls the cape cleanly down within <0.5s after stopping (never freezes in mid-air!)
	// - Higher LocalDampingCoefficient (0.14) to kill internal jitter/freakout without fighting gravity
	// - Tight velocity scales (0.25 linear / 0.20 angular / 0.15 fictitious) so sharp turns sway smoothly instead of ballooning
	if (UChaosClothConfig* ChaosCfg = ClothAsset->GetClothConfig<UChaosClothConfig>())
	{
		ChaosCfg->MassMode = EClothMassMode::Density;
		ChaosCfg->Density = 0.85f;
		ChaosCfg->DampingCoefficient = 0.06f;
		ChaosCfg->LocalDampingCoefficient = 0.14f;
		ChaosCfg->Drag.Low = 0.12f;
		ChaosCfg->Drag.High = 0.12f;
		ChaosCfg->Lift.Low = 0.02f;
		ChaosCfg->Lift.High = 0.02f;
		ChaosCfg->GravityScale = 1.50f;
		ChaosCfg->LinearVelocityScale = FVector(0.22f, 0.22f, 0.22f);
		ChaosCfg->AngularVelocityScale = 0.18f;
		ChaosCfg->FictitiousAngularScale = 0.14f;
		ChaosCfg->bUseBendingElements = true;
		ChaosCfg->EdgeStiffnessWeighted.Low = 0.92f;
		ChaosCfg->EdgeStiffnessWeighted.High = 0.92f;
		ChaosCfg->BendingStiffnessWeighted.Low = 0.28f;
		ChaosCfg->BendingStiffnessWeighted.High = 0.28f;
		ChaosCfg->BucklingRatio = 0.35f;
		ChaosCfg->BucklingStiffnessWeighted.Low = 0.16f;
		ChaosCfg->BucklingStiffnessWeighted.High = 0.16f;
		ChaosCfg->AreaStiffnessWeighted.Low = 0.78f;
		ChaosCfg->AreaStiffnessWeighted.High = 0.78f;
		ChaosCfg->TetherStiffness.Low = 0.95f;
		ChaosCfg->TetherStiffness.High = 0.95f;
		ChaosCfg->AnimDriveStiffness.Low = 0.12f;
		ChaosCfg->AnimDriveStiffness.High = 0.12f;
		ChaosCfg->AnimDriveDamping.Low = 0.35f;
		ChaosCfg->AnimDriveDamping.High = 0.35f;
		ChaosCfg->FrictionCoefficient = 0.25f;
		ChaosCfg->CollisionThickness = 1.0f;
	}

	// Push PointWeightMaps -> PhysicalMeshData BEFORE binding so BindToSkeletalMesh sees all 536 dynamic vertices!
	ClothAsset->ApplyParameterMasks(/*bUpdateFixedVertData=*/false, /*bInvalidateDerivedDataCache=*/true);
	CloakMesh->AddClothingAsset(ClothAsset);

	int32 PreScopeImpMap0 = -1;
	bool bBound = false;
	{
		FScopedSkeletalMeshPostEditChange ScopedPostEdit(CloakMesh);
		bBound = ClothAsset->BindToSkeletalMesh(CloakMesh, 0, 0, 0);
		// Sync UserSectionsData so UE 5.9 USkeletalMesh::Build() preserves the cloth binding on Section 0!
		if (FSkeletalMeshModel* ImpModel = CloakMesh->GetImportedModel())
		{
			if (ImpModel->LODModels.Num() > 0 && ImpModel->LODModels[0].Sections.Num() > 0)
			{
				FSkelMeshSection& Sec0 = ImpModel->LODModels[0].Sections[0];
				PreScopeImpMap0 = (Sec0.ClothMappingDataLODs.Num() > 0) ? Sec0.ClothMappingDataLODs[0].Num() : 0;
				FSkelMeshSourceSectionUserData& UserData = FSkelMeshSourceSectionUserData::GetSourceSectionUserData(
					ImpModel->LODModels[0].UserSectionsData, Sec0);
				UserData.CorrespondClothAssetIndex = 0;
				UserData.ClothingData.AssetGuid = ClothAsset->GetAssetGuid();
				UserData.ClothingData.AssetLodIndex = 0;
				Sec0.CorrespondClothAssetIndex = 0;
				Sec0.ClothingData.AssetGuid = ClothAsset->GetAssetGuid();
				Sec0.ClothingData.AssetLodIndex = 0;
			}
		}
		ClothAsset->ApplyParameterMasks(/*bUpdateFixedVertData=*/true, /*bInvalidateDerivedDataCache=*/true);
	}

	int32 ImpSecs = 0, ImpClothMap0 = 0, RenSecs = 0, RenClothMap0 = 0, RenGuidValid = 0;
	if (FSkeletalMeshModel* ImpModel = CloakMesh->GetImportedModel())
	{
		if (ImpModel->LODModels.Num() > 0)
		{
			ImpSecs = ImpModel->LODModels[0].Sections.Num();
			if (ImpSecs > 0 && ImpModel->LODModels[0].Sections[0].ClothMappingDataLODs.Num() > 0)
			{
				ImpClothMap0 = ImpModel->LODModels[0].Sections[0].ClothMappingDataLODs[0].Num();
			}
		}
	}
	if (const FSkeletalMeshRenderData* RenData = CloakMesh->GetResourceForRendering())
	{
		if (RenData->LODRenderData.Num() > 0)
		{
			RenSecs = RenData->LODRenderData[0].RenderSections.Num();
			if (RenSecs > 0)
			{
				RenGuidValid = RenData->LODRenderData[0].RenderSections[0].ClothingData.IsValid() ? 1 : 0;
				if (RenData->LODRenderData[0].RenderSections[0].ClothMappingDataLODs.Num() > 0)
				{
					RenClothMap0 = RenData->LODRenderData[0].RenderSections[0].ClothMappingDataLODs[0].Num();
				}
			}
		}
	}

	const bool bComputed = CloakMesh->ComputeActiveClothingAssets();
	CloakMesh->SetHasActiveClothingAssets(bComputed);
	CloakMesh->MarkPackageDirty();
	const bool bSaved = UEditorAssetLibrary::SaveLoadedAsset(CloakMesh, false);

	int32 SurvivingDynamicVerts = 0;
	if (const FPointWeightMap* PostMap = ClothAsset->LodData[0].PhysicalMeshData.FindWeightMap(static_cast<uint32>(EWeightMapTargetCommon::MaxDistance)))
	{
		for (float V : PostMap->Values)
		{
			if (V > 0.1f) { ++SurvivingDynamicVerts; }
		}
	}

	UE_LOG(LogTemp, Display, TEXT("CHAOS_CLOTH_BUILD_RESULT: bound=%d saved=%d assets=%d dyn=%d has_active=%d computed=%d pre_map0=%d imp_map0=%d ren_map0=%d ren_guid=%d"),
		bBound ? 1 : 0, bSaved ? 1 : 0, CloakMesh->GetMeshClothingAssets().Num(),
		SurvivingDynamicVerts, CloakMesh->HasActiveClothingAssets() ? 1 : 0, bComputed ? 1 : 0,
		PreScopeImpMap0, ImpClothMap0, RenClothMap0, RenGuidValid);
	return bBound && bSaved && (SurvivingDynamicVerts > 100) && bComputed;
}

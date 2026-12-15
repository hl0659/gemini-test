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
			Item->TryGetBoolField(TEXT("hide_base_head"), Row.bHideBaseHead);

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

	UStaticMesh* BodyMask1PHullSM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Art/Gear/Mutable/ClipHulls/SM_ClipHull_1PBodyMask.SM_ClipHull_1PBodyMask"));
	if (!BodyMask1PHullSM)
	{
		UE_LOG(LogTemp, Error, TEXT("[AshenMutableBuilder] Missing /Game/Art/Gear/Mutable/ClipHulls/SM_ClipHull_1PBodyMask. Run tools/blender/build_mutable_clip_hulls.py and reimport ClipHulls first."));
		return false;
	}

	UStaticMesh* UpperBodyMask1PHullSM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Art/Gear/Mutable/ClipHulls/SM_ClipHull_1PUpperBodyMask.SM_ClipHull_1PUpperBodyMask"));
	if (!UpperBodyMask1PHullSM)
	{
		UE_LOG(LogTemp, Error, TEXT("[AshenMutableBuilder] Missing /Game/Art/Gear/Mutable/ClipHulls/SM_ClipHull_1PUpperBodyMask. Run tools/blender/build_mutable_clip_hulls.py and reimport ClipHulls first."));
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

	// 1b. Second UE 5.9 V2 Component ("Arms1P") for Split-Rig 1P viewmodel arms + sleeves/gauntlets/hands.
	// Uses isolated "_A1P" + "Arms1P_Mask" tags so SM_ClipHull_1PBodyMask clips torso/head/legs off Arms1P ONLY,
	// never touching the canonical full-body "Body" component.
	UEdGraphNode* Arms1PCompNode = SpawnMutableNode(SourceGraph, TEXT("CONodeComponentSkeletalMesh"), -420, -640);
	SetNameProp(Arms1PCompNode, TEXT("ComponentName"), TEXT("Arms1P"));
	SetNameProp(Arms1PCompNode, TEXT("Name"), TEXT("Arms1P"));
	SetObjectOrSoftObjectProp(Arms1PCompNode, TEXT("ReferenceSkeletalMesh"), BaseBodySKM);
	Arms1PCompNode->ReconstructNode();
	if (UEdGraphPin* ArmsNamePin = FindPinByDirAndCategory(Arms1PCompNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_String))
	{
		ArmsNamePin->DefaultValue = TEXT("Arms1P");
	}
	if (UEdGraphPin* ArmsCompOut = FindPinByDirAndCategory(Arms1PCompNode, EGPD_Output, UEdGraphSchema_CustomizableObject::PC_Component))
	{
		if (UEdGraphPin* RootCompIn = FindPinByDirAndCategory(RootObjNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Component))
		{
			ArmsCompOut->MakeLinkTo(RootCompIn);
		}
	}

	UEdGraphNode* Arms1PObjMakeNode = SpawnMutableNode(SourceGraph, TEXT("CONodeSkeletalMeshObjectMake"), -560, -640);
	SetStringProp(Arms1PObjMakeNode, TEXT("SkeletalMeshName"), TEXT("Arms1P"));
	Arms1PObjMakeNode->ReconstructNode();
	if (UEdGraphPin* ArmsObjNamePin = FindPinByDirAndCategory(Arms1PObjMakeNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_String))
	{
		ArmsObjNamePin->DefaultValue = TEXT("Arms1P");
	}
	UEdGraphPin* Arms1PObjSkmIn = FindPinByDirAndCategory(Arms1PObjMakeNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_SkeletalMesh);
	WireSkeletalMeshV2(BaseBodySKM, { TEXT("BaseSkin_A1P"), TEXT("Arms1P_Mask") }, Arms1PObjSkmIn, -720, -640);

	UEdGraphPin* Arms1PObjOut = FindPinByDirAndCategory(Arms1PObjMakeNode, EGPD_Output, UEdGraphSchema_CustomizableObject::PC_SkeletalMesh_Passthrough);
	if (!Arms1PObjOut) Arms1PObjOut = FindFirstPinByDir(Arms1PObjMakeNode, EGPD_Output);
	UEdGraphPin* Arms1PCompSkmIn = FindPinByDirAndCategory(Arms1PCompNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_SkeletalMesh_Passthrough);
	if (!Arms1PCompSkmIn) Arms1PCompSkmIn = FindFirstPinByDir(Arms1PCompNode, EGPD_Input, TEXT("Skeletal Mesh"));
	if (Arms1PObjOut && Arms1PCompSkmIn)
	{
		Arms1PObjOut->MakeLinkTo(Arms1PCompSkmIn);
	}

	// Always-active ClipWithMesh on RootObjNode: strips head/neck/collar/torso/pelvis/legs off EVERY "Arms1P_Mask"-tagged section.
	UEdGraphNode* BodyMaskSmNode = SpawnMutableNode(SourceGraph, TEXT("CustomizableObjectNodeStaticMesh"), -1080, -860);
	UEdGraphNode* BodyMaskClipMod = SpawnMutableNode(SourceGraph, TEXT("CustomizableObjectNodeModifierClipWithMesh"), -720, -860);
	UEdGraphPin* RootModIn = FindPinByDirAndCategory(RootObjNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Modifier);
	if (!BodyMaskSmNode || !BodyMaskClipMod || !RootModIn)
	{
		UE_LOG(LogTemp, Error, TEXT("[AshenMutableBuilder] Failed to wire RootObjNode Arms1P_Mask ClipWithMesh (sm=%d mod=%d pin=%d)."),
			BodyMaskSmNode ? 1 : 0, BodyMaskClipMod ? 1 : 0, RootModIn ? 1 : 0);
		return false;
	}
	SetObjectOrSoftObjectProp(BodyMaskSmNode, TEXT("StaticMesh"), BodyMask1PHullSM);
	BodyMaskSmNode->ReconstructNode();
	SetStringArrayProp(BodyMaskClipMod, TEXT("RequiredTags"), { TEXT("Arms1P_Mask") });
	BodyMaskClipMod->ReconstructNode();
	UEdGraphPin* BodyMaskSmOut = FindPinByDirAndCategory(BodyMaskSmNode, EGPD_Output, UEdGraphSchema_CustomizableObject::PC_Mesh);
	if (!BodyMaskSmOut) BodyMaskSmOut = FindFirstPinByDir(BodyMaskSmNode, EGPD_Output);
	UEdGraphPin* BodyMaskModMeshIn = FindPinByDirAndCategory(BodyMaskClipMod, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Mesh);
	if (BodyMaskSmOut && BodyMaskModMeshIn)
	{
		BodyMaskSmOut->MakeLinkTo(BodyMaskModMeshIn);
	}
	if (UEdGraphPin* BodyMaskModOut = FindFirstPinByDir(BodyMaskClipMod, EGPD_Output))
	{
		BodyMaskModOut->MakeLinkTo(RootModIn);
	}

	// 1c. Third UE 5.9 V2 Component ("Body1P") for Split-Rig local-1P look-down torso/belt/legs/boots.
	// Uses isolated "_B1P" + "Body1P_Mask" tags so SM_ClipHull_1PUpperBodyMask cleanly clips head/neck/
	// throat-notch/raised-collar/clavicles/shoulders/arms off Body1P ONLY, leaving canonical full-body "Body"
	// untouched (restoring full armed shadows and removing HideBoneByName shoulder spikes).
	UEdGraphNode* Body1PCompNode = SpawnMutableNode(SourceGraph, TEXT("CONodeComponentSkeletalMesh"), -420, -1120);
	SetNameProp(Body1PCompNode, TEXT("ComponentName"), TEXT("Body1P"));
	SetNameProp(Body1PCompNode, TEXT("Name"), TEXT("Body1P"));
	SetObjectOrSoftObjectProp(Body1PCompNode, TEXT("ReferenceSkeletalMesh"), BaseBodySKM);
	Body1PCompNode->ReconstructNode();
	if (UEdGraphPin* Body1PNamePin = FindPinByDirAndCategory(Body1PCompNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_String))
	{
		Body1PNamePin->DefaultValue = TEXT("Body1P");
	}
	if (UEdGraphPin* Body1PCompOut = FindPinByDirAndCategory(Body1PCompNode, EGPD_Output, UEdGraphSchema_CustomizableObject::PC_Component))
	{
		if (UEdGraphPin* RootCompIn = FindPinByDirAndCategory(RootObjNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Component))
		{
			Body1PCompOut->MakeLinkTo(RootCompIn);
		}
	}

	UEdGraphNode* Body1PObjMakeNode = SpawnMutableNode(SourceGraph, TEXT("CONodeSkeletalMeshObjectMake"), -560, -1120);
	SetStringProp(Body1PObjMakeNode, TEXT("SkeletalMeshName"), TEXT("Body1P"));
	Body1PObjMakeNode->ReconstructNode();
	if (UEdGraphPin* Body1PObjNamePin = FindPinByDirAndCategory(Body1PObjMakeNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_String))
	{
		Body1PObjNamePin->DefaultValue = TEXT("Body1P");
	}
	UEdGraphPin* Body1PObjSkmIn = FindPinByDirAndCategory(Body1PObjMakeNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_SkeletalMesh);
	WireSkeletalMeshV2(BaseBodySKM, { TEXT("BaseSkin_B1P"), TEXT("Body1P_Mask") }, Body1PObjSkmIn, -720, -1120);

	UEdGraphPin* Body1PObjOut = FindPinByDirAndCategory(Body1PObjMakeNode, EGPD_Output, UEdGraphSchema_CustomizableObject::PC_SkeletalMesh_Passthrough);
	if (!Body1PObjOut) Body1PObjOut = FindFirstPinByDir(Body1PObjMakeNode, EGPD_Output);
	UEdGraphPin* Body1PCompSkmIn = FindPinByDirAndCategory(Body1PCompNode, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_SkeletalMesh_Passthrough);
	if (!Body1PCompSkmIn) Body1PCompSkmIn = FindFirstPinByDir(Body1PCompNode, EGPD_Input, TEXT("Skeletal Mesh"));
	if (Body1PObjOut && Body1PCompSkmIn)
	{
		Body1PObjOut->MakeLinkTo(Body1PCompSkmIn);
	}

	// Always-active ClipWithMesh on RootObjNode: strips upper chest/collar/head/neck/arms off EVERY "Body1P_Mask"-tagged section.
	UEdGraphNode* UpperMaskSmNode = SpawnMutableNode(SourceGraph, TEXT("CustomizableObjectNodeStaticMesh"), -1080, -1340);
	UEdGraphNode* UpperMaskClipMod = SpawnMutableNode(SourceGraph, TEXT("CustomizableObjectNodeModifierClipWithMesh"), -720, -1340);
	if (!UpperMaskSmNode || !UpperMaskClipMod || !RootModIn)
	{
		UE_LOG(LogTemp, Error, TEXT("[AshenMutableBuilder] Failed to wire RootObjNode Body1P_Mask ClipWithMesh (sm=%d mod=%d pin=%d)."),
			UpperMaskSmNode ? 1 : 0, UpperMaskClipMod ? 1 : 0, RootModIn ? 1 : 0);
		return false;
	}
	SetObjectOrSoftObjectProp(UpperMaskSmNode, TEXT("StaticMesh"), UpperBodyMask1PHullSM);
	UpperMaskSmNode->ReconstructNode();
	SetStringArrayProp(UpperMaskClipMod, TEXT("RequiredTags"), { TEXT("Body1P_Mask") });
	UpperMaskClipMod->ReconstructNode();
	UEdGraphPin* UpperMaskSmOut = FindPinByDirAndCategory(UpperMaskSmNode, EGPD_Output, UEdGraphSchema_CustomizableObject::PC_Mesh);
	if (!UpperMaskSmOut) UpperMaskSmOut = FindFirstPinByDir(UpperMaskSmNode, EGPD_Output);
	UEdGraphPin* UpperMaskModMeshIn = FindPinByDirAndCategory(UpperMaskClipMod, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Mesh);
	if (UpperMaskSmOut && UpperMaskModMeshIn)
	{
		UpperMaskSmOut->MakeLinkTo(UpperMaskModMeshIn);
	}
	if (UEdGraphPin* UpperMaskModOut = FindFirstPinByDir(UpperMaskClipMod, EGPD_Output))
	{
		UpperMaskModOut->MakeLinkTo(RootModIn);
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
				UEdGraphPin* SharedClipSmOut = nullptr;
				if (Opt.ClipTargetTags.Num() > 0 && Opt.ClipHullSM)
				{
					UEdGraphNode* ClipSmNode = SpawnMutableNode(SourceGraph, TEXT("CustomizableObjectNodeStaticMesh"), -1420, OptY + 130);
					if (ClipSmNode)
					{
						SetObjectOrSoftObjectProp(ClipSmNode, TEXT("StaticMesh"), Opt.ClipHullSM);
						ClipSmNode->ReconstructNode();
						SharedClipSmOut = FindPinByDirAndCategory(ClipSmNode, EGPD_Output, UEdGraphSchema_CustomizableObject::PC_Mesh);
						if (!SharedClipSmOut) SharedClipSmOut = FindFirstPinByDir(ClipSmNode, EGPD_Output);

						int32 TagIdx = 0;
						for (const FString& Tag : Opt.ClipTargetTags)
						{
							UEdGraphNode* ClipMod = SpawnMutableNode(SourceGraph, TEXT("CustomizableObjectNodeModifierClipWithMesh"), -1080, OptY + 130 + TagIdx * 90);
							if (ClipMod)
							{
								SetStringArrayProp(ClipMod, TEXT("RequiredTags"), { Tag });
								ClipMod->ReconstructNode();

								UEdGraphPin* ClipMeshIn = FindPinByDirAndCategory(ClipMod, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Mesh);
								if (SharedClipSmOut && ClipMeshIn)
								{
									SharedClipSmOut->MakeLinkTo(ClipMeshIn);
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

				// Mirror arm-visible groups (Chest, Hands, Shoulders) into the "Arms1P" component with isolated "_A1P" tags
				// + "Arms1P_Mask" (so SM_ClipHull_1PBodyMask strips torso/collar/skirt while sleeves & gauntlets stay intact
				// and gear-vs-skin / glove-vs-sleeve ClipWithMesh modifiers remain 100% isolated from "Body").
				const bool bIncludeInArms1P = (GroupName == TEXT("Chest") || GroupName == TEXT("Hands") || GroupName == TEXT("Shoulders"));
				if (bIncludeInArms1P)
				{
					UEdGraphNode* MergeModA1P = SpawnMutableNode(SourceGraph, TEXT("CONodeModifierMutableSkeletalMeshMerge"), -1080, OptY + 60);
					if (MergeModA1P)
					{
						SetNameProp(MergeModA1P, TEXT("ParentSkeletalMeshName"), TEXT("Arms1P"));
						MergeModA1P->ReconstructNode();
						if (UEdGraphPin* ParentNamePinA1P = FindPinByDirAndCategory(MergeModA1P, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_String))
						{
							ParentNamePinA1P->DefaultValue = TEXT("Arms1P");
						}
						if (UEdGraphPin* MergeOutA1P = FindFirstPinByDir(MergeModA1P, EGPD_Output))
						{
							UEdGraphPin* ChildTargetInA1P = FindPinByDirAndCategory(ChildObj, EGPD_Input, MergeOutA1P->PinType.PinCategory);
							if (!ChildTargetInA1P)
							{
								ChildTargetInA1P = FindPinByDirAndCategory(ChildObj, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Modifier);
							}
							if (ChildTargetInA1P)
							{
								MergeOutA1P->MakeLinkTo(ChildTargetInA1P);
							}
						}

						TArray<FString> Arms1POwnTags;
						Arms1POwnTags.Add(TEXT("Arms1P_Mask"));
						for (const FString& OwnTag : Opt.OwnTags)
						{
							Arms1POwnTags.Add(OwnTag + TEXT("_A1P"));
						}
						UEdGraphPin* MergeSkmInA1P = FindPinByDirAndCategory(MergeModA1P, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_SkeletalMesh);
						WireSkeletalMeshV2(Opt.Mesh, Arms1POwnTags, MergeSkmInA1P, -1820, OptY + 60);

						if (SharedClipSmOut && Opt.ClipTargetTags.Num() > 0)
						{
							int32 A1PTagIdx = 0;
							for (const FString& Tag : Opt.ClipTargetTags)
							{
								if (Tag == TEXT("LowerLegs"))
								{
									continue; // LowerLegs doesn't exist on Arms1P
								}
								UEdGraphNode* ClipModA1P = SpawnMutableNode(SourceGraph, TEXT("CustomizableObjectNodeModifierClipWithMesh"), -1420, OptY + 230 + A1PTagIdx * 90);
								if (ClipModA1P)
								{
									SetStringArrayProp(ClipModA1P, TEXT("RequiredTags"), { Tag + TEXT("_A1P") });
									ClipModA1P->ReconstructNode();
									UEdGraphPin* ClipMeshInA1P = FindPinByDirAndCategory(ClipModA1P, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Mesh);
									if (ClipMeshInA1P)
									{
										SharedClipSmOut->MakeLinkTo(ClipMeshInA1P);
									}
									if (UEdGraphPin* ModOutA1P = FindFirstPinByDir(ClipModA1P, EGPD_Output))
									{
										if (UEdGraphPin* ChildModInA1P = FindPinByDirAndCategory(ChildObj, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Modifier))
										{
											ModOutA1P->MakeLinkTo(ChildModInA1P);
										}
									}
								}
								++A1PTagIdx;
							}
						}
					}
				}

				// Mirror look-down body groups (Chest, Legs, Feet, Waist) into the "Body1P" component with isolated "_B1P" tags
				// + "Body1P_Mask" (so SM_ClipHull_1PUpperBodyMask strips upper collar/neck/shoulders/arms cleanly while preserving
				// Gambeson torso/skirt, Belt, Trousers, Boots, and full gear-vs-skin/boots-vs-trousers culling).
				const bool bIncludeInBody1P = (GroupName == TEXT("Chest") || GroupName == TEXT("Legs") || GroupName == TEXT("Feet") || GroupName == TEXT("Waist"));
				if (bIncludeInBody1P)
				{
					UEdGraphNode* MergeModB1P = SpawnMutableNode(SourceGraph, TEXT("CONodeModifierMutableSkeletalMeshMerge"), -1080, OptY + 120);
					if (MergeModB1P)
					{
						SetNameProp(MergeModB1P, TEXT("ParentSkeletalMeshName"), TEXT("Body1P"));
						MergeModB1P->ReconstructNode();
						if (UEdGraphPin* ParentNamePinB1P = FindPinByDirAndCategory(MergeModB1P, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_String))
						{
							ParentNamePinB1P->DefaultValue = TEXT("Body1P");
						}
						if (UEdGraphPin* MergeOutB1P = FindFirstPinByDir(MergeModB1P, EGPD_Output))
						{
							UEdGraphPin* ChildTargetInB1P = FindPinByDirAndCategory(ChildObj, EGPD_Input, MergeOutB1P->PinType.PinCategory);
							if (!ChildTargetInB1P)
							{
								ChildTargetInB1P = FindPinByDirAndCategory(ChildObj, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Modifier);
							}
							if (ChildTargetInB1P)
							{
								MergeOutB1P->MakeLinkTo(ChildTargetInB1P);
							}
						}

						TArray<FString> Body1POwnTags;
						Body1POwnTags.Add(TEXT("Body1P_Mask"));
						for (const FString& OwnTag : Opt.OwnTags)
						{
							Body1POwnTags.Add(OwnTag + TEXT("_B1P"));
						}
						UEdGraphPin* MergeSkmInB1P = FindPinByDirAndCategory(MergeModB1P, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_SkeletalMesh);
						WireSkeletalMeshV2(Opt.Mesh, Body1POwnTags, MergeSkmInB1P, -2520, OptY + 120);

						if (SharedClipSmOut && Opt.ClipTargetTags.Num() > 0)
						{
							int32 B1PTagIdx = 0;
							for (const FString& Tag : Opt.ClipTargetTags)
							{
								UEdGraphNode* ClipModB1P = SpawnMutableNode(SourceGraph, TEXT("CustomizableObjectNodeModifierClipWithMesh"), -1780, OptY + 230 + B1PTagIdx * 90);
								if (ClipModB1P)
								{
									SetStringArrayProp(ClipModB1P, TEXT("RequiredTags"), { Tag + TEXT("_B1P") });
									ClipModB1P->ReconstructNode();
									UEdGraphPin* ClipMeshInB1P = FindPinByDirAndCategory(ClipModB1P, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Mesh);
									if (ClipMeshInB1P)
									{
										SharedClipSmOut->MakeLinkTo(ClipMeshInB1P);
									}
									if (UEdGraphPin* ModOutB1P = FindFirstPinByDir(ClipModB1P, EGPD_Output))
									{
										if (UEdGraphPin* ChildModInB1P = FindPinByDirAndCategory(ChildObj, EGPD_Input, UEdGraphSchema_CustomizableObject::PC_Modifier))
										{
											ModOutB1P->MakeLinkTo(ChildModInB1P);
										}
									}
								}
								++B1PTagIdx;
							}
						}
					}
				}
			}
			OptY += 380;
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
			UE_LOG(LogTemp, Warning, TEXT("[AshenMutableBuilder] Skipping DT row '%s' â€” missing EquippedMesh %s"),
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
	UE_LOG(LogTemp, Error, TEXT("[AshenMutableBuilder] AttachChaosClothToCloak: No canonical cloak mesh exists yet (ROG cloak purged; hero cloak deferred to Phase 2D)."));
	return false;
}

// Copyright Ashen Spire. All Rights Reserved.

#include "AshenPillar2AssetBuilder.h"
#include "Containers/Ticker.h"
#include "Tickable.h"
#include "EngineUtils.h"
#include "NiagaraComponent.h"

#include "AssetCompilingManager.h"
#include "RenderingThread.h"
#include "ShaderCompiler.h"
#include "PhysicsAssetUtils.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "Animation/AnimSequence.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Animation/Skeleton.h"
#include "EditorAssetLibrary.h"
#include "Interfaces/MetasoundFrontendSourceInterface.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAbs.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionAppendVector.h"
#include "Materials/MaterialExpressionClamp.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant2Vector.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionDotProduct.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionOneMinus.h"
#include "Materials/MaterialExpressionParticleColor.h"
#include "Materials/MaterialExpressionPower.h"
#include "Materials/MaterialExpressionSine.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTime.h"
#include "MetasoundFrontendDocument.h"
#include "MetasoundFrontendDocumentBuilder.h"
#include "MetasoundFrontendRegistries.h"
#include "MetasoundFrontendSearchEngine.h"
#include "MetasoundSource.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "NiagaraEditorUtilities.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraParameterStore.h"
#include "NiagaraScript.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemFactoryNew.h"
#include "NiagaraTypes.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"
#include "UObject/Package.h"

DEFINE_LOG_CATEGORY_STATIC(LogAshenPillar2Builder, Log, All);

namespace AshenPillar2BuilderInternal
{

static UMaterial* CreateOrRebuildParticleMaterial(
	const FString& PackagePath,
	const FString& AssetName,
	EBlendMode BlendMode,
	float FalloffPower,
	float EmissiveBoost)
{
	const FString FullPkg = PackagePath + TEXT("/") + AssetName;
	if (UEditorAssetLibrary::DoesAssetExist(FullPkg))
	{
		UEditorAssetLibrary::DeleteAsset(FullPkg);
	}

	UPackage* Pkg = CreatePackage(*FullPkg);
	if (!Pkg)
	{
		return nullptr;
	}

	UMaterial* Mat = NewObject<UMaterial>(Pkg, FName(*AssetName), RF_Public | RF_Standalone | RF_Transactional);
	if (!Mat)
	{
		return nullptr;
	}

	Mat->PreEditChange(nullptr);
	Mat->BlendMode = BlendMode;
	Mat->SetShadingModel(MSM_Unlit);
	bool bNeedsRecompile = false;
	Mat->SetMaterialUsage(bNeedsRecompile, MATUSAGE_NiagaraSprites);
	Mat->SetMaterialUsage(bNeedsRecompile, MATUSAGE_ParticleSprites);
	Mat->TwoSided = true;

	auto AddExpr = [Mat](auto* Expr, int32 X, int32 Y)
	{
		Expr->MaterialExpressionEditorX = X;
		Expr->MaterialExpressionEditorY = Y;
		Mat->GetExpressionCollection().AddExpression(Expr);
		return Expr;
	};

	// Soft radial falloff: pow(clamp(1 - dot(uv - 0.5, uv - 0.5) * 4, 0, 1), FalloffPower)
	auto* UV = AddExpr(NewObject<UMaterialExpressionTextureCoordinate>(Mat), -900, 0);
	auto* Half = AddExpr(NewObject<UMaterialExpressionConstant2Vector>(Mat), -900, 140);
	Half->R = 0.5f;
	Half->G = 0.5f;

	auto* Sub = AddExpr(NewObject<UMaterialExpressionSubtract>(Mat), -720, 40);
	Sub->A.Connect(0, UV);
	Sub->B.Connect(0, Half);

	auto* Dot = AddExpr(NewObject<UMaterialExpressionDotProduct>(Mat), -560, 40);
	Dot->A.Connect(0, Sub);
	Dot->B.Connect(0, Sub);

	auto* Four = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -560, 180);
	Four->R = 4.0f;

	auto* Mul4 = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), -400, 40);
	Mul4->A.Connect(0, Dot);
	Mul4->B.Connect(0, Four);

	auto* OneMinus = AddExpr(NewObject<UMaterialExpressionOneMinus>(Mat), -260, 40);
	OneMinus->Input.Connect(0, Mul4);

	auto* Clamp01 = AddExpr(NewObject<UMaterialExpressionClamp>(Mat), -120, 40);
	Clamp01->Input.Connect(0, OneMinus);
	Clamp01->MinDefault = 0.0f;
	Clamp01->MaxDefault = 1.0f;

	auto* ExpConst = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -120, 180);
	ExpConst->R = FalloffPower;

	auto* PowFalloff = AddExpr(NewObject<UMaterialExpressionPower>(Mat), 40, 40);
	PowFalloff->Base.Connect(0, Clamp01);
	PowFalloff->Exponent.Connect(0, ExpConst);

	// ParticleColor RGB * EmissiveBoost * RadialFalloff -> EmissiveColor
	auto* PColor = AddExpr(NewObject<UMaterialExpressionParticleColor>(Mat), -120, -200);
	auto* BoostConst = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -120, -320);
	BoostConst->R = EmissiveBoost;

	auto* ColorBoost = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), 80, -220);
	ColorBoost->A.Connect(0, PColor); // Output 0 = RGB
	ColorBoost->B.Connect(0, BoostConst);

	auto* FinalEmissive = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), 240, -140);
	FinalEmissive->A.Connect(0, ColorBoost);
	FinalEmissive->B.Connect(0, PowFalloff);

	// ParticleColor Alpha (Output 4) * RadialFalloff -> Opacity
	auto* FinalOpacity = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), 240, 80);
	FinalOpacity->A.Connect(4, PColor);
	FinalOpacity->B.Connect(0, PowFalloff);

	UMaterialEditorOnlyData* EditorData = Mat->GetEditorOnlyData();
	if (EditorData)
	{
		EditorData->EmissiveColor.Connect(0, FinalEmissive);
		EditorData->Opacity.Connect(0, FinalOpacity);
	}

	Mat->PostEditChange();
	Mat->MarkPackageDirty();
	FAssetRegistryModule::AssetCreated(Mat);
	UEditorAssetLibrary::SaveLoadedAsset(Mat, false);
	UE_LOG(LogAshenPillar2Builder, Display, TEXT("[VFX-MAT] Built %s"), *FullPkg);
	return Mat;
}

/**
 * Builds a procedural pointed teardrop flame-tongue additive material with animated horizontal
 * flicker and a hot yellow-gold core fading into rich deep orange-red edges (ZERO blurry orbs!).
 */
static UMaterial* CreateOrRebuildFlameTongueMaterial(const FString& PackagePath, const FString& AssetName)
{
	const FString FullPkg = PackagePath + TEXT("/") + AssetName;
	if (UEditorAssetLibrary::DoesAssetExist(FullPkg))
	{
		UEditorAssetLibrary::DeleteAsset(FullPkg);
	}
	UPackage* Pkg = CreatePackage(*FullPkg);
	if (!Pkg) { return nullptr; }
	UMaterial* Mat = NewObject<UMaterial>(Pkg, FName(*AssetName), RF_Public | RF_Standalone | RF_Transactional);
	if (!Mat) { return nullptr; }

	Mat->PreEditChange(nullptr);
	Mat->BlendMode = BLEND_Additive;
	Mat->SetShadingModel(MSM_Unlit);
	bool bNeedsRecompile = false;
	Mat->SetMaterialUsage(bNeedsRecompile, MATUSAGE_NiagaraSprites);
	Mat->SetMaterialUsage(bNeedsRecompile, MATUSAGE_ParticleSprites);
	Mat->TwoSided = true;

	auto AddExpr = [Mat](auto* Expr, int32 X, int32 Y)
	{
		Expr->MaterialExpressionEditorX = X;
		Expr->MaterialExpressionEditorY = Y;
		Mat->GetExpressionCollection().AddExpression(Expr);
		return Expr;
	};

	auto* UV = AddExpr(NewObject<UMaterialExpressionTextureCoordinate>(Mat), -1200, 0);
	auto* MaskU = AddExpr(NewObject<UMaterialExpressionComponentMask>(Mat), -1020, -80);
	MaskU->R = 1; MaskU->G = 0; MaskU->B = 0; MaskU->A = 0;
	MaskU->Input.Connect(0, UV);
	auto* MaskV = AddExpr(NewObject<UMaterialExpressionComponentMask>(Mat), -1020, 80);
	MaskV->R = 0; MaskV->G = 1; MaskV->B = 0; MaskV->A = 0;
	MaskV->Input.Connect(0, UV);

	// Subtle animated sway: sin(Time * 9.0 + V * 6.0) * 0.08 * (1 - V)
	auto* TimeNode = AddExpr(NewObject<UMaterialExpressionTime>(Mat), -1200, 260);
	auto* TimeFreq = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -1200, 340); TimeFreq->R = 8.5f;
	auto* TimeMul = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), -1020, 280);
	TimeMul->A.Connect(0, TimeNode); TimeMul->B.Connect(0, TimeFreq);

	auto* VFreq = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -1020, 380); VFreq->R = 5.5f;
	auto* VMul = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), -860, 320);
	VMul->A.Connect(0, MaskV); VMul->B.Connect(0, VFreq);

	auto* PhaseAdd = AddExpr(NewObject<UMaterialExpressionAdd>(Mat), -720, 280);
	PhaseAdd->A.Connect(0, TimeMul); PhaseAdd->B.Connect(0, VMul);

	auto* SwaySin = AddExpr(NewObject<UMaterialExpressionSine>(Mat), -580, 280);
	SwaySin->Input.Connect(0, PhaseAdd);

	auto* SwayAmp = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -580, 380); SwayAmp->R = 0.075f;
	auto* SwayOff = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), -440, 280);
	SwayOff->A.Connect(0, SwaySin); SwayOff->B.Connect(0, SwayAmp);

	// Centered X: (U - 0.5 + SwayOff) * (1.25 + 2.2 * (1 - V))  -> pinches narrow at top (V=0), wide rounded base (V=0.75)
	auto* HalfC = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -860, -140); HalfC->R = 0.5f;
	auto* UCentered = AddExpr(NewObject<UMaterialExpressionSubtract>(Mat), -700, -100);
	UCentered->A.Connect(0, MaskU); UCentered->B.Connect(0, HalfC);

	auto* USwayed = AddExpr(NewObject<UMaterialExpressionAdd>(Mat), -540, -100);
	USwayed->A.Connect(0, UCentered); USwayed->B.Connect(0, SwayOff);

	auto* OneMinusV = AddExpr(NewObject<UMaterialExpressionOneMinus>(Mat), -840, 120);
	OneMinusV->Input.Connect(0, MaskV);

	auto* TaperSlope = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -840, 200); TaperSlope->R = 2.4f;
	auto* TaperMul = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), -680, 140);
	TaperMul->A.Connect(0, OneMinusV); TaperMul->B.Connect(0, TaperSlope);

	auto* BaseWidth = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -680, 220); BaseWidth->R = 1.35f;
	auto* WidthScale = AddExpr(NewObject<UMaterialExpressionAdd>(Mat), -520, 160);
	WidthScale->A.Connect(0, TaperMul); WidthScale->B.Connect(0, BaseWidth);

	auto* ShapedX = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), -360, -40);
	ShapedX->A.Connect(0, USwayed); ShapedX->B.Connect(0, WidthScale);

	// Vertical teardrop offset: (V - 0.62) * 2.15
	auto* VCenter = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -700, 20); VCenter->R = 0.62f;
	auto* VSub = AddExpr(NewObject<UMaterialExpressionSubtract>(Mat), -540, 20);
	VSub->A.Connect(0, MaskV); VSub->B.Connect(0, VCenter);
	auto* VScale = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -540, 80); VScale->R = 2.15f;
	auto* ShapedY = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), -360, 60);
	ShapedY->A.Connect(0, VSub); ShapedY->B.Connect(0, VScale);

	// Flame mask: clamp(1 - (ShapedX^2 + ShapedY^2), 0, 1)^1.6
	auto* X2 = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), -220, -40);
	X2->A.Connect(0, ShapedX); X2->B.Connect(0, ShapedX);
	auto* Y2 = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), -220, 60);
	Y2->A.Connect(0, ShapedY); Y2->B.Connect(0, ShapedY);

	auto* R2 = AddExpr(NewObject<UMaterialExpressionAdd>(Mat), -100, 10);
	R2->A.Connect(0, X2); R2->B.Connect(0, Y2);

	auto* OneMinusR2 = AddExpr(NewObject<UMaterialExpressionOneMinus>(Mat), 20, 10);
	OneMinusR2->Input.Connect(0, R2);

	auto* FlameClamp = AddExpr(NewObject<UMaterialExpressionClamp>(Mat), 140, 10);
	FlameClamp->Input.Connect(0, OneMinusR2); FlameClamp->MinDefault = 0.0f; FlameClamp->MaxDefault = 1.0f;

	auto* FlameExp = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), 140, 120); FlameExp->R = 1.45f;
	auto* FlameMask = AddExpr(NewObject<UMaterialExpressionPower>(Mat), 280, 10);
	FlameMask->Base.Connect(0, FlameClamp); FlameMask->Exponent.Connect(0, FlameExp);

	// Hot inner yellow-gold core -> deep fiery orange outer tongue
	auto* CoreExp = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), 280, 120); CoreExp->R = 2.8f;
	auto* CoreMask = AddExpr(NewObject<UMaterialExpressionPower>(Mat), 420, 40);
	CoreMask->Base.Connect(0, FlameClamp); CoreMask->Exponent.Connect(0, CoreExp);

	auto* EdgeCol = AddExpr(NewObject<UMaterialExpressionConstant3Vector>(Mat), 280, -240);
	EdgeCol->Constant = FLinearColor(1.0f, 0.22f, 0.02f, 1.0f);
	auto* CoreCol = AddExpr(NewObject<UMaterialExpressionConstant3Vector>(Mat), 280, -140);
	CoreCol->Constant = FLinearColor(1.4f, 0.92f, 0.35f, 1.0f);

	auto* FlameGradient = AddExpr(NewObject<UMaterialExpressionLinearInterpolate>(Mat), 560, -160);
	FlameGradient->A.Connect(0, EdgeCol);
	FlameGradient->B.Connect(0, CoreCol);
	FlameGradient->Alpha.Connect(0, CoreMask);

	auto* PColor = AddExpr(NewObject<UMaterialExpressionParticleColor>(Mat), 420, -320);
	auto* ModColor = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), 720, -200);
	ModColor->A.Connect(0, PColor); ModColor->B.Connect(0, FlameGradient);

	auto* FinalEmissive = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), 880, -140);
	FinalEmissive->A.Connect(0, ModColor); FinalEmissive->B.Connect(0, FlameMask);

	auto* FinalOpacity = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), 880, 40);
	FinalOpacity->A.Connect(4, PColor); FinalOpacity->B.Connect(0, FlameMask);

	if (UMaterialEditorOnlyData* EditorData = Mat->GetEditorOnlyData())
	{
		EditorData->EmissiveColor.Connect(0, FinalEmissive);
		EditorData->Opacity.Connect(0, FinalOpacity);
	}

	Mat->PostEditChange();
	Mat->MarkPackageDirty();
	FAssetRegistryModule::AssetCreated(Mat);
	UEditorAssetLibrary::SaveLoadedAsset(Mat, false);
	UE_LOG(LogAshenPillar2Builder, Display, TEXT("[VFX-MAT] Built FlameTongue %s"), *FullPkg);
	return Mat;
}

/** Razor-thin incandescent steel spark needle: white-hot centerline core tapering smoothly to molten orange-gold tips (zero chunky pill bars). */
static UMaterial* CreateSparkNeedleMaterial(const FString& PackagePath, const FString& AssetName)
{
	const FString FullPkg = PackagePath + TEXT("/") + AssetName;
	if (UEditorAssetLibrary::DoesAssetExist(FullPkg))
	{
		UEditorAssetLibrary::DeleteAsset(FullPkg);
	}
	UPackage* Pkg = CreatePackage(*FullPkg);
	if (!Pkg) { return nullptr; }
	UMaterial* Mat = NewObject<UMaterial>(Pkg, FName(*AssetName), RF_Public | RF_Standalone | RF_Transactional);
	if (!Mat) { return nullptr; }

	Mat->PreEditChange(nullptr);
	Mat->BlendMode = BLEND_Additive;
	Mat->SetShadingModel(MSM_Unlit);
	bool bNeedsRecompile = false;
	Mat->SetMaterialUsage(bNeedsRecompile, MATUSAGE_NiagaraSprites);
	Mat->SetMaterialUsage(bNeedsRecompile, MATUSAGE_ParticleSprites);
	Mat->TwoSided = true;

	auto AddExpr = [Mat](auto* Expr, int32 X, int32 Y)
	{
		Expr->MaterialExpressionEditorX = X;
		Expr->MaterialExpressionEditorY = Y;
		Mat->GetExpressionCollection().AddExpression(Expr);
		return Expr;
	};

	auto* UV = AddExpr(NewObject<UMaterialExpressionTextureCoordinate>(Mat), -1200, 0);
	auto* MaskU = AddExpr(NewObject<UMaterialExpressionComponentMask>(Mat), -1020, -80);
	MaskU->R = 1; MaskU->G = 0; MaskU->B = 0; MaskU->A = 0; MaskU->Input.Connect(0, UV);
	auto* MaskV = AddExpr(NewObject<UMaterialExpressionComponentMask>(Mat), -1020, 80);
	MaskV->R = 0; MaskV->G = 1; MaskV->B = 0; MaskV->A = 0; MaskV->Input.Connect(0, UV);

	auto* HalfC = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -1020, 200); HalfC->R = 0.5f;
	auto* TwoC  = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -860, 200);  TwoC->R = 2.0f;

	auto* SubU = AddExpr(NewObject<UMaterialExpressionSubtract>(Mat), -860, -80); SubU->A.Connect(0, MaskU); SubU->B.Connect(0, HalfC);
	auto* AbsU = AddExpr(NewObject<UMaterialExpressionAbs>(Mat), -720, -80);      AbsU->Input.Connect(0, SubU);
	auto* Dx   = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), -580, -80); Dx->A.Connect(0, AbsU); Dx->B.Connect(0, TwoC);

	auto* SubV = AddExpr(NewObject<UMaterialExpressionSubtract>(Mat), -860, 80);  SubV->A.Connect(0, MaskV); SubV->B.Connect(0, HalfC);
	auto* AbsV = AddExpr(NewObject<UMaterialExpressionAbs>(Mat), -720, 80);       AbsV->Input.Connect(0, SubV);
	auto* Dy   = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), -580, 80);  Dy->A.Connect(0, AbsV); Dy->B.Connect(0, TwoC);

	auto* InvX = AddExpr(NewObject<UMaterialExpressionOneMinus>(Mat), -440, -80); InvX->Input.Connect(0, Dx);
	auto* ClX  = AddExpr(NewObject<UMaterialExpressionClamp>(Mat), -300, -80);    ClX->Input.Connect(0, InvX); ClX->MinDefault = 0.f; ClX->MaxDefault = 1.f;
	auto* ExpX = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -300, -160); ExpX->R = 3.2f;
	auto* PowX = AddExpr(NewObject<UMaterialExpressionPower>(Mat), -140, -80);    PowX->Base.Connect(0, ClX); PowX->Exponent.Connect(0, ExpX);

	auto* InvY = AddExpr(NewObject<UMaterialExpressionOneMinus>(Mat), -440, 80);  InvY->Input.Connect(0, Dy);
	auto* ClY  = AddExpr(NewObject<UMaterialExpressionClamp>(Mat), -300, 80);     ClY->Input.Connect(0, InvY); ClY->MinDefault = 0.f; ClY->MaxDefault = 1.f;
	auto* ExpY = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -300, 160); ExpY->R = 1.35f;
	auto* PowY = AddExpr(NewObject<UMaterialExpressionPower>(Mat), -140, 80);     PowY->Base.Connect(0, ClY); PowY->Exponent.Connect(0, ExpY);

	auto* Mask = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), 20, 0);     Mask->A.Connect(0, PowX); Mask->B.Connect(0, PowY);

	auto* HotExp = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), 20, 120); HotExp->R = 2.2f;
	auto* HotMsk = AddExpr(NewObject<UMaterialExpressionPower>(Mat), 180, 60);    HotMsk->Base.Connect(0, Mask); HotMsk->Exponent.Connect(0, HotExp);

	auto* PColor = AddExpr(NewObject<UMaterialExpressionParticleColor>(Mat), 180, -220);
	auto* HotTint = AddExpr(NewObject<UMaterialExpressionConstant3Vector>(Mat), 180, -100);
	HotTint->Constant = FLinearColor(16.0f, 11.5f, 5.2f, 1.0f);

	auto* GradCol = AddExpr(NewObject<UMaterialExpressionLinearInterpolate>(Mat), 380, -140);
	GradCol->A.Connect(0, PColor); GradCol->B.Connect(0, HotTint); GradCol->Alpha.Connect(0, HotMsk);

	auto* FinalEm = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), 580, -80);
	FinalEm->A.Connect(0, GradCol); FinalEm->B.Connect(0, Mask);

	auto* FinalOp = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), 580, 60);
	FinalOp->A.Connect(4, PColor); FinalOp->B.Connect(0, Mask);

	if (UMaterialEditorOnlyData* EditorData = Mat->GetEditorOnlyData())
	{
		EditorData->EmissiveColor.Connect(0, FinalEm);
		EditorData->Opacity.Connect(0, FinalOp);
	}

	Mat->PostEditChange();
	Mat->MarkPackageDirty();
	FAssetRegistryModule::AssetCreated(Mat);
	UEditorAssetLibrary::SaveLoadedAsset(Mat, false);
	UE_LOG(LogAshenPillar2Builder, Display, TEXT("[VFX-MAT] Built SparkNeedle %s"), *FullPkg);
	return Mat;
}

/** Crisp 4-point anisotropic blade-clash star-flash (tight blazing pinpoint + crossed razor flare blades, 1-3 frames). */
static UMaterial* CreateSparkFlashMaterial(const FString& PackagePath, const FString& AssetName)
{
	const FString FullPkg = PackagePath + TEXT("/") + AssetName;
	if (UEditorAssetLibrary::DoesAssetExist(FullPkg))
	{
		UEditorAssetLibrary::DeleteAsset(FullPkg);
	}
	UPackage* Pkg = CreatePackage(*FullPkg);
	if (!Pkg) { return nullptr; }
	UMaterial* Mat = NewObject<UMaterial>(Pkg, FName(*AssetName), RF_Public | RF_Standalone | RF_Transactional);
	if (!Mat) { return nullptr; }

	Mat->PreEditChange(nullptr);
	Mat->BlendMode = BLEND_Additive;
	Mat->SetShadingModel(MSM_Unlit);
	bool bNeedsRecompile = false;
	Mat->SetMaterialUsage(bNeedsRecompile, MATUSAGE_NiagaraSprites);
	Mat->SetMaterialUsage(bNeedsRecompile, MATUSAGE_ParticleSprites);
	Mat->TwoSided = true;

	auto AddExpr = [Mat](auto* Expr, int32 X, int32 Y)
	{
		Expr->MaterialExpressionEditorX = X;
		Expr->MaterialExpressionEditorY = Y;
		Mat->GetExpressionCollection().AddExpression(Expr);
		return Expr;
	};

	auto* UV = AddExpr(NewObject<UMaterialExpressionTextureCoordinate>(Mat), -1300, 0);
	auto* MaskU = AddExpr(NewObject<UMaterialExpressionComponentMask>(Mat), -1120, -100);
	MaskU->R = 1; MaskU->G = 0; MaskU->B = 0; MaskU->A = 0; MaskU->Input.Connect(0, UV);
	auto* MaskV = AddExpr(NewObject<UMaterialExpressionComponentMask>(Mat), -1120, 100);
	MaskV->R = 0; MaskV->G = 1; MaskV->B = 0; MaskV->A = 0; MaskV->Input.Connect(0, UV);

	auto* HalfC = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -1120, 220); HalfC->R = 0.5f;
	auto* TwoC  = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -960, 220);  TwoC->R = 2.0f;

	auto* SubU = AddExpr(NewObject<UMaterialExpressionSubtract>(Mat), -960, -100); SubU->A.Connect(0, MaskU); SubU->B.Connect(0, HalfC);
	auto* AbsU = AddExpr(NewObject<UMaterialExpressionAbs>(Mat), -820, -100);      AbsU->Input.Connect(0, SubU);
	auto* Dx   = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), -680, -100); Dx->A.Connect(0, AbsU); Dx->B.Connect(0, TwoC);

	auto* SubV = AddExpr(NewObject<UMaterialExpressionSubtract>(Mat), -960, 100);  SubV->A.Connect(0, MaskV); SubV->B.Connect(0, HalfC);
	auto* AbsV = AddExpr(NewObject<UMaterialExpressionAbs>(Mat), -820, 100);       AbsV->Input.Connect(0, SubV);
	auto* Dy   = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), -680, 100);  Dy->A.Connect(0, AbsV); Dy->B.Connect(0, TwoC);

	auto* Dx2 = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), -520, -240); Dx2->A.Connect(0, Dx); Dx2->B.Connect(0, Dx);
	auto* Dy2 = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), -520, -140); Dy2->A.Connect(0, Dy); Dy2->B.Connect(0, Dy);
	auto* R2  = AddExpr(NewObject<UMaterialExpressionAdd>(Mat), -380, -200);      R2->A.Connect(0, Dx2); R2->B.Connect(0, Dy2);
	auto* R2S = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -380, -100); R2S->R = 9.0f;
	auto* R2M = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), -240, -200); R2M->A.Connect(0, R2); R2M->B.Connect(0, R2S);
	auto* R1m = AddExpr(NewObject<UMaterialExpressionOneMinus>(Mat), -100, -200); R1m->Input.Connect(0, R2M);
	auto* RCl = AddExpr(NewObject<UMaterialExpressionClamp>(Mat), 40, -200);      RCl->Input.Connect(0, R1m); RCl->MinDefault = 0.f; RCl->MaxDefault = 1.f;
	auto* REx = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), 40, -120);   REx->R = 3.5f;
	auto* Core = AddExpr(NewObject<UMaterialExpressionPower>(Mat), 180, -200);    Core->Base.Connect(0, RCl); Core->Exponent.Connect(0, REx);

	auto* HyS = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -520, 40);   HyS->R = 18.0f;
	auto* HyM = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), -380, 40);   HyM->A.Connect(0, Dy); HyM->B.Connect(0, HyS);
	auto* Hy1 = AddExpr(NewObject<UMaterialExpressionOneMinus>(Mat), -240, 40);   Hy1->Input.Connect(0, HyM);
	auto* HyC = AddExpr(NewObject<UMaterialExpressionClamp>(Mat), -100, 40);      HyC->Input.Connect(0, Hy1); HyC->MinDefault = 0.f; HyC->MaxDefault = 1.f;
	auto* HyE = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -100, 110);  HyE->R = 2.2f;
	auto* HyP = AddExpr(NewObject<UMaterialExpressionPower>(Mat), 40, 40);        HyP->Base.Connect(0, HyC); HyP->Exponent.Connect(0, HyE);

	auto* Hx1 = AddExpr(NewObject<UMaterialExpressionOneMinus>(Mat), -240, 180);  Hx1->Input.Connect(0, Dx);
	auto* HxC = AddExpr(NewObject<UMaterialExpressionClamp>(Mat), -100, 180);     HxC->Input.Connect(0, Hx1); HxC->MinDefault = 0.f; HxC->MaxDefault = 1.f;
	auto* HxE = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -100, 250);  HxE->R = 1.35f;
	auto* HxP = AddExpr(NewObject<UMaterialExpressionPower>(Mat), 40, 180);       HxP->Base.Connect(0, HxC); HxP->Exponent.Connect(0, HxE);

	auto* RayH0 = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), 180, 80);  RayH0->A.Connect(0, HyP); RayH0->B.Connect(0, HxP);
	auto* RayHG = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), 180, 160); RayHG->R = 0.95f;
	auto* RayH  = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), 320, 80);  RayH->A.Connect(0, RayH0); RayH->B.Connect(0, RayHG);

	auto* VxS = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), -520, 320);  VxS->R = 20.0f;
	auto* VxM = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), -380, 320);  VxM->A.Connect(0, Dx); VxM->B.Connect(0, VxS);
	auto* Vx1 = AddExpr(NewObject<UMaterialExpressionOneMinus>(Mat), -240, 320);  Vx1->Input.Connect(0, VxM);
	auto* VxC = AddExpr(NewObject<UMaterialExpressionClamp>(Mat), -100, 320);     VxC->Input.Connect(0, Vx1); VxC->MinDefault = 0.f; VxC->MaxDefault = 1.f;
	auto* VxP = AddExpr(NewObject<UMaterialExpressionPower>(Mat), 40, 320);       VxP->Base.Connect(0, VxC); VxP->Exponent.Connect(0, HyE);

	auto* Vy1 = AddExpr(NewObject<UMaterialExpressionOneMinus>(Mat), -240, 420);  Vy1->Input.Connect(0, Dy);
	auto* VyC = AddExpr(NewObject<UMaterialExpressionClamp>(Mat), -100, 420);     VyC->Input.Connect(0, Vy1); VyC->MinDefault = 0.f; VyC->MaxDefault = 1.f;
	auto* VyP = AddExpr(NewObject<UMaterialExpressionPower>(Mat), 40, 420);       VyP->Base.Connect(0, VyC); VyP->Exponent.Connect(0, HxE);

	auto* RayV0 = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), 180, 360); RayV0->A.Connect(0, VxP); RayV0->B.Connect(0, VyP);
	auto* RayVG = AddExpr(NewObject<UMaterialExpressionConstant>(Mat), 180, 440); RayVG->R = 0.65f;
	auto* RayV  = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), 320, 360); RayV->A.Connect(0, RayV0); RayV->B.Connect(0, RayVG);

	auto* Rays  = AddExpr(NewObject<UMaterialExpressionAdd>(Mat), 460, 180);      Rays->A.Connect(0, RayH); Rays->B.Connect(0, RayV);
	auto* RawM  = AddExpr(NewObject<UMaterialExpressionAdd>(Mat), 580, -40);      RawM->A.Connect(0, Core); RawM->B.Connect(0, Rays);
	auto* Mask  = AddExpr(NewObject<UMaterialExpressionClamp>(Mat), 700, -40);    Mask->Input.Connect(0, RawM); Mask->MinDefault = 0.f; Mask->MaxDefault = 1.f;

	auto* PColor = AddExpr(NewObject<UMaterialExpressionParticleColor>(Mat), 580, -240);
	auto* WhiteCore = AddExpr(NewObject<UMaterialExpressionConstant3Vector>(Mat), 580, -140);
	WhiteCore->Constant = FLinearColor(8.5f, 6.4f, 3.2f, 1.0f);

	auto* Col = AddExpr(NewObject<UMaterialExpressionLinearInterpolate>(Mat), 820, -180);
	Col->A.Connect(0, PColor); Col->B.Connect(0, WhiteCore); Col->Alpha.Connect(0, Core);

	auto* FinalEm = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), 980, -120);
	FinalEm->A.Connect(0, Col); FinalEm->B.Connect(0, Mask);

	auto* FinalOp = AddExpr(NewObject<UMaterialExpressionMultiply>(Mat), 980, 40);
	FinalOp->A.Connect(4, PColor); FinalOp->B.Connect(0, Mask);

	if (UMaterialEditorOnlyData* EditorData = Mat->GetEditorOnlyData())
	{
		EditorData->EmissiveColor.Connect(0, FinalEm);
		EditorData->Opacity.Connect(0, FinalOp);
	}

	Mat->PostEditChange();
	Mat->MarkPackageDirty();
	FAssetRegistryModule::AssetCreated(Mat);
	UEditorAssetLibrary::SaveLoadedAsset(Mat, false);
	UE_LOG(LogAshenPillar2Builder, Display, TEXT("[VFX-MAT] Built SparkFlash %s"), *FullPkg);
	return Mat;
}

struct FNiagaraVfxSpec
{
	FString AssetName;
	FString TemplateEmitterPath;
	UMaterial* SpriteMaterial = nullptr;
	bool bVelocityAligned = false;
	FLinearColor Color = FLinearColor::White;
	float SpawnCountOrRate = 20.f;
	float LifetimeMin = 0.35f;
	float LifetimeMax = 0.65f;
	float SpriteSizeMin = 1.4f;
	float SpriteSizeMax = 2.8f;
	float SpeedMin = 100.f;
	float SpeedMax = 220.f;
	float ConeAngle = 50.f;
	float GravityZ = -650.f;
	float Drag = 1.6f;
	float VelocityStretchY = 2.4f;
};

static int32 SetMatchingRapidIterationParams(UNiagaraSystem* System, const FNiagaraVfxSpec& Spec)
{
	TArray<UNiagaraScript*> Scripts;
	if (System->GetSystemSpawnScript())  { Scripts.Add(System->GetSystemSpawnScript()); }
	if (System->GetSystemUpdateScript()) { Scripts.Add(System->GetSystemUpdateScript()); }
	for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
	{
		if (FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData())
		{
			TArray<UNiagaraScript*> EmitterScripts;
			Data->GetScripts(EmitterScripts, false);
			Scripts.Append(EmitterScripts);
		}
	}

	int32 ModifiedCount = 0;
	for (UNiagaraScript* Script : Scripts)
	{
		if (!Script)
		{
			continue;
		}
		TArray<FNiagaraVariableWithOffset> Vars(Script->RapidIterationParameters.ReadParameterVariables());
		for (const FNiagaraVariableWithOffset& Entry : Vars)
		{
			const FString Name = Entry.GetName().ToString();
			const FNiagaraTypeDefinition& Type = Entry.GetType();
			const FNiagaraVariable Var(Entry);

			bool bChanged = false;
			if (Type == FNiagaraTypeDefinition::GetColorDef() && Name.Contains(TEXT("Color")))
			{
				bChanged = Script->RapidIterationParameters.SetParameterValue(Spec.Color, Var);
			}
			else if (Type == FNiagaraTypeDefinition::GetIntDef() &&
				(Name.EndsWith(TEXT("Spawn Count")) || Name.EndsWith(TEXT("SpawnCount"))))
			{
				bChanged = Script->RapidIterationParameters.SetParameterValue(FMath::RoundToInt(Spec.SpawnCountOrRate), Var);
			}
			else if (Type == FNiagaraTypeDefinition::GetFloatDef())
			{
				// Exact UE 5.8 speed dynamic inputs:
				// - DirectionalBurst: RandomRangeFloat001.Minimum/Maximum (default 250..750)
				// - OmnidirectionalBurst: RandomRangeFloat.Minimum/Maximum (default 75..450)
				// - Fountain: RandomRangeFloat.Minimum/Maximum (default 500..850)
				const bool bIsSpeedRangeNode =
					Name.Contains(TEXT("DirectionalBurst.RandomRangeFloat001.")) ||
					Name.Contains(TEXT("OmnidirectionalBurst.RandomRangeFloat.")) ||
					Name.Contains(TEXT("Fountain.RandomRangeFloat."));

				if (Name.EndsWith(TEXT("SpawnRate")) || Name.EndsWith(TEXT("Spawn Rate")))
				{
					bChanged = Script->RapidIterationParameters.SetParameterValue(Spec.SpawnCountOrRate, Var);
				}
				else if (bIsSpeedRangeNode && Name.EndsWith(TEXT(".Minimum")))
				{
					bChanged = Script->RapidIterationParameters.SetParameterValue(Spec.SpeedMin, Var);
				}
				else if (bIsSpeedRangeNode && Name.EndsWith(TEXT(".Maximum")))
				{
					bChanged = Script->RapidIterationParameters.SetParameterValue(Spec.SpeedMax, Var);
				}
				else if (Name.EndsWith(TEXT("Velocity Speed Scale")))
				{
					bChanged = Script->RapidIterationParameters.SetParameterValue(1.0f, Var);
				}
				else if (Name.EndsWith(TEXT("Lifetime Min")))
				{
					bChanged = Script->RapidIterationParameters.SetParameterValue(Spec.LifetimeMin, Var);
				}
				else if (Name.EndsWith(TEXT("Lifetime Max")))
				{
					bChanged = Script->RapidIterationParameters.SetParameterValue(Spec.LifetimeMax, Var);
				}
				else if (Name.EndsWith(TEXT(".Lifetime")))
				{
					bChanged = Script->RapidIterationParameters.SetParameterValue(0.5f * (Spec.LifetimeMin + Spec.LifetimeMax), Var);
				}
				else if (Name.EndsWith(TEXT("Uniform Sprite Size Min")))
				{
					bChanged = Script->RapidIterationParameters.SetParameterValue(Spec.SpriteSizeMin, Var);
				}
				else if (Name.EndsWith(TEXT("Uniform Sprite Size Max")))
				{
					bChanged = Script->RapidIterationParameters.SetParameterValue(Spec.SpriteSizeMax, Var);
				}
				else if (Name.EndsWith(TEXT("Cone Angle")) && !Name.Contains(TEXT("Inner")))
				{
					bChanged = Script->RapidIterationParameters.SetParameterValue(Spec.ConeAngle, Var);
				}
				else if (Name.EndsWith(TEXT(".Drag")))
				{
					bChanged = Script->RapidIterationParameters.SetParameterValue(Spec.Drag, Var);
				}
			}
			else if (Type == FNiagaraTypeDefinition::GetVec3Def())
			{
				if (Name.EndsWith(TEXT("GravityForce.Gravity")))
				{
					bChanged = Script->RapidIterationParameters.SetParameterValue(FVector3f(0.f, 0.f, Spec.GravityZ), Var);
				}
			}
			else if (Type == FNiagaraTypeDefinition::GetVec2Def())
			{
				if (Name.EndsWith(TEXT("Sprite Size Min")))
				{
					bChanged = Script->RapidIterationParameters.SetParameterValue(
						FVector2f(Spec.SpriteSizeMin, Spec.SpriteSizeMin * (Spec.bVelocityAligned ? Spec.VelocityStretchY : 1.0f)), Var);
				}
				else if (Name.EndsWith(TEXT("Sprite Size Max")))
				{
					bChanged = Script->RapidIterationParameters.SetParameterValue(
						FVector2f(Spec.SpriteSizeMax, Spec.SpriteSizeMax * (Spec.bVelocityAligned ? Spec.VelocityStretchY : 1.0f)), Var);
				}
				else if (Name.EndsWith(TEXT("Min Scale Factor")))
				{
					bChanged = Script->RapidIterationParameters.SetParameterValue(FVector2f(1.0f, 1.0f), Var);
				}
				else if (Name.EndsWith(TEXT("Max Scale Factor")))
				{
					bChanged = Script->RapidIterationParameters.SetParameterValue(
						FVector2f(1.0f, Spec.bVelocityAligned ? Spec.VelocityStretchY : 1.0f), Var);
				}
			}

			if (bChanged)
			{
				Script->Modify();
				++ModifiedCount;
			}
		}
	}
	return ModifiedCount;
}

static UNiagaraSystem* BuildSingleNiagaraSystem(
	const FNiagaraVfxSpec& Spec,
	const FNiagaraVfxSpec* OptionalSecondarySpec = nullptr,
	const FNiagaraVfxSpec* OptionalTertiarySpec = nullptr)
{
	FModuleManager::Get().LoadModule(TEXT("NiagaraEditor"));
	const FString FullPkg = TEXT("/Game/Art/VFX/") + Spec.AssetName;
	if (UEditorAssetLibrary::DoesAssetExist(FullPkg))
	{
		UEditorAssetLibrary::DeleteAsset(FullPkg);
	}

	UNiagaraEmitter* TemplateEmitter = LoadObject<UNiagaraEmitter>(nullptr, *Spec.TemplateEmitterPath);
	if (!TemplateEmitter)
	{
		UE_LOG(LogAshenPillar2Builder, Error, TEXT("[VFX] Missing template emitter: %s"), *Spec.TemplateEmitterPath);
		return nullptr;
	}

	UPackage* Pkg = CreatePackage(*FullPkg);
	if (!Pkg)
	{
		return nullptr;
	}

	UNiagaraSystem* System = NewObject<UNiagaraSystem>(Pkg, FName(*Spec.AssetName), RF_Public | RF_Standalone | RF_Transactional);
	if (!System)
	{
		return nullptr;
	}

	UNiagaraSystemFactoryNew::InitializeSystem(System, true);

	auto ConfigureEmitterRenderer = [System](const FGuid& HandleId, const FNiagaraVfxSpec& InSpec)
	{
		for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
		{
			if (Handle.GetId() != HandleId) { continue; }
			if (FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData())
			{
				for (UNiagaraRendererProperties* Renderer : Data->GetRenderers())
				{
					if (UNiagaraSpriteRendererProperties* SpriteRend = Cast<UNiagaraSpriteRendererProperties>(Renderer))
					{
						SpriteRend->Material = InSpec.SpriteMaterial;
						SpriteRend->Alignment = InSpec.bVelocityAligned
							? ENiagaraSpriteAlignment::VelocityAligned
							: ENiagaraSpriteAlignment::Unaligned;
						SpriteRend->FacingMode = ENiagaraSpriteFacingMode::FaceCamera;
						SpriteRend->PostEditChange();
					}
				}
			}
		}
	};

	TemplateEmitter->CheckVersionDataAvailable();
	const FGuid HandleId1 = FNiagaraEditorUtilities::AddEmitterToSystem(*System, *TemplateEmitter, TemplateEmitter->GetExposedVersion().VersionGuid, false);
	ConfigureEmitterRenderer(HandleId1, Spec);

	FGuid HandleId2;
	if (OptionalSecondarySpec)
	{
		if (UNiagaraEmitter* Template2 = LoadObject<UNiagaraEmitter>(nullptr, *OptionalSecondarySpec->TemplateEmitterPath))
		{
			Template2->CheckVersionDataAvailable();
			HandleId2 = FNiagaraEditorUtilities::AddEmitterToSystem(*System, *Template2, Template2->GetExposedVersion().VersionGuid, false);
			ConfigureEmitterRenderer(HandleId2, *OptionalSecondarySpec);
		}
	}

	FGuid HandleId3;
	if (OptionalTertiarySpec)
	{
		if (UNiagaraEmitter* Template3 = LoadObject<UNiagaraEmitter>(nullptr, *OptionalTertiarySpec->TemplateEmitterPath))
		{
			Template3->CheckVersionDataAvailable();
			HandleId3 = FNiagaraEditorUtilities::AddEmitterToSystem(*System, *Template3, Template3->GetExposedVersion().VersionGuid, false);
			ConfigureEmitterRenderer(HandleId3, *OptionalTertiarySpec);
		}
	}

	// First compile initializes all RapidIterationParameters cleanly from emitter stacks
	System->RequestCompile(false);
	System->WaitForCompilationComplete();

	// Apply per-emitter parameters cleanly (by emitter handle name!)
	auto ApplySpecToHandle = [System](const FGuid& TargetHandleId, const FNiagaraVfxSpec& InSpec) -> int32
	{
		FString EmitterScope;
		for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
		{
			if (Handle.GetId() == TargetHandleId)
			{
				EmitterScope = TEXT("Constants.") + Handle.GetUniqueInstanceName() + TEXT(".");
				break;
			}
		}
		TArray<UNiagaraScript*> Scripts;
		if (System->GetSystemSpawnScript())  { Scripts.Add(System->GetSystemSpawnScript()); }
		if (System->GetSystemUpdateScript()) { Scripts.Add(System->GetSystemUpdateScript()); }
		for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
		{
			if (Handle.GetId() != TargetHandleId) { continue; }
			if (FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData())
			{
				TArray<UNiagaraScript*> ES;
				Data->GetScripts(ES, false);
				Scripts.Append(ES);
			}
		}
		int32 Count = 0;
		for (UNiagaraScript* Script : Scripts)
		{
			if (!Script) { continue; }
			TArray<FNiagaraVariableWithOffset> Vars(Script->RapidIterationParameters.ReadParameterVariables());
			for (const FNiagaraVariableWithOffset& Entry : Vars)
			{
				const FString Name = Entry.GetName().ToString();
				if (!EmitterScope.IsEmpty() && !Name.StartsWith(EmitterScope)) { continue; }
				const FNiagaraTypeDefinition& Type = Entry.GetType();
				const FNiagaraVariable Var(Entry);
				bool bChanged = false;
				if (Type == FNiagaraTypeDefinition::GetColorDef() && Name.Contains(TEXT("Color")))
				{
					bChanged = Script->RapidIterationParameters.SetParameterValue(InSpec.Color, Var);
				}
				else if (Type == FNiagaraTypeDefinition::GetIntDef() && (Name.EndsWith(TEXT("Spawn Count")) || Name.EndsWith(TEXT("SpawnCount"))))
				{
					bChanged = Script->RapidIterationParameters.SetParameterValue(FMath::RoundToInt(InSpec.SpawnCountOrRate), Var);
				}
				else if (Type == FNiagaraTypeDefinition::GetFloatDef())
				{
					const bool bSpeedNode = Name.Contains(TEXT("RandomRangeFloat001.")) ||
						(!Name.Contains(TEXT("DirectionalBurst")) && Name.Contains(TEXT("RandomRangeFloat.")));
					if (Name.EndsWith(TEXT("SpawnRate")) || Name.EndsWith(TEXT("Spawn Rate"))) { bChanged = Script->RapidIterationParameters.SetParameterValue(InSpec.SpawnCountOrRate, Var); }
					else if (bSpeedNode && Name.EndsWith(TEXT(".Minimum"))) { bChanged = Script->RapidIterationParameters.SetParameterValue(InSpec.SpeedMin, Var); }
					else if (bSpeedNode && Name.EndsWith(TEXT(".Maximum"))) { bChanged = Script->RapidIterationParameters.SetParameterValue(InSpec.SpeedMax, Var); }
					else if (Name.EndsWith(TEXT("Velocity Speed Scale"))) { bChanged = Script->RapidIterationParameters.SetParameterValue(1.0f, Var); }
					else if (Name.EndsWith(TEXT("Lifetime Min"))) { bChanged = Script->RapidIterationParameters.SetParameterValue(InSpec.LifetimeMin, Var); }
					else if (Name.EndsWith(TEXT("Lifetime Max"))) { bChanged = Script->RapidIterationParameters.SetParameterValue(InSpec.LifetimeMax, Var); }
					else if (Name.EndsWith(TEXT(".Lifetime"))) { bChanged = Script->RapidIterationParameters.SetParameterValue(0.5f * (InSpec.LifetimeMin + InSpec.LifetimeMax), Var); }
					else if (Name.EndsWith(TEXT("Uniform Sprite Size Min"))) { bChanged = Script->RapidIterationParameters.SetParameterValue(InSpec.SpriteSizeMin, Var); }
					else if (Name.EndsWith(TEXT("Uniform Sprite Size Max"))) { bChanged = Script->RapidIterationParameters.SetParameterValue(InSpec.SpriteSizeMax, Var); }
					else if (Name.EndsWith(TEXT("Cone Angle")) && !Name.Contains(TEXT("Inner"))) { bChanged = Script->RapidIterationParameters.SetParameterValue(InSpec.ConeAngle, Var); }
					else if (Name.EndsWith(TEXT(".Drag"))) { bChanged = Script->RapidIterationParameters.SetParameterValue(InSpec.Drag, Var); }
					else if (InSpec.bVelocityAligned && Name.EndsWith(TEXT("Velocity Threshold"))) { bChanged = Script->RapidIterationParameters.SetParameterValue(320.0f, Var); }
				}
				else if (Type == FNiagaraTypeDefinition::GetVec3Def() && Name.EndsWith(TEXT("GravityForce.Gravity")))
				{
					bChanged = Script->RapidIterationParameters.SetParameterValue(FVector3f(0.f, 0.f, InSpec.GravityZ), Var);
				}
				else if (Type == FNiagaraTypeDefinition::GetVec2Def())
				{
					// Do NOT pre-multiply Sprite Size by VelocityStretchY here — DirectionalBurst's
					// Scale Sprite Size by Speed (Max Scale Factor) already stretches along velocity Y.
					if (Name.EndsWith(TEXT("Sprite Size Min"))) { bChanged = Script->RapidIterationParameters.SetParameterValue(FVector2f(InSpec.SpriteSizeMin, InSpec.SpriteSizeMin), Var); }
					else if (Name.EndsWith(TEXT("Sprite Size Max"))) { bChanged = Script->RapidIterationParameters.SetParameterValue(FVector2f(InSpec.SpriteSizeMax, InSpec.SpriteSizeMax), Var); }
					else if (Name.EndsWith(TEXT("Min Scale Factor"))) { bChanged = Script->RapidIterationParameters.SetParameterValue(FVector2f(1.0f, 1.0f), Var); }
					else if (Name.EndsWith(TEXT("Max Scale Factor"))) { bChanged = Script->RapidIterationParameters.SetParameterValue(FVector2f(1.0f, InSpec.bVelocityAligned ? InSpec.VelocityStretchY : 1.0f), Var); }
				}
				if (bChanged) { Script->Modify(); ++Count; }
			}
		}
		return Count;
	};

	int32 Patched = ApplySpecToHandle(HandleId1, Spec);
	if (OptionalSecondarySpec && HandleId2.IsValid())
	{
		Patched += ApplySpecToHandle(HandleId2, *OptionalSecondarySpec);
	}
	if (OptionalTertiarySpec && HandleId3.IsValid())
	{
		Patched += ApplySpecToHandle(HandleId3, *OptionalTertiarySpec);
	}

	System->RequestCompile(false);
	System->WaitForCompilationComplete();

	System->MarkPackageDirty();
	FAssetRegistryModule::AssetCreated(System);
	UEditorAssetLibrary::SaveLoadedAsset(System, false);
	UE_LOG(LogAshenPillar2Builder, Display, TEXT("[VFX] Built %s (emitters=%d, patchedParams=%d, valid=%d)"),
		*FullPkg, System->GetNumEmitters(), Patched, System->IsValid() ? 1 : 0);
	return System;
}

static USoundAttenuation* CreateOrUpdateAttenuation(const FString& AssetName, float InnerRadius, float FalloffDistance)
{
	const FString FullPkg = TEXT("/Game/Audio/MetaSounds/") + AssetName;
	if (UEditorAssetLibrary::DoesAssetExist(FullPkg))
	{
		UEditorAssetLibrary::DeleteAsset(FullPkg);
	}
	UPackage* Pkg = CreatePackage(*FullPkg);
	USoundAttenuation* Atten = NewObject<USoundAttenuation>(Pkg, FName(*AssetName), RF_Public | RF_Standalone | RF_Transactional);
	if (!Atten)
	{
		return nullptr;
	}
	Atten->Attenuation.bAttenuate = true;
	Atten->Attenuation.bSpatialize = true;
	Atten->Attenuation.AttenuationShape = EAttenuationShape::Sphere;
	Atten->Attenuation.AttenuationShapeExtents = FVector(InnerRadius, 0.f, 0.f);
	Atten->Attenuation.FalloffDistance = FalloffDistance;
	Atten->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::Logarithmic;
	Atten->MarkPackageDirty();
	FAssetRegistryModule::AssetCreated(Atten);
	UEditorAssetLibrary::SaveLoadedAsset(Atten, false);
	return Atten;
}

static bool ResolveMetaSoundClass(
	const FString& PreferredNs,
	const FString& NamePart,
	const FString& PreferredVariant,
	FMetasoundFrontendClassName& OutClassName)
{
	Metasound::Frontend::ISearchEngine& Engine = Metasound::Frontend::ISearchEngine::Get();
	const TArray<FMetasoundFrontendClass> AllClasses = Engine.FindAllClasses(false);
	for (const FMetasoundFrontendClass& Cls : AllClasses)
	{
		const FMetasoundFrontendClassName& CN = Cls.Metadata.GetClassName();
		if (CN.Name.ToString().Equals(NamePart, ESearchCase::IgnoreCase))
		{
			const bool bNsOk = PreferredNs.IsEmpty() || CN.Namespace.ToString().Equals(PreferredNs, ESearchCase::IgnoreCase);
			const bool bVarOk = PreferredVariant.IsEmpty() || CN.Variant.ToString().Equals(PreferredVariant, ESearchCase::IgnoreCase);
			if (bNsOk && bVarOk)
			{
				OutClassName = CN;
				return true;
			}
		}
	}
	return false;
}

struct FMetaSoundSpec
{
	FString AssetName;
	TArray<FString> WavePaths;
	float MinPitchSemitones = -1.2f;
	float MaxPitchSemitones = +1.2f;
	float BaseGain = 1.0f;
	bool bLooping = false;
	USoundAttenuation* Attenuation = nullptr;
};

static UMetaSoundSource* BuildSingleMetaSound(const FMetaSoundSpec& Spec)
{
	TArray<UObject*> LoadedWaves;
	for (const FString& WP : Spec.WavePaths)
	{
		if (USoundWave* W = LoadObject<USoundWave>(nullptr, *WP))
		{
			LoadedWaves.Add(W);
		}
	}
	if (LoadedWaves.IsEmpty())
	{
		UE_LOG(LogAshenPillar2Builder, Warning, TEXT("[MS] Skipping %s — no SoundWaves loaded"), *Spec.AssetName);
		return nullptr;
	}

	const FString FullPkg = TEXT("/Game/Audio/MetaSounds/") + Spec.AssetName;
	if (UEditorAssetLibrary::DoesAssetExist(FullPkg))
	{
		UEditorAssetLibrary::DeleteAsset(FullPkg);
	}

	UPackage* Pkg = CreatePackage(*FullPkg);
	if (!Pkg)
	{
		return nullptr;
	}

	UMetaSoundSource* MS = NewObject<UMetaSoundSource>(Pkg, FName(*Spec.AssetName), RF_Public | RF_Standalone | RF_Transactional);
	if (!MS)
	{
		return nullptr;
	}

	if (Spec.Attenuation)
	{
		MS->AttenuationSettings = Spec.Attenuation;
	}

	TScriptInterface<IMetaSoundDocumentInterface> DocInterface(MS);
	FMetaSoundFrontendDocumentBuilder Builder(DocInterface);
	Builder.InitDocument();

	if (Spec.bLooping)
	{
		Builder.RemoveInterface(Metasound::Frontend::SourceOneShotInterface::GetVersion().Name);
	}

	// Store Node GUIDs (NEVER hold raw FMetasoundFrontendNode* across AddNodeByClassName calls — TArray reallocates!)
	const FGuid OnPlayId = [&]() { const FMetasoundFrontendNode* N = Builder.FindGraphInputNode(FName(TEXT("UE.Source.OnPlay"))); return N ? N->GetID() : FGuid(); }();
	const FGuid OnFinishedId = [&]() { const FMetasoundFrontendNode* N = Spec.bLooping ? nullptr : Builder.FindGraphOutputNode(FName(TEXT("UE.Source.OneShot.OnFinished"))); return N ? N->GetID() : FGuid(); }();
	const FGuid OutMonoId = [&]() { const FMetasoundFrontendNode* N = Builder.FindGraphOutputNode(FName(TEXT("UE.OutputFormat.Mono.Audio:0"))); return N ? N->GetID() : FGuid(); }();

	auto FindVertexId = [&Builder](const FGuid& NodeId, bool bIsOutput, const TArray<FString>& CandidateNames) -> FGuid
	{
		if (!NodeId.IsValid())
		{
			return FGuid();
		}
		const FMetasoundFrontendNode* Node = Builder.FindNode(NodeId);
		if (!Node)
		{
			return FGuid();
		}
		const TArray<FMetasoundFrontendVertex>& Verts = bIsOutput ? Node->Interface.Outputs : Node->Interface.Inputs;
		if (CandidateNames.IsEmpty())
		{
			return Verts.Num() > 0 ? Verts[0].VertexID : FGuid();
		}
		for (const FString& Cand : CandidateNames)
		{
			for (const FMetasoundFrontendVertex& V : Verts)
			{
				if (V.Name.ToString().Equals(Cand, ESearchCase::IgnoreCase))
				{
					return V.VertexID;
				}
			}
		}
		return FGuid();
	};

	auto SafeAddEdge = [&Builder](const FGuid& FromNode, const FGuid& FromVert, const FGuid& ToNode, const FGuid& ToVert) -> bool
	{
		if (!FromNode.IsValid() || !FromVert.IsValid() || !ToNode.IsValid() || !ToVert.IsValid())
		{
			return false;
		}
		FMetasoundFrontendEdge Edge{ FromNode, FromVert, ToNode, ToVert };
		if (!Builder.CanAddEdge(Edge))
		{
			return false;
		}
		Builder.AddEdge(MoveTemp(Edge));
		return true;
	};

	// Add Wave Player (Mono)
	FMetasoundFrontendClassName WavePlayerClass;
	if (!ResolveMetaSoundClass(TEXT("UE"), TEXT("Wave Player"), TEXT("Mono"), WavePlayerClass))
	{
		UE_LOG(LogAshenPillar2Builder, Error, TEXT("[MS] Could not resolve UE.Wave Player.Mono class"));
		return nullptr;
	}
	const FGuid WavePlayerId = [&]() { const FMetasoundFrontendNode* N = Builder.AddNodeByClassName(WavePlayerClass, 1, FGuid::NewGuid()); return N ? N->GetID() : FGuid(); }();
	if (!WavePlayerId.IsValid())
	{
		return nullptr;
	}

	// Set Wave Asset default (Wave 0) & Loop flag
	{
		const FGuid WavePin = FindVertexId(WavePlayerId, false, { TEXT("Wave Asset") });
		if (WavePin.IsValid())
		{
			FMetasoundFrontendLiteral WaveLit;
			WaveLit.Set(LoadedWaves[0]);
			Builder.SetNodeInputDefault(WavePlayerId, WavePin, WaveLit);
		}
		const FGuid LoopPin = FindVertexId(WavePlayerId, false, { TEXT("Loop") });
		if (LoopPin.IsValid())
		{
			Builder.SetNodeInputDefault(WavePlayerId, LoopPin, FMetasoundFrontendLiteral(Spec.bLooping));
		}
	}

	const FGuid OnPlayOut = FindVertexId(OnPlayId, true, {});

	// Optional multi-wave Random Get (WaveAsset:Array) when 2+ variations exist!
	FGuid RandomGetId;
	if (LoadedWaves.Num() >= 2)
	{
		FMetasoundFrontendClassName RandGetClass;
		if (ResolveMetaSoundClass(TEXT("Array"), TEXT("Random Get"), TEXT("WaveAsset:Array"), RandGetClass) ||
			ResolveMetaSoundClass(TEXT(""), TEXT("Random Get"), TEXT("WaveAsset:Array"), RandGetClass))
		{
			if (const FMetasoundFrontendNode* N = Builder.AddNodeByClassName(RandGetClass, 1, FGuid::NewGuid()))
			{
				RandomGetId = N->GetID();
			}
			if (RandomGetId.IsValid())
			{
				const FGuid ArrPin = FindVertexId(RandomGetId, false, { TEXT("In Array"), TEXT("Array") });
				if (ArrPin.IsValid())
				{
					FMetasoundFrontendLiteral ArrLit;
					ArrLit.Set(LoadedWaves);
					Builder.SetNodeInputDefault(RandomGetId, ArrPin, ArrLit);
				}
				const FGuid RandNextIn = FindVertexId(RandomGetId, false, { TEXT("Next"), TEXT("Trigger") });
				SafeAddEdge(OnPlayId, OnPlayOut, RandomGetId, RandNextIn);

				const FGuid RandValOut = FindVertexId(RandomGetId, true, { TEXT("Value"), TEXT("Element"), TEXT("Out") });
				const FGuid WaveIn = FindVertexId(WavePlayerId, false, { TEXT("Wave Asset") });
				SafeAddEdge(RandomGetId, RandValOut, WavePlayerId, WaveIn);
			}
		}
	}

	// Pitch Randomizer: Random (Float) -> Wave Player.Pitch Shift
	FMetasoundFrontendClassName RandFloatClass;
	if (ResolveMetaSoundClass(TEXT(""), TEXT("Random (Float)"), TEXT(""), RandFloatClass) ||
		ResolveMetaSoundClass(TEXT("UE"), TEXT("Random Get"), TEXT("Float"), RandFloatClass))
	{
		const FGuid PitchRandId = [&]() { const FMetasoundFrontendNode* N = Builder.AddNodeByClassName(RandFloatClass, 1, FGuid::NewGuid()); return N ? N->GetID() : FGuid(); }();
		if (PitchRandId.IsValid())
		{
			const FGuid MinPin = FindVertexId(PitchRandId, false, { TEXT("Min") });
			const FGuid MaxPin = FindVertexId(PitchRandId, false, { TEXT("Max") });
			if (MinPin.IsValid()) { Builder.SetNodeInputDefault(PitchRandId, MinPin, FMetasoundFrontendLiteral(Spec.MinPitchSemitones)); }
			if (MaxPin.IsValid()) { Builder.SetNodeInputDefault(PitchRandId, MaxPin, FMetasoundFrontendLiteral(Spec.MaxPitchSemitones)); }

			const FGuid NextIn = FindVertexId(PitchRandId, false, { TEXT("Next") });
			SafeAddEdge(OnPlayId, OnPlayOut, PitchRandId, NextIn);

			const FGuid ValOut = FindVertexId(PitchRandId, true, { TEXT("Value") });
			const FGuid PitchIn = FindVertexId(WavePlayerId, false, { TEXT("Pitch Shift") });
			SafeAddEdge(PitchRandId, ValOut, WavePlayerId, PitchIn);
		}

		// For looping braziers, randomize Start Time [0..4.5s] so multiple dungeon braziers never phase-lock!
		if (Spec.bLooping)
		{
			const FGuid StartRandId = [&]() { const FMetasoundFrontendNode* N = Builder.AddNodeByClassName(RandFloatClass, 1, FGuid::NewGuid()); return N ? N->GetID() : FGuid(); }();
			if (StartRandId.IsValid())
			{
				const FGuid MinPin = FindVertexId(StartRandId, false, { TEXT("Min") });
				const FGuid MaxPin = FindVertexId(StartRandId, false, { TEXT("Max") });
				if (MinPin.IsValid()) { Builder.SetNodeInputDefault(StartRandId, MinPin, FMetasoundFrontendLiteral(0.0f)); }
				if (MaxPin.IsValid()) { Builder.SetNodeInputDefault(StartRandId, MaxPin, FMetasoundFrontendLiteral(4.5f)); }

				const FGuid NextIn = FindVertexId(StartRandId, false, { TEXT("Next") });
				SafeAddEdge(OnPlayId, OnPlayOut, StartRandId, NextIn);

				const FGuid ValOut = FindVertexId(StartRandId, true, { TEXT("Value") });
				const FGuid StartIn = FindVertexId(WavePlayerId, false, { TEXT("Start Time") });
				SafeAddEdge(StartRandId, ValOut, WavePlayerId, StartIn);
			}
		}
	}

	// Connect On Play -> Wave Player.Play
	{
		const FGuid PlayIn = FindVertexId(WavePlayerId, false, { TEXT("Play") });
		SafeAddEdge(OnPlayId, OnPlayOut, WavePlayerId, PlayIn);
	}

	// Connect Wave Player.Out Mono -> (Optional Gain Multiply) -> Out Mono
	const FGuid WpAudioOut = FindVertexId(WavePlayerId, true, { TEXT("Out Mono"), TEXT("Out Left") });
	const FGuid GraphAudioIn = FindVertexId(OutMonoId, false, {});
	bool bConnectedAudio = false;

	FMetasoundFrontendClassName MulAudioClass;
	if (!FMath::IsNearlyEqual(Spec.BaseGain, 1.0f, 0.01f) &&
		(ResolveMetaSoundClass(TEXT("UE"), TEXT("Multiply"), TEXT("Audio by Float"), MulAudioClass) ||
		 ResolveMetaSoundClass(TEXT(""), TEXT("Multiply"), TEXT("Audio by Float"), MulAudioClass)))
	{
		const FGuid MulId = [&]() { const FMetasoundFrontendNode* N = Builder.AddNodeByClassName(MulAudioClass, 1, FGuid::NewGuid()); return N ? N->GetID() : FGuid(); }();
		if (MulId.IsValid())
		{
			const FGuid AIn = FindVertexId(MulId, false, { TEXT("PrimaryOperand"), TEXT("A") });
			const FGuid BIn = FindVertexId(MulId, false, { TEXT("AdditionalOperands"), TEXT("B") });
			const FGuid OutPin = FindVertexId(MulId, true, { TEXT("Out") });
			if (BIn.IsValid())
			{
				Builder.SetNodeInputDefault(MulId, BIn, FMetasoundFrontendLiteral(Spec.BaseGain));
			}
			if (SafeAddEdge(WavePlayerId, WpAudioOut, MulId, AIn) &&
				SafeAddEdge(MulId, OutPin, OutMonoId, GraphAudioIn))
			{
				bConnectedAudio = true;
			}
		}
	}
	if (!bConnectedAudio)
	{
		SafeAddEdge(WavePlayerId, WpAudioOut, OutMonoId, GraphAudioIn);
	}

	// Connect OneShot completion: Wave Player.On Finished -> On Finished
	if (!Spec.bLooping && OnFinishedId.IsValid())
	{
		const FGuid WpFinOut = FindVertexId(WavePlayerId, true, { TEXT("On Finished") });
		const FGuid GraphFinIn = FindVertexId(OnFinishedId, false, {});
		SafeAddEdge(WavePlayerId, WpFinOut, OnFinishedId, GraphFinIn);
	}

	Builder.FinishBuilding();
	MS->MarkPackageDirty();
	FAssetRegistryModule::AssetCreated(MS);
	UEditorAssetLibrary::SaveLoadedAsset(MS, false);
	UE_LOG(LogAshenPillar2Builder, Display, TEXT("[MS] Built %s (waves=%d, loop=%d, randGet=%d)"),
		*FullPkg, LoadedWaves.Num(), Spec.bLooping ? 1 : 0, RandomGetId.IsValid() ? 1 : 0);
	return MS;
}

} // namespace AshenPillar2BuilderInternal

bool UAshenPillar2AssetBuilder::BuildAllNiagaraVFX()
{
	using namespace AshenPillar2BuilderInternal;

	UMaterial* MatSpark  = CreateOrRebuildParticleMaterial(TEXT("/Game/Art/VFX/Materials"), TEXT("M_AshenVFX_SparkAdditive"), BLEND_Additive, 2.6f, 1.0f);
	UMaterial* MatNeedle = CreateSparkNeedleMaterial(TEXT("/Game/Art/VFX/Materials"), TEXT("M_AshenVFX_SparkNeedle"));
	UMaterial* MatFlash  = CreateSparkFlashMaterial(TEXT("/Game/Art/VFX/Materials"), TEXT("M_AshenVFX_SparkFlash"));
	UMaterial* MatFire   = CreateOrRebuildFlameTongueMaterial(TEXT("/Game/Art/VFX/Materials"), TEXT("M_AshenVFX_FireAdditive"));
	UMaterial* MatBlood  = CreateOrRebuildParticleMaterial(TEXT("/Game/Art/VFX/Materials"), TEXT("M_AshenVFX_BloodTranslucent"), BLEND_Translucent, 1.85f, 0.46f);
	UMaterial* MatDust   = CreateOrRebuildParticleMaterial(TEXT("/Game/Art/VFX/Materials"), TEXT("M_AshenVFX_DustTranslucent"), BLEND_Translucent, 1.45f, 0.42f);
	if (!MatSpark || !MatNeedle || !MatFlash || !MatFire || !MatBlood || !MatDust)
	{
		UE_LOG(LogAshenPillar2Builder, Error, TEXT("[VFX] Failed creating particle materials"));
		return false;
	}

	const FString TplDirBurst  = TEXT("/Niagara/DefaultAssets/Templates/Emitters/DirectionalBurst.DirectionalBurst");
	const FString TplOmniBurst = TEXT("/Niagara/DefaultAssets/Templates/Emitters/OmnidirectionalBurst.OmnidirectionalBurst");
	const FString TplFountain  = TEXT("/Niagara/DefaultAssets/Templates/Emitters/Fountain.Fountain");

	int32 Built = 0;

	// 1. 3-Layer Directional Steel Clash Sparks (Block / Armor / Stone Wall):
	//    Layer 1: 2-frame anisotropic star contact glint | Layer 2: 30 razor-thin fast needle streaks | Layer 3: 18 fine falling molten embers
	{
		FNiagaraVfxSpec Flash;
		Flash.AssetName = TEXT("NS_Ashen_Sparks_Metal");
		Flash.TemplateEmitterPath = TplDirBurst;
		Flash.SpriteMaterial = MatFlash;
		Flash.bVelocityAligned = false;
		Flash.Color = FLinearColor(4.8f, 2.3f, 0.45f, 1.0f);
		Flash.SpawnCountOrRate = 1.f;
		Flash.LifetimeMin = 0.038f; Flash.LifetimeMax = 0.058f;
		Flash.SpriteSizeMin = 28.0f; Flash.SpriteSizeMax = 38.0f;
		Flash.SpeedMin = 0.f; Flash.SpeedMax = 5.f; Flash.ConeAngle = 15.f;
		Flash.GravityZ = 0.f; Flash.Drag = 8.0f; Flash.VelocityStretchY = 1.0f;

		FNiagaraVfxSpec Needles;
		Needles.AssetName = TEXT("Needles");
		Needles.TemplateEmitterPath = TplDirBurst;
		Needles.SpriteMaterial = MatNeedle;
		Needles.bVelocityAligned = true;
		Needles.Color = FLinearColor(13.0f, 3.8f, 0.25f, 1.0f);
		Needles.SpawnCountOrRate = 30.f;
		Needles.LifetimeMin = 0.16f; Needles.LifetimeMax = 0.34f;
		Needles.SpriteSizeMin = 0.95f; Needles.SpriteSizeMax = 1.65f;
		Needles.SpeedMin = 280.f; Needles.SpeedMax = 640.f; Needles.ConeAngle = 62.f;
		Needles.GravityZ = -980.f; Needles.Drag = 2.4f; Needles.VelocityStretchY = 9.5f;

		FNiagaraVfxSpec Embers;
		Embers.AssetName = TEXT("Embers");
		Embers.TemplateEmitterPath = TplDirBurst;
		Embers.SpriteMaterial = MatSpark;
		Embers.bVelocityAligned = false;
		Embers.Color = FLinearColor(8.5f, 2.2f, 0.16f, 0.94f);
		Embers.SpawnCountOrRate = 18.f;
		Embers.LifetimeMin = 0.28f; Embers.LifetimeMax = 0.52f;
		Embers.SpriteSizeMin = 0.75f; Embers.SpriteSizeMax = 1.45f;
		Embers.SpeedMin = 90.f; Embers.SpeedMax = 260.f; Embers.ConeAngle = 75.f;
		Embers.GravityZ = -720.f; Embers.Drag = 2.0f; Embers.VelocityStretchY = 1.0f;

		if (BuildSingleNiagaraSystem(Flash, &Needles, &Embers)) { ++Built; }
	}
	// 2. 3-Layer Timed-Parry / Blade-Clash Burst (replaces looping NS_Sparks08 vertical fountain!):
	//    Layer 1: 3-frame razor 4-point star glint | Layer 2: 48 velocity-stretched white-core/gold needles | Layer 3: 28 cascading embers
	{
		FNiagaraVfxSpec Flash;
		Flash.AssetName = TEXT("NS_Ashen_Sparks_Parry");
		Flash.TemplateEmitterPath = TplDirBurst;
		Flash.SpriteMaterial = MatFlash;
		Flash.bVelocityAligned = false;
		Flash.Color = FLinearColor(5.5f, 2.8f, 0.62f, 1.0f);
		Flash.SpawnCountOrRate = 2.f;
		Flash.LifetimeMin = 0.045f; Flash.LifetimeMax = 0.072f;
		Flash.SpriteSizeMin = 38.0f; Flash.SpriteSizeMax = 52.0f;
		Flash.SpeedMin = 0.f; Flash.SpeedMax = 6.f; Flash.ConeAngle = 30.f;
		Flash.GravityZ = 0.f; Flash.Drag = 8.0f; Flash.VelocityStretchY = 1.0f;

		FNiagaraVfxSpec Needles;
		Needles.AssetName = TEXT("Needles");
		Needles.TemplateEmitterPath = TplDirBurst;
		Needles.SpriteMaterial = MatNeedle;
		Needles.bVelocityAligned = true;
		Needles.Color = FLinearColor(14.5f, 4.2f, 0.30f, 1.0f);
		Needles.SpawnCountOrRate = 48.f;
		Needles.LifetimeMin = 0.18f; Needles.LifetimeMax = 0.40f;
		Needles.SpriteSizeMin = 1.05f; Needles.SpriteSizeMax = 1.80f;
		Needles.SpeedMin = 300.f; Needles.SpeedMax = 720.f; Needles.ConeAngle = 115.f;
		Needles.GravityZ = -980.f; Needles.Drag = 2.1f; Needles.VelocityStretchY = 11.0f;

		FNiagaraVfxSpec Embers;
		Embers.AssetName = TEXT("Embers");
		Embers.TemplateEmitterPath = TplDirBurst;
		Embers.SpriteMaterial = MatSpark;
		Embers.bVelocityAligned = false;
		Embers.Color = FLinearColor(9.5f, 2.5f, 0.18f, 0.96f);
		Embers.SpawnCountOrRate = 28.f;
		Embers.LifetimeMin = 0.32f; Embers.LifetimeMax = 0.60f;
		Embers.SpriteSizeMin = 0.85f; Embers.SpriteSizeMax = 1.60f;
		Embers.SpeedMin = 100.f; Embers.SpeedMax = 290.f; Embers.ConeAngle = 125.f;
		Embers.GravityZ = -720.f; Embers.Drag = 1.8f; Embers.VelocityStretchY = 1.0f;

		if (BuildSingleNiagaraSystem(Flash, &Needles, &Embers)) { ++Built; }
	}
	// 3. VT2 2-Emitter Directional Arterial Flesh Hit: Translucent Crimson Mist Cloud + Velocity-Stretched Droplet Spray
	//    Calibrated for immediate 1-frame readability in BOTH bright daylight (L_CombatTestRoom) and dark torchlit dungeons (L_DungeonGym)!
	{
		FNiagaraVfxSpec Mist;
		Mist.AssetName = TEXT("NS_Ashen_Blood_Hit");
		Mist.TemplateEmitterPath = TplDirBurst;
		Mist.SpriteMaterial = MatBlood;
		Mist.bVelocityAligned = false;
		Mist.Color = FLinearColor(0.58f, 0.016f, 0.020f, 0.52f);
		Mist.SpawnCountOrRate = 18.f;
		Mist.LifetimeMin = 0.20f; Mist.LifetimeMax = 0.36f;
		Mist.SpriteSizeMin = 13.0f; Mist.SpriteSizeMax = 26.0f;
		Mist.SpeedMin = 135.f; Mist.SpeedMax = 275.f; Mist.ConeAngle = 42.f;
		Mist.GravityZ = -240.f; Mist.Drag = 3.4f; Mist.VelocityStretchY = 1.0f;

		FNiagaraVfxSpec Droplets;
		Droplets.AssetName = TEXT("Droplets");
		Droplets.TemplateEmitterPath = TplDirBurst;
		Droplets.SpriteMaterial = MatBlood;
		Droplets.bVelocityAligned = true;
		Droplets.Color = FLinearColor(0.76f, 0.020f, 0.024f, 0.92f);
		Droplets.SpawnCountOrRate = 44.f;
		Droplets.LifetimeMin = 0.22f; Droplets.LifetimeMax = 0.42f;
		Droplets.SpriteSizeMin = 2.6f; Droplets.SpriteSizeMax = 5.8f;
		Droplets.SpeedMin = 195.f; Droplets.SpeedMax = 420.f; Droplets.ConeAngle = 28.f;
		Droplets.GravityZ = -880.f; Droplets.Drag = 1.6f; Droplets.VelocityStretchY = 3.4f;

		if (BuildSingleNiagaraSystem(Mist, &Droplets)) { ++Built; }
	}
	// 3b. Subtle VT2 Push Air-Ripple / Dust Cone (tactile shove impact read without sparks or blood)
	{
		FNiagaraVfxSpec PushWave;
		PushWave.AssetName = TEXT("NS_Ashen_Push_AirWave");
		PushWave.TemplateEmitterPath = TplDirBurst;
		PushWave.SpriteMaterial = MatDust;
		PushWave.bVelocityAligned = false;
		PushWave.Color = FLinearColor(0.76f, 0.78f, 0.82f, 0.46f);
		PushWave.SpawnCountOrRate = 18.f;
		PushWave.LifetimeMin = 0.14f; PushWave.LifetimeMax = 0.24f;
		PushWave.SpriteSizeMin = 16.0f; PushWave.SpriteSizeMax = 30.0f;
		PushWave.SpeedMin = 135.f; PushWave.SpeedMax = 260.f; PushWave.ConeAngle = 52.f;
		PushWave.GravityZ = 0.f; PushWave.Drag = 4.6f; PushWave.VelocityStretchY = 1.0f;
		if (BuildSingleNiagaraSystem(PushWave)) { ++Built; }
	}
	// 3c. Highland Troll Overhead Ground-Slam Shockwave (2-layer expanding dust plume + dark flying stone/grit chunks)
	{
		FNiagaraVfxSpec DustWave;
		DustWave.AssetName = TEXT("NS_Ashen_GroundSlam_Shockwave");
		DustWave.TemplateEmitterPath = TplDirBurst;
		DustWave.SpriteMaterial = MatDust;
		DustWave.bVelocityAligned = false;
		DustWave.Color = FLinearColor(0.52f, 0.49f, 0.45f, 0.68f);
		DustWave.SpawnCountOrRate = 38.f;
		DustWave.LifetimeMin = 0.34f; DustWave.LifetimeMax = 0.62f;
		DustWave.SpriteSizeMin = 28.0f; DustWave.SpriteSizeMax = 58.0f;
		DustWave.SpeedMin = 240.f; DustWave.SpeedMax = 460.f; DustWave.ConeAngle = 165.f;
		DustWave.GravityZ = -90.f; DustWave.Drag = 3.2f; DustWave.VelocityStretchY = 1.0f;

		FNiagaraVfxSpec Debris;
		Debris.AssetName = TEXT("StoneDebris");
		Debris.TemplateEmitterPath = TplDirBurst;
		Debris.SpriteMaterial = MatDust;
		Debris.bVelocityAligned = true;
		Debris.Color = FLinearColor(0.24f, 0.23f, 0.22f, 0.92f);
		Debris.SpawnCountOrRate = 32.f;
		Debris.LifetimeMin = 0.32f; Debris.LifetimeMax = 0.58f;
		Debris.SpriteSizeMin = 5.0f; Debris.SpriteSizeMax = 11.0f;
		Debris.SpeedMin = 220.f; Debris.SpeedMax = 490.f; Debris.ConeAngle = 110.f;
		Debris.GravityZ = -980.f; Debris.Drag = 1.2f; Debris.VelocityStretchY = 1.6f;

		if (BuildSingleNiagaraSystem(DustWave, &Debris)) { ++Built; }
	}
	// 4. Posture-Break / Guard-Shatter Burst — 2-layer star flash + razor shock needles
	{
		FNiagaraVfxSpec Flash;
		Flash.AssetName = TEXT("NS_Ashen_GuardBreak_Shock");
		Flash.TemplateEmitterPath = TplDirBurst;
		Flash.SpriteMaterial = MatFlash;
		Flash.bVelocityAligned = false;
		Flash.Color = FLinearColor(6.0f, 2.6f, 0.50f, 1.0f);
		Flash.SpawnCountOrRate = 2.f;
		Flash.LifetimeMin = 0.055f; Flash.LifetimeMax = 0.090f;
		Flash.SpriteSizeMin = 44.0f; Flash.SpriteSizeMax = 60.0f;
		Flash.SpeedMin = 0.f; Flash.SpeedMax = 6.f; Flash.ConeAngle = 30.f;
		Flash.GravityZ = 0.f; Flash.Drag = 8.0f; Flash.VelocityStretchY = 1.0f;

		FNiagaraVfxSpec Needles;
		Needles.AssetName = TEXT("Needles");
		Needles.TemplateEmitterPath = TplDirBurst;
		Needles.SpriteMaterial = MatNeedle;
		Needles.bVelocityAligned = true;
		Needles.Color = FLinearColor(13.5f, 3.6f, 0.24f, 1.0f);
		Needles.SpawnCountOrRate = 44.f;
		Needles.LifetimeMin = 0.20f; Needles.LifetimeMax = 0.42f;
		Needles.SpriteSizeMin = 1.10f; Needles.SpriteSizeMax = 1.85f;
		Needles.SpeedMin = 280.f; Needles.SpeedMax = 640.f; Needles.ConeAngle = 130.f;
		Needles.GravityZ = -880.f; Needles.Drag = 2.0f; Needles.VelocityStretchY = 10.0f;

		if (BuildSingleNiagaraSystem(Flash, &Needles)) { ++Built; }
	}
	// 5. 2-Emitter Iron Brazier Fire: Flickering Teardrop Flame Tongues (~40 cm) + Tiny Rising Embers (~75 cm)
	{
		FNiagaraVfxSpec Flame;
		Flame.AssetName = TEXT("NS_Ashen_Brazier_Fire");
		Flame.TemplateEmitterPath = TplFountain;
		Flame.SpriteMaterial = MatFire;
		Flame.bVelocityAligned = false;
		Flame.Color = FLinearColor(2.6f, 0.95f, 0.22f, 0.92f);
		Flame.SpawnCountOrRate = 26.0f;
		Flame.LifetimeMin = 0.45f; Flame.LifetimeMax = 0.85f;
		Flame.SpriteSizeMin = 16.0f; Flame.SpriteSizeMax = 28.0f;
		Flame.SpeedMin = 32.f; Flame.SpeedMax = 64.f; Flame.ConeAngle = 16.f;
		Flame.GravityZ = +28.f; Flame.Drag = 1.6f; Flame.VelocityStretchY = 1.0f;

		FNiagaraVfxSpec Embers;
		Embers.AssetName = TEXT("Embers");
		Embers.TemplateEmitterPath = TplFountain;
		Embers.SpriteMaterial = MatSpark;
		Embers.bVelocityAligned = false;
		Embers.Color = FLinearColor(8.5f, 2.2f, 0.15f, 0.95f);
		Embers.SpawnCountOrRate = 14.0f;
		Embers.LifetimeMin = 0.85f; Embers.LifetimeMax = 1.65f;
		Embers.SpriteSizeMin = 1.6f; Embers.SpriteSizeMax = 3.0f;
		Embers.SpeedMin = 48.f; Embers.SpeedMax = 92.f; Embers.ConeAngle = 24.f;
		Embers.GravityZ = +24.f; Embers.Drag = 1.5f; Embers.VelocityStretchY = 1.0f;

		if (BuildSingleNiagaraSystem(Flame, &Embers)) { ++Built; }
	}
	// 6. 2-Emitter Wall-Sconce Torch Flame: Compact Teardrop Tongues (~25 cm) + Tiny Drifting Sparks
	{
		FNiagaraVfxSpec Flame;
		Flame.AssetName = TEXT("NS_Ashen_Torch_Flame");
		Flame.TemplateEmitterPath = TplFountain;
		Flame.SpriteMaterial = MatFire;
		Flame.bVelocityAligned = false;
		Flame.Color = FLinearColor(2.4f, 0.88f, 0.20f, 0.90f);
		Flame.SpawnCountOrRate = 18.0f;
		Flame.LifetimeMin = 0.35f; Flame.LifetimeMax = 0.68f;
		Flame.SpriteSizeMin = 11.0f; Flame.SpriteSizeMax = 19.0f;
		Flame.SpeedMin = 22.f; Flame.SpeedMax = 44.f; Flame.ConeAngle = 14.f;
		Flame.GravityZ = +22.f; Flame.Drag = 1.8f; Flame.VelocityStretchY = 1.0f;

		FNiagaraVfxSpec Embers;
		Embers.AssetName = TEXT("Embers");
		Embers.TemplateEmitterPath = TplFountain;
		Embers.SpriteMaterial = MatSpark;
		Embers.bVelocityAligned = false;
		Embers.Color = FLinearColor(7.5f, 2.0f, 0.14f, 0.92f);
		Embers.SpawnCountOrRate = 9.0f;
		Embers.LifetimeMin = 0.65f; Embers.LifetimeMax = 1.25f;
		Embers.SpriteSizeMin = 1.2f; Embers.SpriteSizeMax = 2.4f;
		Embers.SpeedMin = 32.f; Embers.SpeedMax = 65.f; Embers.ConeAngle = 20.f;
		Embers.GravityZ = +20.f; Embers.Drag = 1.6f; Embers.VelocityStretchY = 1.0f;

		if (BuildSingleNiagaraSystem(Flame, &Embers)) { ++Built; }
	}
	// 7. Pillar 3 Rival Class Soul-Shard Absorption Surge — luminous azure-gold soul wisps (ParryTell glint removed in A2)
	{
		FNiagaraVfxSpec S;
		S.AssetName = TEXT("NS_Ashen_SoulShard_Burst");
		S.TemplateEmitterPath = TplOmniBurst;
		S.SpriteMaterial = MatSpark;
		S.bVelocityAligned = false;
		S.Color = FLinearColor(1.4f, 5.2f, 9.0f, 0.94f);
		S.SpawnCountOrRate = 42.f;
		S.LifetimeMin = 0.55f; S.LifetimeMax = 1.10f;
		S.SpriteSizeMin = 3.0f; S.SpriteSizeMax = 6.5f;
		S.SpeedMin = 55.f; S.SpeedMax = 140.f; S.ConeAngle = 60.f;
		S.GravityZ = +90.f; S.Drag = 2.2f; S.VelocityStretchY = 1.0f;
		if (BuildSingleNiagaraSystem(S)) { ++Built; }
	}
	// 8. Gate 2 Crisp Rising Torch Embers (pairs with volumetric M_Ashen_RealTorchFire mesh — zero blobs!)
	{
		FNiagaraVfxSpec S;
		S.AssetName = TEXT("NS_Ashen_Torch_Embers");
		S.TemplateEmitterPath = TplFountain;
		S.SpriteMaterial = MatSpark;
		S.bVelocityAligned = false;
		S.Color = FLinearColor(7.2f, 1.9f, 0.14f, 0.92f);
		S.SpawnCountOrRate = 7.5f;
		S.LifetimeMin = 0.70f; S.LifetimeMax = 1.45f;
		S.SpriteSizeMin = 0.9f; S.SpriteSizeMax = 2.0f;
		S.SpeedMin = 24.f; S.SpeedMax = 52.f; S.ConeAngle = 22.f;
		S.GravityZ = +18.f; S.Drag = 1.7f; S.VelocityStretchY = 1.0f;
		if (BuildSingleNiagaraSystem(S)) { ++Built; }
	}

	UE_LOG(LogAshenPillar2Builder, Display, TEXT("PILLAR2_NIAGARA_BUILT=%d/10"), Built);
	return Built == 10;
}

bool UAshenPillar2AssetBuilder::BuildAllMetaSounds()
{
	using namespace AshenPillar2BuilderInternal;

	USoundAttenuation* CombatAtten  = CreateOrUpdateAttenuation(TEXT("SA_Ashen_DungeonCombat"), 260.f, 1800.f);
	USoundAttenuation* BrazierAtten = CreateOrUpdateAttenuation(TEXT("SA_Ashen_BrazierLoop"),   140.f, 950.f);

	const FString C = TEXT("/Game/Audio/Combat/");
	auto W = [&C](const TCHAR* Name) { return C + Name + TEXT(".") + Name; };

	TArray<FMetaSoundSpec> Specs = {
		{ TEXT("MS_Ashen_SwingLight"),     { W(TEXT("SFX_Swing_Light")), W(TEXT("SFX_Swing_Light_02")) },        -1.5f, +1.5f, 0.92f, false, CombatAtten },
		{ TEXT("MS_Ashen_SwingHeavy"),     { W(TEXT("SFX_Swing_Heavy")), W(TEXT("SFX_Swing_Heavy_02")) },        -1.2f, +1.0f, 1.00f, false, CombatAtten },
		{ TEXT("MS_Ashen_HitFlesh"),       { W(TEXT("SFX_Hit_Flesh")),   W(TEXT("SFX_Hit_Flesh_02")) },          -1.4f, +1.2f, 1.00f, false, CombatAtten },
		{ TEXT("MS_Ashen_HitArmor"),       { W(TEXT("SFX_Hit_Armor")),   W(TEXT("SFX_Hit_Armor_02")) },          -1.3f, +1.4f, 1.00f, false, CombatAtten },
		{ TEXT("MS_Ashen_ParryRing"),      { W(TEXT("SFX_Parry_SteelRing")) },                                   -0.8f, +1.2f, 1.05f, false, CombatAtten },
		{ TEXT("MS_Ashen_BlockThud"),      { W(TEXT("SFX_Block_ShieldThud")) },                                  -1.4f, +1.0f, 0.96f, false, CombatAtten },
		{ TEXT("MS_Ashen_ShieldBash"),     { W(TEXT("SFX_Shield_Bash")) },                                       -1.1f, +1.1f, 1.00f, false, CombatAtten },
		{ TEXT("MS_Ashen_PostureBreak"),   { W(TEXT("SFX_Posture_Break")) },                                     -0.8f, +0.8f, 1.05f, false, CombatAtten },
		{ TEXT("MS_Ashen_FootstepStone"),  { W(TEXT("SFX_Footstep_Stone")), W(TEXT("SFX_Footstep_Stone_02")) },  -1.8f, +1.8f, 0.85f, false, CombatAtten },
		{ TEXT("MS_Ashen_DodgeWhoosh"),    { W(TEXT("SFX_Dodge_Whoosh")) },                                      -1.2f, +1.4f, 0.90f, false, CombatAtten },
		{ TEXT("MS_Ashen_WeaponInspect"),  { W(TEXT("SFX_Weapon_Inspect")) },                                    -0.6f, +0.6f, 0.88f, false, nullptr     },
		{ TEXT("MS_Ashen_IdleFidget"),     { W(TEXT("SFX_Idle_Fidget")) },                                       -0.9f, +0.9f, 0.72f, false, nullptr     },
		{ TEXT("MS_Ashen_BrazierLoop"),    { W(TEXT("SFX_Brazier_FireLoop")) },                                  -1.0f, +1.0f, 0.55f, true,  BrazierAtten },
		// --- Stage 2 Pillar 3 Monster, Parry Tell & Soul-Shard MetaSounds ---
		{ TEXT("MS_Ashen_HoundSnarl"),     { W(TEXT("SFX_Monster_Hound_Snarl")) },                               -1.6f, +1.4f, 0.95f, false, CombatAtten },
		{ TEXT("MS_Ashen_HoundBite"),      { W(TEXT("SFX_Monster_Hound_Bite")) },                                -1.4f, +1.4f, 0.96f, false, CombatAtten },
		{ TEXT("MS_Ashen_TrollRoar"),      { W(TEXT("SFX_Monster_Troll_Roar")) },                                -1.2f, +0.8f, 1.05f, false, CombatAtten },
		{ TEXT("MS_Ashen_TrollSlam"),      { W(TEXT("SFX_Monster_Troll_Slam")) },                                -1.0f, +0.8f, 1.08f, false, CombatAtten },
		{ TEXT("MS_Ashen_GuardianToll"),   { W(TEXT("SFX_Monster_Guardian_Toll")) },                             -0.8f, +0.6f, 1.06f, false, CombatAtten },
		{ TEXT("MS_Ashen_SoulShardAbsorb"),{ W(TEXT("SFX_SoulShard_Absorb")) },                                  -0.5f, +0.5f, 1.00f, false, nullptr     },
	};

	int32 Built = 0;
	for (const FMetaSoundSpec& Spec : Specs)
	{
		if (BuildSingleMetaSound(Spec))
		{
			++Built;
		}
	}
	UE_LOG(LogAshenPillar2Builder, Display, TEXT("PILLAR2_METASOUNDS_BUILT=%d/%d"), Built, Specs.Num());
	return Built == Specs.Num();
}

void UAshenPillar2AssetBuilder::DumpNiagaraParams()
{
	const TCHAR* Paths[] = {
		TEXT("/Game/Art/VFX/NS_Ashen_Sparks_Metal.NS_Ashen_Sparks_Metal"),
		TEXT("/Game/Art/VFX/NS_Ashen_Sparks_Parry.NS_Ashen_Sparks_Parry"),
		TEXT("/Game/Art/VFX/NS_Ashen_Brazier_Fire.NS_Ashen_Brazier_Fire")
	};
	for (const TCHAR* Path : Paths)
	{
		UNiagaraSystem* Sys = LoadObject<UNiagaraSystem>(nullptr, Path);
		if (!Sys) { continue; }
		UE_LOG(LogAshenPillar2Builder, Display, TEXT("=== DUMP %s ==="), Path);
		TArray<UNiagaraScript*> Scripts;
		if (Sys->GetSystemSpawnScript()) { Scripts.Add(Sys->GetSystemSpawnScript()); }
		if (Sys->GetSystemUpdateScript()) { Scripts.Add(Sys->GetSystemUpdateScript()); }
		for (const FNiagaraEmitterHandle& H : Sys->GetEmitterHandles())
		{
			if (FVersionedNiagaraEmitterData* D = H.GetEmitterData())
			{
				TArray<UNiagaraScript*> ES;
				D->GetScripts(ES, false);
				Scripts.Append(ES);
			}
		}
		for (UNiagaraScript* S : Scripts)
		{
			if (!S) { continue; }
			for (const FNiagaraVariableWithOffset& V : S->RapidIterationParameters.ReadParameterVariables())
			{
				const FNiagaraTypeDefinition& T = V.GetType();
				FString ValStr = TEXT("?");
				if (T == FNiagaraTypeDefinition::GetFloatDef())
				{
					float F = 0.f;
					if (const uint8* Data = S->RapidIterationParameters.GetParameterData(V)) { FMemory::Memcpy(&F, Data, sizeof(float)); ValStr = FString::Printf(TEXT("%.3f"), F); }
				}
				else if (T == FNiagaraTypeDefinition::GetIntDef())
				{
					int32 I = 0;
					if (const uint8* Data = S->RapidIterationParameters.GetParameterData(V)) { FMemory::Memcpy(&I, Data, sizeof(int32)); ValStr = FString::Printf(TEXT("%d"), I); }
				}
				else if (T == FNiagaraTypeDefinition::GetVec3Def())
				{
					FVector3f Vec(0.f);
					if (const uint8* Data = S->RapidIterationParameters.GetParameterData(V)) { FMemory::Memcpy(&Vec, Data, sizeof(FVector3f)); ValStr = FString::Printf(TEXT("(%.1f,%.1f,%.1f)"), Vec.X, Vec.Y, Vec.Z); }
				}
				else if (T == FNiagaraTypeDefinition::GetVec2Def())
				{
					FVector2f Vec(0.f);
					if (const uint8* Data = S->RapidIterationParameters.GetParameterData(V)) { FMemory::Memcpy(&Vec, Data, sizeof(FVector2f)); ValStr = FString::Printf(TEXT("(%.2f,%.2f)"), Vec.X, Vec.Y); }
				}
				UE_LOG(LogAshenPillar2Builder, Display, TEXT("  [NVAL] %s (%s) = %s"), *V.GetName().ToString(), *T.GetName(), *ValStr);
			}
		}
	}
}

void UAshenPillar2AssetBuilder::PoseSkeletalMeshAtTime(USkeletalMeshComponent* SkelComp, UAnimSequence* AnimSeq, float TimeSeconds)
{
	if (!SkelComp || !AnimSeq)
	{
		return;
	}
	SkelComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	SkelComp->SetAnimation(AnimSeq);
	SkelComp->SetPosition(TimeSeconds, false);
	SkelComp->Play(false);
	SkelComp->SetPosition(TimeSeconds, false);
	SkelComp->TickAnimation(0.0f, false);
	SkelComp->RefreshBoneTransforms();
	SkelComp->UpdateComponentToWorld();
	SkelComp->UpdateChildTransforms(EUpdateTransformFlags::None, ETeleportType::TeleportPhysics);
}

bool UAshenPillar2AssetBuilder::EnsureMonsterPhysicsAssets()
{
	const TCHAR* MonsterSkmPaths[] = {
		TEXT("/Game/Art/Characters/Monsters/SKM_Monster_AshHound/SKM_Monster_AshHound"),
		TEXT("/Game/Art/Characters/Monsters/SKM_Monster_HighlandTroll/SKM_Monster_HighlandTroll"),
		TEXT("/Game/Art/Characters/Monsters/SKM_Monster_VaultGuardian/SKM_Monster_VaultGuardian"),
	};

	int32 ReadyCount = 0;
	for (const TCHAR* SkmPkg : MonsterSkmPaths)
	{
		const FString AssetName = FPackageName::GetShortName(SkmPkg);
		const FString SkmObjPath = FString::Printf(TEXT("%s.%s"), SkmPkg, *AssetName);
		USkeletalMesh* SkelMesh = LoadObject<USkeletalMesh>(nullptr, *SkmObjPath);
		if (!SkelMesh)
		{
			UE_LOG(LogAshenPillar2Builder, Warning, TEXT("[PHYS] Missing SkeletalMesh: %s"), *SkmObjPath);
			continue;
		}

		const FString PaPkgName = FString::Printf(TEXT("%s_PhysicsAsset"), SkmPkg);
		const FString PaAssetName = FString::Printf(TEXT("%s_PhysicsAsset"), *AssetName);
		UPackage* Pkg = CreatePackage(*PaPkgName);
		if (!Pkg)
		{
			continue;
		}

		UPhysicsAsset* PhysAsset = FindObject<UPhysicsAsset>(Pkg, *PaAssetName);
		if (!PhysAsset)
		{
			PhysAsset = NewObject<UPhysicsAsset>(Pkg, FName(*PaAssetName), RF_Public | RF_Standalone | RF_Transactional);
			FAssetRegistryModule::AssetCreated(PhysAsset);
		}

		FPhysAssetCreateParams Params;
		Params.MinBoneSize = 6.0f;
		Params.GeomType = EFG_Sphyl;
		Params.VertWeight = EVW_DominantWeight;
		Params.bAutoOrientToBone = true;
		Params.bCreateConstraints = true;
		Params.bWalkPastSmall = true;
		Params.bBodyForAll = false;
		Params.AngularConstraintMode = ACM_Limited;

		FText ErrMsg;
		if (FPhysicsAssetUtils::CreateFromSkeletalMesh(PhysAsset, SkelMesh, Params, ErrMsg, true, false))
		{
			PhysAsset->MarkPackageDirty();
			SkelMesh->SetPhysicsAsset(PhysAsset);
			SkelMesh->MarkPackageDirty();
			UEditorAssetLibrary::SaveLoadedAsset(PhysAsset, false);
			UEditorAssetLibrary::SaveLoadedAsset(SkelMesh, false);
			if (USkeleton* Skeleton = SkelMesh->GetSkeleton())
			{
				const FReferenceSkeleton& RefSkel = Skeleton->GetReferenceSkeleton();
				for (int32 BoneIdx = 0; BoneIdx < RefSkel.GetNum(); ++BoneIdx)
				{
					const FName BName = RefSkel.GetBoneName(BoneIdx);
					const bool bIsRoot = (BoneIdx == 0) || BName == TEXT("root") || BName == TEXT("hips") || BName == TEXT("mixamorig:Hips") || BName == TEXT("pelvis");
					Skeleton->SetBoneTranslationRetargetingMode(
						BoneIdx,
						bIsRoot ? EBoneTranslationRetargetingMode::AnimationScaled : EBoneTranslationRetargetingMode::Skeleton,
						false);
				}
				Skeleton->MarkPackageDirty();
				UEditorAssetLibrary::SaveLoadedAsset(Skeleton, false);
				UE_LOG(LogAshenPillar2Builder, Display, TEXT("[RETARGET] Locked Skeleton bone translation retargeting on %s (%d bones)"), *Skeleton->GetName(), RefSkel.GetNum());
			}
			++ReadyCount;
			UE_LOG(LogAshenPillar2Builder, Display, TEXT("[PHYS] Generated & assigned %s (%d bodies)"), *PaAssetName, PhysAsset->SkeletalBodySetups.Num());
		}
		else
		{
			UE_LOG(LogAshenPillar2Builder, Error, TEXT("[PHYS] Failed creating %s: %s"), *PaAssetName, *ErrMsg.ToString());
		}
	}

	UE_LOG(LogAshenPillar2Builder, Display, TEXT("PILLAR3_MONSTER_PHYSICS_READY=%d/3"), ReadyCount);
	return ReadyCount == 3;
}

void UAshenPillar2AssetBuilder::FlushAllAssetCompilation()
{
	FAssetCompilingManager::Get().FinishAllCompilation();
	if (GShaderCompilingManager)
	{
		GShaderCompilingManager->FinishAllCompilation();
	}
	FlushRenderingCommands();
}

void UAshenPillar2AssetBuilder::StartSkeletalAnimLoop(USkeletalMeshComponent* SkelComp, UAnimSequence* AnimSeq, float StartTimeSeconds)
{
	if (!SkelComp || !AnimSeq)
	{
		return;
	}
	SkelComp->SetUpdateAnimationInEditor(true);
	SkelComp->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	SkelComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	SkelComp->PlayAnimation(AnimSeq, true);
	const float SeqLen = FMath::Max(0.01f, AnimSeq->GetPlayLength());
	SkelComp->SetPosition(FMath::Fmod(FMath::Max(0.0f, StartTimeSeconds), SeqLen), false);
	SkelComp->TickAnimation(0.0f, false);
	SkelComp->RefreshBoneTransforms();
	SkelComp->UpdateComponentToWorld();
	SkelComp->UpdateChildTransforms();
	SkelComp->MarkRenderDynamicDataDirty();

	if (AActor* Owner = SkelComp->GetOwner())
	{
		TInlineComponentArray<USkeletalMeshComponent*> AllSkels(Owner);
		for (USkeletalMeshComponent* Follower : AllSkels)
		{
			if (Follower && Follower != SkelComp && Follower->LeaderPoseComponent.Get() == SkelComp)
			{
				Follower->UpdateFollowerComponent();
				Follower->UpdateComponentToWorld();
				Follower->MarkRenderDynamicDataDirty();
			}
		}
	}
}

void UAshenPillar2AssetBuilder::AdvanceWorldForVideoCapture(UWorld* World, float DeltaSeconds)
{
	if (!World || DeltaSeconds <= 0.f)
	{
		return;
	}

	// Advance UWorld clocks & frame counter so MaterialExpressionTime AND MetaHuman GPUSkinCache
	// update on every offscreen frame (GPUSkinCache deduplicates updates when GFrameNumber is unchanged!)
	++GFrameNumber;
	++GFrameCounter;
	World->TimeSeconds += DeltaSeconds;
	World->UnpausedTimeSeconds += DeltaSeconds;
	World->RealTimeSeconds += DeltaSeconds;
	World->AudioTimeSeconds += DeltaSeconds;
	World->DeltaTimeSeconds = DeltaSeconds;
	World->DeltaRealTimeSeconds = DeltaSeconds;

	// Pump core ticker + Game TickableObjects (never recurse FTickableEditorObject::TickObjects from inside Python Executer!)
	FTSTicker::GetCoreTicker().Tick(DeltaSeconds);
	FTickableGameObject::TickObjects(World, LEVELTICK_All, false, DeltaSeconds);

	TArray<USkeletalMeshComponent*> AllTickedLeaders;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!Actor || Actor->IsActorBeingDestroyed())
		{
			continue;
		}

		// Tick flickering torches / light-anim actors cleanly without triggering player controller logic
		const FString ClassName = Actor->GetClass()->GetName();
		if (ClassName.Contains(TEXT("Torch")))
		{
			Actor->Tick(DeltaSeconds);
		}

		// Advance active Niagara components (sparks, embers, spell VFX)
		TInlineComponentArray<UNiagaraComponent*> NiagaraComps(Actor);
		for (UNiagaraComponent* NC : NiagaraComps)
		{
			if (NC && NC->IsActive())
			{
				NC->AdvanceSimulation(1, DeltaSeconds);
			}
		}

		// Advance looping SingleNode skeletal animations (Gate 3 monsters, rivals, FP Knight arms)
		TInlineComponentArray<USkeletalMeshComponent*> SkelComps(Actor);
		for (USkeletalMeshComponent* Skel : SkelComps)
		{
			if (Skel && Skel->IsVisible() && Skel->GetAnimationMode() == EAnimationMode::AnimationSingleNode && Skel->IsPlaying())
			{
				Skel->TickAnimation(DeltaSeconds, false);
				Skel->RefreshBoneTransforms();
				Skel->UpdateComponentToWorld();
				Skel->UpdateChildTransforms();
				Skel->MarkRenderDynamicDataDirty();
				AllTickedLeaders.Add(Skel);
			}
		}
	}

	// Second pass across ALL actors so multi-actor LeaderPose followers AND CopyPoseFromMesh heads stay locked!
	if (AllTickedLeaders.Num() > 0)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Actor = *It;
			if (!Actor || Actor->IsActorBeingDestroyed())
			{
				continue;
			}
			TInlineComponentArray<USkeletalMeshComponent*> SkelComps(Actor);
			for (USkeletalMeshComponent* Follower : SkelComps)
			{
				if (!Follower)
				{
					continue;
				}
				if (Follower->LeaderPoseComponent.IsValid() && AllTickedLeaders.Contains(Follower->LeaderPoseComponent.Get()))
				{
					Follower->UpdateFollowerComponent();
					Follower->UpdateComponentToWorld();
					Follower->MarkRenderDynamicDataDirty();
				}
				else if (Follower->GetAnimationMode() == EAnimationMode::AnimationBlueprint && Follower->GetAttachParent() && AllTickedLeaders.Contains(Cast<USkeletalMeshComponent>(Follower->GetAttachParent())))
				{
					Follower->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
					Follower->bEnableUpdateRateOptimizations = false;
					Follower->SetForcedLOD(1);
					Follower->SetUpdateAnimationInEditor(true);
					if (!Follower->GetAnimInstance() && Follower->GetAnimClass())
					{
						Follower->InitAnim(true);
					}
					Follower->TickAnimation(DeltaSeconds, false);
					Follower->RefreshBoneTransforms();
					Follower->UpdateComponentToWorld();
					Follower->MarkRenderDynamicDataDirty();
				}
			}
		}
	}

	World->SendAllEndOfFrameUpdates();
}

bool UAshenPillar2AssetBuilder::UpsertSkeletalMeshSocket(
	USkeletalMesh* Mesh,
	FName SocketName,
	FName BoneName,
	FVector RelativeLocation,
	FRotator RelativeRotation,
	FVector RelativeScale)
{
	if (!Mesh || SocketName.IsNone() || BoneName.IsNone())
	{
		return false;
	}

	USkeleton* Skeleton = Mesh->GetSkeleton();
	if (!Skeleton)
	{
		return false;
	}

	Skeleton->Modify();
	USkeletalMeshSocket* SkelSock = Skeleton->FindSocket(SocketName);
	if (!SkelSock)
	{
		SkelSock = NewObject<USkeletalMeshSocket>(Skeleton, SocketName);
		SkelSock->SocketName = SocketName;
		Skeleton->Sockets.Add(SkelSock);
	}
	SkelSock->BoneName = BoneName;
	SkelSock->RelativeLocation = RelativeLocation;
	SkelSock->RelativeRotation = RelativeRotation;
	SkelSock->RelativeScale = RelativeScale;
	Skeleton->MarkPackageDirty();

	// Also sync any mesh-level override socket if present, or remove duplicates so Skeleton socket is authoritative
	Mesh->Modify();
	if (USkeletalMeshSocket* MeshSock = Mesh->FindSocket(SocketName))
	{
		MeshSock->BoneName = BoneName;
		MeshSock->RelativeLocation = RelativeLocation;
		MeshSock->RelativeRotation = RelativeRotation;
		MeshSock->RelativeScale = RelativeScale;
	}
	Mesh->RebuildSocketMap();
	Mesh->MarkPackageDirty();
	return Mesh->FindSocket(SocketName) != nullptr;
}

bool UAshenPillar2AssetBuilder::AssignSkeletalMeshSkeleton(USkeletalMesh* Mesh, USkeleton* NewSkeleton)
{
	if (!Mesh || !NewSkeleton)
	{
		return false;
	}
	Mesh->Modify();
	Mesh->SetSkeleton(NewSkeleton);
	Mesh->RebuildSocketMap();
	Mesh->MarkPackageDirty();
	return Mesh->GetSkeleton() == NewSkeleton;
}

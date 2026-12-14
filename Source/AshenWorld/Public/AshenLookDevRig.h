// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AshenLookDevRig.generated.h"

class AAshenEnemyCharacter;
class AAshenTorchActor;
class ADirectionalLight;
class AExponentialHeightFog;
class APointLight;
class APostProcessVolume;
class ASkyAtmosphere;
class ASkyLight;
class AStaticMeshActor;
class SWidget;
class UPointLightComponent;
class USceneComponent;

/**
 * Single Floor 1 lighting & post-process preset (Layer 2 of the Color & Value Bible).
 * Serializes 1:1 with Config/LookDev/Floor1_ArtDirection_Presets.json.
 */
USTRUCT(BlueprintType)
struct ASHENWORLD_API FAshenLookDevPreset
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Identity")
	FString PresetId = TEXT("Floor1_MoodB_SubterraneanDungeon");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Identity")
	FString DisplayName = TEXT("Mood B: Subterranean Dungeon");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Identity")
	FString MoodLayer = TEXT("MoodB_Dungeon");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Exterior")
	bool bOpenSkyRoof = false;

	// --- Exposure & ACES Filmic ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Exposure")
	float ExposureBias = 0.10f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Exposure")
	float FilmSlope = 0.86f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Exposure")
	float FilmToe = 0.46f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Exposure")
	float AmbientOcclusionIntensity = 0.72f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Exposure")
	float BloomIntensity = 0.34f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Exposure")
	float BloomThreshold = 1.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Exposure")
	float VignetteIntensity = 0.32f;

	// --- Color Grading (Notch B Warm/Cool Complement DNA) ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Color")
	float WhiteTempK = 6500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Color")
	float WhiteTint = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Color")
	float GlobalSaturation = 0.98f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Color")
	float GlobalContrast = 1.02f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Color")
	float ShadowCoolness = 0.10f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Color")
	float HighlightWarmth = 0.02f;

	// Chromatic shadow lift applied via ColorOffsetShadows (never multiplies dead-black 0.0 to zero)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Color")
	FLinearColor ShadowTintColor = FLinearColor(0.286f, 0.571f, 1.000f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Color")
	float ShadowOffsetStrength = 0.0f;

	// --- Atmosphere & Volumetric Fog ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Fog")
	float FogDensity = 0.014f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Fog")
	float FogStartDistanceCm = 110.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Fog")
	float VolumetricExtinction = 1.55f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Fog")
	float VolumetricScattering = 0.66f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Fog")
	float FogInscatterBrightness = 0.016f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Fog")
	FLinearColor FogInscatterColor = FLinearColor(0.008f, 0.016f, 0.024f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Fog")
	FLinearColor DirectionalInscatterColor = FLinearColor(0.f, 0.f, 0.f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Fog")
	float DirectionalInscatterExponent = 6.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Fog")
	float DirectionalInscatterStartDistCm = 900.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Fog")
	float SkyMieScatteringScale = 0.003996f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Fog")
	float SkyMieAnisotropy = 0.80f;

	// --- Key Lights (Mood B Torches & Seepage / Mood A Sun & Sky) ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Lights")
	float TorchIntensityScale = 1.00f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Lights")
	float TorchTemperatureK = 2400.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Lights")
	float TorchVolScatterScale = 1.00f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Lights")
	float ColdSeepageCd = 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Lights")
	FLinearColor ColdSeepageColor = FLinearColor(0.22f, 0.48f, 0.74f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Lights")
	float SunIntensityLux = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Lights")
	float SunPitchDeg = -26.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Lights")
	float SunYawDeg = -38.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Lights")
	float SunTemperatureK = 5800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Lights")
	float SkyLightIntensity = 0.14f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Lights")
	FLinearColor SkyLightColor = FLinearColor(0.84f, 0.91f, 1.0f, 1.f);

	static TArray<FAshenLookDevPreset> MakeBuiltInDefaults();
};

/**
 * Live PIE Look-Dev Controller & Toggleable Slate Slider Panel ([F6] or [L]) for /Game/Maps/L_DungeonGym.
 * Drives PostProcessVolume, ExponentialHeightFog, AAshenTorchActors, ColdSeepage fill,
 * and Mood A Highland Overland Sun/Sky + Roof Lift in real time, with JSON preset persistence.
 */
UCLASS(Blueprintable)
class ASHENWORLD_API AAshenLookDevRig : public AActor
{
	GENERATED_BODY()

public:
	AAshenLookDevRig();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;

	UFUNCTION(BlueprintCallable, Category = "Ashen|LookDev")
	static FString GetDefaultPresetsFilePath();

	UFUNCTION(BlueprintCallable, Category = "Ashen|LookDev")
	void RefreshSceneTargets();

	UFUNCTION(BlueprintCallable, Category = "Ashen|LookDev")
	bool LoadPresetsFromJson(const FString& FilePath);

	UFUNCTION(BlueprintCallable, Category = "Ashen|LookDev")
	bool SavePresetsToJson(const FString& FilePath, bool bWriteTimestampedBackup = true);

	UFUNCTION(BlueprintCallable, Category = "Ashen|LookDev")
	bool SelectPresetById(const FString& PresetId);

	UFUNCTION(BlueprintCallable, Category = "Ashen|LookDev")
	bool SelectPresetByIndex(int32 Index);

	UFUNCTION(BlueprintCallable, Category = "Ashen|LookDev")
	void ApplyCurrentPreset();

	UFUNCTION(BlueprintCallable, Category = "Ashen|LookDev")
	void ResetCurrentPresetToDefault();

	UFUNCTION(BlueprintCallable, Category = "Ashen|LookDev")
	void SetPanelOpen(bool bOpen);

	UFUNCTION(BlueprintCallable, Category = "Ashen|LookDev")
	void TogglePanel();

	UFUNCTION(BlueprintPure, Category = "Ashen|LookDev")
	bool IsPanelOpen() const { return bPanelOpen; }

	UFUNCTION(BlueprintCallable, Category = "Ashen|LookDev")
	void WarpPlayerToViewpoint(int32 ViewpointIndex);

	UFUNCTION(BlueprintCallable, Category = "Ashen|LookDev")
	void SetRivalAIFrozen(bool bFrozen);

	UFUNCTION(BlueprintPure, Category = "Ashen|LookDev")
	bool IsRivalAIFrozen() const { return bRivalAIFrozen; }

	UFUNCTION(BlueprintPure, Category = "Ashen|LookDev")
	int32 GetActivePresetIndex() const { return ActivePresetIndex; }

	UFUNCTION(BlueprintPure, Category = "Ashen|LookDev")
	FString GetLastStatusMessage() const { return LastStatusMessage; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashen|LookDev")
	TArray<FAshenLookDevPreset> Presets;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashen|LookDev")
	int32 ActivePresetIndex = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashen|LookDev")
	bool bMountViewportUI = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ashen|LookDev")
	TObjectPtr<USceneComponent> RigRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ashen|LookDev")
	TObjectPtr<UPointLightComponent> BuiltInColdSeepageLight;

	FAshenLookDevPreset* GetActivePresetMutable();
	const FAshenLookDevPreset* GetActivePreset() const;

private:
	struct FTorchBaseline
	{
		float IntensityCd = 20.f;
		float TemperatureK = 2040.f;
		float VolumetricScatter = 1.35f;
	};

	void MountViewportWidgets();
	void UnmountViewportWidgets();
	void ApplyPostProcess(const FAshenLookDevPreset& P);
	void ApplyFog(const FAshenLookDevPreset& P);
	void ApplyLightsAndRoof(const FAshenLookDevPreset& P);

	TWeakObjectPtr<APostProcessVolume> CachedPostProcess;
	TWeakObjectPtr<AExponentialHeightFog> CachedFog;
	TWeakObjectPtr<ADirectionalLight> CachedSunLight;
	TWeakObjectPtr<ASkyLight> CachedSkyLight;
	TWeakObjectPtr<ASkyAtmosphere> CachedSkyAtmosphere;
	TWeakObjectPtr<APointLight> CachedColdSeepageLight;

	TMap<TWeakObjectPtr<AAshenTorchActor>, FTorchBaseline> TorchBaselines;
	TArray<TWeakObjectPtr<AStaticMeshActor>> ExteriorRoofActors;

	bool bTargetsDiscovered = false;
	bool bPanelOpen = false;
	bool bRivalAIFrozen = false;
	FString LastStatusMessage = TEXT("Ready — Press [F6] or [L] to dial Floor 1 presets");

	TSharedPtr<SWidget> StatusPillWidget;
	TSharedPtr<SWidget> LookDevPanelWidget;
};

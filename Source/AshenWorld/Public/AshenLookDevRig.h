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

/**
 * Single Floor 1 lighting & post-process preset (Layer 2 of the Color & Value Bible).
 * Serializes 1:1 with Config/LookDev/Floor1_ArtDirection_Presets.json.
 *
 * Member initializers equal exact v1 fallback behavior so older v1 JSON backups that omit v2
 * fields deserialize identically without a redundant override block in PresetFromJson (S1).
 * Live defaults live in Config/LookDev/Floor1_ArtDirection_Presets.json; Reset uses MakeBuiltInDefaults().
 */
USTRUCT(BlueprintType)
struct ASHENWORLD_API FAshenLookDevPreset
{
	GENERATED_BODY()

	// Shared slider & Apply clamp bounds (S2, N3, N5)
	static constexpr float MinSunPitchDeg = -75.0f;
	static constexpr float MaxSunPitchDeg = -3.0f;
	static constexpr float MinSunTempK = 2400.0f;
	static constexpr float MaxSunTempK = 9500.0f;
	static constexpr float MaxShadowOffsetStrength = 0.025f;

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
	float FilmSlope = 0.90f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Exposure")
	float FilmToe = 0.56f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Exposure")
	float AmbientOcclusionIntensity = 0.78f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Exposure")
	float BloomIntensity = 0.30f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Exposure")
	float BloomThreshold = 1.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Exposure")
	float VignetteIntensity = 0.36f;

	// --- Color Grading (Notch B Warm/Cool Complement DNA) ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Color")
	float WhiteTempK = 6500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Color")
	float WhiteTint = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Color")
	float GlobalSaturation = 0.96f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Color")
	float GlobalContrast = 1.02f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Color")
	float ShadowCoolness = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Color")
	float HighlightWarmth = 0.02f;

	// Optional shadow offset (kept at 0.0 in canonical Notch B presets; cool shadow chroma comes from physical bounce/fill)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Color")
	FLinearColor ShadowTintColor = FLinearColor(0.286f, 0.571f, 1.000f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Color")
	float ShadowOffsetStrength = 0.0f;

	// --- Atmosphere & Volumetric Fog ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Fog")
	float FogDensity = 0.019f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Fog")
	float FogStartDistanceCm = 90.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Fog")
	float VolumetricExtinction = 1.80f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Fog")
	float VolumetricScattering = 0.66f;

	// Legacy v1 read-only fallback field (only read when v1 JSON omits fog_inscatter_color; not written to v2 JSON)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Fog")
	float FogInscatterBrightness = 0.016f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Fog")
	FLinearColor FogInscatterColor = FLinearColor(0.008f, 0.015f, 0.026f, 1.f);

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
	float TorchTemperatureK = 2040.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Lights")
	float TorchVolScatterScale = 1.00f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Lights")
	float ColdSeepageCd = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Lights")
	FLinearColor ColdSeepageColor = FLinearColor(0.14f, 0.44f, 0.82f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Lights")
	float SunIntensityLux = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Lights")
	float SunPitchDeg = -26.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Lights")
	float SunYawDeg = -38.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Lights")
	float SunTemperatureK = 5800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LookDev|Lights")
	float SkyLightIntensity = 0.0f;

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

	/** Names of the WarpPlayerToViewpoint indices (0..N-1); the review hub manifest refers to viewpoints by name. */
	static const TArray<FString>& GetViewpointNames();

	/** Index of a viewpoint name (case-insensitive), or INDEX_NONE. */
	static int32 FindViewpointIndexByName(const FString& Name);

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

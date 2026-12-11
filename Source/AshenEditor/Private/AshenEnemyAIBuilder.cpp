// Copyright Ashen Spire. All Rights Reserved.

#include "AshenEnemyAIBuilder.h"

#include "AshenCombatDirectorSubsystem.h"
#include "AshenEnemyArchetype.h"
#include "AshenEnemyStateTree.h"
#include "AshenEnemyVisualProfile.h"
#include "AshenGameplayTags.h"
#include "AshenGoreTypes.h"
#include "AshenLootTypes.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Builders/CubeBuilder.h"
#include "Components/BrushComponent.h"
#include "Components/StateTreeAIComponentSchema.h"
#include "Engine/DataTable.h"
#include "Engine/Polys.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "Model.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "NavigationSystem.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "StateTree.h"
#include "StateTreeCompilerLog.h"
#include "StateTreeEditingSubsystem.h"
#include "StateTreeEditorData.h"
#include "StateTreeState.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogAshenEnemyAIBuilder, Log, All);

namespace AshenEnemyAIBuilderInternal
{
	static constexpr const TCHAR* DataDir = TEXT("/Game/Data/AI");
	static constexpr const TCHAR* StateTreeName = TEXT("ST_Ashen_HumanoidCombat");

	bool SaveAssetPackage(UObject* Asset)
	{
		UPackage* Pkg = Asset ? Asset->GetOutermost() : nullptr;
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
			UE_LOG(LogAshenEnemyAIBuilder, Error, TEXT("Failed to save package %s"), *Pkg->GetName());
		}
		return bSaved;
	}

	template <typename T>
	T* LoadOrCreateAsset(const TCHAR* AssetName)
	{
		const FString PkgPath = FString::Printf(TEXT("%s/%s"), DataDir, AssetName);
		const FString ObjPath = FString::Printf(TEXT("%s.%s"), *PkgPath, AssetName);
		T* Asset = FPackageName::DoesPackageExist(PkgPath) ? LoadObject<T>(nullptr, *ObjPath) : nullptr;
		if (!Asset)
		{
			UPackage* Pkg = CreatePackage(*PkgPath);
			if (!Pkg)
			{
				UE_LOG(LogAshenEnemyAIBuilder, Error, TEXT("CreatePackage failed for %s"), *PkgPath);
				return nullptr;
			}
			Asset = NewObject<T>(Pkg, AssetName, RF_Public | RF_Standalone | RF_Transactional);
			if (Asset)
			{
				FAssetRegistryModule::AssetCreated(Asset);
			}
		}
		return Asset;
	}

	/** Resets every UAshenEnemyArchetype-declared property to the class default so re-runs are idempotent. */
	void ResetArchetypeToClassDefaults(UAshenEnemyArchetype* Arch)
	{
		const UAshenEnemyArchetype* CDO = GetDefault<UAshenEnemyArchetype>();
		for (TFieldIterator<FProperty> It(UAshenEnemyArchetype::StaticClass(), EFieldIteratorFlags::ExcludeSuper); It; ++It)
		{
			It->CopyCompleteValue_InContainer(Arch, CDO);
		}
	}

	FAshenArchetypeAttack MakeAttack(const FGameplayTag& Tag, EAshenTokenKind Kind, float MinCm, float MaxCm, float Weight = 1.f,
		bool bGapCloser = false, bool bRequiresOpening = false, float ConeDeg = 45.f, float CooldownSec = 1.0f,
		float FriendlyFireSplashCm = 0.f, float ProjectileCorridorCm = 0.f, bool bRequiresClearSightline = false)
	{
		FAshenArchetypeAttack Atk;
		Atk.AttackTag = Tag;
		Atk.TokenKind = Kind;
		Atk.RangeMinCm = MinCm;
		Atk.RangeMaxCm = MaxCm;
		Atk.SelectionWeight = Weight;
		Atk.bIsGapCloser = bGapCloser;
		Atk.bRequiresOpening = bRequiresOpening;
		Atk.ConeHalfAngleDeg = ConeDeg;
		Atk.CooldownSec = CooldownSec;
		Atk.FriendlyFireSplashRadiusCm = FriendlyFireSplashCm;
		Atk.ProjectileCorridorRadiusCm = ProjectileCorridorCm;
		Atk.bRequiresClearSightline = bRequiresClearSightline;
		return Atk;
	}

	void SetPoise(UAshenEnemyArchetype* A, bool bLightFlinch, int32 Budget, float WindowSec, float PoiseSec)
	{
		A->PoisePolicy.bFlinchesOnLight = bLightFlinch;
		A->PoisePolicy.MaxConsecutiveFlinches = Budget;
		A->PoisePolicy.FlinchWindowSec = WindowSec;
		A->PoisePolicy.PoiseSec = PoiseSec;
	}

	void SetVitals(UAshenEnemyArchetype* A, float HP, float Posture, float Regen, float Stamina, float Str, float Dex,
		float Walk, float Chase, float AtkSpeed, float Dmg, float PostureDmg, float BreakSec)
	{
		A->MaxHealth = HP;
		A->MaxPosture = Posture;
		A->PostureRegen = Regen;
		A->MaxStamina = Stamina;
		A->Strength = Str;
		A->Dexterity = Dex;
		A->WalkSpeed = Walk;
		A->ChaseSpeed = Chase;
		A->AttackSpeedScale = AtkSpeed;
		A->DamageMultiplier = Dmg;
		A->PostureDamageMultiplier = PostureDmg;
		A->PostureBreakDuration = BreakSec;
	}

	void SetTemperament(UAshenEnemyArchetype* A, float Aggression, float Defense, float Combo, int32 MaxCombo, float Feint,
		float GapCloser, float Block, float Dodge, float PressurePerFlinch)
	{
		A->Aggression = Aggression;
		A->Defense = Defense;
		A->ComboWeight = Combo;
		A->MaxComboLength = MaxCombo;
		A->FeintWeight = Feint;
		A->GapCloserWeight = GapCloser;
		A->BlockWeight = Block;
		A->DodgeWeight = Dodge;
		A->PressureBlockChancePerFlinch = PressurePerFlinch;
	}

	void ConfigureFrontliner(UAshenEnemyArchetype* A)
	{
		using namespace AshenGameplayTags;
		A->DisplayName = TEXT("RIVAL KNIGHT");
		A->EnemyRole = EAshenEnemyRole::RivalSwordsman;
		A->RoleTag = AI_Role_Frontliner;
		A->PreferredSlot = EAshenSlotKind::Front;
		A->PreferredSpacingMinCm = 140.f;
		A->PreferredSpacingMaxCm = 220.f;
		SetTemperament(A, 0.68f, 0.62f, 0.55f, 3, 0.25f, 0.60f, 0.80f, 0.f, 0.30f);
		A->ReactionDelayMinSec = 0.20f;
		A->ReactionDelayMaxSec = 0.34f;
		A->Courage = 0.9f;
		A->bUsesHumanSquadBarks = true;
		A->LootTable = TSoftObjectPtr<UAshenLootTableDataAsset>(FSoftObjectPath(UAshenLootTableDataAsset::RivalClimberPath));
		A->TellLeadSec = 0.42f;
		SetPoise(A, true, 2, 2.0f, 1.2f);
		SetVitals(A, 108.f, 85.f, 9.f, 100.f, 12.f, 13.f, 185.f, 285.f, 1.00f, 1.25f, 1.18f, 2.0f);
		A->bShowHelm = true;
		A->bUseArmorTint = true;
		A->ArmorTint = FLinearColor(0.56f, 0.58f, 0.62f, 1.f);
		A->TrimTint = FLinearColor(0.76f, 0.60f, 0.30f, 1.f);
		A->Attacks = {
			MakeAttack(Combat_Attack_SlashRight, EAshenTokenKind::Light, 0.f, 195.f, 1.0f),
			MakeAttack(Combat_Attack_SlashLeft,  EAshenTokenKind::Light, 0.f, 195.f, 0.8f),
			MakeAttack(Combat_Attack_Overhead,   EAshenTokenKind::Heavy, 0.f, 185.f, 0.6f),
			MakeAttack(Combat_Attack_Thrust,     EAshenTokenKind::Light, 0.f, 195.f, 0.5f),
			// Frontliner gap-closer: upright armored AM_Enemy3P_Thrust lunge (195..330 cm, 4.5 s cooldown; distinct from Skirmisher DashAttack).
			MakeAttack(Combat_Attack_Thrust,     EAshenTokenKind::Light, 195.f, 330.f, 1.0f, true, false, 45.f, 4.5f)
		};
	}

	void ConfigureSkirmisher(UAshenEnemyArchetype* A)
	{
		using namespace AshenGameplayTags;
		A->DisplayName = TEXT("RIVAL DUELIST");
		A->EnemyRole = EAshenEnemyRole::RivalSwordsman;
		A->RoleTag = AI_Role_Skirmisher;
		A->PreferredSlot = EAshenSlotKind::Flank;
		A->PreferredSpacingMinCm = 160.f;
		A->PreferredSpacingMaxCm = 260.f;
		SetTemperament(A, 0.82f, 0.38f, 0.70f, 3, 0.45f, 0.75f, 0.55f, 0.30f, 0.25f);
		A->ReactionDelayMinSec = 0.18f;
		A->ReactionDelayMaxSec = 0.30f;
		A->Courage = 0.75f;
		A->bUsesHumanSquadBarks = true;
		A->bUseWideFlankOrbit = true;
		A->LootTable = TSoftObjectPtr<UAshenLootTableDataAsset>(FSoftObjectPath(UAshenLootTableDataAsset::RivalClimberPath));
		A->TellLeadSec = 0.40f;
		SetPoise(A, true, 2, 2.0f, 1.0f);
		SetVitals(A, 92.f, 70.f, 8.f, 110.f, 11.f, 16.f, 250.f, 395.f, 1.10f, 1.10f, 1.00f, 1.9f);
		A->MeshScale = 0.97f;
		A->bShowHelm = true;
		A->bUseArmorTint = true;
		A->ArmorTint = FLinearColor(0.38f, 0.33f, 0.28f, 1.f);
		A->TrimTint = FLinearColor(0.72f, 0.52f, 0.26f, 1.f);
		A->Attacks = {
			MakeAttack(Combat_Attack_SlashRight, EAshenTokenKind::Light, 0.f, 190.f, 1.0f),
			MakeAttack(Combat_Attack_SlashLeft,  EAshenTokenKind::Light, 0.f, 190.f, 1.0f),
			MakeAttack(Combat_Attack_Thrust,     EAshenTokenKind::Light, 0.f, 195.f, 0.7f),
			// TargetOpened follow-up: the heavy punish only fires into an opening (stagger / recovery / squad event).
			MakeAttack(Combat_Attack_Overhead,   EAshenTokenKind::Heavy, 0.f, 185.f, 1.5f, false, true),
			// Skirmisher signature flanking gap-closer: AM_Enemy3P_DashAttack (320..560 cm, 5.0 s cooldown; gated off-center in squads).
			MakeAttack(Combat_Attack_DashAttack, EAshenTokenKind::Light, 320.f, 560.f, 1.0f, true, false, 45.f, 5.0f)
		};
	}

	void ConfigureFireballMage(UAshenEnemyArchetype* A)
	{
		using namespace AshenGameplayTags;
		A->DisplayName = TEXT("RIVAL PYROMANCER");
		A->EnemyRole = EAshenEnemyRole::RivalPyromancer;
		A->RoleTag = AI_Role_Ranged;
		A->PreferredSlot = EAshenSlotKind::Ranged;
		A->PreferredSpacingMinCm = 600.f;
		A->PreferredSpacingMaxCm = 1100.f;
		SetTemperament(A, 0.55f, 0.25f, 0.f, 1, 0.f, 0.f, 0.35f, 0.20f, 0.20f);
		A->ReactionDelayMinSec = 0.22f;
		A->ReactionDelayMaxSec = 0.38f;
		A->Courage = 0.6f;
		A->bUsesHumanSquadBarks = true;
		A->LootTable = TSoftObjectPtr<UAshenLootTableDataAsset>(FSoftObjectPath(UAshenLootTableDataAsset::RivalClimberPath));
		A->TellLeadSec = 0.42f;
		SetPoise(A, true, 2, 2.0f, 1.2f);
		SetVitals(A, 92.f, 68.f, 8.f, 100.f, 10.f, 14.f, 285.f, 355.f, 1.05f, 1.15f, 1.05f, 2.1f);
		A->bIsRangedCaster = true;
		A->RangedCastMinCm = 400.f;
		A->RangedCastMaxCm = 1200.f;
		A->RushDistanceCm = 400.f;
		A->RangedCastCooldownMinSec = 3.2f;
		A->RangedCastCooldownMaxSec = 4.6f;
		A->bRespectsFriendlyFire = true;
		A->bShowHelm = true;
		A->bUseArmorTint = false; // dedicated MI_Ashen_RivalPyroArmor on all slots
		A->ArmorTint = FLinearColor(0.28f, 0.11f, 0.10f, 1.f);
		A->TrimTint = FLinearColor(0.86f, 0.42f, 0.14f, 1.f);
		A->Attacks = {
			// AoE Fireball (preferred when target is isolated): 165 cm blast + 50 cm capsule margin = 215 cm splash, 90 cm corridor.
			MakeAttack(Skill_Elementalist_Fireball, EAshenTokenKind::Special, 400.f, 1200.f, 1.0f,  false, false, 30.f, 3.2f, 215.f, 90.f, true),
			// Single-target Fire Bolt (ally-safe fallback when allies are in melee; still requires an open 75 cm sightline corridor).
			MakeAttack(Skill_Elementalist_FireBolt, EAshenTokenKind::Special, 350.f, 1200.f, 0.75f, false, false, 25.f, 2.6f, 0.f,   75.f, true)
		};
	}

	void ConfigurePackSwarmer(UAshenEnemyArchetype* A)
	{
		using namespace AshenGameplayTags;
		A->DisplayName = TEXT("ASH HOUND");
		A->EnemyRole = EAshenEnemyRole::PackSwarmer;
		A->RoleTag = AI_Role_Skirmisher;
		A->PreferredSlot = EAshenSlotKind::Flank;
		A->PreferredSpacingMinCm = 110.f;
		A->PreferredSpacingMaxCm = 180.f;
		SetTemperament(A, 0.95f, 0.10f, 0.60f, 2, 0.f, 0.40f, 0.f, 0.f, 0.f);
		A->ReactionDelayMinSec = 0.18f;
		A->ReactionDelayMaxSec = 0.30f;
		A->Courage = 0.55f;
		A->bCanUseFrontSlotsAsFallback = true;
		A->LootTable = TSoftObjectPtr<UAshenLootTableDataAsset>(FSoftObjectPath(UAshenLootTableDataAsset::Floor1BeastPath));
		A->TellLeadSec = 0.38f;
		SetPoise(A, true, 3, 2.0f, 1.2f);
		SetVitals(A, 52.f, 38.f, 6.f, 100.f, 9.f, 15.f, 350.f, 475.f, 1.08f, 0.90f, 0.85f, 2.1f);
		A->bShowHelm = false;
		A->bUseArmorTint = false;
		A->Attacks = {
			MakeAttack(Combat_Attack_SlashRight, EAshenTokenKind::Light, 0.f, 178.f, 1.0f),
			MakeAttack(Combat_Attack_Thrust,     EAshenTokenKind::Light, 0.f, 178.f, 1.0f),
			MakeAttack(Combat_Attack_SlashLeft,  EAshenTokenKind::Light, 0.f, 178.f, 1.0f),
			MakeAttack(Combat_Attack_Overhead,   EAshenTokenKind::Heavy, 0.f, 178.f, 0.5f),
			MakeAttack(Combat_Attack_Thrust,     EAshenTokenKind::Light, 178.f, 300.f, 1.0f, true)
		};
	}

	void ConfigureHeavyBrute(UAshenEnemyArchetype* A)
	{
		using namespace AshenGameplayTags;
		A->DisplayName = TEXT("HIGHLAND TROLL");
		A->EnemyRole = EAshenEnemyRole::HeavyBrute;
		A->RoleTag = AI_Role_Frontliner;
		A->VisualProfile = TSoftObjectPtr<UAshenEnemyVisualProfile>(FSoftObjectPath(UAshenEnemyVisualProfile::HighlandTrollPath));
		A->LootTable = TSoftObjectPtr<UAshenLootTableDataAsset>(FSoftObjectPath(UAshenLootTableDataAsset::HighlandTrollPath));
		A->PreferredSlot = EAshenSlotKind::Front;
		A->PreferredSpacingMinCm = 175.f;
		A->PreferredSpacingMaxCm = 250.f;
		SetTemperament(A, 0.86f, 0.f, 0.58f, 2, 0.f, 0.78f, 0.f, 0.f, 0.f);
		A->ReactionDelayMinSec = 0.22f;
		A->ReactionDelayMaxSec = 0.34f;
		A->Courage = 1.0f;
		A->bUsesHumanSquadBarks = false;
		A->bUsesFeralPackRoar = true;
		A->bChecksPackMorale = false;
		A->TellLeadSec = 0.56f;
		SetPoise(A, false, 0, 2.0f, 1.4f); // only heavies, guard-breaks and posture breaks stagger a troll
		SetVitals(A, 210.f, 150.f, 9.f, 140.f, 18.f, 9.f, 195.f, 315.f, 0.88f, 1.45f, 1.55f, 2.5f);
		A->MeshScale = 1.0f; // 232 cm native scale
		A->bShowHelm = false;
		A->bUseArmorTint = false;
		// Pure rage-bound beast kit: crushing maul ground-slam, close-range earth-shaking Foot Stomp, wide maul haymakers, and leaping smash gap-closer.
		A->Attacks = {
			MakeAttack(Combat_Attack_Overhead,   EAshenTokenKind::Heavy, 0.f,   255.f, 1.45f, false, false, 50.f, 1.6f),
			MakeAttack(Combat_Attack_Thrust,     EAshenTokenKind::Heavy, 0.f,   205.f, 1.25f, false, false, 95.f, 3.4f), // Close-range Foot Stomp (shockwave + shake!)
			MakeAttack(Combat_Attack_SlashRight, EAshenTokenKind::Light, 0.f,   245.f, 1.15f, false, false, 55.f, 1.0f),
			MakeAttack(Combat_Attack_SlashLeft,  EAshenTokenKind::Light, 0.f,   245.f, 1.05f, false, false, 55.f, 1.0f),
			// Ferocious leaping overhead maul smash gap-closer (250..460 cm)
			MakeAttack(Combat_Attack_DashAttack, EAshenTokenKind::Heavy, 250.f, 460.f, 1.15f, true,  false, 45.f, 4.8f)
		};
	}

	void ConfigureDungeonMiniBoss(UAshenEnemyArchetype* A)
	{
		using namespace AshenGameplayTags;
		A->DisplayName = TEXT("CAIRN VAULT GUARDIAN");
		A->EnemyRole = EAshenEnemyRole::DungeonMiniBoss;
		A->RoleTag = AI_Role_Frontliner;
		A->PreferredSlot = EAshenSlotKind::Front;
		A->PreferredSpacingMinCm = 190.f;
		A->PreferredSpacingMaxCm = 270.f;
		SetTemperament(A, 0.85f, 0.f, 0.85f, 3, 0.25f, 0.30f, 0.f, 0.f, 0.f);
		A->ReactionDelayMinSec = 0.22f;
		A->ReactionDelayMaxSec = 0.36f;
		A->Courage = 1.0f;
		A->LootTable = TSoftObjectPtr<UAshenLootTableDataAsset>(FSoftObjectPath(UAshenLootTableDataAsset::Floor1BeastPath));
		A->TellLeadSec = 0.50f;
		SetPoise(A, false, 0, 2.0f, 1.2f);
		SetVitals(A, 275.f, 180.f, 11.f, 160.f, 19.f, 13.f, 205.f, 285.f, 0.96f, 1.72f, 1.68f, 2.3f);
		A->bShowHelm = false;
		A->bUseArmorTint = false;
		A->Attacks = {
			MakeAttack(Combat_Attack_SlashRight, EAshenTokenKind::Light, 0.f, 260.f, 1.0f),
			MakeAttack(Combat_Attack_Overhead,   EAshenTokenKind::Heavy, 0.f, 270.f, 1.0f),
			MakeAttack(Combat_Attack_Thrust,     EAshenTokenKind::Light, 0.f, 280.f, 1.0f),
			MakeAttack(Combat_Attack_SlashLeft,  EAshenTokenKind::Light, 0.f, 260.f, 1.0f),
			MakeAttack(Combat_Attack_Thrust,     EAshenTokenKind::Light, 280.f, 400.f, 1.0f, true)
		};
	}

	bool BuildGoblinVisualProfile()
	{
		UAshenEnemyVisualProfile* VP = LoadOrCreateAsset<UAshenEnemyVisualProfile>(TEXT("VP_Ashen_Goblin_Floor1"));
		if (!VP)
		{
			UE_LOG(LogAshenEnemyAIBuilder, Error, TEXT("ENEMY_AI_VISUAL_PROFILE_FAIL VP_Ashen_Goblin_Floor1"));
			return false;
		}
		VP->Modify();
		VP->SkeletalMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/Art/Characters/Monsters/Goblin_Floor1/SKM_Monster_Goblin_Floor1.SKM_Monster_Goblin_Floor1")));
		VP->AnimBlueprintClass = TSoftClassPtr<UAnimInstance>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/ABP_Ashen_Goblin.ABP_Ashen_Goblin_C")));
		VP->CapsuleRadiusCm = 32.f;
		VP->CapsuleHalfHeightCm = 72.f;
		VP->MeshZOffsetCm = -72.f;
		VP->MeshYawDeg = -90.f;
		VP->PrimaryWeaponMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_GoblinCleaver_01.SM_Weapon_GoblinCleaver_01")));
		VP->AlternateWeaponMeshes.Reset();
		VP->AlternateWeaponMeshes.Add(TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_GoblinShiv_01.SM_Weapon_GoblinShiv_01"))));
		VP->WeaponSocketName = TEXT("weapon_r_socket");
		VP->WeaponBladeLengthCm = 44.f;
		VP->WeaponReachCm = 145.f;
		VP->WeaponSweepRadiusCm = 24.f;
		VP->BaseLightDamage = 15.f;
		VP->BaseHeavyDamage = 24.f;
		VP->BasePostureDamage = 18.f;
		VP->MinReadableWindupSec = 0.42f;
		VP->bUsesRootMotionMontages = true;
		VP->bHasMetalArmor = false;
		VP->bHasMetalHelm = false;

		VP->AttackMontages.Reset();
		VP->AttackMontages.Add(EAshenAttackVector::SlashRight, TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_SlashRight.AM_Goblin_SlashRight"))));
		VP->AttackMontages.Add(EAshenAttackVector::SlashLeft,  TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_SlashLeft.AM_Goblin_SlashLeft"))));
		VP->AttackMontages.Add(EAshenAttackVector::Overhead,   TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Overhead.AM_Goblin_Overhead"))));
		VP->AttackMontages.Add(EAshenAttackVector::Thrust,     TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Thrust.AM_Goblin_Thrust"))));
		// Use grounded forward-facing BeastPounce (end_yaw=+2.8 deg) instead of spinning DashAttack (-75 deg) / LeapAttack (-88 deg)
		// so opening gap-closers never teleport or leave goblins staring sideways!
		VP->AttackMontages.Add(EAshenAttackVector::DashAttack, TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_BeastPounce.AM_Goblin_BeastPounce"))));

		// Optional A3 Branch 3 extra 1H slash & lunge montage variants (only forward-ending clips with |end_yaw| <= 15 deg!)
		VP->AdditionalAttackMontages.Reset();
		auto TryBindVariant = [&](EAshenAttackVector Vec, const TCHAR* PkgPath, const TCHAR* ObjPath)
		{
			if (FPackageName::DoesPackageExist(PkgPath))
			{
				VP->AdditionalAttackMontages.FindOrAdd(Vec).Variants.Add(TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(ObjPath)));
			}
		};
		TryBindVariant(EAshenAttackVector::SlashRight, TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_SlashRight_Alt"), TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_SlashRight_Alt.AM_Goblin_SlashRight_Alt"));
		TryBindVariant(EAshenAttackVector::Overhead,   TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Overhead_Alt"),   TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Overhead_Alt.AM_Goblin_Overhead_Alt"));
		TryBindVariant(EAshenAttackVector::Thrust,     TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_ShivStab"),       TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_ShivStab.AM_Goblin_ShivStab"));
		TryBindVariant(EAshenAttackVector::DashAttack, TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Thrust"),         TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Thrust.AM_Goblin_Thrust"));
		TryBindVariant(EAshenAttackVector::DashAttack, TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_ShivStab"),       TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_ShivStab.AM_Goblin_ShivStab"));

		VP->MontageHitFront    = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Hit_Front.AM_Goblin_Hit_Front")));
		VP->MontageHitBack     = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Hit_Back.AM_Goblin_Hit_Back")));
		VP->MontageHitLeft     = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Hit_Left.AM_Goblin_Hit_Left")));
		VP->MontageHitRight    = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Hit_Right.AM_Goblin_Hit_Right")));
		VP->MontageParry       = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Parry.AM_Goblin_Parry")));
		VP->MontageGroggyStart = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Groggy_Start.AM_Goblin_Groggy_Start")));
		VP->MontageShout       = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Shout.AM_Goblin_Shout")));
		VP->FeralRoarSFX       = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/Combat/Fab/SC_Ashen_Fab_GoblinRoar.SC_Ashen_Fab_GoblinRoar")));
		VP->FeralRoarPitchMin  = 0.94f;
		VP->FeralRoarPitchMax  = 1.08f;
		VP->GoreProfile        = TSoftObjectPtr<UAshenGoreProfile>(FSoftObjectPath(UAshenGoreProfile::GoblinFloor1Path));

		FString Err;
		if (!VP->Validate(Err))
		{
			UE_LOG(LogAshenEnemyAIBuilder, Error, TEXT("ENEMY_AI_VISUAL_PROFILE_FAIL VP_Ashen_Goblin_Floor1: %s"), *Err);
			return false;
		}
		if (!SaveAssetPackage(VP))
		{
			return false;
		}
		UE_LOG(LogAshenEnemyAIBuilder, Display, TEXT("ENEMY_AI_VISUAL_PROFILE_OK VP_Ashen_Goblin_Floor1 attacks=%d"), VP->AttackMontages.Num());
		return true;
	}

	bool BuildGoblinShamanVisualProfile()
	{
		UAshenEnemyVisualProfile* VP = LoadOrCreateAsset<UAshenEnemyVisualProfile>(TEXT("VP_Ashen_Goblin_Shaman"));
		if (!VP)
		{
			UE_LOG(LogAshenEnemyAIBuilder, Error, TEXT("ENEMY_AI_VISUAL_PROFILE_FAIL VP_Ashen_Goblin_Shaman"));
			return false;
		}
		VP->Modify();
		VP->SkeletalMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/Art/Characters/Monsters/Goblin_Floor1/SKM_Monster_Goblin_Floor1.SKM_Monster_Goblin_Floor1")));
		VP->AnimBlueprintClass = TSoftClassPtr<UAnimInstance>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/ABP_Ashen_Goblin.ABP_Ashen_Goblin_C")));
		VP->MaterialOverride = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Art/Characters/Monsters/Goblin_Floor1/MI_Ashen_Goblin_Shaman.MI_Ashen_Goblin_Shaman")));
		VP->CapsuleRadiusCm = 32.f;
		VP->CapsuleHalfHeightCm = 72.f;
		VP->MeshZOffsetCm = -72.f;
		VP->MeshYawDeg = -90.f;
		VP->PrimaryWeaponMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_GoblinShamanStaff_01.SM_Weapon_GoblinShamanStaff_01")));
		VP->AlternateWeaponMeshes.Reset();
		VP->WeaponSocketName = TEXT("weapon_r_socket");
		VP->WeaponBladeLengthCm = 92.f;
		VP->WeaponReachCm = 155.f;
		VP->WeaponSweepRadiusCm = 24.f;
		VP->BaseLightDamage = 12.f;
		VP->BaseHeavyDamage = 20.f;
		VP->BasePostureDamage = 15.f;
		VP->MinReadableWindupSec = 0.44f;
		VP->bUsesRootMotionMontages = true;
		VP->bHasMetalArmor = false;
		VP->bHasMetalHelm = false;
		VP->bHasStaffTipEmberLight = true;
		VP->StaffTipOffsetCm = 70.0f;
		VP->CastDurationSec = 1.32f;
		VP->CastReleaseTimeSec = 0.72f;

		VP->AttackMontages.Reset();
		VP->AttackMontages.Add(EAshenAttackVector::SlashRight, TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_SlashRight.AM_Goblin_SlashRight"))));
		VP->AttackMontages.Add(EAshenAttackVector::SlashLeft,  TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_SlashLeft.AM_Goblin_SlashLeft"))));
		VP->AttackMontages.Add(EAshenAttackVector::Overhead,   TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Overhead.AM_Goblin_Overhead"))));
		VP->AttackMontages.Add(EAshenAttackVector::Thrust,     TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Thrust.AM_Goblin_Thrust"))));
		VP->AdditionalAttackMontages.Reset();

		VP->MontageHitFront    = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Hit_Front.AM_Goblin_Hit_Front")));
		VP->MontageHitBack     = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Hit_Back.AM_Goblin_Hit_Back")));
		VP->MontageHitLeft     = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Hit_Left.AM_Goblin_Hit_Left")));
		VP->MontageHitRight    = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Hit_Right.AM_Goblin_Hit_Right")));
		VP->MontageParry       = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Parry.AM_Goblin_Parry")));
		VP->MontageGroggyStart = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Groggy_Start.AM_Goblin_Groggy_Start")));
		VP->MontageShout       = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_Shout.AM_Goblin_Shout")));
		VP->MontageCastSpell   = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_CastFireball.AM_Goblin_CastFireball")));
		VP->MontageRally       = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/Goblin/Montages/AM_Goblin_ShamanRally.AM_Goblin_ShamanRally")));
		VP->FeralRoarSFX       = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/Combat/Fab/SC_Ashen_Fab_GoblinShamanRally.SC_Ashen_Fab_GoblinShamanRally")));
		VP->FeralRoarPitchMin  = 0.95f;
		VP->FeralRoarPitchMax  = 1.06f;
		VP->GoreProfile        = TSoftObjectPtr<UAshenGoreProfile>(FSoftObjectPath(UAshenGoreProfile::GoblinFloor1Path));

		FString Err;
		if (!VP->Validate(Err))
		{
			UE_LOG(LogAshenEnemyAIBuilder, Error, TEXT("ENEMY_AI_VISUAL_PROFILE_FAIL VP_Ashen_Goblin_Shaman: %s"), *Err);
			return false;
		}
		if (!SaveAssetPackage(VP))
		{
			return false;
		}
		UE_LOG(LogAshenEnemyAIBuilder, Display, TEXT("ENEMY_AI_VISUAL_PROFILE_OK VP_Ashen_Goblin_Shaman attacks=%d"), VP->AttackMontages.Num());
		return true;
	}

	bool BuildHighlandTrollVisualProfile()
	{
		UAshenEnemyVisualProfile* VP = LoadOrCreateAsset<UAshenEnemyVisualProfile>(TEXT("VP_Ashen_HighlandTroll"));
		if (!VP)
		{
			UE_LOG(LogAshenEnemyAIBuilder, Error, TEXT("ENEMY_AI_VISUAL_PROFILE_FAIL VP_Ashen_HighlandTroll"));
			return false;
		}
		VP->Modify();
		VP->SkeletalMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/Art/Characters/Monsters/SKM_Monster_HighlandTroll/SKM_Monster_HighlandTroll.SKM_Monster_HighlandTroll")));
		VP->AnimBlueprintClass = TSoftClassPtr<UAnimInstance>(FSoftObjectPath(TEXT("/Game/Art/Animations/HighlandTroll/ABP_Ashen_HighlandTroll.ABP_Ashen_HighlandTroll_C")));
		VP->MaterialOverride.Reset();
		VP->CapsuleRadiusCm = 54.f;
		VP->CapsuleHalfHeightCm = 114.f;
		VP->MeshZOffsetCm = -114.f;
		VP->MeshYawDeg = -90.f;
		VP->NaturalWalkSpeedCmS = 195.f;
		VP->PrimaryWeaponMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_TrollMaul_01.SM_Weapon_TrollMaul_01")));
		VP->AlternateWeaponMeshes.Reset();
		VP->WeaponSocketName = TEXT("weapon_r_socket");
		VP->WeaponBladeLengthCm = 148.f;
		VP->WeaponReachCm = 240.f;
		VP->WeaponSweepRadiusCm = 38.f;
		VP->BaseLightDamage = 26.f;
		VP->BaseHeavyDamage = 40.f;
		VP->BasePostureDamage = 36.f;
		VP->MinReadableWindupSec = 0.58f;
		VP->bUsesRootMotionMontages = true;
		VP->bHasMetalArmor = false;
		VP->bHasMetalHelm = false;
		VP->bHasStaffTipEmberLight = false;

		// Overhead Ground-Slam AoE shockwave + dust VFX + radial 1P camera shake (Hayden 2026-12-10)
		VP->bOverheadGroundSlamShockwave = true;
		VP->GroundSlamForwardOffsetCm = 148.f;
		VP->GroundSlamRadiusCm = 245.f;
		VP->GroundSlamDamage = 18.f;
		VP->GroundSlamPostureDamage = 44.f;
		VP->GroundSlamShakeRadiusCm = 900.f;
		VP->GroundSlamShakeIntensityDeg = 3.2f;

		VP->AttackMontages.Reset();
		VP->AttackMontages.Add(EAshenAttackVector::SlashRight, TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/HighlandTroll/Montages/AM_HighlandTroll_SlashRight.AM_HighlandTroll_SlashRight"))));
		VP->AttackMontages.Add(EAshenAttackVector::SlashLeft,  TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/HighlandTroll/Montages/AM_HighlandTroll_SlashLeft.AM_HighlandTroll_SlashLeft"))));
		VP->AttackMontages.Add(EAshenAttackVector::Overhead,   TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/HighlandTroll/Montages/AM_HighlandTroll_Overhead.AM_HighlandTroll_Overhead"))));
		VP->AttackMontages.Add(EAshenAttackVector::Thrust,     TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/HighlandTroll/Montages/AM_HighlandTroll_Thrust.AM_HighlandTroll_Thrust"))));
		VP->AttackMontages.Add(EAshenAttackVector::DashAttack, TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/HighlandTroll/Montages/AM_HighlandTroll_DashAttack.AM_HighlandTroll_DashAttack"))));

		VP->AdditionalAttackMontages.Reset();
		auto TryBindTrollVar = [&](EAshenAttackVector Vec, const TCHAR* PkgPath, const TCHAR* ObjPath)
		{
			if (FPackageName::DoesPackageExist(PkgPath))
			{
				VP->AdditionalAttackMontages.FindOrAdd(Vec).Variants.Add(TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(ObjPath)));
			}
		};
		TryBindTrollVar(EAshenAttackVector::Overhead,   TEXT("/Game/Art/Animations/HighlandTroll/Montages/AM_HighlandTroll_Overhead_Alt"),   TEXT("/Game/Art/Animations/HighlandTroll/Montages/AM_HighlandTroll_Overhead_Alt.AM_HighlandTroll_Overhead_Alt"));
		TryBindTrollVar(EAshenAttackVector::SlashRight, TEXT("/Game/Art/Animations/HighlandTroll/Montages/AM_HighlandTroll_SlashRight_Alt"), TEXT("/Game/Art/Animations/HighlandTroll/Montages/AM_HighlandTroll_SlashRight_Alt.AM_HighlandTroll_SlashRight_Alt"));

		VP->MontageHitFront    = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/HighlandTroll/Montages/AM_HighlandTroll_Hit_Front.AM_HighlandTroll_Hit_Front")));
		VP->MontageHitBack     = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/HighlandTroll/Montages/AM_HighlandTroll_Hit_Back.AM_HighlandTroll_Hit_Back")));
		VP->MontageHitLeft     = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/HighlandTroll/Montages/AM_HighlandTroll_Hit_Left.AM_HighlandTroll_Hit_Left")));
		VP->MontageHitRight    = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/HighlandTroll/Montages/AM_HighlandTroll_Hit_Right.AM_HighlandTroll_Hit_Right")));
		VP->MontageParry       = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/HighlandTroll/Montages/AM_HighlandTroll_Parry.AM_HighlandTroll_Parry")));
		VP->MontageGroggyStart = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/HighlandTroll/Montages/AM_HighlandTroll_Groggy_Start.AM_HighlandTroll_Groggy_Start")));
		VP->MontageShout       = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Art/Animations/HighlandTroll/Montages/AM_HighlandTroll_Shout.AM_HighlandTroll_Shout")));

		VP->FeralRoarSFX       = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/Combat/SFX_Monster_Troll_Roar.SFX_Monster_Troll_Roar")));
		VP->FeralRoarPitchMin  = 0.88f;
		VP->FeralRoarPitchMax  = 1.04f;
		VP->AttackWindupSFX    = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/Combat/SFX_Monster_Troll_Roar.SFX_Monster_Troll_Roar")));
		VP->HeavyImpactSFX     = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/Combat/SFX_Monster_Troll_Slam.SFX_Monster_Troll_Slam")));
		VP->GoreProfile        = TSoftObjectPtr<UAshenGoreProfile>(FSoftObjectPath(UAshenGoreProfile::HighlandTrollPath));

		FString Err;
		if (!VP->Validate(Err))
		{
			UE_LOG(LogAshenEnemyAIBuilder, Error, TEXT("ENEMY_AI_VISUAL_PROFILE_FAIL VP_Ashen_HighlandTroll: %s"), *Err);
			return false;
		}
		if (!SaveAssetPackage(VP))
		{
			return false;
		}
		UE_LOG(LogAshenEnemyAIBuilder, Display, TEXT("ENEMY_AI_VISUAL_PROFILE_OK VP_Ashen_HighlandTroll attacks=%d"), VP->AttackMontages.Num());
		return true;
	}

	void ConfigureGoblinShaman(UAshenEnemyArchetype* A)
	{
		using namespace AshenGameplayTags;
		A->DisplayName = TEXT("GOBLIN SHAMAN");
		A->EnemyRole = EAshenEnemyRole::Goblin;
		A->RoleTag = AI_Role_Ranged;
		A->VisualProfile = TSoftObjectPtr<UAshenEnemyVisualProfile>(FSoftObjectPath(UAshenEnemyVisualProfile::GoblinShamanPath));
		A->LootTable = TSoftObjectPtr<UAshenLootTableDataAsset>(FSoftObjectPath(UAshenLootTableDataAsset::GoblinFloor1Path));
		A->PreferredSlot = EAshenSlotKind::Ranged;
		A->PreferredSpacingMinCm = 520.f;
		A->PreferredSpacingMaxCm = 980.f;
		SetTemperament(A, 0.72f, 0.0f, 0.f, 1, 0.f, 0.f, 0.f, 0.f, 0.f);
		A->ReactionDelayMinSec = 0.22f;
		A->ReactionDelayMaxSec = 0.36f;
		A->Courage = 0.40f;
		A->bUsesHumanSquadBarks = false;
		A->bUseWideFlankOrbit = false;
		A->bCanUseFrontSlotsAsFallback = false;
		A->bUsesFeralPackRoar = false; // Swarmers own feral detect/chase roars; Shaman owns dedicated Pack Frenzy Rally chant
		A->bChecksPackMorale = true;
		A->TellLeadSec = 0.42f;
		SetPoise(A, true, 2, 2.0f, 0.9f);
		SetVitals(A, 54.f, 40.f, 7.f, 100.f, 7.f, 14.f, 410.f, 610.f, 1.05f, 0.90f, 0.85f, 2.0f);
		// Reckless caster (Hayden 2026-12-09): bRespectsFriendlyFire=false -> lobs sloppy AoE cinderballs even scorching Swarmers!
		A->bIsRangedCaster = true;
		A->RangedCastMinCm = 340.f;
		A->RangedCastMaxCm = 1150.f;
		A->RushDistanceCm = 360.f;
		A->RangedCastCooldownMinSec = 2.6f;
		A->RangedCastCooldownMaxSec = 3.8f;
		A->bRespectsFriendlyFire = false;
		A->RangedSpreadDeg = 3.8f;
		A->RangedSplashDamage = 14.f;
		A->RangedSplashPostureDamage = 16.f;
		A->RangedSplashRadiusCm = 185.f;
		A->RangedSplashKnockdownForce = 145.f;
		// Periodic Pack Frenzy Rally buff for nearby Goblin Swarmers (covers full 1150 cm ranged casting band!)
		A->bHasPackRallyBuff = true;
		A->RallyCooldownSec = 9.0f;
		A->RallyRadiusCm = 1250.f;
		A->RallyDurationSec = 6.0f;
		A->RallyMoveSpeedMultiplier = 1.22f;
		A->RallyAttackSpeedMultiplier = 1.18f;
		A->MeshScale = 1.04f; // slightly taller hunched silhouette + 139 cm Totem Staff
		A->bShowHelm = false;
		A->bUseArmorTint = false;
		A->Attacks = {
			// Sloppy AoE Cinderball (bRespectsFriendlyFire=false ignores ally splash/corridor; still needs sightline)
			MakeAttack(Skill_Elementalist_Fireball, EAshenTokenKind::Special, 340.f, 1150.f, 1.0f, false, false, 35.f, 2.6f, 220.f, 90.f, true)
		};
	}

	void ConfigureGoblinSwarmer(UAshenEnemyArchetype* A)
	{
		using namespace AshenGameplayTags;
		A->DisplayName = TEXT("GOBLIN SCAVENGER");
		A->EnemyRole = EAshenEnemyRole::Goblin;
		A->RoleTag = AI_Role_Skirmisher;
		A->VisualProfile = TSoftObjectPtr<UAshenEnemyVisualProfile>(FSoftObjectPath(UAshenEnemyVisualProfile::GoblinFloor1Path));
		A->LootTable = TSoftObjectPtr<UAshenLootTableDataAsset>(FSoftObjectPath(UAshenLootTableDataAsset::GoblinFloor1Path));
		A->PreferredSlot = EAshenSlotKind::Flank;
		A->PreferredSpacingMinCm = 115.f;
		A->PreferredSpacingMaxCm = 200.f;
		// Hayden A3 calls (DECISIONS.md): fast (slightly faster than Lv1 player 430/660), relentless aggression, practically 0 block!
		SetTemperament(A, 0.92f, 0.0f, 0.65f, 3, 0.08f, 0.85f, 0.0f, 0.0f, 0.0f);
		A->ReactionDelayMinSec = 0.18f;
		A->ReactionDelayMaxSec = 0.30f;
		A->Courage = 0.45f; // cowardly nocturnal pack fighter (seeded 50/50 morale break at <=50% survivors)
		A->bUsesHumanSquadBarks = false;
		A->bUseWideFlankOrbit = false;
		A->bCanUseFrontSlotsAsFallback = true;
		A->bUsesFeralPackRoar = true;
		A->bChecksPackMorale = true;
		A->TellLeadSec = 0.38f;
		SetPoise(A, true, 3, 2.0f, 0.9f); // fodder flinches on light hits
		SetVitals(A, 62.f, 45.f, 7.f, 100.f, 8.f, 15.f, 455.f, 690.f, 1.15f, 0.95f, 0.90f, 1.9f);
		A->MeshScale = 1.0f; // 150 cm A-pose / ~140 cm hunched native mesh scale
		A->bShowHelm = false;
		A->bUseArmorTint = false;
		A->Attacks = {
			MakeAttack(Combat_Attack_SlashRight, EAshenTokenKind::Light, 0.f, 165.f, 1.1f),
			MakeAttack(Combat_Attack_SlashLeft,  EAshenTokenKind::Light, 0.f, 165.f, 1.1f),
			MakeAttack(Combat_Attack_Overhead,   EAshenTokenKind::Heavy, 0.f, 160.f, 0.75f),
			MakeAttack(Combat_Attack_Thrust,     EAshenTokenKind::Light, 150.f, 275.f, 0.95f, true, false, 45.f, 3.4f),
			MakeAttack(Combat_Attack_DashAttack, EAshenTokenKind::Light, 245.f, 450.f, 0.95f, true, false, 45.f, 4.2f)
		};
	}

	bool BuildOneArchetype(const TCHAR* AssetName, void (*Configure)(UAshenEnemyArchetype*))
	{
		UAshenEnemyArchetype* Arch = LoadOrCreateAsset<UAshenEnemyArchetype>(AssetName);
		if (!Arch)
		{
			UE_LOG(LogAshenEnemyAIBuilder, Error, TEXT("ENEMY_AI_ARCHETYPE_FAIL %s: could not load or create asset"), AssetName);
			return false;
		}
		Arch->Modify();
		ResetArchetypeToClassDefaults(Arch);
		Configure(Arch);

		FString Err;
		if (!Arch->Validate(Err))
		{
			UE_LOG(LogAshenEnemyAIBuilder, Error, TEXT("ENEMY_AI_ARCHETYPE_FAIL %s: Validate() failed: %s"), AssetName, *Err);
			return false;
		}
		if (!SaveAssetPackage(Arch))
		{
			return false;
		}
		const FAshenEffectiveTemperament T = Arch->EvaluateTemperament();
		UE_LOG(LogAshenEnemyAIBuilder, Display,
			TEXT("ENEMY_AI_ARCHETYPE_OK %s role=%s slot=%d A=%.2f D=%.2f cooldown=[%.2f..%.2f]s combo=%.2fx%d feint=%.2f gap=%.2f block=%.2f attacks=%d"),
			AssetName, *Arch->RoleTag.ToString(), static_cast<int32>(Arch->PreferredSlot), T.Aggression, T.Defense,
			T.AttackCooldownMinSec, T.AttackCooldownMaxSec, T.ComboContinueChance, T.MaxComboLength, T.FeintChance,
			T.GapCloserEagerness, T.ReactiveBlockChance, Arch->Attacks.Num());
		return true;
	}
}

bool UAshenEnemyAIBuilder::BuildLootTables()
{
	using namespace AshenEnemyAIBuilderInternal;

	auto MakeEntry = [](const TCHAR* Id, const TCHAR* Name, EAshenLootCategory Cat, int32 MinQ, int32 MaxQ, int32 Val, float Chance)
	{
		FAshenLootTableEntry E;
		E.ItemId = FName(Id);
		E.DisplayName = FText::FromString(Name);
		E.Category = Cat;
		E.MinQuantity = MinQ;
		E.MaxQuantity = MaxQ;
		E.ValueCoin = Val;
		E.DropChance = Chance;
		return E;
	};

	auto SaveTable = [&](const TCHAR* AssetName, const TArray<FAshenLootTableEntry>& Entries) -> bool
	{
		UAshenLootTableDataAsset* Table = LoadOrCreateAsset<UAshenLootTableDataAsset>(AssetName);
		if (!Table)
		{
			UE_LOG(LogAshenEnemyAIBuilder, Error, TEXT("ENEMY_AI_LOOT_TABLE_FAIL %s: could not load or create asset"), AssetName);
			return false;
		}
		Table->Modify();
		Table->Entries = Entries;
		FString Err;
		if (!Table->Validate(Err))
		{
			UE_LOG(LogAshenEnemyAIBuilder, Error, TEXT("ENEMY_AI_LOOT_TABLE_FAIL %s: Validate() failed: %s"), AssetName, *Err);
			return false;
		}
		if (!SaveAssetPackage(Table))
		{
			return false;
		}
		UE_LOG(LogAshenEnemyAIBuilder, Display, TEXT("ENEMY_AI_LOOT_TABLE_OK %s entries=%d"), AssetName, Table->Entries.Num());
		return true;
	};

	// Hayden (2026-12-08): Not every goblin drops physical loot (~45% drop nothing -> auto-collect core & dissolve to ash;
	// ~55% drop physical coins/scraps/trophies and remain on the ground until opened & closed).
	const bool bGoblin = SaveTable(TEXT("DA_LootTable_Goblin_Floor1"), {
		MakeEntry(TEXT("Goblin_MinorCore"),   TEXT("Dim Goblin Core"),       EAshenLootCategory::MonsterCore, 1, 1, 12, 0.70f),
		MakeEntry(TEXT("Floor1_Coin"),        TEXT("Floor 1 Coin"),          EAshenLootCategory::Coin,        3, 8,  1, 0.24f),
		MakeEntry(TEXT("Spire_CrystalShard"), TEXT("Spire Crystal Shard"),   EAshenLootCategory::Crystal,     1, 1, 18, 0.08f),
		MakeEntry(TEXT("Goblin_Ear"),         TEXT("Nocturnal Goblin Ear"),  EAshenLootCategory::Trophy,      1, 1,  4, 0.18f),
		MakeEntry(TEXT("Ragged_HideScrap"),   TEXT("Ragged Hide Scraps"),    EAshenLootCategory::Material,    1, 2,  3, 0.15f),
		MakeEntry(TEXT("Crude_BoneCharm"),    TEXT("Crude Bone Charm"),      EAshenLootCategory::Trophy,      1, 1,  7, 0.08f)
	});

	const bool bRival = SaveTable(TEXT("DA_LootTable_RivalClimber"), {
		MakeEntry(TEXT("Floor1_Coin"),         TEXT("Floor 1 Coin"),            EAshenLootCategory::Coin,       12, 24,  1, 1.00f),
		MakeEntry(TEXT("Spire_CrystalShard"),  TEXT("Spire Crystal Shard"),     EAshenLootCategory::Crystal,     1,  1, 18, 1.00f),
		MakeEntry(TEXT("Rival_GambesonScrap"), TEXT("Quilted Gambeson (Worn)"), EAshenLootCategory::Armor,       1,  1, 22, 1.00f),
		MakeEntry(TEXT("Linen_Bandage"),       TEXT("Linen Bandage"),           EAshenLootCategory::Consumable,  1,  2,  6, 1.00f)
	});

	const bool bBeast = SaveTable(TEXT("DA_LootTable_Floor1Beast"), {
		MakeEntry(TEXT("Floor1_Coin"),  TEXT("Floor 1 Coin"), EAshenLootCategory::Coin,        6, 15,  1, 1.00f),
		MakeEntry(TEXT("Monster_Core"), TEXT("Monster Core"), EAshenLootCategory::MonsterCore, 1,  1, 15, 1.00f),
		MakeEntry(TEXT("Beast_Hide"),   TEXT("Tough Hide"),   EAshenLootCategory::Material,    1,  1,  8, 1.00f)
	});

	const bool bTroll = SaveTable(TEXT("DA_LootTable_HighlandTroll"), {
		MakeEntry(TEXT("Troll_Core"),         TEXT("Dense Troll Core"),     EAshenLootCategory::MonsterCore, 2,  3, 28, 1.00f),
		MakeEntry(TEXT("Floor1_Coin"),        TEXT("Floor 1 Coin"),         EAshenLootCategory::Coin,       18, 34,  1, 1.00f),
		MakeEntry(TEXT("Spire_CrystalShard"), TEXT("Spire Crystal Shard"),  EAshenLootCategory::Crystal,     1,  2, 18, 0.55f),
		MakeEntry(TEXT("Troll_Horn"),         TEXT("Curved Troll Horn"),    EAshenLootCategory::Trophy,      1,  1, 24, 0.85f),
		MakeEntry(TEXT("Troll_Hide"),         TEXT("Thick Troll Hide"),     EAshenLootCategory::Material,    1,  2, 14, 0.90f)
	});

	return bGoblin && bRival && bBeast && bTroll;
}

bool UAshenEnemyAIBuilder::BuildEnemyArchetypes()
{
	using namespace AshenEnemyAIBuilderInternal;
	if (!BuildLootTables())
	{
		return false;
	}
	if (!BuildGoblinVisualProfile() || !BuildGoblinShamanVisualProfile() || !BuildHighlandTrollVisualProfile())
	{
		return false;
	}
	struct FEntry { const TCHAR* Name; void (*Configure)(UAshenEnemyArchetype*); };
	const FEntry Entries[] = {
		{ TEXT("DA_Archetype_Frontliner"),      &ConfigureFrontliner },
		{ TEXT("DA_Archetype_Skirmisher"),      &ConfigureSkirmisher },
		{ TEXT("DA_Archetype_FireballMage"),    &ConfigureFireballMage },
		{ TEXT("DA_Archetype_PackSwarmer"),     &ConfigurePackSwarmer },
		{ TEXT("DA_Archetype_HeavyBrute"),      &ConfigureHeavyBrute },
		{ TEXT("DA_Archetype_DungeonMiniBoss"), &ConfigureDungeonMiniBoss },
		{ TEXT("DA_Archetype_GoblinSwarmer"),   &ConfigureGoblinSwarmer },
		{ TEXT("DA_Archetype_GoblinShaman"),    &ConfigureGoblinShaman }
	};
	int32 NumOk = 0;
	for (const FEntry& E : Entries)
	{
		NumOk += BuildOneArchetype(E.Name, E.Configure) ? 1 : 0;
	}
	const bool bAllOk = NumOk == UE_ARRAY_COUNT(Entries);
	UE_LOG(LogAshenEnemyAIBuilder, Display, TEXT("ENEMY_AI_ARCHETYPES %s %d/%d"), bAllOk ? TEXT("OK") : TEXT("FAIL"), NumOk, static_cast<int32>(UE_ARRAY_COUNT(Entries)));
	return bAllOk;
}

bool UAshenEnemyAIBuilder::BuildHumanoidCombatStateTree()
{
	using namespace AshenEnemyAIBuilderInternal;
	UStateTree* StateTree = LoadOrCreateAsset<UStateTree>(StateTreeName);
	if (!StateTree)
	{
		UE_LOG(LogAshenEnemyAIBuilder, Error, TEXT("ENEMY_AI_STATETREE_FAIL could not load or create %s"), StateTreeName);
		return false;
	}
	StateTree->Modify();

	// Rebuild the editor data from scratch every run (deterministic layout; no stale states from older runs).
	UStateTreeEditorData* EditorData = NewObject<UStateTreeEditorData>(StateTree, FName(), RF_Transactional);
	EditorData->Schema = NewObject<UStateTreeAIComponentSchema>(EditorData);
	StateTree->EditorData = EditorData;

	EditorData->AddEvaluator<FAshenST_CombatContextEvaluator>();
	UStateTreeState& Root = EditorData->AddSubTree(FName(TEXT("Root")));
	Root.SelectionBehavior = EStateTreeStateSelectionBehavior::TrySelectChildrenInOrder;

	auto AddLeaf = [&Root](const TCHAR* Name) -> UStateTreeState&
	{
		UStateTreeState& Leaf = Root.AddChildState(FName(Name));
		Leaf.AddTransition(EStateTreeTransitionTrigger::OnStateCompleted, EStateTreeTransitionType::GotoState, &Root);
		return Leaf;
	};

	UStateTreeState& Incapacitated = AddLeaf(TEXT("Incapacitated"));
	Incapacitated.AddEnterCondition<FAshenSTC_IsIncapacitated>();
	Incapacitated.AddTask<FAshenST_StaggeredWait>();

	UStateTreeState& FleeRegroup = AddLeaf(TEXT("FleeOrRegroup"));
	FleeRegroup.AddEnterCondition<FAshenSTC_ShouldFleeOrRegroup>();
	FleeRegroup.AddTask<FAshenST_FleeOrRegroup>();

	UStateTreeState& FeralRoar = AddLeaf(TEXT("FeralRoar"));
	FeralRoar.AddEnterCondition<FAshenSTC_ShouldFeralRoar>();
	FeralRoar.AddTask<FAshenST_FeralRoar>();

	UStateTreeState& Guard = AddLeaf(TEXT("ReactiveGuard"));
	Guard.AddEnterCondition<FAshenSTC_ShouldGuard>();
	Guard.AddTask<FAshenST_ReactiveGuard>();

	UStateTreeState& Ranged = AddLeaf(TEXT("RangedCast"));
	Ranged.AddEnterCondition<FAshenSTC_IsRangedCaster>();
	Ranged.AddTask<FAshenST_RangedCast>();

	UStateTreeState& Melee = AddLeaf(TEXT("MeleeAttack"));
	Melee.AddEnterCondition<FAshenSTC_CanMeleeAttack>();
	Melee.AddTask<FAshenST_MeleeAttack>();

	UStateTreeState& Move = AddLeaf(TEXT("MoveToSlot"));
	Move.AddTask<FAshenST_MoveToSlot>();

	FStateTreeCompilerLog Log;
	const bool bCompiled = UStateTreeEditingSubsystem::CompileStateTree(StateTree, Log);
	Log.DumpToLog(LogAshenEnemyAIBuilder);
	if (!bCompiled || !StateTree->IsReadyToRun())
	{
		UE_LOG(LogAshenEnemyAIBuilder, Error, TEXT("ENEMY_AI_STATETREE_FAIL %s compiled=%d ready=%d (fail-closed)"),
			StateTreeName, bCompiled ? 1 : 0, StateTree->IsReadyToRun() ? 1 : 0);
		return false;
	}
	if (!SaveAssetPackage(StateTree))
	{
		return false;
	}
	UE_LOG(LogAshenEnemyAIBuilder, Display, TEXT("ENEMY_AI_STATETREE_OK %s schema=%s states=%d ready=1"),
		StateTreeName, *GetNameSafe(EditorData->Schema->GetClass()), 1 + Root.Children.Num());
	return true;
}

bool UAshenEnemyAIBuilder::BuildSquadBarksDataTable()
{
	using namespace AshenEnemyAIBuilderInternal;
	using namespace AshenGameplayTags;

	static constexpr const TCHAR* TableName = TEXT("DT_AshenSquadBarks");
	UDataTable* Table = LoadOrCreateAsset<UDataTable>(TableName);
	if (!Table)
	{
		UE_LOG(LogAshenEnemyAIBuilder, Error, TEXT("ENEMY_AI_BARKS_FAIL could not load or create %s"), TableName);
		return false;
	}

	Table->Modify();
	if (Table->RowStruct != FAshenSquadBarkRow::StaticStruct())
	{
		Table->RowStruct = FAshenSquadBarkRow::StaticStruct();
	}
	Table->EmptyTable();

	auto AddBark = [Table](const TCHAR* RowId, EAshenSquadEventKind Kind, const FGameplayTag& Role, const TCHAR* Text, float Duration = 2.6f, float Cooldown = 3.2f)
	{
		FAshenSquadBarkRow Row;
		Row.EventKind = Kind;
		Row.SpeakerRoleTag = Role;
		Row.SubtitleText = FText::FromString(Text);
		Row.DisplayDurationSec = Duration;
		Row.SquadCooldownSec = Cooldown;
		Table->AddRow(FName(RowId), Row);
	};

	AddBark(TEXT("Rush_Mage_01"),      EAshenSquadEventKind::RushedBackliner, AI_Role_Ranged,     TEXT("They're on me — get them off!"));
	AddBark(TEXT("Rush_Mage_02"),      EAshenSquadEventKind::RushedBackliner, AI_Role_Ranged,     TEXT("Keep that blade off me!"));
	AddBark(TEXT("Peel_Front_01"),     EAshenSquadEventKind::RushedBackliner, AI_Role_Frontliner, TEXT("Hold the line — I've got them!"));
	AddBark(TEXT("Peel_Front_02"),     EAshenSquadEventKind::RushedBackliner, AI_Role_Frontliner, TEXT("Leave the caster — face me!"));
	AddBark(TEXT("Open_Front_01"),     EAshenSquadEventKind::TargetOpened,    AI_Role_Frontliner, TEXT("Guard's broken — hit them now!"));
	AddBark(TEXT("Open_Skirm_01"),     EAshenSquadEventKind::TargetOpened,    AI_Role_Skirmisher, TEXT("There's the opening — strike!"));
	AddBark(TEXT("Gap_Skirm_01"),      EAshenSquadEventKind::GapCloser,       AI_Role_Skirmisher, TEXT("Cutting around their flank!"));
	AddBark(TEXT("AllyFell_Any_01"),   EAshenSquadEventKind::AllyFell,        FGameplayTag(),     TEXT("Gods, he's down! Watch yourself!"), 2.8f, 3.5f);
	AddBark(TEXT("AllyFell_Any_02"),   EAshenSquadEventKind::AllyFell,        FGameplayTag(),     TEXT("They just cut him down — don't drop your guard!"), 2.8f, 3.5f);
	AddBark(TEXT("Panic_Front_01"),    EAshenSquadEventKind::LastSurvivor,    AI_Role_Frontliner, TEXT("Both of them... oh gods, help me!"), 3.2f, 5.0f);
	AddBark(TEXT("Panic_Front_02"),    EAshenSquadEventKind::LastSurvivor,    AI_Role_Frontliner, TEXT("They're all dead — stay back!"), 3.2f, 5.0f);
	AddBark(TEXT("Panic_Skirm_01"),    EAshenSquadEventKind::LastSurvivor,    AI_Role_Skirmisher, TEXT("No — they're both dead! Get away from me!"), 3.2f, 5.0f);
	AddBark(TEXT("Panic_Skirm_02"),    EAshenSquadEventKind::LastSurvivor,    AI_Role_Skirmisher, TEXT("Gods help me, I'm the last one!"), 3.2f, 5.0f);
	AddBark(TEXT("Panic_Mage_01"),     EAshenSquadEventKind::LastSurvivor,    AI_Role_Ranged,     TEXT("No, no — they're all dead! Somebody help me!"), 3.2f, 5.0f);
	AddBark(TEXT("Panic_Mage_02"),     EAshenSquadEventKind::LastSurvivor,    AI_Role_Ranged,     TEXT("Stay back! Don't come any closer!"), 3.2f, 5.0f);

	if (!SaveAssetPackage(Table))
	{
		return false;
	}
	UE_LOG(LogAshenEnemyAIBuilder, Display, TEXT("ENEMY_AI_BARKS_OK %s rows=%d"), TableName, Table->GetRowNames().Num());
	return true;
}

bool UAshenEnemyAIBuilder::BuildEnemyAIAssets()
{
	const bool bArchetypes = BuildEnemyArchetypes();
	const bool bStateTree = BuildHumanoidCombatStateTree();
	const bool bBarks = BuildSquadBarksDataTable();
	const bool bAllOk = bArchetypes && bStateTree && bBarks;
	UE_LOG(LogAshenEnemyAIBuilder, Display, TEXT("ENEMY_AI_BUILD %s (archetypes=%d statetree=%d barks=%d)"),
		bAllOk ? TEXT("ALL_OK") : TEXT("FAIL"), bArchetypes ? 1 : 0, bStateTree ? 1 : 0, bBarks ? 1 : 0);
	return bAllOk;
}

bool UAshenEnemyAIBuilder::BuildAndVerifyNavMesh(UWorld* World, FVector CenterCm, FVector BoxSizeCm, const TArray<FVector>& VerifyPoints)
{
	if (!World)
	{
		UE_LOG(LogAshenEnemyAIBuilder, Error, TEXT("NAVMESH_BUILD_FAIL null World"));
		return false;
	}

	// Remove any pre-existing NavMeshBoundsVolumes or stale RecastNavMesh actors so re-runs stay idempotent (zero duplicates).
	TArray<AActor*> StaleNavActors;
	for (TActorIterator<ANavMeshBoundsVolume> It(World); It; ++It) { StaleNavActors.Add(*It); }
	for (TActorIterator<ARecastNavMesh> It(World); It; ++It) { StaleNavActors.Add(*It); }
	for (AActor* A : StaleNavActors)
	{
		World->EditorDestroyActor(A, false);
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ANavMeshBoundsVolume* NavVol = World->SpawnActor<ANavMeshBoundsVolume>(ANavMeshBoundsVolume::StaticClass(), CenterCm, FRotator::ZeroRotator, Params);
	if (!NavVol)
	{
		UE_LOG(LogAshenEnemyAIBuilder, Error, TEXT("NAVMESH_BUILD_FAIL failed to spawn ANavMeshBoundsVolume"));
		return false;
	}
	NavVol->SetActorLabel(TEXT("TestRoom_NavMeshBounds"));

	UCubeBuilder* CubeBuilder = NewObject<UCubeBuilder>(NavVol);
	CubeBuilder->X = FMath::Max(100.f, BoxSizeCm.X);
	CubeBuilder->Y = FMath::Max(100.f, BoxSizeCm.Y);
	CubeBuilder->Z = FMath::Max(100.f, BoxSizeCm.Z);
	NavVol->BrushType = Brush_Add;
	NavVol->BrushBuilder = CubeBuilder;
	NavVol->Brush = NewObject<UModel>(NavVol, NAME_None, RF_Transactional);
	NavVol->Brush->Initialize(NavVol, true);
	NavVol->Brush->Polys = NewObject<UPolys>(NavVol->Brush, NAME_None, RF_Transactional);
	CubeBuilder->Build(World, NavVol);
	if (UBrushComponent* BrushComp = NavVol->GetBrushComponent())
	{
		BrushComp->Brush = NavVol->Brush;
		BrushComp->BuildSimpleBrushCollision();
		BrushComp->UpdateBounds();
	}
	NavVol->PostEditChange();

	const FBox NavBounds = NavVol->GetComponentsBoundingBox(true);
	if (!NavBounds.IsValid || NavBounds.GetSize().X < BoxSizeCm.X * 0.5f || NavBounds.GetSize().Y < BoxSizeCm.Y * 0.5f)
	{
		UE_LOG(LogAshenEnemyAIBuilder, Error, TEXT("NAVMESH_BUILD_FAIL volume bounds invalid or undersized: %s"), *NavBounds.GetSize().ToString());
		return false;
	}

	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!NavSys)
	{
		UE_LOG(LogAshenEnemyAIBuilder, Error, TEXT("NAVMESH_BUILD_FAIL missing UNavigationSystemV1"));
		return false;
	}
	// Commandlets start with a navigation build lock (flags 0x20); clear all build lock bits so RecastNavMesh actually builds and saves tiles.
	NavSys->RemoveNavigationBuildLock(0xFF);
	NavSys->InitializeForWorld(*World, FNavigationSystemRunMode::EditorMode);
	NavSys->OnNavigationBoundsUpdated(NavVol);
	NavSys->Build();

	// Pump until async nav tiles finish (bounded so headless builds never hang)
	for (int32 Step = 0; Step < 200 && NavSys->IsNavigationBuildInProgress(); ++Step)
	{
		NavSys->Tick(0.05f);
	}

	int32 PassedPts = 0;
	for (const FVector& Pt : VerifyPoints)
	{
		FNavLocation Projected;
		const bool bProjected = NavSys->ProjectPointToNavigation(Pt, Projected, FVector(150.f, 150.f, 250.f));
		if (!bProjected)
		{
			UE_LOG(LogAshenEnemyAIBuilder, Error, TEXT("NAVMESH_BUILD_FAIL point %s failed ProjectPointToNavigation (no walkable NavMesh)"), *Pt.ToString());
			return false;
		}
		PassedPts++;
	}

	UE_LOG(LogAshenEnemyAIBuilder, Display, TEXT("NAVMESH_BUILD_OK bounds=%s verified_points=%d/%d"),
		*NavBounds.GetSize().ToString(), PassedPts, VerifyPoints.Num());
	return true;
}

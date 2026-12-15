// Copyright Ashen Spire. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "AshenAIController.h"
#include "AshenAttributeSet.h"
#include "AshenAudioSubsystem.h"
#include "AshenBladeTrailComponent.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "AshenCombatDirectorSubsystem.h"
#include "AshenCombatVFXSubsystem.h"
#include "AshenEnemyAnimInstance.h"
#include "AshenEnemyArchetype.h"
#include "AshenEnemyCharacter.h"
#include "AshenEquipmentComponent.h"
#include "AshenTestRoomGameMode.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Tests/AutomationCommon.h"
#if WITH_EDITOR
#include "Tests/AutomationEditorCommon.h"
#endif
#include "UnrealClient.h"
#include "WeaponDataAsset.h"

namespace AshenVT2CaptureInternal
{
	enum class EVT2Scenario : uint8
	{
		Push1PAndExt,
		GoblinFluidity,
		VFXBright,
		VFXDark,
		Player1PMoveset
	};

	static FString ResolveOutRoot()
	{
		FString EnvDir = FPlatformMisc::GetEnvironmentVariable(TEXT("ASHEN_VT2_OUT_DIR"));
		EnvDir.TrimStartAndEndInline();
		if (!EnvDir.IsEmpty())
		{
			return EnvDir;
		}
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QA"), TEXT("VT2"), TEXT("capture"));
	}

	static bool IsVfxOffRequested()
	{
		FString Val = FPlatformMisc::GetEnvironmentVariable(TEXT("ASHEN_VT2_VFX_OFF"));
		Val.TrimStartAndEndInline();
		return Val == TEXT("1") || Val.Equals(TEXT("true"), ESearchCase::IgnoreCase);
	}

	static FString JsonEscape(const FString& In)
	{
		FString Out = In;
		Out.ReplaceInline(TEXT("\\"), TEXT("\\\\"));
		Out.ReplaceInline(TEXT("\""), TEXT("\\\""));
		Out.ReplaceInline(TEXT("\n"), TEXT("\\n"));
		Out.ReplaceInline(TEXT("\r"), TEXT(""));
		return Out;
	}

	static FString CombatPhaseToString(EAshenCombatPhase Phase)
	{
		switch (Phase)
		{
		case EAshenCombatPhase::Idle:      return TEXT("Idle");
		case EAshenCombatPhase::Windup:    return TEXT("Windup");
		case EAshenCombatPhase::Active:    return TEXT("Active");
		case EAshenCombatPhase::Recovery:  return TEXT("Recovery");
		case EAshenCombatPhase::Blocking:  return TEXT("Blocking");
		case EAshenCombatPhase::Staggered: return TEXT("Staggered");
		default:                           return TEXT("Other");
		}
	}

	static FString MovementModeToString(EMovementMode Mode)
	{
		switch (Mode)
		{
		case MOVE_None:           return TEXT("None");
		case MOVE_Walking:        return TEXT("Walking");
		case MOVE_NavWalking:     return TEXT("NavWalking");
		case MOVE_Falling:        return TEXT("Falling");
		case MOVE_Swimming:       return TEXT("Swimming");
		case MOVE_Flying:         return TEXT("Flying");
		case MOVE_Custom:         return TEXT("Custom");
		default:                  return TEXT("Other");
		}
	}

	static UWorld* FindActivePIEWorld()
	{
		if (!GEngine) { return nullptr; }
		for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
		{
			if ((Ctx.WorldType == EWorldType::PIE || Ctx.WorldType == EWorldType::Game) && Ctx.World())
			{
				return Ctx.World();
			}
		}
		return nullptr;
	}

	static void DestroyAllEnemies(UWorld* World)
	{
		if (!World) { return; }
		TArray<AAshenEnemyCharacter*> ToDestroy;
		for (TActorIterator<AAshenEnemyCharacter> It(World); It; ++It)
		{
			if (*It) { ToDestroy.Add(*It); }
		}
		for (AAshenEnemyCharacter* E : ToDestroy)
		{
			if (AController* Ctrl = E->GetController())
			{
				Ctrl->UnPossess();
				Ctrl->Destroy();
			}
			E->Destroy();
		}
	}

	static AAshenEnemyCharacter* SpawnGoblin(
		UWorld* World,
		const FVector& Loc,
		const FRotator& Rot,
		AAshenCharacter* TargetPlayer,
		int32 Seed,
		bool bAlertAggro,
		const FName SquadId)
	{
		UAshenEnemyArchetype* Arch = LoadObject<UAshenEnemyArchetype>(nullptr, UAshenEnemyArchetype::GoblinSwarmerPath);
		if (!Arch)
		{
			return nullptr;
		}
		const FTransform TM(Rot, Loc);
		AAshenEnemyCharacter* Enemy = World->SpawnActorDeferred<AAshenEnemyCharacter>(
			AAshenEnemyCharacter::StaticClass(),
			TM,
			nullptr,
			nullptr,
			ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
		if (!Enemy)
		{
			return nullptr;
		}
		Enemy->SetWeaponVariantIndex(Seed % 2);
		Enemy->ApplyArchetype(Arch, 0);
		Enemy->FinishSpawning(TM);
		if (AAshenAIController* AI = Cast<AAshenAIController>(Enemy->GetController()))
		{
			FAshenSquadConfig Cfg;
			Cfg.Policy = EAshenTokenPolicy::PerTargetPool;
			Cfg.MaxConcurrentAttackers = 2;
			Cfg.SharedEncounterCapSolo = 2;
			Cfg.EncounterSeed = Seed;
			AI->SetAISeed(Seed);
			AI->SetHomeArea(Loc, 1200.f);
			AI->SetRequireLineOfSightToAggro(false);
			AI->SetSquad(SquadId, Cfg);
			if (bAlertAggro && TargetPlayer)
			{
				AI->AlertAggro(false, TargetPlayer);
			}
		}
		return Enemy;
	}

	static void LockCameraExposure(UCameraComponent* Cam, bool bDarkMap)
	{
		if (!Cam) { return; }
		Cam->PostProcessBlendWeight = 1.0f;
		Cam->PostProcessSettings.bOverride_AutoExposureMethod = true;
		Cam->PostProcessSettings.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
		Cam->PostProcessSettings.bOverride_AutoExposureBias = true;
		Cam->PostProcessSettings.AutoExposureBias = bDarkMap ? 0.5f : 0.0f;
		Cam->PostProcessSettings.bOverride_AutoExposureMinBrightness = true;
		Cam->PostProcessSettings.bOverride_AutoExposureMaxBrightness = true;
		const float FixedEv = bDarkMap ? 0.25f : 1.0f;
		Cam->PostProcessSettings.AutoExposureMinBrightness = FixedEv;
		Cam->PostProcessSettings.AutoExposureMaxBrightness = FixedEv;
	}

	/**
	 * Deterministic 60 fps fixed-timestep PIE sequence capture command.
	 * Steps simulation by exact 1/60s, pauses world while FScreenshotRequest flushes PNG to disk,
	 * logs full per-frame enemy/player/bone/audio/vfx telemetry JSON, and fails closed on missing frames.
	 */
	class FAshenVT2CaptureCommand : public IAutomationLatentCommand
	{
	public:
		FAshenVT2CaptureCommand(FAutomationTestBase* InTest, EVT2Scenario InScenario, FString InSeqName, bool bInExternalCam, bool bInDarkMap, int32 InTotalFrames)
			: Test(InTest)
			, Scenario(InScenario)
			, SeqName(MoveTemp(InSeqName))
			, bExternalCam(bInExternalCam)
			, bDarkMap(bInDarkMap)
			, TotalFrames(InTotalFrames)
		{
		}

		virtual ~FAshenVT2CaptureCommand() override
		{
			RestoreTimeStep();
		}

		virtual bool Update() override
		{
			UWorld* PIEWorld = FindActivePIEWorld();
			if (!PIEWorld)
			{
				if (++WaitPIETicks > 240)
				{
					Test->AddError(FString::Printf(TEXT("VT2Capture(%s): PIE world never became active"), *SeqName));
					RestoreTimeStep();
					return true;
				}
				return false;
			}

			if (!bInitialized)
			{
				APlayerController* PC = PIEWorld->GetFirstPlayerController();
				for (TActorIterator<AAshenCharacter> It(PIEWorld); It; ++It)
				{
					PlayerChar = *It;
					break;
				}
				if (!PC || !PlayerChar.IsValid())
				{
					if (++WaitSetupTicks > 240)
					{
						Test->AddError(FString::Printf(TEXT("VT2Capture(%s): Missing PlayerController or AAshenCharacter"), *SeqName));
						RestoreTimeStep();
						return true;
					}
					return false;
				}

				if (WarmupTicks < 36)
				{
					++WarmupTicks;
					return false;
				}

				// Save and enforce exact 60 fps fixed timestep
				bPrevUseFixed = FApp::UseFixedTimeStep();
				PrevFixedDelta = FApp::GetFixedDeltaTime();
				bFixedStepSet = true;
				FApp::SetUseFixedTimeStep(true);
				FApp::SetFixedDeltaTime(1.0 / 60.0);

				bVfxOff = IsVfxOffRequested();
				const FString Suffix = (bVfxOff && (Scenario == EVT2Scenario::VFXBright || Scenario == EVT2Scenario::VFXDark))
					? TEXT("_vfx_off")
					: TEXT("");
				OutDir = FPaths::Combine(ResolveOutRoot(), SeqName + Suffix);
				IFileManager::Get().MakeDirectory(*OutDir, true);
				TArray<FString> OldFiles;
				IFileManager::Get().FindFiles(OldFiles, *FPaths::Combine(OutDir, TEXT("*.*")), true, false);
				for (const FString& Old : OldFiles)
				{
					IFileManager::Get().Delete(*FPaths::Combine(OutDir, Old), false, true);
				}

				if (AHUD* Hud = PC->GetHUD())
				{
					Hud->bShowHUD = false;
				}

				// Configure Audio & VFX telemetry recording
				if (UAshenAudioSubsystem* AudioSub = PIEWorld->GetSubsystem<UAshenAudioSubsystem>())
				{
					AudioSub->ResetTelemetryLog();
					AudioSub->SetTelemetryRecordingEnabled(true);
				}
				if (UAshenCombatVFXSubsystem* VfxSub = PIEWorld->GetSubsystem<UAshenCombatVFXSubsystem>())
				{
					VfxSub->ResetTelemetryLog();
					VfxSub->SetTelemetryRecordingEnabled(true);
					VfxSub->SetSuppressVFXForTest(bVfxOff);
				}

				if (!SetupScenario(PIEWorld, PC))
				{
					CleanupAndRestore(PIEWorld);
					return true;
				}

				// Let spawned goblins & AnimBP settle 10 frames before recording frame 0
				SettleTicks = 10;
				bInitialized = true;
				return false;
			}

			if (SettleTicks > 0)
			{
				UpdateExternalCamera(PIEWorld->GetFirstPlayerController());
				--SettleTicks;
				if (SettleTicks == 0)
				{
					// Snapshot initial enemy positions after floor settle
					InitialEnemyPos.Reset();
					for (const TWeakObjectPtr<AAshenEnemyCharacter>& WE : TrackedEnemies)
					{
						InitialEnemyPos.Add(WE.IsValid() ? WE->GetActorLocation() : FVector::ZeroVector);
					}
					if (UAshenAudioSubsystem* AudioSub = PIEWorld->GetSubsystem<UAshenAudioSubsystem>())
					{
						AudioSub->ResetTelemetryLog();
					}
					if (UAshenCombatVFXSubsystem* VfxSub = PIEWorld->GetSubsystem<UAshenCombatVFXSubsystem>())
					{
						VfxSub->ResetTelemetryLog();
					}
					LastAudioCount = 0;
					LastVfxCount = 0;
				}
				return false;
			}

			if (bWaitingForPng)
			{
				if (IFileManager::Get().FileExists(*CurrentShotPath))
				{
					bWaitingForPng = false;
					PngWaitTicks = 0;
					++FrameIdx;
					UGameplayStatics::SetGamePaused(PIEWorld, false);
					if (FrameIdx >= TotalFrames)
					{
						FinalizeTelemetry(PIEWorld);
						CleanupAndRestore(PIEWorld);
						return true;
					}
					return false;
				}
				if (++PngWaitTicks > 60)
				{
					Test->AddError(FString::Printf(TEXT("VT2Capture(%s): Timed out waiting for %s"), *SeqName, *CurrentShotPath));
					CleanupAndRestore(PIEWorld);
					return true;
				}
				return false;
			}

			// One unpaused 1/60s tick just completed — drive scripted input for this frame, capture telemetry, pause & screenshot
			APlayerController* PC = PIEWorld->GetFirstPlayerController();
			if (!PC || !PlayerChar.IsValid())
			{
				Test->AddError(FString::Printf(TEXT("VT2Capture(%s): Lost player at frame %d"), *SeqName, FrameIdx));
				CleanupAndRestore(PIEWorld);
				return true;
			}

			DriveScenarioFrame(PIEWorld, PC, FrameIdx);
			UpdateExternalCamera(PC);
			RecordFrameTelemetry(PIEWorld, PC, FrameIdx);

			CurrentShotPath = FPaths::Combine(OutDir, FString::Printf(TEXT("f_%04d.png"), FrameIdx));
			UGameplayStatics::SetGamePaused(PIEWorld, true);
			FScreenshotRequest::RequestScreenshot(CurrentShotPath, false, false);
			bWaitingForPng = true;
			PngWaitTicks = 0;
			return false;
		}

	private:
		void RestoreTimeStep()
		{
			if (bFixedStepSet)
			{
				FApp::SetUseFixedTimeStep(bPrevUseFixed);
				FApp::SetFixedDeltaTime(PrevFixedDelta);
				bFixedStepSet = false;
			}
		}

		void CleanupAndRestore(UWorld* PIEWorld)
		{
			if (PIEWorld)
			{
				UGameplayStatics::SetGamePaused(PIEWorld, false);
				if (UAshenAudioSubsystem* AudioSub = PIEWorld->GetSubsystem<UAshenAudioSubsystem>())
				{
					AudioSub->SetTelemetryRecordingEnabled(false);
				}
				if (UAshenCombatVFXSubsystem* VfxSub = PIEWorld->GetSubsystem<UAshenCombatVFXSubsystem>())
				{
					VfxSub->SetSuppressVFXForTest(false);
					VfxSub->SetTelemetryRecordingEnabled(false);
				}
				if (PlayerChar.IsValid())
				{
					if (APlayerController* PC = PIEWorld->GetFirstPlayerController())
					{
						PC->SetViewTarget(PlayerChar.Get());
					}
				}
			}
			RestoreTimeStep();
		}

		bool SetupScenario(UWorld* World, APlayerController* PC)
		{
			AAshenCharacter* Char = PlayerChar.Get();
			if (!Char) { return false; }

			DestroyAllEnemies(World);
			TrackedEnemies.Reset();

			Char->UnsheatheWeaponForCombat();
			if (UAshenCombatComponent* Combat = Char->GetCombatComponent())
			{
				Combat->ResetCombatState();
			}
			Char->RestoreVitalsForShrineRest();

			// Pick clean flat arena center for each map (in L_DungeonGym, stay at real PlayerStart facing down the torchlit corridor!)
			const FVector BaseOrigin = bDarkMap ? Char->GetActorLocation() : FVector(220.f, 0.f, 96.f);
			const FRotator BaseFacing = bDarkMap ? FRotator(0.f, Char->GetActorRotation().Yaw, 0.f) : FRotator(0.f, 0.f, 0.f);
			const FVector Fwd = BaseFacing.Vector();
			const FVector Right = FRotationMatrix(BaseFacing).GetScaledAxis(EAxis::Y);
			const FRotator FaceBack = (BaseFacing + FRotator(0.f, 180.f, 0.f)).GetNormalized();

			Char->SetActorLocationAndRotation(BaseOrigin, BaseFacing, false, nullptr, ETeleportType::TeleportPhysics);
			PC->SetControlRotation(FRotator(-11.f, BaseFacing.Yaw, 0.f));

			if (Scenario == EVT2Scenario::VFXBright || Scenario == EVT2Scenario::VFXDark)
			{
				LockCameraExposure(Char->GetFirstPersonCamera(), bDarkMap);
			}

			if (bExternalCam)
			{
				FActorSpawnParameters SP;
				SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				InspectCam = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), BaseOrigin, FRotator::ZeroRotator, SP);
				if (!InspectCam.IsValid())
				{
					Test->AddError(FString::Printf(TEXT("VT2Capture(%s): Failed spawning InspectCam"), *SeqName));
					return false;
				}
				if (Scenario == EVT2Scenario::VFXBright || Scenario == EVT2Scenario::VFXDark)
				{
					LockCameraExposure(InspectCam->GetCameraComponent(), bDarkMap);
				}
				PC->SetViewTarget(InspectCam.Get());
			}
			else
			{
				PC->SetViewTarget(Char);
			}

			const FName SquadId(TEXT("VT2CaptureSquad"));

			if (Scenario == EVT2Scenario::Push1PAndExt || Scenario == EVT2Scenario::VFXBright || Scenario == EVT2Scenario::VFXDark)
			{
				const TArray<FVector> LocalOffsets = {
					Fwd * 165.f + FVector(0.f, 0.f, -18.f),
					Fwd * 175.f - Right * 58.f + FVector(0.f, 0.f, -18.f),
					Fwd * 175.f + Right * 58.f + FVector(0.f, 0.f, -18.f)
				};
				for (int32 i = 0; i < LocalOffsets.Num(); ++i)
				{
					const bool bAlert = false; // Scripted timing for exact repeatable push/cleave frames
					AAshenEnemyCharacter* G = SpawnGoblin(World, BaseOrigin + LocalOffsets[i], FaceBack, Char, 2001 + i, bAlert, SquadId);
					if (!G)
					{
						Test->AddError(FString::Printf(TEXT("VT2Capture(%s): Failed spawning goblin %d"), *SeqName, i));
						return false;
					}
					TrackedEnemies.Add(G);
				}
			}
			else if (Scenario == EVT2Scenario::GoblinFluidity)
			{
				// Live StateTree Goblin charging from 520 cm away -> attack -> stagger -> recover -> prowl/roar
				AAshenEnemyCharacter* G = SpawnGoblin(World, BaseOrigin + Fwd * 520.f + FVector(0.f, 0.f, -21.f), FaceBack, Char, 3001, true, SquadId);
				if (!G)
				{
					Test->AddError(TEXT("VT2Capture(goblin): Failed spawning live StateTree goblin"));
					return false;
				}
				TrackedEnemies.Add(G);
			}
			else if (Scenario == EVT2Scenario::Player1PMoveset)
			{
				// Two goblins squarely in 1P center-frame at melee reach so swings connect visibly with hitstop + trails
				AAshenEnemyCharacter* G1 = SpawnGoblin(World, BaseOrigin + Fwd * 178.f - Right * 18.f + FVector(0.f, 0.f, -21.f), FaceBack, Char, 4001, false, SquadId);
				AAshenEnemyCharacter* G2 = SpawnGoblin(World, BaseOrigin + Fwd * 188.f + Right * 52.f + FVector(0.f, 0.f, -21.f), FaceBack, Char, 4002, false, SquadId);
				if (!G1 || !G2)
				{
					Test->AddError(TEXT("VT2Capture(1p): Failed spawning target goblins"));
					return false;
				}
				TrackedEnemies.Add(G1);
				TrackedEnemies.Add(G2);
			}

			return true;
		}

		void DriveScenarioFrame(UWorld* World, APlayerController* PC, int32 F)
		{
			AAshenCharacter* Char = PlayerChar.Get();
			UAshenCombatComponent* Combat = Char ? Char->GetCombatComponent() : nullptr;
			if (!Char || !Combat) { return; }

			if (Scenario == EVT2Scenario::Push1PAndExt)
			{
				if (F == 6)
				{
					Combat->StartBlock();
				}
				else if (F == 12)
				{
					Combat->RequestPushOrBash();
				}
				else if (F == 22)
				{
					Combat->StopBlock();
				}
			}
			else if (Scenario == EVT2Scenario::GoblinFluidity)
			{
				// Keep player alive and steady while goblin runs in & fights; hit/stagger goblin at frame 78 to test stagger->recover->prowl transition!
				Char->RestoreVitalsForShrineRest();
				if (F == 78 && TrackedEnemies.Num() > 0 && TrackedEnemies[0].IsValid())
				{
					AAshenEnemyCharacter* G = TrackedEnemies[0].Get();
					if (UAshenCombatComponent* EC = G->GetCombatComponent())
					{
						FAshenMeleeHitInfo PushHit;
						PushHit.Attacker = Char;
						PushHit.AttackerCombat = Combat;
						PushHit.AttackVector = EAshenAttackVector::Push;
						PushHit.SwingDirection = (G->GetActorLocation() - Char->GetActorLocation()).GetSafeNormal2D();
						PushHit.HitLocation = G->GetActorLocation() + FVector(0.f, 0.f, 40.f);
						PushHit.BaseDamage = 2.f;
						PushHit.PostureDamage = 20.f;
						PushHit.StaggerImpulse = 320.f;
						PushHit.bBreaksGuard = true;
						EC->ReceiveMeleeHit(PushHit);
					}
				}
			}
			else if (Scenario == EVT2Scenario::VFXBright || Scenario == EVT2Scenario::VFXDark)
			{
				// 0..45: Heavy sweep H1 cleaving 3 goblins (BladeTrail + Blood spray + Decals + Cleave SFX)
				// 50..74: Block + incoming goblin strike (Parry/Block Sparks + Clang)
				// 78..109: Push (Push air cue + grounded stagger)
				if (F == 4)
				{
					Combat->RequestHeavyAttack();
				}
				else if (F == 14)
				{
					// Stage targets cleanly inside H1 sweep arc so both bright & dark captures show direct center-frame arterial cleave VFX!
					const FVector Fwd = Char->GetActorForwardVector();
					const FVector Right = Char->GetActorRightVector();
					const FVector Origin = Char->GetActorLocation();
					const FRotator FacePlayer = (Char->GetActorRotation() + FRotator(0.f, 180.f, 0.f)).GetNormalized();
					const TArray<FVector> StageOffsets = {
						Fwd * 132.f,
						Fwd * 142.f - Right * 46.f,
						Fwd * 142.f + Right * 46.f
					};
					for (int32 i = 0; i < TrackedEnemies.Num() && i < StageOffsets.Num(); ++i)
					{
						if (AAshenEnemyCharacter* G = TrackedEnemies[i].Get())
						{
							const float KeepZ = G->GetActorLocation().Z;
							FVector NewLoc = Origin + StageOffsets[i];
							NewLoc.Z = KeepZ;
							G->SetActorLocationAndRotation(NewLoc, FacePlayer, false, nullptr, ETeleportType::TeleportPhysics);
						}
					}
				}
				else if (F == 48)
				{
					// Heal goblins and reset out of H1 hitstop recovery so timed Parry sparks + ImpactFlash fire deterministically!
					for (const TWeakObjectPtr<AAshenEnemyCharacter>& WE : TrackedEnemies)
					{
						if (AAshenEnemyCharacter* G = WE.Get())
						{
							if (UAshenAttributeSet* Attr = G->GetAttributeSet())
							{
								Attr->SetHealth(Attr->GetMaxHealth());
							}
						}
					}
					Combat->ResetCombatState();
					Combat->StartBlock();
				}
				else if (F == 54 && TrackedEnemies.Num() > 0 && TrackedEnemies[0].IsValid())
				{
					// Deliver a timed block/parry impact directly onto the blocking player so spark VFX & clang fire deterministically!
					AAshenEnemyCharacter* G = TrackedEnemies[0].Get();
					FAshenMeleeHitInfo EnemyStrike;
					EnemyStrike.Attacker = G;
					EnemyStrike.AttackerCombat = G->GetCombatComponent();
					EnemyStrike.AttackVector = EAshenAttackVector::SlashRight;
					EnemyStrike.SwingDirection = (Char->GetActorLocation() - G->GetActorLocation()).GetSafeNormal2D();
					EnemyStrike.HitLocation = Char->GetActorLocation() + Char->GetActorForwardVector() * 88.f + FVector(0.f, 0.f, 22.f);
					EnemyStrike.BaseDamage = 18.f;
					EnemyStrike.PostureDamage = 18.f;
					Combat->ReceiveMeleeHit(EnemyStrike);
				}
				else if (F == 76)
				{
					Combat->StartBlock();
				}
				else if (F == 80)
				{
					Combat->RequestPushOrBash();
				}
				else if (F == 90)
				{
					Combat->StopBlock();
				}
			}
			else if (Scenario == EVT2Scenario::Player1PMoveset)
			{
				// Keep targets alive across showcase
				for (const TWeakObjectPtr<AAshenEnemyCharacter>& WE : TrackedEnemies)
				{
					if (AAshenEnemyCharacter* G = WE.Get())
					{
						if (UAshenAttributeSet* Attr = G->GetAttributeSet())
						{
							if (Attr->GetHealth() < Attr->GetMaxHealth() * 0.5f)
							{
								Attr->SetHealth(Attr->GetMaxHealth());
							}
						}
					}
				}
				// L1 -> L2 -> L3
				if (F == 4)  { Combat->RequestLightAttack(); }
				if (F == 24) { Combat->RequestLightAttack(); }
				if (F == 48) { Combat->RequestLightAttack(); }
				// H1 -> H2
				if (F == 86)  { Combat->ResetCombatState(); Combat->RequestHeavyAttack(); }
				if (F == 118) { Combat->RequestHeavyAttack(); }
				// Block -> Push -> PushAttack
				if (F == 156) { Combat->ResetCombatState(); Combat->StartBlock(); }
				if (F == 162) { Combat->RequestPushOrBash(); }
				if (F == 168) { Combat->RequestPushAttack(); }
				if (F == 184) { Combat->StopBlock(); }
				// Kick
				if (F == 192) { Combat->ResetCombatState(); Combat->RequestAttackVector(EAshenAttackVector::Kick); }
			}
		}

		void UpdateExternalCamera(APlayerController* PC)
		{
			if (!bExternalCam || !InspectCam.IsValid() || !PlayerChar.IsValid()) { return; }
			const FVector PlayerLoc = PlayerChar->GetActorLocation();
			if (Scenario == EVT2Scenario::Push1PAndExt)
			{
				// Side-3/4 view showing player + all 3 goblins' feet and ground contact cleanly without foreground occlusion
				const FVector Focus = PlayerLoc + FVector(150.f, 0.f, -18.f);
				const FVector CamPos = Focus + FVector(25.f, 355.f, 82.f);
				InspectCam->SetActorLocationAndRotation(CamPos, (Focus - CamPos).Rotation());
			}
			else if (Scenario == EVT2Scenario::GoblinFluidity && TrackedEnemies.Num() > 0 && TrackedEnemies[0].IsValid())
			{
				const FVector GLoc = TrackedEnemies[0]->GetActorLocation();
				const FVector Focus = GLoc + FVector(0.f, 0.f, 15.f);
				const FVector CamPos = Focus + FVector(-140.f, 220.f, 65.f);
				InspectCam->SetActorLocationAndRotation(CamPos, (Focus - CamPos).Rotation());
			}
		}

		void RecordFrameTelemetry(UWorld* World, APlayerController* PC, int32 F)
		{
			AAshenCharacter* Char = PlayerChar.Get();
			UAshenCombatComponent* Combat = Char ? Char->GetCombatComponent() : nullptr;

			FVector CamLoc = FVector::ZeroVector;
			FRotator CamRot = FRotator::ZeroRotator;
			PC->GetPlayerViewPoint(CamLoc, CamRot);
			const float CamFov = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetFOVAngle() : 90.f;

			FVector BladeTip = FVector::ZeroVector;
			bool bTrailVis = false;
			if (Char && Char->GetFirstPersonBladeTrail())
			{
				bTrailVis = Char->GetFirstPersonBladeTrail()->IsVisible();
			}
			if (Char && Char->GetFirstPersonWeaponMeshComp())
			{
				BladeTip = Char->GetFirstPersonWeaponMeshComp()->GetComponentLocation() + Char->GetFirstPersonWeaponMeshComp()->GetUpVector() * 82.f;
			}

			// Collect per-enemy telemetry
			TArray<FString> EnemyRows;
			static const FName TrackedBones[] = {
				FName(TEXT("pelvis")), FName(TEXT("spine_02")), FName(TEXT("head")),
				FName(TEXT("clavicle_r")), FName(TEXT("upperarm_r")), FName(TEXT("hand_r")),
				FName(TEXT("thigh_l")), FName(TEXT("thigh_r"))
			};
			for (int32 i = 0; i < TrackedEnemies.Num(); ++i)
			{
				AAshenEnemyCharacter* G = TrackedEnemies[i].Get();
				if (!G) { continue; }
				const FVector Pos = G->GetActorLocation();
				const FVector InitPos = InitialEnemyPos.IsValidIndex(i) ? InitialEnemyPos[i] : Pos;
				const float DeltaZ = Pos.Z - InitPos.Z;
				const float HorizDisp = FVector::Dist2D(Pos, InitPos);
				const UCharacterMovementComponent* CMC = G->GetCharacterMovement();
				const FString MoveMode = CMC ? MovementModeToString(CMC->MovementMode) : TEXT("None");
				const float Vel2D = G->GetVelocity().Size2D();

				FString ActiveMontageName = TEXT("None");
				float MontageWeight = 0.f;
				float MontagePos = -1.f;
				float AnimGroundSpeed = 0.f;
				float AnimDirDeg = 0.f;
				if (UAshenEnemyAnimInstance* EAnim = G->GetEnemy3PAnimInstance())
				{
					AnimGroundSpeed = EAnim->GroundSpeed;
					AnimDirDeg = EAnim->DirectionDeg;
					if (UAnimMontage* CurM = EAnim->GetCurrentActiveMontage())
					{
						ActiveMontageName = CurM->GetName();
						if (const FAnimMontageInstance* MInst = EAnim->GetActiveInstanceForMontage(CurM))
						{
							MontageWeight = MInst->GetWeight();
						}
						MontagePos = EAnim->Montage_GetPosition(CurM);
					}
				}
				const UAshenCombatComponent* EC = G->GetCombatComponent();
				const FString EPhase = EC ? CombatPhaseToString(EC->GetPhase()) : TEXT("None");
				const bool bEStag = EC ? EC->IsStaggered() : false;

				TArray<FString> BoneRows;
				FVector FootL = FVector::ZeroVector;
				FVector FootR = FVector::ZeroVector;
				float PelvisOffset2D = 0.f;
				if (const USkeletalMeshComponent* Skel = G->GetMesh())
				{
					FootL = Skel->GetBoneLocation(FName(TEXT("foot_l")), EBoneSpaces::WorldSpace);
					FootR = Skel->GetBoneLocation(FName(TEXT("foot_r")), EBoneSpaces::WorldSpace);
					const FVector PelvisW = Skel->GetBoneLocation(FName(TEXT("pelvis")), EBoneSpaces::WorldSpace);
					PelvisOffset2D = FVector::Dist2D(PelvisW, Pos);
					if (Scenario == EVT2Scenario::GoblinFluidity)
					{
						for (const FName& BName : TrackedBones)
						{
							const int32 BIdx = Skel->GetBoneIndex(BName);
							if (BIdx != INDEX_NONE)
							{
								const FQuat BQ = Skel->GetBoneQuaternion(BName, EBoneSpaces::WorldSpace).GetNormalized();
								BoneRows.Add(FString::Printf(TEXT("\"%s\":[%.5f,%.5f,%.5f,%.5f]"), *BName.ToString(), BQ.X, BQ.Y, BQ.Z, BQ.W));
							}
						}
					}
				}

				EnemyRows.Add(FString::Printf(
					TEXT("{\"idx\":%d,\"pos\":[%.2f,%.2f,%.2f],\"delta_z_cm\":%.2f,\"horiz_disp_cm\":%.2f,\"pelvis_offset_cm\":%.2f,\"move_mode\":\"%s\",\"vel_2d\":%.2f,\"anim_speed\":%.2f,\"anim_dir_deg\":%.2f,\"phase\":\"%s\",\"staggered\":%s,\"montage\":\"%s\",\"montage_weight\":%.3f,\"montage_pos\":%.3f,\"foot_l\":[%.2f,%.2f,%.2f],\"foot_r\":[%.2f,%.2f,%.2f],\"bones\":{%s}}"),
					i, Pos.X, Pos.Y, Pos.Z, DeltaZ, HorizDisp, PelvisOffset2D, *MoveMode, Vel2D, AnimGroundSpeed, AnimDirDeg,
					*EPhase, bEStag ? TEXT("true") : TEXT("false"), *JsonEscape(ActiveMontageName),
					MontageWeight, MontagePos,
					FootL.X, FootL.Y, FootL.Z, FootR.X, FootR.Y, FootR.Z,
					*FString::Join(BoneRows, TEXT(","))));
			}

			// Collect newly emitted audio events since last frame
			TArray<FString> AudioRows;
			if (const UAshenAudioSubsystem* AudioSub = World->GetSubsystem<UAshenAudioSubsystem>())
			{
				const TArray<FAshenAudioTelemetryEvent>& Log = AudioSub->GetTelemetryLog();
				for (int32 i = LastAudioCount; i < Log.Num(); ++i)
				{
					const FAshenAudioTelemetryEvent& E = Log[i];
					AudioRows.Add(FString::Printf(
						TEXT("{\"t\":%.4f,\"event\":\"%s\",\"asset\":\"%s\",\"vol\":%.3f,\"pitch\":%.3f,\"throttled\":%s,\"played\":%s}"),
						E.TimeSec, *JsonEscape(E.EventName), *JsonEscape(E.SoundAssetPath),
						E.Volume, E.Pitch, E.bThrottled ? TEXT("true") : TEXT("false"), E.bPlayed ? TEXT("true") : TEXT("false")));
				}
				LastAudioCount = Log.Num();
			}

			// Collect newly emitted VFX events since last frame
			TArray<FString> VfxRows;
			if (const UAshenCombatVFXSubsystem* VfxSub = World->GetSubsystem<UAshenCombatVFXSubsystem>())
			{
				const TArray<FAshenVFXTelemetryEvent>& Log = VfxSub->GetTelemetryLog();
				for (int32 i = LastVfxCount; i < Log.Num(); ++i)
				{
					const FAshenVFXTelemetryEvent& E = Log[i];
					VfxRows.Add(FString::Printf(
						TEXT("{\"t\":%.4f,\"kind\":\"%s\",\"asset\":\"%s\",\"loc\":[%.1f,%.1f,%.1f],\"suppressed\":%s}"),
						E.TimeSec, *JsonEscape(E.Kind), *JsonEscape(E.AssetPath),
						E.Location.X, E.Location.Y, E.Location.Z, E.bSuppressed ? TEXT("true") : TEXT("false")));
				}
				LastVfxCount = Log.Num();
			}

			const FString PPhase = Combat ? CombatPhaseToString(Combat->GetPhase()) : TEXT("None");
			const FString PNode = Combat ? Combat->GetCurrentComboNodeId().ToString() : TEXT("None");
			const float PElapsed = Combat ? Combat->GetPhaseElapsed() : 0.f;
			const float PDur = Combat ? Combat->GetPhaseDuration() : 0.f;
			const bool bHitstop = Combat ? Combat->IsInHitstop() : false;

			FrameJsonRows.Add(FString::Printf(
				TEXT("    {\"frame\":%d,\"time_sec\":%.4f,\"player\":{\"phase\":\"%s\",\"node\":\"%s\",\"phase_elapsed\":%.4f,\"phase_dur\":%.4f,\"hitstop\":%s,\"cam_rot\":[%.2f,%.2f,%.2f],\"cam_fov\":%.2f,\"blade_tip\":[%.1f,%.1f,%.1f],\"trail_vis\":%s},\"enemies\":[%s],\"audio\":[%s],\"vfx\":[%s]}"),
				F, F / 60.0, *PPhase, *JsonEscape(PNode), PElapsed, PDur, bHitstop ? TEXT("true") : TEXT("false"),
				CamRot.Pitch, CamRot.Yaw, CamRot.Roll, CamFov,
				BladeTip.X, BladeTip.Y, BladeTip.Z, bTrailVis ? TEXT("true") : TEXT("false"),
				*FString::Join(EnemyRows, TEXT(",")),
				*FString::Join(AudioRows, TEXT(",")),
				*FString::Join(VfxRows, TEXT(","))));
		}

		void FinalizeTelemetry(UWorld* World)
		{
			int32 Missing = 0;
			for (int32 f = 0; f < TotalFrames; ++f)
			{
				const FString Path = FPaths::Combine(OutDir, FString::Printf(TEXT("f_%04d.png"), f));
				if (!IFileManager::Get().FileExists(*Path))
				{
					++Missing;
					Test->AddError(FString::Printf(TEXT("VT2Capture(%s): Missing frame %s"), *SeqName, *Path));
				}
			}

			const FString JsonPath = FPaths::Combine(OutDir, TEXT("telemetry.json"));
			const FString Doc = FString::Printf(
				TEXT("{\n  \"sequence\": \"%s\",\n  \"fps\": 60,\n  \"vfx_off\": %s,\n  \"frames_expected\": %d,\n  \"frames_missing\": %d,\n  \"frames\": [\n%s\n  ]\n}\n"),
				*JsonEscape(SeqName),
				bVfxOff ? TEXT("true") : TEXT("false"),
				TotalFrames,
				Missing,
				*FString::Join(FrameJsonRows, TEXT(",\n")));
			FFileHelper::SaveStringToFile(Doc, *JsonPath);
			UE_LOG(LogTemp, Display, TEXT("[VT2_CAPTURE] seq=%s frames=%d/%d vfx_off=%d out=%s"),
				*SeqName, TotalFrames - Missing, TotalFrames, bVfxOff ? 1 : 0, *OutDir);
		}

		FAutomationTestBase* Test = nullptr;
		EVT2Scenario Scenario;
		FString SeqName;
		bool bExternalCam = false;
		bool bDarkMap = false;
		int32 TotalFrames = 60;

		bool bInitialized = false;
		bool bFixedStepSet = false;
		bool bPrevUseFixed = false;
		double PrevFixedDelta = 1.0 / 30.0;
		bool bVfxOff = false;
		int32 WaitPIETicks = 0;
		int32 WaitSetupTicks = 0;
		int32 WarmupTicks = 0;
		int32 SettleTicks = 0;
		int32 FrameIdx = 0;
		bool bWaitingForPng = false;
		int32 PngWaitTicks = 0;
		int32 LastAudioCount = 0;
		int32 LastVfxCount = 0;
		FString OutDir;
		FString CurrentShotPath;
		TArray<FString> FrameJsonRows;
		TArray<FVector> InitialEnemyPos;
		TWeakObjectPtr<AAshenCharacter> PlayerChar;
		TWeakObjectPtr<ACameraActor> InspectCam;
		TArray<TWeakObjectPtr<AAshenEnemyCharacter>> TrackedEnemies;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenVT2CapturePushTest,
	"AshenCapture.VT2Feel.Push",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenVT2CapturePushTest::RunTest(const FString& Parameters)
{
	if (!AutomationOpenMap(TEXT("/Game/Maps/L_CombatTestRoom")))
	{
		AddError(TEXT("Failed opening /Game/Maps/L_CombatTestRoom for VT2 Push capture"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(AshenVT2CaptureInternal::FAshenVT2CaptureCommand(this, AshenVT2CaptureInternal::EVT2Scenario::Push1PAndExt, TEXT("push_1p"), false, false, 72));
	ADD_LATENT_AUTOMATION_COMMAND(AshenVT2CaptureInternal::FAshenVT2CaptureCommand(this, AshenVT2CaptureInternal::EVT2Scenario::Push1PAndExt, TEXT("push_ext"), true, false, 72));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenVT2CaptureGoblinTest,
	"AshenCapture.VT2Feel.Goblin",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenVT2CaptureGoblinTest::RunTest(const FString& Parameters)
{
	if (!AutomationOpenMap(TEXT("/Game/Maps/L_CombatTestRoom")))
	{
		AddError(TEXT("Failed opening /Game/Maps/L_CombatTestRoom for VT2 Goblin capture"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(AshenVT2CaptureInternal::FAshenVT2CaptureCommand(this, AshenVT2CaptureInternal::EVT2Scenario::GoblinFluidity, TEXT("goblin_ext"), true, false, 150));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenVT2CaptureVFXBrightTest,
	"AshenCapture.VT2Feel.VFXBright",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenVT2CaptureVFXBrightTest::RunTest(const FString& Parameters)
{
	if (!AutomationOpenMap(TEXT("/Game/Maps/L_CombatTestRoom")))
	{
		AddError(TEXT("Failed opening /Game/Maps/L_CombatTestRoom for VT2 VFXBright capture"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(AshenVT2CaptureInternal::FAshenVT2CaptureCommand(this, AshenVT2CaptureInternal::EVT2Scenario::VFXBright, TEXT("vfx_bright"), false, false, 110));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenVT2CaptureVFXDarkTest,
	"AshenCapture.VT2Feel.VFXDark",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenVT2CaptureVFXDarkTest::RunTest(const FString& Parameters)
{
	if (!AutomationOpenMap(TEXT("/Game/Maps/L_DungeonGym")))
	{
		AddError(TEXT("Failed opening /Game/Maps/L_DungeonGym for VT2 VFXDark capture"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(AshenVT2CaptureInternal::FAshenVT2CaptureCommand(this, AshenVT2CaptureInternal::EVT2Scenario::VFXDark, TEXT("vfx_dark"), false, true, 110));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenVT2CapturePlayer1PTest,
	"AshenCapture.VT2Feel.Player1P",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenVT2CapturePlayer1PTest::RunTest(const FString& Parameters)
{
	if (!AutomationOpenMap(TEXT("/Game/Maps/L_CombatTestRoom")))
	{
		AddError(TEXT("Failed opening /Game/Maps/L_CombatTestRoom for VT2 Player1P capture"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(AshenVT2CaptureInternal::FAshenVT2CaptureCommand(this, AshenVT2CaptureInternal::EVT2Scenario::Player1PMoveset, TEXT("1p_moveset"), false, false, 225));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

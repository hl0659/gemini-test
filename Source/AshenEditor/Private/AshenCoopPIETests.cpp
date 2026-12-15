// Copyright Ashen Spire. All Rights Reserved.
// Real 2-player co-op smoke (docs/COOP_NET_CONTRACT.md): one in-process PIE session = ListenServer host + one NM_Client.
// A client-initiated melee input must travel over the PIE net connection (Server RPC), change the server's combat state
// exactly once, and the owner must receive the server's ReplicatedAttackState back.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "CoreMinimal.h"
#include "AshenAttributeSet.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"

namespace AshenCoopPIE
{
	struct FWorlds
	{
		UWorld* Server = nullptr;
		UWorld* Client = nullptr;
	};

	FWorlds FindPieWorlds()
	{
		FWorlds Out;
		if (!GEngine)
		{
			return Out;
		}
		for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
		{
			if (Ctx.WorldType != EWorldType::PIE || !Ctx.World())
			{
				continue;
			}
			if (Ctx.World()->GetNetMode() == NM_ListenServer)
			{
				Out.Server = Ctx.World();
			}
			else if (Ctx.World()->GetNetMode() == NM_Client)
			{
				Out.Client = Ctx.World();
			}
		}
		return Out;
	}

	AAshenCharacter* FindLocalPawn(UWorld* World)
	{
		for (TActorIterator<AAshenCharacter> It(World); It; ++It)
		{
			if (It->IsLocallyControlled() || It->GetLocalRole() == ROLE_AutonomousProxy)
			{
				return *It;
			}
		}
		return nullptr;
	}

	FString DescribeCharacters(UWorld* World)
	{
		if (!World)
		{
			return TEXT("<null>");
		}
		FString Out;
		for (TActorIterator<AAshenCharacter> It(World); It; ++It)
		{
			Out += FString::Printf(TEXT("[%s role=%d ctrl=%d local=%d] "), *It->GetName(), static_cast<int32>(It->GetLocalRole()), It->GetController() != nullptr, It->IsLocallyControlled());
		}
		return Out;
	}

	/** Server-side pawn that belongs to the remote (client) player. */
	AAshenCharacter* FindRemotePawn(UWorld* ServerWorld)
	{
		for (TActorIterator<AAshenCharacter> It(ServerWorld); It; ++It)
		{
			if (It->GetController() && !It->IsLocallyControlled())
			{
				return *It;
			}
		}
		return nullptr;
	}

	class FCoopSmokeCommand : public IAutomationLatentCommand
	{
	public:
		explicit FCoopSmokeCommand(FAutomationTestBase* InTest) : Test(InTest) {}
		virtual ~FCoopSmokeCommand() override { RestorePlaySettings(); }

		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			switch (Stage)
			{
			case EStage::Start:
			{
				ULevelEditorPlaySettings* Settings = GetMutableDefault<ULevelEditorPlaySettings>();
				if (Settings)
				{
					Settings->GetPlayNetMode(SavedPlayNetMode);
					Settings->GetPlayNumberOfClients(SavedNumClients);
					Settings->GetRunUnderOneProcess(SavedRunUnderOneProcess);
					SavedLaunchSeparateServer = Settings->bLaunchSeparateServer;
					// PIE saves its last window size here on shutdown; without this the 2-client session leaves later
					// capture tests at the client's 640x480 window (AshenPIEViewportPin also pins the viewport itself).
					SavedWindowSize = FIntPoint(Settings->NewWindowWidth, Settings->NewWindowHeight);
					SavedWindowPosition = Settings->NewWindowPosition;
					bSavedCenterNewWindow = Settings->CenterNewWindow;
					bSavedPlaySettings = true;

					Settings->SetPlayNetMode(EPlayNetMode::PIE_ListenServer);
					Settings->SetPlayNumberOfClients(2); // host + 1 client
					Settings->SetRunUnderOneProcess(true);
					Settings->bLaunchSeparateServer = false;
				}
				FRequestPlaySessionParams Params;
				Params.WorldType = EPlaySessionWorldType::PlayInEditor;
				GEditor->RequestPlaySession(Params);
				Deadline = Now + 90.0;
				Stage = EStage::WaitWorlds;
				return false;
			}
			case EStage::WaitWorlds:
			{
				const FWorlds W = FindPieWorlds();
				if (W.Server && W.Client)
				{
					Worlds = W;
					Test->TestTrue(TEXT("PIE has a ListenServer world and an NM_Client world"), true);
					Deadline = Now + 60.0;
					Stage = EStage::WaitPawns;
				}
				else if (Now > Deadline)
				{
					Test->AddError(FString::Printf(TEXT("Timed out waiting for ListenServer+Client PIE worlds (server=%d client=%d)"), W.Server != nullptr, W.Client != nullptr));
					Stage = EStage::EndPie;
				}
				return false;
			}
			case EStage::WaitPawns:
			{
				// The client PIE world is replaced while it travels to the server map: never trust a cached world pointer.
				Worlds = FindPieWorlds();
				ClientPawn = Worlds.Client ? FindLocalPawn(Worlds.Client) : nullptr;
				ServerPawnOfClient = Worlds.Server ? FindRemotePawn(Worlds.Server) : nullptr;
				if (ClientPawn.IsValid() && ServerPawnOfClient.IsValid() && ClientPawn->GetCombatComponent() && ServerPawnOfClient->GetCombatComponent())
				{
					Settle = Now + 2.0;
					Stage = EStage::Settle;
				}
				else if (Now > Deadline)
				{
					Test->AddError(FString::Printf(TEXT("Timed out waiting for the client's AAshenCharacter on both worlds (clientPawn=%d serverCopy=%d) client world: %s server world: %s"), ClientPawn.IsValid(), ServerPawnOfClient.IsValid(), *DescribeCharacters(Worlds.Client), *DescribeCharacters(Worlds.Server)));
					Stage = EStage::EndPie;
				}
				return false;
			}
			case EStage::Settle:
			{
				if (Now < Settle)
				{
					return false;
				}
				Worlds = FindPieWorlds();
				ClientPawn = Worlds.Client ? FindLocalPawn(Worlds.Client) : nullptr;
				ServerPawnOfClient = Worlds.Server ? FindRemotePawn(Worlds.Server) : nullptr;
				if (!ClientPawn.IsValid() || !ServerPawnOfClient.IsValid())
				{
					Test->AddError(TEXT("Pawns disappeared while settling (client world was replaced?)"));
					Stage = EStage::EndPie;
					return false;
				}
				Test->TestEqual(TEXT("Client pawn is the AutonomousProxy"), static_cast<int32>(ClientPawn->GetLocalRole()), static_cast<int32>(ROLE_AutonomousProxy));
				Test->TestEqual(TEXT("Server copy of the client pawn has Authority"), static_cast<int32>(ServerPawnOfClient->GetLocalRole()), static_cast<int32>(ROLE_Authority));
				ClientCombat = ClientPawn->GetCombatComponent();
				ServerCombat = ServerPawnOfClient->GetCombatComponent();
				if (!ClientCombat.IsValid() || !ServerCombat.IsValid())
				{
					Test->AddError(TEXT("Combat components disappeared while settling"));
					Stage = EStage::EndPie;
					return false;
				}
				BaseAttacks = ServerCombat->GetTelemetry().AttacksStarted;
				BaseSequence = ClientCombat->GetReplicatedAttackState().SequenceId;
				Test->TestTrue(TEXT("Client pawn starts Idle on the server"), ServerCombat->GetPhase() == EAshenCombatPhase::Idle);
				ClientCombat->RequestAttackPressed(); // non-authority: must forward to ServerRequestAttackPressed, not run locally
				Test->TestTrue(TEXT("Client did not run the swing locally (no prediction)"), ClientCombat->GetTelemetry().AttacksStarted == 0);
				Deadline = Now + 5.0;
				Stage = EStage::WaitAttack;
				return false;
			}
			case EStage::WaitAttack:
			{
				if (!ClientCombat.IsValid() || !ServerCombat.IsValid())
				{
					Test->AddError(TEXT("Combat component became invalid during WaitAttack"));
					Stage = EStage::EndPie;
					return false;
				}
				if (ServerCombat->GetTelemetry().AttacksStarted > BaseAttacks)
				{
					Test->TestEqual(TEXT("Client attack RPC started exactly one server swing"), ServerCombat->GetTelemetry().AttacksStarted, BaseAttacks + 1);
					ClientCombat->RequestAttackReleased();
					Deadline = Now + 5.0;
					Stage = EStage::WaitOwnerReplication;
				}
				else if (Now > Deadline)
				{
					Test->AddError(TEXT("Client RequestAttackPressed never reached the server (AttacksStarted unchanged after 5 s)"));
					Stage = EStage::EndPie;
				}
				return false;
			}
			case EStage::WaitOwnerReplication:
			{
				if (!ClientCombat.IsValid() || !ServerCombat.IsValid())
				{
					Test->AddError(TEXT("Combat component became invalid during WaitOwnerReplication"));
					Stage = EStage::EndPie;
					return false;
				}
				if (ClientCombat->GetReplicatedAttackState().SequenceId != BaseSequence)
				{
					Test->TestTrue(TEXT("Server's ReplicatedAttackState replicated back to the owning client"), true);
					Deadline = Now + 6.0;
					Stage = EStage::WaitIdle;
				}
				else if (Now > Deadline)
				{
					Test->AddError(TEXT("ReplicatedAttackState never reached the owning client (SequenceId unchanged after 5 s)"));
					Stage = EStage::EndPie;
				}
				return false;
			}
			case EStage::WaitIdle:
			{
				if (!ClientCombat.IsValid() || !ServerCombat.IsValid())
				{
					Test->AddError(TEXT("Combat component became invalid during WaitIdle"));
					Stage = EStage::EndPie;
					return false;
				}
				if (ServerCombat->GetPhase() == EAshenCombatPhase::Idle)
				{
					ClientCombat->StartBlock();
					Deadline = Now + 5.0;
					Stage = EStage::WaitBlock;
				}
				else if (Now > Deadline)
				{
					Test->AddError(TEXT("Server swing never returned to Idle"));
					Stage = EStage::EndPie;
				}
				return false;
			}
			case EStage::WaitBlock:
			{
				if (!ClientCombat.IsValid() || !ServerCombat.IsValid())
				{
					Test->AddError(TEXT("Combat component became invalid during WaitBlock"));
					Stage = EStage::EndPie;
					return false;
				}
				if (ServerCombat->IsBlocking())
				{
					Test->TestTrue(TEXT("Client StartBlock RPC put the server copy into Blocking"), true);
					ClientCombat->StopBlock();
					Deadline = Now + 5.0;
					Stage = EStage::WaitUnblock;
				}
				else if (Now > Deadline)
				{
					Test->AddError(TEXT("Client StartBlock never reached the server"));
					Stage = EStage::EndPie;
				}
				return false;
			}
			case EStage::WaitUnblock:
			{
				if (!ClientCombat.IsValid() || !ServerCombat.IsValid())
				{
					Test->AddError(TEXT("Combat component became invalid during WaitUnblock"));
					Stage = EStage::EndPie;
					return false;
				}
				if (!ServerCombat->IsBlocking())
				{
					Test->TestTrue(TEXT("Client StopBlock RPC released the server block"), true);
					bAllStagesPassed = true;
					UE_LOG(LogTemp, Display, TEXT("[COOP_PIE] client->server attack/block RPCs OK: serverAttacks %d->%d, ownerSequenceId %d->%d"),
						BaseAttacks, ServerCombat->GetTelemetry().AttacksStarted, BaseSequence, ClientCombat->GetReplicatedAttackState().SequenceId);
					Stage = EStage::EndPie;
				}
				else if (Now > Deadline)
				{
					Test->AddError(TEXT("Client StopBlock never reached the server"));
					Stage = EStage::EndPie;
				}
				return false;
			}
			case EStage::EndPie:
			{
				GEditor->RequestEndPlayMap();
				Deadline = Now + 30.0;
				Stage = EStage::WaitEnd;
				return false;
			}
			case EStage::WaitEnd:
			{
				const FWorlds W = FindPieWorlds();
				if (!W.Server && !W.Client)
				{
					RestorePlaySettings();
					if (!bAllStagesPassed && !Test->HasAnyErrors())
					{
						Test->AddError(TEXT("Co-op PIE finished without completing every stage (fail closed)"));
					}
					return true;
				}
				if (Now > Deadline)
				{
					RestorePlaySettings();
					Test->AddError(TEXT("PIE did not shut down within 30 s"));
					return true;
				}
				return false;
			}
			}
			return true;
		}

	private:
		void RestorePlaySettings()
		{
			if (!bSavedPlaySettings)
			{
				return;
			}
			bSavedPlaySettings = false;
			if (ULevelEditorPlaySettings* Settings = GetMutableDefault<ULevelEditorPlaySettings>())
			{
				Settings->SetPlayNetMode(SavedPlayNetMode);
				Settings->SetPlayNumberOfClients(SavedNumClients);
				Settings->SetRunUnderOneProcess(SavedRunUnderOneProcess);
				Settings->bLaunchSeparateServer = SavedLaunchSeparateServer;
				Settings->NewWindowWidth = SavedWindowSize.X;
				Settings->NewWindowHeight = SavedWindowSize.Y;
				Settings->NewWindowPosition = SavedWindowPosition;
				Settings->CenterNewWindow = bSavedCenterNewWindow;
			}
		}

		enum class EStage : uint8 { Start, WaitWorlds, WaitPawns, Settle, WaitAttack, WaitOwnerReplication, WaitIdle, WaitBlock, WaitUnblock, EndPie, WaitEnd };
		FAutomationTestBase* Test = nullptr;
		EStage Stage = EStage::Start;
		double Deadline = 0.0;
		double Settle = 0.0;
		FWorlds Worlds;
		TWeakObjectPtr<AAshenCharacter> ClientPawn;
		TWeakObjectPtr<AAshenCharacter> ServerPawnOfClient;
		TWeakObjectPtr<UAshenCombatComponent> ClientCombat;
		TWeakObjectPtr<UAshenCombatComponent> ServerCombat;
		bool bAllStagesPassed = false;
		bool bSavedPlaySettings = false;
		EPlayNetMode SavedPlayNetMode = EPlayNetMode::PIE_Standalone;
		int32 SavedNumClients = 1;
		bool SavedRunUnderOneProcess = true;
		bool SavedLaunchSeparateServer = false;
		FIntPoint SavedWindowSize = FIntPoint::ZeroValue;
		FIntPoint SavedWindowPosition = FIntPoint::ZeroValue;
		bool bSavedCenterNewWindow = false;
		int32 BaseAttacks = 0;
		uint8 BaseSequence = 0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenCoopListenServerClientSmokeTest,
	"AshenPIE.CoopListenServerClientSmoke",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenCoopListenServerClientSmokeTest::RunTest(const FString& Parameters)
{
	FAutomationEditorCommonUtils::LoadMap(TEXT("/Game/Maps/L_CombatTestRoom"));
	ADD_LATENT_AUTOMATION_COMMAND(AshenCoopPIE::FCoopSmokeCommand(this));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

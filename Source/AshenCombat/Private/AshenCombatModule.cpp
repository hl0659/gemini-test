// Copyright Ashen Spire. All Rights Reserved.

#include "AshenCombatModule.h"

DEFINE_LOG_CATEGORY(LogAshenCombat);

void FAshenCombatModule::StartupModule()
{
	UE_LOG(LogAshenCombat, Log, TEXT("AshenCombat module started."));
}

void FAshenCombatModule::ShutdownModule()
{
	UE_LOG(LogAshenCombat, Log, TEXT("AshenCombat module shut down."));
}

IMPLEMENT_MODULE(FAshenCombatModule, AshenCombat);

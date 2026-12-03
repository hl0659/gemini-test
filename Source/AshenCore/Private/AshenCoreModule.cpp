// Copyright Ashen Spire. All Rights Reserved.

#include "AshenCoreModule.h"

DEFINE_LOG_CATEGORY(LogAshenCore);

void FAshenCoreModule::StartupModule()
{
	UE_LOG(LogAshenCore, Log, TEXT("AshenCore module started."));
}

void FAshenCoreModule::ShutdownModule()
{
	UE_LOG(LogAshenCore, Log, TEXT("AshenCore module shut down."));
}

IMPLEMENT_PRIMARY_GAME_MODULE(FAshenCoreModule, AshenCore, "AshenSpire");

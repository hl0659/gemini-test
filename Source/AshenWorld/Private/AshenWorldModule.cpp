// Copyright Ashen Spire. All Rights Reserved.

#include "AshenWorldModule.h"

DEFINE_LOG_CATEGORY(LogAshenWorld);

void FAshenWorldModule::StartupModule()
{
	UE_LOG(LogAshenWorld, Log, TEXT("AshenWorld module started."));
}

void FAshenWorldModule::ShutdownModule()
{
	UE_LOG(LogAshenWorld, Log, TEXT("AshenWorld module shut down."));
}

IMPLEMENT_MODULE(FAshenWorldModule, AshenWorld);

// Copyright Ashen Spire. All Rights Reserved.

#include "AshenEditorModule.h"

DEFINE_LOG_CATEGORY(LogAshenEditor);

void FAshenEditorModule::StartupModule()
{
	UE_LOG(LogAshenEditor, Log, TEXT("AshenEditor module started."));
}

void FAshenEditorModule::ShutdownModule()
{
	UE_LOG(LogAshenEditor, Log, TEXT("AshenEditor module shut down."));
}

IMPLEMENT_MODULE(FAshenEditorModule, AshenEditor);

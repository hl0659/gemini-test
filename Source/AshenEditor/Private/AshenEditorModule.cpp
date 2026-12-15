// Copyright Ashen Spire. All Rights Reserved.

#include "AshenEditorModule.h"
#include "AshenPIEViewportPin.h"

DEFINE_LOG_CATEGORY(LogAshenEditor);

void FAshenEditorModule::StartupModule()
{
	AshenPIEViewportPin::Register();
	UE_LOG(LogAshenEditor, Log, TEXT("AshenEditor module started."));
}

void FAshenEditorModule::ShutdownModule()
{
	AshenPIEViewportPin::Unregister();
	UE_LOG(LogAshenEditor, Log, TEXT("AshenEditor module shut down."));
}

IMPLEMENT_MODULE(FAshenEditorModule, AshenEditor);

// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

ASHENEDITOR_API DECLARE_LOG_CATEGORY_EXTERN(LogAshenEditor, Log, All);

class FAshenEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};

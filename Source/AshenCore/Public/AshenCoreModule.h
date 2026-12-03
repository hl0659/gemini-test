// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

ASHENCORE_API DECLARE_LOG_CATEGORY_EXTERN(LogAshenCore, Log, All);

class FAshenCoreModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};

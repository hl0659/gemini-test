// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

ASHENWORLD_API DECLARE_LOG_CATEGORY_EXTERN(LogAshenWorld, Log, All);

class FAshenWorldModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};

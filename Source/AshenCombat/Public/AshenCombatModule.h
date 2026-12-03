// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

ASHENCOMBAT_API DECLARE_LOG_CATEGORY_EXTERN(LogAshenCombat, Log, All);

class FAshenCombatModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};

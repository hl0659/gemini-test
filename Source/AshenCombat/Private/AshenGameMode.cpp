// Copyright Ashen Spire. All Rights Reserved.

#include "AshenGameMode.h"
#include "AshenCharacter.h"
#include "AshenHUD.h"

AAshenGameMode::AAshenGameMode()
{
	DefaultPawnClass = AAshenCharacter::StaticClass();
	HUDClass = AAshenHUD::StaticClass();
}

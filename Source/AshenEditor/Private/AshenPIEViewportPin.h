// Copyright Ashen Spire. All Rights Reserved.

#pragma once

// Pins every PIE game viewport to the 1280x722 capture size while an automation test runs (see the .cpp).
namespace AshenPIEViewportPin
{
	void Register();
	void Unregister();
}

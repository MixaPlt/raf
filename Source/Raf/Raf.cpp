// Copyright Epic Games, Inc. All Rights Reserved.

#include "Raf.h"
#include "Engine/World.h"
#include "Modules/ModuleManager.h"

IMPLEMENT_PRIMARY_GAME_MODULE( FDefaultGameModuleImpl, Raf, "Raf" );

DEFINE_LOG_CATEGORY(LogRaf)

const TCHAR* RafMachineTag(const UWorld* World)
{
	return (World && World->GetNetMode() == NM_Client) ? TEXT("[client]") : TEXT("[host]");
}

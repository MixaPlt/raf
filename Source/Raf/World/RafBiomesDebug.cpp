// Development console commands for the biomes. None of this exists in shipping builds.

#include "RafWorldGenerator.h"
#include "Raf.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/OutputDevice.h"

#if !UE_BUILD_SHIPPING

namespace RafBiomesDebug
{
	/** Returns "[host]" or "[client]", so the log shows which PIE window ran a command */
	const TCHAR* MachineTag(const UWorld* World)
	{
		return (World && World->GetNetMode() == NM_Client) ? TEXT("[client]") : TEXT("[host]");
	}

	/** Compiles the world generator's Biome Library again and repaints this machine's terrain */
	void Rebuild(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		ARafWorldGenerator* const Generator = ARafWorldGenerator::Find(World);
		const FString Message = FString::Printf(TEXT("%s raf.World.RebuildBiomes: %s"), MachineTag(World),
			Generator ? *Generator->RebuildBiomes() : TEXT("this world has no world generator."));
		Ar.Log(Message);
		UE_LOG(LogRaf, Log, TEXT("%s"), *Message);
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice RebuildCommand(
		TEXT("raf.World.RebuildBiomes"),
		TEXT("raf.World.RebuildBiomes: compiles the world generator's Biome Library again and repaints this machine's terrain, so edits to biome, surface and library assets show without restarting PIE. Each PIE window has its own terrain; use raf.Debug.ExecOn for the others."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&Rebuild));
}

#endif // !UE_BUILD_SHIPPING

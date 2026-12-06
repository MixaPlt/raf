// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UWorld;

/** Main log category used across the project */
DECLARE_LOG_CATEGORY_EXTERN(LogRaf, Log, All);

/** Returns "[host]" or "[client]", so logs and debug text show which machine reported */
const TCHAR* RafMachineTag(const UWorld* World);

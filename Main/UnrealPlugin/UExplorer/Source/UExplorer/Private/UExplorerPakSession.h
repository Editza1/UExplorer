#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

/**
 * Shared mount state for the pak session.
 * MountAsync fires OnMounted (game thread) when the paks are ready.
 */
class FUExplorerPakSession
{
public:
	/** Mounts with the current settings on a worker thread; OnDone runs on the game thread. */
	static void MountAsync(TFunction<void(TSharedPtr<FJsonObject>)> OnDone);

	static bool IsMounted()  { return bMounted; }
	static bool IsMounting() { return bMounting; }

	static FString Summary;
	static bool bMounted;
	static bool bMounting;

	/** Fired on the game thread after a successful mount. */
	static FSimpleMulticastDelegate OnMounted;
};

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"
#include "Containers/Ticker.h"
#include "HttpRouteHandle.h"

class UUExplorerContentDataSource;

class FUExplorerModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	static void ImportAllQueuedManifests();

private:
	void RegisterMenus();
	void StartHttpListener();
	void StopHttpListener();
	bool OnTickPollQueue(float DeltaTime);

	FHttpRouteHandle ImportRouteHandle;
	TArray<FHttpRouteHandle> InspectRouteHandles;
	FTSTicker::FDelegateHandle TickerHandle;
	FCriticalSection PendingManifestsMutex;
	TArray<FString> PendingHttpManifests;
	static constexpr uint32 BridgePort = 47291;

	/** Virtual Content Browser data source that exposes pak assets as ghost items. */
	TObjectPtr<UUExplorerContentDataSource> PakDataSource;
};

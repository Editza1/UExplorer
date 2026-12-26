#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"

class SNotificationItem;

/**
 * Imports everything UExplorer can convert from the mounted paks into the game's content plugin (/<GameRoot>/, pak layout).
 * Pipeline: one CUE4Parse export on a worker thread at a time, import on the core ticker (outside the task graph).
 * Resumable: every handled pak path is written to Saved/UExplorer/ImportJournal_<Plugin>.txt and skipped next time.
 */
class FUExplorerBulkImporter
{
public:
	static FUExplorerBulkImporter& Get();

	struct FUExplorerBulkItem
	{
		FString Name;
		FString Path;
		FString Kind;
	};

	void Start();          // mounts first if needed
	void StartFolder(const FString& PakFolderPrefix, bool bForceReimport = true);
	void StartFolders(const TArray<FString>& PakFolderPrefixes, bool bForceReimport = true);
	void StartItems(const TArray<FUExplorerBulkItem>& Items, bool bForceReimport = true);
	void TogglePause();
	void Cancel();
	void ResetJournal();
	bool IsRunning() const { return bRunning; }
	bool IsPaused() const { return bPaused; }

private:
	bool Tick(float Dt);
	void FetchPage();
	void BeginNext();
	void FinishCurrent(const TSharedPtr<class FJsonObject>& ExportResult);
	void LoadJournal();
	void AppendJournal(const FString& Status, const FString& Path, const FString& Detail);
	void UpdateNotification();
	void Stop(const FString& Reason);
	bool IsKindEnabled(const FString& Kind) const;

	using FItem = FUExplorerBulkItem;

	bool bRunning = false;
	bool bPaused = false;
	bool bExportInFlight = false;
	bool bPageInFlight = false;
	bool bIgnoreJournal = false;
	bool bExplicitItemsMode = false;
	TArray<FString> OverridePrefixes;
	TArray<FString> ImportedWorldPackages;
	FString LastImportedPackagePath;
	int32 Total = 0;
	int32 NextOffset = 0;
	int32 Done = 0, Imported = 0, Skipped = 0, Failed = 0, SinceSave = 0;
	TArray<FItem> Queue;
	FItem Current;
	TSet<FString> Journal;
	FString JournalPath;
	double StartTime = 0;
	FTSTicker::FDelegateHandle TickHandle;
	TSharedPtr<SNotificationItem> Notification;
	TSharedPtr<class FJsonObject> PendingResult;
	FCriticalSection ResultLock;
};

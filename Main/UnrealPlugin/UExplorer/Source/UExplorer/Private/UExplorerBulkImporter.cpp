#include "UExplorerBulkImporter.h"

#include "UExplorerPakSession.h"
#include "UExplorerAssetImporter.h"
#include "UExplorerDotNetHost.h"
#include "UExplorerSettings.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Async/Async.h"
#include "ContentBrowserModule.h"
#include "Dom/JsonObject.h"
#include "FileHelpers.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/FileManager.h"
#include "IContentBrowserSingleton.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/UObjectGlobals.h"
#include "Widgets/Notifications/SNotificationList.h"

DEFINE_LOG_CATEGORY_STATIC(LogUExplorerBulk, Log, All);

FUExplorerBulkImporter& FUExplorerBulkImporter::Get()
{
	static FUExplorerBulkImporter Instance;
	return Instance;
}

bool FUExplorerBulkImporter::IsKindEnabled(const FString& Kind) const
{
	const UUExplorerSettings& S = UUExplorerSettings::Get();
	if (Kind == TEXT("StaticMesh")) return S.bImportStaticMeshes;
	if (Kind == TEXT("Material") || Kind == TEXT("MaterialInstance")) return S.bImportMaterials;
	if (Kind == TEXT("Texture")) return S.bImportTextures;
	if (Kind == TEXT("Niagara")) return S.bImportNiagara;
	if (Kind == TEXT("WidgetBlueprint")) return S.bImportWidgets;
	if (Kind == TEXT("LevelSequence")) return S.bImportLevelSequences;
	if (Kind == TEXT("World")) return S.bImportWorlds;
	return false; // skeletal meshes, animations, blueprints, sounds, data assets: no converter yet
}

void FUExplorerBulkImporter::Start()
{
	OverridePrefixes.Reset();
	bIgnoreJournal = false;
	StartFolders({}, false);
}

void FUExplorerBulkImporter::StartFolder(const FString& PakFolderPrefix, bool bForceReimport)
{
	TArray<FString> Prefixes;
	if (!PakFolderPrefix.IsEmpty())
	{
		Prefixes.Add(PakFolderPrefix);
	}
	StartFolders(Prefixes, bForceReimport);
}

void FUExplorerBulkImporter::StartFolders(const TArray<FString>& PakFolderPrefixes, bool bForceReimport)
{
	if (bRunning) return;
	if (!FUExplorerPakSession::IsMounted())
	{
		FUExplorerPakSession::MountAsync([this, PakFolderPrefixes, bForceReimport](TSharedPtr<FJsonObject> Res)
		{
			if (Res.IsValid() && Res->GetBoolField(TEXT("ok"))) StartFolders(PakFolderPrefixes, bForceReimport);
		});
		return;
	}
	if (FUExplorerAssetImporter::OutputPluginName.IsEmpty())
	{
		UE_LOG(LogUExplorerBulk, Error, TEXT("No output plugin set (mount failed?)"));
		return;
	}

	OverridePrefixes = PakFolderPrefixes;
	bExplicitItemsMode = false;
	ImportedWorldPackages.Reset();
	LastImportedPackagePath.Reset();
	bIgnoreJournal = bForceReimport;

	bRunning = true;
	bPaused = false;
	bExportInFlight = bPageInFlight = false;
	Total = NextOffset = Done = Imported = Skipped = Failed = SinceSave = 0;
	Queue.Reset();
	StartTime = FPlatformTime::Seconds();
	JournalPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("UExplorer"), FString::Printf(TEXT("ImportJournal_%s.txt"), *FUExplorerAssetImporter::OutputPluginName));
	if (!bIgnoreJournal)
	{
		LoadJournal();
	}
	else
	{
		Journal.Reset();
	}

	const FString Title = PakFolderPrefixes.Num() == 0
		? TEXT("UExplorer: importing paks...")
		: (PakFolderPrefixes.Num() == 1
			? FString::Printf(TEXT("UExplorer: exporting folder %s..."), *PakFolderPrefixes[0])
			: FString::Printf(TEXT("UExplorer: exporting %d folders..."), PakFolderPrefixes.Num()));
	FNotificationInfo Info(FText::FromString(Title));
	Info.bFireAndForget = false;
	Info.bUseThrobber = true;
	Info.ExpireDuration = 0.0f;
	Notification = FSlateNotificationManager::Get().AddNotification(Info);
	if (Notification.IsValid()) Notification->SetCompletionState(SNotificationItem::CS_Pending);

	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FUExplorerBulkImporter::Tick), 0.0f);
	UE_LOG(LogUExplorerBulk, Display, TEXT("Bulk import into /%s/ started (prefixes=%d, journal=%d)"),
		*FUExplorerAssetImporter::OutputPluginName, PakFolderPrefixes.Num(), Journal.Num());
}

void FUExplorerBulkImporter::StartItems(const TArray<FUExplorerBulkItem>& Items, bool bForceReimport)
{
	if (bRunning || Items.Num() == 0) return;
	if (!FUExplorerPakSession::IsMounted())
	{
		FUExplorerPakSession::MountAsync([this, Items, bForceReimport](TSharedPtr<FJsonObject> Res)
		{
			if (Res.IsValid() && Res->GetBoolField(TEXT("ok"))) StartItems(Items, bForceReimport);
		});
		return;
	}
	if (FUExplorerAssetImporter::OutputPluginName.IsEmpty())
	{
		UE_LOG(LogUExplorerBulk, Error, TEXT("No output plugin set (mount failed?)"));
		return;
	}

	OverridePrefixes.Reset();
	bExplicitItemsMode = true;
	ImportedWorldPackages.Reset();
	LastImportedPackagePath.Reset();
	bIgnoreJournal = bForceReimport;

	bRunning = true;
	bPaused = false;
	bExportInFlight = bPageInFlight = false;
	NextOffset = Done = Imported = Skipped = Failed = SinceSave = 0;
	Queue.Reset();
	StartTime = FPlatformTime::Seconds();
	JournalPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("UExplorer"), FString::Printf(TEXT("ImportJournal_%s.txt"), *FUExplorerAssetImporter::OutputPluginName));
	if (!bIgnoreJournal)
	{
		LoadJournal();
	}
	else
	{
		Journal.Reset();
	}

	TSet<FString> SeenPaths;
	for (const FUExplorerBulkItem& It : Items)
	{
		if (It.Path.IsEmpty() || SeenPaths.Contains(It.Path)) continue;
		SeenPaths.Add(It.Path);
		if (!bIgnoreJournal && Journal.Contains(It.Path)) { ++Done; ++Skipped; continue; }
		Queue.Add(It);
	}
	Total = Done + Queue.Num();
	if (Queue.Num() == 0)
	{
		Stop(TEXT("nothing to import"));
		return;
	}

	const FString Title = FString::Printf(TEXT("UExplorer: bulk importing %d selected assets..."), Total);
	FNotificationInfo Info(FText::FromString(Title));
	Info.bFireAndForget = false;
	Info.bUseThrobber = true;
	Info.ExpireDuration = 0.0f;
	Notification = FSlateNotificationManager::Get().AddNotification(Info);
	if (Notification.IsValid()) Notification->SetCompletionState(SNotificationItem::CS_Pending);

	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FUExplorerBulkImporter::Tick), 0.0f);
	UE_LOG(LogUExplorerBulk, Display, TEXT("Bulk import selected into /%s/ started (%d items, force=%d)"),
		*FUExplorerAssetImporter::OutputPluginName, Queue.Num(), bForceReimport ? 1 : 0);
}

void FUExplorerBulkImporter::TogglePause()
{
	if (!bRunning) return;
	bPaused = !bPaused;
	UpdateNotification();
}

void FUExplorerBulkImporter::Cancel()
{
	if (bRunning) Stop(TEXT("cancelled"));
}

void FUExplorerBulkImporter::ResetJournal()
{
	if (bRunning) return;
	const FString Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("UExplorer"), FString::Printf(TEXT("ImportJournal_%s.txt"), *FUExplorerAssetImporter::OutputPluginName));
	IFileManager::Get().Delete(*Path, false, true, true);
	Journal.Reset();
}

void FUExplorerBulkImporter::LoadJournal()
{
	Journal.Reset();
	TArray<FString> Lines;
	if (FFileHelper::LoadFileToStringArray(Lines, *JournalPath))
	{
		for (const FString& L : Lines)
		{
			TArray<FString> Parts;
			L.ParseIntoArray(Parts, TEXT("\t"), false);
			// failures are retried only when the journal is reset; "inprogress" (crash during that asset) is skipped too
			if (Parts.Num() >= 2) Journal.Add(Parts[1]);
		}
	}
}

void FUExplorerBulkImporter::AppendJournal(const FString& Status, const FString& Path, const FString& Detail)
{
	const FString Line = FString::Printf(TEXT("%s\t%s\t%s\n"), *Status, *Path, *Detail.Replace(TEXT("\n"), TEXT(" ")).Left(300));
	FFileHelper::SaveStringToFile(Line, *JournalPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	Journal.Add(Path);
}

void FUExplorerBulkImporter::FetchPage()
{
	bPageInFlight = true;
	TArray<FString> Prefixes = OverridePrefixes.Num() > 0 ? OverridePrefixes : UUExplorerSettings::Get().ImportFolders;
	const int32 Offset = NextOffset;
	Async(EAsyncExecution::Thread, [this, Prefixes, Offset]()
	{
		TSharedRef<FJsonObject> Req = MakeShared<FJsonObject>();
		Req->SetStringField(TEXT("cmd"), TEXT("enumerate"));
		Req->SetNumberField(TEXT("offset"), Offset);
		Req->SetNumberField(TEXT("count"), 200);
		TArray<TSharedPtr<FJsonValue>> P;
		for (const FString& S : Prefixes) P.Add(MakeShared<FJsonValueString>(S));
		Req->SetArrayField(TEXT("prefixes"), P);
		const TSharedPtr<FJsonObject> Res = FUExplorerDotNetHost::Get().Call(Req);
		AsyncTask(ENamedThreads::GameThread, [this, Res]()
		{
			bPageInFlight = false;
			if (!bRunning) return;
			if (!Res.IsValid() || !Res->GetBoolField(TEXT("ok")))
			{
				Stop(TEXT("enumerate failed: ") + (Res.IsValid() ? Res->GetStringField(TEXT("error")) : FString()));
				return;
			}
			Total = static_cast<int32>(Res->GetNumberField(TEXT("total")));
			const TArray<TSharedPtr<FJsonValue>>* Assets = nullptr;
			int32 Got = 0;
			if (Res->TryGetArrayField(TEXT("assets"), Assets) && Assets)
			{
				for (const TSharedPtr<FJsonValue>& V : *Assets)
				{
					const TSharedPtr<FJsonObject> O = V->AsObject();
					if (!O.IsValid()) continue;
					++Got;
					FItem It{ O->GetStringField(TEXT("name")), O->GetStringField(TEXT("path")), O->GetStringField(TEXT("kind")) };
					if (Journal.Contains(It.Path)) { ++Done; ++Skipped; continue; }
					if (!IsKindEnabled(It.Kind)) { ++Done; ++Skipped; continue; }
					Queue.Add(MoveTemp(It));
				}
			}
			NextOffset += Got;
			if (Got == 0 && Queue.Num() == 0 && !bExportInFlight) Stop(TEXT("finished"));
		});
	});
}

void FUExplorerBulkImporter::BeginNext()
{
	Current = Queue[0];
	Queue.RemoveAt(0);
	bExportInFlight = true;
	AppendJournal(TEXT("inprogress"), Current.Path, Current.Kind); // a crash during this asset won't loop on restart
	const FString Path = Current.Path;
	const FString Name = Current.Name;
	Async(EAsyncExecution::Thread, [this, Path, Name]()
	{
		TSharedRef<FJsonObject> Req = MakeShared<FJsonObject>();
		Req->SetStringField(TEXT("cmd"), TEXT("export"));
		Req->SetStringField(TEXT("path"), Path);
		Req->SetStringField(TEXT("name"), Name);
		TSharedPtr<FJsonObject> Res = FUExplorerDotNetHost::Get().Call(Req);
		FScopeLock Lock(&ResultLock);
		PendingResult = Res.IsValid() ? Res : MakeShared<FJsonObject>();
	});
}

void FUExplorerBulkImporter::FinishCurrent(const TSharedPtr<FJsonObject>& Res)
{
	bExportInFlight = false;
	++Done;
	if (!Res->GetBoolField(TEXT("ok")))
	{
		++Failed;
		FString Msg = Res->GetStringField(TEXT("message"));
		if (Msg.IsEmpty()) Msg = Res->GetStringField(TEXT("error"));
		AppendJournal(TEXT("failed"), Current.Path, TEXT("export: ") + Msg);
		UE_LOG(LogUExplorerBulk, Warning, TEXT("Export failed %s: %s"), *Current.Path, *Msg);
		return;
	}
	const bool bOk = FUExplorerAssetImporter::ImportManifestFile(Res->GetStringField(TEXT("manifest")));
	AppendJournal(bOk ? TEXT("ok") : TEXT("failed"), Current.Path, bOk ? Current.Kind : TEXT("import failed (see log)"));
	if (bOk)
	{
		++Imported;
		const FString DestFolder = FUExplorerAssetImporter::PackagePathToDestFolder(Current.Path, TEXT("/Game/UExplorer"));
		const FString SafeName = FUExplorerAssetImporter::SanitizeAssetName(Current.Name);
		const FString ObjPath = FString::Printf(TEXT("%s/%s.%s"), *DestFolder, *SafeName, *SafeName);
		LastImportedPackagePath = ObjPath;
		if (Current.Kind.Equals(TEXT("World"), ESearchCase::IgnoreCase))
		{
			ImportedWorldPackages.Add(ObjPath);
		}
	}
	else
	{
		++Failed;
	}

	if (++SinceSave >= 25)
	{
		SinceSave = 0;
		UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	}
}

bool FUExplorerBulkImporter::Tick(float)
{
	if (!bRunning) return false;
	TSharedPtr<FJsonObject> Res;
	{
		FScopeLock Lock(&ResultLock);
		Res = PendingResult;
		PendingResult.Reset();
	}
	if (Res.IsValid()) FinishCurrent(Res);

	if (!bPaused && !bExportInFlight)
	{
		if (Queue.Num() > 0) BeginNext();
		else if (bExplicitItemsMode) { Stop(TEXT("finished")); return false; }
		else if (!bPageInFlight)
		{
			if (Total > 0 && NextOffset >= Total) { Stop(TEXT("finished")); return false; }
			FetchPage();
		}
	}
	UpdateNotification();
	return true;
}

void FUExplorerBulkImporter::UpdateNotification()
{
	if (!Notification.IsValid()) return;
	const double Elapsed = FPlatformTime::Seconds() - StartTime;
	Notification->SetText(FText::FromString(FString::Printf(TEXT("UExplorer %s %d / %d  (imported %d, skipped %d, failed %d)  %s  %.0fs"),
		bPaused ? TEXT("paused") : TEXT("importing"), Done, Total, Imported, Skipped, Failed,
		bExportInFlight ? *Current.Name : TEXT(""), Elapsed)));
}

void FUExplorerBulkImporter::Stop(const FString& Reason)
{
	bRunning = false;
	UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
	if (TickHandle.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(TickHandle); TickHandle.Reset(); }
	UE_LOG(LogUExplorerBulk, Display, TEXT("Bulk import %s: %d imported, %d skipped, %d failed of %d"), *Reason, Imported, Skipped, Failed, Total);
	if (Imported > 0 && Reason != TEXT("cancelled"))
	{
		const FString FocusTarget = ImportedWorldPackages.Num() > 0 ? ImportedWorldPackages.Last() : LastImportedPackagePath;
		if (!FocusTarget.IsEmpty())
		{
			FString PkgPath, AssetName;
			if (FocusTarget.Split(TEXT("."), &PkgPath, &AssetName))
			{
				FUExplorerAssetImporter::FocusAssetInContentBrowser(PkgPath, AssetName);
			}
		}
	}
	if (Notification.IsValid())
	{
		UpdateNotification();
		Notification->SetText(FText::FromString(FString::Printf(TEXT("UExplorer import %s: %d imported, %d skipped, %d failed (journal: %s)"), *Reason, Imported, Skipped, Failed, *JournalPath)));
		Notification->SetCompletionState(Failed > 0 && Imported == 0 ? SNotificationItem::CS_Fail : SNotificationItem::CS_Success);
		Notification->ExpireAndFadeout();
		Notification.Reset();
	}
}

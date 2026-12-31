#include "UExplorerPakSession.h"
#include "UExplorerDotNetHost.h"
#include "UExplorerSettings.h"
#include "UExplorerAssetImporter.h"

#include "Async/Async.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Misc/ScopeLock.h"
#include "Widgets/Notifications/SNotificationList.h"

DEFINE_LOG_CATEGORY_STATIC(LogUExplorerSession, Log, All);

// --- static storage ---
FString                  FUExplorerPakSession::Summary;
bool                     FUExplorerPakSession::bMounted  = false;
bool                     FUExplorerPakSession::bMounting = false;
FSimpleMulticastDelegate FUExplorerPakSession::OnMounted;

namespace
{
	/** Callbacks waiting for the mount currently in progress (including the originating caller). */
	FCriticalSection GPendingMountLock;
	TArray<TFunction<void(TSharedPtr<FJsonObject>)>> GPendingMountCallbacks;

	void Notify(const FString& Text, bool bSuccess)
	{
		FNotificationInfo Info(FText::FromString(Text));
		Info.ExpireDuration = bSuccess ? 3.f : 8.f;
		Info.bUseSuccessFailIcons = true;
		if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
			Item->SetCompletionState(bSuccess ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
	}
}

void FUExplorerPakSession::MountAsync(TFunction<void(TSharedPtr<FJsonObject>)> OnDone)
{
	{
		FScopeLock Lock(&GPendingMountLock);
		if (bMounting)
		{
			// A mount is already running: never drop this caller. Queue it so it receives the
			// same result when the in-flight mount completes.
			if (OnDone) GPendingMountCallbacks.Add(MoveTemp(OnDone));
			return;
		}
	}

	FString Error;
	if (!FUExplorerDotNetHost::Get().EnsureLoaded(Error))
	{
		TSharedPtr<FJsonObject> Err = MakeShared<FJsonObject>();
		Err->SetBoolField(TEXT("ok"), false);
		Err->SetStringField(TEXT("error"), Error);
		if (OnDone) OnDone(Err);
		return;
	}

	{
		FScopeLock Lock(&GPendingMountLock);
		if (bMounting)
		{
			if (OnDone) GPendingMountCallbacks.Add(MoveTemp(OnDone));
			return;
		}
		bMounting = true;
		if (OnDone) GPendingMountCallbacks.Add(MoveTemp(OnDone));
	}

	const TSharedRef<FJsonObject> Req = UUExplorerSettings::Get().MakeMountRequest();
	const FString OutputOverride = UUExplorerSettings::Get().OutputPluginName;
	Async(EAsyncExecution::Thread, [Req, OutputOverride]()
	{
		TSharedPtr<FJsonObject> Res = FUExplorerDotNetHost::Get().Call(Req);
		TSharedPtr<FJsonObject> Roots;
		if (Res.IsValid() && Res->GetBoolField(TEXT("ok")))
			Roots = FUExplorerDotNetHost::Get().Call(TEXT("pluginroots"));
		AsyncTask(ENamedThreads::GameThread, [Res, Roots, OutputOverride]()
		{
			const bool bOk = Res.IsValid() && Res->GetBoolField(TEXT("ok"));
			if (bOk)
			{
				bMounted = true;
				Summary = FString::Printf(TEXT("%s (%d files)"),
					*Res->GetStringField(TEXT("game")),
					static_cast<int32>(Res->GetNumberField(TEXT("files"))));

				TMap<FString, FString> PluginRoots;
				const TSharedPtr<FJsonObject>* RootsObj = nullptr;
				if (Roots.IsValid() && Roots->TryGetObjectField(TEXT("roots"), RootsObj) && RootsObj)
					for (const auto& Pair : (*RootsObj)->Values)
						PluginRoots.Add(FString(Pair.Key), Pair.Value->AsString());

				FString GameRoot = Res->GetStringField(TEXT("gameRoot"));
				const FString PluginName = OutputOverride.IsEmpty()
					? (GameRoot.IsEmpty() ? FString(TEXT("UExplorerGame")) : GameRoot)
					: OutputOverride;
				FUExplorerAssetImporter::SetOutputPlugin(PluginName, PluginRoots);

				FString PakingsLabel, PakingsWarning;
				Res->TryGetStringField(TEXT("pakings"), PakingsLabel);
				Res->TryGetStringField(TEXT("pakingsWarning"), PakingsWarning);
				if (!PakingsLabel.IsEmpty())
					UE_LOG(LogUExplorerSession, Display, TEXT("UExPakings: %s"), *PakingsLabel);
				if (!PakingsWarning.IsEmpty())
				{
					UE_LOG(LogUExplorerSession, Warning, TEXT("%s"), *PakingsWarning);
					Notify(PakingsWarning.Left(300), false);
				}

				Notify(FString::Printf(TEXT("UExplorer mounted %s -> imports go to plugin /%s/"),
					*Summary, *FUExplorerAssetImporter::OutputPluginName), true);
			}
			else
			{
				bMounted = false;
				FString MountError;
				if (Res.IsValid()) Res->TryGetStringField(TEXT("error"), MountError);
				if (MountError.IsEmpty()) MountError = Res.IsValid() ? TEXT("mount failed") : TEXT("no response");
				Notify(TEXT("UExplorer mount failed: ") + MountError.Left(300), false);
			}

			TArray<TFunction<void(TSharedPtr<FJsonObject>)>> Callbacks;
			{
				FScopeLock Lock(&GPendingMountLock);
				bMounting = false;
				Callbacks = MoveTemp(GPendingMountCallbacks);
				GPendingMountCallbacks.Reset();
			}

			if (bOk) OnMounted.Broadcast();
			for (TFunction<void(TSharedPtr<FJsonObject>)>& Callback : Callbacks)
			{
				if (Callback) Callback(Res);
			}
		});
	});
}

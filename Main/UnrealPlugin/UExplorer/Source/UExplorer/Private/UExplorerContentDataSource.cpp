#include "UExplorerContentDataSource.h"

#include "UExplorerAssetImporter.h"
#include "UExplorerBulkImporter.h"
#include "UExplorerDotNetHost.h"
#include "UExplorerSettings.h"

#include "Async/Async.h"
#include "AssetDefinition.h"
#include "AssetDefinitionRegistry.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "AssetThumbnail.h"
#include "AudioDecompress.h"
#include "Animation/AnimSequence.h"
#include "ContentBrowserDataFilter.h"
#include "ContentBrowserDataMenuContexts.h"
#include "ContentBrowserDataSubsystem.h"
#include "ContentBrowserItem.h"
#include "ContentBrowserItemData.h"
#include "ContentBrowserMenuContexts.h"
#include "ContentBrowserModule.h"
#include "IContentBrowserSingleton.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Engine/CurveTable.h"
#include "Engine/DataAsset.h"
#include "Engine/DataTable.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "FileHelpers.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundWaveProcedural.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "ToolMenus.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Misc/EngineVersionComparison.h"
#if UE_VERSION_OLDER_THAN(5, 6, 0)
#include "EditorStyleSet.h"
#else
#include "Styling/AppStyle.h"
#endif

// Keep the existing session state alive (MountAsync, IsMounted etc.)
#include "UExplorerPakSession.h"

DEFINE_LOG_CATEGORY_STATIC(LogUExplorerDataSource, Log, All);

// ----------------------------------------------------------------------------
// Helpers
// ----------------------------------------------------------------------------
namespace
{
	void Notify(const FString& Text, bool bSuccess)
	{
		FNotificationInfo Info(FText::FromString(Text));
		Info.ExpireDuration = bSuccess ? 3.f : 8.f;
		Info.bUseSuccessFailIcons = true;
		if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
			Item->SetCompletionState(bSuccess ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
	}

	/** Fire a lambda on the core ticker (safe for asset import — avoids re-entrancy with Interchange). */
	void RunOnTicker(TFunction<void()> Fn)
	{
		FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateLambda([Fn = MoveTemp(Fn)](float) { Fn(); return false; }), 0.f);
	}

	/** Editor icon style set name (4.26 has no FAppStyle; 5.6+ uses FAppStyle). */
	FName GetEditorIconStyleName()
	{
#if UE_VERSION_OLDER_THAN(5, 6, 0)
		return FEditorStyle::GetStyleSetName();
#else
		return FAppStyle::GetAppStyleSetName();
#endif
	}

	bool IsMaterializable(const FString& Kind)
	{
		// Keep double-click/menu eligibility identical to what the exporter + manifest importer
		// support end-to-end. Generic "Asset" and game DataAssets have no converter and must not
		// be presented as importable.
		return FUExplorerBulkImporter::IsImportableKind(Kind);
	}

	bool IsItemDefinitionKind(const FString& Kind)
	{
		return Kind.Contains(TEXT("ItemDefinition"), ESearchCase::IgnoreCase) ||
		       Kind.Contains(TEXT("ItemWrapDefinition"), ESearchCase::IgnoreCase) ||
		       Kind.Equals(TEXT("ItemDefinition"), ESearchCase::IgnoreCase);
	}

	bool IsDataAssetKind(const FString& Kind)
	{
		return IsItemDefinitionKind(Kind) ||
		       Kind.Equals(TEXT("DataAsset"), ESearchCase::IgnoreCase) ||
		       Kind.EndsWith(TEXT("DataAsset"), ESearchCase::IgnoreCase) ||
		       Kind.EndsWith(TEXT("ItemData"), ESearchCase::IgnoreCase);
	}

	/** Map a UExplorer Kind string to its corresponding UE FTopLevelAssetPath for thumbnails, tooltips, and class filtering. */
	FTopLevelAssetPath GetAssetClassPathForKind(const FString& Kind)
	{
		if (Kind == TEXT("Texture"))                     return UTexture2D::StaticClass()->GetClassPathName();
		if (Kind == TEXT("TextureCube"))                 return FTopLevelAssetPath(TEXT("/Script/Engine"), TEXT("TextureCube"));
		if (Kind == TEXT("VolumeTexture"))               return FTopLevelAssetPath(TEXT("/Script/Engine"), TEXT("VolumeTexture"));
		if (Kind == TEXT("CurveLinearColorAtlas"))       return FTopLevelAssetPath(TEXT("/Script/Engine"), TEXT("CurveLinearColorAtlas"));
		if (Kind == TEXT("CurveLinearColor"))            return FTopLevelAssetPath(TEXT("/Script/Engine"), TEXT("CurveLinearColor"));
		if (Kind == TEXT("CurveFloat"))                  return FTopLevelAssetPath(TEXT("/Script/Engine"), TEXT("CurveFloat"));
		if (Kind == TEXT("CurveVector"))                 return FTopLevelAssetPath(TEXT("/Script/Engine"), TEXT("CurveVector"));
		if (Kind == TEXT("Material"))                    return UMaterial::StaticClass()->GetClassPathName();
		if (Kind == TEXT("MaterialInstance"))            return UMaterialInstanceConstant::StaticClass()->GetClassPathName();
		if (Kind == TEXT("MaterialFunction"))            return UMaterialFunction::StaticClass()->GetClassPathName();
		if (Kind == TEXT("MaterialParameterCollection")) return UMaterialParameterCollection::StaticClass()->GetClassPathName();
		if (Kind == TEXT("StaticMesh"))                  return UStaticMesh::StaticClass()->GetClassPathName();
		if (Kind == TEXT("SkeletalMesh"))                return USkeletalMesh::StaticClass()->GetClassPathName();
		if (Kind == TEXT("World"))                       return UWorld::StaticClass()->GetClassPathName();
		if (Kind == TEXT("WidgetBlueprint"))             return FTopLevelAssetPath(TEXT("/Script/UMGEditor"), TEXT("WidgetBlueprint"));
		if (Kind == TEXT("LevelSequence"))               return FTopLevelAssetPath(TEXT("/Script/LevelSequence"), TEXT("LevelSequence"));
		if (Kind == TEXT("NiagaraParameterCollection"))  return FTopLevelAssetPath(TEXT("/Script/Niagara"), TEXT("NiagaraParameterCollection"));
		if (Kind == TEXT("NiagaraParameterCollectionInstance")) return FTopLevelAssetPath(TEXT("/Script/Niagara"), TEXT("NiagaraParameterCollectionInstance"));
		if (Kind == TEXT("Niagara"))                     return FTopLevelAssetPath(TEXT("/Script/Niagara"), TEXT("NiagaraSystem"));
		if (Kind == TEXT("ParticleSystem"))              return FTopLevelAssetPath(TEXT("/Script/Engine"), TEXT("ParticleSystem"));
		if (Kind == TEXT("Blueprint"))                   return UBlueprint::StaticClass()->GetClassPathName();
		if (Kind == TEXT("Animation"))                   return UAnimSequence::StaticClass()->GetClassPathName();
		if (Kind == TEXT("Sound"))                       return USoundWave::StaticClass()->GetClassPathName();
		if (Kind == TEXT("DataTable"))                   return UDataTable::StaticClass()->GetClassPathName();
		if (Kind == TEXT("CurveTable"))                  return UCurveTable::StaticClass()->GetClassPathName();
		if (IsDataAssetKind(Kind))                       return UPrimaryDataAsset::StaticClass()->GetClassPathName();
		return UObject::StaticClass()->GetClassPathName();
	}

	/** Return UE's native Content Browser display name for a UExplorer Kind (e.g. "World" -> "Level"). */
	FString GetKindDisplayName(const FString& Kind)
	{
		const FTopLevelAssetPath ClassPath = GetAssetClassPathForKind(Kind);
		if (ClassPath != UObject::StaticClass()->GetClassPathName() && !IsItemDefinitionKind(Kind))
		{
			if (const UClass* Class = FindObject<UClass>(ClassPath))
			{
				if (const UAssetDefinitionRegistry* Registry = UAssetDefinitionRegistry::Get())
				{
					if (const UAssetDefinition* Def = Registry->GetAssetDefinitionForClass(Class))
					{
						const FText Display = Def->GetAssetDisplayName();
						if (!Display.IsEmpty())
						{
							return Display.ToString();
						}
					}
				}
			}
		}

		if (Kind == TEXT("World"))                       return TEXT("Level");
		if (Kind == TEXT("WidgetBlueprint"))             return TEXT("Widget Blueprint");
		if (Kind == TEXT("LevelSequence"))               return TEXT("Level Sequence");
		if (Kind == TEXT("StaticMesh"))                  return TEXT("Static Mesh");
		if (Kind == TEXT("SkeletalMesh"))                return TEXT("Skeletal Mesh");
		if (Kind == TEXT("MaterialInstance"))            return TEXT("Material Instance");
		if (Kind == TEXT("MaterialFunction"))            return TEXT("Material Function");
		if (Kind == TEXT("MaterialParameterCollection")) return TEXT("Material Parameter Collection");
		if (Kind == TEXT("TextureCube"))                 return TEXT("Texture Cube");
		if (Kind == TEXT("VolumeTexture"))               return TEXT("Volume Texture");
		if (Kind == TEXT("CurveLinearColorAtlas"))       return TEXT("Curve Atlas");
		if (Kind == TEXT("CurveLinearColor"))            return TEXT("Linear Color Curve");
		if (Kind == TEXT("CurveFloat"))                  return TEXT("Float Curve");
		if (Kind == TEXT("CurveVector"))                 return TEXT("Vector Curve");
		if (Kind == TEXT("NiagaraParameterCollection"))  return TEXT("Niagara Parameter Collection");
		if (Kind == TEXT("NiagaraParameterCollectionInstance")) return TEXT("Niagara Parameter Collection Instance");
		if (Kind == TEXT("Niagara"))                     return TEXT("Niagara System");
		if (Kind == TEXT("ParticleSystem"))              return TEXT("Particle System");
		if (Kind == TEXT("Sound"))                       return TEXT("Sound Wave");
		if (Kind == TEXT("DataTable"))                   return TEXT("Data Table");
		if (Kind == TEXT("CurveTable"))                  return TEXT("Curve Table");
		if (Kind == TEXT("Animation"))                   return TEXT("Animation Sequence");
		return Kind;
	}

	TSet<FString> GDiscoveredItemDefinitionKinds;
	bool GKindCacheScanned = false;

	void RecordItemDefinitionKind(const FString& Kind)
	{
		if (IsItemDefinitionKind(Kind) && !Kind.Equals(TEXT("ItemDefinition"), ESearchCase::IgnoreCase))
		{
			GDiscoveredItemDefinitionKinds.Add(Kind);
		}
	}

	/** Resolve a class filter string (either "/Script/Engine.DataAsset" or "DataAsset") to a loaded UClass if possible. */
	UClass* ResolveFilterClass(const FString& ClassNameOrPath)
	{
		if (ClassNameOrPath.IsEmpty()) return nullptr;
		if (ClassNameOrPath.Contains(TEXT(".")))
		{
			const FTopLevelAssetPath Path(ClassNameOrPath);
			if (Path.IsValid())
			{
				if (UClass* Found = FindObject<UClass>(Path)) return Found;
			}
		}
		return FindFirstObject<UClass>(*ClassNameOrPath, EFindFirstObjectOptions::EnsureIfAmbiguous);
	}

	/** Check whether a ghost item's Kind matches a Content Browser class filter entry. */
	bool DoesKindMatchClassFilterEntry(const FString& Kind, const FString& FilterClassStr, bool bRecursive)
	{
		if (FilterClassStr.IsEmpty()) return false;

		// Extract short class name from "/Script/Module.ClassName" or use as-is.
		FString FilterShortName = FilterClassStr;
		int32 DotIdx = INDEX_NONE;
		if (FilterClassStr.FindLastChar(TEXT('.'), DotIdx))
		{
			FilterShortName = FilterClassStr.Mid(DotIdx + 1);
		}

		// Direct match against the pak's Kind name (covers game-specific classes like FortPlaysetPropItemDefinition).
		if (Kind.Equals(FilterShortName, ESearchCase::IgnoreCase))
		{
			return true;
		}

		const FTopLevelAssetPath ItemClassPath = GetAssetClassPathForKind(Kind);
		if (ItemClassPath.ToString().Equals(FilterClassStr, ESearchCase::IgnoreCase) ||
		    ItemClassPath.GetAssetName().ToString().Equals(FilterShortName, ESearchCase::IgnoreCase))
		{
			return true;
		}

		// Check UClass inheritance when recursive (e.g. DataAsset includes PrimaryDataAsset / ItemDefinitions;
		// Texture includes Texture2D; MaterialInterface includes Material & MaterialInstanceConstant).
		if (bRecursive)
		{
			UClass* ItemClass = FindObject<UClass>(ItemClassPath);
			UClass* FilterClass = ResolveFilterClass(FilterClassStr);
			if (ItemClass && FilterClass)
			{
				// Avoid matching generic UObject ("Asset") against UObject unless specifically requested.
				if (ItemClass == UObject::StaticClass() && FilterClass != UObject::StaticClass())
				{
					return false;
				}
				return ItemClass->IsChildOf(FilterClass);
			}
		}

		return false;
	}

	/** Query Unreal's own UAssetDefinitionRegistry for the exact Content Browser colour of each Kind,
	 *  with explicit fallbacks so World (orange), ItemDefinitions/DataAssets (crimson-pink), Sound, etc.
	 *  always match native Unreal asset tiles 1:1. */
	FLinearColor GetKindBaseColor(const FString& Kind)
	{
		// Exact native UE AssetDefinition colour whenever the mapped UClass has one registered.
		const FTopLevelAssetPath ClassPath = GetAssetClassPathForKind(Kind);
		if (ClassPath != UObject::StaticClass()->GetClassPathName())
		{
			if (const UClass* Class = FindObject<UClass>(ClassPath))
			{
				if (const UAssetDefinitionRegistry* Registry = UAssetDefinitionRegistry::Get())
				{
					if (const UAssetDefinition* Def = Registry->GetAssetDefinitionForClass(Class))
					{
						return Def->GetAssetColor();
					}
				}
			}
		}

		if (Kind == TEXT("Texture"))                     return FLinearColor(FColor(192, 64, 64));
		if (Kind == TEXT("TextureCube"))                 return FLinearColor(FColor(192, 64, 64));
		if (Kind == TEXT("VolumeTexture"))               return FLinearColor(FColor(192, 64, 64));
		if (Kind == TEXT("CurveLinearColorAtlas"))       return FLinearColor(FColor(192, 128, 64));
		if (Kind == TEXT("CurveLinearColor"))            return FLinearColor(FColor(192, 128, 64));
		if (Kind == TEXT("CurveFloat"))                  return FLinearColor(FColor(192, 128, 64));
		if (Kind == TEXT("CurveVector"))                 return FLinearColor(FColor(192, 128, 64));
		if (Kind == TEXT("Material"))                    return FLinearColor(FColor(64, 192, 64));
		if (Kind == TEXT("MaterialInstance"))            return FLinearColor(FColor(0, 128, 0));
		if (Kind == TEXT("MaterialFunction"))            return FLinearColor(FColor(0, 175, 175));
		if (Kind == TEXT("MaterialParameterCollection")) return FLinearColor(FColor(0, 192, 0));
		if (Kind == TEXT("StaticMesh"))                  return FLinearColor(FColor(0, 255, 255));
		if (Kind == TEXT("SkeletalMesh"))                return FLinearColor(FColor(241, 163, 241));
		if (Kind == TEXT("World"))                       return FLinearColor(FColor(255, 156, 0)); // UE Level orange
		if (Kind == TEXT("WidgetBlueprint"))             return FLinearColor(FColor(44, 89, 180));
		if (Kind == TEXT("LevelSequence"))               return FLinearColor(FColor(200, 80, 80));
		if (Kind == TEXT("NiagaraParameterCollection"))  return FLinearColor(FColor(0, 192, 128));
		if (Kind == TEXT("NiagaraParameterCollectionInstance")) return FLinearColor(FColor(0, 150, 110));
		if (Kind == TEXT("Niagara"))                     return FLinearColor(FColor(76, 165, 64));
		if (Kind == TEXT("ParticleSystem"))              return FLinearColor(FColor(255, 191, 0));
		if (Kind == TEXT("Blueprint"))                   return FLinearColor(FColor(63, 126, 255));
		if (Kind == TEXT("Animation"))                   return FLinearColor(FColor(80, 123, 72));
		if (Kind == TEXT("Sound"))                       return FLinearColor(FColor(97, 85, 212));
		if (Kind == TEXT("DataTable"))                   return FLinearColor(FColor(62, 140, 35));
		if (Kind == TEXT("CurveTable"))                  return FLinearColor(FColor(62, 140, 35));
		if (IsDataAssetKind(Kind))                       return FLinearColor(FColor(201, 29, 85)); // UE Data Asset crimson-pink
		return FLinearColor(0.5f, 0.5f, 0.5f); // Asset / unknown: neutral grey
	}

	/** Ghost tint = the asset's exact native hue, lightly desaturated with reduced alpha.
	 *  Avoids LerpUsingHSV toward Grey (whose H=0 shifts hues like crimson-pink/blue toward red/orange). */
	FLinearColor MakeGhostTint(const FString& Kind)
	{
		const FLinearColor Base = GetKindBaseColor(Kind);
		const FLinearColor Soft = Base.Desaturate(0.15f);
		return FLinearColor(Soft.R, Soft.G, Soft.B, 0.80f);
	}
}

// ----------------------------------------------------------------------------
// Initialize / Shutdown
// ----------------------------------------------------------------------------

void UUExplorerContentDataSource::Initialize(const bool InAutoRegister)
{
	// Call base to set bIsInitialized=true; pass false so it doesn't auto-register
	// (we defer registration until after mount when we know the GameRoot).
	Super::Initialize(/*bAutoRegister=*/false);

	// Hook into mount events.
	MountedDelegateHandle = FUExplorerPakSession::OnMounted.AddLambda([this]()
	{
		OnPaksMounted(FUExplorerAssetImporter::OutputPluginName);
	});

	// If paks are already mounted (bMountOnStartup path), apply immediately.
	if (FUExplorerPakSession::IsMounted() && !FUExplorerAssetImporter::OutputPluginName.IsEmpty())
	{
		OnPaksMounted(FUExplorerAssetImporter::OutputPluginName);
	}

	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateUObject(this, &UUExplorerContentDataSource::RegisterContextMenus));
}

void UUExplorerContentDataSource::Shutdown()
{
	if (!GExitPurge && !IsEngineExitRequested())
	{
		if (UToolMenus* ToolMenus = UToolMenus::TryGet())
		{
			ToolMenus->UnregisterOwner(this);
		}
	}
	if (!GExitPurge && !IsEngineExitRequested() && FModuleManager::Get().IsModuleLoaded("AssetRegistry"))
	{
		IAssetRegistry& Registry = FModuleManager::GetModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
		Registry.OnAssetAdded().Remove(AssetAddedHandle);
		Registry.OnAssetRemoved().Remove(AssetRemovedHandle);
	}
	FUExplorerPakSession::OnMounted.Remove(MountedDelegateHandle);
	StaticFolders.Empty();
	StaticAllAssets.Empty();
	ProjectPackagePaths.Empty();
	PackagePathToPayload.Empty();
	PriorityClassifyQueue.Empty();
	PriorityQueuedPaths.Empty();
	if (!GExitPurge && !IsEngineExitRequested() && FModuleManager::Get().IsModuleLoaded("ContentBrowserData"))
	{
		Super::Shutdown();
	}
}

void UUExplorerContentDataSource::Tick(float InDeltaTime)
{
	Super::Tick(InDeltaTime);
	if (bRefreshPending)
	{
		bRefreshPending = false;
		NotifyItemDataRefreshed();
	}
	TickInProjectRefresh();
	TickClassifyRefine(InDeltaTime);
}

void UUExplorerContentDataSource::RequestCoalescedRefresh()
{
	bRefreshPending = true;
}

void UUExplorerContentDataSource::TickInProjectRefresh()
{
	// Replaced by O(1) event-driven AssetRegistry tracking (RebuildProjectPackageSet /
	// OnRegistryAssetAdded / OnRegistryAssetRemoved), eliminating the 3+ minute 50/tick scan
	// across 600k+ assets and preventing duplicate ghost + real items after import.
}

void UUExplorerContentDataSource::RebuildProjectPackageSet()
{
	ProjectPackagePaths.Reset();
	if (GameRoot.IsEmpty() || !FModuleManager::Get().IsModuleLoaded("AssetRegistry"))
	{
		return;
	}
	IAssetRegistry& Registry = FModuleManager::GetModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	TArray<FAssetData> Existing;
	Registry.GetAssetsByPath(FName(*(TEXT("/") + GameRoot)), Existing, /*bRecursive=*/true);
	ProjectPackagePaths.Reserve(Existing.Num());
	for (const FAssetData& D : Existing)
	{
		ProjectPackagePaths.Add(D.PackageName.ToString().ToLower());
	}

	if (!AssetAddedHandle.IsValid())
	{
		AssetAddedHandle = Registry.OnAssetAdded().AddUObject(this, &UUExplorerContentDataSource::OnRegistryAssetAdded);
	}
	if (!AssetRemovedHandle.IsValid())
	{
		AssetRemovedHandle = Registry.OnAssetRemoved().AddUObject(this, &UUExplorerContentDataSource::OnRegistryAssetRemoved);
	}
}

void UUExplorerContentDataSource::OnRegistryAssetAdded(const FAssetData& AssetData)
{
	if (!bFullTreeLoaded) return;
	const FString PkgLower = AssetData.PackageName.ToString().ToLower();
	if (!PkgLower.StartsWith(TEXT("/") + GameRoot.ToLower() + TEXT("/"))) return;
	ProjectPackagePaths.Add(PkgLower);
	if (const TSharedPtr<FUExplorerPakItemPayload>* Found = PackagePathToPayload.Find(PkgLower))
	{
		if (Found->IsValid() && !(*Found)->bInProject)
		{
			(*Found)->bInProject = true;
			// Remove the ghost so only UE's real asset item is shown (zero duplicates).
			QueueItemDataUpdate(FContentBrowserItemDataUpdate::MakeItemRemovedUpdate(MakeAssetItem(*Found)));
		}
	}
}

void UUExplorerContentDataSource::OnRegistryAssetRemoved(const FAssetData& AssetData)
{
	if (!bFullTreeLoaded) return;
	const FString PkgLower = AssetData.PackageName.ToString().ToLower();
	if (!ProjectPackagePaths.Remove(PkgLower)) return;
	if (const TSharedPtr<FUExplorerPakItemPayload>* Found = PackagePathToPayload.Find(PkgLower))
	{
		if (Found->IsValid() && (*Found)->bInProject)
		{
			(*Found)->bInProject = false;
			QueueItemDataUpdate(FContentBrowserItemDataUpdate::MakeItemAddedUpdate(MakeAssetItem(*Found)));
		}
	}
}

void UUExplorerContentDataSource::EnqueuePriorityClassify(const TArray<TSharedPtr<FUExplorerPakItemPayload>>& Assets)
{
	for (const TSharedPtr<FUExplorerPakItemPayload>& A : Assets)
	{
		if (!A.IsValid() || A->bKindResolved) continue;
		if (!PriorityQueuedPaths.Contains(A->PakPath))
		{
			PriorityQueuedPaths.Add(A->PakPath);
			PriorityClassifyQueue.Add(A);
		}
	}
}

void UUExplorerContentDataSource::TickClassifyRefine(float InDeltaTime)
{
	// Refine each asset's guessed kind into its real class name (e.g.
	// "FortPlaysetPropItemDefinition") via the host's "classify" RPC, which reads only the
	// package's export map (no full deserialize). Assets in the folder the user is actively
	// browsing go through PriorityClassifyQueue with zero throttle; everything else runs in
	// background batches, skipping any asset already resolved from persistent KindCache.
	if (!bFullTreeLoaded || StaticAllAssets.Num() == 0) return;
	if (bClassifyBatchInFlight) return; // don't overlap batches

	// 1) High-priority path: immediately classify unresolved items in the currently viewed folder.
	if (PriorityClassifyQueue.Num() > 0)
	{
		constexpr int32 PriorityBatchSize = 250;
		TArray<TSharedPtr<FUExplorerPakItemPayload>> Batch;
		Batch.Reserve(FMath::Min(PriorityBatchSize, PriorityClassifyQueue.Num()));

		int32 Consumed = 0;
		while (Consumed < PriorityClassifyQueue.Num() && Batch.Num() < PriorityBatchSize)
		{
			TSharedPtr<FUExplorerPakItemPayload>& Item = PriorityClassifyQueue[Consumed++];
			if (Item.IsValid() && !Item->bKindResolved)
			{
				Batch.Add(Item);
			}
		}
		PriorityClassifyQueue.RemoveAt(0, Consumed, EAllowShrinking::No);
		if (PriorityClassifyQueue.Num() == 0)
		{
			PriorityQueuedPaths.Empty();
		}

		if (Batch.Num() > 0)
		{
			bClassifyBatchInFlight = true;
			ScheduleClassifyBatch(MoveTemp(Batch));
			return;
		}
	}

	// 2) Background path: scan remaining unresolved assets calmly without stalling interactive browsing or bulk imports.
	if (ClassifyRefineCursor >= StaticAllAssets.Num()) return; // one full pass is enough; Kind is static
	if (FUExplorerBulkImporter::Get().IsRunning()) return;

	ClassifyRefineAccumulatedTime += InDeltaTime;
	constexpr float BatchIntervalSeconds = 0.25f;
	if (ClassifyRefineAccumulatedTime < BatchIntervalSeconds) return;
	ClassifyRefineAccumulatedTime = 0.f;

	constexpr int32 BatchSize = 200;
	TArray<TSharedPtr<FUExplorerPakItemPayload>> Batch;
	Batch.Reserve(BatchSize);
	while (ClassifyRefineCursor < StaticAllAssets.Num() && Batch.Num() < BatchSize)
	{
		const TSharedPtr<FUExplorerPakItemPayload>& Item = StaticAllAssets[ClassifyRefineCursor++];
		if (Item.IsValid() && !Item->bKindResolved)
		{
			Batch.Add(Item);
		}
	}

	if (Batch.Num() > 0)
	{
		bClassifyBatchInFlight = true;
		ScheduleClassifyBatch(MoveTemp(Batch));
	}
}

void UUExplorerContentDataSource::ScheduleClassifyBatch(TArray<TSharedPtr<FUExplorerPakItemPayload>> Batch)
{
	TWeakObjectPtr<UUExplorerContentDataSource> Weak(this);
	Async(EAsyncExecution::ThreadPool, [Weak, Batch = MoveTemp(Batch)]()
	{
		TSharedRef<FJsonObject> Req = MakeShared<FJsonObject>();
		Req->SetStringField(TEXT("cmd"), TEXT("classify"));
		TArray<TSharedPtr<FJsonValue>> Paths;
		Paths.Reserve(Batch.Num());
		for (const TSharedPtr<FUExplorerPakItemPayload>& A : Batch)
			Paths.Add(MakeShared<FJsonValueString>(A->PakPath));
		Req->SetArrayField(TEXT("paths"), Paths);
		const TSharedPtr<FJsonObject> Res = FUExplorerDotNetHost::Get().Call(Req);

		AsyncTask(ENamedThreads::GameThread, [Weak, Batch, Res]()
		{
			UUExplorerContentDataSource* Self = Weak.Get();
			if (!Self) return;
			Self->bClassifyBatchInFlight = false;
			if (!Res.IsValid()) return;

			const TSharedPtr<FJsonObject>* Kinds = nullptr;
			if (Res->TryGetObjectField(TEXT("kinds"), Kinds) && Kinds)
			{
				for (const TSharedPtr<FUExplorerPakItemPayload>& A : Batch)
				{
					A->bKindResolved = true;
					FString K;
					if ((*Kinds)->TryGetStringField(A->PakPath, K))
					{
						RecordItemDefinitionKind(K);
						if (K != A->Kind)
						{
							A->Kind = K;
							if (!A->bInProject)
							{
								// Targeted per-item update, NOT a full browser-wide refresh: repaint only
								// ghost tiles that actually changed kind.
								Self->QueueItemDataUpdate(FContentBrowserItemDataUpdate::MakeItemModifiedUpdate(Self->MakeAssetItem(A)));
							}
						}
					}
				}
			}
		});
	});
}

void UUExplorerContentDataSource::OnPaksMounted(const FString& InGameRoot)
{
	if (InGameRoot.IsEmpty())
	{
		UE_LOG(LogUExplorerDataSource, Warning, TEXT("OnPaksMounted called with empty game root — ignoring"));
		return;
	}

	UE_LOG(LogUExplorerDataSource, Log, TEXT("OnPaksMounted: GameRoot='%s' (prev='%s')"), *InGameRoot, *GameRoot);

	const bool bRootChanged = (GameRoot != InGameRoot);
	GameRoot = InGameRoot;
	bMounted = true;
	bFullTreeLoaded = false;
	StaticFolders.Empty();
	StaticAllAssets.Empty();
	ProjectPackagePaths.Empty();
	PackagePathToPayload.Empty();
	PriorityClassifyQueue.Empty();
	PriorityQueuedPaths.Empty();
	InProjectRefreshCursor = 0;
	ClassifyRefineCursor = 0;
	ClassifyRefineAccumulatedTime = 0.f;
	bClassifyBatchInFlight = false;

	// Always (re-)register and rebuild the virtual-path tree on every mount, not just when the game
	// root name changes — a remount with the same root name can otherwise leave the Content Browser
	// never learning the root exists at all.
	{
		if (IsInitialized())
		{
			UnregisterDataSource();
		}
		RegisterDataSource();
		BuildRootPathVirtualTree();

		if (UContentBrowserDataSubsystem* Subsystem = GEditor ? GEditor->GetEditorSubsystem<UContentBrowserDataSubsystem>() : nullptr)
		{
			Subsystem->ActivateDataSource(GetFName());
			UE_LOG(LogUExplorerDataSource, Log, TEXT("OnPaksMounted: activated data source '%s'"), *GetName());
		}
		else
		{
			UE_LOG(LogUExplorerDataSource, Warning, TEXT("OnPaksMounted: could not get ContentBrowserDataSubsystem to activate"));
		}
	}

	// One-time full tree load (FModel-style): fetch everything now, once, instead of lazily per folder.
	LoadFullTreeAsync();

	UE_LOG(LogUExplorerDataSource, Log, TEXT("UExplorer pak data source mounted, root = /%s/ (full tree loading...)"), *GameRoot);
}

// ----------------------------------------------------------------------------
// Virtual path tree
// ----------------------------------------------------------------------------

void UUExplorerContentDataSource::BuildRootPathVirtualTree()
{
	Super::BuildRootPathVirtualTree(); // resets the tree
	if (!GameRoot.IsEmpty())
	{
		// REVERTED to the last confirmed-working scheme: register the plain "/<GameRoot>" internal
		// root. The "UExplorerGhost_" prefix attempt (meant to dodge the real asset data source's
		// /Plugins/FortniteGame path) made the whole ghost tree disappear instead — worse than the
		// duplicate-folder cosmetic issue it was trying to fix. Reverting until a safer fix is found.
		const FString InternalRoot = TEXT("/") + GameRoot;
		RootPathAdded(InternalRoot);
		UE_LOG(LogUExplorerDataSource, Log, TEXT("BuildRootPathVirtualTree: registered internal root '%s'"), *InternalRoot);
	}
}

// ----------------------------------------------------------------------------
// Path helpers
// ----------------------------------------------------------------------------

FName UUExplorerContentDataSource::PakPathToVirtual(const FString& PakPath)
{
	FString Clean = PakPath;
	for (const TCHAR* Ext : { TEXT(".uasset"), TEXT(".umap") })
	{
		if (Clean.EndsWith(Ext, ESearchCase::IgnoreCase))
		{
			Clean = Clean.Left(Clean.Len() - FCString::Strlen(Ext));
			break;
		}
	}

	const FString Internal = Clean.IsEmpty() ? (TEXT("/") + GameRoot) : (TEXT("/") + Clean);
	FName VirtualPath;
	if (TryConvertInternalPathToVirtual(FName(*Internal), VirtualPath) && !VirtualPath.IsNone())
	{
		return VirtualPath;
	}
	return FName(TEXT("/Plugins") + Internal);
}

bool UUExplorerContentDataSource::TryVirtualToPakPath(const FName VirtualPath, FString& OutPakPath) const
{
	FName InternalPath;
	const EContentBrowserPathType PathType = TryConvertVirtualPath(VirtualPath, InternalPath);
	if (PathType == EContentBrowserPathType::Internal && !InternalPath.IsNone())
	{
		FString S = InternalPath.ToString();
		S.RemoveFromStart(TEXT("/"));
		OutPakPath = MoveTemp(S);
		return true;
	}

	// Non-internal (virtual container like /All or /All/Plugins) — caller must NOT treat as root "" for non-recursive browsing!
	OutPakPath.Reset();
	return false;
}

FString UUExplorerContentDataSource::VirtualToPakPath(const FName VirtualPath) const
{
	FString PakPath;
	if (TryVirtualToPakPath(VirtualPath, PakPath))
	{
		return PakPath;
	}
	FString S = VirtualPath.ToString();
	if (S.StartsWith(TEXT("/"))) S.RemoveFromStart(TEXT("/"));
	if (S.StartsWith(TEXT("All/"), ESearchCase::IgnoreCase)) S.RemoveFromStart(TEXT("All/"));
	if (S.StartsWith(TEXT("Plugins/"), ESearchCase::IgnoreCase)) S.RemoveFromStart(TEXT("Plugins/"));
	return S;
}

// ----------------------------------------------------------------------------
// One-time full tree load (replaces all lazy per-folder / recursive-subtree RPCs)
// ----------------------------------------------------------------------------

void UUExplorerContentDataSource::LoadFullTreeAsync()
{
	if (!bMounted || bFullTreeLoading || !FUExplorerDotNetHost::Get().IsLoaded())
	{
		UE_LOG(LogUExplorerDataSource, Warning, TEXT("LoadFullTreeAsync: not mounted, already loading, or host not loaded — skipping"));
		return;
	}
	bFullTreeLoading = true;
	UE_LOG(LogUExplorerDataSource, Log, TEXT("LoadFullTreeAsync: fetching the entire pak tree in one shot..."));

	TWeakObjectPtr<UUExplorerContentDataSource> Weak(this);
	Async(EAsyncExecution::Thread, [Weak]()
	{
		// Build the static index on a worker thread (no UObject/engine access needed — just plain
		// FString/TMap/TArray manipulation) so the potentially large JSON parse + tree build doesn't
		// stall the game thread, then hand the finished structures over on the game thread.
		TMap<FString, FUExplorerStaticFolderNode> NewFolders;
		TArray<TSharedPtr<FUExplorerPakItemPayload>> NewAllAssets;
		bool bOk = true;
		FString ErrorMsg;
		bool bFoldersParsed = false;
		const double LoadStartSec = FPlatformTime::Seconds();

		int32 Offset = 0;
		for (;;)
		{
			TSharedRef<FJsonObject> Req = MakeShared<FJsonObject>();
			Req->SetStringField(TEXT("cmd"), TEXT("fulltree"));
			Req->SetNumberField(TEXT("offset"), Offset);
			Req->SetNumberField(TEXT("count"), 5000);
			const TSharedPtr<FJsonObject> Res = FUExplorerDotNetHost::Get().Call(Req);

			if (!Res.IsValid() || !Res->GetBoolField(TEXT("ok")))
			{
				bOk = false;
				ErrorMsg = Res.IsValid() ? Res->GetStringField(TEXT("error")) : TEXT("null response");
				break;
			}

			const int32 Total = Res->GetNumberField(TEXT("total"));
			if (!bFoldersParsed)
			{
				bFoldersParsed = true;
				NewAllAssets.Reserve(Total);
				const TArray<TSharedPtr<FJsonValue>>* FolderPaths = nullptr;
				if (Res->TryGetArrayField(TEXT("folders"), FolderPaths) && FolderPaths)
				{
					NewFolders.Reserve(FolderPaths->Num());
					for (const TSharedPtr<FJsonValue>& FV : *FolderPaths)
					{
						NewFolders.Add(FV->AsString(), FUExplorerStaticFolderNode());
					}
				}
			}

			const TArray<TSharedPtr<FJsonValue>>* Assets = nullptr;
			Res->TryGetArrayField(TEXT("assets"), Assets);
			const int32 PageCount = Assets ? Assets->Num() : 0;
			if (Assets)
			{
				for (const TSharedPtr<FJsonValue>& AV : *Assets)
				{
					const TSharedPtr<FJsonObject> O = AV->AsObject();
					if (!O.IsValid()) continue;
					const FString AssetPath = O->GetStringField(TEXT("path"));
					bool bResolved = false;
					O->TryGetBoolField(TEXT("resolved"), bResolved);
					NewAllAssets.Add(MakeShared<FUExplorerPakItemPayload>(
						AssetPath, O->GetStringField(TEXT("name")), O->GetStringField(TEXT("kind")), bResolved));
				}
			}

			Offset += PageCount;
			UE_LOG(LogUExplorerDataSource, Verbose, TEXT("LoadFullTreeAsync: page done, offset now %d / %d"), Offset, Total);
			if (PageCount == 0 || Offset >= Total)
				break;
		}

		// Now that every asset across every page has been collected, wire up parent->child folder
		// links and attach each asset to its parent folder node, once, over the complete set.
		if (bOk)
		{
			for (auto& Pair : NewFolders)
			{
				const FString& Path = Pair.Key;
				int32 LastSlash = INDEX_NONE;
				if (Path.FindLastChar(TEXT('/'), LastSlash))
				{
					const FString ParentPath = Path.Left(LastSlash);
					if (FUExplorerStaticFolderNode* Parent = NewFolders.Find(ParentPath))
						Parent->ChildFolderPaths.Add(Path);
				}
			}
			for (const TSharedPtr<FUExplorerPakItemPayload>& Payload : NewAllAssets)
			{
				int32 LastSlash = INDEX_NONE;
				const FString ParentFolder = Payload->PakPath.FindLastChar(TEXT('/'), LastSlash) ? Payload->PakPath.Left(LastSlash) : FString();
				if (FUExplorerStaticFolderNode* Parent = NewFolders.Find(ParentFolder))
					Parent->Assets.Add(Payload);
			}
		}

		const double ElapsedSec = FPlatformTime::Seconds() - LoadStartSec;
		AsyncTask(ENamedThreads::GameThread, [Weak, NewFolders = MoveTemp(NewFolders), NewAllAssets = MoveTemp(NewAllAssets), bOk, ErrorMsg, ElapsedSec]() mutable
		{
			UUExplorerContentDataSource* Self = Weak.Get();
			if (!Self) return;

			Self->bFullTreeLoading = false;

			if (!bOk)
			{
				UE_LOG(LogUExplorerDataSource, Error, TEXT("LoadFullTreeAsync: fulltree RPC failed: %s"), *ErrorMsg);
				Notify(FString::Printf(TEXT("UExplorer: failed to load pak tree: %s"), *ErrorMsg.Left(300)), false);
				return;
			}

			Self->StaticFolders = MoveTemp(NewFolders);
			Self->StaticAllAssets = MoveTemp(NewAllAssets);
			Self->RebuildProjectPackageSet();
			Self->PackagePathToPayload.Empty(Self->StaticAllAssets.Num());
			for (const TSharedPtr<FUExplorerPakItemPayload>& A : Self->StaticAllAssets)
			{
				if (!A.IsValid()) continue;
				const FString ExpectedLower = GetExpectedPackagePath(*A).ToLower();
				Self->PackagePathToPayload.Add(ExpectedLower, A);
				A->bInProject = Self->ProjectPackagePaths.Contains(ExpectedLower);
			}
			Self->bFullTreeLoaded = true;
			Self->InProjectRefreshCursor = 0;
			Self->ClassifyRefineCursor = 0;

			UE_LOG(LogUExplorerDataSource, Log, TEXT("LoadFullTreeAsync: loaded %d folders, %d assets in %.2fs (%d already in project) — ready"),
				Self->StaticFolders.Num(), Self->StaticAllAssets.Num(), ElapsedSec, Self->ProjectPackagePaths.Num());

			Self->NotifyItemDataRefreshed();
		});
	});
}

// ----------------------------------------------------------------------------
// Async classify (kind + InProject) → emit Modified updates
// ----------------------------------------------------------------------------

FString UUExplorerContentDataSource::GetExpectedPackagePath(const FUExplorerPakItemPayload& Asset)
{
	const FString Folder = FUExplorerAssetImporter::PackagePathToDestFolder(Asset.PakPath, TEXT("/Game/UExplorer"));
	const FString SafeName = FUExplorerAssetImporter::SanitizeAssetName(Asset.Name);
	return FString::Printf(TEXT("%s/%s"), *Folder, *SafeName);
}

bool UUExplorerContentDataSource::IsInProjectFast(const FUExplorerPakItemPayload& Asset) const
{
	if (ProjectPackagePaths.Contains(GetExpectedPackagePath(Asset).ToLower()))
	{
		return true;
	}
	return IsInProject(Asset);
}

bool UUExplorerContentDataSource::IsInProject(const FUExplorerPakItemPayload& Asset)
{
	const FString Fallback = TEXT("/Game/UExplorer");
	const FString Folder = FUExplorerAssetImporter::PackagePathToDestFolder(Asset.PakPath, Fallback);
	const FString SafeName = FUExplorerAssetImporter::SanitizeAssetName(Asset.Name);
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	FAssetData Data = Registry.GetAssetByObjectPath(FSoftObjectPath(FString::Printf(TEXT("%s/%s.%s"), *Folder, *SafeName, *SafeName)));
	if (!Data.IsValid())
	{
		TArray<FAssetData> InFolder;
		Registry.GetAssetsByPath(FName(*Folder), InFolder, false);
		for (const FAssetData& D : InFolder)
		{
			if (D.AssetName.ToString().Equals(SafeName, ESearchCase::IgnoreCase))
			{
				Data = D;
				break;
			}
		}
	}
	return Data.IsValid();
}

// ----------------------------------------------------------------------------
// Item factories
// ----------------------------------------------------------------------------

FContentBrowserItemData UUExplorerContentDataSource::MakeFolderItem(const FString& PakPath, const FString& LeafName)
{
	const FName VPath = PakPathToVirtual(PakPath);
	const FString DisplayName = LeafName.IsEmpty() ? GameRoot : LeafName;
	auto Payload = MakeShared<FUExplorerPakFolderPayload>(PakPath);
	return FContentBrowserItemData(
		this,
		EContentBrowserItemFlags::Type_Folder | EContentBrowserItemFlags::Category_Misc,
		VPath,
		FName(*DisplayName),
		FText(),
		MoveTemp(Payload),
		FName());
}

FContentBrowserItemData UUExplorerContentDataSource::MakeAssetItem(TSharedPtr<FUExplorerPakItemPayload> Payload)
{
	const FName VPath = PakPathToVirtual(Payload->PakPath);
	const FName ItemName(*Payload->Name);
	return FContentBrowserItemData(
		this,
		EContentBrowserItemFlags::Type_File | EContentBrowserItemFlags::Category_Asset,
		VPath,
		ItemName,
		FText::FromString(Payload->Name),
		Payload,
		FName());
}

// ----------------------------------------------------------------------------
// CompileFilter
// ----------------------------------------------------------------------------

void UUExplorerContentDataSource::CompileFilter(const FName InPath, const FContentBrowserDataFilter& InFilter, FContentBrowserDataCompiledFilter& OutCompiledFilter)
{
	if (!bMounted) return;
	if (!IsVirtualPathUnderMountRoot(InPath))
	{
		return;
	}

	FString PakPath;
	const bool bIsInternal = TryVirtualToPakPath(InPath, PakPath);
	// Only answer non-recursive browsing for real internal paths under /<GameRoot>.
	// Answering virtual parent containers (e.g. /All, /All/Plugins) with empty PakPath
	// would dump the entire mounted tree and create duplicate folders.
	if (!bIsInternal && !InFilter.bRecursivePaths)
	{
		return;
	}

	FUExplorerCompiledPakFilter& F = OutCompiledFilter.CompiledFilters.FindOrAdd(this).FindOrAddFilter<FUExplorerCompiledPakFilter>();
	F.PakPath         = bIsInternal ? MoveTemp(PakPath) : FString();
	F.bRecursive      = InFilter.bRecursivePaths;
	// Allow recursive folder filters on virtual roots (e.g. SPathView's CreateCompiledFolderFilter at "/")
	// so DoesItemPassFilter accepts subfolders like Content and Plugins into PathView's tree.
	// Non-recursive virtual containers (/All, /All/Plugins) already returned early above.
	F.bIncludeFolders = EnumHasAnyFlags(InFilter.ItemTypeFilter, EContentBrowserItemTypeFilter::IncludeFolders) &&
	                    EnumHasAnyFlags(InFilter.ItemCategoryFilter, EContentBrowserItemCategoryFilter::IncludeMisc);
	F.bIncludeFiles   = EnumHasAnyFlags(InFilter.ItemTypeFilter, EContentBrowserItemTypeFilter::IncludeFiles) &&
	                    EnumHasAnyFlags(InFilter.ItemCategoryFilter, EContentBrowserItemCategoryFilter::IncludeAssets);

	// Honor Content Browser class filters (e.g. Static Mesh, Material, Texture, Data Asset, Niagara System, etc.)
	if (const FContentBrowserDataClassFilter* ClassFilter = InFilter.ExtraFilters.FindFilter<FContentBrowserDataClassFilter>())
	{
		F.ClassNamesToInclude    = ClassFilter->ClassNamesToInclude;
		F.ClassNamesToExclude    = ClassFilter->ClassNamesToExclude;
		F.bRecursiveClassInclude = ClassFilter->bRecursiveClassNamesToInclude;
		F.bRecursiveClassExclude = ClassFilter->bRecursiveClassNamesToExclude;
	}

	// Honor object name / on-disk filters
	if (const FContentBrowserDataObjectFilter* ObjFilter = InFilter.ExtraFilters.FindFilter<FContentBrowserDataObjectFilter>())
	{
		F.ObjectNamesToInclude = ObjFilter->ObjectNamesToInclude;
		F.ObjectNamesToExclude = ObjFilter->ObjectNamesToExclude;
		F.bOnDiskObjectsOnly   = ObjFilter->bOnDiskObjectsOnly;
	}

	// Pak ghost items are not part of UE collections — if a collection filter is active, hide them.
	if (const FContentBrowserDataCollectionFilter* ColFilter = InFilter.ExtraFilters.FindFilter<FContentBrowserDataCollectionFilter>())
	{
		if (ColFilter->Collections.Num() > 0)
		{
			F.bExcludeAllFiles = true;
		}
	}
}

bool UUExplorerContentDataSource::DoesPayloadPassFilter(const FUExplorerPakItemPayload& Payload, const FUExplorerCompiledPakFilter& F)
{
	if (!F.bIncludeFiles || F.bExcludeAllFiles) return false;

	// Once an asset is imported into the UE project, UE's AssetRegistryDataSource displays the
	// real .uasset; hide the ghost so we never emit duplicate items.
	if (Payload.bInProject)
	{
		return false;
	}

	if (F.bOnDiskObjectsOnly && !Payload.bInProject)
	{
		return false;
	}

	if (F.ObjectNamesToInclude.Num() > 0)
	{
		const FName Name(*Payload.Name);
		if (!F.ObjectNamesToInclude.Contains(Name))
		{
			return false;
		}
	}

	if (F.ObjectNamesToExclude.Num() > 0)
	{
		const FName Name(*Payload.Name);
		if (F.ObjectNamesToExclude.Contains(Name))
		{
			return false;
		}
	}

	if (F.ClassNamesToInclude.Num() > 0)
	{
		bool bMatchedAny = false;
		for (const FString& ClassEntry : F.ClassNamesToInclude)
		{
			if (DoesKindMatchClassFilterEntry(Payload.Kind, ClassEntry, F.bRecursiveClassInclude))
			{
				bMatchedAny = true;
				break;
			}
		}
		if (!bMatchedAny)
		{
			return false;
		}
	}

	if (F.ClassNamesToExclude.Num() > 0)
	{
		for (const FString& ClassEntry : F.ClassNamesToExclude)
		{
			if (DoesKindMatchClassFilterEntry(Payload.Kind, ClassEntry, F.bRecursiveClassExclude))
			{
				return false;
			}
		}
	}

	return true;
}

// ----------------------------------------------------------------------------
// EnumerateItemsMatchingFilter — pure in-memory lookups against the static tree, zero RPCs
// ----------------------------------------------------------------------------

void UUExplorerContentDataSource::EnumerateItemsMatchingFilter(const FContentBrowserDataCompiledFilter& InFilter, TFunctionRef<bool(FContentBrowserItemData&&)> InCallback)
{
	if (!bMounted || !bFullTreeLoaded) return;
	const FContentBrowserDataFilterList* FilterList = InFilter.CompiledFilters.Find(this);
	if (!FilterList) return;
	const FUExplorerCompiledPakFilter* F = FilterList->FindFilter<FUExplorerCompiledPakFilter>();
	if (!F) return;

	if (F->bRecursive)
	{
		// Recursive (search box / "search subfolders"): walk the static tree under F->PakPath via a
		// simple prefix match against StaticAllAssets. No RPC, no cache-population step — everything
		// was already loaded once at mount.
		if (F->bIncludeFiles && !F->bExcludeAllFiles)
		{
			const FString Prefix = F->PakPath.IsEmpty() ? FString() : (F->PakPath + TEXT("/"));
			for (const TSharedPtr<FUExplorerPakItemPayload>& A : StaticAllAssets)
			{
				if (!Prefix.IsEmpty() && !A->PakPath.StartsWith(Prefix, ESearchCase::IgnoreCase))
					continue;
				if (!DoesPayloadPassFilter(*A, *F))
					continue;
				if (!InCallback(MakeAssetItem(A))) return;
			}
		}
		return;
	}

	const FUExplorerStaticFolderNode* Node = StaticFolders.Find(F->PakPath);
	if (!Node) return;

	if (F->bIncludeFolders)
	{
		for (const FString& ChildPath : Node->ChildFolderPaths)
		{
			FString Leaf = ChildPath;
			int32 LastSlash = INDEX_NONE;
			if (Leaf.FindLastChar(TEXT('/'), LastSlash)) Leaf = Leaf.Mid(LastSlash + 1);
			if (!InCallback(MakeFolderItem(ChildPath, Leaf))) return;
		}
	}

	if (F->bIncludeFiles && !F->bExcludeAllFiles)
	{
		// Immediately prioritize real-class resolution for unresolved assets in the active folder.
		EnqueuePriorityClassify(Node->Assets);

		for (const TSharedPtr<FUExplorerPakItemPayload>& Ap : Node->Assets)
		{
			if (!DoesPayloadPassFilter(*Ap, *F))
				continue;
			if (!InCallback(MakeAssetItem(Ap))) return;
		}
	}
}

// ----------------------------------------------------------------------------
// EnumerateItemsAtPath
// ----------------------------------------------------------------------------

void UUExplorerContentDataSource::EnumerateItemsAtPath(const FName InPath, const EContentBrowserItemTypeFilter InItemTypeFilter, TFunctionRef<bool(FContentBrowserItemData&&)> InCallback)
{
	if (!bMounted || !bFullTreeLoaded) return;
	if (!IsVirtualPathUnderMountRoot(InPath)) return;

	FString PakPath;
	if (!TryVirtualToPakPath(InPath, PakPath)) return;
	const bool bWantFolders = EnumHasAnyFlags(InItemTypeFilter, EContentBrowserItemTypeFilter::IncludeFolders);
	const bool bWantFiles   = EnumHasAnyFlags(InItemTypeFilter, EContentBrowserItemTypeFilter::IncludeFiles);

	if (bWantFolders)
	{
		int32 LastSlash = INDEX_NONE;
		if (!PakPath.FindLastChar(TEXT('/'), LastSlash))
		{
			if (StaticFolders.Contains(PakPath))
				InCallback(MakeFolderItem(PakPath, PakPath));
		}
		else
		{
			const FString ParentPak = PakPath.Left(LastSlash);
			const FString LeafName  = PakPath.Mid(LastSlash + 1);
			if (StaticFolders.Contains(PakPath))
				InCallback(MakeFolderItem(PakPath, LeafName));
		}
	}

	if (bWantFiles)
	{
		if (const FUExplorerStaticFolderNode* Node = StaticFolders.Find(PakPath))
		{
			for (const TSharedPtr<FUExplorerPakItemPayload>& Ap : Node->Assets)
			{
				if (Ap.IsValid() && Ap->bInProject) continue;
				if (!InCallback(MakeAssetItem(Ap))) return;
			}
		}
		else
		{
			// Also support direct single-file lookup (used by Content Browser SyncToItems / Show in Folder View)
			int32 LastSlash = INDEX_NONE;
			if (PakPath.FindLastChar(TEXT('/'), LastSlash))
			{
				const FString ParentPak = PakPath.Left(LastSlash);
				const FString LeafName  = PakPath.Mid(LastSlash + 1);
				if (const FUExplorerStaticFolderNode* ParentNode = StaticFolders.Find(ParentPak))
				{
					for (const TSharedPtr<FUExplorerPakItemPayload>& Ap : ParentNode->Assets)
					{
						if (Ap.IsValid() && !Ap->bInProject && Ap->Name.Equals(LeafName, ESearchCase::IgnoreCase))
						{
							InCallback(MakeAssetItem(Ap));
							return;
						}
					}
				}
			}
		}
	}
}

// ----------------------------------------------------------------------------
// IsFolderVisible (5.8 replacement for IsFolderVisibleIfHidingEmpty)
// ----------------------------------------------------------------------------

bool UUExplorerContentDataSource::IsFolderVisible(const FName Path, const EContentBrowserIsFolderVisibleFlags Flags, const FContentBrowserFolderContentsFilter& ContentsFilter)
{
	if (!bMounted || !IsVirtualPathUnderMountRoot(Path)) return false;
	return true;
}

// ----------------------------------------------------------------------------
// DoesItemPassFilter
// ----------------------------------------------------------------------------

bool UUExplorerContentDataSource::DoesItemPassFilter(const FContentBrowserItemData& InItem, const FContentBrowserDataCompiledFilter& InFilter)
{
	const FContentBrowserDataFilterList* FilterList = InFilter.CompiledFilters.Find(this);
	if (!FilterList) return false;
	const FUExplorerCompiledPakFilter* F = FilterList->FindFilter<FUExplorerCompiledPakFilter>();
	if (!F) return false;

	if (InItem.IsFolder())
	{
		if (!F->bIncludeFolders || !EnumHasAnyFlags(InFilter.ItemCategoryFilter, EContentBrowserItemCategoryFilter::IncludeMisc))
		{
			return false;
		}
		if (const FUExplorerPakFolderPayload* FP = GetFolderPayload(InItem))
		{
			if (F->bRecursive)
			{
				const FString Prefix = F->PakPath.IsEmpty() ? FString() : (F->PakPath + TEXT("/"));
				return Prefix.IsEmpty() || FP->PakPath.StartsWith(Prefix, ESearchCase::IgnoreCase);
			}
			int32 LastSlash = INDEX_NONE;
			const FString ParentFolder = FP->PakPath.FindLastChar(TEXT('/'), LastSlash) ? FP->PakPath.Left(LastSlash) : FString();
			return ParentFolder.Equals(F->PakPath, ESearchCase::IgnoreCase);
		}
		return false;
	}
	if (InItem.IsFile())
	{
		if (!F->bIncludeFiles || !EnumHasAnyFlags(InFilter.ItemCategoryFilter, EContentBrowserItemCategoryFilter::IncludeAssets))
		{
			return false;
		}
		if (const FUExplorerPakItemPayload* P = GetAssetPayload(InItem))
		{
			// Verify the item actually lives in the queried folder (or subtree when recursive) so
			// background classify/in-project updates from other folders never leak into the active view.
			if (F->bRecursive)
			{
				const FString Prefix = F->PakPath.IsEmpty() ? FString() : (F->PakPath + TEXT("/"));
				if (!Prefix.IsEmpty() && !P->PakPath.StartsWith(Prefix, ESearchCase::IgnoreCase))
				{
					return false;
				}
			}
			else
			{
				int32 LastSlash = INDEX_NONE;
				const FString ParentFolder = P->PakPath.FindLastChar(TEXT('/'), LastSlash) ? P->PakPath.Left(LastSlash) : FString();
				if (!ParentFolder.Equals(F->PakPath, ESearchCase::IgnoreCase))
				{
					return false;
				}
			}
			return DoesPayloadPassFilter(*P, *F);
		}
		return false;
	}
	return false;
}

// ----------------------------------------------------------------------------
// GetItemAttribute / GetItemAttributes — ghost tint, type info, and tooltip tags
// ----------------------------------------------------------------------------

bool UUExplorerContentDataSource::GetItemAttribute(const FContentBrowserItemData& InItem, const bool InIncludeMetaData, const FName InAttributeKey, FContentBrowserItemDataAttributeValue& OutAttributeValue)
{
	if (const FUExplorerPakItemPayload* P = GetAssetPayload(InItem))
	{
		if (InAttributeKey == ContentBrowserItemAttributes::ItemColor)
		{
			if (!P->bInProject)
			{
				OutAttributeValue.SetValue(MakeGhostTint(P->Kind).ToString());
				return true;
			}
		}
		if (InAttributeKey == ContentBrowserItemAttributes::ItemTypeName)
		{
			OutAttributeValue.SetValue(FName(*P->Kind));
			return true;
		}
		if (InAttributeKey == ContentBrowserItemAttributes::ItemTypeDisplayName)
		{
			const FString DisplayKind = GetKindDisplayName(P->Kind);
			const FString Label = P->bBusy ? (TEXT("[importing] ") + DisplayKind) : DisplayKind;
			OutAttributeValue.SetValue(FText::FromString(Label));
			return true;
		}
		if (InAttributeKey == ContentBrowserItemAttributes::ItemDescription)
		{
			OutAttributeValue.SetValue(FText::FromString(P->bInProject ? TEXT("Imported from Pak") : TEXT("Pak Ghost Asset (Double-click to import)")));
			return true;
		}
		if (InAttributeKey == FName(TEXT("UExplorerIsGhost")))
		{
			OutAttributeValue.SetValue(P->bInProject ? FString(TEXT("false")) : FString(TEXT("true")));
			return true;
		}
		if (InAttributeKey == FName(TEXT("UExplorerPakClass")))
		{
			OutAttributeValue.SetValue(P->Kind);
			return true;
		}
		if (InAttributeKey == FName(TEXT("UExplorerPakPath")))
		{
			OutAttributeValue.SetValue(P->PakPath);
			return true;
		}
	}
	return false;
}

bool UUExplorerContentDataSource::GetItemAttributes(const FContentBrowserItemData& InItem, const bool InIncludeMetaData, FContentBrowserItemDataAttributeValues& OutAttributeValues)
{
	const FUExplorerPakItemPayload* P = GetAssetPayload(InItem);
	if (!P) return false;

	auto AddTag = [&](const FName Key, const FString& Value, const TCHAR* DisplayLabel, bool bImportant = false)
	{
		FContentBrowserItemDataAttributeValue& Val = OutAttributeValues.Add(Key);
		Val.SetValue(Value);
		if (InIncludeMetaData)
		{
			FContentBrowserItemDataAttributeMetaData Meta;
			Meta.AttributeType = UObject::FAssetRegistryTag::TT_Alphabetical;
			Meta.DisplayName = FText::FromString(DisplayLabel);
			Meta.bIsImportant = bImportant;
			Val.SetMetaData(MoveTemp(Meta));
		}
	};

	AddTag(FName(TEXT("UExplorerPakClass")), GetKindDisplayName(P->Kind), TEXT("Pak Class"), true);
	AddTag(FName(TEXT("UExplorerPakSource")), P->bInProject ? TEXT("Imported in Project") : TEXT("Pak Ghost (Double-click to import)"), TEXT("Source"), false);
	AddTag(FName(TEXT("UExplorerPakPath")), P->PakPath, TEXT("Pak Path"), false);
	return true;
}

// ----------------------------------------------------------------------------
// GetItemPhysicalPath
// ----------------------------------------------------------------------------

bool UUExplorerContentDataSource::GetItemPhysicalPath(const FContentBrowserItemData& InItem, FString& OutDiskPath)
{
	if (const FUExplorerPakItemPayload* P = GetAssetPayload(InItem))
	{
		if (P->bInProject)
		{
			const FString Folder = FUExplorerAssetImporter::PackagePathToDestFolder(P->PakPath, TEXT("/Game/UExplorer"));
			const FString SafeName = FUExplorerAssetImporter::SanitizeAssetName(P->Name);
			const FString LongPkgName = FString::Printf(TEXT("%s/%s"), *Folder, *SafeName);
			const FString Ext = P->Kind == TEXT("World") ? FPackageName::GetMapPackageExtension() : FPackageName::GetAssetPackageExtension();
			FString Filename;
			if (FPackageName::TryConvertLongPackageNameToFilename(LongPkgName, Filename, Ext) && FPaths::FileExists(Filename))
			{
				OutDiskPath = Filename;
				return true;
			}
			const FString AltExt = P->Kind == TEXT("World") ? FPackageName::GetAssetPackageExtension() : FPackageName::GetMapPackageExtension();
			if (FPackageName::TryConvertLongPackageNameToFilename(LongPkgName, Filename, AltExt) && FPaths::FileExists(Filename))
			{
				OutDiskPath = Filename;
				return true;
			}
		}
		return false;
	}
	return false;
}

// ----------------------------------------------------------------------------
// UpdateThumbnail
// ----------------------------------------------------------------------------

bool UUExplorerContentDataSource::UpdateThumbnail(const FContentBrowserItemData& InItem, FAssetThumbnail& InThumbnail)
{
	const FUExplorerPakItemPayload* P = GetAssetPayload(InItem);
	if (!P) return false;

	const FString Folder   = FUExplorerAssetImporter::PackagePathToDestFolder(P->PakPath, TEXT("/Game/UExplorer"));
	const FString SafeName = FUExplorerAssetImporter::SanitizeAssetName(P->Name);

	if (P->bInProject)
	{
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
		FAssetData Data = Registry.GetAssetByObjectPath(FSoftObjectPath(FString::Printf(TEXT("%s/%s.%s"), *Folder, *SafeName, *SafeName)));
		if (Data.IsValid())
		{
			InThumbnail.SetAsset(Data);
			return true;
		}
	}

	// For pak ghost items, populate a synthetic FAssetData so UE 5.8's thumbnail widget & hover
	// tooltip display the real asset name, class icon, and class display name instead of "None".
	const FName PackageName(*FString::Printf(TEXT("%s/%s"), *Folder, *SafeName));
	const FName PackagePath(*Folder);
	const FName AssetName(*P->Name);
	const FTopLevelAssetPath ClassPath = GetAssetClassPathForKind(P->Kind);
	FAssetDataTagMap Tags;
	Tags.Add(FName(TEXT("PakClass")), P->Kind);
	FAssetData SyntheticData(PackageName, PackagePath, AssetName, ClassPath, MoveTemp(Tags));
	InThumbnail.SetAsset(SyntheticData);
	return true;
}

// ----------------------------------------------------------------------------
// EditItem — double-click / "Open" activation
// ----------------------------------------------------------------------------

bool UUExplorerContentDataSource::CanEditItem(const FContentBrowserItemData& InItem, FText* OutErrorMsg)
{
	const FUExplorerPakItemPayload* P = GetAssetPayload(InItem);
	if (!P) return false;
	if (P->bBusy)
	{
		if (OutErrorMsg) *OutErrorMsg = FText::FromString(TEXT("Import already in progress"));
		return false;
	}
	if (!IsMaterializable(P->Kind))
	{
		if (OutErrorMsg) *OutErrorMsg = FText::FromString(FString::Printf(TEXT("%s assets cannot be imported yet"), *P->Kind));
		return false;
	}
	return true;
}

bool UUExplorerContentDataSource::EditItem(const FContentBrowserItemData& InItem)
{
	const FUExplorerPakItemPayload* RawP = GetAssetPayload(InItem);
	if (!RawP) return false;

	const FString PakPath = RawP->PakPath;

	// Find the shared_ptr for this payload in the static tree so we mutate the same instance every
	// other view/tile is pointing at (linear search — only runs on a double-click, not per-frame).
	TSharedPtr<FUExplorerPakItemPayload> AssetPayload;
	for (const TSharedPtr<FUExplorerPakItemPayload>& A : StaticAllAssets)
	{
		if (A->PakPath == PakPath) { AssetPayload = A; break; }
	}

	if (RawP->bInProject || (AssetPayload.IsValid() && AssetPayload->bInProject))
	{
		const FString Folder   = FUExplorerAssetImporter::PackagePathToDestFolder(PakPath, TEXT("/Game/UExplorer"));
		const FString SafeName = FUExplorerAssetImporter::SanitizeAssetName(RawP->Name);
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
		FAssetData Data = Registry.GetAssetByObjectPath(FSoftObjectPath(FString::Printf(TEXT("%s/%s.%s"), *Folder, *SafeName, *SafeName)));
		if (Data.IsValid())
		{
			if (UObject* Obj = Data.GetAsset())
			{
				if (UWorld* World = Cast<UWorld>(Obj))
				{
					// LoadMap replaces the editor world and can invalidate Obj/World, so capture
					// everything we need (package path + asset name) before calling it.
					const FString WorldPkg = World->GetOutermost()->GetName();
					const FString WorldName = World->GetName();
					FEditorFileUtils::LoadMap(WorldPkg, false, true);
					FUExplorerAssetImporter::FocusAssetInContentBrowser(WorldPkg, WorldName);
				}
				else if (GEditor)
					if (UAssetEditorSubsystem* Eds = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>())
						Eds->OpenEditorForAsset(Obj);
			}
			return true;
		}
	}

	if (!AssetPayload.IsValid())
	{
		AssetPayload = MakeShared<FUExplorerPakItemPayload>(RawP->PakPath, RawP->Name, RawP->Kind);
	}

	if (AssetPayload->bBusy) return false;
	if (!IsMaterializable(AssetPayload->Kind)) return false;

	AssetPayload->bBusy = true;
	QueueItemDataUpdate(FContentBrowserItemDataUpdate::MakeItemModifiedUpdate(MakeAssetItem(AssetPayload)));

	TWeakObjectPtr<UUExplorerContentDataSource> Weak(this);
	const FString Name = AssetPayload->Name;

	Async(EAsyncExecution::Thread, [Weak, AssetPayload, PakPath, Name]()
	{
		TSharedRef<FJsonObject> Req = MakeShared<FJsonObject>();
		Req->SetStringField(TEXT("cmd"), TEXT("export"));
		Req->SetStringField(TEXT("path"), PakPath);
		Req->SetStringField(TEXT("name"), Name);
		const TSharedPtr<FJsonObject> Res = FUExplorerDotNetHost::Get().Call(Req);

		RunOnTicker([Weak, AssetPayload, PakPath, Name, Res]()
		{
			AssetPayload->bBusy = false;

			UUExplorerContentDataSource* Self = Weak.Get();
			const bool bOk = Res.IsValid() && Res->GetBoolField(TEXT("ok"));

			if (!bOk)
			{
				FString Msg = Res.IsValid() ? Res->GetStringField(TEXT("message")) : TEXT("export failed");
				if (Msg.IsEmpty() && Res.IsValid()) Msg = Res->GetStringField(TEXT("error"));
				Notify(FString::Printf(TEXT("%s: %s"), *Name, *Msg.Left(300)), false);
				if (Self) Self->QueueItemDataUpdate(FContentBrowserItemDataUpdate::MakeItemModifiedUpdate(Self->MakeAssetItem(AssetPayload)));
				return;
			}

			const FString Manifest = Res->GetStringField(TEXT("manifest"));
			const bool bImported = FUExplorerAssetImporter::ImportManifestFile(Manifest);
			AssetPayload->bInProject = bImported && IsInProject(*AssetPayload);

			Notify(FString::Printf(TEXT("%s %s"), *Name, bImported ? TEXT("imported") : TEXT("import failed")), bImported);

			if (Self)
			{
				if (AssetPayload->bInProject)
				{
					Self->ProjectPackagePaths.Add(GetExpectedPackagePath(*AssetPayload).ToLower());
					Self->QueueItemDataUpdate(FContentBrowserItemDataUpdate::MakeItemRemovedUpdate(Self->MakeAssetItem(AssetPayload)));
				}
				else
				{
					Self->QueueItemDataUpdate(FContentBrowserItemDataUpdate::MakeItemModifiedUpdate(Self->MakeAssetItem(AssetPayload)));
				}
			}

			if (bImported)
			{
				const FString Folder   = FUExplorerAssetImporter::PackagePathToDestFolder(PakPath, TEXT("/Game/UExplorer"));
				const FString SafeName = FUExplorerAssetImporter::SanitizeAssetName(Name);
				IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
				FAssetData Data = Registry.GetAssetByObjectPath(FSoftObjectPath(FString::Printf(TEXT("%s/%s.%s"), *Folder, *SafeName, *SafeName)));
				if (Data.IsValid())
				{
					if (UObject* Obj = Data.GetAsset())
					{
						if (UWorld* World = Cast<UWorld>(Obj))
						{
							// LoadMap replaces the editor world and can invalidate Obj/World, so capture
							// everything we need (package path + asset name) before calling it.
							const FString WorldPkg = World->GetOutermost()->GetName();
							const FString WorldName = World->GetName();
							FEditorFileUtils::LoadMap(WorldPkg, false, true);
							FUExplorerAssetImporter::FocusAssetInContentBrowser(WorldPkg, WorldName);
						}
						else if (USoundBase* Sound = Cast<USoundBase>(Obj))
						{
							if (GEditor) GEditor->PlayPreviewSound(Sound);
						}
						else if (GEditor)
							if (UAssetEditorSubsystem* Eds = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>())
								Eds->OpenEditorForAsset(Obj);
					}
				}
			}
		});
	});

	return true;
}

// ----------------------------------------------------------------------------
// Read-only guards
// ----------------------------------------------------------------------------

bool UUExplorerContentDataSource::CanDeleteItem(const FContentBrowserItemData& InItem, FText* OutErrorMsg)
{
	if (OutErrorMsg) *OutErrorMsg = FText::FromString(TEXT("Pak ghost assets are read-only"));
	return false;
}

bool UUExplorerContentDataSource::CanRenameItem(const FContentBrowserItemData& InItem, const FString* InNewName, const IContentBrowserHideFolderIfEmptyFilter* HideFolderIfEmptyFilter, FText* OutErrorMsg)
{
	if (OutErrorMsg) *OutErrorMsg = FText::FromString(TEXT("Pak ghost assets are read-only"));
	return false;
}

bool UUExplorerContentDataSource::CanMoveItem(const FContentBrowserItemData& InItem, const FName InDestPath, FText* OutErrorMsg)
{
	if (OutErrorMsg) *OutErrorMsg = FText::FromString(TEXT("Pak ghost assets are read-only"));
	return false;
}

bool UUExplorerContentDataSource::CanCopyItem(const FContentBrowserItemData& InItem, const FName InDestPath, FText* OutErrorMsg)
{
	if (OutErrorMsg) *OutErrorMsg = FText::FromString(TEXT("Pak ghost assets are read-only"));
	return false;
}

bool UUExplorerContentDataSource::CanSaveItem(const FContentBrowserItemData& InItem, const EContentBrowserItemSaveFlags InSaveFlags, FText* OutErrorMsg)
{
	if (OutErrorMsg) *OutErrorMsg = FText::FromString(TEXT("Pak ghost assets cannot be saved"));
	return false;
}

// ----------------------------------------------------------------------------
// AppendItemReference
// ----------------------------------------------------------------------------

bool UUExplorerContentDataSource::AppendItemReference(const FContentBrowserItemData& InItem, FString& InOutStr)
{
	if (const FUExplorerPakItemPayload* P = GetAssetPayload(InItem))
	{
		if (!InOutStr.IsEmpty()) InOutStr += LINE_TERMINATOR;
		InOutStr += P->PakPath;
		return true;
	}
	return false;
}

// ----------------------------------------------------------------------------
// Payload accessors
// ----------------------------------------------------------------------------

const FUExplorerPakItemPayload* UUExplorerContentDataSource::GetAssetPayload(const FContentBrowserItemData& InItem) const
{
	if (!InItem.IsFile()) return nullptr;
	if (InItem.GetOwnerDataSource() != this) return nullptr;
	const TSharedPtr<const IContentBrowserItemDataPayload> Raw = InItem.GetPayload();
	return Raw.IsValid() ? static_cast<const FUExplorerPakItemPayload*>(Raw.Get()) : nullptr;
}

const FUExplorerPakFolderPayload* UUExplorerContentDataSource::GetFolderPayload(const FContentBrowserItemData& InItem) const
{
	if (!InItem.IsFolder()) return nullptr;
	if (InItem.GetOwnerDataSource() != this) return nullptr;
	const TSharedPtr<const IContentBrowserItemDataPayload> Raw = InItem.GetPayload();
	return Raw.IsValid() ? static_cast<const FUExplorerPakFolderPayload*>(Raw.Get()) : nullptr;
}

// ----------------------------------------------------------------------------
// Direct pak sound playback + Content Browser context menu
// ----------------------------------------------------------------------------

void UUExplorerContentDataSource::PlayPakSound(const FString& PakPath, const FString& Name)
{
	Async(EAsyncExecution::ThreadPool, [PakPath, Name]()
	{
		TSharedRef<FJsonObject> Req = MakeShared<FJsonObject>();
		Req->SetStringField(TEXT("cmd"), TEXT("sound"));
		Req->SetStringField(TEXT("path"), PakPath);
		const TSharedPtr<FJsonObject> Res = FUExplorerDotNetHost::Get().Call(Req);

		if (!Res.IsValid() || !Res->GetBoolField(TEXT("ok")))
		{
			const FString Err = Res.IsValid() ? Res->GetStringField(TEXT("error")) : TEXT("host call failed");
			AsyncTask(ENamedThreads::GameThread, [Name, Err]()
			{
				Notify(FString::Printf(TEXT("Play %s failed: %s"), *Name, *Err.Left(200)), false);
			});
			return;
		}

		const FString AudioPath = Res->GetStringField(TEXT("audioPath"));
		const FString Format    = Res->GetStringField(TEXT("format"));

		TArray<uint8> PcmData;
		int32 SampleRate = 0, NumChannels = 0;
		const bool bDecoded = FUExplorerAssetImporter::DecodeAudioFileToPcm(AudioPath, Format, PcmData, SampleRate, NumChannels);

		AsyncTask(ENamedThreads::GameThread, [Name, Format, bDecoded, PcmData = MoveTemp(PcmData), SampleRate, NumChannels]() mutable
		{
			if (!bDecoded || PcmData.Num() == 0 || SampleRate <= 0 || NumChannels <= 0)
			{
				Notify(FString::Printf(TEXT("Could not decode %s (%s) for playback"), *Name, *Format), false);
				return;
			}
			if (!GEditor) return;

			USoundWaveProcedural* ProcWave = NewObject<USoundWaveProcedural>(GetTransientPackage());
			ProcWave->SetSampleRate(SampleRate);
			ProcWave->NumChannels = NumChannels;
			ProcWave->Duration = static_cast<float>(PcmData.Num()) / static_cast<float>(SampleRate * NumChannels * sizeof(int16));
			ProcWave->SoundGroup = SOUNDGROUP_Default;
			ProcWave->bLooping = false;
			ProcWave->QueueAudio(PcmData.GetData(), PcmData.Num());
			GEditor->PlayPreviewSound(ProcWave);
		});
	});
}

void UUExplorerContentDataSource::RegisterContextMenus()
{
	UToolMenus* ToolMenus = UToolMenus::Get();
	if (!ToolMenus) return;

	FToolMenuOwnerScoped OwnerScoped(this);

	// 1. Folder context menu: right-click one or more ghost folders -> "Export Folder from Pak"
	//    Registered as a dynamic section on the engine-registered base menu only; the section is
	//    created lazily only when the selected folders are actually UExplorer pak folders.
	if (UToolMenu* FolderMenu = ToolMenus->ExtendMenu("ContentBrowser.FolderContextMenu"))
	{
		FolderMenu->AddDynamicSection("UExplorerPakFolderActions", FNewToolMenuDelegate::CreateLambda(
			[WeakThis = TWeakObjectPtr<UUExplorerContentDataSource>(this)](UToolMenu* InMenu)
		{
			UUExplorerContentDataSource* Self = WeakThis.Get();
			if (!Self || !Self->bMounted || !InMenu) return;

			const UContentBrowserDataMenuContext_FolderMenu* FolderCtx = InMenu->FindContext<UContentBrowserDataMenuContext_FolderMenu>();
			if (!FolderCtx || FolderCtx->SelectedItems.Num() == 0) return;

			TArray<FString> PakFolderPaths;
			TSet<FString> SeenFolders;
			for (const FContentBrowserItem& Item : FolderCtx->SelectedItems)
			{
				if (!Item.IsFolder()) continue;
				const FString Candidate = Self->VirtualToPakPath(Item.GetVirtualPath());
				if (Self->StaticFolders.Contains(Candidate) && !SeenFolders.Contains(Candidate))
				{
					SeenFolders.Add(Candidate);
					PakFolderPaths.Add(Candidate);
				}
			}
			if (PakFolderPaths.Num() == 0) return;

			FToolMenuSection& Section = InMenu->AddSection("UExplorerPakFolderActions", FText::FromString(TEXT("UExplorer")));
			const FString Label = PakFolderPaths.Num() == 1
				? TEXT("Export Folder from Pak")
				: FString::Printf(TEXT("[UExplorer]Bulk Import Selected Folders (%d)"), PakFolderPaths.Num());
			const FString Tooltip = PakFolderPaths.Num() == 1
				? FString::Printf(TEXT("Export and import all supported assets under '%s' (including subfolders) into the project."), *PakFolderPaths[0])
				: FString::Printf(TEXT("Export and import all supported assets under %d selected pak folders (including subfolders)."), PakFolderPaths.Num());
			Section.AddMenuEntry(
				"UExplorerExportFolderFromPak",
				FText::FromString(Label),
				FText::FromString(Tooltip),
				FSlateIcon(GetEditorIconStyleName(), "Icons.Import"),
				FUIAction(
					FExecuteAction::CreateLambda([PakFolderPaths]()
					{
						FUExplorerBulkImporter::Get().StartFolders(PakFolderPaths, /*bForceReimport=*/true);
					}),
					FCanExecuteAction::CreateLambda([]()
					{
						return !FUExplorerBulkImporter::Get().IsRunning();
					})));
		}));
	}

	// 2. Asset/item context menu: right-click one or more ghost assets -> bulk import,
	//    "Go to Folder (Pak)" + Sound playback. Dynamic section on the base menu so it also
	//    applies to the per-class derived menus without touching the legacy item menu.
	if (UToolMenu* Menu = ToolMenus->ExtendMenu("ContentBrowser.AssetContextMenu"))
	{
		Menu->AddDynamicSection("UExplorerPakActions", FNewToolMenuDelegate::CreateLambda(
			[WeakThis = TWeakObjectPtr<UUExplorerContentDataSource>(this)](UToolMenu* InMenu)
		{
			UUExplorerContentDataSource* Self = WeakThis.Get();
			if (!Self || !InMenu) return;

			const UContentBrowserDataMenuContext_FileMenu* Context = InMenu->FindContext<UContentBrowserDataMenuContext_FileMenu>();
			if (!Context || Context->SelectedItems.Num() == 0) return;

			FString AnyPakPath;
			FString SoundPakPath;
			FString SoundName;
			TArray<FUExplorerBulkImporter::FUExplorerBulkItem> SelectedItems;
			TSet<FString> SeenPakPaths;
			for (const FContentBrowserItem& Item : Context->SelectedItems)
			{
				const FContentBrowserItemDataAttributeValue PathAttr = Item.GetItemAttribute(FName(TEXT("UExplorerPakPath")));
				if (!PathAttr.IsValid()) continue;
				const FString PakPath = PathAttr.GetValue<FString>();
				if (PakPath.IsEmpty()) continue;
				if (AnyPakPath.IsEmpty()) AnyPakPath = PakPath;

				const FContentBrowserItemDataAttributeValue TypeAttr = Item.GetItemAttribute(ContentBrowserItemAttributes::ItemTypeName);
				const FString ItemKind = TypeAttr.IsValid() ? TypeAttr.GetValue<FString>() : FString();
				const FString ItemName = Item.GetItemName().ToString();
				if (SoundPakPath.IsEmpty() && ItemKind == TEXT("Sound"))
				{
					SoundPakPath = PakPath;
					SoundName = ItemName;
				}
				if (IsMaterializable(ItemKind) && !SeenPakPaths.Contains(PakPath))
				{
					SeenPakPaths.Add(PakPath);
					SelectedItems.Add(FUExplorerBulkImporter::FUExplorerBulkItem{ ItemName, PakPath, ItemKind });
				}
			}

			FString ParentPakFolder;
			if (!AnyPakPath.IsEmpty())
			{
				int32 LastSlash = INDEX_NONE;
				if (AnyPakPath.FindLastChar(TEXT('/'), LastSlash))
				{
					ParentPakFolder = AnyPakPath.Left(LastSlash);
				}
			}
			if (SelectedItems.Num() == 0 && ParentPakFolder.IsEmpty() && SoundPakPath.IsEmpty()) return;

			FToolMenuSection& Section = InMenu->AddSection("UExplorerPakActions", FText::FromString(TEXT("UExplorer")));

			if (SelectedItems.Num() > 0)
			{
				Section.AddMenuEntry(
					"UExplorerBulkImportSelected",
					FText::FromString(TEXT("[UExplorer]Bulk Import Selected")),
					FText::FromString(FString::Printf(TEXT("Export and import %d selected asset(s) from the mounted game paks into the project."), SelectedItems.Num())),
					FSlateIcon(GetEditorIconStyleName(), "Icons.Import"),
					FUIAction(
						FExecuteAction::CreateLambda([SelectedItems]()
						{
							FUExplorerBulkImporter::Get().StartItems(SelectedItems, /*bForceReimport=*/true);
						}),
						FCanExecuteAction::CreateLambda([]()
						{
							return !FUExplorerBulkImporter::Get().IsRunning();
						})));
			}

			if (!ParentPakFolder.IsEmpty())
			{
				Section.AddMenuEntry(
					"UExplorerGoToPakFolder",
					FText::FromString(TEXT("Go to Folder (Pak)")),
					FText::FromString(FString::Printf(TEXT("Navigate the Content Browser to '%s'."), *ParentPakFolder)),
					FSlateIcon(GetEditorIconStyleName(), "Icons.FolderOpen"),
					FUIAction(FExecuteAction::CreateLambda([WeakThis, ParentPakFolder]()
					{
						if (UUExplorerContentDataSource* S = WeakThis.Get())
						{
							const FString VPath = S->PakPathToVirtual(ParentPakFolder).ToString();
							FContentBrowserModule& CB = FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser");
							CB.Get().SyncBrowserToFolders({ VPath }, /*bAllowLockedBrowsers=*/false, /*bFocusContentBrowser=*/true);
						}
					})));
			}

			if (!SoundPakPath.IsEmpty())
			{
				Section.AddMenuEntry(
					"UExplorerPlayPakSound",
					FText::FromString(TEXT("Play Sound (From Pak)")),
					FText::FromString(TEXT("Decode and play this sound directly from the mounted game paks without importing.")),
					FSlateIcon(GetEditorIconStyleName(), "MediaAsset.AssetActions.Play.Small"),
					FUIAction(FExecuteAction::CreateLambda([WeakThis, SoundPakPath, SoundName]()
					{
						if (UUExplorerContentDataSource* S = WeakThis.Get())
						{
							S->PlayPakSound(SoundPakPath, SoundName);
						}
					})));

				Section.AddMenuEntry(
					"UExplorerStopPakSound",
					FText::FromString(TEXT("Stop Sound")),
					FText::FromString(TEXT("Stop preview audio playback.")),
					FSlateIcon(GetEditorIconStyleName(), "MediaAsset.AssetActions.Stop.Small"),
					FUIAction(FExecuteAction::CreateLambda([]()
					{
						if (GEditor) GEditor->ResetPreviewAudioComponent();
					})));
			}
		}));
	}
}

// ----------------------------------------------------------------------------
// Content Browser frontend filters (actual Item Definition class names from paks)
// ----------------------------------------------------------------------------

namespace
{
	/** Scan %LOCALAPPDATA%/UExplorer/KindCache/*.json once so all real pak ItemDefinition class
	 *  names discovered in previous sessions are immediately available in the Content Browser Filters menu. */
	void EnsureItemDefinitionKindsLoaded()
	{
		if (GKindCacheScanned) return;
		GKindCacheScanned = true;

		// Baseline common Fortnite ItemDefinition class names (augmented dynamically from KindCache + live classify)
		static const TCHAR* DefaultItemDefClasses[] =
		{
			TEXT("AthenaBackpackItemDefinition"),
			TEXT("AthenaCharacterItemDefinition"),
			TEXT("AthenaDanceItemDefinition"),
			TEXT("AthenaGliderItemDefinition"),
			TEXT("AthenaItemWrapDefinition"),
			TEXT("AthenaLoadingScreenItemDefinition"),
			TEXT("AthenaMusicPackItemDefinition"),
			TEXT("AthenaPickaxeItemDefinition"),
			TEXT("AthenaSkyDiveContrailItemDefinition"),
			TEXT("FortAmmoItemDefinition"),
			TEXT("FortBuildingItemDefinition"),
			TEXT("FortConsumableItemDefinition"),
			TEXT("FortGadgetItemDefinition"),
			TEXT("FortItemDefinition"),
			TEXT("FortPlaysetItemDefinition"),
			TEXT("FortPlaysetPropItemDefinition"),
			TEXT("FortResourceItemDefinition"),
			TEXT("FortTrapItemDefinition"),
			TEXT("FortWeaponMeleeItemDefinition"),
			TEXT("FortWeaponRangedItemDefinition"),
			TEXT("FortWorldItemDefinition"),
		};
		for (const TCHAR* Name : DefaultItemDefClasses)
		{
			GDiscoveredItemDefinitionKinds.Add(Name);
		}

		const FString LocalAppData = FPlatformMisc::GetEnvironmentVariable(TEXT("LOCALAPPDATA"));
		if (LocalAppData.IsEmpty()) return;
		const FString CacheDir = FPaths::Combine(LocalAppData, TEXT("UExplorer"), TEXT("KindCache"));
		if (!IFileManager::Get().DirectoryExists(*CacheDir)) return;

		TArray<FString> JsonFiles;
		IFileManager::Get().FindFiles(JsonFiles, *FPaths::Combine(CacheDir, TEXT("*.json")), true, false);
		for (const FString& File : JsonFiles)
		{
			FString Text;
			if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(CacheDir, File))) continue;
			TSharedPtr<FJsonObject> Root;
			TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
			if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) continue;
			const TSharedPtr<FJsonObject>* KindsObj = nullptr;
			if (Root->TryGetObjectField(TEXT("kinds"), KindsObj) && KindsObj)
			{
				for (const auto& Pair : (*KindsObj)->Values)
				{
					FString K;
					if (Pair.Value.IsValid() && Pair.Value->TryGetString(K))
					{
						RecordItemDefinitionKind(K);
					}
				}
			}
		}
	}

	class FUExplorerFrontendFilter_SpecificItemDefinition final : public FFrontendFilter
	{
	public:
		FUExplorerFrontendFilter_SpecificItemDefinition(TSharedPtr<FFrontendFilterCategory> InCategory, FString InClassName)
			: FFrontendFilter(MoveTemp(InCategory))
			, ClassName(MoveTemp(InClassName))
		{}

		virtual FString GetName() const override { return TEXT("UExplorerItemDef_") + ClassName; }
		virtual FText GetDisplayName() const override { return FText::FromString(ClassName); }
		virtual FText GetToolTipText() const override { return FText::FromString(FString::Printf(TEXT("Show only %s assets from the mounted game paks."), *ClassName)); }
		virtual FLinearColor GetColor() const override { return FLinearColor(FColor(201, 29, 85)); }

		virtual bool PassesFilter(FAssetFilterType InItem) const override
		{
			const FContentBrowserItemDataAttributeValue TypeAttr = InItem.GetItemAttribute(ContentBrowserItemAttributes::ItemTypeName);
			if (!TypeAttr.IsValid()) return false;
			return TypeAttr.GetValue<FString>().Equals(ClassName, ESearchCase::IgnoreCase);
		}

	private:
		FString ClassName;
	};
}

void UUExplorerFrontEndFilterExtension::AddFrontEndFilterExtensions(TSharedPtr<FFrontendFilterCategory> DefaultCategory, TArray<TSharedRef<FFrontendFilter>>& InOutFilterList) const
{
	EnsureItemDefinitionKindsLoaded();

	TSharedPtr<FFrontendFilterCategory> ItemDefsCategory = MakeShared<FFrontendFilterCategory>(
		FText::FromString(TEXT("Item Definitions")),
		FText::FromString(TEXT("Filter by specific Item Definition class names from the mounted game paks.")));

	TArray<FString> SortedKinds = GDiscoveredItemDefinitionKinds.Array();
	SortedKinds.Sort();
	for (const FString& KindName : SortedKinds)
	{
		InOutFilterList.Add(MakeShared<FUExplorerFrontendFilter_SpecificItemDefinition>(ItemDefsCategory, KindName));
	}
}

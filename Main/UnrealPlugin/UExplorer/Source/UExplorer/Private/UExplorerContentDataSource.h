#pragma once

#include "ContentBrowserDataSource.h"
#include "ContentBrowserDataFilter.h"
#include "ContentBrowserDataSubsystem.h"
#include "ContentBrowserFrontEndFilterExtension.h"
#include "UExplorerPakItemPayload.h"
#include "Containers/Ticker.h"
#include "UExplorerContentDataSource.generated.h"

class FJsonObject;

// ---------------------------------------------------------------------------
// Compiled filter stored per-data-source inside FContentBrowserDataCompiledFilter
// ---------------------------------------------------------------------------
USTRUCT()
struct FUExplorerCompiledPakFilter
{
	GENERATED_BODY()

	/** The pak folder path being browsed, e.g. "FortniteGame/Content/Athena".  Empty = root. */
	FString PakPath;
	bool bIncludeFolders = false;
	bool bIncludeFiles   = false;
	bool bRecursive      = false;

	/** Class filtering from FContentBrowserDataClassFilter (e.g. StaticMesh, Material, DataAsset). */
	TArray<FString> ClassNamesToInclude;
	TArray<FString> ClassNamesToExclude;
	bool bRecursiveClassInclude = false;
	bool bRecursiveClassExclude = false;

	/** Object filtering from FContentBrowserDataObjectFilter. */
	TArray<FName> ObjectNamesToInclude;
	TArray<FName> ObjectNamesToExclude;
	bool bOnDiskObjectsOnly = false;

	/** Set true when a filter (such as an active Collection filter) excludes pak ghost items. */
	bool bExcludeAllFiles = false;
};

// ---------------------------------------------------------------------------
// Static (post one-time-load) folder node — children are known for good, no further RPCs needed.
// ---------------------------------------------------------------------------
struct FUExplorerStaticFolderNode
{
	/** Direct child folder paths, e.g. "FortniteGame/Content" under "FortniteGame". */
	TArray<FString> ChildFolderPaths;
	/** Direct child assets in this folder (not recursive). */
	TArray<TSharedPtr<FUExplorerPakItemPayload>> Assets;
};

// ---------------------------------------------------------------------------
// The data source
// ---------------------------------------------------------------------------
UCLASS(Transient)
class UUExplorerContentDataSource : public UContentBrowserDataSource
{
	GENERATED_BODY()

public:
	/** Call once after construction, before registering. */
	void Initialize(const bool InAutoRegister = true);
	virtual void Shutdown() override;
	virtual void Tick(float InDeltaTime) override;

	/** Called (via lambda delegate) when paks are mounted and the game-root name is known. */
	void OnPaksMounted(const FString& InGameRoot);

	// --- UContentBrowserDataSource interface ---
	virtual void CompileFilter(const FName InPath, const FContentBrowserDataFilter& InFilter, FContentBrowserDataCompiledFilter& OutCompiledFilter) override;
	virtual void EnumerateItemsMatchingFilter(const FContentBrowserDataCompiledFilter& InFilter, TFunctionRef<bool(FContentBrowserItemData&&)> InCallback) override;
	virtual void EnumerateItemsAtPath(const FName InPath, const EContentBrowserItemTypeFilter InItemTypeFilter, TFunctionRef<bool(FContentBrowserItemData&&)> InCallback) override;
	virtual bool IsFolderVisible(const FName Path, const EContentBrowserIsFolderVisibleFlags Flags, const FContentBrowserFolderContentsFilter& ContentsFilter) override;
	virtual bool DoesItemPassFilter(const FContentBrowserItemData& InItem, const FContentBrowserDataCompiledFilter& InFilter) override;
	virtual bool GetItemAttribute(const FContentBrowserItemData& InItem, const bool InIncludeMetaData, const FName InAttributeKey, FContentBrowserItemDataAttributeValue& OutAttributeValue) override;
	virtual bool GetItemAttributes(const FContentBrowserItemData& InItem, const bool InIncludeMetaData, FContentBrowserItemDataAttributeValues& OutAttributeValues) override;
	virtual bool GetItemPhysicalPath(const FContentBrowserItemData& InItem, FString& OutDiskPath) override;
	virtual bool UpdateThumbnail(const FContentBrowserItemData& InItem, FAssetThumbnail& InThumbnail) override;

	// Activation: double-click -> EditItem
	virtual bool CanEditItem(const FContentBrowserItemData& InItem, FText* OutErrorMsg) override;
	virtual bool EditItem(const FContentBrowserItemData& InItem) override;

	// Read-only guards
	virtual bool CanDeleteItem(const FContentBrowserItemData& InItem, FText* OutErrorMsg) override;
	virtual bool CanRenameItem(const FContentBrowserItemData& InItem, const FString* InNewName, const IContentBrowserHideFolderIfEmptyFilter* HideFolderIfEmptyFilter, FText* OutErrorMsg) override;
	virtual bool CanMoveItem(const FContentBrowserItemData& InItem, const FName InDestPath, FText* OutErrorMsg) override;
	virtual bool CanCopyItem(const FContentBrowserItemData& InItem, const FName InDestPath, FText* OutErrorMsg) override;
	virtual bool CanSaveItem(const FContentBrowserItemData& InItem, const EContentBrowserItemSaveFlags InSaveFlags, FText* OutErrorMsg) override;

	virtual bool AppendItemReference(const FContentBrowserItemData& InItem, FString& InOutStr) override;

protected:
	virtual void BuildRootPathVirtualTree() override;

private:
	// Helpers
	FContentBrowserItemData MakeFolderItem(const FString& PakPath, const FString& LeafName);
	FContentBrowserItemData MakeAssetItem(TSharedPtr<FUExplorerPakItemPayload> Payload);

	/** Convert a pak folder path to its virtual CB path using DataSink virtualization so it matches UE's AssetDataSource exactly. */
	FName PakPathToVirtual(const FString& PakPath);
	/** Extract pak folder from a virtual CB path; returns false when InPath is only a virtual container (e.g. /All, /All/Plugins). */
	bool TryVirtualToPakPath(const FName VirtualPath, FString& OutPakPath) const;
	FString VirtualToPakPath(const FName VirtualPath) const;

	/** One-time full-tree load: fires the "fulltree" RPC once at mount, builds StaticFolders +
	 *  StaticAllAssets entirely in memory. Everything else (browsing, search, filters) is then a pure,
	 *  synchronous, zero-RPC lookup against that static data — no further async listing, no refresh
	 *  storms, no truncated classification. Matches FModel's own one-shot tree load. */
	void LoadFullTreeAsync();

	/** Rebuild the fast O(1) set of already-imported project package paths from the AssetRegistry. */
	void RebuildProjectPackageSet();
	void OnRegistryAssetAdded(const struct FAssetData& AssetData);
	void OnRegistryAssetRemoved(const struct FAssetData& AssetData);
	static FString GetExpectedPackagePath(const FUExplorerPakItemPayload& Asset);
	/** Check whether an asset is already in the project (O(1) lookup against ProjectPackagePaths, falling back to AssetRegistry). */
	bool IsInProjectFast(const FUExplorerPakItemPayload& Asset) const;
	static bool IsInProject(const FUExplorerPakItemPayload& Asset);

	const FUExplorerPakItemPayload*   GetAssetPayload(const FContentBrowserItemData& InItem) const;
	const FUExplorerPakFolderPayload* GetFolderPayload(const FContentBrowserItemData& InItem) const;

	/** Check whether a pak asset payload matches the compiled class/object/collection filters. */
	static bool DoesPayloadPassFilter(const FUExplorerPakItemPayload& Payload, const FUExplorerCompiledPakFilter& Filter);

	/** Decode and preview-play a Sound ghost directly from the mounted paks without importing a .uasset. */
	void PlayPakSound(const FString& PakPath, const FString& Name);

	/** Register Content Browser context menu actions for pak ghost items (e.g. Play Sound from Pak). */
	void RegisterContextMenus();

	/** Queue unresolved assets in the currently browsed folder for immediate priority classification. */
	void EnqueuePriorityClassify(const TArray<TSharedPtr<FUExplorerPakItemPayload>>& Assets);

	/** Re-check bInProject for every asset still shown as a ghost against the asset registry, in
	 *  small time-sliced batches on Tick (cheap: registry lookups are in-memory, no RPC). Keeps
	 *  "already imported" state fresh after a double-click import without any network round-trip. */
	void TickInProjectRefresh();

	/** Gradually resolve each asset's REAL class name (e.g. "FortPlaysetPropItemDefinition") via the
	 *  host's "classify" RPC (package export-map read, no full deserialize) in small background
	 *  batches, refining past GuessKind's generic "Asset" fallback without blocking the full-tree load. */
	void TickClassifyRefine(float InDeltaTime);
	void ScheduleClassifyBatch(TArray<TSharedPtr<FUExplorerPakItemPayload>> Batch);

	// --- state ---
	FString GameRoot;             // e.g. "FortniteGame" – the virtual root name
	bool    bMounted = false;

	/** True once LoadFullTreeAsync's RPC has returned and StaticFolders/StaticAllAssets are populated. */
	bool bFullTreeLoaded = false;
	/** True while the one-time full-tree RPC is in flight (prevents double-firing on remount race). */
	bool bFullTreeLoading = false;

	/** The ENTIRE pak tree, built once at mount. Key = pak folder path ("" = root game folder's
	 *  parent is never stored; GameRoot itself is a key here too). Never mutated after load except
	 *  for individual payloads' bInProject/bBusy/Kind flipping post-import. */
	TMap<FString, FUExplorerStaticFolderNode> StaticFolders;

	/** Flat list of every asset payload, same TSharedPtr instances referenced from StaticFolders —
	 *  kept separately for fast linear search-matching without walking the whole folder tree. */
	TArray<TSharedPtr<FUExplorerPakItemPayload>> StaticAllAssets;

	/** High-priority classify queue for assets in the folder the user is actively browsing. */
	TArray<TSharedPtr<FUExplorerPakItemPayload>> PriorityClassifyQueue;
	TSet<FString> PriorityQueuedPaths;

	/** Index into StaticAllAssets for the next item to re-check bInProject on Tick (round-robins). */
	int32 InProjectRefreshCursor = 0;

	/** O(1) map of lowercase long package names currently present in the project under /<GameRoot>. */
	TSet<FString> ProjectPackagePaths;
	/** Fast lookup from lowercase expected UE long package name to ghost payload (for instant OnAssetAdded/Removed). */
	TMap<FString, TSharedPtr<FUExplorerPakItemPayload>> PackagePathToPayload;
	FDelegateHandle AssetAddedHandle;
	FDelegateHandle AssetRemovedHandle;

	/** Index into StaticAllAssets for the next item to classify-refine (one-pass, not round-robin —
	 *  once every asset's real kind is known we stop, since Kind doesn't change on its own). */
	int32 ClassifyRefineCursor = 0;
	float ClassifyRefineAccumulatedTime = 0.f;
	bool bClassifyBatchInFlight = false;

	/** Assets pending async import triggered by EditItem.
	 *  Weak pointers so payloads that get evicted from cache don't leak. */
	TArray<TWeakPtr<FUExplorerPakItemPayload>> PendingMaterialize;

	/** Request a full refresh, but coalesced: any number of calls within the same tick collapse into
	 *  a single NotifyItemDataRefreshed() call on the next Tick. */
	void RequestCoalescedRefresh();
	bool bRefreshPending = false;

	FDelegateHandle MountedDelegateHandle;
};

// ---------------------------------------------------------------------------
// Content Browser frontend filters for Pak Ghost assets & Item Definitions
// ---------------------------------------------------------------------------
UCLASS()
class UUExplorerFrontEndFilterExtension : public UContentBrowserFrontEndFilterExtension
{
	GENERATED_BODY()

public:
	virtual void AddFrontEndFilterExtensions(TSharedPtr<class FFrontendFilterCategory> DefaultCategory, TArray<TSharedRef<class FFrontendFilter>>& InOutFilterList) const override;
};

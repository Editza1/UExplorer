#pragma once

#include "ContentBrowserItemData.h"

/**
 * Payload for a virtual pak asset item in the Content Browser.
 * Carries the minimum data needed to represent and materialize a pak asset without having a real .uasset on disk.
 */
class FUExplorerPakItemPayload final : public IContentBrowserItemDataPayload
{
public:
	FUExplorerPakItemPayload(FString InPakPath, FString InName, FString InKind, bool InKindResolved = false)
		: PakPath(MoveTemp(InPakPath))
		, Name(MoveTemp(InName))
		, Kind(MoveTemp(InKind))
		, bKindResolved(InKindResolved)
	{}

	/** Full pak VFS path, e.g. "FortniteGame/Content/Athena/Items/Foo.Foo" */
	FString PakPath;
	/** Leaf asset name, e.g. "Foo" */
	FString Name;
	/** CUE4Parse class name, e.g. "StaticMesh", "Material", "Texture", "FortPlaysetPropItemDefinition" */
	FString Kind;
	/** True once Kind has been resolved from the package export map (or loaded from persistent KindCache) */
	bool bKindResolved = false;
	/** True once the .uasset has been written to disk and is in the asset registry */
	bool bInProject = false;
	/** True while an async export+import is in flight */
	bool bBusy = false;
	/** True while an async texture preview decode (host "preview" RPC) is in flight. */
	bool bPreviewPending = false;
	/** Local disk path to a small decoded-from-pak PNG preview, once fetched (Texture kind only, ghost state). Empty until ready. */
	FString PreviewPngPath;
};

/**
 * Payload for a virtual pak folder item in the Content Browser.
 */
class FUExplorerPakFolderPayload final : public IContentBrowserItemDataPayload
{
public:
	explicit FUExplorerPakFolderPayload(FString InPakPath)
		: PakPath(MoveTemp(InPakPath))
	{}

	/** Pak VFS folder path relative to the game root, e.g. "FortniteGame/Content/Athena" */
	FString PakPath;
};

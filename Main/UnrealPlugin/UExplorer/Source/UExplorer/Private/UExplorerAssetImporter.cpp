#include "UExplorerAssetImporter.h"
#include "Engine/CanvasRenderTarget2D.h"
#include "Engine/TextureRenderTarget.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/TextureRenderTarget2DArray.h"
#include "Engine/TextureRenderTargetCube.h"
#include "Engine/TextureRenderTargetVolume.h"
#include "Misc/EngineVersionComparison.h"
#include "AudioDecompress.h"
#include "Components/DecalComponent.h"
#include "Engine/DecalActor.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/SceneCaptureCube.h"
#include "Components/SceneCaptureComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SceneCaptureComponentCube.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "CineCameraActor.h"
#include "CineCameraComponent.h"
#include "Interfaces/IAudioFormat.h"
#include "Sound/SoundWave.h"
#include "UExplorerShaderTranslator.h"
#include "Interfaces/IPluginManager.h"
#include "HAL/FileManager.h"
#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "AutomatedAssetImportData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Factories/MaterialFactoryNew.h"
#include "Factories/MaterialFunctionFactoryNew.h"
#include "Factories/MaterialInstanceConstantFactoryNew.h"
#include "Factories/MaterialParameterCollectionFactoryNew.h"
#include "Materials/Material.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialInstanceConstant.h"
#include "UExplorerDotNetHost.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialExpressionTextureBase.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionConstant4Vector.h"
#include "Materials/MaterialExpressionStaticSwitchParameter.h"
#include "Materials/MaterialExpressionComment.h"
#include "MaterialEditingLibrary.h"
#include "NiagaraSystem.h"
#include "NiagaraParameterCollection.h"
#include "NiagaraEmitter.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraRibbonRendererProperties.h"
#include "NiagaraMeshRendererProperties.h"
#include "NiagaraLightRendererProperties.h"
#include "NiagaraSystemFactoryNew.h"
#include "NiagaraEditorUtilities.h"
#include "NiagaraGraph.h"
#include "NiagaraNodeOutput.h"
#include "NiagaraNodeFunctionCall.h"
#include "NiagaraConstants.h"
#include "NiagaraNodeAssignment.h"
#include "NiagaraNodeCustomHlsl.h"
#include "NiagaraScriptSource.h"
#include "NiagaraDataInterfaceCurve.h"
#include "NiagaraDataInterfaceColorCurve.h"
#include "NiagaraDataInterfaceVectorCurve.h"
#include "NiagaraDataInterfaceVector2DCurve.h"
#include "ViewModels/Stack/NiagaraStackGraphUtilities.h"
#include "ViewModels/Stack/NiagaraParameterHandle.h"
#include "EdGraphSchema_Niagara.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureCube.h"
#include "Engine/VolumeTexture.h"
#include "Curves/CurveBase.h"
#include "Curves/CurveFloat.h"
#include "Curves/CurveVector.h"
#include "Curves/CurveLinearColor.h"
#include "Curves/CurveLinearColorAtlas.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/SkeletalMeshActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Rendering/SkeletalMeshModel.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Animation/Skeleton.h"
#include "ReferenceSkeleton.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "SkeletalMeshAttributes.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Modules/ModuleManager.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/PointLight.h"
#include "Engine/SpotLight.h"
#include "Engine/RectLight.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Landscape.h"
#include "LandscapeInfo.h"
#include "LandscapeLayerInfoObject.h"
#include "WorldPartition/WorldPartitionConverter.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/AggregateGeom.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/BoxElem.h"
#include "PhysicsEngine/SphereElem.h"
#include "PhysicsEngine/SphylElem.h"
#include "PhysicsEngine/TaperedCapsuleElem.h"
#include "PhysicsEngine/ConvexElem.h"
#include "VT/RuntimeVirtualTexture.h"
#include "VT/RuntimeVirtualTextureVolume.h"
#include "Components/RuntimeVirtualTextureComponent.h"
#include "Materials/MaterialExpressionRuntimeVirtualTextureSample.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SCS_Node.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/App.h"
#include "Framework/Application/SlateApplication.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/LightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Editor.h"
#include "FileHelpers.h"
#include "NiagaraActor.h"
#include "NiagaraComponent.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopedSlowTask.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonReader.h"
#include "UObject/SavePackage.h"

#include "HAL/IConsoleManager.h"
#include "ContentBrowserModule.h"
#include "IContentBrowserSingleton.h"
#include "Containers/Ticker.h"

DEFINE_LOG_CATEGORY_STATIC(LogUExplorerImporter, Log, All);

static TAutoConsoleVariable<FString> CVarUExplorerTranslatorMode(
	TEXT("uexplorer.TranslatorMode"),
	TEXT("nodes"),
	TEXT("Material shader backend: 'nodes' (default DXBC->node graph) or 'hlsl' (DXBC->Custom HLSL lifter)."),
	ECVF_Default);

static TAutoConsoleVariable<FString> CVarUExplorerNiagaraMode(
	TEXT("uexplorer.NiagaraMode"),
	TEXT("vmhlsl"),
	TEXT("Niagara import backend: 'vmhlsl' (default VectorVM->UNiagaraNodeCustomHlsl with automatic baked fallback) or 'baked' (NiagaraMotionBaker modules)."),
	ECVF_Default);

// UE 5.6-5.8 UMaterialEditingLibrary::DeleteAllMaterialExpressions() iterates the
// live ExpressionCollection view while DeleteMaterialExpression() removes entries
// from it, which can skip or invalidate entries when rebuilding an existing asset.
// Copy first so every old expression is removed on all engine versions.
static void ClearAllMaterialExpressionsSafe(UMaterial* Material)
{
	if (!Material)
	{
		return;
	}
	TArray<UMaterialExpression*> ToDelete;
	for (UMaterialExpression* Expr : Material->GetExpressions())
	{
		if (Expr)
		{
			ToDelete.Add(Expr);
		}
	}
	for (UMaterialExpression* Expr : ToDelete)
	{
		UMaterialEditingLibrary::DeleteMaterialExpression(Material, Expr);
	}
}

// UE 5.7's AssetTools.cpp routes Interchange imports through Content Browser sync
// (Interchange.FeatureFlags.Import.SyncToBrowser defaults to true) even in
// commandlets with no Slate application, asserting on FSlateApplication::Get().
// UE 5.8+ fixed this engine-side. Force the flag off around automated imports so
// headless commandlet imports (texture/static mesh/skeletal mesh/audio) work on 5.7.
struct FScopedDisableInterchangeBrowserSync
{
	IConsoleVariable* CVar = nullptr;
	int32 PrevValue = 0;

	FScopedDisableInterchangeBrowserSync()
	{
		if (IsRunningCommandlet() || !FSlateApplication::IsInitialized())
		{
			CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("Interchange.FeatureFlags.Import.SyncToBrowser"));
			if (CVar)
			{
				PrevValue = CVar->GetInt();
				CVar->Set(0, ECVF_SetByCode);
			}
		}
	}

	~FScopedDisableInterchangeBrowserSync()
	{
		if (CVar)
		{
			CVar->Set(PrevValue, ECVF_SetByCode);
		}
	}
};

TSharedPtr<FJsonObject> FUExplorerAssetImporter::LoadJsonObjectFromFile(const FString& FilePath)
{
	FString JsonStr;
	if (!FFileHelper::LoadFileToString(JsonStr, *FilePath))
	{
		UE_LOG(LogUExplorerImporter, Warning, TEXT("Could not read JSON file: %s"), *FilePath);
		return nullptr;
	}
	TSharedPtr<FJsonObject> Obj;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonStr);
	if (!FJsonSerializer::Deserialize(Reader, Obj) || !Obj.IsValid())
	{
		UE_LOG(LogUExplorerImporter, Warning, TEXT("Failed to parse JSON file: %s"), *FilePath);
		return nullptr;
	}
	return Obj;
}

FString FUExplorerAssetImporter::SanitizeAssetName(const FString& InName)
{
	FString Out = InName;
	Out.ReplaceInline(TEXT(" "), TEXT("_"));
	Out.ReplaceInline(TEXT("."), TEXT("_"));
	Out.ReplaceInline(TEXT("-"), TEXT("_"));
	Out.ReplaceInline(TEXT(":"), TEXT("_"));
	return Out.IsEmpty() ? TEXT("UExplorerAsset") : Out;
}

static void EnsureContentPluginMounted(const FString& PluginName, const FString& RelPluginPath)
{
	if (PluginName.IsEmpty())
	{
		return;
	}
	const FString MountPoint = TEXT("/") + PluginName + TEXT("/");
	if (FPackageName::MountPointExists(MountPoint))
	{
		return;
	}

	IPluginManager& PluginMgr = IPluginManager::Get();
	if (TSharedPtr<IPlugin> Existing = PluginMgr.FindPlugin(PluginName))
	{
		const FString ExistingContentDir = Existing->GetContentDir();
		if (!ExistingContentDir.IsEmpty() && !FPackageName::MountPointExists(MountPoint))
		{
			FPackageName::RegisterMountPoint(MountPoint, ExistingContentDir + TEXT("/"));
		}
		return;
	}

	FString CleanRel = RelPluginPath;
	CleanRel.ReplaceInline(TEXT("\\"), TEXT("/"));
	CleanRel.TrimCharInline(TEXT('/'), nullptr);
	if (CleanRel.IsEmpty())
	{
		CleanRel = PluginName;
	}

	const FString PluginDir = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectPluginsDir(), CleanRel));
	const FString ContentDir = FPaths::Combine(PluginDir, TEXT("Content"));
	const FString UPluginFile = FPaths::Combine(PluginDir, PluginName + TEXT(".uplugin"));

	IFileManager::Get().MakeDirectory(*ContentDir, true);
	if (!FPaths::FileExists(UPluginFile))
	{
		const FString UPluginJson = FString::Printf(
			TEXT("{\n\t\"FileVersion\": 3,\n\t\"Version\": 1,\n\t\"VersionName\": \"1.0\",\n\t\"FriendlyName\": \"%s\",\n\t\"Description\": \"Imported game content (pak layout) created by UExplorer\",\n\t\"Category\": \"UExplorer\",\n\t\"CanContainContent\": true,\n\t\"IsBetaVersion\": false,\n\t\"IsExperimentalVersion\": false,\n\t\"Installed\": false,\n\t\"EnabledByDefault\": true,\n\t\"ExplicitlyLoaded\": false\n}\n"),
			*PluginName);
		FFileHelper::SaveStringToFile(UPluginJson, *UPluginFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	FText FailReason;
	PluginMgr.AddToPluginsList(UPluginFile, &FailReason);
	PluginMgr.MountNewlyCreatedPlugin(PluginName);
	if (!FPackageName::MountPointExists(MountPoint))
	{
		FPackageName::RegisterMountPoint(MountPoint, ContentDir + TEXT("/"));
	}
	UE_LOG(LogUExplorerImporter, Display, TEXT("Mounted content plugin '%s' -> %s"), *PluginName, *ContentDir);
}

FString FUExplorerAssetImporter::OutputPluginName;
TMap<FString, FString> FUExplorerAssetImporter::PluginPakContentRoots;

void FUExplorerAssetImporter::SetOutputPlugin(const FString& InPluginName, const TMap<FString, FString>& InPluginPakContentRoots)
{
	OutputPluginName = SanitizeAssetName(InPluginName);
	PluginPakContentRoots = InPluginPakContentRoots;
	if (!OutputPluginName.IsEmpty())
		EnsureContentPluginMounted(OutputPluginName, OutputPluginName);
}

/** Pak path (Game/..., Engine/...) or virtual package path (/Game/..., /Engine/..., /<Plugin>/...) of a folder -> pak-relative folder
 *  without the leading game root, e.g. "Content/Athena", "Plugins/GameFeatures/Mole/MoleGame/Content/Items", "Engine/Content/X". */
static bool ToPakLayoutFolder(const FString& Folder, const FString& GamePlugin, const TMap<FString, FString>& PluginRoots, FString& Out)
{
	FString F = Folder;
	F.ReplaceInline(TEXT("\\"), TEXT("/"));
	if (F.StartsWith(TEXT("/")))
	{
		FString Trimmed = F.Mid(1);
		int32 Slash = INDEX_NONE;
		const FString Root = Trimmed.FindChar(TEXT('/'), Slash) ? Trimmed.Left(Slash) : Trimmed;
		const FString Rest = Slash == INDEX_NONE ? FString() : Trimmed.Mid(Slash + 1);
		if (Root.Equals(GamePlugin, ESearchCase::IgnoreCase)) { Out = Rest; return true; } // already routed
		if (Root.Equals(TEXT("Game"), ESearchCase::IgnoreCase)) { Out = Rest.IsEmpty() ? TEXT("Content") : TEXT("Content/") + Rest; return true; }
		if (Root.Equals(TEXT("Engine"), ESearchCase::IgnoreCase)) { Out = Rest.IsEmpty() ? TEXT("Engine/Content") : TEXT("Engine/Content/") + Rest; return true; }
		if (const FString* PakRoot = PluginRoots.Find(Root))
		{
			// "FortniteGame/Plugins/GameFeatures/Mole/MoleGame/Content/" -> drop the game root segment
			FString R = *PakRoot;
			R.TrimCharInline(TEXT('/'), nullptr);
			int32 FirstSlash = INDEX_NONE;
			if (R.FindChar(TEXT('/'), FirstSlash) && !R.StartsWith(TEXT("Engine/"))) R = R.Mid(FirstSlash + 1);
			Out = Rest.IsEmpty() ? R : R + TEXT("/") + Rest;
			return true;
		}
		Out = TEXT("Plugins/") + Root + TEXT("/Content") + (Rest.IsEmpty() ? FString() : TEXT("/") + Rest);
		return true;
	}
	// full pak path: "<GameRoot>/..." or "Engine/..."
	int32 FirstSlash = INDEX_NONE;
	if (!F.FindChar(TEXT('/'), FirstSlash)) return false;
	const FString First = F.Left(FirstSlash);
	if (First.Equals(TEXT("Engine"), ESearchCase::IgnoreCase)) { Out = F; return true; }
	Out = F.Mid(FirstSlash + 1);
	return true;
}

FString FUExplorerAssetImporter::PackagePathToDestFolder(const FString& RawPkgPath, const FString& FallbackFolder)
{
	if (RawPkgPath.IsEmpty())
	{
		return OutputPluginName.IsEmpty() ? FallbackFolder : TEXT("/") + OutputPluginName + TEXT("/UExplorer");
	}
	if (!OutputPluginName.IsEmpty())
	{
		// Every imported asset goes into the game's content plugin with the exact pak layout:
		// FortniteGame/Content/Athena/X -> /FortniteGame/Content/Athena/X
		FString P = RawPkgPath;
		P.ReplaceInline(TEXT("\\"), TEXT("/"));
		const int32 LastSlash = P.Find(TEXT("/"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
		const int32 DotIdx = P.Find(TEXT("."), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
		if (DotIdx != INDEX_NONE && (LastSlash == INDEX_NONE || DotIdx > LastSlash)) P = P.Left(DotIdx);
		const int32 FolderSlash = P.Find(TEXT("/"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
		FString Layout;
		if (FolderSlash != INDEX_NONE && ToPakLayoutFolder(P.Left(FolderSlash), OutputPluginName, PluginPakContentRoots, Layout))
		{
			Layout.TrimCharInline(TEXT('/'), nullptr);
			return Layout.IsEmpty() ? TEXT("/") + OutputPluginName : TEXT("/") + OutputPluginName + TEXT("/") + Layout;
		}
		return TEXT("/") + OutputPluginName + TEXT("/UExplorer");
	}
	FString Path = RawPkgPath;
	Path.ReplaceInline(TEXT("\\"), TEXT("/"));
	// Strip .uasset / .umap / .ObjectName suffix if present
	const int32 LastSlash = Path.Find(TEXT("/"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
	const int32 DotIdx = Path.Find(TEXT("."), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
	if (DotIdx != INDEX_NONE && (LastSlash == INDEX_NONE || DotIdx > LastSlash))
	{
		Path = Path.Left(DotIdx);
	}
	// Strip asset name itself to get folder
	const int32 FolderSlash = Path.Find(TEXT("/"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
	if (FolderSlash == INDEX_NONE)
	{
		return FallbackFolder;
	}
	FString Folder = Path.Left(FolderSlash);

	// 1) Full pak VFS path with /Content/ (or ending in /Content)
	int32 ContentIdx = Folder.Find(TEXT("/Content/"), ESearchCase::IgnoreCase);
	FString Prefix;
	FString Sub;
	bool bHasContent = false;
	if (ContentIdx != INDEX_NONE)
	{
		Prefix = Folder.Left(ContentIdx);
		Sub = Folder.Mid(ContentIdx + 9); // after "/Content/"
		bHasContent = true;
	}
	else if (Folder.EndsWith(TEXT("/Content"), ESearchCase::IgnoreCase))
	{
		Prefix = Folder.Left(Folder.Len() - 8);
		Sub = FString();
		bHasContent = true;
	}

	if (bHasContent)
	{
		// Check if this lives under a Plugins/ folder in the pak (e.g. FortniteGame/Plugins/GameFeatures/Mole/MoleArt/MoleEnvironments)
		int32 PluginsIdx = Prefix.Find(TEXT("/Plugins/"), ESearchCase::IgnoreCase);
		int32 RelStart = INDEX_NONE;
		if (PluginsIdx != INDEX_NONE)
		{
			RelStart = PluginsIdx + 9;
		}
		else if (Prefix.StartsWith(TEXT("Plugins/"), ESearchCase::IgnoreCase))
		{
			RelStart = 8;
		}

		if (RelStart != INDEX_NONE)
		{
			FString RelPluginPath = Prefix.Mid(RelStart);
			RelPluginPath.TrimCharInline(TEXT('/'), nullptr);
			int32 LastPluginSlash = INDEX_NONE;
			FString PluginName = RelPluginPath.FindLastChar(TEXT('/'), LastPluginSlash)
				? RelPluginPath.Mid(LastPluginSlash + 1)
				: RelPluginPath;
			if (!PluginName.IsEmpty())
			{
				EnsureContentPluginMounted(PluginName, RelPluginPath);
				return Sub.IsEmpty() ? (TEXT("/") + PluginName) : (TEXT("/") + PluginName + TEXT("/") + Sub);
			}
		}

		if (Prefix.EndsWith(TEXT("Engine"), ESearchCase::IgnoreCase))
		{
			return Sub.IsEmpty() ? TEXT("/Game/Engine") : (TEXT("/Game/Engine/") + Sub);
		}
		return Sub.IsEmpty() ? TEXT("/Game") : (TEXT("/Game/") + Sub);
	}

	// 2) Already a UE virtual package path (/Game/... or /<PluginName>/...)
	if (Folder.StartsWith(TEXT("/Game/"), ESearchCase::IgnoreCase) || Folder.Equals(TEXT("/Game"), ESearchCase::IgnoreCase))
	{
		return Folder;
	}
	if (Folder.StartsWith(TEXT("/")))
	{
		FString Trimmed = Folder.Mid(1);
		int32 FirstSlash = INDEX_NONE;
		const FString RootSeg = Trimmed.FindChar(TEXT('/'), FirstSlash) ? Trimmed.Left(FirstSlash) : Trimmed;
		if (RootSeg.Equals(TEXT("Engine"), ESearchCase::IgnoreCase) ||
			RootSeg.Equals(TEXT("Script"), ESearchCase::IgnoreCase) ||
			RootSeg.Equals(TEXT("Niagara"), ESearchCase::IgnoreCase))
		{
			return TEXT("/Game") + Folder;
		}
		if (!RootSeg.IsEmpty())
		{
			EnsureContentPluginMounted(RootSeg, RootSeg);
			return Folder;
		}
	}
	return FallbackFolder;
}

bool FUExplorerAssetImporter::ImportManifestFile(const FString& ManifestPath)
{
	FString JsonText;
	if (!FFileHelper::LoadFileToString(JsonText, *ManifestPath))
	{
		return false;
	}
	return ImportManifestJson(JsonText);
}

bool FUExplorerAssetImporter::ImportManifestJson(const FString& JsonText)
{
	TSharedPtr<FJsonObject> Root;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		return false;
	}

	const FString Kind = Root->GetStringField(TEXT("AssetKind"));
	const TSharedPtr<FJsonObject>* FilesObj = nullptr;
	if (!Root->TryGetObjectField(TEXT("Files"), FilesObj) || !FilesObj)
	{
		return false;
	}

	if (Kind.Equals(TEXT("Material"), ESearchCase::IgnoreCase) || Kind.Equals(TEXT("MaterialInstance"), ESearchCase::IgnoreCase))
	{
		return ImportMaterialFromJson((*FilesObj)->GetStringField(TEXT("MaterialJson")), /*bForceRebuild=*/IsRunningCommandlet()) != nullptr;
	}
	if (Kind.Equals(TEXT("MaterialFunction"), ESearchCase::IgnoreCase))
	{
		return ImportMaterialFunctionFromJson((*FilesObj)->GetStringField(TEXT("MaterialFunctionJson")), /*bForceRebuild=*/IsRunningCommandlet()) != nullptr;
	}
	if (Kind.Equals(TEXT("StaticMesh"), ESearchCase::IgnoreCase))
	{
		return ImportStaticMeshFromJson((*FilesObj)->GetStringField(TEXT("MeshJson"))) != nullptr;
	}
	if (Kind.Equals(TEXT("SkeletalMesh"), ESearchCase::IgnoreCase))
	{
		return ImportSkeletalMeshFromJson((*FilesObj)->GetStringField(TEXT("MeshJson"))) != nullptr;
	}
	if (Kind.Equals(TEXT("CurveLinearColorAtlas"), ESearchCase::IgnoreCase))
	{
		return ImportCurveAtlasFromJson((*FilesObj)->GetStringField(TEXT("CurveAtlasJson"))) != nullptr;
	}
	if (Kind.Contains(TEXT("RenderTarget"), ESearchCase::IgnoreCase))
	{
		return ImportRenderTargetFromJson((*FilesObj)->GetStringField(TEXT("RenderTargetJson"))) != nullptr;
	}
	if (Kind.Equals(TEXT("CurveLinearColor"), ESearchCase::IgnoreCase) ||
		Kind.Equals(TEXT("CurveFloat"), ESearchCase::IgnoreCase) ||
		Kind.Equals(TEXT("CurveVector"), ESearchCase::IgnoreCase))
	{
		return ImportCurveFromJson((*FilesObj)->GetStringField(TEXT("CurveJson"))) != nullptr;
	}
	if (Kind.Equals(TEXT("NiagaraParameterCollection"), ESearchCase::IgnoreCase))
	{
		return ImportNiagaraParameterCollectionFromJson((*FilesObj)->GetStringField(TEXT("NpcJson"))) != nullptr;
	}
	if (Kind.Equals(TEXT("NiagaraParameterCollectionInstance"), ESearchCase::IgnoreCase))
	{
		return ImportNiagaraParameterCollectionInstanceFromJson((*FilesObj)->GetStringField(TEXT("NpcInstanceJson"))) != nullptr;
	}
	if (Kind.Equals(TEXT("Niagara"), ESearchCase::IgnoreCase))
	{
		return ImportNiagaraFromJson((*FilesObj)->GetStringField(TEXT("NiagaraJson")));
	}
	if (Kind.Equals(TEXT("World"), ESearchCase::IgnoreCase))
	{
		return ImportWorldFromJson((*FilesObj)->GetStringField(TEXT("WorldJson")));
	}

	if (Kind.Equals(TEXT("LevelSequence"), ESearchCase::IgnoreCase))
	{
		return ImportLevelSequenceFromJson((*FilesObj)->GetStringField(TEXT("SequenceJson"))) != nullptr;
	}
	if (Kind.Equals(TEXT("Blueprint"), ESearchCase::IgnoreCase))
	{
		return ImportBlueprintFromJson((*FilesObj)->GetStringField(TEXT("BlueprintJson"))) != nullptr;
	}
	if (Kind.Equals(TEXT("Widget"), ESearchCase::IgnoreCase))
	{
		return ImportWidgetFromJson((*FilesObj)->GetStringField(TEXT("WidgetJson"))) != nullptr;
	}
	if (Kind.Equals(TEXT("Font"), ESearchCase::IgnoreCase))
	{
		return ImportFontFromJson((*FilesObj)->GetStringField(TEXT("FontJson"))) != nullptr;
	}
	if (Kind.Equals(TEXT("FontFace"), ESearchCase::IgnoreCase))
	{
		return ImportFontFaceFromJson((*FilesObj)->GetStringField(TEXT("FontFaceJson"))) != nullptr;
	}
	if (Kind.Equals(TEXT("Sound"), ESearchCase::IgnoreCase))
	{
		return ImportSoundFromJson((*FilesObj)->GetStringField(TEXT("SoundJson"))) != nullptr;
	}
	if (Kind.Equals(TEXT("Texture"), ESearchCase::IgnoreCase) ||
		Kind.Equals(TEXT("TextureCube"), ESearchCase::IgnoreCase) ||
		Kind.Equals(TEXT("VolumeTexture"), ESearchCase::IgnoreCase))
	{
		return ImportTextureFromJson((*FilesObj)->GetStringField(TEXT("TextureJson"))) != nullptr;
	}
	if (Kind.Equals(TEXT("TextureData"), ESearchCase::IgnoreCase))
	{
		const FString TdPath = (*FilesObj)->GetStringField(TEXT("TextureDataJson"));
		TSharedPtr<FJsonObject> TdObj = LoadJsonObjectFromFile(TdPath);
		if (!TdObj.IsValid()) return false;
		bool bImportedAny = false;
		FString PathVal;
		if (TdObj->TryGetStringField(TEXT("DiffuseJson"), PathVal) && !PathVal.IsEmpty())
			bImportedAny |= ImportTextureFromJson(PathVal) != nullptr;
		if (TdObj->TryGetStringField(TEXT("NormalJson"), PathVal) && !PathVal.IsEmpty())
			bImportedAny |= ImportTextureFromJson(PathVal) != nullptr;
		if (TdObj->TryGetStringField(TEXT("SpecularJson"), PathVal) && !PathVal.IsEmpty())
			bImportedAny |= ImportTextureFromJson(PathVal) != nullptr;
		if (TdObj->TryGetStringField(TEXT("OverrideMaterialJson"), PathVal) && !PathVal.IsEmpty())
			bImportedAny |= ImportMaterialFromJson(PathVal) != nullptr;
		return bImportedAny;
	}

	UE_LOG(LogUExplorerImporter, Warning, TEXT("Unhandled AssetKind in manifest: %s"), *Kind);
	return false;
}

namespace
{
	// Per-import cache (active during World / mesh / Niagara / bulk calls) to avoid re-reading and
	// re-importing the same multi-MB material.json, static mesh, texture, or Niagara files repeatedly.
	TMap<FString, TWeakObjectPtr<UMaterialInterface>>* GActiveMaterialImportCache = nullptr;
	TMap<FString, TWeakObjectPtr<UStaticMesh>>* GActiveStaticMeshImportCache = nullptr;
	TMap<FString, TWeakObjectPtr<USkeletalMesh>>* GActiveSkeletalMeshImportCache = nullptr;
	TMap<FString, TWeakObjectPtr<UTexture2D>>* GActiveTextureImportCache = nullptr;
	TMap<FString, TWeakObjectPtr<UCurveBase>>* GActiveCurveImportCache = nullptr;
	TMap<FString, TWeakObjectPtr<UCurveLinearColorAtlas>>* GActiveCurveAtlasImportCache = nullptr;
	TMap<FString, TWeakObjectPtr<UTexture>>* GActiveRenderTargetImportCache = nullptr;
	TSet<FString>* GActiveNiagaraImportCache = nullptr;
	bool GbInBatchImport = false;

	struct FScopedMaterialImportCache
	{
		TMap<FString, TWeakObjectPtr<UMaterialInterface>> Map;
		TMap<FString, TWeakObjectPtr<UStaticMesh>> MeshMap;
		TMap<FString, TWeakObjectPtr<USkeletalMesh>> SkelMeshMap;
		TMap<FString, TWeakObjectPtr<UTexture2D>> TexMap;
		TMap<FString, TWeakObjectPtr<UCurveBase>> CurveMap;
		TMap<FString, TWeakObjectPtr<UCurveLinearColorAtlas>> CurveAtlasMap;
		TMap<FString, TWeakObjectPtr<UTexture>> RtMap;
		TSet<FString> NiagaraSet;
		TMap<FString, TWeakObjectPtr<UMaterialInterface>>* Prev = nullptr;
		TMap<FString, TWeakObjectPtr<UStaticMesh>>* PrevMesh = nullptr;
		TMap<FString, TWeakObjectPtr<USkeletalMesh>>* PrevSkelMesh = nullptr;
		TMap<FString, TWeakObjectPtr<UTexture2D>>* PrevTex = nullptr;
		TMap<FString, TWeakObjectPtr<UCurveBase>>* PrevCurve = nullptr;
		TMap<FString, TWeakObjectPtr<UCurveLinearColorAtlas>>* PrevCurveAtlas = nullptr;
		TMap<FString, TWeakObjectPtr<UTexture>>* PrevRt = nullptr;
		TSet<FString>* PrevNiagara = nullptr;
		bool bPrevBatch = false;
		explicit FScopedMaterialImportCache(bool bSetBatch = true)
		{
			if (!GActiveMaterialImportCache) { Prev = GActiveMaterialImportCache; GActiveMaterialImportCache = &Map; }
			if (!GActiveStaticMeshImportCache) { PrevMesh = GActiveStaticMeshImportCache; GActiveStaticMeshImportCache = &MeshMap; }
			if (!GActiveSkeletalMeshImportCache) { PrevSkelMesh = GActiveSkeletalMeshImportCache; GActiveSkeletalMeshImportCache = &SkelMeshMap; }
			if (!GActiveTextureImportCache) { PrevTex = GActiveTextureImportCache; GActiveTextureImportCache = &TexMap; }
			if (!GActiveCurveImportCache) { PrevCurve = GActiveCurveImportCache; GActiveCurveImportCache = &CurveMap; }
			if (!GActiveCurveAtlasImportCache) { PrevCurveAtlas = GActiveCurveAtlasImportCache; GActiveCurveAtlasImportCache = &CurveAtlasMap; }
			if (!GActiveRenderTargetImportCache) { PrevRt = GActiveRenderTargetImportCache; GActiveRenderTargetImportCache = &RtMap; }
			if (!GActiveNiagaraImportCache) { PrevNiagara = GActiveNiagaraImportCache; GActiveNiagaraImportCache = &NiagaraSet; }
			bPrevBatch = GbInBatchImport;
			if (bSetBatch) GbInBatchImport = true;
		}
		~FScopedMaterialImportCache()
		{
			if (GActiveMaterialImportCache == &Map) GActiveMaterialImportCache = Prev;
			if (GActiveStaticMeshImportCache == &MeshMap) GActiveStaticMeshImportCache = PrevMesh;
			if (GActiveSkeletalMeshImportCache == &SkelMeshMap) GActiveSkeletalMeshImportCache = PrevSkelMesh;
			if (GActiveTextureImportCache == &TexMap) GActiveTextureImportCache = PrevTex;
			if (GActiveCurveImportCache == &CurveMap) GActiveCurveImportCache = PrevCurve;
			if (GActiveCurveAtlasImportCache == &CurveAtlasMap) GActiveCurveAtlasImportCache = PrevCurveAtlas;
			if (GActiveRenderTargetImportCache == &RtMap) GActiveRenderTargetImportCache = PrevRt;
			if (GActiveNiagaraImportCache == &NiagaraSet) GActiveNiagaraImportCache = PrevNiagara;
			GbInBatchImport = bPrevBatch;
		}
	};
}

UTexture2D* FUExplorerAssetImporter::ImportTexturePng(const FString& PngFilePath, const FString& DestFolder, bool bIsNormalMap, bool bIsMask, bool bDeferPostEditChange, bool* OutWasNewlyImported)
{
	if (OutWasNewlyImported)
	{
		*OutWasNewlyImported = false;
	}
	if (!FPaths::FileExists(PngFilePath))
	{
		return nullptr;
	}

	const FString AssetName = SanitizeAssetName(FPaths::GetBaseFilename(PngFilePath));
	const FString FullAssetPath = FString::Printf(TEXT("%s/%s.%s"), *DestFolder, *AssetName, *AssetName);
	if (GActiveTextureImportCache)
	{
		if (const TWeakObjectPtr<UTexture2D>* CachedTex = GActiveTextureImportCache->Find(FullAssetPath))
		{
			if (CachedTex->IsValid())
				return CachedTex->Get();
		}
	}
	if (UTexture2D* Existing = LoadObject<UTexture2D>(nullptr, *FullAssetPath))
	{
		if (GActiveTextureImportCache)
			GActiveTextureImportCache->Add(FullAssetPath, Existing);
		return Existing;
	}

	IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
	UAutomatedAssetImportData* ImportData = NewObject<UAutomatedAssetImportData>();
	ImportData->bReplaceExisting = true;
	ImportData->DestinationPath = DestFolder;
	ImportData->Filenames.Add(PngFilePath);

	FScopedDisableInterchangeBrowserSync ScopeDisableBrowserSync;
	TArray<UObject*> Imported = AssetTools.ImportAssetsAutomated(ImportData);
	for (UObject* Obj : Imported)
	{
		if (UTexture2D* Tex = Cast<UTexture2D>(Obj))
		{
			if (OutWasNewlyImported)
			{
				*OutWasNewlyImported = true;
			}
			if (bIsNormalMap)
			{
				Tex->CompressionSettings = TC_Normalmap;
				Tex->SRGB = false;
			}
			else if (bIsMask)
			{
				Tex->CompressionSettings = TC_Masks;
				Tex->SRGB = false;
			}
			if (!bDeferPostEditChange)
			{
				Tex->PostEditChange();
			}
			if (GActiveTextureImportCache)
				GActiveTextureImportCache->Add(FullAssetPath, Tex);
			return Tex;
		}
	}
	return nullptr;
}

UTexture* FUExplorerAssetImporter::ImportTextureFromJson(const FString& TextureJsonPath)
{
	TSharedPtr<FJsonObject> Root = LoadJsonObjectFromFile(TextureJsonPath);
	if (!Root.IsValid()) return nullptr;

	const FString TexName       = SanitizeAssetName(Root->GetStringField(TEXT("TextureName")));
	const FString PackagePath   = Root->GetStringField(TEXT("PackagePath"));
	const FString ImageFile     = Root->GetStringField(TEXT("ImageFile"));
	const FString CompStr       = Root->GetStringField(TEXT("CompressionSettings"));
	FString RawSlicesFile, RawFormat;
	Root->TryGetStringField(TEXT("RawSlicesFile"), RawSlicesFile);
	Root->TryGetStringField(TEXT("RawFormat"), RawFormat);
	bool bSRGB = true;
	Root->TryGetBoolField(TEXT("SRGB"), bSRGB);
	bool bIsCube = false;
	Root->TryGetBoolField(TEXT("IsCube"), bIsCube);
	bool bIsVolume = false;
	Root->TryGetBoolField(TEXT("IsVolume"), bIsVolume);
	bool bIsVirtual = false;
	Root->TryGetBoolField(TEXT("IsVirtualTexture"), bIsVirtual);
	bool bIsHDR = false;
	Root->TryGetBoolField(TEXT("IsHDR"), bIsHDR);
	int32 SizeX = 0, SizeY = 0, SizeZ = 1, NumSlices = 1;
	Root->TryGetNumberField(TEXT("SizeX"), SizeX);
	Root->TryGetNumberField(TEXT("SizeY"), SizeY);
	Root->TryGetNumberField(TEXT("SizeZ"), SizeZ);
	Root->TryGetNumberField(TEXT("NumSlices"), NumSlices);

	const bool bHasRaw = !RawSlicesFile.IsEmpty() && FPaths::FileExists(RawSlicesFile);
	const bool bHasImg = !ImageFile.IsEmpty() && FPaths::FileExists(ImageFile);
	if (!bHasRaw && !bHasImg)
	{
		return nullptr;
	}

	const FString DestFolder = PackagePathToDestFolder(PackagePath, TEXT("/Game/UExplorer/Textures"));
	const FString PackageName = FString::Printf(TEXT("%s/%s"), *DestFolder, *TexName);
	const FString FullPath = FString::Printf(TEXT("%s.%s"), *PackageName, *TexName);

	const bool bWantCube = bIsCube;
	const bool bWantVolume = !bWantCube && bIsVolume && SizeZ > 1;
	if (UTexture* Existing = LoadObject<UTexture>(nullptr, *FullPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		const bool bMatchesClass = bWantCube ? Existing->IsA<UTextureCube>()
			: (bWantVolume ? Existing->IsA<UVolumeTexture>() : Existing->IsA<UTexture2D>());
		if (bMatchesClass)
		{
			return Existing;
		}
		// Previously imported as the wrong texture class (e.g. Texture2D instead of TextureCube): rename aside so we can replace it
		Existing->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
	}

	const bool bIsNormal = CompStr.Contains(TEXT("Normalmap")) || TexName.Contains(TEXT("Normal")) || TexName.EndsWith(TEXT("_N"));
	const bool bIsMask   = !bIsNormal && (CompStr.Contains(TEXT("Masks")) || TexName.Contains(TEXT("_S")) || TexName.Contains(TEXT("Mask")) || TexName.Contains(TEXT("ORM")));

	auto ApplyCommonSettings = [&](UTexture* T)
	{
		if (bIsNormal) T->CompressionSettings = TC_Normalmap;
		else if (bIsMask) T->CompressionSettings = TC_Masks;
		else if (CompStr.Contains(TEXT("Grayscale"))) T->CompressionSettings = TC_Grayscale;
		else if (CompStr.Contains(TEXT("Alpha"))) T->CompressionSettings = TC_Alpha;
		else if (CompStr.Contains(TEXT("VectorDisplacementmap"))) T->CompressionSettings = TC_VectorDisplacementmap;
		else if (CompStr.Contains(TEXT("Displacementmap"))) T->CompressionSettings = TC_Displacementmap;
		else if (CompStr.Contains(TEXT("HDR_Compressed")) || CompStr.Contains(TEXT("HDRCompressed"))) T->CompressionSettings = TC_HDR_Compressed;
		else if (CompStr.Contains(TEXT("HDR")) || bIsHDR) T->CompressionSettings = TC_HDR;
		else if (CompStr.Contains(TEXT("BC7"))) T->CompressionSettings = TC_BC7;
		else if (CompStr.Contains(TEXT("Default"))) T->CompressionSettings = TC_Default;

		T->SRGB = (bIsNormal || bIsMask || bIsHDR || RawFormat.Equals(TEXT("RGBA16F"), ESearchCase::IgnoreCase)) ? false : bSRGB;
		FString FilterStr;
		if (Root->TryGetStringField(TEXT("Filter"), FilterStr) && !FilterStr.IsEmpty())
		{
			if (FilterStr.Contains(TEXT("Nearest"))) T->Filter = TF_Nearest;
			else if (FilterStr.Contains(TEXT("Bilinear"))) T->Filter = TF_Bilinear;
			else if (FilterStr.Contains(TEXT("Trilinear"))) T->Filter = TF_Trilinear;
		}
		if (bIsVirtual && !bWantCube && !bWantVolume)
		{
			T->VirtualTextureStreaming = true;
		}
	};

	auto ParseAddress = [](const FString& S) -> TextureAddress
	{
		if (S.Contains(TEXT("Clamp"))) return TA_Clamp;
		if (S.Contains(TEXT("Mirror"))) return TA_Mirror;
		return TA_Wrap;
	};

	auto LoadSlicePixels = [&](TArray<uint8>& OutBytes, int32& OutW, int32& OutH, int32& OutSlices, ETextureSourceFormat& OutFmt) -> bool
	{
		if (bHasRaw && FFileHelper::LoadFileToArray(OutBytes, *RawSlicesFile) && OutBytes.Num() > 0)
		{
			OutSlices = FMath::Max(1, bWantCube ? 6 : (bWantVolume ? SizeZ : NumSlices));
			OutW = SizeX;
			OutH = SizeY;
			if (RawFormat.Equals(TEXT("RGBA16F"), ESearchCase::IgnoreCase) && OutBytes.Num() >= OutW * OutH * OutSlices * 8)
			{
				OutFmt = TSF_RGBA16F;
				return true;
			}
			if (RawFormat.Equals(TEXT("BGRA8"), ESearchCase::IgnoreCase) && OutBytes.Num() >= OutW * OutH * OutSlices * 4)
			{
				OutFmt = TSF_BGRA8;
				return true;
			}
			OutBytes.Reset();
		}
		if (bHasImg)
		{
			TArray<uint8> Compressed;
			if (!FFileHelper::LoadFileToArray(Compressed, *ImageFile)) return false;
			IImageWrapperModule& ImgMod = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
			TSharedPtr<IImageWrapper> Wrapper = ImgMod.CreateImageWrapper(EImageFormat::PNG);
			if (!Wrapper.IsValid() || !Wrapper->SetCompressed(Compressed.GetData(), Compressed.Num())) return false;
			TArray<uint8> Raw;
			if (!Wrapper->GetRaw(ERGBFormat::BGRA, 8, Raw)) return false;
			const int32 ImgW = Wrapper->GetWidth();
			const int32 ImgH = Wrapper->GetHeight();
			OutSlices = FMath::Max(1, bWantCube ? 6 : (bWantVolume ? SizeZ : 1));
			if (ImgW <= 0 || ImgH < OutSlices) return false;
			OutW = ImgW;
			OutH = ImgH / OutSlices;
			if (Raw.Num() < OutW * OutH * OutSlices * 4) return false;
			OutBytes = MoveTemp(Raw);
			OutFmt = TSF_BGRA8;
			return true;
		}
		return false;
	};

	if (bWantCube)
	{
		TArray<uint8> Pixels;
		int32 FaceW = 0, FaceH = 0, Slices = 6;
		ETextureSourceFormat SrcFmt = TSF_BGRA8;
		if (!LoadSlicePixels(Pixels, FaceW, FaceH, Slices, SrcFmt) || FaceW <= 0 || FaceH <= 0)
			return nullptr;

		UPackage* Pkg = CreatePackage(*PackageName);
		Pkg->FullyLoad();
		UTextureCube* Cube = NewObject<UTextureCube>(Pkg, *TexName, RF_Public | RF_Standalone | RF_Transactional);
		Cube->PreEditChange(nullptr);
		Cube->Source.Init(FaceW, FaceH, 6, 1, SrcFmt, Pixels.GetData());
		Cube->MipGenSettings = TMGS_FromTextureGroup;
		if (SrcFmt == TSF_RGBA16F && CompStr.IsEmpty())
		{
			Cube->CompressionSettings = TC_HDR;
		}
		ApplyCommonSettings(Cube);
		Cube->UpdateResource();
		Cube->PostEditChange();
		FAssetRegistryModule::AssetCreated(Cube);
		Cube->MarkPackageDirty();
		UEditorLoadingAndSavingUtils::SavePackages({ Pkg }, false);
		UE_LOG(LogUExplorerImporter, Log, TEXT("Imported UTextureCube '%s' (%dx%dx6, fmt=%d)"), *Cube->GetPathName(), FaceW, FaceH, static_cast<int32>(SrcFmt));
		return Cube;
	}

	if (bWantVolume)
	{
		TArray<uint8> Pixels;
		int32 VolW = 0, VolH = 0, VolZ = SizeZ;
		ETextureSourceFormat SrcFmt = TSF_BGRA8;
		if (!LoadSlicePixels(Pixels, VolW, VolH, VolZ, SrcFmt) || VolW <= 0 || VolH <= 0 || VolZ <= 0)
			return nullptr;

		UPackage* Pkg = CreatePackage(*PackageName);
		Pkg->FullyLoad();
		UVolumeTexture* Vol = NewObject<UVolumeTexture>(Pkg, *TexName, RF_Public | RF_Standalone | RF_Transactional);
		Vol->PreEditChange(nullptr);
		Vol->Source.Init(VolW, VolH, VolZ, 1, SrcFmt, Pixels.GetData());
		Vol->MipGenSettings = TMGS_NoMipmaps;
		ApplyCommonSettings(Vol);
		FString AddrZStr;
		if (Root->TryGetStringField(TEXT("AddressZ"), AddrZStr) && !AddrZStr.IsEmpty())
			Vol->AddressMode = ParseAddress(AddrZStr);
		Vol->UpdateResource();
		Vol->PostEditChange();
		FAssetRegistryModule::AssetCreated(Vol);
		Vol->MarkPackageDirty();
		UEditorLoadingAndSavingUtils::SavePackages({ Pkg }, false);
		UE_LOG(LogUExplorerImporter, Log, TEXT("Imported UVolumeTexture '%s' (%dx%dx%d, fmt=%d)"), *Vol->GetPathName(), VolW, VolH, VolZ, static_cast<int32>(SrcFmt));
		return Vol;
	}

	if (bHasRaw && RawFormat.Equals(TEXT("RGBA16F"), ESearchCase::IgnoreCase))
	{
		TArray<uint8> Pixels;
		int32 W = 0, H = 0, Slices = 1;
		ETextureSourceFormat SrcFmt = TSF_RGBA16F;
		if (LoadSlicePixels(Pixels, W, H, Slices, SrcFmt) && W > 0 && H > 0)
		{
			UPackage* Pkg = CreatePackage(*PackageName);
			Pkg->FullyLoad();
			UTexture2D* HdrTex = NewObject<UTexture2D>(Pkg, *TexName, RF_Public | RF_Standalone | RF_Transactional);
			HdrTex->PreEditChange(nullptr);
			HdrTex->Source.Init(W, H, 1, 1, TSF_RGBA16F, Pixels.GetData());
			HdrTex->CompressionSettings = TC_HDR;
			ApplyCommonSettings(HdrTex);
			FString AddrXStr, AddrYStr;
			if (Root->TryGetStringField(TEXT("AddressX"), AddrXStr) && !AddrXStr.IsEmpty()) HdrTex->AddressX = ParseAddress(AddrXStr);
			if (Root->TryGetStringField(TEXT("AddressY"), AddrYStr) && !AddrYStr.IsEmpty()) HdrTex->AddressY = ParseAddress(AddrYStr);
			HdrTex->UpdateResource();
			HdrTex->PostEditChange();
			FAssetRegistryModule::AssetCreated(HdrTex);
			HdrTex->MarkPackageDirty();
			UEditorLoadingAndSavingUtils::SavePackages({ Pkg }, false);
			return HdrTex;
		}
	}

	UTexture2D* Tex = ImportTexturePng(ImageFile, DestFolder, bIsNormal, bIsMask);
	if (!Tex) return nullptr;

	ApplyCommonSettings(Tex);
	FString AddrXStr, AddrYStr;
	if (Root->TryGetStringField(TEXT("AddressX"), AddrXStr) && !AddrXStr.IsEmpty())
		Tex->AddressX = ParseAddress(AddrXStr);
	if (Root->TryGetStringField(TEXT("AddressY"), AddrYStr) && !AddrYStr.IsEmpty())
		Tex->AddressY = ParseAddress(AddrYStr);
	Tex->PostEditChange();
	Tex->MarkPackageDirty();
	UEditorLoadingAndSavingUtils::SavePackages({ Tex->GetOutermost() }, false);
	return Tex;
}

UMaterialFunction* FUExplorerAssetImporter::ImportMaterialFunctionFromJson(const FString& MaterialFunctionJsonPath, bool bForceRebuild)
{
	TSharedPtr<FJsonObject> MfObj = LoadJsonObjectFromFile(MaterialFunctionJsonPath);
	if (!MfObj.IsValid())
	{
		return nullptr;
	}

	const FString RawName = MfObj->GetStringField(TEXT("Name"));
	const FString AssetName = SanitizeAssetName(RawName);
	FString PakPkgPath;
	MfObj->TryGetStringField(TEXT("PackagePath"), PakPkgPath);
	const FString DestFolder = PackagePathToDestFolder(PakPkgPath, TEXT("/Game/UExplorer/MaterialFunctions"));
	const FString FullPath = FString::Printf(TEXT("%s/%s.%s"), *DestFolder, *AssetName, *AssetName);

	UMaterialFunction* MF = LoadObject<UMaterialFunction>(nullptr, *FullPath);
	if (MF && !bForceRebuild)
	{
		return MF;
	}

	if (!MF)
	{
		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
		UMaterialFunctionFactoryNew* Factory = NewObject<UMaterialFunctionFactoryNew>();
		MF = Cast<UMaterialFunction>(AssetTools.CreateAsset(AssetName, DestFolder, UMaterialFunction::StaticClass(), Factory));
	}
	if (!MF)
	{
		UE_LOG(LogUExplorerImporter, Warning, TEXT("Failed to create UMaterialFunction '%s' in '%s'"), *AssetName, *DestFolder);
		return nullptr;
	}

	FString Desc;
	if (MfObj->TryGetStringField(TEXT("Description"), Desc) && !Desc.IsEmpty())
	{
		MF->Description = Desc;
	}
	bool bExpose = false;
	if (MfObj->TryGetBoolField(TEXT("ExposeToLibrary"), bExpose))
	{
		MF->bExposeToLibrary = bExpose;
	}

	FString SnippetAsm;
	MfObj->TryGetStringField(TEXT("PinpointedDxbcAsm"), SnippetAsm);

	TMap<FString, UTexture2D*> EmptyTextures;
	FUExplorerShaderTranslator::TranslateMaterialFunctionShader(MF, SnippetAsm, MfObj, EmptyTextures);

	MF->UpdateDependentFunctionCandidates();
	MF->PostEditChange();
	MF->MarkPackageDirty();
	if (!GbInBatchImport)
	{
		UEditorLoadingAndSavingUtils::SavePackages({ MF->GetOutermost() }, false);
	}

	UE_LOG(LogUExplorerImporter, Log, TEXT("Imported UMaterialFunction '%s' -> %s (%d expressions)"),
		*AssetName, *FullPath, MF->GetExpressions().Num());
	return MF;
}

static TMap<FString, FString> GBuiltSwitchTreeSigs;
static FString GActiveSwitchIndexOverride;

static FString ComputeSwitchIndexSignature(const TSharedPtr<FJsonObject>& IdxObj)
{
	if (!IdxObj.IsValid()) return FString();
	const TArray<TSharedPtr<FJsonValue>>* Vars = nullptr;
	if (!IdxObj->TryGetArrayField(TEXT("Variants"), Vars) || !Vars) return FString();
	TArray<FString> Keys;
	for (const TSharedPtr<FJsonValue>& V : *Vars)
	{
		if (const TSharedPtr<FJsonObject> VO = V.IsValid() ? V->AsObject() : nullptr)
		{
			FString PK, Nm;
			VO->TryGetStringField(TEXT("PermKey"), PK);
			VO->TryGetStringField(TEXT("Name"), Nm);
			Keys.Add(PK + TEXT(":") + Nm);
		}
	}
	Keys.Sort();
	return FString::Join(Keys, TEXT("|"));
}

UMaterialInterface* FUExplorerAssetImporter::ImportMaterialFromJson(const FString& MaterialJsonPath, bool bForceRebuild)
{
	if (!bForceRebuild && GActiveMaterialImportCache)
	{
		if (const TWeakObjectPtr<UMaterialInterface>* Cached = GActiveMaterialImportCache->Find(MaterialJsonPath))
		{
			if (Cached->IsValid())
			{
				return Cached->Get();
			}
		}
	}

	TSharedPtr<FJsonObject> MatObj = LoadJsonObjectFromFile(MaterialJsonPath);
	if (!MatObj.IsValid())
	{
		return nullptr;
	}

	const FString RawName = MatObj->GetStringField(TEXT("Name"));
	FString AssetName = SanitizeAssetName(RawName);
	// Strip legacy "Material_" prefix / "__Perm_<hex>" suffix only if an old export slips through.
	if (RawName.StartsWith(TEXT("Material_"), ESearchCase::CaseSensitive) && RawName.Contains(TEXT("__Perm_")))
	{
		AssetName = AssetName.RightChop(9);
	}
	bool bIsMid = false;
	MatObj->TryGetBoolField(TEXT("IsMaterialInstanceDynamic"), bIsMid);
	if (bIsMid && AssetName.Equals(TEXT("MaterialInstanceDynamic"), ESearchCase::IgnoreCase))
	{
		FString ParentName;
		if (MatObj->TryGetStringField(TEXT("ParentName"), ParentName) && !ParentName.IsEmpty())
		{
			AssetName = SanitizeAssetName(ParentName) + TEXT("_Dyn");
		}
	}
	FString MatPkgPath;
	MatObj->TryGetStringField(TEXT("PackagePath"), MatPkgPath);
	const FString DestFolder = PackagePathToDestFolder(MatPkgPath, TEXT("/Game/UExplorer/Materials"));
	const FString FallbackTexDestFolder = TEXT("/Game/UExplorer/Textures");
	const FString FullPath = FString::Printf(TEXT("%s/%s.%s"), *DestFolder, *AssetName, *AssetName);

	if (!bForceRebuild && GActiveMaterialImportCache)
	{
		if (const TWeakObjectPtr<UMaterialInterface>* Cached = GActiveMaterialImportCache->Find(FullPath))
		{
			if (Cached->IsValid())
			{
				GActiveMaterialImportCache->Add(MaterialJsonPath, Cached->Get());
				return Cached->Get();
			}
		}
	}

	UMaterialInterface* Existing = LoadObject<UMaterialInterface>(nullptr, *FullPath);
	if (Existing && !bForceRebuild)
	{
		if (GActiveMaterialImportCache)
		{
			GActiveMaterialImportCache->Add(MaterialJsonPath, Existing);
			GActiveMaterialImportCache->Add(FullPath, Existing);
		}
		return Existing;
	}

	// 1. Import all referenced textures (typed TextureCube / VolumeTexture / CurveLinearColorAtlas when metadata provides JSON)
	TMap<FString, UTexture2D*> ImportedTextures;
	TMap<FString, UTexture*> ImportedAnyTextures;
	const TSharedPtr<FJsonObject>* TexPathsObj = nullptr;
	MatObj->TryGetObjectField(TEXT("TexturePaths"), TexPathsObj);
	const TSharedPtr<FJsonObject>* TexMetaRoot = nullptr;
	MatObj->TryGetObjectField(TEXT("TextureMetadata"), TexMetaRoot);

	auto ParseAddrMode = [](const FString& S, TextureAddress Fallback) -> TextureAddress
	{
		if (S.Contains(TEXT("Clamp"))) return TA_Clamp;
		if (S.Contains(TEXT("Mirror"))) return TA_Mirror;
		if (S.Contains(TEXT("Wrap"))) return TA_Wrap;
		return Fallback;
	};
	auto ParseCompMode = [](const FString& S, bool bNormal, bool bMask) -> TextureCompressionSettings
	{
		if (bNormal || S.Contains(TEXT("Normalmap"))) return TC_Normalmap;
		if (S.Contains(TEXT("Masks"))) return TC_Masks;
		if (S.Contains(TEXT("Grayscale"))) return TC_Grayscale;
		if (S.Contains(TEXT("Alpha"))) return TC_Alpha;
		if (S.Contains(TEXT("VectorDisplacementmap"))) return TC_VectorDisplacementmap;
		if (S.Contains(TEXT("Displacementmap"))) return TC_Displacementmap;
		if (S.Contains(TEXT("HDR_Compressed")) || S.Contains(TEXT("HDRCompressed"))) return TC_HDR_Compressed;
		if (S.Contains(TEXT("HDR"))) return TC_HDR;
		if (S.Contains(TEXT("BC7"))) return TC_BC7;
		if (S.Contains(TEXT("Default"))) return TC_Default;
		return bMask ? TC_Masks : TC_Default;
	};
	auto ParseFilterMode = [](const FString& S, TextureFilter Fallback) -> TextureFilter
	{
		if (S.Contains(TEXT("Nearest"))) return TF_Nearest;
		if (S.Contains(TEXT("Bilinear"))) return TF_Bilinear;
		if (S.Contains(TEXT("Trilinear"))) return TF_Trilinear;
		if (S.Contains(TEXT("Default"))) return TF_Default;
		return Fallback;
	};

	auto ImportTextureWithMeta = [&](const FString& TexName, const FString& PngPath, const TSharedPtr<FJsonObject>* PathsObjPtr, const TSharedPtr<FJsonObject>* MetaRootPtr)
	{
		FString TexPkgPath;
		if (PathsObjPtr && (*PathsObjPtr).IsValid())
		{
			(*PathsObjPtr)->TryGetStringField(TexName, TexPkgPath);
		}
		const FString TexDestFolder = PackagePathToDestFolder(TexPkgPath, FallbackTexDestFolder);

		TSharedPtr<FJsonObject> MetaObj;
		if (MetaRootPtr && (*MetaRootPtr).IsValid())
		{
			const TSharedPtr<FJsonObject>* FoundMeta = nullptr;
			if ((*MetaRootPtr)->TryGetObjectField(TexName, FoundMeta) && FoundMeta)
			{
				MetaObj = *FoundMeta;
			}
		}

		bool bIsNormal = false;
		bool bIsMask = false;
		FString CompStr;
		if (MetaObj.IsValid())
		{
			MetaObj->TryGetStringField(TEXT("CompressionSettings"), CompStr);
			MetaObj->TryGetBoolField(TEXT("IsNormalMap"), bIsNormal);
			bIsNormal = bIsNormal || CompStr.Contains(TEXT("Normalmap"));
			bIsMask = !bIsNormal && CompStr.Contains(TEXT("Masks"));
		}
		else
		{
			bIsNormal = TexName.Contains(TEXT("Normal")) || TexName.EndsWith(TEXT("_N"));
			bIsMask = !bIsNormal && (TexName.EndsWith(TEXT("_S")) || TexName.Contains(TEXT("Metallic")) || TexName.Contains(TEXT("Mask")) || TexName.Contains(TEXT("ARM")) || TexName.Contains(TEXT("ORM")));
		}

		FString TypedJsonPath;
		bool bMetaIsCube = false, bMetaIsVolume = false, bMetaIsAtlas = false, bMetaIsRenderTarget = false;
		if (MetaObj.IsValid())
		{
			MetaObj->TryGetStringField(TEXT("TextureJsonPath"), TypedJsonPath);
			MetaObj->TryGetBoolField(TEXT("IsCube"), bMetaIsCube);
			MetaObj->TryGetBoolField(TEXT("IsVolume"), bMetaIsVolume);
			MetaObj->TryGetBoolField(TEXT("IsCurveAtlas"), bMetaIsAtlas);
			MetaObj->TryGetBoolField(TEXT("IsRenderTarget"), bMetaIsRenderTarget);
		}
		if (!TypedJsonPath.IsEmpty() && FPaths::FileExists(TypedJsonPath))
		{
			UTexture* TypedTex = bMetaIsRenderTarget
				? ImportRenderTargetFromJson(TypedJsonPath)
				: (bMetaIsAtlas
					? static_cast<UTexture*>(ImportCurveAtlasFromJson(TypedJsonPath))
					: ImportTextureFromJson(TypedJsonPath));
			if (TypedTex)
			{
				ImportedAnyTextures.Add(TexName, TypedTex);
				if (UTexture2D* As2D = Cast<UTexture2D>(TypedTex))
					ImportedTextures.Add(TexName, As2D);
				return;
			}
		}

		bool bWasNewlyImported = false;
		if (UTexture2D* Tex = ImportTexturePng(PngPath, TexDestFolder, bIsNormal, bIsMask, /*bDeferPostEditChange=*/MetaObj.IsValid(), &bWasNewlyImported))
		{
			if (MetaObj.IsValid())
			{
				bool bChanged = false;
				const TextureCompressionSettings WantComp = ParseCompMode(CompStr, bIsNormal, bIsMask);
				if (Tex->CompressionSettings != WantComp)
				{
					Tex->CompressionSettings = WantComp;
					bChanged = true;
				}
				bool bMetaSrgb = Tex->SRGB;
				if (MetaObj->TryGetBoolField(TEXT("SRGB"), bMetaSrgb))
				{
					const bool bWantSrgb = bIsNormal ? false : bMetaSrgb;
					if (Tex->SRGB != bWantSrgb)
					{
						Tex->SRGB = bWantSrgb;
						bChanged = true;
					}
				}
				FString AddrXStr, AddrYStr, FilterStr;
				if (MetaObj->TryGetStringField(TEXT("AddressX"), AddrXStr) && !AddrXStr.IsEmpty())
				{
					const TextureAddress WantX = ParseAddrMode(AddrXStr, Tex->AddressX);
					if (Tex->AddressX != WantX) { Tex->AddressX = WantX; bChanged = true; }
				}
				if (MetaObj->TryGetStringField(TEXT("AddressY"), AddrYStr) && !AddrYStr.IsEmpty())
				{
					const TextureAddress WantY = ParseAddrMode(AddrYStr, Tex->AddressY);
					if (Tex->AddressY != WantY) { Tex->AddressY = WantY; bChanged = true; }
				}
				if (MetaObj->TryGetStringField(TEXT("Filter"), FilterStr) && !FilterStr.IsEmpty())
				{
					const TextureFilter WantFilter = ParseFilterMode(FilterStr, Tex->Filter);
					if (Tex->Filter != WantFilter) { Tex->Filter = WantFilter; bChanged = true; }
				}
				bool bMetaVT = false;
				if (MetaObj->TryGetBoolField(TEXT("IsVirtualTexture"), bMetaVT) && Tex->VirtualTextureStreaming != bMetaVT)
				{
					Tex->VirtualTextureStreaming = bMetaVT;
					bChanged = true;
				}
				// Only rebuild when newly imported (deferred above) or when metadata actually changed.
				if (bChanged || bWasNewlyImported)
				{
					Tex->PostEditChange();
					Tex->MarkPackageDirty();
				}
			}
			ImportedTextures.Add(TexName, Tex);
			ImportedAnyTextures.Add(TexName, Tex);
		}
	};

	const TSharedPtr<FJsonObject>* TexturesObj = nullptr;
	if (MatObj->TryGetObjectField(TEXT("Textures"), TexturesObj) && TexturesObj)
	{
		for (const auto& Pair : (*TexturesObj)->Values)
		{
			ImportTextureWithMeta(FString(Pair.Key), Pair.Value->AsString(), TexPathsObj, TexMetaRoot);
		}
	}

	// 1b. Import any referenced MaterialParameterCollections (MPC) with zero data loss
	const TArray<TSharedPtr<FJsonValue>>* MpcArray = nullptr;
	if (MatObj->TryGetArrayField(TEXT("ParameterCollections"), MpcArray) && MpcArray)
	{
		IAssetTools& MpcAssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
		for (const TSharedPtr<FJsonValue>& MpcVal : *MpcArray)
		{
			const TSharedPtr<FJsonObject> MpcRef = MpcVal->AsObject();
			if (!MpcRef.IsValid()) continue;
			FString MpcJsonPath;
			if (!MpcRef->TryGetStringField(TEXT("MpcJson"), MpcJsonPath) || MpcJsonPath.IsEmpty()) continue;
			TSharedPtr<FJsonObject> MpcObj = LoadJsonObjectFromFile(MpcJsonPath);
			if (!MpcObj.IsValid()) continue;

			FString MpcPkgPath;
			MpcObj->TryGetStringField(TEXT("PackagePath"), MpcPkgPath);
			const FString MpcDestFolder = PackagePathToDestFolder(MpcPkgPath, TEXT("/Game/UExplorer/MPC"));
			const FString MpcName = SanitizeAssetName(MpcObj->GetStringField(TEXT("Name")));
			const FString MpcFullPath = FString::Printf(TEXT("%s/%s.%s"), *MpcDestFolder, *MpcName, *MpcName);
			if (LoadObject<UMaterialParameterCollection>(nullptr, *MpcFullPath)) continue;

			UMaterialParameterCollectionFactoryNew* MpcFactory = NewObject<UMaterialParameterCollectionFactoryNew>();
			if (UMaterialParameterCollection* MPC = Cast<UMaterialParameterCollection>(
				MpcAssetTools.CreateAsset(MpcName, MpcDestFolder, UMaterialParameterCollection::StaticClass(), MpcFactory)))
			{
				FString StateIdStr;
				if (MpcObj->TryGetStringField(TEXT("StateId"), StateIdStr))
					FGuid::Parse(StateIdStr, MPC->StateId);

				const TArray<TSharedPtr<FJsonValue>>* Scalars = nullptr;
				if (MpcObj->TryGetArrayField(TEXT("ScalarParameters"), Scalars) && Scalars)
				{
					for (const TSharedPtr<FJsonValue>& SV : *Scalars)
					{
						if (const TSharedPtr<FJsonObject> SO = SV->AsObject(); SO.IsValid())
						{
							FCollectionScalarParameter P;
							P.ParameterName = FName(*SO->GetStringField(TEXT("Name")));
							P.DefaultValue = static_cast<float>(SO->GetNumberField(TEXT("Value")));
							FString IdStr;
							if (SO->TryGetStringField(TEXT("Id"), IdStr)) FGuid::Parse(IdStr, P.Id);
							if (!P.Id.IsValid()) P.Id = FGuid::NewGuid();
							MPC->ScalarParameters.Add(P);
						}
					}
				}
				const TArray<TSharedPtr<FJsonValue>>* Vectors = nullptr;
				if (MpcObj->TryGetArrayField(TEXT("VectorParameters"), Vectors) && Vectors)
				{
					for (const TSharedPtr<FJsonValue>& VV : *Vectors)
					{
						if (const TSharedPtr<FJsonObject> VO = VV->AsObject(); VO.IsValid())
						{
							FCollectionVectorParameter P;
							P.ParameterName = FName(*VO->GetStringField(TEXT("Name")));
							const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
							if (VO->TryGetArrayField(TEXT("Value"), Arr) && Arr && Arr->Num() >= 4)
								P.DefaultValue = FLinearColor(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber()), static_cast<float>((*Arr)[3]->AsNumber()));
							FString IdStr;
							if (VO->TryGetStringField(TEXT("Id"), IdStr)) FGuid::Parse(IdStr, P.Id);
							if (!P.Id.IsValid()) P.Id = FGuid::NewGuid();
							MPC->VectorParameters.Add(P);
						}
					}
				}
				MPC->PostEditChange();
				MPC->MarkPackageDirty();
				UE_LOG(LogUExplorerImporter, Log, TEXT("Imported MPC '%s' (%d scalars, %d vectors)"),
					*MpcName, MPC->ScalarParameters.Num(), MPC->VectorParameters.Num());
			}
		}
	}

	// 1b. Auto-export any referenced non-Engine MaterialFunctions that aren't in the UE project yet.
	// Skip during batch/world/mesh imports: DXBC shader translation compiles materials directly without calling
	// these SingleCallerStub functions, and synchronous host round-trips + SavePackages took >140s on 18.40 levels.
	const TArray<TSharedPtr<FJsonValue>>* RefMfs = nullptr;
	if (!GbInBatchImport && MatObj->TryGetArrayField(TEXT("ReferencedMaterialFunctions"), RefMfs) && RefMfs && RefMfs->Num() > 0)
	{
		static TSet<FString> ActiveAutoExportMfs;
		static TSet<FString> AttemptedAutoExportMfs;
		for (const TSharedPtr<FJsonValue>& MfVal : *RefMfs)
		{
			const TSharedPtr<FJsonObject> MfRef = MfVal.IsValid() ? MfVal->AsObject() : nullptr;
			if (!MfRef.IsValid()) continue;
			FString MfName, MfPakPath;
			MfRef->TryGetStringField(TEXT("Name"), MfName);
			MfRef->TryGetStringField(TEXT("PackagePath"), MfPakPath);
			if (MfName.IsEmpty() || MfPakPath.IsEmpty()) continue;

			const FString SafeMfName = SanitizeAssetName(MfName);
			const FString MfDestFolder = PackagePathToDestFolder(MfPakPath, TEXT("/Game/UExplorer/MaterialFunctions"));
			const FString FullMfPath = FString::Printf(TEXT("%s/%s.%s"), *MfDestFolder, *SafeMfName, *SafeMfName);
			if (AttemptedAutoExportMfs.Contains(MfPakPath)) continue;
			if (LoadObject<UMaterialFunction>(nullptr, *FullMfPath)) continue;
			if (ActiveAutoExportMfs.Contains(MfPakPath)) continue;

			AttemptedAutoExportMfs.Add(MfPakPath);
			ActiveAutoExportMfs.Add(MfPakPath);
			TSharedRef<FJsonObject> ExpReq = MakeShared<FJsonObject>();
			ExpReq->SetStringField(TEXT("cmd"), TEXT("export"));
			ExpReq->SetStringField(TEXT("path"), MfPakPath);
			ExpReq->SetStringField(TEXT("name"), MfName);
			const TSharedPtr<FJsonObject> ExpRes = FUExplorerDotNetHost::Get().Call(ExpReq);
			if (ExpRes.IsValid() && ExpRes->GetBoolField(TEXT("ok")))
			{
				const FString MfManifest = ExpRes->GetStringField(TEXT("manifest"));
				if (!MfManifest.IsEmpty())
				{
					ImportManifestFile(MfManifest);
				}
			}
			ActiveAutoExportMfs.Remove(MfPakPath);
		}
	}

	// 2. If this is a Material Instance with an exported ParentMaterialJson, import parent first and create UMaterialInstanceConstant
	IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
	bool bIsMaterialInstance = false;
	FString ParentMaterialJson;
	if (MatObj->TryGetBoolField(TEXT("IsMaterialInstance"), bIsMaterialInstance) && bIsMaterialInstance &&
		MatObj->TryGetStringField(TEXT("ParentMaterialJson"), ParentMaterialJson) && !ParentMaterialJson.IsEmpty())
	{
		FString SwitchIndexJson;
		MatObj->TryGetStringField(TEXT("StaticSwitchIndexJson"), SwitchIndexJson);
		bool bRebuildParentForSwitches = false;
		FString DesiredSig;
		if (!SwitchIndexJson.IsEmpty() && FPaths::FileExists(SwitchIndexJson))
		{
			TSharedPtr<FJsonObject> IdxObj = LoadJsonObjectFromFile(SwitchIndexJson);
			const TArray<TSharedPtr<FJsonValue>>* Vars = nullptr;
			if (IdxObj.IsValid() && IdxObj->TryGetArrayField(TEXT("Variants"), Vars) && Vars && Vars->Num() >= 2 && Vars->Num() <= 16)
			{
				DesiredSig = ComputeSwitchIndexSignature(IdxObj);
				TSharedPtr<FJsonObject> ParentObj = LoadJsonObjectFromFile(ParentMaterialJson);
				if (ParentObj.IsValid())
				{
					FString ParentPkg, ParentRawName;
					ParentObj->TryGetStringField(TEXT("PackagePath"), ParentPkg);
					ParentObj->TryGetStringField(TEXT("Name"), ParentRawName);
					const FString ParentAssetName = SanitizeAssetName(ParentRawName);
					const FString ParentDest = PackagePathToDestFolder(ParentPkg, TEXT("/Game/UExplorer/Materials"));
					const FString ParentFullPath = FString::Printf(TEXT("%s/%s.%s"), *ParentDest, *ParentAssetName, *ParentAssetName);
					const FString* BuiltSig = GBuiltSwitchTreeSigs.Find(ParentFullPath);
					bool bSigMatches = (BuiltSig && *BuiltSig == DesiredSig);
					if (!bSigMatches)
					{
						if (UMaterial* LoadedParentMat = LoadObject<UMaterial>(nullptr, *ParentFullPath))
						{
							for (UMaterialExpressionComment* Cmt : LoadedParentMat->GetExpressionCollection().EditorComments)
							{
								if (Cmt && Cmt->Text == (TEXT("UExplorerSwitchSig:") + DesiredSig))
								{
									bSigMatches = true;
									GBuiltSwitchTreeSigs.Add(ParentFullPath, DesiredSig);
									break;
								}
							}
						}
					}
					if (!bSigMatches) bRebuildParentForSwitches = true;
				}
			}
		}

		UMaterialInterface* ParentMat = nullptr;
		if (bRebuildParentForSwitches)
		{
			const FString PrevOverride = GActiveSwitchIndexOverride;
			GActiveSwitchIndexOverride = SwitchIndexJson;
			ParentMat = ImportMaterialFromJson(ParentMaterialJson, /*bForceRebuild=*/true);
			GActiveSwitchIndexOverride = PrevOverride;
		}
		else
		{
			ParentMat = ImportMaterialFromJson(ParentMaterialJson, /*bForceRebuild=*/false);
		}
		if (ParentMat)
		{
			UMaterialInstanceConstant* MI = nullptr;
			if (Existing)
			{
				MI = Cast<UMaterialInstanceConstant>(Existing);
				if (!MI)
				{
					UE_LOG(LogUExplorerImporter, Warning, TEXT("Asset '%s' is a UMaterial but re-export expects MaterialInstanceConstant; delete the existing UE asset and re-export."), *FullPath);
					return Existing;
				}
			}
			else
			{
				UMaterialInstanceConstantFactoryNew* MiFactory = NewObject<UMaterialInstanceConstantFactoryNew>();
				MiFactory->InitialParent = ParentMat;
				MI = Cast<UMaterialInstanceConstant>(
					AssetTools.CreateAsset(AssetName, DestFolder, UMaterialInstanceConstant::StaticClass(), MiFactory));
			}

			if (MI)
			{
				MI->SetParentEditorOnly(ParentMat);

				auto MakeParamInfo = [](const FString& Name, const FString& AssocStr, int32 Index) -> FMaterialParameterInfo
				{
					EMaterialParameterAssociation Assoc = GlobalParameter;
					if (AssocStr.Contains(TEXT("Layer"))) Assoc = LayerParameter;
					else if (AssocStr.Contains(TEXT("Blend"))) Assoc = BlendParameter;
					return FMaterialParameterInfo(FName(*Name), Assoc, Index);
				};

				const TArray<TSharedPtr<FJsonValue>>* ScalarEntries = nullptr;
				if (MatObj->TryGetArrayField(TEXT("InstanceScalarEntries"), ScalarEntries) && ScalarEntries && ScalarEntries->Num() > 0)
				{
					for (const TSharedPtr<FJsonValue>& Val : *ScalarEntries)
					{
						const TSharedPtr<FJsonObject> Obj = Val.IsValid() ? Val->AsObject() : nullptr;
						if (!Obj.IsValid()) continue;
						FString Name, AssocStr;
						double Value = 0.0;
						double IndexD = INDEX_NONE;
						if (Obj->TryGetStringField(TEXT("Name"), Name) && Obj->TryGetNumberField(TEXT("Value"), Value))
						{
							Obj->TryGetStringField(TEXT("Association"), AssocStr);
							Obj->TryGetNumberField(TEXT("Index"), IndexD);
							MI->SetScalarParameterValueEditorOnly(MakeParamInfo(Name, AssocStr, static_cast<int32>(IndexD)), static_cast<float>(Value));
						}
					}
				}
				else
				{
					const TSharedPtr<FJsonObject>* ScalarOverrides = nullptr;
					if (MatObj->TryGetObjectField(TEXT("InstanceScalarOverrides"), ScalarOverrides) && ScalarOverrides)
					{
						for (const auto& Pair : (*ScalarOverrides)->Values)
						{
							const FString ParamName(Pair.Key);
							MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(FName(*ParamName)), static_cast<float>(Pair.Value->AsNumber()));
						}
					}
				}

				const TArray<TSharedPtr<FJsonValue>>* VectorEntries = nullptr;
				if (MatObj->TryGetArrayField(TEXT("InstanceVectorEntries"), VectorEntries) && VectorEntries && VectorEntries->Num() > 0)
				{
					for (const TSharedPtr<FJsonValue>& Val : *VectorEntries)
					{
						const TSharedPtr<FJsonObject> Obj = Val.IsValid() ? Val->AsObject() : nullptr;
						if (!Obj.IsValid()) continue;
						FString Name, AssocStr;
						double IndexD = INDEX_NONE;
						const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
						if (Obj->TryGetStringField(TEXT("Name"), Name) && Obj->TryGetArrayField(TEXT("Value"), Arr) && Arr && Arr->Num() >= 3)
						{
							Obj->TryGetStringField(TEXT("Association"), AssocStr);
							Obj->TryGetNumberField(TEXT("Index"), IndexD);
							const float R = static_cast<float>((*Arr)[0]->AsNumber());
							const float G = static_cast<float>((*Arr)[1]->AsNumber());
							const float B = static_cast<float>((*Arr)[2]->AsNumber());
							const float A = (Arr->Num() >= 4) ? static_cast<float>((*Arr)[3]->AsNumber()) : 1.0f;
							MI->SetVectorParameterValueEditorOnly(MakeParamInfo(Name, AssocStr, static_cast<int32>(IndexD)), FLinearColor(R, G, B, A));
						}
					}
				}
				else
				{
					const TSharedPtr<FJsonObject>* VectorOverrides = nullptr;
					if (MatObj->TryGetObjectField(TEXT("InstanceVectorOverrides"), VectorOverrides) && VectorOverrides)
					{
						for (const auto& Pair : (*VectorOverrides)->Values)
						{
							const FString ParamName(Pair.Key);
							const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
							if (Pair.Value->TryGetArray(Arr) && Arr && Arr->Num() >= 3)
							{
								const float R = static_cast<float>((*Arr)[0]->AsNumber());
								const float G = static_cast<float>((*Arr)[1]->AsNumber());
								const float B = static_cast<float>((*Arr)[2]->AsNumber());
								const float A = (Arr->Num() >= 4) ? static_cast<float>((*Arr)[3]->AsNumber()) : 1.0f;
								MI->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(FName(*ParamName)), FLinearColor(R, G, B, A));
							}
						}
					}
				}

				const TArray<TSharedPtr<FJsonValue>>* TextureEntries = nullptr;
				if (MatObj->TryGetArrayField(TEXT("InstanceTextureEntries"), TextureEntries) && TextureEntries && TextureEntries->Num() > 0)
				{
					for (const TSharedPtr<FJsonValue>& Val : *TextureEntries)
					{
						const TSharedPtr<FJsonObject> Obj = Val.IsValid() ? Val->AsObject() : nullptr;
						if (!Obj.IsValid()) continue;
						FString Name, TexName, AssocStr;
						double IndexD = INDEX_NONE;
						if (Obj->TryGetStringField(TEXT("Name"), Name) &&
							(Obj->TryGetStringField(TEXT("TextureKey"), TexName) || Obj->TryGetStringField(TEXT("Value"), TexName)))
						{
							Obj->TryGetStringField(TEXT("Association"), AssocStr);
							Obj->TryGetNumberField(TEXT("Index"), IndexD);
							UTexture** FoundAny = ImportedAnyTextures.Find(TexName);
							if (!FoundAny)
							{
								const FString SanitizedTarget = SanitizeAssetName(TexName);
								for (auto& Pair : ImportedAnyTextures)
								{
									if (SanitizeAssetName(Pair.Key).Equals(SanitizedTarget, ESearchCase::IgnoreCase))
									{
										FoundAny = &Pair.Value;
										break;
									}
								}
							}
							if (FoundAny && *FoundAny)
							{
								MI->SetTextureParameterValueEditorOnly(MakeParamInfo(Name, AssocStr, static_cast<int32>(IndexD)), *FoundAny);
							}
						}
					}
				}
				else
				{
					const TSharedPtr<FJsonObject>* TextureOverrides = nullptr;
					if (MatObj->TryGetObjectField(TEXT("InstanceTextureOverrides"), TextureOverrides) && TextureOverrides)
					{
						for (const auto& Pair : (*TextureOverrides)->Values)
						{
							const FString ParamName(Pair.Key);
							const FString TexName = Pair.Value->AsString();
							if (UTexture** FoundAny = ImportedAnyTextures.Find(TexName))
							{
								MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(FName(*ParamName)), *FoundAny);
							}
						}
					}
				}

				bool bUsesVariantParent = ParentMaterialJson.Contains(TEXT("__Perm_"));
				MatObj->TryGetBoolField(TEXT("UsesStaticVariantParent"), bUsesVariantParent);
				bool bParentHasSwitchNodes = false;
				if (UMaterial* RootMat = ParentMat->GetMaterial())
				{
					for (UMaterialExpression* Expr : RootMat->GetExpressions())
					{
						if (Cast<UMaterialExpressionStaticSwitchParameter>(Expr)) { bParentHasSwitchNodes = true; break; }
					}
				}
				if (bParentHasSwitchNodes || (!bUsesVariantParent && !ParentMaterialJson.Contains(TEXT("__Perm_"))))
				{
					const TSharedPtr<FJsonObject>* StaticSwitchOverrides = nullptr;
					if (MatObj->TryGetObjectField(TEXT("StaticSwitchParameters"), StaticSwitchOverrides) && StaticSwitchOverrides)
					{
						for (const auto& Pair : (*StaticSwitchOverrides)->Values)
						{
							const FString ParamName(Pair.Key);
							bool bVal = false;
							if (Pair.Value->TryGetBool(bVal))
							{
								MI->SetStaticSwitchParameterValueEditorOnly(FMaterialParameterInfo(FName(*ParamName)), bVal);
							}
						}
					}
				}

				const TSharedPtr<FJsonObject>* BaseOvObj = nullptr;
				if (MatObj->TryGetObjectField(TEXT("BasePropertyOverrides"), BaseOvObj) && BaseOvObj && BaseOvObj->IsValid())
				{
					bool bOv = false;
					if ((*BaseOvObj)->TryGetBoolField(TEXT("bOverride_BlendMode"), bOv) && bOv)
					{
						FString BmStr;
						if ((*BaseOvObj)->TryGetStringField(TEXT("BlendMode"), BmStr))
						{
							MI->BasePropertyOverrides.bOverride_BlendMode = true;
							if (BmStr.Contains(TEXT("Masked"))) MI->BasePropertyOverrides.BlendMode = BLEND_Masked;
							else if (BmStr.Contains(TEXT("Translucent"))) MI->BasePropertyOverrides.BlendMode = BLEND_Translucent;
							else if (BmStr.Contains(TEXT("Additive"))) MI->BasePropertyOverrides.BlendMode = BLEND_Additive;
							else if (BmStr.Contains(TEXT("Modulate"))) MI->BasePropertyOverrides.BlendMode = BLEND_Modulate;
							else if (BmStr.Contains(TEXT("AlphaComposite"))) MI->BasePropertyOverrides.BlendMode = BLEND_AlphaComposite;
							else if (BmStr.Contains(TEXT("AlphaHoldout"))) MI->BasePropertyOverrides.BlendMode = BLEND_AlphaHoldout;
							else MI->BasePropertyOverrides.BlendMode = BLEND_Opaque;
						}
					}
					if ((*BaseOvObj)->TryGetBoolField(TEXT("bOverride_ShadingModel"), bOv) && bOv)
					{
						FString SmStr;
						if ((*BaseOvObj)->TryGetStringField(TEXT("ShadingModel"), SmStr))
						{
							MI->BasePropertyOverrides.bOverride_ShadingModel = true;
							if (SmStr.Contains(TEXT("Unlit"))) MI->BasePropertyOverrides.ShadingModel = MSM_Unlit;
							else if (SmStr.Contains(TEXT("SubsurfaceProfile"))) MI->BasePropertyOverrides.ShadingModel = MSM_SubsurfaceProfile;
							else if (SmStr.Contains(TEXT("Subsurface"))) MI->BasePropertyOverrides.ShadingModel = MSM_Subsurface;
							else if (SmStr.Contains(TEXT("ClearCoat"))) MI->BasePropertyOverrides.ShadingModel = MSM_ClearCoat;
							else if (SmStr.Contains(TEXT("TwoSidedFoliage"))) MI->BasePropertyOverrides.ShadingModel = MSM_TwoSidedFoliage;
							else if (SmStr.Contains(TEXT("Cloth"))) MI->BasePropertyOverrides.ShadingModel = MSM_Cloth;
							else if (SmStr.Contains(TEXT("Hair"))) MI->BasePropertyOverrides.ShadingModel = MSM_Hair;
							else if (SmStr.Contains(TEXT("Eye"))) MI->BasePropertyOverrides.ShadingModel = MSM_Eye;
							else MI->BasePropertyOverrides.ShadingModel = MSM_DefaultLit;
						}
					}
					if ((*BaseOvObj)->TryGetBoolField(TEXT("bOverride_TwoSided"), bOv) && bOv)
					{
						bool bTs = false;
						(*BaseOvObj)->TryGetBoolField(TEXT("TwoSided"), bTs);
						MI->BasePropertyOverrides.bOverride_TwoSided = true;
						MI->BasePropertyOverrides.TwoSided = bTs;
					}
					if ((*BaseOvObj)->TryGetBoolField(TEXT("bOverride_OpacityMaskClipValue"), bOv) && bOv)
					{
						double Clip = 0.3333;
						(*BaseOvObj)->TryGetNumberField(TEXT("OpacityMaskClipValue"), Clip);
						MI->BasePropertyOverrides.bOverride_OpacityMaskClipValue = true;
						MI->BasePropertyOverrides.OpacityMaskClipValue = static_cast<float>(Clip);
					}
					if ((*BaseOvObj)->TryGetBoolField(TEXT("bOverride_CastDynamicShadowAsMasked"), bOv) && bOv)
					{
						bool bCast = false;
						(*BaseOvObj)->TryGetBoolField(TEXT("CastDynamicShadowAsMasked"), bCast);
						MI->BasePropertyOverrides.bOverride_CastDynamicShadowAsMasked = true;
						MI->BasePropertyOverrides.bCastDynamicShadowAsMasked = bCast;
					}
				}

				MI->PostEditChange();
				MI->MarkPackageDirty();
				if (GActiveMaterialImportCache)
				{
					GActiveMaterialImportCache->Add(MaterialJsonPath, MI);
					GActiveMaterialImportCache->Add(FullPath, MI);
				}
				UE_LOG(LogUExplorerImporter, Log, TEXT("Imported Material Instance '%s' (Parent: '%s')"), *AssetName, *ParentMat->GetName());
				return MI;
			}
		}
	}

	// 3. Create or rebuild UMaterial asset
	UMaterial* NewMat = nullptr;
	if (Existing)
	{
		NewMat = Cast<UMaterial>(Existing);
		if (!NewMat)
		{
			UE_LOG(LogUExplorerImporter, Warning, TEXT("Asset '%s' is a MaterialInstanceConstant but re-export expects UMaterial (static permutation); delete the old UE asset and re-export."), *FullPath);
			return Existing;
		}
		ClearAllMaterialExpressionsSafe(NewMat);
	}
	else
	{
		UMaterialFactoryNew* MatFactory = NewObject<UMaterialFactoryNew>();
		NewMat = Cast<UMaterial>(AssetTools.CreateAsset(AssetName, DestFolder, UMaterial::StaticClass(), MatFactory));
	}
	if (!NewMat)
	{
		return nullptr;
	}

	FString DomainStr;
	if (MatObj->TryGetStringField(TEXT("MaterialDomain"), DomainStr))
	{
		if (DomainStr.Contains(TEXT("PostProcess"))) NewMat->MaterialDomain = MD_PostProcess;
		else if (DomainStr.Contains(TEXT("DeferredDecal"))) NewMat->MaterialDomain = MD_DeferredDecal;
		else if (DomainStr.Contains(TEXT("LightFunction"))) NewMat->MaterialDomain = MD_LightFunction;
		else if (DomainStr.Contains(TEXT("Volume"))) NewMat->MaterialDomain = MD_Volume;
		else if (DomainStr.Contains(TEXT("UI"))) NewMat->MaterialDomain = MD_UI;
		else if (DomainStr.Contains(TEXT("RuntimeVirtualTexture"))) NewMat->MaterialDomain = MD_RuntimeVirtualTexture;
		else NewMat->MaterialDomain = MD_Surface;
	}

	// Post process settings (UE4 names mapped to UE5 EBlendableLocation), applied by reflection so engine renames don't break the build
	if (NewMat->MaterialDomain == MD_PostProcess)
	{
		auto SetPropText = [NewMat](const TCHAR* PropName, const FString& Value)
		{
			if (FProperty* Prop = NewMat->GetClass()->FindPropertyByName(FName(PropName)))
				Prop->ImportText_Direct(*Value, Prop->ContainerPtrToValuePtr<void>(NewMat), NewMat, PPF_None);
		};
		FString Loc;
		if (MatObj->TryGetStringField(TEXT("BlendableLocation"), Loc) && !Loc.IsEmpty())
		{
			FString UE5Loc;
			if (Loc.Contains(TEXT("AfterTonemapping"))) UE5Loc = TEXT("BL_SceneColorAfterTonemapping");
			else if (Loc.Contains(TEXT("BeforeTonemapping"))) UE5Loc = TEXT("BL_SceneColorAfterDOF");
			else if (Loc.Contains(TEXT("BeforeTranslucency"))) UE5Loc = TEXT("BL_SceneColorBeforeDOF");
			else if (Loc.Contains(TEXT("ReplacingTonemapper"))) UE5Loc = TEXT("BL_ReplacingTonemapper");
			else if (Loc.Contains(TEXT("SSRInput"))) UE5Loc = TEXT("BL_SSRInput");
			else UE5Loc = Loc.Contains(TEXT("::")) ? Loc.RightChop(Loc.Find(TEXT("::")) + 2) : Loc;
			SetPropText(TEXT("BlendableLocation"), UE5Loc);
		}
		else
		{
			// UE4 default was BL_AfterTonemapping (property not serialized when default)
			SetPropText(TEXT("BlendableLocation"), TEXT("BL_SceneColorAfterTonemapping"));
		}
		double Prio = 0.0;
		if (MatObj->TryGetNumberField(TEXT("BlendablePriority"), Prio))
			SetPropText(TEXT("BlendablePriority"), FString::FromInt(static_cast<int32>(Prio)));
		bool bFlag = true;
		if (MatObj->TryGetBoolField(TEXT("IsBlendable"), bFlag))
			SetPropText(TEXT("bIsBlendable"), bFlag ? TEXT("True") : TEXT("False"));
		if (MatObj->TryGetBoolField(TEXT("BlendableOutputAlpha"), bFlag))
			SetPropText(TEXT("BlendableOutputAlpha"), bFlag ? TEXT("True") : TEXT("False"));
	}

	const FString BlendModeStr = MatObj->GetStringField(TEXT("BlendMode"));
	if (BlendModeStr.Contains(TEXT("Masked"))) NewMat->BlendMode = BLEND_Masked;
	else if (BlendModeStr.Contains(TEXT("Translucent"))) NewMat->BlendMode = BLEND_Translucent;
	else if (BlendModeStr.Contains(TEXT("Additive"))) NewMat->BlendMode = BLEND_Additive;
	else if (BlendModeStr.Contains(TEXT("Modulate"))) NewMat->BlendMode = BLEND_Modulate;
	else if (BlendModeStr.Contains(TEXT("AlphaComposite"))) NewMat->BlendMode = BLEND_AlphaComposite;
	else if (BlendModeStr.Contains(TEXT("AlphaHoldout"))) NewMat->BlendMode = BLEND_AlphaHoldout;

	const TArray<TSharedPtr<FJsonValue>>* ShadingModelsArr = nullptr;
	const bool bMultiShadingModels = MatObj->TryGetArrayField(TEXT("ShadingModels"), ShadingModelsArr) && ShadingModelsArr && ShadingModelsArr->Num() > 1;
	const FString ShadingModelStr = MatObj->GetStringField(TEXT("ShadingModel"));
	if (bMultiShadingModels || ShadingModelStr.Contains(TEXT("FromMaterialExpression")))
	{
		if (FProperty* SmProp = NewMat->GetClass()->FindPropertyByName(TEXT("ShadingModel")))
			SmProp->ImportText_Direct(TEXT("MSM_FromMaterialExpression"), SmProp->ContainerPtrToValuePtr<void>(NewMat), NewMat, PPF_None);
		NewMat->RebuildShadingModelField();
	}
	else if (ShadingModelStr.Contains(TEXT("Unlit")) || NewMat->MaterialDomain == MD_UI) NewMat->SetShadingModel(MSM_Unlit);
	else if (ShadingModelStr.Contains(TEXT("SubsurfaceProfile"))) NewMat->SetShadingModel(MSM_SubsurfaceProfile);
	else if (ShadingModelStr.Contains(TEXT("Subsurface"))) NewMat->SetShadingModel(MSM_Subsurface);
	else if (ShadingModelStr.Contains(TEXT("PreintegratedSkin"))) NewMat->SetShadingModel(MSM_PreintegratedSkin);
	else if (ShadingModelStr.Contains(TEXT("ClearCoat"))) NewMat->SetShadingModel(MSM_ClearCoat);
	else if (ShadingModelStr.Contains(TEXT("TwoSidedFoliage"))) NewMat->SetShadingModel(MSM_TwoSidedFoliage);
	else if (ShadingModelStr.Contains(TEXT("Hair"))) NewMat->SetShadingModel(MSM_Hair);
	else if (ShadingModelStr.Contains(TEXT("Cloth"))) NewMat->SetShadingModel(MSM_Cloth);
	else if (ShadingModelStr.Contains(TEXT("Eye"))) NewMat->SetShadingModel(MSM_Eye);
	else if (ShadingModelStr.Contains(TEXT("SingleLayerWater"))) NewMat->SetShadingModel(MSM_SingleLayerWater);
	else if (ShadingModelStr.Contains(TEXT("ThinTranslucent"))) NewMat->SetShadingModel(MSM_ThinTranslucent);
	else NewMat->SetShadingModel(MSM_DefaultLit);

	NewMat->TwoSided = MatObj->GetBoolField(TEXT("TwoSided"));
	double ClipValNum = 0.0;
	if (MatObj->TryGetNumberField(TEXT("OpacityMaskClipValue"), ClipValNum))
		NewMat->OpacityMaskClipValue = static_cast<float>(ClipValNum);
	bool bBoolProp = false;
	if (MatObj->TryGetBoolField(TEXT("DitherOpacityMask"), bBoolProp))
		NewMat->DitherOpacityMask = bBoolProp;
	if (MatObj->TryGetBoolField(TEXT("TangentSpaceNormal"), bBoolProp))
		NewMat->bTangentSpaceNormal = bBoolProp;
	if (MatObj->TryGetBoolField(TEXT("CastDynamicShadowAsMasked"), bBoolProp))
		NewMat->bCastDynamicShadowAsMasked = bBoolProp;
	if (MatObj->TryGetBoolField(TEXT("AllowTranslucentCustomDepthWrites"), bBoolProp))
		NewMat->AllowTranslucentCustomDepthWrites = bBoolProp;

	FString TlmStr;
	if (MatObj->TryGetStringField(TEXT("TranslucencyLightingMode"), TlmStr) && !TlmStr.IsEmpty())
	{
		if (TlmStr.Contains(TEXT("VolumetricPerVertexDirectional"))) NewMat->TranslucencyLightingMode = TLM_VolumetricPerVertexDirectional;
		else if (TlmStr.Contains(TEXT("VolumetricPerVertexNonDirectional"))) NewMat->TranslucencyLightingMode = TLM_VolumetricPerVertexNonDirectional;
		else if (TlmStr.Contains(TEXT("VolumetricDirectional"))) NewMat->TranslucencyLightingMode = TLM_VolumetricDirectional;
		else if (TlmStr.Contains(TEXT("VolumetricNonDirectional"))) NewMat->TranslucencyLightingMode = TLM_VolumetricNonDirectional;
		else if (TlmStr.Contains(TEXT("SurfacePerPixelLighting"))) NewMat->TranslucencyLightingMode = TLM_SurfacePerPixelLighting;
		else if (TlmStr.Contains(TEXT("Surface"))) NewMat->TranslucencyLightingMode = TLM_Surface;
	}

	FString RefStr;
	if (MatObj->TryGetStringField(TEXT("RefractionMethod"), RefStr) && !RefStr.IsEmpty())
	{
		if (RefStr.Contains(TEXT("PixelNormalOffset"))) NewMat->RefractionMethod = RM_PixelNormalOffset;
		else if (RefStr.Contains(TEXT("IndexOfRefraction"))) NewMat->RefractionMethod = RM_IndexOfRefraction;
		else if (RefStr.Contains(TEXT("None"))) NewMat->RefractionMethod = RM_None;
	}

	FString PixelShaderAsm, VertexShaderAsm;
	MatObj->TryGetStringField(TEXT("VertexShaderAsm"), VertexShaderAsm);
	MatObj->TryGetStringField(TEXT("PixelShaderAsm"), PixelShaderAsm);
	// Disk fallback: some exported materials (e.g. M_NexCo2_ArmadilloCore) have pixel_shader.asm/vertex_shader.asm on disk while JSON field is empty.
	const FString MatJsonDir = FPaths::GetPath(MaterialJsonPath);
	if (PixelShaderAsm.IsEmpty())
	{
		const FString DiskPs = FPaths::Combine(MatJsonDir, TEXT("pixel_shader.asm"));
		if (FPaths::FileExists(DiskPs)) FFileHelper::LoadFileToString(PixelShaderAsm, *DiskPs);
	}
	if (VertexShaderAsm.IsEmpty())
	{
		const FString DiskVs = FPaths::Combine(MatJsonDir, TEXT("vertex_shader.asm"));
		if (FPaths::FileExists(DiskVs)) FFileHelper::LoadFileToString(VertexShaderAsm, *DiskVs);
	}
	if (!PixelShaderAsm.IsEmpty())
	{
		// FXC drops unused PARTICLE_ semantics, even for sprite materials.
		// UE 5.9 VolumetricFogVoxelization.usf requires VertexId, which particle VFs lack on MD_Volume.
		if (NewMat->MaterialDomain != MD_Volume)
		{
			FString SourceFactory;
			MatObj->TryGetStringField(TEXT("PsVertexFactory"), SourceFactory);
			if (SourceFactory.Contains(TEXT("NiagaraSprite"))) NewMat->bUsedWithNiagaraSprites = true;
			if (SourceFactory.Contains(TEXT("NiagaraRibbon"))) NewMat->bUsedWithNiagaraRibbons = true;
			if (SourceFactory.Contains(TEXT("NiagaraMesh"))) NewMat->bUsedWithNiagaraMeshParticles = true;
			if (NewMat->MaterialDomain != MD_Volume &&
				(PixelShaderAsm.Contains(TEXT("PARTICLE_")) || VertexShaderAsm.Contains(TEXT("PARTICLE_")) ||
				(MatObj->TryGetBoolField(TEXT("IsParticleMaterial"), bBoolProp) && bBoolProp)))
			{
				NewMat->bUsedWithParticleSprites = true;
				NewMat->bUsedWithBeamTrails = true;
				NewMat->bUsedWithMeshParticles = true;
				NewMat->bUsedWithNiagaraSprites = true;
				NewMat->bUsedWithNiagaraRibbons = true;
				NewMat->bUsedWithNiagaraMeshParticles = true;
			}
		}
		if (VertexShaderAsm.Contains(TEXT("ATTRIBUTE               13")) || VertexShaderAsm.Contains(TEXT("ATTRIBUTE13")))
		{
			NewMat->bUsedWithInstancedStaticMeshes = true;
		}
		if (VertexShaderAsm.Contains(TEXT("BLENDWEIGHT")) || VertexShaderAsm.Contains(TEXT("BLENDINDICES")))
		{
			NewMat->bUsedWithSkeletalMesh = true;
		}
		if (NewMat->MaterialDomain == MD_Surface)
		{
			NewMat->bUsedWithStaticLighting = true;
		}
#if !UE_VERSION_OLDER_THAN(5, 0, 0)
		if (VertexShaderAsm.Contains(TEXT("FNanite")) || (MatObj->TryGetBoolField(TEXT("HasNanite"), bBoolProp) && bBoolProp))
		{
			NewMat->bUsedWithNanite = true;
		}
		else
		{
			FString SourceFactory;
			MatObj->TryGetStringField(TEXT("PsVertexFactory"), SourceFactory);
			if (SourceFactory.Contains(TEXT("Nanite")))
				NewMat->bUsedWithNanite = true;
		}
#endif
	}

	// Prefer native C++ DXBC PixelShaderAsm -> UE5 Material Expression translator (or side-by-side Custom HLSL lifter)
	if (!PixelShaderAsm.IsEmpty())
	{
		const bool bUseHlslLifter = CVarUExplorerTranslatorMode.GetValueOnAnyThread().Equals(TEXT("hlsl"), ESearchCase::IgnoreCase)
			|| FParse::Param(FCommandLine::Get(), TEXT("UExplorerHlslLifter"));
		bool bTranslated = false;

		FString SwitchIdxToUse = GActiveSwitchIndexOverride;
		if (SwitchIdxToUse.IsEmpty()) MatObj->TryGetStringField(TEXT("StaticSwitchIndexJson"), SwitchIdxToUse);
		if (!bUseHlslLifter && !SwitchIdxToUse.IsEmpty() && FPaths::FileExists(SwitchIdxToUse))
		{
			TSharedPtr<FJsonObject> IdxObj = LoadJsonObjectFromFile(SwitchIdxToUse);
			const TArray<TSharedPtr<FJsonValue>>* VarArr = nullptr;
			if (IdxObj.IsValid() && IdxObj->TryGetArrayField(TEXT("Variants"), VarArr) && VarArr && VarArr->Num() >= 2 && VarArr->Num() <= 16)
			{
				TArray<FUExplorerShaderTranslator::FSwitchVariantInput> SwVars;
				for (const TSharedPtr<FJsonValue>& VV : *VarArr)
				{
					const TSharedPtr<FJsonObject> VO = VV.IsValid() ? VV->AsObject() : nullptr;
					if (!VO.IsValid()) continue;
					FString VJsonPath;
					if (!VO->TryGetStringField(TEXT("MaterialJsonPath"), VJsonPath) || !FPaths::FileExists(VJsonPath)) continue;
					TSharedPtr<FJsonObject> VMatObj = LoadJsonObjectFromFile(VJsonPath);
					if (!VMatObj.IsValid()) continue;
					FUExplorerShaderTranslator::FSwitchVariantInput In;
					VO->TryGetStringField(TEXT("PermKey"), In.PermKey);
					VO->TryGetStringField(TEXT("Name"), In.Name);
					VMatObj->TryGetStringField(TEXT("PixelShaderAsm"), In.PixelShaderAsm);
					In.MatObj = VMatObj;
					const TSharedPtr<FJsonObject>* SwObj = nullptr;
					if (VO->TryGetObjectField(TEXT("StaticSwitchParameters"), SwObj) && SwObj)
					{
						for (const auto& KV : (*SwObj)->Values)
						{
							bool bSw = false;
							if (KV.Value.IsValid() && KV.Value->TryGetBool(bSw)) In.Switches.Add(FString(KV.Key), bSw);
						}
					}
					// Import any textures referenced exclusively by this switch branch using its TextureMetadata.
					const TSharedPtr<FJsonObject>* VTexs = nullptr;
					const TSharedPtr<FJsonObject>* VTexPaths = nullptr;
					const TSharedPtr<FJsonObject>* VTexMeta = nullptr;
					VMatObj->TryGetObjectField(TEXT("TexturePaths"), VTexPaths);
					VMatObj->TryGetObjectField(TEXT("TextureMetadata"), VTexMeta);
					if (VMatObj->TryGetObjectField(TEXT("Textures"), VTexs) && VTexs)
					{
						for (const auto& TP : (*VTexs)->Values)
						{
							const FString VTexName(TP.Key);
							if (ImportedAnyTextures.Contains(VTexName)) continue;
							ImportTextureWithMeta(VTexName, TP.Value->AsString(), VTexPaths, VTexMeta);
						}
					}
					SwVars.Add(MoveTemp(In));
				}
				if (SwVars.Num() >= 2)
				{
					bTranslated = FUExplorerShaderTranslator::TranslateMaterialShaderWithSwitchVariants(NewMat, SwVars, ImportedTextures, &ImportedAnyTextures);
					if (bTranslated)
					{
						const FString Sig = ComputeSwitchIndexSignature(IdxObj);
						GBuiltSwitchTreeSigs.Add(FullPath, Sig);
						if (UMaterialExpressionComment* SigCmt = NewObject<UMaterialExpressionComment>(NewMat))
						{
							SigCmt->Text = TEXT("UExplorerSwitchSig:") + Sig;
							SigCmt->MaterialExpressionEditorX = -2000;
							SigCmt->MaterialExpressionEditorY = -2000;
							SigCmt->SizeX = 256;
							SigCmt->SizeY = 64;
							NewMat->GetExpressionCollection().AddComment(SigCmt);
						}
					}
				}
			}
		}

		if (!bTranslated)
		{
			bTranslated = bUseHlslLifter
				? FUExplorerShaderTranslator::TranslateMaterialShaderCustomHlsl(NewMat, PixelShaderAsm, MatObj, ImportedTextures)
				: FUExplorerShaderTranslator::TranslateMaterialShader(NewMat, PixelShaderAsm, MatObj, ImportedTextures, &ImportedAnyTextures);
		}
		if (bTranslated)
		{
			UMaterialEditingLibrary::RecompileMaterial(NewMat);
			if (!GbInBatchImport || IsRunningCommandlet())
			{
				const FMaterialStatistics MatStats = UMaterialEditingLibrary::GetStatistics(NewMat);
				if (MatStats.NumPixelShaderInstructions <= 0)
				{
					if (FApp::CanEverRender())
					{
						UE_LOG(LogUExplorerImporter, Warning, TEXT("[UExplorerBridge] Translated material '%s' reported 0 PS instructions after compile."), *NewMat->GetName());
					}
					else
					{
						// GetStatistics() requires a renderer; in -nullrhi commandlets it always returns zero.
						UE_LOG(LogUExplorerImporter, Display, TEXT("[UExplorerBridge] Translated material '%s' shader statistics unavailable (rendering disabled); see generated HLSL report."), *NewMat->GetName());
					}
				}
				else
				{
					UE_LOG(LogUExplorerImporter, Display, TEXT("[UExplorerBridge] Translated material '%s': VS=%d PS=%d Samplers=%d TexSamples=%d"),
						*NewMat->GetName(), MatStats.NumVertexShaderInstructions, MatStats.NumPixelShaderInstructions,
						MatStats.NumSamplers, MatStats.NumPixelTextureSamples);
				}
			}
			if (IsRunningCommandlet() || FParse::Param(FCommandLine::Get(), TEXT("UExplorerWriteReports")))
			{
				FUExplorerShaderTranslator::WriteMaterialHlslReport(NewMat, MatObj);
			}
			PixelShaderAsm.Empty();
			VertexShaderAsm.Empty();
			NewMat->MarkPackageDirty();
			if (GActiveMaterialImportCache)
			{
				GActiveMaterialImportCache->Add(MaterialJsonPath, NewMat);
				GActiveMaterialImportCache->Add(FullPath, NewMat);
			}
			return NewMat;
		}
	}

	auto MapRootPin = [](const FString& PinName, EMaterialProperty& OutProp) -> bool
	{
		if (PinName.Equals(TEXT("Base Color"), ESearchCase::IgnoreCase) || PinName.Equals(TEXT("BaseColor"), ESearchCase::IgnoreCase)) { OutProp = MP_BaseColor; return true; }
		if (PinName.Equals(TEXT("Metallic"), ESearchCase::IgnoreCase)) { OutProp = MP_Metallic; return true; }
		if (PinName.Equals(TEXT("Specular"), ESearchCase::IgnoreCase)) { OutProp = MP_Specular; return true; }
		if (PinName.Equals(TEXT("Roughness"), ESearchCase::IgnoreCase)) { OutProp = MP_Roughness; return true; }
		if (PinName.Equals(TEXT("Anisotropy"), ESearchCase::IgnoreCase)) { OutProp = MP_Anisotropy; return true; }
		if (PinName.Equals(TEXT("Emissive Color"), ESearchCase::IgnoreCase) || PinName.Equals(TEXT("Emissive"), ESearchCase::IgnoreCase)) { OutProp = MP_EmissiveColor; return true; }
		if (PinName.Equals(TEXT("Opacity"), ESearchCase::IgnoreCase)) { OutProp = MP_Opacity; return true; }
		if (PinName.Equals(TEXT("Opacity Mask"), ESearchCase::IgnoreCase) || PinName.Equals(TEXT("OpacityMask"), ESearchCase::IgnoreCase)) { OutProp = MP_OpacityMask; return true; }
		if (PinName.Equals(TEXT("Normal"), ESearchCase::IgnoreCase)) { OutProp = MP_Normal; return true; }
		if (PinName.Equals(TEXT("Tangent"), ESearchCase::IgnoreCase)) { OutProp = MP_Tangent; return true; }
		if (PinName.Equals(TEXT("World Position Offset"), ESearchCase::IgnoreCase) || PinName.Equals(TEXT("WPO"), ESearchCase::IgnoreCase)) { OutProp = MP_WorldPositionOffset; return true; }
		if (PinName.Equals(TEXT("Ambient Occlusion"), ESearchCase::IgnoreCase) || PinName.Equals(TEXT("AmbientOcclusion"), ESearchCase::IgnoreCase)) { OutProp = MP_AmbientOcclusion; return true; }
		if (PinName.Equals(TEXT("Subsurface Color"), ESearchCase::IgnoreCase) || PinName.Equals(TEXT("Subsurface"), ESearchCase::IgnoreCase)) { OutProp = MP_SubsurfaceColor; return true; }
		if (PinName.Equals(TEXT("Refraction"), ESearchCase::IgnoreCase)) { OutProp = MP_Refraction; return true; }
		if (PinName.Equals(TEXT("Pixel Depth Offset"), ESearchCase::IgnoreCase)) { OutProp = MP_PixelDepthOffset; return true; }
		if (PinName.Equals(TEXT("Shading Model"), ESearchCase::IgnoreCase) || PinName.Equals(TEXT("ShadingModel"), ESearchCase::IgnoreCase)) { OutProp = MP_ShadingModel; return true; }
		if (PinName.Equals(TEXT("Custom Data 0"), ESearchCase::IgnoreCase) || PinName.Equals(TEXT("CustomData0"), ESearchCase::IgnoreCase)) { OutProp = MP_CustomData0; return true; }
		if (PinName.Equals(TEXT("Custom Data 1"), ESearchCase::IgnoreCase) || PinName.Equals(TEXT("CustomData1"), ESearchCase::IgnoreCase)) { OutProp = MP_CustomData1; return true; }
		return false;
	};

	// 3. Reconstruct 1:1 UE5 Material Expression graph from GraphNodes + GraphLinks
	TMap<FString, UMaterialExpression*> CreatedNodes;
	const TArray<TSharedPtr<FJsonValue>>* GraphNodes = nullptr;
	if (MatObj->TryGetArrayField(TEXT("GraphNodes"), GraphNodes) && GraphNodes && GraphNodes->Num() > 0)
	{
		for (const TSharedPtr<FJsonValue>& Val : *GraphNodes)
		{
			const TSharedPtr<FJsonObject> NodeObj = Val->AsObject();
			if (!NodeObj.IsValid()) continue;

			const FString NodeName = NodeObj->GetStringField(TEXT("NodeName"));
			const FString ExprClassName = NodeObj->GetStringField(TEXT("ExpressionClass"));
			const int32 PosX = static_cast<int32>(NodeObj->GetNumberField(TEXT("PosX")));
			const int32 PosY = static_cast<int32>(NodeObj->GetNumberField(TEXT("PosY")));

			if (ExprClassName.IsEmpty()) continue;

			const FString ClassPath = ExprClassName.StartsWith(TEXT("/"))
				? ExprClassName
				: FString::Printf(TEXT("/Script/Engine.%s"), *ExprClassName);

			UClass* ExprClass = StaticLoadClass(UMaterialExpression::StaticClass(), nullptr, *ClassPath);
			if (!ExprClass)
			{
				UE_LOG(LogUExplorerImporter, Warning, TEXT("Skipping unknown material expression class: %s"), *ClassPath);
				continue;
			}

			UMaterialExpression* Expr = UMaterialEditingLibrary::CreateMaterialExpression(NewMat, ExprClass, PosX, PosY);
			if (!Expr) continue;

			// Apply all exported UE expression properties via reflection
			const TSharedPtr<FJsonObject>* PropsObj = nullptr;
			if (NodeObj->TryGetObjectField(TEXT("Properties"), PropsObj) && PropsObj)
			{
				for (const auto& PropPair : (*PropsObj)->Values)
				{
					const FString PropKey(PropPair.Key);
					if (PropKey.Equals(TEXT("Texture"), ESearchCase::IgnoreCase) ||
						PropKey.Equals(TEXT("MaterialExpressionGuid"), ESearchCase::IgnoreCase))
					{
						continue;
					}

					if (FProperty* Prop = Expr->GetClass()->FindPropertyByName(FName(*PropKey)))
					{
						const FString PropVal = PropPair.Value->AsString();
						Prop->ImportText_Direct(*PropVal, Prop->ContainerPtrToValuePtr<void>(Expr), Expr, PPF_None);
					}
				}
			}

			// Assign imported UTexture2D if this is a texture sampler node
			FString TexName;
			if (NodeObj->TryGetStringField(TEXT("TextureName"), TexName) && !TexName.IsEmpty())
			{
				if (UTexture** FoundTex = ImportedAnyTextures.Find(TexName))
				{
					if (UMaterialExpressionTextureBase* TexBase = Cast<UMaterialExpressionTextureBase>(Expr))
					{
						TexBase->Texture = *FoundTex;
						if ((*FoundTex)->CompressionSettings == TC_Normalmap)
							TexBase->SamplerType = SAMPLERTYPE_Normal;
						else if ((*FoundTex)->CompressionSettings == TC_Masks)
							TexBase->SamplerType = SAMPLERTYPE_Masks;
					}
				}
			}

			CreatedNodes.Add(NodeName, Expr);
		}

		// Connect all node-to-node and node-to-root pins with smart fallback for UE5 unnamed pins
		auto ConnectPropertySmart = [](UMaterialExpression* FromExpr, const FString& FromPin, EMaterialProperty MatProp) -> bool
		{
			if (UMaterialEditingLibrary::ConnectMaterialProperty(FromExpr, FromPin, MatProp)) return true;
			if (!FromPin.IsEmpty() && UMaterialEditingLibrary::ConnectMaterialProperty(FromExpr, TEXT(""), MatProp)) return true;
			return false;
		};

		auto ConnectExpressionsSmart = [NewMat](UMaterialExpression* FromExpr, const FString& FromPin, UMaterialExpression* ToExpr, const FString& ToPin) -> bool
		{
			// Guard TextureSample UVs/Coordinates against float3/LWCVector3 -> float2 SM6 compile errors
			const bool bIsTexCoordPin = Cast<UMaterialExpressionTextureBase>(ToExpr) != nullptr &&
				(ToPin.Equals(TEXT("UVs"), ESearchCase::IgnoreCase) || ToPin.Equals(TEXT("Coordinates"), ESearchCase::IgnoreCase));

			UMaterialExpression* EffectiveFrom = FromExpr;
			FString EffectiveFromPin = FromPin;

			if (bIsTexCoordPin)
			{
				const bool bIs3Or4Chan =
					FromExpr->IsA<UMaterialExpressionWorldPosition>() ||
					FromExpr->IsA<UMaterialExpressionVectorParameter>() ||
					FromExpr->IsA<UMaterialExpressionConstant3Vector>() ||
					FromExpr->IsA<UMaterialExpressionConstant4Vector>();
				const bool bIsFullVectorPin = FromPin.IsEmpty() ||
					FromPin.Equals(TEXT("Output"), ESearchCase::IgnoreCase) ||
					FromPin.Equals(TEXT("RGB"), ESearchCase::IgnoreCase) ||
					FromPin.Equals(TEXT("RGBA"), ESearchCase::IgnoreCase);

				if (bIs3Or4Chan && bIsFullVectorPin)
				{
					if (UMaterialExpressionComponentMask* Mask = Cast<UMaterialExpressionComponentMask>(
						UMaterialEditingLibrary::CreateMaterialExpression(NewMat, UMaterialExpressionComponentMask::StaticClass(),
							(FromExpr->MaterialExpressionEditorX + ToExpr->MaterialExpressionEditorX) / 2,
							ToExpr->MaterialExpressionEditorY)))
					{
						Mask->R = 1; Mask->G = 1; Mask->B = 0; Mask->A = 0;
						if (!UMaterialEditingLibrary::ConnectMaterialExpressions(FromExpr, FromPin, Mask, TEXT("")))
							UMaterialEditingLibrary::ConnectMaterialExpressions(FromExpr, TEXT(""), Mask, TEXT(""));
						EffectiveFrom = Mask;
						EffectiveFromPin = TEXT("");
					}
				}

				if (UMaterialEditingLibrary::ConnectMaterialExpressions(EffectiveFrom, EffectiveFromPin, ToExpr, TEXT("UVs"))) return true;
				if (UMaterialEditingLibrary::ConnectMaterialExpressions(EffectiveFrom, TEXT(""), ToExpr, TEXT("UVs"))) return true;
				if (UMaterialEditingLibrary::ConnectMaterialExpressions(EffectiveFrom, EffectiveFromPin, ToExpr, TEXT("Coordinates"))) return true;
				if (UMaterialEditingLibrary::ConnectMaterialExpressions(EffectiveFrom, TEXT(""), ToExpr, TEXT("Coordinates"))) return true;
				return false;
			}

			if (UMaterialEditingLibrary::ConnectMaterialExpressions(EffectiveFrom, EffectiveFromPin, ToExpr, ToPin)) return true;
			if (!EffectiveFromPin.IsEmpty() && UMaterialEditingLibrary::ConnectMaterialExpressions(EffectiveFrom, TEXT(""), ToExpr, ToPin)) return true;

			// Only fall back to unnamed input pin ("") for unary/generic input pin names — never hijack multi-input nodes like TextureSample
			const bool bIsUnaryInputName = ToPin.IsEmpty() ||
				ToPin.Equals(TEXT("Input"), ESearchCase::IgnoreCase) ||
				ToPin.Equals(TEXT("Value"), ESearchCase::IgnoreCase) ||
				ToPin.Equals(TEXT("In"), ESearchCase::IgnoreCase) ||
				ToPin.Equals(TEXT("X"), ESearchCase::IgnoreCase);

			if (bIsUnaryInputName && !Cast<UMaterialExpressionTextureBase>(ToExpr))
			{
				if (UMaterialEditingLibrary::ConnectMaterialExpressions(EffectiveFrom, EffectiveFromPin, ToExpr, TEXT(""))) return true;
				if (!EffectiveFromPin.IsEmpty() && UMaterialEditingLibrary::ConnectMaterialExpressions(EffectiveFrom, TEXT(""), ToExpr, TEXT(""))) return true;
			}
			return false;
		};

		const TArray<TSharedPtr<FJsonValue>>* GraphLinks = nullptr;
		if (MatObj->TryGetArrayField(TEXT("GraphLinks"), GraphLinks) && GraphLinks)
		{
			for (const TSharedPtr<FJsonValue>& Val : *GraphLinks)
			{
				const TSharedPtr<FJsonObject> LinkObj = Val->AsObject();
				if (!LinkObj.IsValid()) continue;

				const FString FromNode = LinkObj->GetStringField(TEXT("FromNode"));
				const FString FromPin = LinkObj->GetStringField(TEXT("FromPin"));
				const FString ToNode = LinkObj->GetStringField(TEXT("ToNode"));
				const FString ToPin = LinkObj->GetStringField(TEXT("ToPin"));

				UMaterialExpression* FromExpr = CreatedNodes.FindRef(FromNode);
				if (!FromExpr) continue;

				if (ToNode.Equals(TEXT("Root"), ESearchCase::IgnoreCase))
				{
					EMaterialProperty MatProp = MP_BaseColor;
					if (MapRootPin(ToPin, MatProp))
					{
						ConnectPropertySmart(FromExpr, FromPin, MatProp);
					}
				}
				else if (UMaterialExpression* ToExpr = CreatedNodes.FindRef(ToNode))
				{
					ConnectExpressionsSmart(FromExpr, FromPin, ToExpr, ToPin);
				}
			}
		}
	}

	// Fallback: if no graph nodes were reconstructed, wire imported textures into standard PBR pins
	if (CreatedNodes.Num() == 0)
	{
		int32 NodeY = -300;
		for (const auto& Pair : ImportedTextures)
		{
			const FString& TexName = Pair.Key;
			UTexture2D* Tex = Pair.Value;
			UMaterialExpressionTextureSampleParameter2D* TexExpr = Cast<UMaterialExpressionTextureSampleParameter2D>(
				UMaterialEditingLibrary::CreateMaterialExpression(NewMat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -480, NodeY));
			if (!TexExpr) continue;

			TexExpr->ParameterName = FName(*TexName);
			TexExpr->Texture = Tex;
			if (Tex->CompressionSettings == TC_Normalmap)
			{
				TexExpr->SamplerType = SAMPLERTYPE_Normal;
				UMaterialEditingLibrary::ConnectMaterialProperty(TexExpr, TEXT("RGB"), MP_Normal);
			}
			else if (Tex->CompressionSettings == TC_Masks)
			{
				TexExpr->SamplerType = SAMPLERTYPE_Masks;
				UMaterialEditingLibrary::ConnectMaterialProperty(TexExpr, TEXT("R"), MP_Specular);
				UMaterialEditingLibrary::ConnectMaterialProperty(TexExpr, TEXT("G"), MP_Metallic);
				UMaterialEditingLibrary::ConnectMaterialProperty(TexExpr, TEXT("B"), MP_Roughness);
			}
			else if (TexName.Contains(TEXT("Emissive")))
			{
				UMaterialEditingLibrary::ConnectMaterialProperty(TexExpr, TEXT("RGB"), MP_EmissiveColor);
			}
			else
			{
				UMaterialEditingLibrary::ConnectMaterialProperty(TexExpr, TEXT("RGB"), MP_BaseColor);
			}
			NodeY += 240;
		}
	}

	UMaterialEditingLibrary::RecompileMaterial(NewMat);
	const FMaterialStatistics MatStats = UMaterialEditingLibrary::GetStatistics(NewMat);
	if (MatStats.NumPixelShaderInstructions <= 0)
	{
		if (FApp::CanEverRender())
		{
			UE_LOG(LogTemp, Error, TEXT("[UExplorerBridge] Material '%s' failed to compile (0 PS instructions)."), *NewMat->GetName());
		}
		else
		{
			// GetStatistics() requires a renderer; in -nullrhi commandlets it always returns zero.
			UE_LOG(LogUExplorerImporter, Display, TEXT("[UExplorerBridge] Material '%s' shader statistics unavailable (rendering disabled)."), *NewMat->GetName());
		}
	}
	else
	{
		UE_LOG(LogTemp, Display, TEXT("[UExplorerBridge] Material '%s' compiled: VS=%d PS=%d Samplers=%d TexSamples=%d"),
			*NewMat->GetName(), MatStats.NumVertexShaderInstructions, MatStats.NumPixelShaderInstructions,
			MatStats.NumSamplers, MatStats.NumPixelTextureSamples);
	}
	NewMat->MarkPackageDirty();
	return NewMat;
}

UBlueprint* FUExplorerAssetImporter::ImportBlueprintFromJson(const FString& BlueprintJsonPath)
{
	// Standalone Blueprint import for a double-clicked ghost item: materializes the component tree
	// (meshes, relative transforms) ONLY — deliberately does NOT reconstruct the Kismet event graph.
	// Reuses the exact SCS-node-building approach already proven inside the World-import's per-actor
	// Blueprint handling, just driven from a standalone "blueprint.json" instead of a World actor entry.
	TSharedPtr<FJsonObject> BpObj = LoadJsonObjectFromFile(BlueprintJsonPath);
	if (!BpObj.IsValid())
	{
		return nullptr;
	}

	FString RawBpName;
	BpObj->TryGetStringField(TEXT("BlueprintName"), RawBpName);
	const FString SafeBpName = SanitizeAssetName(RawBpName);
	if (SafeBpName.IsEmpty())
	{
		UE_LOG(LogUExplorerImporter, Warning, TEXT("ImportBlueprintFromJson: missing BlueprintName in %s"), *BlueprintJsonPath);
		return nullptr;
	}

	FString BpPkgPath;
	BpObj->TryGetStringField(TEXT("BlueprintPackagePath"), BpPkgPath);
	const FString BpDestFolder = PackagePathToDestFolder(BpPkgPath, TEXT("/Game/UExplorer/Blueprints"));
	const FString BpFullPath = FString::Printf(TEXT("%s/%s.%s"), *BpDestFolder, *SafeBpName, *SafeBpName);

	UBlueprint* BP = LoadObject<UBlueprint>(nullptr, *BpFullPath);
	if (!BP)
	{
		const FString PkgName = FString::Printf(TEXT("%s/%s"), *BpDestFolder, *SafeBpName);
		UPackage* BpPkg = CreatePackage(*PkgName);
		if (!BpPkg)
		{
			return nullptr;
		}
		BP = FKismetEditorUtilities::CreateBlueprint(
			AActor::StaticClass(), BpPkg, FName(*SafeBpName), BPTYPE_Normal,
			UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
	}
	if (!BP || !BP->SimpleConstructionScript)
	{
		return nullptr;
	}

	// Clear any existing SCS nodes before rebuilding (re-importing the same Blueprint replaces them).
	TArray<USCS_Node*> OldNodes = BP->SimpleConstructionScript->GetAllNodes();
	for (USCS_Node* OldNode : OldNodes)
	{
		if (OldNode) BP->SimpleConstructionScript->RemoveNode(OldNode);
	}

	USCS_Node* RootNode = BP->SimpleConstructionScript->CreateNode(USceneComponent::StaticClass(), TEXT("DefaultSceneRoot"));
	BP->SimpleConstructionScript->AddNode(RootNode);

	const TArray<TSharedPtr<FJsonValue>>* Comps = nullptr;
	if (BpObj->TryGetArrayField(TEXT("Components"), Comps) && Comps)
	{
		int32 CompIdx = 0;
		for (const TSharedPtr<FJsonValue>& CVal : *Comps)
		{
			const TSharedPtr<FJsonObject> CObj = CVal->AsObject();
			if (!CObj.IsValid()) continue;
			FString CompMeshJson;
			if (!CObj->TryGetStringField(TEXT("MeshJson"), CompMeshJson) || CompMeshJson.IsEmpty()) continue;
			UStaticMesh* CompSM = ImportStaticMeshFromJson(CompMeshJson);
			if (!CompSM) continue;

			FString CompName;
			CObj->TryGetStringField(TEXT("CompName"), CompName);
			const FString SafeCompName = SanitizeAssetName(CompName.IsEmpty() ? FString::Printf(TEXT("Mesh_%d"), CompIdx) : FString::Printf(TEXT("%s_%d"), *CompName, CompIdx));
			++CompIdx;

			if (USCS_Node* MeshNode = BP->SimpleConstructionScript->CreateNode(UStaticMeshComponent::StaticClass(), FName(*SafeCompName)))
			{
				if (UStaticMeshComponent* MeshTemplate = Cast<UStaticMeshComponent>(MeshNode->ComponentTemplate))
				{
					MeshTemplate->SetStaticMesh(CompSM);

					const TArray<TSharedPtr<FJsonValue>>* LocArr = nullptr;
					const TArray<TSharedPtr<FJsonValue>>* RotArr = nullptr;
					const TArray<TSharedPtr<FJsonValue>>* SclArr = nullptr;
					FVector RelLoc = FVector::ZeroVector;
					FRotator RelRot = FRotator::ZeroRotator;
					FVector RelScale = FVector::OneVector;
					if (CObj->TryGetArrayField(TEXT("RelLocationCm"), LocArr) && LocArr && LocArr->Num() == 3)
						RelLoc = FVector((*LocArr)[0]->AsNumber(), (*LocArr)[1]->AsNumber(), (*LocArr)[2]->AsNumber());
					if (CObj->TryGetArrayField(TEXT("RelRotationDeg"), RotArr) && RotArr && RotArr->Num() == 3)
						RelRot = FRotator((*RotArr)[0]->AsNumber(), (*RotArr)[1]->AsNumber(), (*RotArr)[2]->AsNumber());
					if (CObj->TryGetArrayField(TEXT("RelScale"), SclArr) && SclArr && SclArr->Num() == 3)
						RelScale = FVector((*SclArr)[0]->AsNumber(), (*SclArr)[1]->AsNumber(), (*SclArr)[2]->AsNumber());
					MeshTemplate->SetRelativeLocation(RelLoc);
					MeshTemplate->SetRelativeRotation(RelRot);
					MeshTemplate->SetRelativeScale3D(RelScale);
				}
				RootNode->AddChildNode(MeshNode);
			}
		}
	}

	FKismetEditorUtilities::CompileBlueprint(BP);
	BP->MarkPackageDirty();
	return BP;
}

static int32 ResolveStaticMeshSlotIndex(UStaticMesh* Mesh, int32 OrigSlotIdx)
{
	if (!Mesh) return OrigSlotIdx;
	const FName TargetSlot(*FString::Printf(TEXT("MaterialSlot_%d"), OrigSlotIdx));
	const TArray<FStaticMaterial>& StaticMats = Mesh->GetStaticMaterials();
	for (int32 i = 0; i < StaticMats.Num(); ++i)
	{
		if (StaticMats[i].MaterialSlotName == TargetSlot || StaticMats[i].ImportedMaterialSlotName == TargetSlot)
		{
			return i;
		}
	}
	return OrigSlotIdx;
}

UStaticMesh* FUExplorerAssetImporter::ImportStaticMeshFromJson(const FString& MeshJsonPath, bool bForceRebuild)
{
	FScopedMaterialImportCache LocalMeshCache(/*bSetBatch=*/true);
	if (!bForceRebuild && GActiveStaticMeshImportCache)
	{
		if (const TWeakObjectPtr<UStaticMesh>* Cached = GActiveStaticMeshImportCache->Find(MeshJsonPath))
		{
			if (Cached->IsValid())
			{
				return Cached->Get();
			}
		}
	}

	TSharedPtr<FJsonObject> MeshObj = LoadJsonObjectFromFile(MeshJsonPath);
	if (!MeshObj.IsValid())
	{
		return nullptr;
	}

	const FString RawName = MeshObj->GetStringField(TEXT("Name"));
	const FString AssetName = SanitizeAssetName(RawName);
	const FString ObjFile = MeshObj->GetStringField(TEXT("ObjFile"));
	FString MeshPkgPath;
	MeshObj->TryGetStringField(TEXT("PackagePath"), MeshPkgPath);
	const FString DestFolder = PackagePathToDestFolder(MeshPkgPath, TEXT("/Game/UExplorer/Meshes"));
	const FString FullPath = FString::Printf(TEXT("%s/%s.%s"), *DestFolder, *AssetName, *AssetName);

	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FullPath);
	if (Mesh && !bForceRebuild)
	{
		if (GActiveStaticMeshImportCache)
		{
			GActiveStaticMeshImportCache->Add(MeshJsonPath, Mesh);
		}
		return Mesh;
	}

	if (!Mesh && FPaths::FileExists(ObjFile))
	{
		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
		UAutomatedAssetImportData* ImportData = NewObject<UAutomatedAssetImportData>();
		ImportData->bReplaceExisting = true;
		ImportData->DestinationPath = DestFolder;
		ImportData->Filenames.Add(ObjFile);

		FScopedDisableInterchangeBrowserSync ScopeDisableBrowserSync;
		TArray<UObject*> Imported = AssetTools.ImportAssetsAutomated(ImportData);
		for (UObject* Obj : Imported)
		{
			if (UStaticMesh* SM = Cast<UStaticMesh>(Obj))
			{
				Mesh = SM;
				break;
			}
		}
	}

	if (!Mesh)
	{
		UE_LOG(LogUExplorerImporter, Warning, TEXT("ImportStaticMeshFromJson: failed to load/import '%s' (ObjFile='%s')"), *AssetName, *ObjFile);
		return nullptr;
	}

	// Disable Nanite on imported OBJ/fallback meshes: older UE versions lack Nanite, and UE 5.x Nanite defaults
	// can break fallback geometry, UVs, normals, WPO, or masked/translucent materials.
#if !UE_VERSION_OLDER_THAN(5, 7, 0)
	{
		FMeshNaniteSettings NaniteCfg = Mesh->GetNaniteSettings();
		if (NaniteCfg.bEnabled)
		{
			NaniteCfg.bEnabled = false;
			Mesh->SetNaniteSettings(NaniteCfg);
		}
	}
#elif !UE_VERSION_OLDER_THAN(5, 0, 0)
	if (Mesh->NaniteSettings.bEnabled)
	{
		Mesh->NaniteSettings.bEnabled = false;
	}
#endif

	bool bAppliedAttribs = false;
	// Apply extra UV channels (UV1+, e.g. BaseSimple_4Layers layer index) & VertexColors from mesh_attribs.bin
	FString AttribsFile;
	if (MeshObj->TryGetStringField(TEXT("AttribsFile"), AttribsFile) && !AttribsFile.IsEmpty() && FPaths::FileExists(AttribsFile))
	{
		TArray<uint8> Bytes;
		if (FFileHelper::LoadFileToArray(Bytes, *AttribsFile) && Bytes.Num() >= 20)
		{
			const uint8* Ptr = Bytes.GetData();
			auto ReadI32 = [&](int32& Off) -> int32 { int32 V = 0; FMemory::Memcpy(&V, Ptr + Off, 4); Off += 4; return V; };
			int32 Off = 0;
			const uint32 Magic = static_cast<uint32>(ReadI32(Off));
			const int32 VCount = ReadI32(Off);
			const int32 ExtraUvCount = ReadI32(Off);
			const int32 HasColors = ReadI32(Off);
			const int32 ICount = ReadI32(Off);
			const int32 ExpectedSize = 20 + ExtraUvCount * VCount * 8 + (HasColors ? VCount * 4 : 0) + ICount * 4;
			if (Magic == 0x4D415452u && VCount > 0 && ICount > 0 && Bytes.Num() >= ExpectedSize)
			{
				const float* UvData = reinterpret_cast<const float*>(Ptr + Off);
				Off += ExtraUvCount * VCount * 8;
				const uint8* ColorData = HasColors ? (Ptr + Off) : nullptr;
				if (HasColors) Off += VCount * 4;
				const int32* IndicesData = reinterpret_cast<const int32*>(Ptr + Off);

				if (FMeshDescription* MD = Mesh->GetMeshDescription(0))
				{
					const int32 NumTris = MD->Triangles().Num();
					if (NumTris * 3 == ICount)
					{
						FStaticMeshAttributes Attrs(*MD);
						TVertexInstanceAttributesRef<FVector2f> UVs = Attrs.GetVertexInstanceUVs();
						TVertexInstanceAttributesRef<FVector4f> Colors = Attrs.GetVertexInstanceColors();
						if (ExtraUvCount > 0 && UVs.GetNumChannels() < 1 + ExtraUvCount)
						{
							UVs.SetNumChannels(1 + ExtraUvCount);
						}

						int32 CornerIdx = 0;
						for (const FTriangleID TriID : MD->Triangles().GetElementIDs())
						{
							TArrayView<const FVertexInstanceID> TriInsts = MD->GetTriangleVertexInstances(TriID);
							for (int32 k = 0; k < 3; ++k)
							{
								const int32 VIdx = IndicesData[CornerIdx++];
								if (VIdx >= 0 && VIdx < VCount)
								{
									const FVertexInstanceID InstID = TriInsts[k];
									for (int32 c = 0; c < ExtraUvCount; ++c)
									{
										const int32 Base = (c * VCount + VIdx) * 2;
										UVs.Set(InstID, 1 + c, FVector2f(UvData[Base], UvData[Base + 1]));
									}
									if (ColorData)
									{
										const uint8* C = ColorData + VIdx * 4;
										Colors[InstID] = FVector4f(FLinearColor::FromSRGBColor(FColor(C[0], C[1], C[2], C[3])));
									}
								}
							}
						}
						// Commit without calling Build() here; PostEditChange() below rebuilds once after materials are assigned.
						Mesh->CommitMeshDescription(0);
						bAppliedAttribs = true;
					}
					else
					{
						UE_LOG(LogUExplorerImporter, Warning, TEXT("StaticMesh '%s' triangle count mismatch (%d*3 vs %d), skipping extra attribs"), *AssetName, NumTris, ICount);
					}
				}
			}
		}
	}

	bool bAssignedMats = false;
	// Import & assign all slot materials (and their textures!)
	const TArray<TSharedPtr<FJsonValue>>* MatsArr = nullptr;
	if (MeshObj->TryGetArrayField(TEXT("Materials"), MatsArr) && MatsArr)
	{
		for (const TSharedPtr<FJsonValue>& Val : *MatsArr)
		{
			const TSharedPtr<FJsonObject> SlotObj = Val->AsObject();
			if (!SlotObj.IsValid()) continue;
			const int32 SlotIdx = SlotObj->GetIntegerField(TEXT("SlotIndex"));
			if (SlotIdx < 0) continue;
			const FString MatJson = SlotObj->GetStringField(TEXT("MaterialJson"));
			if (UMaterialInterface* Mat = ImportMaterialFromJson(MatJson))
			{
				const int32 TargetIdx = ResolveStaticMeshSlotIndex(Mesh, SlotIdx);
				Mesh->SetMaterial(TargetIdx, Mat);
				bAssignedMats = true;
			}
		}
	}

	if (bAppliedAttribs || bAssignedMats)
	{
		Mesh->PostEditChange();
		Mesh->MarkPackageDirty();
	}

	bool bAppliedCollision = false;
	// Rebuild simple collision (AggGeom) + collision trace/settings from mesh.json Collision.
	if (const TSharedPtr<FJsonObject>* ColObjPtr = nullptr; MeshObj->TryGetObjectField(TEXT("Collision"), ColObjPtr) && ColObjPtr && ColObjPtr->IsValid())
	{
		const TSharedPtr<FJsonObject>& ColObj = *ColObjPtr;
		auto ReadVec3 = [&](const TCHAR* Key, const FVector& Def) -> FVector
		{
			const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
			if (ColObj->TryGetArrayField(Key, A) && A && A->Num() >= 3)
				return FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
			return Def;
		};
		auto ReadRot = [&](const TSharedPtr<FJsonObject>& Obj, const TCHAR* Key) -> FRotator
		{
			const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
			if (Obj->TryGetArrayField(Key, A) && A && A->Num() >= 3)
				return FRotator((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
			return FRotator::ZeroRotator;
		};

		Mesh->CreateBodySetup();
		UBodySetup* BS = Mesh->GetBodySetup();
		if (BS)
		{
			BS->Modify();
			BS->AggGeom.SphereElems.Reset();
			BS->AggGeom.BoxElems.Reset();
			BS->AggGeom.SphylElems.Reset();
			BS->AggGeom.ConvexElems.Reset();
			BS->AggGeom.TaperedCapsuleElems.Reset();

			auto ReadShapeCommon = [](const TSharedPtr<FJsonObject>& Obj, FKShapeElem& Elem)
			{
				FString ElemName;
				if (Obj->TryGetStringField(TEXT("Name"), ElemName) && !ElemName.IsEmpty())
					Elem.SetName(FName(*ElemName));
				double Num = 0.0;
				if (Obj->TryGetNumberField(TEXT("RestOffset"), Num)) Elem.RestOffset = static_cast<float>(Num);
				bool bMass = true;
				if (Obj->TryGetBoolField(TEXT("bContributeToMass"), bMass)) Elem.SetContributeToMass(bMass);
				if (Obj->TryGetNumberField(TEXT("CollisionEnabled"), Num))
					Elem.SetCollisionEnabled(static_cast<ECollisionEnabled::Type>(static_cast<uint8>(Num)));
			};

			const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
			if (ColObj->TryGetArrayField(TEXT("Boxes"), Arr) && Arr)
			{
				for (const TSharedPtr<FJsonValue>& V : *Arr)
				{
					const TSharedPtr<FJsonObject> O = V->AsObject();
					if (!O.IsValid()) continue;
					FKBoxElem E;
					ReadShapeCommon(O, E);
					E.Center = ReadVec3(TEXT("Center"), FVector::ZeroVector);
					E.Rotation = ReadRot(O, TEXT("Rotation"));
					double N = 0.0;
					if (O->TryGetNumberField(TEXT("X"), N)) E.X = static_cast<float>(N);
					if (O->TryGetNumberField(TEXT("Y"), N)) E.Y = static_cast<float>(N);
					if (O->TryGetNumberField(TEXT("Z"), N)) E.Z = static_cast<float>(N);
					BS->AggGeom.BoxElems.Add(E);
				}
			}
			if (ColObj->TryGetArrayField(TEXT("Spheres"), Arr) && Arr)
			{
				for (const TSharedPtr<FJsonValue>& V : *Arr)
				{
					const TSharedPtr<FJsonObject> O = V->AsObject();
					if (!O.IsValid()) continue;
					FKSphereElem E;
					ReadShapeCommon(O, E);
					E.Center = ReadVec3(TEXT("Center"), FVector::ZeroVector);
					double N = 0.0;
					if (O->TryGetNumberField(TEXT("Radius"), N)) E.Radius = static_cast<float>(N);
					BS->AggGeom.SphereElems.Add(E);
				}
			}
			if (ColObj->TryGetArrayField(TEXT("Capsules"), Arr) && Arr)
			{
				for (const TSharedPtr<FJsonValue>& V : *Arr)
				{
					const TSharedPtr<FJsonObject> O = V->AsObject();
					if (!O.IsValid()) continue;
					FKSphylElem E;
					ReadShapeCommon(O, E);
					E.Center = ReadVec3(TEXT("Center"), FVector::ZeroVector);
					E.Rotation = ReadRot(O, TEXT("Rotation"));
					double N = 0.0;
					if (O->TryGetNumberField(TEXT("Radius"), N)) E.Radius = static_cast<float>(N);
					if (O->TryGetNumberField(TEXT("Length"), N)) E.Length = static_cast<float>(N);
					BS->AggGeom.SphylElems.Add(E);
				}
			}
			if (ColObj->TryGetArrayField(TEXT("TaperedCapsules"), Arr) && Arr)
			{
				for (const TSharedPtr<FJsonValue>& V : *Arr)
				{
					const TSharedPtr<FJsonObject> O = V->AsObject();
					if (!O.IsValid()) continue;
					FKTaperedCapsuleElem E;
					ReadShapeCommon(O, E);
					E.Center = ReadVec3(TEXT("Center"), FVector::ZeroVector);
					E.Rotation = ReadRot(O, TEXT("Rotation"));
					double N = 0.0;
					if (O->TryGetNumberField(TEXT("Radius0"), N)) E.Radius0 = static_cast<float>(N);
					if (O->TryGetNumberField(TEXT("Radius1"), N)) E.Radius1 = static_cast<float>(N);
					if (O->TryGetNumberField(TEXT("Length"), N)) E.Length = static_cast<float>(N);
					BS->AggGeom.TaperedCapsuleElems.Add(E);
				}
			}
			if (ColObj->TryGetArrayField(TEXT("Convex"), Arr) && Arr)
			{
				for (const TSharedPtr<FJsonValue>& V : *Arr)
				{
					const TSharedPtr<FJsonObject> O = V->AsObject();
					if (!O.IsValid()) continue;
					FKConvexElem E;
					ReadShapeCommon(O, E);
					const TArray<TSharedPtr<FJsonValue>>* Verts = nullptr;
					if (O->TryGetArrayField(TEXT("VertexData"), Verts) && Verts)
					{
						const int32 NumVerts = Verts->Num() / 3;
						E.VertexData.Reserve(NumVerts);
						for (int32 vi = 0; vi < NumVerts; ++vi)
						{
							E.VertexData.Add(FVector(
								(*Verts)[vi * 3]->AsNumber(),
								(*Verts)[vi * 3 + 1]->AsNumber(),
								(*Verts)[vi * 3 + 2]->AsNumber()));
						}
					}
					const TArray<TSharedPtr<FJsonValue>>* Idx = nullptr;
					if (O->TryGetArrayField(TEXT("IndexData"), Idx) && Idx)
					{
						E.IndexData.Reserve(Idx->Num());
						for (const TSharedPtr<FJsonValue>& IV : *Idx)
							E.IndexData.Add(static_cast<int32>(IV->AsNumber()));
					}
					const TSharedPtr<FJsonObject>* XfObj = nullptr;
					if (O->TryGetObjectField(TEXT("Transform"), XfObj) && XfObj && XfObj->IsValid())
					{
						auto ReadV3 = [&](const TCHAR* Key, const FVector& Def) -> FVector
						{
							const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
							if ((*XfObj)->TryGetArrayField(Key, A) && A && A->Num() >= 3)
								return FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
							return Def;
						};
						FVector Loc = ReadV3(TEXT("Location"), FVector::ZeroVector);
						FVector Scl = ReadV3(TEXT("Scale3D"), FVector::OneVector);
						FQuat Rot = FQuat::Identity;
						const TArray<TSharedPtr<FJsonValue>>* QA = nullptr;
						if ((*XfObj)->TryGetArrayField(TEXT("Rotation"), QA) && QA && QA->Num() >= 4)
							Rot = FQuat((*QA)[0]->AsNumber(), (*QA)[1]->AsNumber(), (*QA)[2]->AsNumber(), (*QA)[3]->AsNumber());
						E.SetTransform(FTransform(Rot, Loc, Scl));
					}
					E.UpdateElemBox();
					BS->AggGeom.ConvexElems.Add(E);
				}
			}

			double Num = 0.0;
			if (ColObj->TryGetNumberField(TEXT("CollisionTraceFlag"), Num))
				BS->CollisionTraceFlag = static_cast<ECollisionTraceFlag>(static_cast<int32>(Num));
			bool bDbl = false;
			if (ColObj->TryGetBoolField(TEXT("DoubleSidedGeometry"), bDbl))
				BS->bDoubleSidedGeometry = bDbl;

			// DefaultInstance: profile name, collision enabled, object type.
			// Apply explicit values first, then the profile last (mirrors UE's FixupData -> LoadProfileData):
			// a valid profile owns/derives CollisionEnabled/ObjectType/Responses while keeping the profile name;
			// an unknown profile falls back to Custom without discarding the explicit values above.
			if (ColObj->TryGetNumberField(TEXT("CollisionEnabled"), Num))
				BS->DefaultInstance.SetCollisionEnabled(static_cast<ECollisionEnabled::Type>(static_cast<uint8>(Num)));
			Num = 0.0;
			if (ColObj->TryGetNumberField(TEXT("ObjectType"), Num))
				BS->DefaultInstance.SetObjectType(static_cast<ECollisionChannel>(static_cast<uint8>(Num)));
			bool bSim = false;
			if (ColObj->TryGetBoolField(TEXT("SimulatePhysics"), bSim))
				BS->DefaultInstance.bSimulatePhysics = bSim;
			FString Profile;
			if (ColObj->TryGetStringField(TEXT("CollisionProfileName"), Profile) && !Profile.IsEmpty())
				BS->DefaultInstance.SetCollisionProfileName(FName(*Profile));

			BS->InvalidatePhysicsData();
			BS->CreatePhysicsMeshes();
			BS->MarkPackageDirty();
			bAppliedCollision = true;
		}
	}

	if (bAppliedAttribs || bAssignedMats || bAppliedCollision)
	{
		Mesh->PostEditChange();
		Mesh->MarkPackageDirty();
	}

	if (GActiveStaticMeshImportCache)
	{
		GActiveStaticMeshImportCache->Add(MeshJsonPath, Mesh);
	}
	return Mesh;
}

static ERichCurveExtrapolation ParseCurveExtrap(const FString& S)
{
	if (S.Contains(TEXT("CycleWithOffset"))) return RCCE_CycleWithOffset;
	if (S.Contains(TEXT("Cycle"))) return RCCE_Cycle;
	if (S.Contains(TEXT("Oscillate"))) return RCCE_Oscillate;
	if (S.Contains(TEXT("Linear"))) return RCCE_Linear;
	if (S.Contains(TEXT("None"))) return RCCE_None;
	return RCCE_Constant;
}

static ERichCurveInterpMode ParseCurveInterp(const FString& S)
{
	if (S.Contains(TEXT("Constant"))) return RCIM_Constant;
	if (S.Contains(TEXT("Cubic"))) return RCIM_Cubic;
	if (S.Contains(TEXT("None"))) return RCIM_None;
	return RCIM_Linear;
}

static ERichCurveTangentMode ParseCurveTangentMode(const FString& S)
{
	if (S.Contains(TEXT("User"))) return RCTM_User;
	if (S.Contains(TEXT("Break"))) return RCTM_Break;
	if (S.Contains(TEXT("None"))) return RCTM_None;
	return RCTM_Auto;
}

static ERichCurveTangentWeightMode ParseCurveTangentWeightMode(const FString& S)
{
	if (S.Contains(TEXT("Both"))) return RCTWM_WeightedBoth;
	if (S.Contains(TEXT("Arrive"))) return RCTWM_WeightedArrive;
	if (S.Contains(TEXT("Leave"))) return RCTWM_WeightedLeave;
	return RCTWM_WeightedNone;
}

static void PopulateRichCurveFromJson(FRichCurve& Curve, const TSharedPtr<FJsonObject>& Obj)
{
	Curve.Reset();
	if (!Obj.IsValid()) return;
	double DefVal = 0.0;
	if (Obj->TryGetNumberField(TEXT("DefaultValue"), DefVal))
		Curve.DefaultValue = static_cast<float>(DefVal);
	FString PreEx, PostEx;
	if (Obj->TryGetStringField(TEXT("PreInfinityExtrap"), PreEx))
		Curve.PreInfinityExtrap = ParseCurveExtrap(PreEx);
	if (Obj->TryGetStringField(TEXT("PostInfinityExtrap"), PostEx))
		Curve.PostInfinityExtrap = ParseCurveExtrap(PostEx);

	const TArray<TSharedPtr<FJsonValue>>* Keys = nullptr;
	if (!Obj->TryGetArrayField(TEXT("Keys"), Keys) || !Keys) return;
	for (const TSharedPtr<FJsonValue>& KV : *Keys)
	{
		const TSharedPtr<FJsonObject> KO = KV->AsObject();
		if (!KO.IsValid()) continue;
		const float Time = static_cast<float>(KO->GetNumberField(TEXT("Time")));
		const float Value = static_cast<float>(KO->GetNumberField(TEXT("Value")));
		const FKeyHandle Handle = Curve.AddKey(Time, Value);
		FRichCurveKey& Key = Curve.GetKey(Handle);
		double D = 0.0;
		if (KO->TryGetNumberField(TEXT("ArriveTangent"), D)) Key.ArriveTangent = static_cast<float>(D);
		if (KO->TryGetNumberField(TEXT("ArriveTangentWeight"), D)) Key.ArriveTangentWeight = static_cast<float>(D);
		if (KO->TryGetNumberField(TEXT("LeaveTangent"), D)) Key.LeaveTangent = static_cast<float>(D);
		if (KO->TryGetNumberField(TEXT("LeaveTangentWeight"), D)) Key.LeaveTangentWeight = static_cast<float>(D);
		FString S;
		if (KO->TryGetStringField(TEXT("InterpMode"), S)) Key.InterpMode = ParseCurveInterp(S);
		if (KO->TryGetStringField(TEXT("TangentMode"), S)) Key.TangentMode = ParseCurveTangentMode(S);
		if (KO->TryGetStringField(TEXT("TangentWeightMode"), S)) Key.TangentWeightMode = ParseCurveTangentWeightMode(S);
	}
}

UCurveBase* FUExplorerAssetImporter::ImportCurveFromJson(const FString& CurveJsonPath)
{
	if (GActiveCurveImportCache)
	{
		if (const TWeakObjectPtr<UCurveBase>* Cached = GActiveCurveImportCache->Find(CurveJsonPath))
		{
			if (Cached->IsValid()) return Cached->Get();
		}
	}
	TSharedPtr<FJsonObject> Root = LoadJsonObjectFromFile(CurveJsonPath);
	if (!Root.IsValid()) return nullptr;

	const FString Name = SanitizeAssetName(Root->GetStringField(TEXT("Name")));
	const FString CurveType = Root->GetStringField(TEXT("CurveType"));
	FString PkgPath;
	Root->TryGetStringField(TEXT("PackagePath"), PkgPath);
	const FString DestFolder = PackagePathToDestFolder(PkgPath, TEXT("/Game/UExplorer/Curves"));
	const FString PackageName = FString::Printf(TEXT("%s/%s"), *DestFolder, *Name);
	const FString FullPath = FString::Printf(TEXT("%s.%s"), *PackageName, *Name);
	if (GActiveCurveImportCache)
	{
		if (const TWeakObjectPtr<UCurveBase>* Cached = GActiveCurveImportCache->Find(FullPath))
		{
			if (Cached->IsValid())
			{
				GActiveCurveImportCache->Add(CurveJsonPath, Cached->Get());
				return Cached->Get();
			}
		}
	}

	UClass* TargetClass = UCurveFloat::StaticClass();
	if (CurveType.Equals(TEXT("CurveLinearColor"), ESearchCase::IgnoreCase)) TargetClass = UCurveLinearColor::StaticClass();
	else if (CurveType.Equals(TEXT("CurveVector"), ESearchCase::IgnoreCase)) TargetClass = UCurveVector::StaticClass();

	UCurveBase* Curve = LoadObject<UCurveBase>(nullptr, *FullPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (Curve && !Curve->IsA(TargetClass))
	{
		Curve->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
		Curve = nullptr;
	}
	bool bCreated = false;
	if (!Curve)
	{
		UPackage* Pkg = CreatePackage(*PackageName);
		Pkg->FullyLoad();
		Curve = NewObject<UCurveBase>(Pkg, TargetClass, *Name, RF_Public | RF_Standalone | RF_Transactional);
		bCreated = true;
	}
	Curve->Modify();

	const TArray<TSharedPtr<FJsonValue>>* CurvesArr = nullptr;
	Root->TryGetArrayField(TEXT("Curves"), CurvesArr);
	if (UCurveLinearColor* CLC = Cast<UCurveLinearColor>(Curve))
	{
		for (int32 i = 0; i < 4 && CurvesArr && i < CurvesArr->Num(); ++i)
			PopulateRichCurveFromJson(CLC->FloatCurves[i], (*CurvesArr)[i]->AsObject());
		double D = 0.0;
		if (Root->TryGetNumberField(TEXT("AdjustHue"), D)) CLC->AdjustHue = static_cast<float>(D);
		if (Root->TryGetNumberField(TEXT("AdjustSaturation"), D)) CLC->AdjustSaturation = static_cast<float>(D);
		if (Root->TryGetNumberField(TEXT("AdjustBrightness"), D)) CLC->AdjustBrightness = static_cast<float>(D);
		if (Root->TryGetNumberField(TEXT("AdjustBrightnessCurve"), D)) CLC->AdjustBrightnessCurve = static_cast<float>(D);
		if (Root->TryGetNumberField(TEXT("AdjustVibrance"), D)) CLC->AdjustVibrance = static_cast<float>(D);
		if (Root->TryGetNumberField(TEXT("AdjustMinAlpha"), D)) CLC->AdjustMinAlpha = static_cast<float>(D);
		if (Root->TryGetNumberField(TEXT("AdjustMaxAlpha"), D)) CLC->AdjustMaxAlpha = static_cast<float>(D);
	}
	else if (UCurveVector* CV = Cast<UCurveVector>(Curve))
	{
		for (int32 i = 0; i < 3 && CurvesArr && i < CurvesArr->Num(); ++i)
			PopulateRichCurveFromJson(CV->FloatCurves[i], (*CurvesArr)[i]->AsObject());
	}
	else if (UCurveFloat* CF = Cast<UCurveFloat>(Curve))
	{
		if (CurvesArr && CurvesArr->Num() > 0)
			PopulateRichCurveFromJson(CF->FloatCurve, (*CurvesArr)[0]->AsObject());
	}

	if (bCreated) FAssetRegistryModule::AssetCreated(Curve);
	Curve->PostEditChange();
	Curve->MarkPackageDirty();
	UEditorLoadingAndSavingUtils::SavePackages({ Curve->GetOutermost() }, false);
	if (GActiveCurveImportCache)
	{
		GActiveCurveImportCache->Add(CurveJsonPath, Curve);
		GActiveCurveImportCache->Add(FullPath, Curve);
	}
	UE_LOG(LogUExplorerImporter, Log, TEXT("Imported %s '%s'"), *TargetClass->GetName(), *Curve->GetPathName());
	return Curve;
}

UCurveLinearColorAtlas* FUExplorerAssetImporter::ImportCurveAtlasFromJson(const FString& AtlasJsonPath)
{
	if (GActiveCurveAtlasImportCache)
	{
		if (const TWeakObjectPtr<UCurveLinearColorAtlas>* Cached = GActiveCurveAtlasImportCache->Find(AtlasJsonPath))
		{
			if (Cached->IsValid()) return Cached->Get();
		}
	}
	TSharedPtr<FJsonObject> Root = LoadJsonObjectFromFile(AtlasJsonPath);
	if (!Root.IsValid()) return nullptr;

	const FString Name = SanitizeAssetName(Root->GetStringField(TEXT("Name")));
	FString PkgPath;
	Root->TryGetStringField(TEXT("PackagePath"), PkgPath);
	const FString DestFolder = PackagePathToDestFolder(PkgPath, TEXT("/Game/UExplorer/CurveAtlases"));
	const FString PackageName = FString::Printf(TEXT("%s/%s"), *DestFolder, *Name);
	const FString FullPath = FString::Printf(TEXT("%s.%s"), *PackageName, *Name);
	if (GActiveCurveAtlasImportCache)
	{
		if (const TWeakObjectPtr<UCurveLinearColorAtlas>* Cached = GActiveCurveAtlasImportCache->Find(FullPath))
		{
			if (Cached->IsValid())
			{
				GActiveCurveAtlasImportCache->Add(AtlasJsonPath, Cached->Get());
				return Cached->Get();
			}
		}
	}

	UCurveLinearColorAtlas* Atlas = LoadObject<UCurveLinearColorAtlas>(nullptr, *FullPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (UObject* Existing = (!Atlas ? LoadObject<UObject>(nullptr, *FullPath, nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr))
	{
		// Replace previously imported plain UTexture2D with a real UCurveLinearColorAtlas
		Existing->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
	}
	bool bCreated = false;
	if (!Atlas)
	{
		UPackage* Pkg = CreatePackage(*PackageName);
		Pkg->FullyLoad();
		Atlas = NewObject<UCurveLinearColorAtlas>(Pkg, *Name, RF_Public | RF_Standalone | RF_Transactional);
		bCreated = true;
	}
	Atlas->Modify();

	double TexSize = 256.0;
	if (Root->TryGetNumberField(TEXT("TextureSize"), TexSize) && TexSize >= 16.0)
		Atlas->TextureSize = static_cast<uint32>(TexSize);
	bool bDisableAdj = false;
	if (Root->TryGetBoolField(TEXT("bDisableAllAdjustments"), bDisableAdj))
		Atlas->bDisableAllAdjustments = bDisableAdj ? 1 : 0;

	Atlas->GradientCurves.Empty();
	const TArray<TSharedPtr<FJsonValue>>* Grads = nullptr;
	if (Root->TryGetArrayField(TEXT("GradientCurves"), Grads) && Grads)
	{
		for (const TSharedPtr<FJsonValue>& GV : *Grads)
		{
			const TSharedPtr<FJsonObject> GO = GV->AsObject();
			if (!GO.IsValid()) { Atlas->GradientCurves.Add(nullptr); continue; }
			FString CurveJson;
			GO->TryGetStringField(TEXT("CurveJson"), CurveJson);
			UCurveLinearColor* CLC = (!CurveJson.IsEmpty() && FPaths::FileExists(CurveJson))
				? Cast<UCurveLinearColor>(ImportCurveFromJson(CurveJson))
				: nullptr;
			Atlas->GradientCurves.Add(CLC);
		}
	}

	Atlas->UpdateTextures();
	if (bCreated) FAssetRegistryModule::AssetCreated(Atlas);
	Atlas->PostEditChange();
	Atlas->MarkPackageDirty();
	UEditorLoadingAndSavingUtils::SavePackages({ Atlas->GetOutermost() }, false);
	if (GActiveCurveAtlasImportCache)
	{
		GActiveCurveAtlasImportCache->Add(AtlasJsonPath, Atlas);
		GActiveCurveAtlasImportCache->Add(FullPath, Atlas);
	}
	UE_LOG(LogUExplorerImporter, Log, TEXT("Imported UCurveLinearColorAtlas '%s' (%d curves, size=%u)"), *Atlas->GetPathName(), Atlas->GradientCurves.Num(), Atlas->TextureSize);
	return Atlas;
}

UTexture* FUExplorerAssetImporter::ImportRenderTargetFromJson(const FString& RtJsonPath)
{
	if (GActiveRenderTargetImportCache)
	{
		if (const TWeakObjectPtr<UTexture>* Cached = GActiveRenderTargetImportCache->Find(RtJsonPath))
		{
			if (Cached->IsValid()) return Cached->Get();
		}
	}
	TSharedPtr<FJsonObject> Root = LoadJsonObjectFromFile(RtJsonPath);
	if (!Root.IsValid()) return nullptr;

	const FString Name = SanitizeAssetName(Root->GetStringField(TEXT("Name")));
	FString ExportType, PkgPath;
	Root->TryGetStringField(TEXT("ExportType"), ExportType);
	Root->TryGetStringField(TEXT("PackagePath"), PkgPath);
	const FString DestFolder = PackagePathToDestFolder(PkgPath, TEXT("/Game/UExplorer/RenderTargets"));
	const FString PackageName = FString::Printf(TEXT("%s/%s"), *DestFolder, *Name);
	const FString FullPath = FString::Printf(TEXT("%s.%s"), *PackageName, *Name);
	if (GActiveRenderTargetImportCache)
	{
		if (const TWeakObjectPtr<UTexture>* Cached = GActiveRenderTargetImportCache->Find(FullPath))
		{
			if (Cached->IsValid())
			{
				GActiveRenderTargetImportCache->Add(RtJsonPath, Cached->Get());
				return Cached->Get();
			}
		}
	}

	auto ParseRtFmt = [](const FString& S) -> ETextureRenderTargetFormat
	{
		if (S.Contains(TEXT("RGBA32f"), ESearchCase::IgnoreCase)) return RTF_RGBA32f;
		if (S.Contains(TEXT("RG32f"), ESearchCase::IgnoreCase)) return RTF_RG32f;
		if (S.Contains(TEXT("R32f"), ESearchCase::IgnoreCase)) return RTF_R32f;
		if (S.Contains(TEXT("RGBA16f"), ESearchCase::IgnoreCase)) return RTF_RGBA16f;
		if (S.Contains(TEXT("RG16f"), ESearchCase::IgnoreCase)) return RTF_RG16f;
		if (S.Contains(TEXT("R16f"), ESearchCase::IgnoreCase)) return RTF_R16f;
		if (S.Contains(TEXT("RGB10A2"), ESearchCase::IgnoreCase)) return RTF_RGB10A2;
		if (S.Contains(TEXT("RGBA8_SRGB"), ESearchCase::IgnoreCase)) return RTF_RGBA8_SRGB;
		if (S.Contains(TEXT("RGBA8"), ESearchCase::IgnoreCase)) return RTF_RGBA8;
		if (S.Contains(TEXT("RG8"), ESearchCase::IgnoreCase)) return RTF_RG8;
		if (S.Contains(TEXT("R8"), ESearchCase::IgnoreCase)) return RTF_R8;
		return RTF_RGBA16f;
	};
	auto ParseAddr = [](const FString& S, TextureAddress Fallback) -> TextureAddress
	{
		if (S.Contains(TEXT("Clamp"))) return TA_Clamp;
		if (S.Contains(TEXT("Mirror"))) return TA_Mirror;
		if (S.Contains(TEXT("Wrap"))) return TA_Wrap;
		return Fallback;
	};
	auto ParseFilter = [](const FString& S, TextureFilter Fallback) -> TextureFilter
	{
		if (S.Contains(TEXT("Nearest"))) return TF_Nearest;
		if (S.Contains(TEXT("Bilinear"))) return TF_Bilinear;
		if (S.Contains(TEXT("Trilinear"))) return TF_Trilinear;
		if (S.Contains(TEXT("Default"))) return TF_Default;
		return Fallback;
	};
	auto ParseOverrideFmt = [](const FString& S) -> EPixelFormat
	{
		if (S.Contains(TEXT("PF_A32B32G32R32F"))) return PF_A32B32G32R32F;
		if (S.Contains(TEXT("PF_FloatRGBA"))) return PF_FloatRGBA;
		if (S.Contains(TEXT("PF_G16R16F"))) return PF_G16R16F;
		if (S.Contains(TEXT("PF_R16F"))) return PF_R16F;
		if (S.Contains(TEXT("PF_R32_FLOAT"))) return PF_R32_FLOAT;
		if (S.Contains(TEXT("PF_G32R32F"))) return PF_G32R32F;
		if (S.Contains(TEXT("PF_B8G8R8A8"))) return PF_B8G8R8A8;
		if (S.Contains(TEXT("PF_R8G8B8A8"))) return PF_R8G8B8A8;
		if (S.Contains(TEXT("PF_G8"))) return PF_G8;
		if (S.Contains(TEXT("PF_R8G8"))) return PF_R8G8;
		if (S.Contains(TEXT("PF_A2B10G10R10"))) return PF_A2B10G10R10;
		return PF_Unknown;
	};

	const bool bIsCube = ExportType.Contains(TEXT("Cube"), ESearchCase::IgnoreCase);
	const bool bIsArray = !bIsCube && ExportType.Contains(TEXT("2DArray"), ESearchCase::IgnoreCase);
	const bool bIsVol = !bIsCube && !bIsArray && ExportType.Contains(TEXT("Volume"), ESearchCase::IgnoreCase);
	const bool bIsCanvas = !bIsCube && !bIsArray && !bIsVol && ExportType.Contains(TEXT("Canvas"), ESearchCase::IgnoreCase);

	UClass* TargetClass = bIsCube ? UTextureRenderTargetCube::StaticClass()
		: (bIsArray ? UTextureRenderTarget2DArray::StaticClass()
		: (bIsVol ? UTextureRenderTargetVolume::StaticClass()
		: (bIsCanvas ? UCanvasRenderTarget2D::StaticClass()
		: UTextureRenderTarget2D::StaticClass())));

	UTextureRenderTarget* RT = Cast<UTextureRenderTarget>(LoadObject<UObject>(nullptr, *FullPath, nullptr, LOAD_NoWarn | LOAD_Quiet));
	if (RT && !RT->IsA(TargetClass))
	{
		RT->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
		RT = nullptr;
	}
	bool bCreated = false;
	if (!RT)
	{
		if (UObject* Wrong = LoadObject<UObject>(nullptr, *FullPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
			Wrong->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
		UPackage* Pkg = CreatePackage(*PackageName);
		Pkg->FullyLoad();
		RT = NewObject<UTextureRenderTarget>(Pkg, TargetClass, *Name, RF_Public | RF_Standalone | RF_Transactional);
		bCreated = true;
	}
	RT->Modify();

	int32 SizeX = 256, SizeY = 256, Slices = 1, SizeZ = 1;
	Root->TryGetNumberField(TEXT("SizeX"), SizeX);
	Root->TryGetNumberField(TEXT("SizeY"), SizeY);
	Root->TryGetNumberField(TEXT("Slices"), Slices);
	Root->TryGetNumberField(TEXT("SizeZ"), SizeZ);
	SizeX = FMath::Clamp(SizeX, 1, 8192);
	SizeY = FMath::Clamp(SizeY, 1, 8192);
	Slices = FMath::Clamp(Slices, 1, 2048);
	SizeZ = FMath::Clamp(SizeZ, 1, 2048);

	FLinearColor ClearColor(0.f, 0.f, 0.f, 1.f);
	const TArray<TSharedPtr<FJsonValue>>* ClearArr = nullptr;
	if (Root->TryGetArrayField(TEXT("ClearColor"), ClearArr) && ClearArr && ClearArr->Num() >= 4)
	{
		ClearColor = FLinearColor(
			static_cast<float>((*ClearArr)[0]->AsNumber()),
			static_cast<float>((*ClearArr)[1]->AsNumber()),
			static_cast<float>((*ClearArr)[2]->AsNumber()),
			static_cast<float>((*ClearArr)[3]->AsNumber()));
	}

	bool bSRGB = false, bAutoMips = false, bGpuShared = false, bSupportsUav = false, bCanCreateUav = false, bForceLinear = false;
	double TargetGamma = 0.0;
	Root->TryGetBoolField(TEXT("SRGB"), bSRGB);
	Root->TryGetBoolField(TEXT("bAutoGenerateMips"), bAutoMips);
	Root->TryGetBoolField(TEXT("bGPUSharedFlag"), bGpuShared);
	Root->TryGetBoolField(TEXT("bSupportsUAV"), bSupportsUav);
	Root->TryGetBoolField(TEXT("bCanCreateUAV"), bCanCreateUav);
	Root->TryGetBoolField(TEXT("bForceLinearGamma"), bForceLinear);
	Root->TryGetNumberField(TEXT("TargetGamma"), TargetGamma);

	FString RtFmtStr, OverrideFmtStr, AddrXStr, AddrYStr, FilterStr, MipsFilterStr, MipsAddrUStr, MipsAddrVStr;
	Root->TryGetStringField(TEXT("RenderTargetFormat"), RtFmtStr);
	Root->TryGetStringField(TEXT("OverrideFormat"), OverrideFmtStr);
	Root->TryGetStringField(TEXT("AddressX"), AddrXStr);
	Root->TryGetStringField(TEXT("AddressY"), AddrYStr);
	Root->TryGetStringField(TEXT("Filter"), FilterStr);
	Root->TryGetStringField(TEXT("MipsSamplerFilter"), MipsFilterStr);
	Root->TryGetStringField(TEXT("MipsAddressU"), MipsAddrUStr);
	Root->TryGetStringField(TEXT("MipsAddressV"), MipsAddrVStr);

	RT->SRGB = bSRGB;
	RT->TargetGamma = static_cast<float>(TargetGamma);
	RT->bCanCreateUAV = (bCanCreateUav || bSupportsUav) ? 1 : 0;
	if (!FilterStr.IsEmpty()) RT->Filter = ParseFilter(FilterStr, RT->Filter);
	const EPixelFormat OverFmt = ParseOverrideFmt(OverrideFmtStr);

	if (UTextureRenderTarget2D* RT2D = Cast<UTextureRenderTarget2D>(RT))
	{
		RT2D->ClearColor = ClearColor;
		RT2D->RenderTargetFormat = ParseRtFmt(RtFmtStr);
		RT2D->OverrideFormat = OverFmt;
		RT2D->bForceLinearGamma = bForceLinear ? 1 : 0;
		RT2D->bAutoGenerateMips = bAutoMips ? 1 : 0;
		RT2D->bGPUSharedFlag = bGpuShared ? 1 : 0;
		RT2D->bSupportsUAV = bSupportsUav ? 1 : 0;
		if (!AddrXStr.IsEmpty()) RT2D->AddressX = ParseAddr(AddrXStr, RT2D->AddressX);
		if (!AddrYStr.IsEmpty()) RT2D->AddressY = ParseAddr(AddrYStr, RT2D->AddressY);
		if (!MipsFilterStr.IsEmpty()) RT2D->MipsSamplerFilter = ParseFilter(MipsFilterStr, RT2D->MipsSamplerFilter);
		if (!MipsAddrUStr.IsEmpty()) RT2D->MipsAddressU = ParseAddr(MipsAddrUStr, RT2D->MipsAddressU);
		if (!MipsAddrVStr.IsEmpty()) RT2D->MipsAddressV = ParseAddr(MipsAddrVStr, RT2D->MipsAddressV);
		if (OverFmt != PF_Unknown)
			RT2D->InitCustomFormat(static_cast<uint32>(SizeX), static_cast<uint32>(SizeY), OverFmt, bForceLinear);
		else
			RT2D->InitAutoFormat(static_cast<uint32>(SizeX), static_cast<uint32>(SizeY));
		RT2D->UpdateResourceImmediate(true);
	}
	else if (UTextureRenderTargetCube* RTCube = Cast<UTextureRenderTargetCube>(RT))
	{
		RTCube->ClearColor = ClearColor;
		RTCube->OverrideFormat = OverFmt;
		RTCube->bForceLinearGamma = bForceLinear ? 1 : 0;
		RTCube->bAutoGenerateMips = bAutoMips ? 1 : 0;
		RTCube->bSupportsUAV = bSupportsUav ? 1 : 0;
		if (!MipsFilterStr.IsEmpty()) RTCube->MipsSamplerFilter = ParseFilter(MipsFilterStr, RTCube->MipsSamplerFilter);
		RTCube->InitAutoFormat(static_cast<uint32>(SizeX));
		RTCube->UpdateResourceImmediate(true);
	}
	else if (UTextureRenderTarget2DArray* RTArr = Cast<UTextureRenderTarget2DArray>(RT))
	{
		RTArr->ClearColor = ClearColor;
		RTArr->OverrideFormat = OverFmt;
		RTArr->bForceLinearGamma = bForceLinear ? 1 : 0;
		RTArr->bSupportsUAV = bSupportsUav ? 1 : 0;
		RTArr->InitAutoFormat(static_cast<uint32>(SizeX), static_cast<uint32>(SizeY), static_cast<uint32>(Slices));
		RTArr->UpdateResourceImmediate(true);
	}
	else if (UTextureRenderTargetVolume* RTVol = Cast<UTextureRenderTargetVolume>(RT))
	{
		RTVol->ClearColor = ClearColor;
		RTVol->OverrideFormat = OverFmt;
		RTVol->bForceLinearGamma = bForceLinear ? 1 : 0;
		RTVol->bSupportsUAV = bSupportsUav ? 1 : 0;
		RTVol->InitAutoFormat(static_cast<uint32>(SizeX), static_cast<uint32>(SizeY), static_cast<uint32>(SizeZ));
		RTVol->UpdateResourceImmediate(true);
	}

	if (bCreated) FAssetRegistryModule::AssetCreated(RT);
	RT->PostEditChange();
	RT->MarkPackageDirty();
	UEditorLoadingAndSavingUtils::SavePackages({ RT->GetOutermost() }, false);
	if (GActiveRenderTargetImportCache)
	{
		GActiveRenderTargetImportCache->Add(RtJsonPath, RT);
		GActiveRenderTargetImportCache->Add(FullPath, RT);
	}
	UE_LOG(LogUExplorerImporter, Log, TEXT("Imported RenderTarget '%s' (%s, %dx%d)"), *RT->GetPathName(), *ExportType, SizeX, SizeY);
	return RT;
}

USkeletalMesh* FUExplorerAssetImporter::ImportSkeletalMeshFromJson(const FString& MeshJsonPath)
{
	FScopedMaterialImportCache LocalSkmCache(/*bSetBatch=*/true);
	if (GActiveSkeletalMeshImportCache)
	{
		if (const TWeakObjectPtr<USkeletalMesh>* Cached = GActiveSkeletalMeshImportCache->Find(MeshJsonPath))
		{
			if (Cached->IsValid()) return Cached->Get();
		}
	}
	TSharedPtr<FJsonObject> MeshObj = LoadJsonObjectFromFile(MeshJsonPath);
	if (!MeshObj.IsValid()) return nullptr;

	const FString AssetName = SanitizeAssetName(MeshObj->GetStringField(TEXT("Name")));
	FString MeshPkgPath, BinPath;
	MeshObj->TryGetStringField(TEXT("PackagePath"), MeshPkgPath);
	const FString CacheDestFolder = PackagePathToDestFolder(MeshPkgPath, TEXT("/Game/UExplorer/SkeletalMeshes"));
	const FString CacheFullPath = FString::Printf(TEXT("%s/%s.%s"), *CacheDestFolder, *AssetName, *AssetName);
	if (GActiveSkeletalMeshImportCache)
	{
		if (const TWeakObjectPtr<USkeletalMesh>* Cached = GActiveSkeletalMeshImportCache->Find(CacheFullPath))
		{
			if (Cached->IsValid())
			{
				GActiveSkeletalMeshImportCache->Add(MeshJsonPath, Cached->Get());
				return Cached->Get();
			}
		}
	}
	MeshObj->TryGetStringField(TEXT("SkelMeshBin"), BinPath);
	if (BinPath.IsEmpty() || !FPaths::FileExists(BinPath))
	{
		UE_LOG(LogUExplorerImporter, Warning, TEXT("ImportSkeletalMeshFromJson: missing SkelMeshBin for '%s'"), *AssetName);
		return nullptr;
	}

	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *BinPath) || Bytes.Num() < 28)
		return nullptr;

	const uint8* Data = Bytes.GetData();
	const int32 TotalLen = Bytes.Num();
	int32 Off = 0;
	auto CanRead = [&](int32 N) { return N >= 0 && Off <= TotalLen - N; };
	auto ReadU32 = [&]() -> uint32 { uint32 V = 0; if (CanRead(4)) { FMemory::Memcpy(&V, Data + Off, 4); Off += 4; } return V; };
	auto ReadI32 = [&]() -> int32 { int32 V = 0; if (CanRead(4)) { FMemory::Memcpy(&V, Data + Off, 4); Off += 4; } return V; };
	auto ReadU16 = [&]() -> uint16 { uint16 V = 0; if (CanRead(2)) { FMemory::Memcpy(&V, Data + Off, 2); Off += 2; } return V; };
	auto ReadU8  = [&]() -> uint8  { uint8 V = 0;  if (CanRead(1)) { V = Data[Off++]; } return V; };
	auto ReadF32 = [&]() -> float  { float V = 0.f; if (CanRead(4)) { FMemory::Memcpy(&V, Data + Off, 4); Off += 4; } return V; };

	const uint32 Magic = ReadU32();
	if (Magic != 0x314D4B53u) // 'SKM1'
	{
		UE_LOG(LogUExplorerImporter, Warning, TEXT("ImportSkeletalMeshFromJson: bad magic in '%s'"), *BinPath);
		return nullptr;
	}
	const int32 BoneCount = ReadI32();
	const int32 VertCount = ReadI32();
	const int32 IndexCount = ReadI32();
	const int32 SectionCount = ReadI32();
	const int32 ExtraUvCount = ReadI32();
	const int32 HasColors = ReadI32();
	if (BoneCount <= 0 || VertCount <= 0 || IndexCount <= 0 || SectionCount <= 0)
		return nullptr;

	struct FBoneRec { FName Name; int32 Parent; FTransform Pose; };
	TArray<FBoneRec> Bones;
	Bones.Reserve(BoneCount);
	for (int32 i = 0; i < BoneCount; ++i)
	{
		const int32 NameLen = ReadI32();
		if (NameLen < 0 || !CanRead(NameLen + 4 + 40)) return nullptr;
		FUTF8ToTCHAR Conv(reinterpret_cast<const ANSICHAR*>(Data + Off), NameLen);
		Off += NameLen;
		FString BoneStr(Conv.Length(), Conv.Get());
		if (BoneStr.IsEmpty()) BoneStr = FString::Printf(TEXT("Bone_%d"), i);
		const int32 Parent = ReadI32();
		const float PX = ReadF32(), PY = ReadF32(), PZ = ReadF32();
		const float RX = ReadF32(), RY = ReadF32(), RZ = ReadF32(), RW = ReadF32();
		const float SX = ReadF32(), SY = ReadF32(), SZ = ReadF32();
		const FVector Pos(PX, PY, PZ);
		const FQuat Rot(RX, RY, RZ, RW);
		const FVector Scl(SX, SY, SZ);
		Bones.Add({ FName(*BoneStr), (i == 0 ? INDEX_NONE : Parent), FTransform(Rot.GetNormalized(), Pos, Scl) });
	}

	struct FVertRec
	{
		FVector3f Pos;
		FVector3f Normal;
		FVector4f Tangent;
		FVector2f UV0;
		TArray<UE::AnimationCore::FBoneWeight> Weights;
	};
	TArray<FVertRec> Verts;
	Verts.Reserve(VertCount);
	FBox Bounds(ForceInit);
	for (int32 i = 0; i < VertCount; ++i)
	{
		if (!CanRead(49)) return nullptr;
		FVertRec V;
		const float VX = ReadF32(), VY = ReadF32(), VZ = ReadF32();
		const float NX = ReadF32(), NY = ReadF32(), NZ = ReadF32();
		const float TX = ReadF32(), TY = ReadF32(), TZ = ReadF32(), TW = ReadF32();
		const float U0 = ReadF32(), V0 = ReadF32();
		V.Pos = FVector3f(VX, VY, VZ);
		V.Normal = FVector3f(NX, NY, NZ);
		V.Tangent = FVector4f(TX, TY, TZ, TW);
		V.UV0 = FVector2f(U0, V0);
		const uint8 NumInf = ReadU8();
		if (!CanRead(NumInf * 6)) return nullptr;
		V.Weights.Reserve(NumInf);
		for (uint8 k = 0; k < NumInf; ++k)
		{
			const uint16 BoneIdx = ReadU16();
			const float W = ReadF32();
			if (BoneIdx < BoneCount && W > 0.f)
				V.Weights.Add(UE::AnimationCore::FBoneWeight(static_cast<FBoneIndexType>(BoneIdx), W));
		}
		if (V.Weights.Num() == 0)
			V.Weights.Add(UE::AnimationCore::FBoneWeight(0, 1.0f));
		Bounds += FVector(V.Pos);
		Verts.Add(MoveTemp(V));
	}

	TArray<TArray<FVector2f>> ExtraUvs;
	ExtraUvs.SetNum(FMath::Max(0, ExtraUvCount));
	for (int32 c = 0; c < ExtraUvCount; ++c)
	{
		if (!CanRead(VertCount * 8)) return nullptr;
		ExtraUvs[c].Reserve(VertCount);
		for (int32 v = 0; v < VertCount; ++v)
		{
			const float EU = ReadF32(), EV = ReadF32();
			ExtraUvs[c].Add(FVector2f(EU, EV));
		}
	}

	TArray<FColor> VColors;
	if (HasColors)
	{
		if (!CanRead(VertCount * 4)) return nullptr;
		VColors.Reserve(VertCount);
		for (int32 v = 0; v < VertCount; ++v)
		{
			const uint8 R = ReadU8(), G = ReadU8(), B = ReadU8(), A = ReadU8();
			VColors.Add(FColor(R, G, B, A));
		}
	}

	if (!CanRead(IndexCount * 4)) return nullptr;
	TArray<uint32> Indices;
	Indices.Reserve(IndexCount);
	for (int32 i = 0; i < IndexCount; ++i)
		Indices.Add(ReadU32());

	struct FSecRec { int32 MatIdx; int32 FirstIdx; int32 NumFaces; bool bCastShadow; };
	TArray<FSecRec> Sections;
	Sections.Reserve(SectionCount);
	for (int32 i = 0; i < SectionCount; ++i)
	{
		if (!CanRead(13)) return nullptr;
		FSecRec S;
		S.MatIdx = ReadI32();
		S.FirstIdx = ReadI32();
		S.NumFaces = ReadI32();
		S.bCastShadow = ReadU8() != 0;
		Sections.Add(S);
	}

	const FString DestFolder = PackagePathToDestFolder(MeshPkgPath, TEXT("/Game/UExplorer/SkeletalMeshes"));
	const FString MeshPkgName = FString::Printf(TEXT("%s/%s"), *DestFolder, *AssetName);
	const FString SkelName = AssetName + TEXT("_Skeleton");
	const FString SkelPkgName = FString::Printf(TEXT("%s/%s"), *DestFolder, *SkelName);

	// Create/update USkeleton + USkeletalMesh
	USkeleton* Skel = LoadObject<USkeleton>(nullptr, *FString::Printf(TEXT("%s.%s"), *SkelPkgName, *SkelName), nullptr, LOAD_NoWarn | LOAD_Quiet);
	bool bCreatedSkel = false;
	if (!Skel)
	{
		UPackage* SkelPkg = CreatePackage(*SkelPkgName);
		SkelPkg->FullyLoad();
		Skel = NewObject<USkeleton>(SkelPkg, *SkelName, RF_Public | RF_Standalone | RF_Transactional);
		bCreatedSkel = true;
	}

	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("%s.%s"), *MeshPkgName, *AssetName), nullptr, LOAD_NoWarn | LOAD_Quiet);
	bool bCreatedMesh = false;
	if (!Mesh)
	{
		UPackage* MeshPkg = CreatePackage(*MeshPkgName);
		MeshPkg->FullyLoad();
		Mesh = NewObject<USkeletalMesh>(MeshPkg, *AssetName, RF_Public | RF_Standalone | RF_Transactional);
		bCreatedMesh = true;
	}

	Mesh->Modify();
	Mesh->ResetLODInfo();
	FSkeletalMeshLODInfo& LODInfo = Mesh->AddLODInfo();
	LODInfo.ScreenSize.Default = 1.0f;
	LODInfo.LODHysteresis = 0.02f;
	LODInfo.BuildSettings.bRecomputeNormals = false;
	LODInfo.BuildSettings.bRecomputeTangents = false;
	LODInfo.BuildSettings.bUseMikkTSpace = false;

	// Build reference skeleton on USkeletalMesh (empty first so re-imports are idempotent)
	Mesh->GetRefSkeleton().Empty();
	{
		FReferenceSkeletonModifier RefMod(Mesh->GetRefSkeleton(), Skel);
		for (int32 i = 0; i < Bones.Num(); ++i)
		{
			const int32 Parent = (i == 0 || Bones[i].Parent < 0 || Bones[i].Parent >= i) ? (i == 0 ? INDEX_NONE : 0) : Bones[i].Parent;
			RefMod.Add(FMeshBoneInfo(Bones[i].Name, Bones[i].Name.ToString(), Parent), Bones[i].Pose);
		}
	}
	Mesh->CalculateInvRefMatrices();
	Mesh->SetImportedBounds(FBoxSphereBounds(Bounds));

	// Import materials first so slots map cleanly
	TArray<FSkeletalMaterial>& MeshMats = Mesh->GetMaterials();
	MeshMats.Empty();
	const TArray<TSharedPtr<FJsonValue>>* MatsArr = nullptr;
	if (MeshObj->TryGetArrayField(TEXT("Materials"), MatsArr) && MatsArr)
	{
		for (const TSharedPtr<FJsonValue>& Val : *MatsArr)
		{
			const TSharedPtr<FJsonObject> SlotObj = Val->AsObject();
			if (!SlotObj.IsValid()) continue;
			const int32 SlotIdx = SlotObj->GetIntegerField(TEXT("SlotIndex"));
			if (SlotIdx < 0) continue;
			while (MeshMats.Num() <= SlotIdx)
				MeshMats.Add(FSkeletalMaterial(nullptr, FName(*FString::Printf(TEXT("Material_%d"), MeshMats.Num()))));
			FString SlotName, MatJson;
			SlotObj->TryGetStringField(TEXT("SlotName"), SlotName);
			SlotObj->TryGetStringField(TEXT("MaterialJson"), MatJson);
			UMaterialInterface* Mat = !MatJson.IsEmpty() ? ImportMaterialFromJson(MatJson) : nullptr;
			const FName FSlot = (SlotName.IsEmpty() || SlotName.Equals(TEXT("None"), ESearchCase::IgnoreCase))
				? FName(*FString::Printf(TEXT("Material_%d"), SlotIdx))
				: FName(*SlotName);
			MeshMats[SlotIdx] = FSkeletalMaterial(Mat, FSlot, FSlot);
		}
	}
	if (MeshMats.Num() == 0)
	{
		for (const FSecRec& S : Sections)
		{
			while (MeshMats.Num() <= S.MatIdx)
				MeshMats.Add(FSkeletalMaterial(nullptr, FName(*FString::Printf(TEXT("Material_%d"), MeshMats.Num()))));
		}
	}

	// Ensure LOD 0 exists in ImportedModel before CreateMeshDescription(0) to avoid engine ensure
	if (FSkeletalMeshModel* ImportedModel = Mesh->GetImportedModel())
	{
		while (ImportedModel->LODModels.Num() <= 0)
		{
			ImportedModel->LODModels.Add(new FSkeletalMeshLODModel());
		}
	}

	// Build LOD 0 MeshDescription with bones + skin weights + UVs + colors
	FMeshDescription* MD = Mesh->CreateMeshDescription(0);
	MD->Empty();
	FSkeletalMeshAttributes Attrs(*MD);
	Attrs.Register();

	Attrs.ReserveNewBones(Bones.Num());
	FSkeletalMeshAttributes::FBoneNameAttributesRef BoneNames = Attrs.GetBoneNames();
	FSkeletalMeshAttributes::FBoneParentIndexAttributesRef BoneParents = Attrs.GetBoneParentIndices();
	FSkeletalMeshAttributes::FBonePoseAttributesRef BonePoses = Attrs.GetBonePoses();
	for (int32 i = 0; i < Bones.Num(); ++i)
	{
		const FBoneID BoneID = Attrs.CreateBone();
		BoneNames.Set(BoneID, Bones[i].Name);
		const int32 Parent = (i == 0 || Bones[i].Parent < 0 || Bones[i].Parent >= i) ? (i == 0 ? INDEX_NONE : 0) : Bones[i].Parent;
		BoneParents.Set(BoneID, Parent);
		BonePoses.Set(BoneID, Bones[i].Pose);
	}

	TVertexAttributesRef<FVector3f> Positions = Attrs.GetVertexPositions();
	FSkinWeightsVertexAttributesRef SkinWeights = Attrs.GetVertexSkinWeights();
	TVertexInstanceAttributesRef<FVector3f> Normals = Attrs.GetVertexInstanceNormals();
	TVertexInstanceAttributesRef<FVector3f> Tangents = Attrs.GetVertexInstanceTangents();
	TVertexInstanceAttributesRef<float> BinormalSigns = Attrs.GetVertexInstanceBinormalSigns();
	TVertexInstanceAttributesRef<FVector2f> UVs = Attrs.GetVertexInstanceUVs();
	TVertexInstanceAttributesRef<FVector4f> Colors = Attrs.GetVertexInstanceColors();
	TPolygonGroupAttributesRef<FName> SlotNames = Attrs.GetPolygonGroupMaterialSlotNames();

	const int32 NumUvCh = 1 + ExtraUvs.Num();
	UVs.SetNumChannels(NumUvCh);

	MD->ReserveNewVertices(Verts.Num());
	TArray<FVertexID> VertIDs;
	VertIDs.SetNumUninitialized(Verts.Num());
	for (int32 i = 0; i < Verts.Num(); ++i)
	{
		const FVertexID VID = MD->CreateVertex();
		VertIDs[i] = VID;
		Positions.Set(VID, Verts[i].Pos);
		SkinWeights.Set(VID, Verts[i].Weights);
	}

	TMap<int32, FPolygonGroupID> MatToPolyGroup;
	for (int32 i = 0; i < MeshMats.Num(); ++i)
	{
		const FPolygonGroupID PG = MD->CreatePolygonGroup();
		SlotNames.Set(PG, MeshMats[i].MaterialSlotName);
		MatToPolyGroup.Add(i, PG);
	}

	MD->ReserveNewVertexInstances(Indices.Num());
	MD->ReserveNewTriangles(Indices.Num() / 3);
	for (const FSecRec& S : Sections)
	{
		FPolygonGroupID* FoundPG = MatToPolyGroup.Find(S.MatIdx);
		if (!FoundPG)
		{
			const FPolygonGroupID PG = MD->CreatePolygonGroup();
			SlotNames.Set(PG, FName(*FString::Printf(TEXT("Material_%d"), S.MatIdx)));
			FoundPG = &MatToPolyGroup.Add(S.MatIdx, PG);
		}
		const int32 TriCount = S.NumFaces;
		for (int32 t = 0; t < TriCount; ++t)
		{
			const int32 Base = S.FirstIdx + t * 3;
			if (Base + 2 >= Indices.Num()) break;
			const uint32 I0 = Indices[Base], I1 = Indices[Base + 1], I2 = Indices[Base + 2];
			if (I0 >= static_cast<uint32>(Verts.Num()) || I1 >= static_cast<uint32>(Verts.Num()) || I2 >= static_cast<uint32>(Verts.Num()))
				continue;
			if (I0 == I1 || I1 == I2 || I0 == I2)
				continue;
			TArray<FVertexInstanceID> TriInsts;
			TriInsts.Reserve(3);
			const uint32 TriIdx[3] = { I0, I1, I2 };
			for (int32 k = 0; k < 3; ++k)
			{
				const uint32 VIdx = TriIdx[k];
				const FVertexInstanceID Inst = MD->CreateVertexInstance(VertIDs[VIdx]);
				Normals.Set(Inst, Verts[VIdx].Normal.GetSafeNormal());
				Tangents.Set(Inst, FVector3f(Verts[VIdx].Tangent.X, Verts[VIdx].Tangent.Y, Verts[VIdx].Tangent.Z).GetSafeNormal());
				BinormalSigns.Set(Inst, Verts[VIdx].Tangent.W < 0.f ? -1.0f : 1.0f);
				UVs.Set(Inst, 0, Verts[VIdx].UV0);
				for (int32 c = 0; c < ExtraUvs.Num(); ++c)
					UVs.Set(Inst, 1 + c, ExtraUvs[c][VIdx]);
				if (HasColors && VIdx < static_cast<uint32>(VColors.Num()))
					Colors.Set(Inst, FVector4f(FLinearColor::FromSRGBColor(VColors[VIdx])));
				TriInsts.Add(Inst);
			}
			MD->CreateTriangle(*FoundPG, TriInsts);
		}
	}

	Mesh->SetSkeleton(Skel);
	Skel->MergeAllBonesToBoneTree(Mesh, false);
	USkeletalMesh::FCommitMeshDescriptionParams Params;
	Params.bMarkPackageDirty = true;
	Params.bForceUpdate = true;
	Mesh->CommitMeshDescription(0, Params);
	Mesh->PostEditChange();

	if (bCreatedSkel) FAssetRegistryModule::AssetCreated(Skel);
	if (bCreatedMesh) FAssetRegistryModule::AssetCreated(Mesh);
	Skel->MarkPackageDirty();
	Mesh->MarkPackageDirty();
	UEditorLoadingAndSavingUtils::SavePackages({ Skel->GetOutermost(), Mesh->GetOutermost() }, false);
	if (GActiveSkeletalMeshImportCache)
	{
		GActiveSkeletalMeshImportCache->Add(MeshJsonPath, Mesh);
		GActiveSkeletalMeshImportCache->Add(CacheFullPath, Mesh);
	}
	UE_LOG(LogUExplorerImporter, Log, TEXT("Imported USkeletalMesh '%s' (bones=%d, verts=%d, tris=%d, mats=%d)"),
		*Mesh->GetPathName(), Bones.Num(), Verts.Num(), Indices.Num() / 3, MeshMats.Num());
	return Mesh;
}

namespace
{
	FNiagaraTypeDefinition ResolveNiagaraParamTypeDef(const FString& PType)
	{
		if (PType.Contains(TEXT("Bool"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetBoolDef();
		if (PType.Contains(TEXT("Int"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetIntDef();
		if (PType.Contains(TEXT("Vector2"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetVec2Def();
		if (PType.Contains(TEXT("LinearColor"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetColorDef();
		if (PType.Contains(TEXT("Vector4"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetVec4Def();
		if (PType.Contains(TEXT("Quat"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetQuatDef();
		if (PType.EndsWith(TEXT("Position"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetPositionDef();
		if (PType.Contains(TEXT("Vector3"), ESearchCase::IgnoreCase) || PType.EndsWith(TEXT("Vector"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetVec3Def();
		if (PType.Contains(TEXT("Float"), ESearchCase::IgnoreCase) || PType.Contains(TEXT("Double"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetFloatDef();
		return FNiagaraTypeDefinition();
	}

	void ApplyJsonValToNiagaraStore(FNiagaraParameterStore& Store, const FNiagaraVariable& Var, const TSharedPtr<FJsonValue>& RawVal)
	{
		if (!RawVal.IsValid() || RawVal->IsNull()) return;
		const FNiagaraTypeDefinition VarType = Var.GetType();
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (VarType == FNiagaraTypeDefinition::GetFloatDef() && RawVal->Type == EJson::Number)
			Store.SetParameterValue<float>(static_cast<float>(RawVal->AsNumber()), Var, true);
		else if (VarType == FNiagaraTypeDefinition::GetBoolDef())
		{
			const bool bV = (RawVal->Type == EJson::Boolean) ? RawVal->AsBool() : (RawVal->AsNumber() != 0.0);
			Store.SetParameterValue<FNiagaraBool>(FNiagaraBool(bV), Var, true);
		}
		else if (VarType == FNiagaraTypeDefinition::GetIntDef() && RawVal->Type == EJson::Number)
			Store.SetParameterValue<int32>(static_cast<int32>(RawVal->AsNumber()), Var, true);
		else if (VarType == FNiagaraTypeDefinition::GetVec2Def() && RawVal->TryGetArray(Arr) && Arr && Arr->Num() >= 2)
			Store.SetParameterValue<FVector2f>(FVector2f(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber())), Var, true);
		else if (VarType == FNiagaraTypeDefinition::GetColorDef() && RawVal->TryGetArray(Arr) && Arr && Arr->Num() >= 4)
			Store.SetParameterValue<FLinearColor>(FLinearColor(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber()), static_cast<float>((*Arr)[3]->AsNumber())), Var, true);
		else if (VarType == FNiagaraTypeDefinition::GetVec4Def() && RawVal->TryGetArray(Arr) && Arr && Arr->Num() >= 4)
			Store.SetParameterValue<FVector4f>(FVector4f(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber()), static_cast<float>((*Arr)[3]->AsNumber())), Var, true);
		else if (VarType == FNiagaraTypeDefinition::GetQuatDef() && RawVal->TryGetArray(Arr) && Arr && Arr->Num() >= 4)
			Store.SetParameterValue<FQuat4f>(FQuat4f(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber()), static_cast<float>((*Arr)[3]->AsNumber())), Var, true);
		else if (VarType == FNiagaraTypeDefinition::GetPositionDef() && RawVal->TryGetArray(Arr) && Arr && Arr->Num() >= 3)
			Store.SetParameterValue<FNiagaraPosition>(FNiagaraPosition(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber())), Var, true);
		else if (VarType == FNiagaraTypeDefinition::GetVec3Def() && RawVal->TryGetArray(Arr) && Arr && Arr->Num() >= 3)
			Store.SetParameterValue<FVector3f>(FVector3f(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber())), Var, true);
	}
}

UObject* FUExplorerAssetImporter::ImportNiagaraParameterCollectionFromJson(const FString& NpcJsonPath)
{
	TSharedPtr<FJsonObject> Root = LoadJsonObjectFromFile(NpcJsonPath);
	if (!Root.IsValid()) return nullptr;

	const FString AssetName = SanitizeAssetName(Root->GetStringField(TEXT("Name")));
	FString PkgPath, NsName;
	Root->TryGetStringField(TEXT("PackagePath"), PkgPath);
	Root->TryGetStringField(TEXT("Namespace"), NsName);
	const FString DestFolder = PackagePathToDestFolder(PkgPath, TEXT("/Game/UExplorer/Niagara"));
	const FString PackageName = FString::Printf(TEXT("%s/%s"), *DestFolder, *AssetName);
	const FString FullPath = FString::Printf(TEXT("%s.%s"), *PackageName, *AssetName);

	UNiagaraParameterCollection* Npc = LoadObject<UNiagaraParameterCollection>(nullptr, *FullPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	bool bCreated = false;
	if (!Npc)
	{
		UPackage* Pkg = CreatePackage(*PackageName);
		Pkg->FullyLoad();
		Npc = NewObject<UNiagaraParameterCollection>(Pkg, *AssetName, RF_Public | RF_Standalone | RF_Transactional);
		bCreated = true;
	}
	if (!Npc) return nullptr;
	Npc->Modify();

	if (!NsName.IsEmpty())
	{
		if (FNameProperty* NsProp = FindFProperty<FNameProperty>(UNiagaraParameterCollection::StaticClass(), TEXT("Namespace")))
		{
			NsProp->SetPropertyValue_InContainer(Npc, FName(*NsName));
		}
	}

	Npc->GetParameters().Empty();
	UNiagaraParameterCollectionInstance* DefInst = Npc->GetDefaultInstance();
	if (DefInst) DefInst->Empty();

	const TArray<TSharedPtr<FJsonValue>>* ParamsArr = nullptr;
	int32 AddedCount = 0;
	if (Root->TryGetArrayField(TEXT("Parameters"), ParamsArr) && ParamsArr)
	{
		for (const TSharedPtr<FJsonValue>& PV : *ParamsArr)
		{
			const TSharedPtr<FJsonObject> PObj = PV.IsValid() ? PV->AsObject() : nullptr;
			if (!PObj.IsValid()) continue;
			FString PName, PType;
			if (!PObj->TryGetStringField(TEXT("Name"), PName) || PName.IsEmpty()) continue;
			PObj->TryGetStringField(TEXT("Type"), PType);
			const FNiagaraTypeDefinition VarType = ResolveNiagaraParamTypeDef(PType);
			if (!VarType.IsValid()) continue;

			// Strip any existing "NPC.<Namespace>." prefix before ConditionalAddFullNamespace so renamed namespaces don't double-prefix.
			FString FriendlyName = PName;
			if (FriendlyName.StartsWith(TEXT("NPC."), ESearchCase::IgnoreCase))
			{
				FString AfterNpc = FriendlyName.Mid(4);
				int32 DotIdx = INDEX_NONE;
				if (AfterNpc.FindChar(TEXT('.'), DotIdx))
					FriendlyName = AfterNpc.Mid(DotIdx + 1);
			}
			const FName FullParamName = Npc->ConditionalAddFullNamespace(FName(*FriendlyName));
			const FNiagaraVariable Var(VarType, FullParamName);
			Npc->AddParameter(Var);
			++AddedCount;
			if (DefInst)
			{
				FNiagaraParameterStore& Store = DefInst->GetParameterStore();
				Store.AddParameter(Var, true, false);
				ApplyJsonValToNiagaraStore(Store, Var, PObj->TryGetField(TEXT("Value")));
			}
		}
	}

	if (DefInst)
	{
		DefInst->SetParent(Npc);
		DefInst->GetParameterStore().PostLoad(DefInst);
	}
	Npc->RefreshCompileId();
	if (bCreated) FAssetRegistryModule::AssetCreated(Npc);
	Npc->PostEditChange();
	Npc->MarkPackageDirty();
	UEditorLoadingAndSavingUtils::SavePackages({ Npc->GetOutermost() }, false);
	UE_LOG(LogUExplorerImporter, Display, TEXT("Imported NiagaraParameterCollection '%s' (ns='%s', %d params)"), *Npc->GetPathName(), *NsName, AddedCount);
	return Npc;
}

UObject* FUExplorerAssetImporter::ImportNiagaraParameterCollectionInstanceFromJson(const FString& NpciJsonPath)
{
	TSharedPtr<FJsonObject> Root = LoadJsonObjectFromFile(NpciJsonPath);
	if (!Root.IsValid()) return nullptr;

	const FString AssetName = SanitizeAssetName(Root->GetStringField(TEXT("Name")));
	FString PkgPath, ParentNpcJson;
	Root->TryGetStringField(TEXT("PackagePath"), PkgPath);
	Root->TryGetStringField(TEXT("ParentNpcJson"), ParentNpcJson);
	const FString DestFolder = PackagePathToDestFolder(PkgPath, TEXT("/Game/UExplorer/Niagara"));
	const FString PackageName = FString::Printf(TEXT("%s/%s"), *DestFolder, *AssetName);
	const FString FullPath = FString::Printf(TEXT("%s.%s"), *PackageName, *AssetName);

	UNiagaraParameterCollection* ParentNpc = nullptr;
	if (!ParentNpcJson.IsEmpty() && FPaths::FileExists(ParentNpcJson))
		ParentNpc = Cast<UNiagaraParameterCollection>(ImportNiagaraParameterCollectionFromJson(ParentNpcJson));

	UNiagaraParameterCollectionInstance* Inst = LoadObject<UNiagaraParameterCollectionInstance>(nullptr, *FullPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	bool bCreated = false;
	if (!Inst)
	{
		UPackage* Pkg = CreatePackage(*PackageName);
		Pkg->FullyLoad();
		Inst = NewObject<UNiagaraParameterCollectionInstance>(Pkg, *AssetName, RF_Public | RF_Standalone | RF_Transactional);
		bCreated = true;
	}
	if (!Inst) return nullptr;
	Inst->Modify();
	if (ParentNpc) Inst->SetParent(ParentNpc);

	TSet<FString> Overrides;
	const TArray<TSharedPtr<FJsonValue>>* OvArr = nullptr;
	if (Root->TryGetArrayField(TEXT("OverridenParameters"), OvArr) && OvArr)
		for (const TSharedPtr<FJsonValue>& V : *OvArr)
			if (V.IsValid() && V->Type == EJson::String) Overrides.Add(V->AsString());

	const TArray<TSharedPtr<FJsonValue>>* ParamsArr = nullptr;
	int32 Applied = 0;
	if (Root->TryGetArrayField(TEXT("Parameters"), ParamsArr) && ParamsArr)
	{
		FNiagaraParameterStore& Store = Inst->GetParameterStore();
		for (const TSharedPtr<FJsonValue>& PV : *ParamsArr)
		{
			const TSharedPtr<FJsonObject> PObj = PV.IsValid() ? PV->AsObject() : nullptr;
			if (!PObj.IsValid()) continue;
			FString PName, PType;
			if (!PObj->TryGetStringField(TEXT("Name"), PName) || PName.IsEmpty()) continue;
			PObj->TryGetStringField(TEXT("Type"), PType);
			const FNiagaraTypeDefinition VarType = ResolveNiagaraParamTypeDef(PType);
			if (!VarType.IsValid()) continue;

			const FName FullParamName = ParentNpc ? ParentNpc->ConditionalAddFullNamespace(FName(*PName)) : FName(*PName);
			const FNiagaraVariable Var(VarType, FullParamName);
			Store.AddParameter(Var, true, false);
			ApplyJsonValToNiagaraStore(Store, Var, PObj->TryGetField(TEXT("Value")));
			if (Overrides.Contains(PName) || Overrides.Contains(FullParamName.ToString()))
				Inst->SetOverridesParameter(Var, true);
			++Applied;
		}
		Store.PostLoad(Inst);
	}

	if (bCreated) FAssetRegistryModule::AssetCreated(Inst);
	Inst->PostEditChange();
	Inst->MarkPackageDirty();
	UEditorLoadingAndSavingUtils::SavePackages({ Inst->GetOutermost() }, false);
	UE_LOG(LogUExplorerImporter, Display, TEXT("Imported NiagaraParameterCollectionInstance '%s' (%d params)"), *Inst->GetPathName(), Applied);
	return Inst;
}

bool FUExplorerAssetImporter::ImportNiagaraFromJson(const FString& NiagaraJsonPath)
{
	FScopedMaterialImportCache LocalNiagaraCache(/*bSetBatch=*/true);
	if (GActiveNiagaraImportCache && GActiveNiagaraImportCache->Contains(NiagaraJsonPath))
	{
		return true;
	}
	TSharedPtr<FJsonObject> NObj = LoadJsonObjectFromFile(NiagaraJsonPath);
	if (!NObj.IsValid())
	{
		return false;
	}

	FString NiagaraClassName;
	NObj->TryGetStringField(TEXT("ClassName"), NiagaraClassName);
	if (NiagaraClassName.Contains(TEXT("NiagaraEmitter"), ESearchCase::IgnoreCase) &&
		!NiagaraClassName.Contains(TEXT("NiagaraSystem"), ESearchCase::IgnoreCase))
	{
		UE_LOG(LogUExplorerImporter, Error, TEXT("Standalone NiagaraEmitter '%s' cannot be imported as a NiagaraSystem without graph-preserving emitter support"), *NObj->GetStringField(TEXT("Name")));
		if (GActiveNiagaraImportCache) GActiveNiagaraImportCache->Add(NiagaraJsonPath);
		return false;
	}
	if (NiagaraClassName.Contains(TEXT("ParticleSystemComponent"), ESearchCase::IgnoreCase))
	{
		UE_LOG(LogUExplorerImporter, Warning, TEXT("Skipping unresolved Cascade ParticleSystemComponent '%s' exported without a ParticleSystem template"), *NObj->GetStringField(TEXT("Name")));
		if (GActiveNiagaraImportCache) GActiveNiagaraImportCache->Add(NiagaraJsonPath);
		return false;
	}
	const TSharedPtr<FJsonObject>* Completeness = nullptr;
	if (NObj->TryGetObjectField(TEXT("ImportCompleteness"), Completeness) && Completeness && Completeness->IsValid())
	{
		bool bReduced = false;
		(*Completeness)->TryGetBoolField(TEXT("IsReducedDescriptorExport"), bReduced);
		const TArray<TSharedPtr<FJsonValue>>* SpArr = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* MsArr = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* LtArr = nullptr;
		NObj->TryGetArrayField(TEXT("SpriteEmitters"), SpArr);
		NObj->TryGetArrayField(TEXT("MeshEmitters"), MsArr);
		NObj->TryGetArrayField(TEXT("LightEmitters"), LtArr);
		const int32 TotalRenderable = (SpArr ? SpArr->Num() : 0) + (MsArr ? MsArr->Num() : 0) + (LtArr ? LtArr->Num() : 0);
		if (bReduced && TotalRenderable == 0)
		{
			UE_LOG(LogUExplorerImporter, Warning, TEXT("Skipping empty reduced Niagara descriptor '%s' (0 sprite/mesh/light emitters)"), *NObj->GetStringField(TEXT("Name")));
			if (GActiveNiagaraImportCache) GActiveNiagaraImportCache->Add(NiagaraJsonPath);
			return false;
		}
		bool bGpu = false;
		(*Completeness)->TryGetBoolField(TEXT("HasGpuEmitters"), bGpu);
		if (bGpu)
		{
			UE_LOG(LogUExplorerImporter, Warning, TEXT("Niagara '%s' contains GPU emitters; importing best-effort approximation"), *NObj->GetStringField(TEXT("Name")));
		}
	}

	const FString TexDest = TEXT("/Game/UExplorer/Niagara/Textures");

	struct FFloatCurveKey { float Time = 0.0f; float Value = 1.0f; };
	struct FColorCurveKey { float Time = 0.0f; FLinearColor Color = FLinearColor::White; };

	auto ParseFloatCurve = [](const TSharedPtr<FJsonObject>& Obj, const TCHAR* FieldName, TArray<FFloatCurveKey>& OutKeys)
	{
		const TSharedPtr<FJsonObject>* CurveObj = nullptr;
		if (!Obj->TryGetObjectField(FieldName, CurveObj) || !CurveObj || !CurveObj->IsValid()) return;
		const TArray<TSharedPtr<FJsonValue>>* Keys = nullptr;
		if (!(*CurveObj)->TryGetArrayField(TEXT("Keys"), Keys) || !Keys) return;
		for (const TSharedPtr<FJsonValue>& KV : *Keys)
		{
			const TSharedPtr<FJsonObject> KO = KV->AsObject();
			if (!KO.IsValid()) continue;
			FFloatCurveKey K;
			double T = 0.0, Val = 1.0;
			if (KO->TryGetNumberField(TEXT("Time"), T)) K.Time = static_cast<float>(T);
			if (KO->TryGetNumberField(TEXT("Value"), Val)) K.Value = static_cast<float>(Val);
			OutKeys.Add(K);
		}
	};

	auto ParseColorCurve = [](const TSharedPtr<FJsonObject>& Obj, const TCHAR* FieldName, TArray<FColorCurveKey>& OutKeys)
	{
		const TSharedPtr<FJsonObject>* CurveObj = nullptr;
		if (!Obj->TryGetObjectField(FieldName, CurveObj) || !CurveObj || !CurveObj->IsValid()) return;
		const TArray<TSharedPtr<FJsonValue>>* Keys = nullptr;
		if (!(*CurveObj)->TryGetArrayField(TEXT("Keys"), Keys) || !Keys) return;
		for (const TSharedPtr<FJsonValue>& KV : *Keys)
		{
			const TSharedPtr<FJsonObject> KO = KV->AsObject();
			if (!KO.IsValid()) continue;
			FColorCurveKey K;
			double T = 0.0, R = 1.0, G = 1.0, B = 1.0, A = 1.0;
			if (KO->TryGetNumberField(TEXT("Time"), T)) K.Time = static_cast<float>(T);
			if (KO->TryGetNumberField(TEXT("R"), R)) K.Color.R = static_cast<float>(R);
			if (KO->TryGetNumberField(TEXT("G"), G)) K.Color.G = static_cast<float>(G);
			if (KO->TryGetNumberField(TEXT("B"), B)) K.Color.B = static_cast<float>(B);
			if (KO->TryGetNumberField(TEXT("A"), A)) K.Color.A = static_cast<float>(A);
			OutKeys.Add(K);
		}
	};

	// VM-baked motion (UExplorer/Export/NiagaraMotionBaker.cs): what UExplorer's renderer shows, as per-age key tables.
	// Only exported NiagaraEditor APIs are used (curve dynamic inputs on a Set Parameters module), no custom HLSL.
	struct FBakedMotion
	{
		bool bValid = false;
		FString Model;
		FString MotionMode;
		FString RadialMode;
		float Lifetime = 1.0f;
		float SpawnRate = 1.0f;
		bool bIsBurst = false;
		int32 BurstCount = 0;
		float LoopDuration = 1.0f;
		int32 MaxParticles = 0;
		FLinearColor InitialColor = FLinearColor::White;
		FVector3f InitialSize = FVector3f(1.0f, 1.0f, 1.0f);
		bool bHasOrientation = false;
		FQuat4f Orientation = FQuat4f::Identity;
		FVector3f AngularVelocityDeg = FVector3f::ZeroVector;
		float SpriteRotationRateDeg = 0.0f;
		FString SpawnShape;
		FVector3f Center = FVector3f::ZeroVector;
		FVector3f SpawnCenter = FVector3f::ZeroVector;
		FVector3f SpawnSize = FVector3f::ZeroVector;
		float SpawnRadius = 0.0f;
		float SpawnInnerRadius = 0.0f;
		float SpawnHeight = 0.0f;
		float OrbitRadPerSec = 0.0f;
		float TangentialSpeed = 0.0f;
		float RadialSpeed = 0.0f;
		float SpeedRms = 0.0f;
		float SpeedSpread = 0.0f;
		FVector3f InitialVelMean = FVector3f::ZeroVector;
		FVector3f InitialVelSpread = FVector3f::ZeroVector;
		float Drag = 0.0f;
		float GravityZ = 0.0f;
		float NoiseStrength = 0.0f;
		float AvgRadius = 0.0f;
		TArray<FVector4f> VelocityKeys; // (age, x, y, z)
		TArray<FFloatCurveKey> RadialSpeedKeys;
		TArray<FVector4f> ScaleKeys;    // (age, x, y, z)
		TArray<FFloatCurveKey> SizeKeys;
		TArray<FVector3f> SizeKeysXY;   // (age, sx, sy)
		TArray<FColorCurveKey> ColorKeys;
		TArray<FVector4f> DynParamKeys; // (age, p0, p1, p2) -- full xyzw kept in parallel array
		TArray<float> DynParamAges;
		TArray<FVector4f> DynParamVals; // (x, y, z, w)
	};

	auto ParseBaked = [](const TSharedPtr<FJsonObject>& Obj, FBakedMotion& Out)
	{
		const TSharedPtr<FJsonObject>* BObj = nullptr;
		if (!Obj->TryGetObjectField(TEXT("Baked"), BObj) || !BObj || !BObj->IsValid()) return;
		const TSharedPtr<FJsonObject>& B = *BObj;
		auto F = [](const TSharedPtr<FJsonValue>& V) { return static_cast<float>(V->AsNumber()); };
		auto Vec3 = [&](const TCHAR* Name, FVector3f& OutV)
		{
			const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
			if (B->TryGetArrayField(Name, A) && A && A->Num() >= 3) OutV = FVector3f(F((*A)[0]), F((*A)[1]), F((*A)[2]));
		};
		auto Rows = [&](const TCHAR* Name, int32 MinCols, TFunctionRef<void(const TArray<TSharedPtr<FJsonValue>>&)> Fn)
		{
			const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
			if (!B->TryGetArrayField(Name, A) || !A) return;
			for (const TSharedPtr<FJsonValue>& RowV : *A)
			{
				const TArray<TSharedPtr<FJsonValue>>* Row = nullptr;
				if (RowV.IsValid() && RowV->TryGetArray(Row) && Row && Row->Num() >= MinCols) Fn(*Row);
			}
		};
		B->TryGetStringField(TEXT("Model"), Out.Model);
		B->TryGetStringField(TEXT("MotionMode"), Out.MotionMode);
		B->TryGetStringField(TEXT("RadialMode"), Out.RadialMode);
		B->TryGetStringField(TEXT("SpawnShape"), Out.SpawnShape);
		B->TryGetBoolField(TEXT("IsBurst"), Out.bIsBurst);
		double Num = 0.0;
		if (B->TryGetNumberField(TEXT("Lifetime"), Num)) Out.Lifetime = FMath::Max(0.05f, static_cast<float>(Num));
		if (B->TryGetNumberField(TEXT("SpawnRate"), Num)) Out.SpawnRate = FMath::Max(0.01f, static_cast<float>(Num));
		if (B->TryGetNumberField(TEXT("BurstCount"), Num)) Out.BurstCount = FMath::Max(0, static_cast<int32>(FMath::RoundToInt(Num)));
		if (B->TryGetNumberField(TEXT("LoopDuration"), Num)) Out.LoopDuration = FMath::Max(0.1f, static_cast<float>(Num));
		if (B->TryGetNumberField(TEXT("SpawnRadius"), Num)) Out.SpawnRadius = static_cast<float>(Num);
		if (B->TryGetNumberField(TEXT("SpawnInnerRadius"), Num)) Out.SpawnInnerRadius = static_cast<float>(Num);
		if (B->TryGetNumberField(TEXT("SpawnHeight"), Num)) Out.SpawnHeight = static_cast<float>(Num);
		if (B->TryGetNumberField(TEXT("OrbitRadPerSec"), Num)) Out.OrbitRadPerSec = static_cast<float>(Num);
		if (B->TryGetNumberField(TEXT("TangentialSpeed"), Num)) Out.TangentialSpeed = static_cast<float>(Num);
		if (B->TryGetNumberField(TEXT("RadialSpeed"), Num)) Out.RadialSpeed = static_cast<float>(Num);
		if (B->TryGetNumberField(TEXT("SpeedRms"), Num)) Out.SpeedRms = static_cast<float>(Num);
		if (B->TryGetNumberField(TEXT("SpeedSpread"), Num)) Out.SpeedSpread = static_cast<float>(Num);
		if (B->TryGetNumberField(TEXT("Drag"), Num)) Out.Drag = static_cast<float>(Num);
		if (B->TryGetNumberField(TEXT("GravityZ"), Num)) Out.GravityZ = static_cast<float>(Num);
		if (B->TryGetNumberField(TEXT("NoiseStrength"), Num)) Out.NoiseStrength = static_cast<float>(Num);
		if (B->TryGetNumberField(TEXT("SpriteRotationRateDeg"), Num)) Out.SpriteRotationRateDeg = static_cast<float>(Num);
		const TArray<TSharedPtr<FJsonValue>>* MeanRadArr = nullptr;
		if (B->TryGetArrayField(TEXT("MeanRadius"), MeanRadArr) && MeanRadArr && MeanRadArr->Num() > 0)
		{
			float Sum = 0.0f;
			for (const TSharedPtr<FJsonValue>& V : *MeanRadArr) Sum += F(V);
			Out.AvgRadius = Sum / MeanRadArr->Num();
		}
		else
		{
			Out.AvgRadius = Out.SpawnRadius;
		}
		int32 IntVal = 0;
		if (B->TryGetNumberField(TEXT("MaxParticles"), IntVal)) Out.MaxParticles = IntVal;
		Vec3(TEXT("Center"), Out.Center);
		Vec3(TEXT("InitialSize"), Out.InitialSize);
		Vec3(TEXT("SpawnCenter"), Out.SpawnCenter);
		Vec3(TEXT("SpawnSize"), Out.SpawnSize);
		Vec3(TEXT("InitialVelMean"), Out.InitialVelMean);
		Vec3(TEXT("InitialVelSpread"), Out.InitialVelSpread);
		Vec3(TEXT("AngularVelocityDeg"), Out.AngularVelocityDeg);
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (B->TryGetArrayField(TEXT("InitialColor"), Arr) && Arr && Arr->Num() >= 4)
			Out.InitialColor = FLinearColor(F((*Arr)[0]), F((*Arr)[1]), F((*Arr)[2]), F((*Arr)[3]));
		if (B->TryGetArrayField(TEXT("Orientation"), Arr) && Arr && Arr->Num() >= 4)
		{
			Out.bHasOrientation = true;
			Out.Orientation = FQuat4f(F((*Arr)[0]), F((*Arr)[1]), F((*Arr)[2]), F((*Arr)[3]));
		}
		Rows(TEXT("VelocityKeys"), 4, [&](const TArray<TSharedPtr<FJsonValue>>& R) { Out.VelocityKeys.Add(FVector4f(F(R[0]), F(R[1]), F(R[2]), F(R[3]))); });
		Rows(TEXT("RadialSpeedKeys"), 2, [&](const TArray<TSharedPtr<FJsonValue>>& R) { FFloatCurveKey K; K.Time = F(R[0]); K.Value = F(R[1]); Out.RadialSpeedKeys.Add(K); });
		Rows(TEXT("ScaleKeys"), 4, [&](const TArray<TSharedPtr<FJsonValue>>& R) { Out.ScaleKeys.Add(FVector4f(F(R[0]), F(R[1]), F(R[2]), F(R[3]))); });
		Rows(TEXT("SizeKeys"), 2, [&](const TArray<TSharedPtr<FJsonValue>>& R) { FFloatCurveKey K; K.Time = F(R[0]); K.Value = F(R[1]); Out.SizeKeys.Add(K); });
		Rows(TEXT("SizeKeysXY"), 3, [&](const TArray<TSharedPtr<FJsonValue>>& R) { Out.SizeKeysXY.Add(FVector3f(F(R[0]), F(R[1]), F(R[2]))); });
		Rows(TEXT("ColorKeys"), 5, [&](const TArray<TSharedPtr<FJsonValue>>& R) { FColorCurveKey K; K.Time = F(R[0]); K.Color = FLinearColor(F(R[1]), F(R[2]), F(R[3]), F(R[4])); Out.ColorKeys.Add(K); });
		Rows(TEXT("DynParamKeys"), 5, [&](const TArray<TSharedPtr<FJsonValue>>& R) { Out.DynParamAges.Add(F(R[0])); Out.DynParamVals.Add(FVector4f(F(R[1]), F(R[2]), F(R[3]), F(R[4]))); });
		Out.bValid = Out.VelocityKeys.Num() >= 2 || Out.MotionMode.Equals(TEXT("Static"), ESearchCase::IgnoreCase);
	};

	struct FVmHlslPin
	{
		FString Name;
		FString NiagaraType;
		FString AttrName;
		FString SlotKey;
	};
	struct FVmHlslUserInput
	{
		FString Name;
		FString PinName;
		FString NiagaraType;
	};
	struct FVmHlslScript
	{
		bool bValid = false;
		FString Stage;
		FString Hlsl;
		TArray<FVmHlslPin> Inputs;
		TArray<FVmHlslPin> Outputs;
		TArray<FVmHlslUserInput> UserInputs;
	};
	struct FVmHlslEmitter
	{
		FVmHlslScript Spawn;
		FVmHlslScript Update;
		FString SkipReason;
	};

	auto ResolveUserParamType = [](const FString& PType) -> FNiagaraTypeDefinition
	{
		if (PType.Contains(TEXT("Float"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetFloatDef();
		if (PType.Contains(TEXT("Bool"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetBoolDef();
		if (PType.Contains(TEXT("Int"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetIntDef();
		if (PType.Contains(TEXT("Vector2"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetVec2Def();
		if (PType.Contains(TEXT("LinearColor"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetColorDef();
		if (PType.Contains(TEXT("Vector4"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetVec4Def();
		if (PType.Contains(TEXT("Quat"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetQuatDef();
		if (PType.EndsWith(TEXT("Position"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetPositionDef();
		if (PType.Contains(TEXT("Vector3"), ESearchCase::IgnoreCase) || PType.EndsWith(TEXT("Vector"), ESearchCase::IgnoreCase))
			return FNiagaraTypeDefinition::GetVec3Def();
		return FNiagaraTypeDefinition();
	};

	auto ParseVmHlslScript = [](const TSharedPtr<FJsonObject>& Obj, const TCHAR* FieldName, FVmHlslScript& Out)
	{
		const TSharedPtr<FJsonObject>* SObj = nullptr;
		if (!Obj->TryGetObjectField(FieldName, SObj) || !SObj || !SObj->IsValid()) return;
		const TSharedPtr<FJsonObject>& S = *SObj;
		S->TryGetStringField(TEXT("Stage"), Out.Stage);
		S->TryGetStringField(TEXT("Hlsl"), Out.Hlsl);
		auto ReadPins = [&](const TCHAR* ArrName, TArray<FVmHlslPin>& Dest)
		{
			const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
			if (!S->TryGetArrayField(ArrName, Arr) || !Arr) return;
			for (const TSharedPtr<FJsonValue>& PV : *Arr)
			{
				const TSharedPtr<FJsonObject> PO = PV->AsObject();
				if (!PO.IsValid()) continue;
				FVmHlslPin P;
				PO->TryGetStringField(TEXT("Name"), P.Name);
				PO->TryGetStringField(TEXT("NiagaraType"), P.NiagaraType);
				PO->TryGetStringField(TEXT("AttributeName"), P.AttrName);
				PO->TryGetStringField(TEXT("SlotKey"), P.SlotKey);
				if (!P.Name.IsEmpty()) Dest.Add(MoveTemp(P));
			}
		};
		ReadPins(TEXT("Inputs"), Out.Inputs);
		ReadPins(TEXT("Outputs"), Out.Outputs);
		const TArray<TSharedPtr<FJsonValue>>* UArr = nullptr;
		if (S->TryGetArrayField(TEXT("UserInputs"), UArr) && UArr)
		{
			for (const TSharedPtr<FJsonValue>& UV : *UArr)
			{
				const TSharedPtr<FJsonObject> UO = UV.IsValid() ? UV->AsObject() : nullptr;
				if (!UO.IsValid()) continue;
				FVmHlslUserInput U;
				UO->TryGetStringField(TEXT("Name"), U.Name);
				UO->TryGetStringField(TEXT("PinName"), U.PinName);
				UO->TryGetStringField(TEXT("NiagaraType"), U.NiagaraType);
				if (!U.Name.IsEmpty() && !U.PinName.IsEmpty()) Out.UserInputs.Add(MoveTemp(U));
			}
		}
		Out.bValid = !Out.Hlsl.IsEmpty() && Out.Outputs.Num() > 0;
	};

	auto ParseVmHlsl = [&](const TSharedPtr<FJsonObject>& Obj, FVmHlslEmitter& Out)
	{
		const TSharedPtr<FJsonObject>* VObj = nullptr;
		if (!Obj->TryGetObjectField(TEXT("VmHlsl"), VObj) || !VObj || !VObj->IsValid()) return;
		(*VObj)->TryGetStringField(TEXT("SkipReason"), Out.SkipReason);
		ParseVmHlslScript(*VObj, TEXT("Spawn"), Out.Spawn);
		ParseVmHlslScript(*VObj, TEXT("Update"), Out.Update);
	};

	struct FImportedSpriteEmitter
	{
		FString Name;
		bool bEnabled = true;
		bool bLocalSpace = false;
		float SpawnRate = 10.0f;
		float Lifetime = 2.0f;
		float SpawnRadius = 0.0f;
		float InnerRadius = 0.0f;
		float VortexSpeed = 0.0f;
		float VerticalLineLength = 0.0f;
		float TurbulenceStrength = 0.0f;
		float SpriteRotation = 0.0f;
		FVector3f OriginOffset = FVector3f::ZeroVector;
		FVector3f BoxSize = FVector3f::ZeroVector;
		FVector3f BoxCenter = FVector3f::ZeroVector;
		FVector3f VelAvg = FVector3f::ZeroVector;
		bool bHasVm = false;
		FVector2f SpriteSize = FVector2f(20.0f, 20.0f);
		FLinearColor Color = FLinearColor::White;
		float VelocitySpeed = 0.0f;
		float GravityZ = 0.0f;
		UMaterialInterface* Material = nullptr;
		FVector2D SubImageSize = FVector2D(1.0, 1.0);
		FVector2D PivotInUVSpace = FVector2D(0.5, 0.5);
		bool bSubImageBlend = false;
		bool bIsRibbon = false;
		float RibbonWidth = 12.0f;
		TArray<FColorCurveKey> ColorCurve;
		TArray<FFloatCurveKey> ScaleCurve;
		TArray<FFloatCurveKey> LatheProfileCurve;
		TArray<FFloatCurveKey> ScaleRgbCurve;
		TArray<FFloatCurveKey> AlphaCurve;
		TArray<FFloatCurveKey> DynamicParam1Curve;
		TArray<FFloatCurveKey> DynamicParam2Curve;
		float DynamicParam3 = 0.0f;
		FBakedMotion Baked;
		FVmHlslEmitter VmHlsl;
	};
	struct FImportedMeshEmitter
	{
		FString Name;
		bool bEnabled = true;
		bool bLocalSpace = true;
		float SpawnRate = 2.0f;
		float Lifetime = 3.0f;
		FVector3f Scale = FVector3f(1.0f, 1.0f, 1.0f);
		FVector3f RotationEuler = FVector3f::ZeroVector;
		FVector3f SpinSpeedEuler = FVector3f::ZeroVector;
		FVector3f TravelVector = FVector3f::ZeroVector;
		FVector3f BoxSize = FVector3f::ZeroVector;
		FVector3f BoxCenter = FVector3f::ZeroVector;
		FVector3f VelAvg = FVector3f::ZeroVector;
		bool bHasVm = false;
		FLinearColor Color = FLinearColor::White;
		float GravityZ = 0.0f;
		int32 FacingMode = 0;
		bool bLockedAxisEnable = false;
		FVector3f LockedAxis = FVector3f(0.0f, 0.0f, 1.0f);
		int32 LockedAxisSpace = 0;
		FVector2f PosZRange = FVector2f::ZeroVector;
		float DynamicParam3 = 0.0f;
		UStaticMesh* Mesh = nullptr;
		UMaterialInterface* Material = nullptr;
		TArray<FColorCurveKey> ColorCurve;
		TArray<FFloatCurveKey> ScaleCurve;
		TArray<FFloatCurveKey> LatheProfileCurve;
		TArray<FFloatCurveKey> ScaleRgbCurve;
		TArray<FFloatCurveKey> AlphaCurve;
		TArray<FFloatCurveKey> PositionCurve;
		TArray<FFloatCurveKey> DynamicParam1Curve;
		TArray<FFloatCurveKey> DynamicParam2Curve;
		FBakedMotion Baked;
		FVmHlslEmitter VmHlsl;
	};
	struct FImportedLightEmitter
	{
		FString Name;
		bool bEnabled = true;
		FLinearColor Color = FLinearColor::White;
		float Intensity = 5.0f;
		float Radius = 500.0f;
		float RadiusScale = 1.0f;
	};
	struct FImportedEmptyEmitter
	{
		FString Name;
		bool bEnabled = true;
	};

	TArray<FImportedSpriteEmitter> ImportedSprites;
	const TArray<TSharedPtr<FJsonValue>>* Sprites = nullptr;
	if (NObj->TryGetArrayField(TEXT("SpriteEmitters"), Sprites) && Sprites)
	{
		for (const TSharedPtr<FJsonValue>& V : *Sprites)
		{
			const TSharedPtr<FJsonObject> S = V->AsObject();
			if (!S.IsValid()) continue;

			FImportedSpriteEmitter Entry;
			S->TryGetStringField(TEXT("EmitterName"), Entry.Name);
			S->TryGetBoolField(TEXT("Enabled"), Entry.bEnabled);
			S->TryGetBoolField(TEXT("LocalSpace"), Entry.bLocalSpace);
			double Num = 0.0;
			if (S->TryGetNumberField(TEXT("SpawnRate"), Num)) Entry.SpawnRate = FMath::Max(0.1f, static_cast<float>(Num));
			if (S->TryGetNumberField(TEXT("Lifetime"), Num)) Entry.Lifetime = FMath::Max(0.05f, static_cast<float>(Num));
			if (S->TryGetNumberField(TEXT("SpawnRadius"), Num)) Entry.SpawnRadius = static_cast<float>(Num);
			if (S->TryGetNumberField(TEXT("InnerRadius"), Num)) Entry.InnerRadius = static_cast<float>(Num);
			if (S->TryGetNumberField(TEXT("VortexSpeed"), Num)) Entry.VortexSpeed = static_cast<float>(Num);
			if (S->TryGetNumberField(TEXT("VerticalLineLength"), Num)) Entry.VerticalLineLength = static_cast<float>(Num);
			if (S->TryGetNumberField(TEXT("TurbulenceStrength"), Num)) Entry.TurbulenceStrength = static_cast<float>(Num);
			if (S->TryGetNumberField(TEXT("SpriteRotation"), Num)) Entry.SpriteRotation = static_cast<float>(Num);
			if (S->TryGetNumberField(TEXT("VelocitySpeed"), Num)) Entry.VelocitySpeed = static_cast<float>(Num);
			if (S->TryGetNumberField(TEXT("GravityZ"), Num)) Entry.GravityZ = static_cast<float>(Num);
			if (S->TryGetNumberField(TEXT("DynamicParam3"), Num)) Entry.DynamicParam3 = static_cast<float>(Num);
			S->TryGetBoolField(TEXT("SubImageBlend"), Entry.bSubImageBlend);
			S->TryGetBoolField(TEXT("IsRibbon"), Entry.bIsRibbon);
			if (S->TryGetNumberField(TEXT("RibbonWidth"), Num)) Entry.RibbonWidth = FMath::Max(0.01f, static_cast<float>(Num));

			const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
			if (S->TryGetArrayField(TEXT("OriginOffset"), Arr) && Arr && Arr->Num() >= 3)
				Entry.OriginOffset = FVector3f(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber()));
			if (S->TryGetArrayField(TEXT("BoxSize"), Arr) && Arr && Arr->Num() >= 3)
				Entry.BoxSize = FVector3f(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber()));
			if (S->TryGetArrayField(TEXT("BoxCenter"), Arr) && Arr && Arr->Num() >= 3)
				Entry.BoxCenter = FVector3f(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber()));
			if (S->TryGetArrayField(TEXT("VelAvg"), Arr) && Arr && Arr->Num() >= 3)
				Entry.VelAvg = FVector3f(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber()));
			if (S->TryGetArrayField(TEXT("SpriteSize"), Arr) && Arr && Arr->Num() >= 2)
				Entry.SpriteSize = FVector2f(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()));
			if (S->TryGetArrayField(TEXT("Color"), Arr) && Arr && Arr->Num() >= 4)
				Entry.Color = FLinearColor(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber()), static_cast<float>((*Arr)[3]->AsNumber()));

			ParseColorCurve(S, TEXT("ColorCurve"), Entry.ColorCurve);
			ParseFloatCurve(S, TEXT("ScaleCurve"), Entry.ScaleCurve);
			ParseFloatCurve(S, TEXT("LatheProfileCurve"), Entry.LatheProfileCurve);
			ParseFloatCurve(S, TEXT("ScaleRgbCurve"), Entry.ScaleRgbCurve);
			ParseFloatCurve(S, TEXT("AlphaCurve"), Entry.AlphaCurve);
			ParseFloatCurve(S, TEXT("DynamicParam1Curve"), Entry.DynamicParam1Curve);
			ParseFloatCurve(S, TEXT("DynamicParam2Curve"), Entry.DynamicParam2Curve);
			ParseBaked(S, Entry.Baked);
			ParseVmHlsl(S, Entry.VmHlsl);
			if (Entry.Baked.bValid)
			{
				Entry.SpawnRate = Entry.Baked.SpawnRate;
				Entry.Lifetime = Entry.Baked.Lifetime;
				Entry.Color = Entry.Baked.InitialColor;
				Entry.SpriteSize = FVector2f(Entry.Baked.InitialSize.X, Entry.Baked.InitialSize.Y);
			}

			FString TexFile;
			if (S->TryGetStringField(TEXT("TextureFile"), TexFile) && !TexFile.IsEmpty())
			{
				FString TexPkgPath;
				S->TryGetStringField(TEXT("TexturePackagePath"), TexPkgPath);
				ImportTexturePng(TexFile, PackagePathToDestFolder(TexPkgPath, TexDest));
			}

			FString MatJson;
			if (S->TryGetStringField(TEXT("MaterialJson"), MatJson) && !MatJson.IsEmpty())
				Entry.Material = ImportMaterialFromJson(MatJson);

			const TArray<TSharedPtr<FJsonValue>>* SubImg = nullptr;
			if (S->TryGetArrayField(TEXT("SubImageSize"), SubImg) && SubImg && SubImg->Num() >= 2)
			{
				Entry.SubImageSize = FVector2D(
					FMath::Max(1.0, (*SubImg)[0]->AsNumber()),
					FMath::Max(1.0, (*SubImg)[1]->AsNumber()));
			}
			const TArray<TSharedPtr<FJsonValue>>* PivotArr = nullptr;
			if (S->TryGetArrayField(TEXT("PivotInUVSpace"), PivotArr) && PivotArr && PivotArr->Num() >= 2)
			{
				Entry.PivotInUVSpace = FVector2D((*PivotArr)[0]->AsNumber(), (*PivotArr)[1]->AsNumber());
			}

			ImportedSprites.Add(Entry);
		}
	}

	TArray<FImportedMeshEmitter> ImportedMeshes;
	const TArray<TSharedPtr<FJsonValue>>* Meshes = nullptr;
	if (NObj->TryGetArrayField(TEXT("MeshEmitters"), Meshes) && Meshes)
	{
		for (const TSharedPtr<FJsonValue>& V : *Meshes)
		{
			const TSharedPtr<FJsonObject> M = V->AsObject();
			if (!M.IsValid()) continue;

			FImportedMeshEmitter Entry;
			M->TryGetStringField(TEXT("EmitterName"), Entry.Name);
			M->TryGetBoolField(TEXT("Enabled"), Entry.bEnabled);
			M->TryGetBoolField(TEXT("LocalSpace"), Entry.bLocalSpace);
			double Num = 0.0;
			if (M->TryGetNumberField(TEXT("SpawnRate"), Num)) Entry.SpawnRate = FMath::Max(0.1f, static_cast<float>(Num));
			if (M->TryGetNumberField(TEXT("Lifetime"), Num)) Entry.Lifetime = FMath::Max(0.05f, static_cast<float>(Num));
			if (M->TryGetNumberField(TEXT("GravityZ"), Num)) Entry.GravityZ = static_cast<float>(Num);
			int32 IntVal = 0;
			if (M->TryGetNumberField(TEXT("FacingMode"), IntVal)) Entry.FacingMode = IntVal;
			M->TryGetBoolField(TEXT("LockedAxisEnable"), Entry.bLockedAxisEnable);
			M->TryGetBoolField(TEXT("HasVm"), Entry.bHasVm);
			if (M->TryGetNumberField(TEXT("LockedAxisSpace"), IntVal)) Entry.LockedAxisSpace = IntVal;
			const TArray<TSharedPtr<FJsonValue>>* AxisArr = nullptr;
			if (M->TryGetArrayField(TEXT("LockedAxis"), AxisArr) && AxisArr && AxisArr->Num() >= 3)
				Entry.LockedAxis = FVector3f(static_cast<float>((*AxisArr)[0]->AsNumber()), static_cast<float>((*AxisArr)[1]->AsNumber()), static_cast<float>((*AxisArr)[2]->AsNumber()));

			const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
			if (M->TryGetArrayField(TEXT("Scale"), Arr) && Arr && Arr->Num() >= 3)
				Entry.Scale = FVector3f(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber()));
			if (M->TryGetArrayField(TEXT("RotationEuler"), Arr) && Arr && Arr->Num() >= 3)
				Entry.RotationEuler = FVector3f(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber()));
			if (M->TryGetArrayField(TEXT("SpinSpeedEuler"), Arr) && Arr && Arr->Num() >= 3)
				Entry.SpinSpeedEuler = FVector3f(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber()));
			if (M->TryGetArrayField(TEXT("TravelVector"), Arr) && Arr && Arr->Num() >= 3)
				Entry.TravelVector = FVector3f(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber()));
			if (M->TryGetArrayField(TEXT("BoxSize"), Arr) && Arr && Arr->Num() >= 3)
				Entry.BoxSize = FVector3f(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber()));
			if (M->TryGetArrayField(TEXT("BoxCenter"), Arr) && Arr && Arr->Num() >= 3)
				Entry.BoxCenter = FVector3f(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber()));
			if (M->TryGetArrayField(TEXT("VelAvg"), Arr) && Arr && Arr->Num() >= 3)
				Entry.VelAvg = FVector3f(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber()));
			if (M->TryGetArrayField(TEXT("Color"), Arr) && Arr && Arr->Num() >= 4)
				Entry.Color = FLinearColor(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber()), static_cast<float>((*Arr)[3]->AsNumber()));
			if (M->TryGetArrayField(TEXT("PosZRange"), Arr) && Arr && Arr->Num() >= 2)
				Entry.PosZRange = FVector2f(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()));
			if (M->TryGetNumberField(TEXT("DynamicParam3"), Num))
				Entry.DynamicParam3 = static_cast<float>(Num);

			ParseColorCurve(M, TEXT("ColorCurve"), Entry.ColorCurve);
			ParseFloatCurve(M, TEXT("ScaleCurve"), Entry.ScaleCurve);
			ParseFloatCurve(M, TEXT("ScaleRgbCurve"), Entry.ScaleRgbCurve);
			ParseFloatCurve(M, TEXT("AlphaCurve"), Entry.AlphaCurve);
			ParseFloatCurve(M, TEXT("PositionCurve"), Entry.PositionCurve);
			ParseFloatCurve(M, TEXT("DynamicParam1Curve"), Entry.DynamicParam1Curve);
			ParseFloatCurve(M, TEXT("DynamicParam2Curve"), Entry.DynamicParam2Curve);
			ParseBaked(M, Entry.Baked);
			ParseVmHlsl(M, Entry.VmHlsl);
			if (Entry.Baked.bValid)
			{
				Entry.SpawnRate = Entry.Baked.SpawnRate;
				Entry.Lifetime = Entry.Baked.Lifetime;
				Entry.Color = Entry.Baked.InitialColor;
				Entry.Scale = Entry.Baked.InitialSize;
			}

			FString MeshJson;
			if (M->TryGetStringField(TEXT("MeshJson"), MeshJson) && !MeshJson.IsEmpty())
				Entry.Mesh = ImportStaticMeshFromJson(MeshJson);

			FString MatJson;
			if (M->TryGetStringField(TEXT("MaterialJson"), MatJson) && !MatJson.IsEmpty())
				Entry.Material = ImportMaterialFromJson(MatJson);

			ImportedMeshes.Add(Entry);
		}
	}

	TArray<FImportedLightEmitter> ImportedLights;
	TArray<FImportedEmptyEmitter> ImportedEmptyEmitters;
	const TArray<TSharedPtr<FJsonValue>>* EmptyEmitters = nullptr;
	if (NObj->TryGetArrayField(TEXT("EmptyEmitters"), EmptyEmitters) && EmptyEmitters)
	{
		for (const TSharedPtr<FJsonValue>& V : *EmptyEmitters)
		{
			const TSharedPtr<FJsonObject> E = V->AsObject();
			if (!E.IsValid()) continue;
			FImportedEmptyEmitter Entry;
			E->TryGetStringField(TEXT("EmitterName"), Entry.Name);
			E->TryGetBoolField(TEXT("Enabled"), Entry.bEnabled);
			ImportedEmptyEmitters.Add(Entry);
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* UnsupportedRendererValues = nullptr;
	if (NObj->TryGetArrayField(TEXT("UnsupportedRenderers"), UnsupportedRendererValues) && UnsupportedRendererValues && UnsupportedRendererValues->Num() > 0)
	{
		for (const TSharedPtr<FJsonValue>& Value : *UnsupportedRendererValues)
			UE_LOG(LogUExplorerImporter, Error, TEXT("Niagara '%s' contains unsupported renderer: %s"), *NObj->GetStringField(TEXT("Name")), *Value->AsString());
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* Lights = nullptr;
	if (NObj->TryGetArrayField(TEXT("LightEmitters"), Lights) && Lights)
	{
		for (const TSharedPtr<FJsonValue>& V : *Lights)
		{
			const TSharedPtr<FJsonObject> L = V->AsObject();
			if (!L.IsValid()) continue;

			FImportedLightEmitter Entry;
			L->TryGetStringField(TEXT("EmitterName"), Entry.Name);
			L->TryGetBoolField(TEXT("Enabled"), Entry.bEnabled);
			double Num = 0.0;
			if (L->TryGetNumberField(TEXT("DefaultRadius"), Num)) Entry.Radius = static_cast<float>(Num);
			if (L->TryGetNumberField(TEXT("RadiusScale"), Num)) Entry.RadiusScale = static_cast<float>(Num);
			if (L->TryGetNumberField(TEXT("Intensity"), Num)) Entry.Intensity = static_cast<float>(Num);
			const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
			if (L->TryGetArrayField(TEXT("Color"), Arr) && Arr && Arr->Num() >= 3)
				Entry.Color = FLinearColor(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber()), 1.0f);
			ImportedLights.Add(Entry);
		}
	}

	// Create the UNiagaraSystem asset at its original package path and populate its emitters
	const FString RawName = NObj->GetStringField(TEXT("Name"));
	const FString AssetName = SanitizeAssetName(RawName);
	FString NiagaraPkgPath;
	NObj->TryGetStringField(TEXT("PackagePath"), NiagaraPkgPath);
	const FString NiagaraDest = PackagePathToDestFolder(NiagaraPkgPath, TEXT("/Game/UExplorer/Niagara"));
	const FString FullPath = FString::Printf(TEXT("%s/%s.%s"), *NiagaraDest, *AssetName, *AssetName);
	UNiagaraSystem* System = LoadObject<UNiagaraSystem>(nullptr, *FullPath);
	if (!System)
	{
		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
		UNiagaraSystemFactoryNew* NiagaraFactory = NewObject<UNiagaraSystemFactoryNew>();
		System = Cast<UNiagaraSystem>(AssetTools.CreateAsset(AssetName, NiagaraDest, UNiagaraSystem::StaticClass(), NiagaraFactory));
	}

	if (System && System->GetNumEmitters() > 0)
	{
		TSet<FGuid> OldIds;
		for (const FNiagaraEmitterHandle& OldHandle : System->GetEmitterHandles())
			OldIds.Add(OldHandle.GetId());
		System->RemoveEmitterHandlesById(OldIds);
	}

	// Register exposed User.* parameters BEFORE building emitters/ApplyVmHlslStage so GetNode pins bind real typed User vars.
	if (System)
	{
		const TArray<TSharedPtr<FJsonValue>>* UserParamsArr = nullptr;
		if (NObj->TryGetArrayField(TEXT("UserParameters"), UserParamsArr) && UserParamsArr)
		{
			FNiagaraParameterStore& Exposed = System->GetExposedParameters();
			for (const TSharedPtr<FJsonValue>& ValPtr : *UserParamsArr)
			{
				const TSharedPtr<FJsonObject> PObj = ValPtr.IsValid() ? ValPtr->AsObject() : nullptr;
				if (!PObj.IsValid()) continue;
				FString PName, PType, DiClassName;
				if (!PObj->TryGetStringField(TEXT("Name"), PName) || PName.IsEmpty()) continue;
				PObj->TryGetStringField(TEXT("Type"), PType);
				PObj->TryGetStringField(TEXT("DataInterfaceClass"), DiClassName);

				if (PType.Contains(TEXT("DataInterface"), ESearchCase::IgnoreCase))
				{
					if (DiClassName.IsEmpty()) DiClassName = PType;
					UClass* DiClass = FindFirstObject<UClass>(*DiClassName, EFindFirstObjectOptions::EnsureIfAmbiguous);
					if (!DiClass) DiClass = LoadObject<UClass>(nullptr, *(TEXT("/Script/Niagara.") + DiClassName));
					if (DiClass && DiClass->IsChildOf(UNiagaraDataInterface::StaticClass()))
					{
						const FNiagaraTypeDefinition DiType(DiClass);
						const FNiagaraVariable DiVar(DiType, FName(*PName));
						Exposed.AddParameter(DiVar, true, false);
						if (UNiagaraDataInterface* DiObj = NewObject<UNiagaraDataInterface>(System, DiClass))
							Exposed.SetDataInterface(DiObj, DiVar);
					}
					continue;
				}

				const FNiagaraTypeDefinition VarType = ResolveUserParamType(PType);
				if (!VarType.IsValid()) continue;
				const FNiagaraVariable UserVar(VarType, FName(*PName));
				Exposed.AddParameter(UserVar, true, false);

				const TSharedPtr<FJsonValue> RawVal = PObj->TryGetField(TEXT("Value"));
				if (!RawVal.IsValid() || RawVal->IsNull()) continue;
				const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
				if (VarType == FNiagaraTypeDefinition::GetFloatDef() && RawVal->Type == EJson::Number)
					Exposed.SetParameterValue<float>(static_cast<float>(RawVal->AsNumber()), UserVar, true);
				else if (VarType == FNiagaraTypeDefinition::GetBoolDef())
				{
					const bool bV = (RawVal->Type == EJson::Boolean) ? RawVal->AsBool() : (RawVal->AsNumber() != 0.0);
					Exposed.SetParameterValue<FNiagaraBool>(FNiagaraBool(bV), UserVar, true);
				}
				else if (VarType == FNiagaraTypeDefinition::GetIntDef() && RawVal->Type == EJson::Number)
					Exposed.SetParameterValue<int32>(static_cast<int32>(RawVal->AsNumber()), UserVar, true);
				else if (VarType == FNiagaraTypeDefinition::GetVec2Def() && RawVal->TryGetArray(Arr) && Arr && Arr->Num() >= 2)
					Exposed.SetParameterValue<FVector2f>(FVector2f((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber()), UserVar, true);
				else if (VarType == FNiagaraTypeDefinition::GetColorDef() && RawVal->TryGetArray(Arr) && Arr && Arr->Num() >= 4)
					Exposed.SetParameterValue<FLinearColor>(FLinearColor((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber(), (*Arr)[2]->AsNumber(), (*Arr)[3]->AsNumber()), UserVar, true);
				else if (VarType == FNiagaraTypeDefinition::GetVec4Def() && RawVal->TryGetArray(Arr) && Arr && Arr->Num() >= 4)
					Exposed.SetParameterValue<FVector4f>(FVector4f((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber(), (*Arr)[2]->AsNumber(), (*Arr)[3]->AsNumber()), UserVar, true);
				else if (VarType == FNiagaraTypeDefinition::GetQuatDef() && RawVal->TryGetArray(Arr) && Arr && Arr->Num() >= 4)
					Exposed.SetParameterValue<FQuat4f>(FQuat4f((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber(), (*Arr)[2]->AsNumber(), (*Arr)[3]->AsNumber()), UserVar, true);
				else if (VarType == FNiagaraTypeDefinition::GetPositionDef() && RawVal->TryGetArray(Arr) && Arr && Arr->Num() >= 3)
					Exposed.SetParameterValue<FNiagaraPosition>(FNiagaraPosition(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber())), UserVar, true);
				else if (VarType == FNiagaraTypeDefinition::GetVec3Def() && RawVal->TryGetArray(Arr) && Arr && Arr->Num() >= 3)
					Exposed.SetParameterValue<FVector3f>(FVector3f(static_cast<float>((*Arr)[0]->AsNumber()), static_cast<float>((*Arr)[1]->AsNumber()), static_cast<float>((*Arr)[2]->AsNumber())), UserVar, true);
			}
			Exposed.PostLoad(System);
			UE_LOG(LogUExplorerImporter, Display, TEXT("[UExplorerBridge] Registered %d exposed User.* params on '%s'"), Exposed.ReadParameterVariables().Num(), *AssetName);
		}
	}

	if (System && System->GetNumEmitters() == 0)
	{
		// Prefer Minimal template (clean emitter without Fountain cone/gravity/drag)
		UNiagaraEmitter* TemplateEmitter = LoadObject<UNiagaraEmitter>(nullptr, TEXT("/Niagara/DefaultAssets/Templates/Emitters/Minimal.Minimal"));
		if (!TemplateEmitter)
			TemplateEmitter = LoadObject<UNiagaraEmitter>(nullptr, TEXT("/Niagara/DefaultAssets/Templates/Emitters/SimpleSpriteBurst.SimpleSpriteBurst"));
		if (!TemplateEmitter)
			TemplateEmitter = LoadObject<UNiagaraEmitter>(nullptr, TEXT("/Niagara/DefaultAssets/Templates/Emitters/Fountain.Fountain"));

		if (TemplateEmitter)
		{
			const FGuid TemplateVersion = TemplateEmitter->GetExposedVersion().VersionGuid;
			UNiagaraScript* FloatCurveDI = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/DynamicInputs/ValueFromCurve/FloatFromCurve.FloatFromCurve"));
			UNiagaraScript* ColorCurveDI = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/DynamicInputs/ValueFromCurve/ColorFromCurve.ColorFromCurve"));
			UNiagaraScript* VectorCurveDI = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/DynamicInputs/ValueFromCurve/VectorFromCurve.VectorFromCurve"));
			UNiagaraScript* Vector2CurveDI = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/DynamicInputs/ValueFromCurve/Vector2DFromCurve.Vector2DFromCurve"));
			UNiagaraScript* UniformRangedVecDI = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/DynamicInputs/UniformRange/UniformRangedVector.UniformRangedVector"));

			auto FindExistingModule = [](FVersionedNiagaraEmitterData* EmitterData, const TCHAR* NameContains) -> UNiagaraNodeFunctionCall*
			{
				if (!EmitterData) return nullptr;
				UNiagaraScriptSource* Source = Cast<UNiagaraScriptSource>(EmitterData->GraphSource);
				if (!Source || !Source->NodeGraph) return nullptr;
				const FString TargetNoSpace = FString(NameContains).Replace(TEXT(" "), TEXT(""));
				for (UEdGraphNode* Node : Source->NodeGraph->Nodes)
				{
					if (UNiagaraNodeFunctionCall* Fn = Cast<UNiagaraNodeFunctionCall>(Node))
					{
						const FString FnNameNoSpace = Fn->GetFunctionName().Replace(TEXT(" "), TEXT(""));
						if (FnNameNoSpace.Contains(TargetNoSpace) || (Fn->FunctionScript && Fn->FunctionScript->GetName().Contains(TargetNoSpace)))
							return Fn;
					}
				}
				return nullptr;
			};

			auto LoadNiagaraScriptByPathOrName = [](const TCHAR* ModuleAssetPath) -> UNiagaraScript*
			{
				if (UNiagaraScript* Direct = LoadObject<UNiagaraScript>(nullptr, ModuleAssetPath))
					return Direct;
				FString PathStr(ModuleAssetPath);
				int32 DotIdx = INDEX_NONE;
				if (PathStr.FindLastChar(TEXT('.'), DotIdx))
					PathStr = PathStr.Mid(DotIdx + 1);
				FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
				TArray<FAssetData> Assets;
				FARFilter Filter;
				Filter.PackagePaths.Add(TEXT("/Niagara"));
				Filter.bRecursivePaths = true;
				Filter.ClassPaths.Add(UNiagaraScript::StaticClass()->GetClassPathName());
				AssetRegistryModule.Get().GetAssets(Filter, Assets);
				for (const FAssetData& Asset : Assets)
				{
					if (Asset.AssetName.ToString().Equals(PathStr, ESearchCase::IgnoreCase))
					{
						if (UNiagaraScript* Loaded = Cast<UNiagaraScript>(Asset.GetAsset()))
							return Loaded;
					}
				}
				UE_LOG(LogTemp, Warning, TEXT("[UExplorerBridge] Failed to load Niagara module script: %s"), ModuleAssetPath);
				return nullptr;
			};

			auto AddNiagaraModule = [&LoadNiagaraScriptByPathOrName](FVersionedNiagaraEmitterData* EmitterData, ENiagaraScriptUsage Usage, const TCHAR* ModuleAssetPath) -> UNiagaraNodeFunctionCall*
			{
				if (!EmitterData) return nullptr;
				UNiagaraScriptSource* Source = Cast<UNiagaraScriptSource>(EmitterData->GraphSource);
				if (!Source || !Source->NodeGraph) return nullptr;
				UNiagaraNodeOutput* OutputNode = Source->NodeGraph->FindEquivalentOutputNode(Usage, FGuid());
				if (!OutputNode) return nullptr;
				if (UNiagaraScript* ModScript = LoadNiagaraScriptByPathOrName(ModuleAssetPath))
				{
					return FNiagaraStackGraphUtilities::AddScriptModuleToStack(ModScript, *OutputNode);
				}
				return nullptr;
			};

			auto SetPinDefaultFromVar = [](UNiagaraNodeFunctionCall* ModNode, const TCHAR* InputName, const FNiagaraTypeDefinition& TypeDef, const FNiagaraVariable& VarWithData)
			{
				if (!ModNode) return;
				const FNiagaraParameterHandle Handle(FName(*ModNode->GetFunctionName()), FName(InputName));
				UEdGraphPin& OverridePin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
					*ModNode, Handle, TypeDef, FGuid(), FGuid());
				FString PinDefaultValue;
				if (GetDefault<UEdGraphSchema_Niagara>()->TryGetPinDefaultValueFromNiagaraVariable(VarWithData, PinDefaultValue))
				{
					OverridePin.Modify();
					OverridePin.DefaultValue = PinDefaultValue;
					if (UNiagaraNode* OwningNode = Cast<UNiagaraNode>(OverridePin.GetOwningNode()))
						OwningNode->MarkNodeRequiresSynchronization(TEXT("UExplorerOverride"), true);
				}
			};

			auto SetStaticSwitchEnum = [](UNiagaraNodeFunctionCall* ModNode, const TCHAR* SwitchName, const TCHAR* SubstringMatch)
			{
				if (!ModNode) return;
				for (int32 Pass = 0; Pass < 2; ++Pass)
				{
					for (UEdGraphPin* Pin : ModNode->Pins)
					{
						if (!Pin || Pin->Direction != EGPD_Input) continue;
						const FString PinStr = Pin->PinName.ToString();
						const bool bMatch = (Pass == 0)
							? PinStr.Equals(SwitchName, ESearchCase::IgnoreCase)
							: PinStr.Contains(SwitchName, ESearchCase::IgnoreCase);
						if (!bMatch) continue;
						if (UEnum* EnumObj = Cast<UEnum>(Pin->PinType.PinSubCategoryObject.Get()))
						{
							for (int32 idx = 0; idx < EnumObj->NumEnums() - 1; ++idx)
							{
								const FString Disp = EnumObj->GetDisplayNameTextByIndex(idx).ToString();
								const FString NameStr = EnumObj->GetNameStringByIndex(idx);
								if (Disp.Contains(SubstringMatch, ESearchCase::IgnoreCase) || NameStr.Contains(SubstringMatch, ESearchCase::IgnoreCase))
								{
									Pin->Modify();
									Pin->DefaultValue = NameStr;
									ModNode->MarkNodeRequiresSynchronization(TEXT("UExplorerStaticSwitch"), true);
									ModNode->RefreshFromExternalChanges();
									return;
								}
							}
						}
					}
				}
			};

			auto SetStaticSwitchBool = [](UNiagaraNodeFunctionCall* ModNode, const TCHAR* SwitchName, bool bValue)
			{
				if (!ModNode) return;
				for (UEdGraphPin* Pin : ModNode->Pins)
				{
					if (!Pin || Pin->Direction != EGPD_Input) continue;
					if (!Pin->PinName.ToString().Equals(SwitchName, ESearchCase::IgnoreCase)) continue;
					Pin->Modify();
					Pin->DefaultValue = bValue ? TEXT("true") : TEXT("false");
					ModNode->MarkNodeRequiresSynchronization(TEXT("UExplorerStaticSwitchBool"), true);
					ModNode->RefreshFromExternalChanges();
					return;
				}
			};

			auto MakeRapidVar = [](const FString& UniqueName, ENiagaraScriptUsage Usage, const FName& Aliased, const FNiagaraTypeDefinition& TypeDef)
			{
				const bool bSysScript = (Usage == ENiagaraScriptUsage::SystemSpawnScript || Usage == ENiagaraScriptUsage::SystemUpdateScript);
				return FNiagaraUtilities::ConvertVariableToRapidIterationConstantName(
					FNiagaraVariable(TypeDef, Aliased), bSysScript ? nullptr : *UniqueName, Usage);
			};

			auto SetRapidFloat = [&SetPinDefaultFromVar, &MakeRapidVar](FVersionedNiagaraEmitterData* EmitterData, const FString& UniqueName, ENiagaraScriptUsage Usage, UNiagaraNodeFunctionCall* ModNode, const TCHAR* InputName, float Value)
			{
				if (!EmitterData || !ModNode) return;
				FNiagaraVariable LocalVar(FNiagaraTypeDefinition::GetFloatDef(), NAME_None);
				LocalVar.SetValue<float>(Value);
				SetPinDefaultFromVar(ModNode, InputName, FNiagaraTypeDefinition::GetFloatDef(), LocalVar);
				if (UNiagaraScript* Script = EmitterData->GetScript(Usage, FGuid()))
				{
					const FName Aliased(*FString::Printf(TEXT("%s.%s"), *ModNode->GetFunctionName(), InputName));
					FNiagaraVariable Var = MakeRapidVar(UniqueName, Usage, Aliased, FNiagaraTypeDefinition::GetFloatDef());
					Script->RapidIterationParameters.SetParameterValue(Value, Var, true);
				}
			};

			auto SetRapidBool = [&SetPinDefaultFromVar, &MakeRapidVar](FVersionedNiagaraEmitterData* EmitterData, const FString& UniqueName, ENiagaraScriptUsage Usage, UNiagaraNodeFunctionCall* ModNode, const TCHAR* InputName, bool bValue)
			{
				if (!EmitterData || !ModNode) return;
				const FNiagaraBool NBool(bValue);
				FNiagaraVariable LocalVar(FNiagaraTypeDefinition::GetBoolDef(), NAME_None);
				LocalVar.SetValue<FNiagaraBool>(NBool);
				SetPinDefaultFromVar(ModNode, InputName, FNiagaraTypeDefinition::GetBoolDef(), LocalVar);
				if (UNiagaraScript* Script = EmitterData->GetScript(Usage, FGuid()))
				{
					const FName Aliased(*FString::Printf(TEXT("%s.%s"), *ModNode->GetFunctionName(), InputName));
					FNiagaraVariable Var = MakeRapidVar(UniqueName, Usage, Aliased, FNiagaraTypeDefinition::GetBoolDef());
					Script->RapidIterationParameters.SetParameterValue(NBool, Var, true);
				}
			};

			auto SetRapidVec2 = [&SetPinDefaultFromVar, &MakeRapidVar](FVersionedNiagaraEmitterData* EmitterData, const FString& UniqueName, ENiagaraScriptUsage Usage, UNiagaraNodeFunctionCall* ModNode, const TCHAR* InputName, const FVector2f& Value)
			{
				if (!EmitterData || !ModNode) return;
				FNiagaraVariable LocalVar(FNiagaraTypeDefinition::GetVec2Def(), NAME_None);
				LocalVar.SetValue<FVector2f>(Value);
				SetPinDefaultFromVar(ModNode, InputName, FNiagaraTypeDefinition::GetVec2Def(), LocalVar);
				if (UNiagaraScript* Script = EmitterData->GetScript(Usage, FGuid()))
				{
					const FName Aliased(*FString::Printf(TEXT("%s.%s"), *ModNode->GetFunctionName(), InputName));
					FNiagaraVariable Var = MakeRapidVar(UniqueName, Usage, Aliased, FNiagaraTypeDefinition::GetVec2Def());
					Script->RapidIterationParameters.SetParameterValue(Value, Var, true);
				}
			};

			auto SetRapidVec3 = [&SetPinDefaultFromVar, &MakeRapidVar](FVersionedNiagaraEmitterData* EmitterData, const FString& UniqueName, ENiagaraScriptUsage Usage, UNiagaraNodeFunctionCall* ModNode, const TCHAR* InputName, const FVector3f& Value)
			{
				if (!EmitterData || !ModNode) return;
				FNiagaraVariable LocalVar(FNiagaraTypeDefinition::GetVec3Def(), NAME_None);
				LocalVar.SetValue<FVector3f>(Value);
				SetPinDefaultFromVar(ModNode, InputName, FNiagaraTypeDefinition::GetVec3Def(), LocalVar);
				if (UNiagaraScript* Script = EmitterData->GetScript(Usage, FGuid()))
				{
					const FName Aliased(*FString::Printf(TEXT("%s.%s"), *ModNode->GetFunctionName(), InputName));
					FNiagaraVariable Var = MakeRapidVar(UniqueName, Usage, Aliased, FNiagaraTypeDefinition::GetVec3Def());
					Script->RapidIterationParameters.SetParameterValue(Value, Var, true);
				}
			};

			auto SetRapidColor = [&SetPinDefaultFromVar, &MakeRapidVar](FVersionedNiagaraEmitterData* EmitterData, const FString& UniqueName, ENiagaraScriptUsage Usage, UNiagaraNodeFunctionCall* ModNode, const TCHAR* InputName, const FLinearColor& Value)
			{
				if (!EmitterData || !ModNode) return;
				FNiagaraVariable LocalVar(FNiagaraTypeDefinition::GetColorDef(), NAME_None);
				LocalVar.SetValue<FLinearColor>(Value);
				SetPinDefaultFromVar(ModNode, InputName, FNiagaraTypeDefinition::GetColorDef(), LocalVar);
				if (UNiagaraScript* Script = EmitterData->GetScript(Usage, FGuid()))
				{
					const FName Aliased(*FString::Printf(TEXT("%s.%s"), *ModNode->GetFunctionName(), InputName));
					FNiagaraVariable Var = MakeRapidVar(UniqueName, Usage, Aliased, FNiagaraTypeDefinition::GetColorDef());
					Script->RapidIterationParameters.SetParameterValue(Value, Var, true);
				}
			};

			auto SetRapidQuat = [&SetPinDefaultFromVar, &MakeRapidVar](FVersionedNiagaraEmitterData* EmitterData, const FString& UniqueName, ENiagaraScriptUsage Usage, UNiagaraNodeFunctionCall* ModNode, const TCHAR* InputName, const FQuat4f& Value)
			{
				if (!EmitterData || !ModNode) return;
				FNiagaraVariable LocalVar(FNiagaraTypeDefinition::GetQuatDef(), NAME_None);
				LocalVar.SetValue<FQuat4f>(Value);
				SetPinDefaultFromVar(ModNode, InputName, FNiagaraTypeDefinition::GetQuatDef(), LocalVar);
				if (UNiagaraScript* Script = EmitterData->GetScript(Usage, FGuid()))
				{
					const FName Aliased(*FString::Printf(TEXT("%s.%s"), *ModNode->GetFunctionName(), InputName));
					FNiagaraVariable Var = MakeRapidVar(UniqueName, Usage, Aliased, FNiagaraTypeDefinition::GetQuatDef());
					Script->RapidIterationParameters.SetParameterValue(Value, Var, true);
				}
			};

			auto BindCurveIndexToNormalizedAge = [](UNiagaraNodeFunctionCall* DynNode)
			{
				if (!DynNode) return;
				const FNiagaraParameterHandle IdxHandle(FName(*DynNode->GetFunctionName()), FName(TEXT("CurveIndex")));
				UEdGraphPin& IdxPin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
					*DynNode, IdxHandle, FNiagaraTypeDefinition::GetFloatDef(), FGuid(), FGuid());
				const FNiagaraVariableBase NormAgeVar(FNiagaraTypeDefinition::GetFloatDef(), FName(TEXT("Particles.NormalizedAge")));
				TSet<FNiagaraVariableBase> KnownParams;
				KnownParams.Add(NormAgeVar);
				FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(IdxPin, NormAgeVar, KnownParams);
			};

			auto MaterialHasDynamicParameter = [](UMaterialInterface* MatIface) -> bool
			{
				if (!MatIface) return false;
				UMaterial* BaseMat = MatIface->GetMaterial();
				if (!BaseMat) return false;
				for (UMaterialExpression* Expr : BaseMat->GetExpressions())
				{
					if (Expr && Expr->GetClass()->GetName().Contains(TEXT("DynamicParameter")))
						return true;
				}
				return false;
			};

			auto SetFloatCurveInput = [&](UNiagaraNodeFunctionCall* ModNode, const TCHAR* InputName, const TArray<FFloatCurveKey>& Keys)
			{
				if (!ModNode || !FloatCurveDI || Keys.Num() == 0) return;
				const FNiagaraParameterHandle Handle(FName(*ModNode->GetFunctionName()), FName(InputName));
				UEdGraphPin& OverridePin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
					*ModNode, Handle, FNiagaraTypeDefinition::GetFloatDef(), FGuid(), FGuid());
				UNiagaraNodeFunctionCall* DynNode = nullptr;
				FNiagaraStackGraphUtilities::SetDynamicInputForFunctionInput(OverridePin, FloatCurveDI, DynNode);
				if (DynNode)
				{
					BindCurveIndexToNormalizedAge(DynNode);
					const FNiagaraParameterHandle CurveHandle(FName(*DynNode->GetFunctionName()), FName(TEXT("FloatCurve")));
					UEdGraphPin& CurvePin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
						*DynNode, CurveHandle, FNiagaraTypeDefinition(UNiagaraDataInterfaceCurve::StaticClass()), FGuid(), FGuid());
					UNiagaraDataInterface* OutDI = nullptr;
					FNiagaraStackGraphUtilities::SetDataInterfaceValueForFunctionInput(CurvePin, UNiagaraDataInterfaceCurve::StaticClass(), TEXT("FloatCurve"), OutDI);
					if (UNiagaraDataInterfaceCurve* CurveObj = Cast<UNiagaraDataInterfaceCurve>(OutDI))
					{
						CurveObj->Curve.Reset();
						for (const FFloatCurveKey& K : Keys)
							CurveObj->Curve.AddKey(K.Time, K.Value);
						if (Keys.Num() == 1)
							CurveObj->Curve.AddKey(Keys[0].Time + 1.0f, Keys[0].Value);
						CurveObj->UpdateLUT();
						CurveObj->PostEditChange();
					}
				}
			};

			auto SetColorCurveInput = [&](UNiagaraNodeFunctionCall* ModNode, const TCHAR* InputName, const TArray<FColorCurveKey>& Keys)
			{
				if (!ModNode || !ColorCurveDI || Keys.Num() == 0) return;
				const FNiagaraParameterHandle Handle(FName(*ModNode->GetFunctionName()), FName(InputName));
				UEdGraphPin& OverridePin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
					*ModNode, Handle, FNiagaraTypeDefinition::GetColorDef(), FGuid(), FGuid());
				UNiagaraNodeFunctionCall* DynNode = nullptr;
				FNiagaraStackGraphUtilities::SetDynamicInputForFunctionInput(OverridePin, ColorCurveDI, DynNode);
				if (DynNode)
				{
					BindCurveIndexToNormalizedAge(DynNode);
					const FNiagaraParameterHandle CurveHandle(FName(*DynNode->GetFunctionName()), FName(TEXT("ColorCurve")));
					UEdGraphPin& CurvePin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
						*DynNode, CurveHandle, FNiagaraTypeDefinition(UNiagaraDataInterfaceColorCurve::StaticClass()), FGuid(), FGuid());
					UNiagaraDataInterface* OutDI = nullptr;
					FNiagaraStackGraphUtilities::SetDataInterfaceValueForFunctionInput(CurvePin, UNiagaraDataInterfaceColorCurve::StaticClass(), TEXT("ColorCurve"), OutDI);
					if (UNiagaraDataInterfaceColorCurve* CurveObj = Cast<UNiagaraDataInterfaceColorCurve>(OutDI))
					{
						CurveObj->RedCurve.Reset();
						CurveObj->GreenCurve.Reset();
						CurveObj->BlueCurve.Reset();
						CurveObj->AlphaCurve.Reset();
						for (const FColorCurveKey& K : Keys)
						{
							CurveObj->RedCurve.AddKey(K.Time, K.Color.R);
							CurveObj->GreenCurve.AddKey(K.Time, K.Color.G);
							CurveObj->BlueCurve.AddKey(K.Time, K.Color.B);
							CurveObj->AlphaCurve.AddKey(K.Time, K.Color.A);
						}
						if (Keys.Num() == 1)
						{
							const float T2 = Keys[0].Time + 1.0f;
							CurveObj->RedCurve.AddKey(T2, Keys[0].Color.R);
							CurveObj->GreenCurve.AddKey(T2, Keys[0].Color.G);
							CurveObj->BlueCurve.AddKey(T2, Keys[0].Color.B);
							CurveObj->AlphaCurve.AddKey(T2, Keys[0].Color.A);
						}
						CurveObj->UpdateLUT();
						CurveObj->PostEditChange();
					}
				}
			};

			auto SetVectorCurveInput = [&](UNiagaraNodeFunctionCall* ModNode, const TCHAR* InputName, const TArray<FFloatCurveKey>& Keys)
			{
				if (!ModNode || !VectorCurveDI || Keys.Num() == 0) return;
				const FNiagaraParameterHandle Handle(FName(*ModNode->GetFunctionName()), FName(InputName));
				UEdGraphPin& OverridePin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
					*ModNode, Handle, FNiagaraTypeDefinition::GetVec3Def(), FGuid(), FGuid());
				UNiagaraNodeFunctionCall* DynNode = nullptr;
				FNiagaraStackGraphUtilities::SetDynamicInputForFunctionInput(OverridePin, VectorCurveDI, DynNode);
				if (DynNode)
				{
					BindCurveIndexToNormalizedAge(DynNode);
					const FNiagaraParameterHandle CurveHandle(FName(*DynNode->GetFunctionName()), FName(TEXT("VectorCurve")));
					UEdGraphPin& CurvePin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
						*DynNode, CurveHandle, FNiagaraTypeDefinition(UNiagaraDataInterfaceVectorCurve::StaticClass()), FGuid(), FGuid());
					UNiagaraDataInterface* OutDI = nullptr;
					FNiagaraStackGraphUtilities::SetDataInterfaceValueForFunctionInput(CurvePin, UNiagaraDataInterfaceVectorCurve::StaticClass(), TEXT("VectorCurve"), OutDI);
					if (UNiagaraDataInterfaceVectorCurve* CurveObj = Cast<UNiagaraDataInterfaceVectorCurve>(OutDI))
					{
						CurveObj->XCurve.Reset();
						CurveObj->YCurve.Reset();
						CurveObj->ZCurve.Reset();
						for (const FFloatCurveKey& K : Keys)
						{
							CurveObj->XCurve.AddKey(K.Time, K.Value);
							CurveObj->YCurve.AddKey(K.Time, K.Value);
							CurveObj->ZCurve.AddKey(K.Time, K.Value);
						}
						CurveObj->UpdateLUT();
						CurveObj->PostEditChange();
					}
				}
			};

			// 3-axis VectorFromCurve (SetVectorCurveInput above writes the same value to X, Y and Z)
			auto SetVectorCurveXYZ = [&](UNiagaraNodeFunctionCall* ModNode, const FName& InputName, const TArray<FVector4f>& Keys) -> bool
			{
				if (!ModNode || !VectorCurveDI || Keys.Num() == 0) return false;
				const FNiagaraParameterHandle Handle(FName(*ModNode->GetFunctionName()), InputName);
				UEdGraphPin& OverridePin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
					*ModNode, Handle, FNiagaraTypeDefinition::GetVec3Def(), FGuid(), FGuid());
				UNiagaraNodeFunctionCall* DynNode = nullptr;
				FNiagaraStackGraphUtilities::SetDynamicInputForFunctionInput(OverridePin, VectorCurveDI, DynNode);
				if (!DynNode) return false;
				BindCurveIndexToNormalizedAge(DynNode);
				const FNiagaraParameterHandle CurveHandle(FName(*DynNode->GetFunctionName()), FName(TEXT("VectorCurve")));
				UEdGraphPin& CurvePin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
					*DynNode, CurveHandle, FNiagaraTypeDefinition(UNiagaraDataInterfaceVectorCurve::StaticClass()), FGuid(), FGuid());
				UNiagaraDataInterface* OutDI = nullptr;
				FNiagaraStackGraphUtilities::SetDataInterfaceValueForFunctionInput(CurvePin, UNiagaraDataInterfaceVectorCurve::StaticClass(), TEXT("VectorCurve"), OutDI);
				UNiagaraDataInterfaceVectorCurve* CurveObj = Cast<UNiagaraDataInterfaceVectorCurve>(OutDI);
				if (!CurveObj) return false;
				CurveObj->XCurve.Reset();
				CurveObj->YCurve.Reset();
				CurveObj->ZCurve.Reset();
				for (const FVector4f& K : Keys)
				{
					CurveObj->XCurve.AddKey(K.X, K.Y);
					CurveObj->YCurve.AddKey(K.X, K.Z);
					CurveObj->ZCurve.AddKey(K.X, K.W);
				}
				CurveObj->UpdateLUT();
				CurveObj->PostEditChange();
				return true;
			};

			auto SetVector2CurveInput = [&](UNiagaraNodeFunctionCall* ModNode, const TCHAR* InputName, const TArray<FVector3f>& Keys) -> bool
			{
				if (!ModNode || !Vector2CurveDI || Keys.Num() == 0) return false;
				const FNiagaraParameterHandle Handle(FName(*ModNode->GetFunctionName()), FName(InputName));
				UEdGraphPin& OverridePin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
					*ModNode, Handle, FNiagaraTypeDefinition::GetVec2Def(), FGuid(), FGuid());
				UNiagaraNodeFunctionCall* DynNode = nullptr;
				FNiagaraStackGraphUtilities::SetDynamicInputForFunctionInput(OverridePin, Vector2CurveDI, DynNode);
				if (!DynNode) return false;
				BindCurveIndexToNormalizedAge(DynNode);
				const FNiagaraParameterHandle CurveHandle(FName(*DynNode->GetFunctionName()), FName(TEXT("Vector2Curve")));
				UEdGraphPin& CurvePin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
					*DynNode, CurveHandle, FNiagaraTypeDefinition(UNiagaraDataInterfaceVector2DCurve::StaticClass()), FGuid(), FGuid());
				UNiagaraDataInterface* OutDI = nullptr;
				FNiagaraStackGraphUtilities::SetDataInterfaceValueForFunctionInput(CurvePin, UNiagaraDataInterfaceVector2DCurve::StaticClass(), TEXT("Vector2Curve"), OutDI);
				UNiagaraDataInterfaceVector2DCurve* CurveObj = Cast<UNiagaraDataInterfaceVector2DCurve>(OutDI);
				if (!CurveObj) return false;
				CurveObj->XCurve.Reset();
				CurveObj->YCurve.Reset();
				for (const FVector3f& K : Keys)
				{
					CurveObj->XCurve.AddKey(K.X, K.Y);
					CurveObj->YCurve.AddKey(K.X, K.Z);
				}
				CurveObj->UpdateLUT();
				CurveObj->PostEditChange();
				return true;
			};

			auto SetUniformRangedVec3 = [&](FVersionedNiagaraEmitterData* EmitterData, const FString& UniqueName, ENiagaraScriptUsage Usage, UNiagaraNodeFunctionCall* ModNode, const TCHAR* InputName, const FVector3f& MinV, const FVector3f& MaxV) -> bool
			{
				if (!EmitterData || !ModNode || !UniformRangedVecDI) return false;
				const FNiagaraParameterHandle Handle(FName(*ModNode->GetFunctionName()), FName(InputName));
				UEdGraphPin& OverridePin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
					*ModNode, Handle, FNiagaraTypeDefinition::GetVec3Def(), FGuid(), FGuid());
				UNiagaraNodeFunctionCall* DynNode = nullptr;
				FNiagaraStackGraphUtilities::SetDynamicInputForFunctionInput(OverridePin, UniformRangedVecDI, DynNode);
				if (!DynNode) return false;
				SetRapidVec3(EmitterData, UniqueName, Usage, DynNode, TEXT("Minimum"), MinV);
				SetRapidVec3(EmitterData, UniqueName, Usage, DynNode, TEXT("Maximum"), MaxV);
				return true;
			};

			// Reproduces the cooked VM motion from real Particles.Velocity / UID-tracked motion without finite-difference spikes
			// or hardcoded Vortex/Drag overrides.
			auto ApplyBakedMotion = [&](FVersionedNiagaraEmitterData* EmitterData, const FString& UniqueName, const FBakedMotion& B, bool bIsMesh) -> bool
			{
				if (!EmitterData || !B.bValid) return false;
				UNiagaraScriptSource* Source = Cast<UNiagaraScriptSource>(EmitterData->GraphSource);
				if (!Source || !Source->NodeGraph) return false;
				UNiagaraNodeOutput* UpdateOut = Source->NodeGraph->FindEquivalentOutputNode(ENiagaraScriptUsage::ParticleUpdateScript, FGuid());
				if (!UpdateOut) return false;

				// 1) Spawn distribution
				if (UNiagaraNodeFunctionCall* ShapeMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("/Niagara/Modules/Spawn/Location/V2/ShapeLocation.ShapeLocation")))
				{
					if (B.SpawnShape.Equals(TEXT("Cylinder"), ESearchCase::IgnoreCase) && B.SpawnRadius > 0.5f)
					{
						SetStaticSwitchEnum(ShapeMod, TEXT("Shape Primitive"), TEXT("Cylinder"));
						SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, ShapeMod, TEXT("Cylinder Radius"), B.SpawnRadius);
						SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, ShapeMod, TEXT("Cylinder Height"), FMath::Max(0.01f, B.SpawnHeight));
						if (B.SpawnInnerRadius > 1.0f)
						{
							SetStaticSwitchBool(ShapeMod, TEXT("Surface Only"), true);
							SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, ShapeMod, TEXT("Surface Only Band Thickness"), FMath::Max(1.0f, B.SpawnRadius - B.SpawnInnerRadius));
						}
					}
					else
					{
						SetStaticSwitchEnum(ShapeMod, TEXT("Shape Primitive"), TEXT("Box"));
						SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, ShapeMod, TEXT("Box Size"),
							FVector3f(FMath::Max(0.01f, B.SpawnSize.X), FMath::Max(0.01f, B.SpawnSize.Y), FMath::Max(0.01f, B.SpawnSize.Z)));
					}
					SetStaticSwitchEnum(ShapeMod, TEXT("Offset"), TEXT("Default"));
					SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, ShapeMod, TEXT("Offset"), B.SpawnCenter);
				}

				// 2) Velocity & fitted forces by classified MotionMode
				const FString Mode = B.MotionMode.IsEmpty()
					? (B.Model.Equals(TEXT("Cylindrical"), ESearchCase::IgnoreCase) ? TEXT("Vortex") : TEXT("BulkPath"))
					: B.MotionMode;
				const float EffRadius = FMath::Max(B.AvgRadius, B.SpawnRadius);
				bool bNeedsSolver = false;
				bool bVelOk = false;

				auto ApplyFittedForces = [&]()
				{
					if (B.Drag > 0.05f)
					{
						if (UNiagaraNodeFunctionCall* DragMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Forces/Drag.Drag")))
							SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, DragMod, TEXT("Drag"), B.Drag);
						bNeedsSolver = true;
					}
					if (FMath::Abs(B.GravityZ) > 20.0f)
					{
						if (UNiagaraNodeFunctionCall* GravMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Forces/GravityForce.GravityForce")))
							SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, GravMod, TEXT("Gravity"), FVector3f(0.0f, 0.0f, B.GravityZ));
						bNeedsSolver = true;
					}
					if (B.NoiseStrength > 30.0f)
					{
						if (UNiagaraNodeFunctionCall* CurlMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Forces/V2/CurlNoiseForce.CurlNoiseForce")))
							SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, CurlMod, TEXT("Noise Strength"), FMath::Min(B.NoiseStrength, 3000.0f));
						bNeedsSolver = true;
					}
				};

				if (Mode.Equals(TEXT("Static"), ESearchCase::IgnoreCase))
				{
					bVelOk = true;
				}
				else if (Mode.Equals(TEXT("Vortex"), ESearchCase::IgnoreCase))
				{
					if (FMath::Abs(B.InitialVelMean.Z) > 5.0f)
					{
						if (UNiagaraNodeFunctionCall* VelMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("/Niagara/Modules/Spawn/Velocity/AddVelocity.AddVelocity")))
							SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, VelMod, TEXT("Velocity"), FVector3f(0.0f, 0.0f, B.InitialVelMean.Z));
					}
					if (FMath::Abs(B.RadialSpeed) > 10.0f && !B.RadialMode.Equals(TEXT("None"), ESearchCase::IgnoreCase))
					{
						if (UNiagaraNodeFunctionCall* RadMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("/Niagara/Modules/Spawn/Velocity/AddVelocityFromPoint.AddVelocityFromPoint")))
						{
							SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, RadMod, TEXT("Velocity Strength"), B.RadialSpeed);
							SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, RadMod, TEXT("Origin Offset"), B.Center);
						}
					}
					const float TanAmt = (FMath::Abs(B.TangentialSpeed) > 5.0f) ? B.TangentialSpeed : (B.OrbitRadPerSec * EffRadius);
					if (UNiagaraNodeFunctionCall* VortexVel = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Velocity/VortexVelocity.VortexVelocity")))
					{
						// VortexVelocity adds (tangent * VelocityAmount * DeltaTime) to Particles.Initial.Velocity; set Delta Time = 1.0 so Velocity Amount is directly cm/s.
						SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, VortexVel, TEXT("Velocity Amount"), TanAmt);
						SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, VortexVel, TEXT("Delta Time"), 1.0f);
						SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, VortexVel, TEXT("Vortex Axis"), FVector3f(0.0f, 0.0f, 1.0f));
						SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, VortexVel, TEXT("Vortex Origin"), B.Center);
						bVelOk = true;
						bNeedsSolver = true;
					}
					else if (UNiagaraNodeFunctionCall* VortexMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Forces/VortexForce.VortexForce")))
					{
						SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, VortexMod, TEXT("Vortex Force Amount"), TanAmt * 2.0f);
						SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, VortexMod, TEXT("Vortex Axis"), FVector3f(0.0f, 0.0f, 1.0f));
						SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, VortexMod, TEXT("Vortex Origin"), B.Center);
						bVelOk = true;
						bNeedsSolver = true;
					}
					ApplyFittedForces();
				}
				else if (Mode.Equals(TEXT("Radial"), ESearchCase::IgnoreCase))
				{
					if (UNiagaraNodeFunctionCall* RadMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("/Niagara/Modules/Spawn/Velocity/AddVelocityFromPoint.AddVelocityFromPoint")))
					{
						SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, RadMod, TEXT("Velocity Strength"), B.RadialSpeed);
						SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, RadMod, TEXT("Origin Offset"), B.SpawnCenter);
						bVelOk = true;
						bNeedsSolver = true;
					}
					const FVector3f BulkSeed = B.RadialMode.Equals(TEXT("XY"), ESearchCase::IgnoreCase)
						? B.InitialVelMean
						: FVector3f::ZeroVector;
					if (BulkSeed.Size() > 10.0f)
					{
						if (UNiagaraNodeFunctionCall* VelMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("/Niagara/Modules/Spawn/Velocity/AddVelocity.AddVelocity")))
							SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, VelMod, TEXT("Velocity"), BulkSeed);
						bNeedsSolver = true;
					}
					ApplyFittedForces();
				}
				else if (Mode.Equals(TEXT("Ballistic"), ESearchCase::IgnoreCase))
				{
					if (UNiagaraNodeFunctionCall* VelMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("/Niagara/Modules/Spawn/Velocity/AddVelocity.AddVelocity")))
					{
						if (B.InitialVelSpread.SizeSquared() > 100.0f &&
							SetUniformRangedVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, VelMod, TEXT("Velocity"),
								B.InitialVelMean - B.InitialVelSpread, B.InitialVelMean + B.InitialVelSpread))
						{
							bVelOk = true;
						}
						else
						{
							SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, VelMod, TEXT("Velocity"), B.InitialVelMean);
							bVelOk = true;
						}
						bNeedsSolver = true;
					}
					ApplyFittedForces();
				}
				else // BulkPath
				{
					TArray<FNiagaraVariable> Vars;
					Vars.Add(FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), FName(TEXT("Particles.Velocity"))));
					TArray<FString> Defaults;
					Defaults.Add(FString());
					UNiagaraNodeAssignment* Assign = FNiagaraStackGraphUtilities::AddParameterModuleToStack(Vars, *UpdateOut, INDEX_NONE, Defaults);
					bVelOk = Assign && SetVectorCurveXYZ(Assign, FName(TEXT("Particles.Velocity")), B.VelocityKeys);
					bNeedsSolver = true;
				}

				if (bNeedsSolver)
					AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Solvers/SolveForcesAndVelocity.SolveForcesAndVelocity"));

				// 3) Color / size / scale over age
				if (B.ColorKeys.Num() > 0)
				{
					if (UNiagaraNodeFunctionCall* ColorMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Color/Color.Color")))
						SetColorCurveInput(ColorMod, TEXT("Color"), B.ColorKeys);
				}
				if (bIsMesh && B.ScaleKeys.Num() > 0)
				{
					if (UNiagaraNodeFunctionCall* ScaleMeshMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Size/ScaleMeshSize.ScaleMeshSize")))
						SetVectorCurveXYZ(ScaleMeshMod, FName(TEXT("Scale Factor")), B.ScaleKeys);
				}
				if (!bIsMesh && (B.SizeKeysXY.Num() > 0 || B.SizeKeys.Num() > 0))
				{
					if (UNiagaraNodeFunctionCall* ScaleSizeMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Size/ScaleSpriteSize.ScaleSpriteSize")))
					{
						bool bAspectVaries = false;
						for (const FVector3f& K : B.SizeKeysXY)
							if (FMath::Abs(K.Y - K.Z) > 0.05f) { bAspectVaries = true; break; }
						if (bAspectVaries && B.SizeKeysXY.Num() > 0 && Vector2CurveDI)
						{
							// Non-Uniform (NewEnumerator2) binds Vector2D dynamic input to "Scale Factor" (not "Non-Uniform Curve Sprite Scale").
							SetStaticSwitchEnum(ScaleSizeMod, TEXT("Scale Sprite Size Mode"), TEXT("Non-Uniform"));
							if (!SetVector2CurveInput(ScaleSizeMod, TEXT("Scale Factor"), B.SizeKeysXY) && B.SizeKeys.Num() > 0)
							{
								SetStaticSwitchEnum(ScaleSizeMod, TEXT("Scale Sprite Size Mode"), TEXT("Uniform"));
								SetFloatCurveInput(ScaleSizeMod, TEXT("Uniform Scale Factor"), B.SizeKeys);
							}
						}
						else if (B.SizeKeys.Num() > 0)
						{
							SetStaticSwitchEnum(ScaleSizeMod, TEXT("Scale Sprite Size Mode"), TEXT("Uniform"));
							SetFloatCurveInput(ScaleSizeMod, TEXT("Uniform Scale Factor"), B.SizeKeys);
						}
					}
				}

				// 4) Orientation & spin
				if (bIsMesh && B.bHasOrientation)
				{
					if (UNiagaraNodeFunctionCall* InitOrient = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("/Niagara/Modules/Spawn/Orientation/V3/InitialMeshOrientation.InitialMeshOrientation")))
					{
						SetStaticSwitchEnum(InitOrient, TEXT("Mesh Orientation Mode"), TEXT("Orient to Quaternion"));
						SetRapidQuat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, InitOrient, TEXT("Orientation Quaternion"), B.Orientation);
					}
				}
				if (bIsMesh && B.AngularVelocityDeg.SizeSquared() > 1.0f)
				{
					if (UNiagaraNodeFunctionCall* UpdOrient = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Orientation/V3/UpdateMeshOrientation.UpdateMeshOrientation")))
					{
						// UpdateMeshOrientation's ApplyRotationVector multiplies RotationVector * RotationRate * DeltaTime * TWO_PI (rev/s).
						// Rotation Rate is a float multiplier (default 1.0) and Rotation Vector is the Vector3f axis/speed in rotations/sec.
						SetStaticSwitchEnum(UpdOrient, TEXT("Orientation Method"), TEXT("Rotation Rate"));
						SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, UpdOrient, TEXT("Rotation Rate"), 1.0f);
						SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, UpdOrient, TEXT("Rotation Vector"), B.AngularVelocityDeg / 360.0f);
					}
				}
				if (!bIsMesh && FMath::Abs(B.SpriteRotationRateDeg) > 1.0f)
				{
					if (UNiagaraNodeFunctionCall* SprRot = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Orientation/SpriteRotationRate.SpriteRotationRate")))
						SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, SprRot, TEXT("Rotation Rate"), B.SpriteRotationRateDeg);
				}

				UE_LOG(LogUExplorerImporter, Log, TEXT("[UExplorerBridge] Baked motion '%s' mode=%s radMode=%s radV=%.1f tanV=%.1f drag=%.2f gZ=%.1f burst=%d(%d) life=%.3f velOk=%d"),
					*UniqueName, *Mode, *B.RadialMode, B.RadialSpeed, B.TangentialSpeed, B.Drag, B.GravityZ, B.bIsBurst ? 1 : 0, B.BurstCount, B.Lifetime, bVelOk ? 1 : 0);
				return true;
			};

			const bool bUseVmHlslMode = CVarUExplorerNiagaraMode.GetValueOnAnyThread().Equals(TEXT("vmhlsl"), ESearchCase::IgnoreCase);

			auto ApplyVmHlslStage = [&](FVersionedNiagaraEmitterData* EmitterData, ENiagaraScriptUsage StageUsage, const FVmHlslScript& S, bool bAfterParticleState) -> bool
			{
				if (!EmitterData || !S.bValid || S.Hlsl.IsEmpty() || S.Outputs.Num() == 0) return false;
				UNiagaraScriptSource* Source = Cast<UNiagaraScriptSource>(EmitterData->GraphSource);
				if (!Source || !Source->NodeGraph) return false;
				UNiagaraNodeOutput* StageOut = Source->NodeGraph->FindEquivalentOutputNode(StageUsage, FGuid());
				if (!StageOut) return false;

				auto SplitAttrComp = [](const FString& AttrName, FString& OutBase, FString& OutComp)
				{
					int32 DotIdx = INDEX_NONE;
					if (AttrName.FindLastChar(TEXT('.'), DotIdx) && DotIdx + 2 == AttrName.Len())
					{
						const TCHAR C = AttrName[DotIdx + 1];
						if (C == TEXT('x') || C == TEXT('y') || C == TEXT('z') || C == TEXT('w'))
						{
							OutBase = AttrName.Left(DotIdx);
							OutComp = AttrName.Mid(DotIdx + 1);
							return;
						}
					}
					OutBase = AttrName;
					OutComp.Reset();
				};

				auto ResolveVarType = [](const FString& BaseAttr, int32 MaxCompIdx, bool bHasComp, bool bIsInt) -> FNiagaraTypeDefinition
				{
					FString Inner = BaseAttr;
					if (Inner.StartsWith(TEXT("Initial."), ESearchCase::IgnoreCase))
						Inner = Inner.Mid(8);
					if (Inner.Equals(TEXT("Position"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetPositionDef();
					if (Inner.Equals(TEXT("Color"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetColorDef();
					if (Inner.Equals(TEXT("MeshOrientation"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetQuatDef();
					if (Inner.Equals(TEXT("DynamicMaterialParameter"), ESearchCase::IgnoreCase) ||
						Inner.Equals(TEXT("DynamicMaterialParameter1"), ESearchCase::IgnoreCase) ||
						Inner.Equals(TEXT("DynamicMaterialParameter2"), ESearchCase::IgnoreCase) ||
						Inner.Equals(TEXT("DynamicMaterialParameter3"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetVec4Def();
					if (Inner.Equals(TEXT("Velocity"), ESearchCase::IgnoreCase) || Inner.Equals(TEXT("Scale"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetVec3Def();
					if (Inner.Equals(TEXT("SpriteSize"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetVec2Def();
					if (Inner.Equals(TEXT("ID"), ESearchCase::IgnoreCase) || Inner.Equals(TEXT("RibbonID"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetIDDef();
					if (Inner.Equals(TEXT("UniqueID"), ESearchCase::IgnoreCase) || Inner.Equals(TEXT("MeshIndex"), ESearchCase::IgnoreCase)) return FNiagaraTypeDefinition::GetIntDef();
					if (Inner.Equals(TEXT("Age"), ESearchCase::IgnoreCase) || Inner.Equals(TEXT("Lifetime"), ESearchCase::IgnoreCase) ||
						Inner.Equals(TEXT("NormalizedAge"), ESearchCase::IgnoreCase) || Inner.Equals(TEXT("Mass"), ESearchCase::IgnoreCase) ||
						Inner.Equals(TEXT("MaterialRandom"), ESearchCase::IgnoreCase) || Inner.Equals(TEXT("DistanceTraveled"), ESearchCase::IgnoreCase) ||
						Inner.Equals(TEXT("RibbonUVDistance"), ESearchCase::IgnoreCase) || Inner.Equals(TEXT("SpriteRotation"), ESearchCase::IgnoreCase) ||
						Inner.Equals(TEXT("RibbonWidth"), ESearchCase::IgnoreCase))
						return FNiagaraTypeDefinition::GetFloatDef();
					if (bIsInt) return bHasComp && MaxCompIdx >= 1 ? FNiagaraTypeDefinition::GetIDDef() : FNiagaraTypeDefinition::GetIntDef();
					if (!bHasComp) return FNiagaraTypeDefinition::GetFloatDef();
					if (MaxCompIdx <= 1) return FNiagaraTypeDefinition::GetVec2Def();
					if (MaxCompIdx == 2) return FNiagaraTypeDefinition::GetVec3Def();
					return FNiagaraTypeDefinition::GetVec4Def();
				};

				auto CompToIdx = [](const FString& Comp) -> int32
				{
					if (Comp == TEXT("x")) return 0;
					if (Comp == TEXT("y")) return 1;
					if (Comp == TEXT("z")) return 2;
					if (Comp == TEXT("w")) return 3;
					return 0;
				};

				auto CompAccessor = [](const FNiagaraTypeDefinition& TypeDef, const FString& Comp) -> FString
				{
					if (Comp.IsEmpty()) return FString();
					if (TypeDef == FNiagaraTypeDefinition::GetIDDef())
						return Comp == TEXT("y") ? TEXT(".AcquireTag") : TEXT(".Index");
					return TEXT(".") + Comp;
				};

				auto ShouldSkipAttr = [](const FString& BaseAttr, bool bIsWrite) -> bool
				{
					if (BaseAttr.StartsWith(TEXT("Presolve."), ESearchCase::IgnoreCase) || BaseAttr.StartsWith(TEXT("Previous."), ESearchCase::IgnoreCase))
						return true;
					if (bIsWrite && (BaseAttr.Equals(TEXT("UniqueID"), ESearchCase::IgnoreCase) || BaseAttr.Equals(TEXT("ID"), ESearchCase::IgnoreCase)))
						return true;
					if (BaseAttr.Len() >= 2 && (BaseAttr[0] == TEXT('f') || BaseAttr[0] == TEXT('i')) && BaseAttr.Mid(1).IsNumeric())
						return true;
					return false;
				};

				auto MakeSafeIdent = [](const FString& Prefix, const FString& BaseAttr) -> FName
				{
					FString Safe = BaseAttr;
					Safe.ReplaceInline(TEXT("."), TEXT("_"));
					Safe.ReplaceInline(TEXT(" "), TEXT("_"));
					return FName(*(Prefix + Safe));
				};

				struct FAttrGroup
				{
					FString BaseAttr;
					FNiagaraTypeDefinition TypeDef;
					bool bHasComp = false;
					int32 MaxCompIdx = 0;
					bool bIsInt = false;
					TArray<FVmHlslPin> Pins;
				};

				auto BuildGroups = [&](const TArray<FVmHlslPin>& Pins, bool bIsWrite, TMap<FString, FAttrGroup>& OutGroups, TArray<FString>& OutOrder)
				{
					for (const FVmHlslPin& P : Pins)
					{
						FString Base, Comp;
						SplitAttrComp(P.AttrName, Base, Comp);
						if (ShouldSkipAttr(Base, bIsWrite)) continue;
						const bool bIsInt = P.NiagaraType.Equals(TEXT("int"), ESearchCase::IgnoreCase);
						FAttrGroup* G = OutGroups.Find(Base);
						if (!G)
						{
							G = &OutGroups.Add(Base);
							G->BaseAttr = Base;
							G->bIsInt = bIsInt;
							OutOrder.Add(Base);
						}
						if (!Comp.IsEmpty())
						{
							G->bHasComp = true;
							G->MaxCompIdx = FMath::Max(G->MaxCompIdx, CompToIdx(Comp));
						}
						G->Pins.Add(P);
					}
					for (auto& Pair : OutGroups)
						Pair.Value.TypeDef = ResolveVarType(Pair.Value.BaseAttr, Pair.Value.MaxCompIdx, Pair.Value.bHasComp, Pair.Value.bIsInt);
				};

				TMap<FString, FAttrGroup> InGroups, OutGroups;
				TArray<FString> InOrder, OutOrder;
				BuildGroups(S.Inputs, false, InGroups, InOrder);
				BuildGroups(S.Outputs, true, OutGroups, OutOrder);
				if (OutOrder.Num() == 0) return false;
				// Unify type width for any attribute present in both InGroups and OutGroups (prevents vec2->vec4 / vec3->vec4 HLSL errors).
				for (const FString& Key : OutOrder)
				{
					FAttrGroup& OG = OutGroups[Key];
					if (FAttrGroup* IG = InGroups.Find(Key))
					{
						const int32 MaxC = FMath::Max(IG->MaxCompIdx, OG.MaxCompIdx);
						const bool bComp = IG->bHasComp || OG.bHasComp;
						const bool bInt = IG->bIsInt || OG.bIsInt;
						const FNiagaraTypeDefinition Unified = ResolveVarType(OG.BaseAttr, MaxC, bComp, bInt);
						IG->MaxCompIdx = MaxC; IG->bHasComp = bComp; IG->bIsInt = bInt; IG->TypeDef = Unified;
						OG.MaxCompIdx = MaxC; OG.bHasComp = bComp; OG.bIsInt = bInt; OG.TypeDef = Unified;
					}
				}
				if (InGroups.Contains(TEXT("ID")))
					EmitterData->bRequiresPersistentIDs = true;

				// Ensure partially written vectors/colors/quats are also read so untouched lanes are preserved.
				for (const FString& Key : OutOrder)
				{
					const FAttrGroup& OG = OutGroups[Key];
					int32 ExpectedCount = 1;
					if (OG.TypeDef == FNiagaraTypeDefinition::GetVec2Def() || OG.TypeDef == FNiagaraTypeDefinition::GetIDDef()) ExpectedCount = 2;
					else if (OG.TypeDef == FNiagaraTypeDefinition::GetVec3Def() || OG.TypeDef == FNiagaraTypeDefinition::GetPositionDef()) ExpectedCount = 3;
					else if (OG.TypeDef == FNiagaraTypeDefinition::GetVec4Def() || OG.TypeDef == FNiagaraTypeDefinition::GetColorDef() || OG.TypeDef == FNiagaraTypeDefinition::GetQuatDef()) ExpectedCount = 4;
					if (OG.Pins.Num() < ExpectedCount && !InGroups.Contains(Key))
					{
						FAttrGroup ReadG;
						ReadG.BaseAttr = OG.BaseAttr;
						ReadG.TypeDef = OG.TypeDef;
						ReadG.bHasComp = OG.bHasComp;
						ReadG.MaxCompIdx = OG.MaxCompIdx;
						ReadG.bIsInt = OG.bIsInt;
						InGroups.Add(Key, MoveTemp(ReadG));
						InOrder.Add(Key);
					}
				}

				FString BodyHlsl = S.Hlsl;
				const bool bUsesExecIndex = BodyHlsl.Contains(TEXT("ExecIndex()"));
				if (bUsesExecIndex)
					BodyHlsl.ReplaceInline(TEXT("ExecIndex()"), TEXT("VM_ExecIndex"), ESearchCase::CaseSensitive);

				// Build wrapped HLSL function body matching ProcessCustomHlsl's In_/Out_ renaming rules.
				FString Wrapped;
				Wrapped += TEXT("float In_DeltaTime = VM_DeltaTime;\n");
				Wrapped += TEXT("float In_Time = VM_Time;\n");
				Wrapped += TEXT("int in_uid = VM_UID;\n");

				for (const FVmHlslPin& P : S.Inputs)
					Wrapped += FString::Printf(TEXT("%s %s = %s;\n"), P.NiagaraType.Equals(TEXT("int"), ESearchCase::IgnoreCase) ? TEXT("int") : TEXT("float"), *P.Name, P.NiagaraType.Equals(TEXT("int"), ESearchCase::IgnoreCase) ? TEXT("0") : TEXT("0.0f"));
				for (const FVmHlslPin& P : S.Outputs)
					Wrapped += FString::Printf(TEXT("%s %s = %s;\n"), P.NiagaraType.Equals(TEXT("int"), ESearchCase::IgnoreCase) ? TEXT("int") : TEXT("float"), *P.Name, P.NiagaraType.Equals(TEXT("int"), ESearchCase::IgnoreCase) ? TEXT("0") : TEXT("0.0f"));

				for (const FString& Key : InOrder)
				{
					const FAttrGroup& G = InGroups[Key];
					const FString PinStr = MakeSafeIdent(TEXT("VM_In_"), G.BaseAttr).ToString();
					for (const FVmHlslPin& P : G.Pins)
					{
						FString Base, Comp;
						SplitAttrComp(P.AttrName, Base, Comp);
						if (bAfterParticleState && G.BaseAttr.Equals(TEXT("Age"), ESearchCase::IgnoreCase) && Comp.IsEmpty())
							Wrapped += FString::Printf(TEXT("%s = max(0.0f, %s - VM_DeltaTime);\n"), *P.Name, *PinStr);
						else if (G.TypeDef == FNiagaraTypeDefinition::GetIDDef())
						{
							const FString Acc = CompAccessor(G.TypeDef, Comp.IsEmpty() ? FString(TEXT("x")) : Comp);
							if (P.NiagaraType.Equals(TEXT("int"), ESearchCase::IgnoreCase))
								Wrapped += FString::Printf(TEXT("%s = %s%s;\n"), *P.Name, *PinStr, *Acc);
							else
								Wrapped += FString::Printf(TEXT("%s = asfloat(%s%s);\n"), *P.Name, *PinStr, *Acc);
						}
						else
							Wrapped += FString::Printf(TEXT("%s = %s%s;\n"), *P.Name, *PinStr, *CompAccessor(G.TypeDef, Comp));
					}
				}

				Wrapped += BodyHlsl;
				Wrapped += TEXT("\n");

				for (const FString& Key : OutOrder)
				{
					const FAttrGroup& G = OutGroups[Key];
					const FString OutPinStr = MakeSafeIdent(TEXT("VM_Out_"), G.BaseAttr).ToString();
					if (InGroups.Contains(Key))
						Wrapped += FString::Printf(TEXT("%s = %s;\n"), *OutPinStr, *MakeSafeIdent(TEXT("VM_In_"), G.BaseAttr).ToString());
					else if (G.TypeDef == FNiagaraTypeDefinition::GetVec2Def())
						Wrapped += FString::Printf(TEXT("%s = float2(0.0f, 0.0f);\n"), *OutPinStr);
					else if (G.TypeDef == FNiagaraTypeDefinition::GetVec3Def() || G.TypeDef == FNiagaraTypeDefinition::GetPositionDef())
						Wrapped += FString::Printf(TEXT("%s = float3(0.0f, 0.0f, 0.0f);\n"), *OutPinStr);
					else if (G.TypeDef == FNiagaraTypeDefinition::GetVec4Def() || G.TypeDef == FNiagaraTypeDefinition::GetColorDef() || G.TypeDef == FNiagaraTypeDefinition::GetQuatDef())
						Wrapped += FString::Printf(TEXT("%s = float4(0.0f, 0.0f, 0.0f, 1.0f);\n"), *OutPinStr);
					else if (G.TypeDef == FNiagaraTypeDefinition::GetIntDef())
						Wrapped += FString::Printf(TEXT("%s = 0;\n"), *OutPinStr);
					else if (G.TypeDef == FNiagaraTypeDefinition::GetIDDef())
						Wrapped += FString::Printf(TEXT("%s.Index = 0; %s.AcquireTag = 0;\n"), *OutPinStr, *OutPinStr);
					else
						Wrapped += FString::Printf(TEXT("%s = 0.0f;\n"), *OutPinStr);

					for (const FVmHlslPin& P : G.Pins)
					{
						FString Base, Comp;
						SplitAttrComp(P.AttrName, Base, Comp);
						if (G.TypeDef == FNiagaraTypeDefinition::GetIDDef())
						{
							const FString Acc = CompAccessor(G.TypeDef, Comp.IsEmpty() ? FString(TEXT("x")) : Comp);
							if (P.NiagaraType.Equals(TEXT("int"), ESearchCase::IgnoreCase))
								Wrapped += FString::Printf(TEXT("%s%s = %s;\n"), *OutPinStr, *Acc, *P.Name);
							else
								Wrapped += FString::Printf(TEXT("%s%s = asint(%s);\n"), *OutPinStr, *Acc, *P.Name);
						}
						else
							Wrapped += FString::Printf(TEXT("%s%s = %s;\n"), *OutPinStr, *CompAccessor(G.TypeDef, Comp), *P.Name);
					}
				}

				TArray<FNiagaraVariable> OutVars;
				TArray<FString> Defaults;
				OutVars.Reserve(OutOrder.Num());
				Defaults.Reserve(OutOrder.Num());
				for (const FString& Key : OutOrder)
				{
					const FAttrGroup& G = OutGroups[Key];
					OutVars.Add(FNiagaraVariable(G.TypeDef, FName(*(TEXT("Particles.") + G.BaseAttr))));
					Defaults.Add(FString());
				}

				UNiagaraNodeAssignment* Assign = FNiagaraStackGraphUtilities::AddParameterModuleToStack(OutVars, *StageOut, INDEX_NONE, Defaults);
				if (!Assign) return false;
				UNiagaraGraph* FuncGraph = Assign->GetCalledGraph();
				if (!FuncGraph) return false;

				UNiagaraNode* GetNode = nullptr;
				UNiagaraNode* SetNode = nullptr;
				for (UEdGraphNode* N : FuncGraph->Nodes)
				{
					if (!N) continue;
					const FString ClsName = N->GetClass()->GetName();
					if (!GetNode && ClsName == TEXT("NiagaraNodeParameterMapGet")) GetNode = Cast<UNiagaraNode>(N);
					else if (!SetNode && ClsName == TEXT("NiagaraNodeParameterMapSet")) SetNode = Cast<UNiagaraNode>(N);
				}
				FStrProperty* CustomHlslProp = FindFProperty<FStrProperty>(UNiagaraNodeCustomHlsl::StaticClass(), TEXT("CustomHlsl"));
				if (!GetNode || !SetNode || !CustomHlslProp) return false;

				FGraphNodeCreator<UNiagaraNodeCustomHlsl> Creator(*FuncGraph);
				UNiagaraNodeCustomHlsl* CustomNode = Creator.CreateNode();
				Creator.Finalize();
				if (!CustomNode) return false;

				CustomNode->ScriptUsage = ENiagaraScriptUsage::Function;
				CustomNode->Signature.Name = FName(*(TEXT("UExVmHlsl_") + S.Stage));
				CustomNode->Signature.Inputs.Empty();
				CustomNode->Signature.Outputs.Empty();
				CustomNode->Signature.bSupportsCPU = true;
				CustomNode->Signature.bSupportsGPU = true;
				CustomNode->Signature.bRequiresContext = false;
				CustomNode->Signature.bMemberFunction = false;
				CustomHlslProp->SetPropertyValue_InContainer(CustomNode, Wrapped);

				// Remove default Add pins allocated by AllocateDefaultPins() so typed pins occupy indices 0..N-1 matching Signature.Inputs/Outputs.
				TArray<UEdGraphPin*> InitialPins = CustomNode->Pins;
				for (UEdGraphPin* OldPin : InitialPins)
				{
					CustomNode->RemovePin(OldPin);
				}

				const UEdGraphSchema_Niagara* Schema = GetDefault<UEdGraphSchema_Niagara>();

				auto IsDynamicAddPin = [](const UEdGraphPin* P) -> bool
				{
					return P && P->PinType.PinCategory == UEdGraphSchema_Niagara::PinCategoryMisc && P->PinType.PinSubCategory == FName(TEXT("DynamicAddPin"));
				};

				auto ConnectGetInput = [&](const FNiagaraVariable& ParamVar, const FName& PinName) -> bool
				{
					UEdGraphPin* InPin = CustomNode->CreatePin(EGPD_Input, Schema->TypeDefinitionToPinType(ParamVar.GetType()), PinName);
					if (!InPin) return false;
					if (!InPin->PersistentGuid.IsValid()) InPin->PersistentGuid = FGuid::NewGuid();
					CustomNode->Signature.Inputs.Add(FNiagaraVariable(ParamVar.GetType(), PinName));

					UEdGraphPin* ExistingOut = nullptr;
					for (UEdGraphPin* P : GetNode->Pins)
					{
						if (P && P->Direction == EGPD_Output && !IsDynamicAddPin(P) && P->PinName == ParamVar.GetName())
						{
							ExistingOut = P;
							break;
						}
					}
					if (ExistingOut)
					{
						ExistingOut->MakeLinkTo(InPin);
						return true;
					}

					UEdGraphPin* AddPin = nullptr;
					for (UEdGraphPin* P : GetNode->Pins)
					{
						if (P && P->Direction == EGPD_Output && IsDynamicAddPin(P))
						{
							AddPin = P;
							break;
						}
					}
					if (!AddPin) return false;
					AddPin->MakeLinkTo(InPin);
					GetNode->PinConnectionListChanged(AddPin);
					AddPin->PinName = ParamVar.GetName();
					AddPin->PinFriendlyName = FText::FromName(ParamVar.GetName());
					return true;
				};

				if (!ConnectGetInput(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), FName(TEXT("Engine.DeltaTime"))), FName(TEXT("VM_DeltaTime")))) return false;
				if (!ConnectGetInput(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), FName(TEXT("Engine.Time"))), FName(TEXT("VM_Time")))) return false;
				if (!ConnectGetInput(FNiagaraVariable(FNiagaraTypeDefinition::GetIntDef(), FName(TEXT("Particles.UniqueID"))), FName(TEXT("VM_UID")))) return false;
				if (bUsesExecIndex && !ConnectGetInput(FNiagaraVariable(FNiagaraTypeDefinition::GetIntDef(), FName(TEXT("Engine.ExecIndex"))), FName(TEXT("VM_ExecIndex")))) return false;
				// Wire live Engine.* constants referenced by NiagaraVmHlslLifter (instead of frozen Identity/0 templates).
				if (BodyHlsl.Contains(TEXT("VM_SystemAge")) && !ConnectGetInput(SYS_PARAM_ENGINE_SYSTEM_AGE, FName(TEXT("VM_SystemAge")))) return false;
				if (BodyHlsl.Contains(TEXT("VM_EmitterAge")) && !ConnectGetInput(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), FName(TEXT("Emitter.Age"))), FName(TEXT("VM_EmitterAge")))) return false;
				if (BodyHlsl.Contains(TEXT("VM_EmitterNumParticles")) && !ConnectGetInput(SYS_PARAM_ENGINE_EMITTER_NUM_PARTICLES, FName(TEXT("VM_EmitterNumParticles")))) return false;
				if (BodyHlsl.Contains(TEXT("VM_EmitterTotalSpawned")) && !ConnectGetInput(SYS_PARAM_ENGINE_EMITTER_TOTAL_SPAWNED_PARTICLES, FName(TEXT("VM_EmitterTotalSpawned")))) return false;
				if (BodyHlsl.Contains(TEXT("VM_EmitterSpawnScale")) && !ConnectGetInput(SYS_PARAM_ENGINE_EMITTER_SPAWN_COUNT_SCALE, FName(TEXT("VM_EmitterSpawnScale")))) return false;
				if (BodyHlsl.Contains(TEXT("VM_EmitterSeed")) && !ConnectGetInput(SYS_PARAM_ENGINE_EMITTER_INSTANCE_SEED, FName(TEXT("VM_EmitterSeed")))) return false;
				if (BodyHlsl.Contains(TEXT("VM_OwnerL2W")) && !ConnectGetInput(SYS_PARAM_ENGINE_LOCAL_TO_WORLD, FName(TEXT("VM_OwnerL2W")))) return false;
				if (BodyHlsl.Contains(TEXT("VM_OwnerW2L")) && !ConnectGetInput(SYS_PARAM_ENGINE_WORLD_TO_LOCAL, FName(TEXT("VM_OwnerW2L")))) return false;
				if (BodyHlsl.Contains(TEXT("VM_OwnerRot")) && !ConnectGetInput(SYS_PARAM_ENGINE_ROTATION, FName(TEXT("VM_OwnerRot")))) return false;
				if (BodyHlsl.Contains(TEXT("VM_OwnerPos")) && !ConnectGetInput(SYS_PARAM_ENGINE_POSITION, FName(TEXT("VM_OwnerPos")))) return false;
				if (BodyHlsl.Contains(TEXT("VM_OwnerXAxis")) && !ConnectGetInput(SYS_PARAM_ENGINE_X_AXIS, FName(TEXT("VM_OwnerXAxis")))) return false;
				if (BodyHlsl.Contains(TEXT("VM_OwnerYAxis")) && !ConnectGetInput(SYS_PARAM_ENGINE_Y_AXIS, FName(TEXT("VM_OwnerYAxis")))) return false;
				if (BodyHlsl.Contains(TEXT("VM_OwnerZAxis")) && !ConnectGetInput(SYS_PARAM_ENGINE_Z_AXIS, FName(TEXT("VM_OwnerZAxis")))) return false;
				if (BodyHlsl.Contains(TEXT("VM_OwnerScale")) && !ConnectGetInput(SYS_PARAM_ENGINE_SCALE, FName(TEXT("VM_OwnerScale")))) return false;

				for (const FVmHlslUserInput& U : S.UserInputs)
				{
					const FNiagaraTypeDefinition UType = ResolveUserParamType(U.NiagaraType);
					if (!UType.IsValid()) continue;
					const FNiagaraVariable UserVar(UType, FName(*U.Name));
					if (!ConnectGetInput(UserVar, FName(*U.PinName)))
						return false;
				}

				for (const FString& Key : InOrder)
				{
					const FAttrGroup& G = InGroups[Key];
					const FNiagaraVariable ParamVar(G.TypeDef, FName(*(TEXT("Particles.") + G.BaseAttr)));
					if (!ConnectGetInput(ParamVar, MakeSafeIdent(TEXT("VM_In_"), G.BaseAttr)))
						return false;
				}

				for (int32 i = 0; i < OutOrder.Num(); ++i)
				{
					const FAttrGroup& G = OutGroups[OutOrder[i]];
					const FName OutPinName = MakeSafeIdent(TEXT("VM_Out_"), G.BaseAttr);
					UEdGraphPin* OutPin = CustomNode->CreatePin(EGPD_Output, Schema->TypeDefinitionToPinType(G.TypeDef), OutPinName);
					if (!OutPin) return false;
					if (!OutPin->PersistentGuid.IsValid()) OutPin->PersistentGuid = FGuid::NewGuid();
					CustomNode->Signature.Outputs.Add(FNiagaraVariable(G.TypeDef, OutPinName));

					UEdGraphPin* SetPin = nullptr;
					const FName TargetName = OutVars[i].GetName();
					for (UEdGraphPin* P : SetNode->Pins)
					{
						if (P && P->Direction == EGPD_Input && P->PinName == TargetName)
						{
							SetPin = P;
							break;
						}
					}
					if (!SetPin) return false;
					SetPin->BreakAllPinLinks();
					OutPin->MakeLinkTo(SetPin);
				}

				// Re-append DynamicAddPin entries at the end so editor UI and index checks both match Signature.Inputs/Outputs.
				const FEdGraphPinType AddPinType(UEdGraphSchema_Niagara::PinCategoryMisc, FName(TEXT("DynamicAddPin")), nullptr, EPinContainerType::None, false, FEdGraphTerminalType());
				CustomNode->CreatePin(EGPD_Input, AddPinType, FName(TEXT("Add")));
				CustomNode->CreatePin(EGPD_Output, AddPinType, FName(TEXT("Add")));

				FuncGraph->NotifyGraphChanged();
				Assign->MarkNodeRequiresSynchronization(TEXT("UExplorerVmHlsl"), true);
				UE_LOG(LogUExplorerImporter, Display, TEXT("  [VmHlslStage] %s: inSig=%d outSig=%d customPins=%d getPins=%d setPins=%d"),
					*S.Stage, CustomNode->Signature.Inputs.Num(), CustomNode->Signature.Outputs.Num(), CustomNode->Pins.Num(), GetNode->Pins.Num(), SetNode->Pins.Num());
				return true;
			};

			auto TryApplyVmHlslEmitter = [&](FVersionedNiagaraEmitterData* EmitterData, const FString& UniqueName, const FVmHlslEmitter& Vm) -> bool
			{
				if (!bUseVmHlslMode || !EmitterData) return false;
				if (!Vm.Spawn.bValid && !Vm.Update.bValid)
				{
					UE_LOG(LogUExplorerImporter, Log, TEXT("[UExplorerBridge] VmHlsl '%s' skipped (%s) -> baked fallback"), *UniqueName, *Vm.SkipReason);
					return false;
				}
				const bool bNeedSpawn = Vm.Spawn.bValid;
				const bool bNeedUpdate = Vm.Update.bValid;
				const bool bSpawnOk = !bNeedSpawn || ApplyVmHlslStage(EmitterData, ENiagaraScriptUsage::ParticleSpawnScript, Vm.Spawn, false);
				const bool bUpdateOk = !bNeedUpdate || ApplyVmHlslStage(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, Vm.Update, true);
				UE_LOG(LogUExplorerImporter, Display, TEXT("[UExplorerBridge] VmHlsl '%s': spawn=%d(%d) upd=%d(%d) skip='%s'"),
					*UniqueName, bNeedSpawn ? 1 : 0, bSpawnOk ? 1 : 0, bNeedUpdate ? 1 : 0, bUpdateOk ? 1 : 0, *Vm.SkipReason);
				return bSpawnOk && bUpdateOk;
			};

			auto ApplyBakedDynParams = [&](FVersionedNiagaraEmitterData* EmitterData, const FString& UniqueName, const FBakedMotion& B, UMaterialInterface* Mat)
			{
				if (!EmitterData || !B.bValid || B.DynParamVals.Num() == 0 || !MaterialHasDynamicParameter(Mat)) return;
				TArray<FFloatCurveKey> Ch[4];
				bool bWrite[4] = { false, false, false, false };
				for (int32 k = 0; k < B.DynParamVals.Num(); ++k)
				{
					const float T = B.DynParamAges[k];
					const FVector4f& V = B.DynParamVals[k];
					const float Comp[4] = { V.X, V.Y, V.Z, V.W };
					for (int32 c = 0; c < 4; ++c)
					{
						FFloatCurveKey Key; Key.Time = T; Key.Value = Comp[c];
						Ch[c].Add(Key);
						if (!FMath::IsNearlyEqual(Comp[c], 1.0f, 0.01f)) bWrite[c] = true;
					}
				}
				if (!bWrite[0] && !bWrite[1] && !bWrite[2] && !bWrite[3]) return;
				if (UNiagaraNodeFunctionCall* DynMatMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Material/DynamicMaterialParameters.DynamicMaterialParameters")))
				{
					SetStaticSwitchEnum(DynMatMod, TEXT("Write Parameter Index 0"), TEXT("NewEnumerator1"));
					const TCHAR* WriteFlags[4] = { TEXT("Index0Float0Write"), TEXT("Index0Float1Write"), TEXT("Index0Float2Write"), TEXT("Index0Float3Write") };
					const TCHAR* ParamNames[4] = { TEXT("Index 0 Param 1"), TEXT("Index 0 Param 2"), TEXT("Index 0 Param 3"), TEXT("Index 0 Param 4") };
					for (int32 c = 0; c < 4; ++c)
					{
						if (!bWrite[c]) continue;
						SetRapidBool(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, DynMatMod, WriteFlags[c], true);
						SetFloatCurveInput(DynMatMod, ParamNames[c], Ch[c]);
					}
				}
			};

			TSet<UMaterial*> ModifiedSpriteMats;
			TSet<UMaterial*> ModifiedMeshMats;
			for (const FImportedSpriteEmitter& SpriteInfo : ImportedSprites)
			{
				FGuid HandleId = FNiagaraEditorUtilities::AddEmitterToSystem(*System, *TemplateEmitter, TemplateVersion);
				for (int32 i = 0; i < System->GetNumEmitters(); ++i)
				{
					FNiagaraEmitterHandle& Handle = System->GetEmitterHandle(i);
					if (Handle.GetId() != HandleId) continue;
					if (!SpriteInfo.Name.IsEmpty())
						Handle.SetName(FName(*SpriteInfo.Name), *System);
					Handle.SetIsEnabled(SpriteInfo.bEnabled, *System, false);
					const FString UniqueName = Handle.GetUniqueInstanceName();
					if (FVersionedNiagaraEmitterData* EmitterData = Handle.GetEmitterData())
					{
						EmitterData->bLocalSpace = SpriteInfo.bLocalSpace;

						if (UNiagaraNodeFunctionCall* StateMod = FindExistingModule(EmitterData, TEXT("EmitterState")))
						{
							SetStaticSwitchEnum(StateMod, TEXT("Life Cycle Mode"), TEXT("Self"));
							SetStaticSwitchEnum(StateMod, TEXT("Loop Behavior"), TEXT("Infinite"));
							if (SpriteInfo.Baked.bValid && SpriteInfo.Baked.bIsBurst && SpriteInfo.Baked.BurstCount > 0)
								SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::EmitterUpdateScript, StateMod, TEXT("Loop Duration"), SpriteInfo.Baked.LoopDuration);
						}

						if (SpriteInfo.Baked.bValid && SpriteInfo.Baked.bIsBurst && SpriteInfo.Baked.BurstCount > 0)
						{
							if (UNiagaraNodeFunctionCall* BurstMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::EmitterUpdateScript, TEXT("/Niagara/Modules/Emitter/SpawnBurst_Instantaneous.SpawnBurst_Instantaneous")))
							{
								SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::EmitterUpdateScript, BurstMod, TEXT("Spawn Time"), 0.0f);
								SetPinDefaultFromVar(BurstMod, TEXT("Spawn Count"), FNiagaraTypeDefinition::GetIntDef(), [&](){ FNiagaraVariable V(FNiagaraTypeDefinition::GetIntDef(), NAME_None); V.SetValue<int32>(SpriteInfo.Baked.BurstCount); return V; }());
								if (UNiagaraScript* Script = EmitterData->GetScript(ENiagaraScriptUsage::EmitterUpdateScript, FGuid()))
								{
									const FName Aliased(*FString::Printf(TEXT("%s.Spawn Count"), *BurstMod->GetFunctionName()));
									FNiagaraVariable Var = MakeRapidVar(UniqueName, ENiagaraScriptUsage::EmitterUpdateScript, Aliased, FNiagaraTypeDefinition::GetIntDef());
									Script->RapidIterationParameters.SetParameterValue(SpriteInfo.Baked.BurstCount, Var, true);
								}
							}
						}
						else
						{
							if (UNiagaraNodeFunctionCall* SpawnMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::EmitterUpdateScript, TEXT("/Niagara/Modules/Emitter/SpawnRate.SpawnRate")))
								SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::EmitterUpdateScript, SpawnMod, TEXT("SpawnRate"), SpriteInfo.Baked.bValid ? SpriteInfo.Baked.SpawnRate : SpriteInfo.SpawnRate);
						}

						UNiagaraNodeFunctionCall* InitMod = FindExistingModule(EmitterData, TEXT("InitializeParticle"));
						if (!InitMod)
							InitMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("/Niagara/Modules/Spawn/Initialization/V2/InitializeParticle.InitializeParticle"));
						if (InitMod)
						{
							SetStaticSwitchEnum(InitMod, TEXT("Lifetime Mode"), TEXT("Direct"));
							SetStaticSwitchEnum(InitMod, TEXT("Color Mode"), TEXT("Direct"));
							SetStaticSwitchEnum(InitMod, TEXT("Sprite Size Mode"), TEXT("Non"));
							SetStaticSwitchEnum(InitMod, TEXT("Sprite Rotation Mode"), TEXT("Direct Angle"));
							SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, InitMod, TEXT("Lifetime"), SpriteInfo.Baked.bValid ? SpriteInfo.Baked.Lifetime : SpriteInfo.Lifetime);
							const FVector2f InitSprSz = (SpriteInfo.Baked.bValid && SpriteInfo.Baked.InitialSize.X > 1e-4f && SpriteInfo.Baked.InitialSize.Y > 1e-4f)
								? FVector2f(SpriteInfo.Baked.InitialSize.X, SpriteInfo.Baked.InitialSize.Y)
								: SpriteInfo.SpriteSize;
							SetRapidVec2(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, InitMod, TEXT("Sprite Size"), InitSprSz);
							SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, InitMod, TEXT("Sprite Rotation Angle"), SpriteInfo.SpriteRotation);
							SetRapidColor(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, InitMod, TEXT("Color"), SpriteInfo.Color);
						}

						const bool bSpriteVmHlsl = TryApplyVmHlslEmitter(EmitterData, UniqueName, SpriteInfo.VmHlsl);
						const bool bSpriteBaked = bSpriteVmHlsl || ApplyBakedMotion(EmitterData, UniqueName, SpriteInfo.Baked, false);
						if (!bSpriteBaked)
						{
							if (SpriteInfo.SpawnRadius > 1.0f)
							{
								if (UNiagaraNodeFunctionCall* ShapeMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("/Niagara/Modules/Spawn/Location/V2/ShapeLocation.ShapeLocation")))
								{
									if (SpriteInfo.VerticalLineLength > 1.0f)
									{
										SetStaticSwitchEnum(ShapeMod, TEXT("Shape Primitive"), TEXT("Cylinder"));
										SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, ShapeMod, TEXT("Cylinder Radius"), SpriteInfo.SpawnRadius);
										SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, ShapeMod, TEXT("Cylinder Height"), SpriteInfo.VerticalLineLength);
										if (SpriteInfo.LatheProfileCurve.Num() >= 2)
										{
											SetFloatCurveInput(ShapeMod, TEXT("Lathe Profile"), SpriteInfo.LatheProfileCurve);
										}
										if (SpriteInfo.InnerRadius > 1.0f)
										{
											SetStaticSwitchBool(ShapeMod, TEXT("Surface Only"), true);
											SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, ShapeMod, TEXT("Surface Only Band Thickness"), FMath::Max(10.0f, SpriteInfo.SpawnRadius - SpriteInfo.InnerRadius));
										}
									}
									else
									{
										SetStaticSwitchEnum(ShapeMod, TEXT("Shape Primitive"), TEXT("Sphere"));
										SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, ShapeMod, TEXT("Sphere Radius"), SpriteInfo.SpawnRadius);
										if (SpriteInfo.InnerRadius > 1.0f)
										{
											SetStaticSwitchBool(ShapeMod, TEXT("Surface Only"), true);
											SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, ShapeMod, TEXT("Surface Only Band Thickness"), FMath::Max(10.0f, SpriteInfo.SpawnRadius - SpriteInfo.InnerRadius));
										}
									}
									const FVector3f ShapeOff = !SpriteInfo.OriginOffset.IsNearlyZero() ? SpriteInfo.OriginOffset : SpriteInfo.BoxCenter;
									if (!ShapeOff.IsNearlyZero())
									{
										SetStaticSwitchEnum(ShapeMod, TEXT("Offset"), TEXT("Default"));
										SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, ShapeMod, TEXT("Offset"), ShapeOff);
									}
								}
							}
							else if (SpriteInfo.BoxSize.GetMax() > 1.0f)
							{
								if (UNiagaraNodeFunctionCall* ShapeMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("/Niagara/Modules/Spawn/Location/V2/ShapeLocation.ShapeLocation")))
								{
									SetStaticSwitchEnum(ShapeMod, TEXT("Shape Primitive"), TEXT("Box"));
									SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, ShapeMod, TEXT("Box Size"), SpriteInfo.BoxSize);
									if (!SpriteInfo.BoxCenter.IsNearlyZero())
									{
										SetStaticSwitchEnum(ShapeMod, TEXT("Offset"), TEXT("Default"));
										SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, ShapeMod, TEXT("Offset"), SpriteInfo.BoxCenter);
									}
								}
							}

							const FVector3f EffVel = !FMath::IsNearlyZero(SpriteInfo.VelocitySpeed)
								? FVector3f(0.0f, 0.0f, SpriteInfo.VelocitySpeed)
								: SpriteInfo.VelAvg;
							const bool bHasEffectiveVel = EffVel.SizeSquared() > 1.0f;
							if (bHasEffectiveVel)
							{
								if (UNiagaraNodeFunctionCall* VelMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("/Niagara/Modules/Spawn/Velocity/AddVelocity.AddVelocity")))
									SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, VelMod, TEXT("Velocity"), EffVel);
							}
							if (!FMath::IsNearlyZero(SpriteInfo.GravityZ))
							{
								if (UNiagaraNodeFunctionCall* GravMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Forces/GravityForce.GravityForce")))
									SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, GravMod, TEXT("Gravity"), FVector3f(0.0f, 0.0f, SpriteInfo.GravityZ));
							}
							if (SpriteInfo.TurbulenceStrength > 0.01f)
							{
								if (UNiagaraNodeFunctionCall* CurlMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Forces/V2/CurlNoiseForce.CurlNoiseForce")))
									SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, CurlMod, TEXT("Noise Strength"), SpriteInfo.TurbulenceStrength * 100.0f);
							}
							const bool bHasVortex = FMath::Abs(SpriteInfo.VortexSpeed) > 10.0f;
							if (bHasVortex)
							{
								if (UNiagaraNodeFunctionCall* VortexMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Forces/VortexForce.VortexForce")))
								{
									SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, VortexMod, TEXT("Vortex Force Amount"), SpriteInfo.VortexSpeed * 2.0f);
									SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, VortexMod, TEXT("Vortex Axis"), FVector3f(0.0f, 0.0f, 1.0f));
									const FVector3f VOrig = !SpriteInfo.OriginOffset.IsNearlyZero() ? SpriteInfo.OriginOffset : SpriteInfo.BoxCenter;
									if (!VOrig.IsNearlyZero())
										SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, VortexMod, TEXT("Vortex Origin"), VOrig);
								}
								if (UNiagaraNodeFunctionCall* DragMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Forces/Drag.Drag")))
								{
									SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, DragMod, TEXT("Drag"), 0.8f);
								}
							}
							if (bHasEffectiveVel || !FMath::IsNearlyZero(SpriteInfo.GravityZ) || SpriteInfo.TurbulenceStrength > 0.01f || bHasVortex)
								AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Solvers/SolveForcesAndVelocity.SolveForcesAndVelocity"));

							if (SpriteInfo.ColorCurve.Num() > 0)
							{
								if (UNiagaraNodeFunctionCall* ColorMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Color/Color.Color")))
								{
									SetColorCurveInput(ColorMod, TEXT("Color"), SpriteInfo.ColorCurve);
									if (SpriteInfo.ScaleRgbCurve.Num() > 0)
										SetVectorCurveInput(ColorMod, TEXT("Scale Color"), SpriteInfo.ScaleRgbCurve);
									if (SpriteInfo.AlphaCurve.Num() > 0)
										SetFloatCurveInput(ColorMod, TEXT("Scale Alpha"), SpriteInfo.AlphaCurve);
								}
							}
							else if (SpriteInfo.AlphaCurve.Num() > 0 || SpriteInfo.ScaleRgbCurve.Num() > 0)
							{
								if (UNiagaraNodeFunctionCall* ScaleColorMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Color/ScaleColor.ScaleColor")))
								{
									SetStaticSwitchEnum(ScaleColorMod, TEXT("Scale Mode"), TEXT("RGB and Alpha Separately"));
									if (SpriteInfo.ScaleRgbCurve.Num() > 0)
										SetVectorCurveInput(ScaleColorMod, TEXT("Scale RGB"), SpriteInfo.ScaleRgbCurve);
									if (SpriteInfo.AlphaCurve.Num() > 0)
										SetFloatCurveInput(ScaleColorMod, TEXT("Scale Alpha"), SpriteInfo.AlphaCurve);
								}
							}
							if (SpriteInfo.ScaleCurve.Num() > 0)
							{
								if (UNiagaraNodeFunctionCall* ScaleSizeMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Size/ScaleSpriteSize.ScaleSpriteSize")))
								{
									SetStaticSwitchEnum(ScaleSizeMod, TEXT("Scale Sprite Size Mode"), TEXT("Uniform"));
									SetFloatCurveInput(ScaleSizeMod, TEXT("Uniform Scale Factor"), SpriteInfo.ScaleCurve);
								}
							}
						}
						if (!bSpriteVmHlsl && SpriteInfo.Baked.bValid && SpriteInfo.Baked.DynParamVals.Num() > 0)
						{
							ApplyBakedDynParams(EmitterData, UniqueName, SpriteInfo.Baked, SpriteInfo.Material);
						}
						else if (!bSpriteVmHlsl && MaterialHasDynamicParameter(SpriteInfo.Material) &&
							(SpriteInfo.DynamicParam1Curve.Num() > 0 || SpriteInfo.DynamicParam2Curve.Num() > 0 || !FMath::IsNearlyZero(SpriteInfo.DynamicParam3)))
						{
							if (UNiagaraNodeFunctionCall* DynMatMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Material/DynamicMaterialParameters.DynamicMaterialParameters")))
							{
								SetStaticSwitchEnum(DynMatMod, TEXT("Write Parameter Index 0"), TEXT("NewEnumerator1"));
								if (SpriteInfo.DynamicParam1Curve.Num() > 0)
								{
									SetRapidBool(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, DynMatMod, TEXT("Index0Float0Write"), true);
									SetFloatCurveInput(DynMatMod, TEXT("Index 0 Param 1"), SpriteInfo.DynamicParam1Curve);
								}
								if (SpriteInfo.DynamicParam2Curve.Num() > 0)
								{
									SetRapidBool(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, DynMatMod, TEXT("Index0Float1Write"), true);
									SetFloatCurveInput(DynMatMod, TEXT("Index 0 Param 2"), SpriteInfo.DynamicParam2Curve);
								}
								if (!FMath::IsNearlyZero(SpriteInfo.DynamicParam3))
								{
									SetRapidBool(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, DynMatMod, TEXT("Index0Float2Write"), true);
									SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, DynMatMod, TEXT("Index 0 Param 3"), SpriteInfo.DynamicParam3);
								}
							}
						}

						for (UNiagaraRendererProperties* Renderer : EmitterData->GetRenderers())
						{
							if (SpriteInfo.bIsRibbon)
							{
								Renderer->SetIsEnabled(false);
								continue;
							}
							if (UNiagaraSpriteRendererProperties* SpriteRenderer = Cast<UNiagaraSpriteRendererProperties>(Renderer))
							{
								if (SpriteInfo.Material)
								{
									if (UMaterial* BaseMat = SpriteInfo.Material->GetMaterial())
									{
										if (BaseMat->MaterialDomain != MD_Volume && !BaseMat->bUsedWithNiagaraSprites && !ModifiedSpriteMats.Contains(BaseMat))
										{
											BaseMat->bUsedWithNiagaraSprites = true;
											BaseMat->PostEditChange();
											ModifiedSpriteMats.Add(BaseMat);
										}
									}
									SpriteRenderer->Material = SpriteInfo.Material;
								}
								SpriteRenderer->ColorBinding.SetValue(FName("Particles.Color"), Handle.GetInstance(), ENiagaraRendererSourceDataMode::Particles);
								SpriteRenderer->DynamicMaterialBinding.SetValue(FName("Particles.DynamicMaterialParameter"), Handle.GetInstance(), ENiagaraRendererSourceDataMode::Particles);
								SpriteRenderer->SubImageSize = SpriteInfo.SubImageSize;
								SpriteRenderer->PivotInUVSpace = SpriteInfo.PivotInUVSpace;
								SpriteRenderer->bSubImageBlend = SpriteInfo.bSubImageBlend;
								SpriteRenderer->PostEditChange();
							}
						}
						if (SpriteInfo.bIsRibbon)
						{
							// Initialize Particle can compile out its ribbon inputs. Write the bound attribute explicitly.
							auto* Source = Cast<UNiagaraScriptSource>(EmitterData->GraphSource);
							auto* SpawnOut = Source && Source->NodeGraph ? Source->NodeGraph->FindEquivalentOutputNode(ENiagaraScriptUsage::ParticleSpawnScript, FGuid()) : nullptr;
							const FName WidthName(TEXT("Particles.RibbonWidth"));
							TArray<FNiagaraVariable> Vars{FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), WidthName)};
							TArray<FString> Defaults{FString::SanitizeFloat(SpriteInfo.RibbonWidth)};
							if (!SpawnOut || !FNiagaraStackGraphUtilities::AddParameterModuleToStack(Vars, *SpawnOut, INDEX_NONE, Defaults))
							{
								UE_LOG(LogUExplorerImporter, Warning, TEXT("[UExplorerBridge] Failed to add Particles.RibbonWidth for emitter '%s'"), *UniqueName);
								continue;
							}
							UNiagaraRibbonRendererProperties* RibbonRenderer = NewObject<UNiagaraRibbonRendererProperties>(Handle.GetInstance().Emitter, NAME_None, RF_Transactional);
							if (SpriteInfo.Material)
							{
								SpriteInfo.Material->CheckMaterialUsage(MATUSAGE_NiagaraRibbons);
								RibbonRenderer->Material = SpriteInfo.Material;
							}
							RibbonRenderer->ColorBinding.SetValue(FName(TEXT("Particles.Color")), Handle.GetInstance(), ENiagaraRendererSourceDataMode::Particles);
							RibbonRenderer->DynamicMaterialBinding.SetValue(FName(TEXT("Particles.DynamicMaterialParameter")), Handle.GetInstance(), ENiagaraRendererSourceDataMode::Particles);
							RibbonRenderer->RibbonWidthBinding.SetValue(WidthName, Handle.GetInstance(), ENiagaraRendererSourceDataMode::Particles);
							Handle.GetInstance().Emitter->AddRenderer(RibbonRenderer, Handle.GetInstance().Version);
						}

						// Attach LightRenderer if this emitter also drives a Niagara light (e.g. GlowLight)
						for (const FImportedLightEmitter& LightInfo : ImportedLights)
						{
							if (LightInfo.Name.Equals(SpriteInfo.Name, ESearchCase::IgnoreCase))
							{
								UNiagaraLightRendererProperties* LightRenderer = NewObject<UNiagaraLightRendererProperties>(Handle.GetInstance().Emitter);
								LightRenderer->RadiusScale = FMath::Max(1.0f, LightInfo.Radius / 100.0f);
								Handle.GetInstance().Emitter->AddRenderer(LightRenderer, Handle.GetInstance().Version);
								break;
							}
						}
					}
				}
			}

			for (const FImportedMeshEmitter& MeshInfo : ImportedMeshes)
			{
				FGuid HandleId = FNiagaraEditorUtilities::AddEmitterToSystem(*System, *TemplateEmitter, TemplateVersion);
				for (int32 i = 0; i < System->GetNumEmitters(); ++i)
				{
					FNiagaraEmitterHandle& Handle = System->GetEmitterHandle(i);
					if (Handle.GetId() != HandleId) continue;
					if (!MeshInfo.Name.IsEmpty())
						Handle.SetName(FName(*MeshInfo.Name), *System);
					Handle.SetIsEnabled(MeshInfo.bEnabled, *System, false);
					const FString UniqueName = Handle.GetUniqueInstanceName();
					if (FVersionedNiagaraEmitterData* EmitterData = Handle.GetEmitterData())
					{
						EmitterData->bLocalSpace = MeshInfo.bLocalSpace;

						if (UNiagaraNodeFunctionCall* StateMod = FindExistingModule(EmitterData, TEXT("EmitterState")))
						{
							SetStaticSwitchEnum(StateMod, TEXT("Life Cycle Mode"), TEXT("Self"));
							SetStaticSwitchEnum(StateMod, TEXT("Loop Behavior"), TEXT("Infinite"));
							if (MeshInfo.Baked.bValid && MeshInfo.Baked.bIsBurst && MeshInfo.Baked.BurstCount > 0)
								SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::EmitterUpdateScript, StateMod, TEXT("Loop Duration"), MeshInfo.Baked.LoopDuration);
						}

						if (MeshInfo.Baked.bValid && MeshInfo.Baked.bIsBurst && MeshInfo.Baked.BurstCount > 0)
						{
							if (UNiagaraNodeFunctionCall* BurstMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::EmitterUpdateScript, TEXT("/Niagara/Modules/Emitter/SpawnBurst_Instantaneous.SpawnBurst_Instantaneous")))
							{
								SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::EmitterUpdateScript, BurstMod, TEXT("Spawn Time"), 0.0f);
								SetPinDefaultFromVar(BurstMod, TEXT("Spawn Count"), FNiagaraTypeDefinition::GetIntDef(), [&](){ FNiagaraVariable V(FNiagaraTypeDefinition::GetIntDef(), NAME_None); V.SetValue<int32>(MeshInfo.Baked.BurstCount); return V; }());
								if (UNiagaraScript* Script = EmitterData->GetScript(ENiagaraScriptUsage::EmitterUpdateScript, FGuid()))
								{
									const FName Aliased(*FString::Printf(TEXT("%s.Spawn Count"), *BurstMod->GetFunctionName()));
									FNiagaraVariable Var = MakeRapidVar(UniqueName, ENiagaraScriptUsage::EmitterUpdateScript, Aliased, FNiagaraTypeDefinition::GetIntDef());
									Script->RapidIterationParameters.SetParameterValue(MeshInfo.Baked.BurstCount, Var, true);
								}
							}
						}
						else
						{
							if (UNiagaraNodeFunctionCall* SpawnMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::EmitterUpdateScript, TEXT("/Niagara/Modules/Emitter/SpawnRate.SpawnRate")))
								SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::EmitterUpdateScript, SpawnMod, TEXT("SpawnRate"), MeshInfo.Baked.bValid ? MeshInfo.Baked.SpawnRate : MeshInfo.SpawnRate);
						}

						UNiagaraNodeFunctionCall* InitMod = FindExistingModule(EmitterData, TEXT("InitializeParticle"));
						if (!InitMod)
							InitMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("/Niagara/Modules/Spawn/Initialization/V2/InitializeParticle.InitializeParticle"));
						if (InitMod)
						{
							SetStaticSwitchEnum(InitMod, TEXT("Lifetime Mode"), TEXT("Direct"));
							SetStaticSwitchEnum(InitMod, TEXT("Color Mode"), TEXT("Direct"));
							SetStaticSwitchEnum(InitMod, TEXT("Mesh Scale Mode"), TEXT("Non"));
							SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, InitMod, TEXT("Lifetime"), MeshInfo.Baked.bValid ? MeshInfo.Baked.Lifetime : MeshInfo.Lifetime);
							const FVector3f InitMeshScale = (MeshInfo.Baked.bValid && MeshInfo.Baked.InitialSize.GetAbsMax() > 1e-4f)
								? MeshInfo.Baked.InitialSize
								: MeshInfo.Scale;
							SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, InitMod, TEXT("Mesh Scale"), InitMeshScale);
							SetRapidColor(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, InitMod, TEXT("Color"), MeshInfo.Color);
						}

						const bool bMeshVmHlsl = TryApplyVmHlslEmitter(EmitterData, UniqueName, MeshInfo.VmHlsl);
						const bool bMeshBaked = bMeshVmHlsl || ApplyBakedMotion(EmitterData, UniqueName, MeshInfo.Baked, true);
						if (!bMeshBaked)
						{
							const float ZSpan = MeshInfo.PosZRange.Y - MeshInfo.PosZRange.X;
							const bool bMonotonicPosCurve = MeshInfo.PositionCurve.Num() >= 2 &&
								(MeshInfo.PositionCurve.Last().Value - MeshInfo.PositionCurve[0].Value) > 0.5f;
							const bool bHasPosCurveTravel = bMonotonicPosCurve && (ZSpan > 1.0f || !MeshInfo.TravelVector.IsNearlyZero());
							const FVector3f EffBoxSize = (MeshInfo.BoxSize.GetMax() > 0.1f)
								? MeshInfo.BoxSize
								: (ZSpan > 0.1f ? FVector3f(0.0f, 0.0f, ZSpan) : FVector3f::ZeroVector);
							if (bHasPosCurveTravel)
							{
								// Spawn at the exact bottom of PosZRange using ShapeLocation(Box) + Offset so Velocity sweeps
								// each ring from bottom -> middle (widest) -> top (smallest) in lockstep with NormalizedAge!
								if (UNiagaraNodeFunctionCall* ShapeMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("/Niagara/Modules/Spawn/Location/V2/ShapeLocation.ShapeLocation")))
								{
									SetStaticSwitchEnum(ShapeMod, TEXT("Shape Primitive"), TEXT("Box"));
									SetStaticSwitchEnum(ShapeMod, TEXT("Offset"), TEXT("Default"));
									SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, ShapeMod, TEXT("Box Size"), FVector3f(EffBoxSize.X, EffBoxSize.Y, 0.0f));
									SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, ShapeMod, TEXT("Offset"), FVector3f(MeshInfo.BoxCenter.X, MeshInfo.BoxCenter.Y, MeshInfo.PosZRange.X));
								}
							}
							else if (EffBoxSize.GetMax() > 0.1f)
							{
								if (UNiagaraNodeFunctionCall* ShapeMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("/Niagara/Modules/Spawn/Location/V2/ShapeLocation.ShapeLocation")))
								{
									SetStaticSwitchEnum(ShapeMod, TEXT("Shape Primitive"), TEXT("Box"));
									SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, ShapeMod, TEXT("Box Size"), EffBoxSize);
									if (!MeshInfo.BoxCenter.IsNearlyZero())
									{
										SetStaticSwitchEnum(ShapeMod, TEXT("Offset"), TEXT("Default"));
										SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, ShapeMod, TEXT("Offset"), MeshInfo.BoxCenter);
									}
								}
							}

							if (!MeshInfo.RotationEuler.IsNearlyZero())
							{
								if (UNiagaraNodeFunctionCall* InitOrient = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("/Niagara/Modules/Spawn/Orientation/V3/InitialMeshOrientation.InitialMeshOrientation")))
								{
									SetStaticSwitchEnum(InitOrient, TEXT("Mesh Orientation Mode"), TEXT("Orient to Quaternion"));
									const FQuat4f Q(FRotator(MeshInfo.RotationEuler.X, MeshInfo.RotationEuler.Y, MeshInfo.RotationEuler.Z).Quaternion());
									SetRapidQuat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, InitOrient, TEXT("Orientation Quaternion"), Q);
								}
							}

							FVector3f MeshVel = MeshInfo.bHasVm ? MeshInfo.VelAvg : FVector3f::ZeroVector;
							if (MeshVel.IsNearlyZero() && bHasPosCurveTravel)
							{
								const float EffZDist = (ZSpan > 1.0f) ? ZSpan : MeshInfo.TravelVector.Z;
								MeshVel = FVector3f(0.0f, 0.0f, EffZDist / FMath::Max(0.1f, MeshInfo.Lifetime));
							}
							else if (!MeshInfo.bHasVm && MeshVel.IsNearlyZero() && !MeshInfo.TravelVector.IsNearlyZero())
							{
								MeshVel = MeshInfo.TravelVector / FMath::Max(0.1f, MeshInfo.Lifetime);
							}
							if (!MeshVel.IsNearlyZero())
							{
								if (UNiagaraNodeFunctionCall* VelMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("/Niagara/Modules/Spawn/Velocity/AddVelocity.AddVelocity")))
									SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, VelMod, TEXT("Velocity"), MeshVel);
							}
							if (!FMath::IsNearlyZero(MeshInfo.GravityZ))
							{
								if (UNiagaraNodeFunctionCall* GravMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Forces/GravityForce.GravityForce")))
									SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, GravMod, TEXT("Gravity"), FVector3f(0.0f, 0.0f, MeshInfo.GravityZ));
							}
							if (!MeshVel.IsNearlyZero() || !FMath::IsNearlyZero(MeshInfo.GravityZ))
							{
								AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Solvers/SolveForcesAndVelocity.SolveForcesAndVelocity"));
							}

							if (!MeshInfo.SpinSpeedEuler.IsNearlyZero())
							{
								if (UNiagaraNodeFunctionCall* UpdOrient = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Orientation/V3/UpdateMeshOrientation.UpdateMeshOrientation")))
								{
									SetStaticSwitchEnum(UpdOrient, TEXT("Orientation Method"), TEXT("Rotation Rate"));
									SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, UpdOrient, TEXT("Rotation Rate"), 1.0f);
									SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, UpdOrient, TEXT("Rotation Vector"), MeshInfo.SpinSpeedEuler / 360.0f);
								}
							}

							if (MeshInfo.ColorCurve.Num() > 0)
							{
								if (UNiagaraNodeFunctionCall* ColorMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Color/Color.Color")))
								{
									SetColorCurveInput(ColorMod, TEXT("Color"), MeshInfo.ColorCurve);
									if (MeshInfo.ScaleRgbCurve.Num() > 0)
										SetVectorCurveInput(ColorMod, TEXT("Scale Color"), MeshInfo.ScaleRgbCurve);
									if (MeshInfo.AlphaCurve.Num() > 0)
										SetFloatCurveInput(ColorMod, TEXT("Scale Alpha"), MeshInfo.AlphaCurve);
								}
							}
							else if (MeshInfo.AlphaCurve.Num() > 0 || MeshInfo.ScaleRgbCurve.Num() > 0)
							{
								if (UNiagaraNodeFunctionCall* ScaleColorMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Color/ScaleColor.ScaleColor")))
								{
									SetStaticSwitchEnum(ScaleColorMod, TEXT("Scale Mode"), TEXT("RGB and Alpha Separately"));
									if (MeshInfo.ScaleRgbCurve.Num() > 0)
										SetVectorCurveInput(ScaleColorMod, TEXT("Scale RGB"), MeshInfo.ScaleRgbCurve);
									if (MeshInfo.AlphaCurve.Num() > 0)
										SetFloatCurveInput(ScaleColorMod, TEXT("Scale Alpha"), MeshInfo.AlphaCurve);
								}
							}
							if (MeshInfo.ScaleCurve.Num() > 0)
							{
								if (UNiagaraNodeFunctionCall* ScaleMeshMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Size/ScaleMeshSize.ScaleMeshSize")))
									SetVectorCurveInput(ScaleMeshMod, TEXT("Scale Factor"), MeshInfo.ScaleCurve);
							}
						}
						if (!bMeshVmHlsl && MeshInfo.Baked.bValid && MeshInfo.Baked.DynParamVals.Num() > 0)
						{
							ApplyBakedDynParams(EmitterData, UniqueName, MeshInfo.Baked, MeshInfo.Material);
						}
						else if (!bMeshVmHlsl && MaterialHasDynamicParameter(MeshInfo.Material) &&
							(MeshInfo.DynamicParam1Curve.Num() > 0 || MeshInfo.DynamicParam2Curve.Num() > 0 || !FMath::IsNearlyZero(MeshInfo.DynamicParam3)))
						{
							if (UNiagaraNodeFunctionCall* DynMatMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Material/DynamicMaterialParameters.DynamicMaterialParameters")))
							{
								SetStaticSwitchEnum(DynMatMod, TEXT("Write Parameter Index 0"), TEXT("NewEnumerator1"));
								if (MeshInfo.DynamicParam1Curve.Num() > 0)
								{
									SetRapidBool(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, DynMatMod, TEXT("Index0Float0Write"), true);
									SetFloatCurveInput(DynMatMod, TEXT("Index 0 Param 1"), MeshInfo.DynamicParam1Curve);
								}
								if (MeshInfo.DynamicParam2Curve.Num() > 0)
								{
									SetRapidBool(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, DynMatMod, TEXT("Index0Float1Write"), true);
									SetFloatCurveInput(DynMatMod, TEXT("Index 0 Param 2"), MeshInfo.DynamicParam2Curve);
								}
								if (!FMath::IsNearlyZero(MeshInfo.DynamicParam3))
								{
									SetRapidBool(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, DynMatMod, TEXT("Index0Float2Write"), true);
									SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, DynMatMod, TEXT("Index 0 Param 3"), MeshInfo.DynamicParam3);
								}
							}
						}

						// Disable default sprite renderer and add a mesh renderer
						for (UNiagaraRendererProperties* Renderer : EmitterData->GetRenderers())
						{
							Renderer->SetIsEnabled(false);
						}

						UNiagaraMeshRendererProperties* MeshRenderer = NewObject<UNiagaraMeshRendererProperties>(Handle.GetInstance().Emitter, NAME_None, RF_Transactional);
						MeshRenderer->FacingMode = static_cast<ENiagaraMeshFacingMode>(FMath::Clamp(MeshInfo.FacingMode, 0, 3));
						MeshRenderer->bLockedAxisEnable = MeshInfo.bLockedAxisEnable;
						MeshRenderer->LockedAxis = FVector(MeshInfo.LockedAxis);
						MeshRenderer->LockedAxisSpace = static_cast<ENiagaraMeshLockedAxisSpace>(FMath::Clamp(MeshInfo.LockedAxisSpace, 0, 2));
						if (MeshInfo.Mesh)
						{
							FNiagaraMeshRendererMeshProperties MeshProp;
							MeshProp.Mesh = MeshInfo.Mesh;
							MeshRenderer->Meshes.Empty();
							MeshRenderer->Meshes.Add(MeshProp);
						}
						if (MeshInfo.Material)
						{
							if (UMaterial* BaseMat = MeshInfo.Material->GetMaterial())
							{
								if (BaseMat->MaterialDomain != MD_Volume && !BaseMat->bUsedWithNiagaraMeshParticles && !ModifiedMeshMats.Contains(BaseMat))
								{
									BaseMat->bUsedWithNiagaraMeshParticles = true;
									BaseMat->PostEditChange();
									ModifiedMeshMats.Add(BaseMat);
								}
							}
							MeshRenderer->bOverrideMaterials = true;
							FNiagaraMeshMaterialOverride OverrideMat;
							OverrideMat.ExplicitMat = MeshInfo.Material;
							MeshRenderer->OverrideMaterials.Add(OverrideMat);
						}
						MeshRenderer->ColorBinding.SetValue(FName("Particles.Color"), Handle.GetInstance(), ENiagaraRendererSourceDataMode::Particles);
						MeshRenderer->DynamicMaterialBinding.SetValue(FName("Particles.DynamicMaterialParameter"), Handle.GetInstance(), ENiagaraRendererSourceDataMode::Particles);
						MeshRenderer->PostEditChange();
						Handle.GetInstance().Emitter->AddRenderer(MeshRenderer, Handle.GetInstance().Version);
					}
				}
			}

			// A Niagara emitter can legitimately contain only a light renderer.
			// Preserve it instead of silently dropping the emitter because it has
			// no sprite or mesh descriptor.
			for (const FImportedLightEmitter& LightInfo : ImportedLights)
			{
				bool bCovered = false;
				for (const FImportedSpriteEmitter& Info : ImportedSprites)
					bCovered |= Info.Name.Equals(LightInfo.Name, ESearchCase::IgnoreCase);
				for (const FImportedMeshEmitter& Info : ImportedMeshes)
					bCovered |= Info.Name.Equals(LightInfo.Name, ESearchCase::IgnoreCase);
				if (bCovered) continue;
				const FGuid HandleId = FNiagaraEditorUtilities::AddEmitterToSystem(*System, *TemplateEmitter, TemplateVersion);
				for (int32 i = 0; i < System->GetNumEmitters(); ++i)
				{
					FNiagaraEmitterHandle& Handle = System->GetEmitterHandle(i);
					if (Handle.GetId() != HandleId) continue;
					if (!LightInfo.Name.IsEmpty()) Handle.SetName(FName(*LightInfo.Name), *System);
					Handle.SetIsEnabled(LightInfo.bEnabled, *System, false);
					if (FVersionedNiagaraEmitterData* EmitterData = Handle.GetEmitterData())
					{
						for (UNiagaraRendererProperties* Renderer : EmitterData->GetRenderers()) Renderer->SetIsEnabled(false);
						UNiagaraLightRendererProperties* Renderer = NewObject<UNiagaraLightRendererProperties>(Handle.GetInstance().Emitter, NAME_None, RF_Transactional);
						Renderer->RadiusScale = FMath::Max(0.0f, LightInfo.RadiusScale);
						Renderer->ColorAdd = FVector3f(LightInfo.Color.R, LightInfo.Color.G, LightInfo.Color.B);
						Renderer->DiffuseScale = FMath::Max(0.0f, LightInfo.Intensity);
						Handle.GetInstance().Emitter->AddRenderer(Renderer, Handle.GetInstance().Version);
					}
					break;
				}
			}

			for (const FImportedEmptyEmitter& EmptyInfo : ImportedEmptyEmitters)
			{
				const FGuid HandleId = FNiagaraEditorUtilities::AddEmitterToSystem(*System, *TemplateEmitter, TemplateVersion);
				for (int32 i = 0; i < System->GetNumEmitters(); ++i)
				{
					FNiagaraEmitterHandle& Handle = System->GetEmitterHandle(i);
					if (Handle.GetId() != HandleId) continue;
					if (!EmptyInfo.Name.IsEmpty()) Handle.SetName(FName(*EmptyInfo.Name), *System);
					Handle.SetIsEnabled(EmptyInfo.bEnabled, *System, false);
					if (FVersionedNiagaraEmitterData* EmitterData = Handle.GetEmitterData())
						for (UNiagaraRendererProperties* Renderer : EmitterData->GetRenderers()) Renderer->SetIsEnabled(false);
					break;
				}
			}
		}

		if (System->GetNumEmitters() == 0 || System->GetNumEmitters() < ImportedSprites.Num() + ImportedMeshes.Num()) return false;
		System->RequestCompile(false);
		if (IsRunningCommandlet())
		{
			System->WaitForCompilationComplete(true, true);
			bool bAllEmittersReady = true;
			for (const FNiagaraEmitterHandle& H : System->GetEmitterHandles())
			{
				const bool bIsEmptyPlaceholder = ImportedEmptyEmitters.ContainsByPredicate([&](const FImportedEmptyEmitter& E)
				{
					return !E.Name.IsEmpty() && H.GetName().ToString().Equals(E.Name, ESearchCase::IgnoreCase);
				});
				if (bIsEmptyPlaceholder) continue;
				const FVersionedNiagaraEmitterData* ED = H.GetEmitterData();
				if (!ED || !ED->IsValid() || !ED->IsReadyToRun())
				{
					bAllEmittersReady = false;
					UE_LOG(LogUExplorerImporter, Error, TEXT("  Emitter '%s' not ready: valid=%d ready=%d simTarget=%d"),
						*H.GetName().ToString(),
						(ED && ED->IsValid()) ? 1 : 0,
						(ED && ED->IsReadyToRun()) ? 1 : 0,
						ED ? static_cast<int32>(ED->SimTarget) : -1);
				}
			}
			const bool bHeadlessCompiled =
				!FApp::CanEverRender() &&
				System->IsValid() &&
				!System->HasOutstandingCompilationRequests() &&
				System->GetEmitterHandles().Num() == System->GetEmitterCompiledData().Num() &&
				System->GetSystemSpawnScript() && !System->GetSystemSpawnScript()->IsScriptCompilationPending(false) &&
				System->GetSystemUpdateScript() && !System->GetSystemUpdateScript()->IsScriptCompilationPending(false) &&
				System->GetSystemSpawnScript()->GetVMExecutableData().Attributes == System->GetSystemUpdateScript()->GetVMExecutableData().Attributes &&
				bAllEmittersReady;
			if (!System->IsValid() || (!System->IsReadyToRun() && !bHeadlessCompiled))
			{
				UE_LOG(LogUExplorerImporter, Error, TEXT("Niagara system '%s' failed compilation or is not ready to run (valid=%d ready=%d canRender=%d emittersReady=%d)"),
					*AssetName, System->IsValid() ? 1 : 0, System->IsReadyToRun() ? 1 : 0, FApp::CanEverRender() ? 1 : 0, bAllEmittersReady ? 1 : 0);
				if (GActiveNiagaraImportCache) GActiveNiagaraImportCache->Add(NiagaraJsonPath);
				return false;
			}
			UE_LOG(LogUExplorerImporter, Display, TEXT("Niagara '%s' ready: %d emitters (headless=%d)"), *AssetName, System->GetNumEmitters(), bHeadlessCompiled ? 1 : 0);
		}
		System->MarkPackageDirty();
		UE_LOG(LogUExplorerImporter, Log, TEXT("Populated UNiagaraSystem '%s' (%d sprite, %d mesh emitters)"),
			*AssetName, ImportedSprites.Num(), ImportedMeshes.Num());
	}

	if (System != nullptr && GActiveNiagaraImportCache)
	{
		GActiveNiagaraImportCache->Add(NiagaraJsonPath);
	}
	return System != nullptr;
}

bool FUExplorerAssetImporter::ImportWorldFromJson(const FString& WorldJsonPath)
{
	TSharedPtr<FJsonObject> WObj = LoadJsonObjectFromFile(WorldJsonPath);
	if (!WObj.IsValid() || !GEditor)
	{
		return false;
	}

	const TArray<TSharedPtr<FJsonValue>>* Actors = nullptr;
	if (!WObj->TryGetArrayField(TEXT("Actors"), Actors) || !Actors)
	{
		return false;
	}

	FString RawWorldName;
	if (!WObj->TryGetStringField(TEXT("Name"), RawWorldName) || RawWorldName.IsEmpty())
	{
		if (!WObj->TryGetStringField(TEXT("WorldName"), RawWorldName) || RawWorldName.IsEmpty())
			RawWorldName = FPaths::GetBaseFilename(FPaths::GetPath(WorldJsonPath));
	}
	const FString SafeWorldName = SanitizeAssetName(RawWorldName.IsEmpty() ? TEXT("ImportedWorld") : RawWorldName);
	FString WorldPkgPath;
	WObj->TryGetStringField(TEXT("PackagePath"), WorldPkgPath);
	const FString MapDestFolder = PackagePathToDestFolder(WorldPkgPath, TEXT("/Game/UExplorer/Maps"));
	const FString MapAssetPath = FString::Printf(TEXT("%s/%s"), *MapDestFolder, *SafeWorldName);

	UWorld* EditorWorld = UEditorLoadingAndSavingUtils::NewBlankMap(false);
	if (!EditorWorld)
	{
		EditorWorld = GEditor->GetEditorWorldContext().World();
	}
	if (!EditorWorld)
	{
		return false;
	}

	auto ParseTransformFromJson = [](const TSharedPtr<FJsonObject>& Obj, FVector& OutLoc, FRotator& OutRot, FVector& OutScale)
	{
		OutLoc = FVector::ZeroVector;
		OutRot = FRotator::ZeroRotator;
		OutScale = FVector::OneVector;
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (Obj->TryGetArrayField(TEXT("LocationCm"), Arr) && Arr && Arr->Num() >= 3)
			OutLoc = FVector((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber(), (*Arr)[2]->AsNumber());
		if (Obj->TryGetArrayField(TEXT("RotationDeg"), Arr) && Arr && Arr->Num() >= 3)
			OutRot = FRotator((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber(), (*Arr)[2]->AsNumber());
		if (Obj->TryGetArrayField(TEXT("Scale"), Arr) && Arr && Arr->Num() >= 3)
			OutScale = FVector((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber(), (*Arr)[2]->AsNumber());
	};

	auto ApplyLightColor = [](ULightComponentBase* LightComp, const TSharedPtr<FJsonObject>& Obj)
	{
		if (!LightComp) return;
		const TArray<TSharedPtr<FJsonValue>>* ColArr = nullptr;
		if (Obj->TryGetArrayField(TEXT("Color"), ColArr) && ColArr && ColArr->Num() >= 3)
		{
			LightComp->LightColor = FLinearColor(
				static_cast<float>((*ColArr)[0]->AsNumber()),
				static_cast<float>((*ColArr)[1]->AsNumber()),
				static_cast<float>((*ColArr)[2]->AsNumber()),
				1.0f).ToFColor(true);
		}
	};

	// Light function material assigned on the cooked light component
	auto ApplyLightFunction = [](ULightComponent* LightComp, const TSharedPtr<FJsonObject>& Obj)
	{
		if (!LightComp) return;
		FString LfJson;
		if (!Obj->TryGetStringField(TEXT("LightFunctionMaterialJson"), LfJson) || LfJson.IsEmpty()) return;
		UMaterialInterface* LfMat = FUExplorerAssetImporter::ImportMaterialFromJson(LfJson);
		if (!LfMat)
		{
			const AActor* OwnerActor = LightComp->GetOwner();
			UE_LOG(LogUExplorerImporter, Warning, TEXT("Light function material for '%s' could not be imported"),
				OwnerActor ? *OwnerActor->GetActorLabel() : TEXT("<no owner>"));
			return;
		}
		if (UMaterial* Base = LfMat->GetMaterial(); Base && Base->MaterialDomain != MD_LightFunction)
			UE_LOG(LogUExplorerImporter, Warning, TEXT("Light function material '%s' is not in the Light Function domain"), *LfMat->GetName());
		LightComp->SetLightFunctionMaterial(LfMat);
		const TArray<TSharedPtr<FJsonValue>>* Sc = nullptr;
		if (Obj->TryGetArrayField(TEXT("LightFunctionScale"), Sc) && Sc && Sc->Num() >= 3)
			LightComp->SetLightFunctionScale(FVector((*Sc)[0]->AsNumber(), (*Sc)[1]->AsNumber(), (*Sc)[2]->AsNumber()));
		double Num = 0.0;
		if (Obj->TryGetNumberField(TEXT("LightFunctionFadeDistance"), Num)) LightComp->SetLightFunctionFadeDistance(static_cast<float>(Num));
		if (Obj->TryGetNumberField(TEXT("DisabledBrightness"), Num)) LightComp->SetLightFunctionDisabledBrightness(static_cast<float>(Num));
	};

	auto ApplyWorldPartitionMeta = [](AActor* Actor, const TSharedPtr<FJsonObject>& Obj)
	{
		if (!Actor || !Obj.IsValid()) return;
		FString GridName;
		if (Obj->TryGetStringField(TEXT("RuntimeGrid"), GridName) && !GridName.IsEmpty())
		{
			Actor->SetRuntimeGrid(FName(*GridName));
		}
		bool bSpatial = true;
		if (Obj->TryGetBoolField(TEXT("IsSpatiallyLoaded"), bSpatial) && Actor->CanChangeIsSpatiallyLoadedFlag())
		{
			Actor->SetIsSpatiallyLoaded(bSpatial);
		}
	};

	TSet<FString> RebuiltBpsThisImport;
	FScopedMaterialImportCache WorldMatCache;
	FScopedSlowTask WorldSlowTask(static_cast<float>(Actors->Num()), FText::FromString(FString::Printf(TEXT("UExplorer: Importing %s (%d actors)..."), *SafeWorldName, Actors->Num())));
	WorldSlowTask.MakeDialogDelayed(0.5f, true);
	for (const TSharedPtr<FJsonValue>& Val : *Actors)
	{
		WorldSlowTask.EnterProgressFrame(1.0f);
		if (WorldSlowTask.ShouldCancel())
		{
			UE_LOG(LogUExplorerImporter, Warning, TEXT("World import '%s' cancelled by user."), *SafeWorldName);
			break;
		}
		const TSharedPtr<FJsonObject> AObj = Val->AsObject();
		if (!AObj.IsValid()) continue;

		const FString Type = AObj->GetStringField(TEXT("Type"));
		const FString Name = AObj->GetStringField(TEXT("Name"));

		FVector Loc = FVector::ZeroVector;
		FRotator Rot = FRotator::ZeroRotator;
		FVector Scale = FVector::OneVector;
		ParseTransformFromJson(AObj, Loc, Rot, Scale);

		FTransform SpawnTransform(Rot, Loc, Scale);
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		if (Type == TEXT("Blueprint"))
		{
			FString RawBpName;
			AObj->TryGetStringField(TEXT("BlueprintName"), RawBpName);
			const FString SafeBpName = SanitizeAssetName(RawBpName.IsEmpty() ? Name : RawBpName);
			FString BpPkgPath;
			AObj->TryGetStringField(TEXT("BlueprintPackagePath"), BpPkgPath);
			const FString BpDestFolder = PackagePathToDestFolder(BpPkgPath, TEXT("/Game/UExplorer/Blueprints"));
			const FString BpFullPath = FString::Printf(TEXT("%s/%s.%s"), *BpDestFolder, *SafeBpName, *SafeBpName);

			UBlueprint* BP = LoadObject<UBlueprint>(nullptr, *BpFullPath);
			const bool bIsNewBp = (BP == nullptr);
			if (!BP)
			{
				const FString PkgName = FString::Printf(TEXT("%s/%s"), *BpDestFolder, *SafeBpName);
				UPackage* BpPkg = CreatePackage(*PkgName);
				if (BpPkg)
				{
					BP = FKismetEditorUtilities::CreateBlueprint(
						AActor::StaticClass(),
						BpPkg,
						FName(*SafeBpName),
						BPTYPE_Normal,
						UBlueprint::StaticClass(),
						UBlueprintGeneratedClass::StaticClass());
				}
			}

			// Rebuild SCS once per Blueprint class per world import so stale BPs get updated local component transforms
			if (BP && BP->SimpleConstructionScript && (bIsNewBp || !RebuiltBpsThisImport.Contains(BpFullPath)))
			{
				RebuiltBpsThisImport.Add(BpFullPath);
				// Clear any existing SCS nodes before rebuilding
				TArray<USCS_Node*> OldNodes = BP->SimpleConstructionScript->GetAllNodes();
				for (USCS_Node* OldNode : OldNodes)
				{
					if (OldNode) BP->SimpleConstructionScript->RemoveNode(OldNode);
				}

				USCS_Node* RootNode = BP->SimpleConstructionScript->CreateNode(USceneComponent::StaticClass(), TEXT("DefaultSceneRoot"));
				BP->SimpleConstructionScript->AddNode(RootNode);

				const TArray<TSharedPtr<FJsonValue>>* Comps = nullptr;
				if (AObj->TryGetArrayField(TEXT("Components"), Comps) && Comps)
				{
					int32 CompIdx = 0;
					for (const TSharedPtr<FJsonValue>& CVal : *Comps)
					{
						const TSharedPtr<FJsonObject> CObj = CVal->AsObject();
						if (!CObj.IsValid()) continue;
						FString CompMeshJson;
						if (!CObj->TryGetStringField(TEXT("MeshJson"), CompMeshJson) || CompMeshJson.IsEmpty()) continue;
						UStaticMesh* CompSM = ImportStaticMeshFromJson(CompMeshJson);
						if (!CompSM) continue;

						FString CompName;
						CObj->TryGetStringField(TEXT("CompName"), CompName);
						const FString SafeCompName = SanitizeAssetName(CompName.IsEmpty() ? FString::Printf(TEXT("Mesh_%d"), CompIdx) : FString::Printf(TEXT("%s_%d"), *CompName, CompIdx));
						++CompIdx;

						if (USCS_Node* MeshNode = BP->SimpleConstructionScript->CreateNode(UStaticMeshComponent::StaticClass(), FName(*SafeCompName)))
						{
							RootNode->AddChildNode(MeshNode);
							if (UStaticMeshComponent* TemplateSMC = Cast<UStaticMeshComponent>(MeshNode->ComponentTemplate))
							{
								TemplateSMC->SetStaticMesh(CompSM);
								const TArray<TSharedPtr<FJsonValue>>* RelArr = nullptr;
								if (CObj->TryGetArrayField(TEXT("RelLocationCm"), RelArr) && RelArr && RelArr->Num() >= 3)
									TemplateSMC->SetRelativeLocation(FVector((*RelArr)[0]->AsNumber(), (*RelArr)[1]->AsNumber(), (*RelArr)[2]->AsNumber()));
								if (CObj->TryGetArrayField(TEXT("RelRotationDeg"), RelArr) && RelArr && RelArr->Num() >= 3)
									TemplateSMC->SetRelativeRotation(FRotator((*RelArr)[0]->AsNumber(), (*RelArr)[1]->AsNumber(), (*RelArr)[2]->AsNumber()));
								if (CObj->TryGetArrayField(TEXT("RelScale"), RelArr) && RelArr && RelArr->Num() >= 3)
									TemplateSMC->SetRelativeScale3D(FVector((*RelArr)[0]->AsNumber(), (*RelArr)[1]->AsNumber(), (*RelArr)[2]->AsNumber()));

								const TArray<TSharedPtr<FJsonValue>>* CompMats = nullptr;
								if (CObj->TryGetArrayField(TEXT("Materials"), CompMats) && CompMats)
								{
									for (int32 MIdx = 0; MIdx < CompMats->Num(); ++MIdx)
									{
										FString MJson;
										if ((*CompMats)[MIdx].IsValid() && (*CompMats)[MIdx]->TryGetString(MJson) && !MJson.IsEmpty())
										{
											if (UMaterialInterface* OverrideMat = ImportMaterialFromJson(MJson))
												TemplateSMC->SetMaterial(ResolveStaticMeshSlotIndex(CompSM, MIdx), OverrideMat);
										}
									}
								}
							}
						}
					}
				}
				FKismetEditorUtilities::CompileBlueprint(BP);
				BP->MarkPackageDirty();
				if (bIsNewBp) FAssetRegistryModule::AssetCreated(BP);
			}

			if (BP && BP->GeneratedClass)
			{
				if (AActor* SpawnedBp = EditorWorld->SpawnActor<AActor>(BP->GeneratedClass, SpawnTransform, SpawnParams))
				{
					SpawnedBp->SetActorLabel(Name);
					SpawnedBp->SetActorTransform(SpawnTransform, false, nullptr, ETeleportType::TeleportPhysics);
					SpawnedBp->SetActorScale3D(Scale);
					ApplyWorldPartitionMeta(SpawnedBp, AObj);
				}
			}
		}
		else if (Type == TEXT("StaticMesh"))
		{
			FString MeshJson;
			if (AObj->TryGetStringField(TEXT("MeshJson"), MeshJson) && !MeshJson.IsEmpty())
			{
				if (UStaticMesh* SM = ImportStaticMeshFromJson(MeshJson))
				{
					TArray<UMaterialInterface*> ResolvedOverrides;
					const TArray<TSharedPtr<FJsonValue>>* OverrideMats = nullptr;
					if (AObj->TryGetArrayField(TEXT("Materials"), OverrideMats) && OverrideMats)
					{
						ResolvedOverrides.SetNumZeroed(OverrideMats->Num());
						for (int32 MatIdx = 0; MatIdx < OverrideMats->Num(); ++MatIdx)
						{
							FString OverrideMatJson;
							if ((*OverrideMats)[MatIdx].IsValid() && (*OverrideMats)[MatIdx]->TryGetString(OverrideMatJson) && !OverrideMatJson.IsEmpty())
							{
								ResolvedOverrides[MatIdx] = ImportMaterialFromJson(OverrideMatJson);
							}
						}
					}

					auto SpawnMeshInstance = [&](const FTransform& Xform, const FString& Label)
					{
						if (AStaticMeshActor* Actor = EditorWorld->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Xform, SpawnParams))
						{
							Actor->SetActorLabel(Label);
							UStaticMeshComponent* SMC = Actor->GetStaticMeshComponent();
							SMC->SetMobility(EComponentMobility::Movable);
							SMC->SetStaticMesh(SM);
							for (int32 MatIdx = 0; MatIdx < ResolvedOverrides.Num(); ++MatIdx)
							{
								if (ResolvedOverrides[MatIdx])
								{
									SMC->SetMaterial(ResolveStaticMeshSlotIndex(SM, MatIdx), ResolvedOverrides[MatIdx]);
								}
							}
							ApplyWorldPartitionMeta(Actor, AObj);
						}
					};

					const TArray<TSharedPtr<FJsonValue>>* InstancesArr = nullptr;
					if (AObj->TryGetArrayField(TEXT("Instances"), InstancesArr) && InstancesArr && InstancesArr->Num() > 0)
					{
						for (int32 InstIdx = 0; InstIdx < InstancesArr->Num(); ++InstIdx)
						{
							const TSharedPtr<FJsonObject> IObj = (*InstancesArr)[InstIdx]->AsObject();
							if (!IObj.IsValid()) continue;
							FVector ILoc; FRotator IRot; FVector IScale;
							ParseTransformFromJson(IObj, ILoc, IRot, IScale);
							SpawnMeshInstance(FTransform(IRot, ILoc, IScale), FString::Printf(TEXT("%s_%d"), *Name, InstIdx));
						}
					}
					else
					{
						SpawnMeshInstance(SpawnTransform, Name);
					}
				}
			}
		}
		else if (Type == TEXT("SkeletalMesh"))
		{
			FString MeshJson;
			if (AObj->TryGetStringField(TEXT("MeshJson"), MeshJson) && !MeshJson.IsEmpty())
			{
				if (USkeletalMesh* SkMesh = ImportSkeletalMeshFromJson(MeshJson))
				{
					TArray<UMaterialInterface*> ResolvedOverrides;
					const TArray<TSharedPtr<FJsonValue>>* OverrideMats = nullptr;
					if (AObj->TryGetArrayField(TEXT("Materials"), OverrideMats) && OverrideMats)
					{
						ResolvedOverrides.SetNumZeroed(OverrideMats->Num());
						for (int32 MatIdx = 0; MatIdx < OverrideMats->Num(); ++MatIdx)
						{
							FString OverrideMatJson;
							if ((*OverrideMats)[MatIdx].IsValid() && (*OverrideMats)[MatIdx]->TryGetString(OverrideMatJson) && !OverrideMatJson.IsEmpty())
							{
								ResolvedOverrides[MatIdx] = ImportMaterialFromJson(OverrideMatJson);
							}
						}
					}

					if (ASkeletalMeshActor* Actor = EditorWorld->SpawnActor<ASkeletalMeshActor>(ASkeletalMeshActor::StaticClass(), SpawnTransform, SpawnParams))
					{
						Actor->SetActorLabel(Name);
						if (USkeletalMeshComponent* SkelComp = Actor->GetSkeletalMeshComponent())
						{
							SkelComp->SetMobility(EComponentMobility::Movable);
							SkelComp->SetSkeletalMeshAsset(SkMesh);
							for (int32 MatIdx = 0; MatIdx < ResolvedOverrides.Num(); ++MatIdx)
							{
								if (ResolvedOverrides[MatIdx])
								{
									SkelComp->SetMaterial(MatIdx, ResolvedOverrides[MatIdx]);
								}
							}
						}
						ApplyWorldPartitionMeta(Actor, AObj);
					}
				}
			}
		}
		else if (Type == TEXT("SplineMesh"))
		{
			FString MeshJson;
			if (AObj->TryGetStringField(TEXT("MeshJson"), MeshJson) && !MeshJson.IsEmpty())
			{
				if (UStaticMesh* SM = ImportStaticMeshFromJson(MeshJson))
				{
					if (AActor* SplineActor = EditorWorld->SpawnActor<AActor>(AActor::StaticClass(), SpawnTransform, SpawnParams))
					{
						SplineActor->SetActorLabel(Name);
						USplineMeshComponent* SMC = NewObject<USplineMeshComponent>(SplineActor, TEXT("SplineMeshComponent"));
						SMC->SetMobility(EComponentMobility::Static);
						SplineActor->SetRootComponent(SMC);
						SMC->SetStaticMesh(SM);
						SMC->RegisterComponent();
						SplineActor->SetActorTransform(SpawnTransform, false, nullptr, ETeleportType::TeleportPhysics);

						const TSharedPtr<FJsonObject>* SpObj = nullptr;
						if (AObj->TryGetObjectField(TEXT("SplineParams"), SpObj) && SpObj && SpObj->IsValid())
						{
							auto ReadVec3 = [&](const TCHAR* Key, const FVector& DefaultVal) -> FVector
							{
								const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
								if ((*SpObj)->TryGetArrayField(Key, A) && A && A->Num() >= 3)
									return FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
								return DefaultVal;
							};
							auto ReadVec2 = [&](const TCHAR* Key, const FVector2D& DefaultVal) -> FVector2D
							{
								const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
								if ((*SpObj)->TryGetArrayField(Key, A) && A && A->Num() >= 2)
									return FVector2D((*A)[0]->AsNumber(), (*A)[1]->AsNumber());
								return DefaultVal;
							};
							const FVector StartPos = ReadVec3(TEXT("StartPos"), FVector::ZeroVector);
							const FVector StartTan = ReadVec3(TEXT("StartTangent"), FVector(100, 0, 0));
							const FVector EndPos = ReadVec3(TEXT("EndPos"), FVector(100, 0, 0));
							const FVector EndTan = ReadVec3(TEXT("EndTangent"), FVector(100, 0, 0));
							SMC->SetStartAndEnd(StartPos, StartTan, EndPos, EndTan, false);
							SMC->SetStartScale(ReadVec2(TEXT("StartScale"), FVector2D(1.0, 1.0)), false);
							SMC->SetEndScale(ReadVec2(TEXT("EndScale"), FVector2D(1.0, 1.0)), false);
							double RollVal = 0.0;
							if ((*SpObj)->TryGetNumberField(TEXT("StartRoll"), RollVal)) SMC->SetStartRoll(static_cast<float>(RollVal), false);
							if ((*SpObj)->TryGetNumberField(TEXT("EndRoll"), RollVal)) SMC->SetEndRoll(static_cast<float>(RollVal), false);
							SMC->SetStartOffset(ReadVec2(TEXT("StartOffset"), FVector2D::ZeroVector), false);
							SMC->SetEndOffset(ReadVec2(TEXT("EndOffset"), FVector2D::ZeroVector), false);
						}

						FString FwdStr;
						if (AObj->TryGetStringField(TEXT("ForwardAxis"), FwdStr))
						{
							if (FwdStr.Contains(TEXT("::Y")) || FwdStr.Equals(TEXT("Y"), ESearchCase::IgnoreCase))
								SMC->SetForwardAxis(ESplineMeshAxis::Y, false);
							else if (FwdStr.Contains(TEXT("::Z")) || FwdStr.Equals(TEXT("Z"), ESearchCase::IgnoreCase))
								SMC->SetForwardAxis(ESplineMeshAxis::Z, false);
							else
								SMC->SetForwardAxis(ESplineMeshAxis::X, false);
						}

						const TArray<TSharedPtr<FJsonValue>>* UpArr = nullptr;
						if (AObj->TryGetArrayField(TEXT("SplineUpDir"), UpArr) && UpArr && UpArr->Num() >= 3)
						{
							SMC->SetSplineUpDir(FVector((*UpArr)[0]->AsNumber(), (*UpArr)[1]->AsNumber(), (*UpArr)[2]->AsNumber()), false);
						}

						double BoundVal = 0.0;
						if (AObj->TryGetNumberField(TEXT("SplineBoundaryMin"), BoundVal))
							SMC->SetBoundaryMin(static_cast<float>(BoundVal), false);
						if (AObj->TryGetNumberField(TEXT("SplineBoundaryMax"), BoundVal))
							SMC->SetBoundaryMax(static_cast<float>(BoundVal), false);
						bool bSmooth = false;
						if (AObj->TryGetBoolField(TEXT("bSmoothInterpRollScale"), bSmooth))
							SMC->bSmoothInterpRollScale = bSmooth;

						const TArray<TSharedPtr<FJsonValue>>* OverrideMats = nullptr;
						if (AObj->TryGetArrayField(TEXT("Materials"), OverrideMats) && OverrideMats)
						{
							for (int32 MatIdx = 0; MatIdx < OverrideMats->Num(); ++MatIdx)
							{
								FString OverrideMatJson;
								if ((*OverrideMats)[MatIdx].IsValid() && (*OverrideMats)[MatIdx]->TryGetString(OverrideMatJson) && !OverrideMatJson.IsEmpty())
								{
									if (UMaterialInterface* Mat = ImportMaterialFromJson(OverrideMatJson))
										SMC->SetMaterial(ResolveStaticMeshSlotIndex(SM, MatIdx), Mat);
								}
							}
						}
						SMC->UpdateMesh();
						ApplyWorldPartitionMeta(SplineActor, AObj);
					}
				}
			}
		}
		else if (Type == TEXT("Niagara"))
		{
			FString NiagaraJson;
			if (AObj->TryGetStringField(TEXT("NiagaraJson"), NiagaraJson) && !NiagaraJson.IsEmpty())
			{
				if (ImportNiagaraFromJson(NiagaraJson))
				{
					TSharedPtr<FJsonObject> NObj = LoadJsonObjectFromFile(NiagaraJson);
					const FString SysName = SanitizeAssetName(NObj.IsValid() ? NObj->GetStringField(TEXT("Name")) : Name);
					FString SysPkgPath;
					if (NObj.IsValid()) NObj->TryGetStringField(TEXT("PackagePath"), SysPkgPath);
					const FString SysDest = PackagePathToDestFolder(SysPkgPath, TEXT("/Game/UExplorer/Niagara"));
					const FString SysPath = FString::Printf(TEXT("%s/%s.%s"), *SysDest, *SysName, *SysName);
					if (UNiagaraSystem* Sys = LoadObject<UNiagaraSystem>(nullptr, *SysPath))
					{
						if (ANiagaraActor* NA = EditorWorld->SpawnActor<ANiagaraActor>(ANiagaraActor::StaticClass(), SpawnTransform, SpawnParams))
						{
							NA->SetActorLabel(Name);
							if (UNiagaraComponent* NC = NA->GetNiagaraComponent())
							{
								NC->SetAsset(Sys);
							}
						}
					}
				}
			}
		}
		else if (Type == TEXT("ScenePointLight"))
		{
			if (APointLight* PL = EditorWorld->SpawnActor<APointLight>(APointLight::StaticClass(), SpawnTransform, SpawnParams))
			{
				PL->SetActorLabel(Name);
				PL->PointLightComponent->SetIntensity(AObj->GetNumberField(TEXT("Intensity")));
				PL->PointLightComponent->SetAttenuationRadius(AObj->GetNumberField(TEXT("AttenuationRadius")));
				ApplyLightColor(PL->PointLightComponent.Get(), AObj);
				ApplyLightFunction(PL->PointLightComponent.Get(), AObj);
			}
		}
		else if (Type == TEXT("SceneSpotLight"))
		{
			if (ASpotLight* SL = EditorWorld->SpawnActor<ASpotLight>(ASpotLight::StaticClass(), SpawnTransform, SpawnParams))
			{
				SL->SetActorLabel(Name);
				SL->SpotLightComponent->SetIntensity(AObj->GetNumberField(TEXT("Intensity")));
				SL->SpotLightComponent->SetAttenuationRadius(AObj->GetNumberField(TEXT("AttenuationRadius")));
				double Cone = 0.0;
				if (AObj->TryGetNumberField(TEXT("InnerConeAngle"), Cone)) SL->SpotLightComponent->SetInnerConeAngle(static_cast<float>(Cone));
				if (AObj->TryGetNumberField(TEXT("OuterConeAngle"), Cone)) SL->SpotLightComponent->SetOuterConeAngle(static_cast<float>(Cone));
				ApplyLightColor(SL->SpotLightComponent.Get(), AObj);
				ApplyLightFunction(SL->SpotLightComponent.Get(), AObj);
			}
		}
		else if (Type == TEXT("SceneRectLight"))
		{
			if (ARectLight* RL = EditorWorld->SpawnActor<ARectLight>(ARectLight::StaticClass(), SpawnTransform, SpawnParams))
			{
				RL->SetActorLabel(Name);
				RL->RectLightComponent->SetIntensity(AObj->GetNumberField(TEXT("Intensity")));
				double Dim = 0.0;
				if (AObj->TryGetNumberField(TEXT("SourceWidth"), Dim)) RL->RectLightComponent->SetSourceWidth(static_cast<float>(Dim));
				if (AObj->TryGetNumberField(TEXT("SourceHeight"), Dim)) RL->RectLightComponent->SetSourceHeight(static_cast<float>(Dim));
				ApplyLightColor(RL->RectLightComponent.Get(), AObj);
				ApplyLightFunction(RL->RectLightComponent.Get(), AObj);
			}
		}
		else if (Type == TEXT("DirectionalLight"))
		{
			if (ADirectionalLight* DL = EditorWorld->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(), SpawnTransform, SpawnParams))
			{
				DL->SetActorLabel(Name);
				if (UDirectionalLightComponent* DLC = Cast<UDirectionalLightComponent>(DL->GetLightComponent()))
				{
					DLC->SetIntensity(AObj->GetNumberField(TEXT("Intensity")));
					ApplyLightColor(DLC, AObj);
					ApplyLightFunction(DLC, AObj);
				}
			}
		}
		else if (Type == TEXT("SkyLight"))
		{
			if (ASkyLight* Sky = EditorWorld->SpawnActor<ASkyLight>(ASkyLight::StaticClass(), SpawnTransform, SpawnParams))
			{
				Sky->SetActorLabel(Name);
				if (USkyLightComponent* SLC = Sky->GetLightComponent())
				{
					SLC->SetIntensity(AObj->GetNumberField(TEXT("Intensity")));
					ApplyLightColor(SLC, AObj);
				}
			}
		}
		else if (Type == TEXT("Decal"))
		{
			// ADecalActor's constructor gives its root UDecalComponent RelativeRotation=(-90,0,0), which
			// AActor::PostSpawnInitialize multiplies onto SpawnTransform unless OverrideRootScale is used.
			FActorSpawnParameters DecalSpawnParams = SpawnParams;
			DecalSpawnParams.TransformScaleMethod = ESpawnActorScaleMethod::OverrideRootScale;
			if (ADecalActor* DecalActor = EditorWorld->SpawnActor<ADecalActor>(ADecalActor::StaticClass(), SpawnTransform, DecalSpawnParams))
			{
				DecalActor->SetActorLabel(Name);
				DecalActor->SetActorTransform(SpawnTransform, false, nullptr, ETeleportType::TeleportPhysics);
				if (UDecalComponent* DC = DecalActor->GetDecal())
				{
					DC->SetWorldTransform(SpawnTransform, false, nullptr, ETeleportType::TeleportPhysics);
					const TArray<TSharedPtr<FJsonValue>>* SizeArr = nullptr;
					if (AObj->TryGetArrayField(TEXT("DecalSize"), SizeArr) && SizeArr && SizeArr->Num() >= 3)
					{
						DC->DecalSize = FVector((*SizeArr)[0]->AsNumber(), (*SizeArr)[1]->AsNumber(), (*SizeArr)[2]->AsNumber());
					}
					double SortOrder = 0.0;
					if (AObj->TryGetNumberField(TEXT("SortOrder"), SortOrder))
						DC->SortOrder = static_cast<int32>(SortOrder);
					double FadeSize = 0.01;
					if (AObj->TryGetNumberField(TEXT("FadeScreenSize"), FadeSize))
						DC->FadeScreenSize = static_cast<float>(FadeSize);
					FString DecalMatJson;
					if (AObj->TryGetStringField(TEXT("DecalMaterialJson"), DecalMatJson) && !DecalMatJson.IsEmpty())
					{
						if (UMaterialInterface* DecalMat = ImportMaterialFromJson(DecalMatJson))
							DC->SetDecalMaterial(DecalMat);
					}
				}
			}
		}
		else if (Type == TEXT("SceneCapture2D") || Type == TEXT("SceneCaptureCube"))
		{
			auto ParseEnumVal = [](UEnum* EnumDef, const FString& Raw, int64 Fallback) -> int64
			{
				if (!EnumDef || Raw.IsEmpty()) return Fallback;
				FString Clean = Raw;
				int32 ColonIdx = INDEX_NONE;
				if (Clean.FindLastChar(TEXT(':'), ColonIdx)) Clean = Clean.Mid(ColonIdx + 1);
				const int64 V = EnumDef->GetValueByNameString(Clean);
				return (V != INDEX_NONE) ? V : Fallback;
			};
			auto ApplyPpSettings = [&](FPostProcessSettings& PP, const TSharedPtr<FJsonObject>& PpObj)
			{
				if (!PpObj.IsValid()) return;
				UScriptStruct* PpStruct = FPostProcessSettings::StaticStruct();
				for (const auto& KV : PpObj->Values)
				{
					FProperty* Prop = PpStruct->FindPropertyByName(FName(*KV.Key));
					if (!Prop || !KV.Value.IsValid()) continue;
					if (FBoolProperty* BP = CastField<FBoolProperty>(Prop))
					{
						if (KV.Value->Type == EJson::Boolean) BP->SetPropertyValue_InContainer(&PP, KV.Value->AsBool());
					}
					else if (FFloatProperty* FP = CastField<FFloatProperty>(Prop))
					{
						if (KV.Value->Type == EJson::Number) FP->SetPropertyValue_InContainer(&PP, static_cast<float>(KV.Value->AsNumber()));
					}
					else if (FIntProperty* IP = CastField<FIntProperty>(Prop))
					{
						if (KV.Value->Type == EJson::Number) IP->SetPropertyValue_InContainer(&PP, static_cast<int32>(KV.Value->AsNumber()));
					}
					else if (FByteProperty* ByteP = CastField<FByteProperty>(Prop))
					{
						if (KV.Value->Type == EJson::String && ByteP->Enum)
						{
							const int64 EV = ParseEnumVal(ByteP->Enum, KV.Value->AsString(), -1);
							if (EV >= 0) ByteP->SetPropertyValue_InContainer(&PP, static_cast<uint8>(EV));
						}
						else if (KV.Value->Type == EJson::Number)
						{
							ByteP->SetPropertyValue_InContainer(&PP, static_cast<uint8>(KV.Value->AsNumber()));
						}
					}
					else if (FEnumProperty* EP = CastField<FEnumProperty>(Prop))
					{
						if (KV.Value->Type == EJson::String && EP->GetEnum())
						{
							const int64 EV = ParseEnumVal(EP->GetEnum(), KV.Value->AsString(), -1);
							if (EV >= 0) EP->GetUnderlyingProperty()->SetIntPropertyValue(EP->ContainerPtrToValuePtr<void>(&PP), EV);
						}
					}
					else if (FStructProperty* SP = CastField<FStructProperty>(Prop); SP && KV.Value->Type == EJson::Array)
					{
						const auto& Arr = KV.Value->AsArray();
						if (SP->Struct == TBaseStructure<FLinearColor>::Get() && Arr.Num() >= 3)
						{
							*SP->ContainerPtrToValuePtr<FLinearColor>(&PP) = FLinearColor(
								static_cast<float>(Arr[0]->AsNumber()), static_cast<float>(Arr[1]->AsNumber()),
								static_cast<float>(Arr[2]->AsNumber()), Arr.Num() >= 4 ? static_cast<float>(Arr[3]->AsNumber()) : 1.0f);
						}
						else if (SP->Struct == TBaseStructure<FVector4>::Get() && Arr.Num() >= 4)
						{
							*SP->ContainerPtrToValuePtr<FVector4>(&PP) = FVector4(
								Arr[0]->AsNumber(), Arr[1]->AsNumber(), Arr[2]->AsNumber(), Arr[3]->AsNumber());
						}
						else if (SP->Struct == TBaseStructure<FVector>::Get() && Arr.Num() >= 3)
						{
							*SP->ContainerPtrToValuePtr<FVector>(&PP) = FVector(
								Arr[0]->AsNumber(), Arr[1]->AsNumber(), Arr[2]->AsNumber());
						}
						else if (SP->Struct == TBaseStructure<FVector2D>::Get() && Arr.Num() >= 2)
						{
							*SP->ContainerPtrToValuePtr<FVector2D>(&PP) = FVector2D(
								Arr[0]->AsNumber(), Arr[1]->AsNumber());
						}
					}
				}
			};
			auto SetOptionalBool = [](UObject* Obj, const TCHAR* PropName, const TSharedPtr<FJsonObject>& Json, const TCHAR* Key)
			{
				bool Val = false;
				if (Obj && Json->TryGetBoolField(Key, Val))
				{
					if (FBoolProperty* BP = FindFProperty<FBoolProperty>(Obj->GetClass(), PropName))
						BP->SetPropertyValue_InContainer(Obj, Val);
				}
			};
			auto ApplyCommonCapture = [&](USceneCaptureComponent* CC)
			{
				if (!CC) return;
				FString S;
				if (AObj->TryGetStringField(TEXT("CaptureSource"), S))
					CC->CaptureSource = static_cast<ESceneCaptureSource>(ParseEnumVal(StaticEnum<ESceneCaptureSource>(), S, CC->CaptureSource));
				if (AObj->TryGetStringField(TEXT("PrimitiveRenderMode"), S))
					CC->PrimitiveRenderMode = static_cast<ESceneCapturePrimitiveRenderMode>(ParseEnumVal(StaticEnum<ESceneCapturePrimitiveRenderMode>(), S, static_cast<int64>(CC->PrimitiveRenderMode)));
				bool bVal = false;
				if (AObj->TryGetBoolField(TEXT("bCaptureEveryFrame"), bVal)) CC->bCaptureEveryFrame = bVal;
				if (AObj->TryGetBoolField(TEXT("bCaptureOnMovement"), bVal)) CC->bCaptureOnMovement = bVal;
				if (AObj->TryGetBoolField(TEXT("bAlwaysPersistRenderingState"), bVal)) CC->bAlwaysPersistRenderingState = bVal;
				SetOptionalBool(CC, TEXT("bUseRayTracingIfEnabled"), AObj, TEXT("bUseRayTracingIfEnabled"));
				SetOptionalBool(CC, TEXT("bConsiderUnrenderedOpaquePixelAsFullyTranslucent"), AObj, TEXT("bConsiderUnrenderedOpaquePixelAsFullyTranslucent"));
				double Num = 0.0;
				if (AObj->TryGetNumberField(TEXT("MaxViewDistanceOverride"), Num)) CC->MaxViewDistanceOverride = static_cast<float>(Num);
				if (AObj->TryGetNumberField(TEXT("CaptureSortPriority"), Num)) CC->CaptureSortPriority = static_cast<int32>(Num);
				const TArray<TSharedPtr<FJsonValue>>* SfArr = nullptr;
				if (AObj->TryGetArrayField(TEXT("ShowFlagSettings"), SfArr) && SfArr)
				{
					CC->ShowFlagSettings.Reset();
					for (const auto& SfVal : *SfArr)
					{
						if (SfVal.IsValid() && SfVal->Type == EJson::Object)
						{
							const auto SfObj = SfVal->AsObject();
							FEngineShowFlagsSetting Entry;
							if (SfObj->TryGetStringField(TEXT("ShowFlagName"), Entry.ShowFlagName))
							{
								Entry.Enabled = SfObj->GetBoolField(TEXT("Enabled"));
								CC->ShowFlagSettings.Add(Entry);
							}
						}
					}
				}
			};
			if (Type == TEXT("SceneCapture2D"))
			{
				if (ASceneCapture2D* Cap = EditorWorld->SpawnActor<ASceneCapture2D>(ASceneCapture2D::StaticClass(), SpawnTransform, SpawnParams))
				{
					Cap->SetActorLabel(Name);
					ApplyWorldPartitionMeta(Cap, AObj);
					if (USceneCaptureComponent2D* CC = Cap->GetCaptureComponent2D())
					{
						ApplyCommonCapture(CC);
						double Num = 0.0;
						if (AObj->TryGetNumberField(TEXT("FOVAngle"), Num)) CC->FOVAngle = static_cast<float>(Num);
						if (AObj->TryGetNumberField(TEXT("OrthoWidth"), Num)) CC->OrthoWidth = static_cast<float>(Num);
						if (AObj->TryGetNumberField(TEXT("PostProcessBlendWeight"), Num)) CC->PostProcessBlendWeight = static_cast<float>(Num);
						FString S;
						if (AObj->TryGetStringField(TEXT("ProjectionType"), S))
							CC->ProjectionType = static_cast<ECameraProjectionMode::Type>(ParseEnumVal(StaticEnum<ECameraProjectionMode::Type>(), S, CC->ProjectionType));
						if (AObj->TryGetStringField(TEXT("CompositeMode"), S))
							CC->CompositeMode = static_cast<ESceneCaptureCompositeMode>(ParseEnumVal(StaticEnum<ESceneCaptureCompositeMode>(), S, CC->CompositeMode));
						bool bVal = false;
						if (AObj->TryGetBoolField(TEXT("bUseCustomProjectionMatrix"), bVal)) CC->bUseCustomProjectionMatrix = bVal;
						if (AObj->TryGetBoolField(TEXT("bEnableClipPlane"), bVal)) CC->bEnableClipPlane = bVal;
						if (AObj->TryGetNumberField(TEXT("CustomNearClippingPlane"), Num))
						{
							CC->bOverride_CustomNearClippingPlane = true;
							CC->CustomNearClippingPlane = static_cast<float>(Num);
						}
						const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
						if (AObj->TryGetArrayField(TEXT("ClipPlaneBase"), Arr) && Arr && Arr->Num() >= 3)
							CC->ClipPlaneBase = FVector((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber(), (*Arr)[2]->AsNumber());
						if (AObj->TryGetArrayField(TEXT("ClipPlaneNormal"), Arr) && Arr && Arr->Num() >= 3)
							CC->ClipPlaneNormal = FVector((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber(), (*Arr)[2]->AsNumber());
						const TSharedPtr<FJsonObject>* PpObj = nullptr;
						if (AObj->TryGetObjectField(TEXT("PostProcessSettings"), PpObj) && PpObj && *PpObj)
							ApplyPpSettings(CC->PostProcessSettings, *PpObj);
						FString RtJson;
						if (AObj->TryGetStringField(TEXT("TextureTargetJson"), RtJson) && !RtJson.IsEmpty())
						{
							if (UTextureRenderTarget2D* RT2D = Cast<UTextureRenderTarget2D>(ImportRenderTargetFromJson(RtJson)))
								CC->TextureTarget = RT2D;
						}
						if (!IsRunningCommandlet() && !GUsingNullRHI && CC->TextureTarget)
							CC->CaptureScene();
					}
				}
			}
			else
			{
				if (ASceneCaptureCube* Cap = EditorWorld->SpawnActor<ASceneCaptureCube>(ASceneCaptureCube::StaticClass(), SpawnTransform, SpawnParams))
				{
					Cap->SetActorLabel(Name);
					ApplyWorldPartitionMeta(Cap, AObj);
					if (USceneCaptureComponentCube* CC = Cap->GetCaptureComponentCube())
					{
						ApplyCommonCapture(CC);
						FString RtJson;
						if (AObj->TryGetStringField(TEXT("TextureTargetJson"), RtJson) && !RtJson.IsEmpty())
						{
							if (UTextureRenderTargetCube* RTCube = Cast<UTextureRenderTargetCube>(ImportRenderTargetFromJson(RtJson)))
								CC->TextureTarget = RTCube;
						}
						if (!IsRunningCommandlet() && !GUsingNullRHI && CC->TextureTarget)
							CC->CaptureScene();
					}
				}
			}
		}
		else if (Type == TEXT("Camera") || Type == TEXT("CineCamera"))
		{
			auto ParseEnumVal = [](UEnum* EnumDef, const FString& Raw, int64 Fallback) -> int64
			{
				if (!EnumDef || Raw.IsEmpty()) return Fallback;
				FString Clean = Raw;
				int32 ColonIdx = INDEX_NONE;
				if (Clean.FindLastChar(TEXT(':'), ColonIdx)) Clean = Clean.Mid(ColonIdx + 1);
				const int64 V = EnumDef->GetValueByNameString(Clean);
				return (V != INDEX_NONE) ? V : Fallback;
			};
			auto ApplyCamPpSettings = [&](FPostProcessSettings& PP, const TSharedPtr<FJsonObject>& PpObj)
			{
				if (!PpObj.IsValid()) return;
				UScriptStruct* PpStruct = FPostProcessSettings::StaticStruct();
				for (const auto& KV : PpObj->Values)
				{
					FProperty* Prop = PpStruct->FindPropertyByName(FName(*KV.Key));
					if (!Prop || !KV.Value.IsValid()) continue;
					if (FBoolProperty* BP = CastField<FBoolProperty>(Prop)) { if (KV.Value->Type == EJson::Boolean) BP->SetPropertyValue_InContainer(&PP, KV.Value->AsBool()); }
					else if (FFloatProperty* FP = CastField<FFloatProperty>(Prop)) { if (KV.Value->Type == EJson::Number) FP->SetPropertyValue_InContainer(&PP, static_cast<float>(KV.Value->AsNumber())); }
					else if (FIntProperty* IP = CastField<FIntProperty>(Prop)) { if (KV.Value->Type == EJson::Number) IP->SetPropertyValue_InContainer(&PP, static_cast<int32>(KV.Value->AsNumber())); }
					else if (FByteProperty* ByteP = CastField<FByteProperty>(Prop))
					{
						if (KV.Value->Type == EJson::String && ByteP->Enum)
						{
							const int64 EV = ParseEnumVal(ByteP->Enum, KV.Value->AsString(), -1);
							if (EV >= 0) ByteP->SetPropertyValue_InContainer(&PP, static_cast<uint8>(EV));
						}
						else if (KV.Value->Type == EJson::Number) ByteP->SetPropertyValue_InContainer(&PP, static_cast<uint8>(KV.Value->AsNumber()));
					}
					else if (FEnumProperty* EP = CastField<FEnumProperty>(Prop))
					{
						if (KV.Value->Type == EJson::String && EP->GetEnum())
						{
							const int64 EV = ParseEnumVal(EP->GetEnum(), KV.Value->AsString(), -1);
							if (EV >= 0) EP->GetUnderlyingProperty()->SetIntPropertyValue(EP->ContainerPtrToValuePtr<void>(&PP), EV);
						}
					}
					else if (FStructProperty* SP = CastField<FStructProperty>(Prop); SP && KV.Value->Type == EJson::Array)
					{
						const auto& Arr = KV.Value->AsArray();
						if (SP->Struct == TBaseStructure<FLinearColor>::Get() && Arr.Num() >= 3)
							*SP->ContainerPtrToValuePtr<FLinearColor>(&PP) = FLinearColor(static_cast<float>(Arr[0]->AsNumber()), static_cast<float>(Arr[1]->AsNumber()), static_cast<float>(Arr[2]->AsNumber()), Arr.Num() >= 4 ? static_cast<float>(Arr[3]->AsNumber()) : 1.0f);
						else if (SP->Struct == TBaseStructure<FVector4>::Get() && Arr.Num() >= 4)
							*SP->ContainerPtrToValuePtr<FVector4>(&PP) = FVector4(Arr[0]->AsNumber(), Arr[1]->AsNumber(), Arr[2]->AsNumber(), Arr[3]->AsNumber());
						else if (SP->Struct == TBaseStructure<FVector>::Get() && Arr.Num() >= 3)
							*SP->ContainerPtrToValuePtr<FVector>(&PP) = FVector(Arr[0]->AsNumber(), Arr[1]->AsNumber(), Arr[2]->AsNumber());
						else if (SP->Struct == TBaseStructure<FVector2D>::Get() && Arr.Num() >= 2)
							*SP->ContainerPtrToValuePtr<FVector2D>(&PP) = FVector2D(Arr[0]->AsNumber(), Arr[1]->AsNumber());
					}
				}
			};
			auto ApplyBaseCam = [&](UCameraComponent* CamC)
			{
				if (!CamC) return;
				double Num = 0.0;
				bool bVal = false;
				FString S;
				if (AObj->TryGetNumberField(TEXT("FieldOfView"), Num)) CamC->SetFieldOfView(static_cast<float>(Num));
				if (AObj->TryGetNumberField(TEXT("AspectRatio"), Num)) CamC->SetAspectRatio(static_cast<float>(Num));
				if (AObj->TryGetBoolField(TEXT("bConstrainAspectRatio"), bVal)) CamC->SetConstraintAspectRatio(bVal);
				if (AObj->TryGetStringField(TEXT("ProjectionMode"), S))
					CamC->SetProjectionMode(static_cast<ECameraProjectionMode::Type>(ParseEnumVal(StaticEnum<ECameraProjectionMode::Type>(), S, CamC->ProjectionMode)));
				if (AObj->TryGetNumberField(TEXT("OrthoWidth"), Num)) CamC->SetOrthoWidth(static_cast<float>(Num));
				if (AObj->TryGetNumberField(TEXT("OrthoNearClipPlane"), Num)) CamC->SetOrthoNearClipPlane(static_cast<float>(Num));
				if (AObj->TryGetNumberField(TEXT("OrthoFarClipPlane"), Num)) CamC->SetOrthoFarClipPlane(static_cast<float>(Num));
				if (AObj->TryGetBoolField(TEXT("bUsePawnControlRotation"), bVal)) CamC->bUsePawnControlRotation = bVal;
				if (AObj->TryGetNumberField(TEXT("PostProcessBlendWeight"), Num)) CamC->PostProcessBlendWeight = static_cast<float>(Num);
				const TSharedPtr<FJsonObject>* PpObj = nullptr;
				if (AObj->TryGetObjectField(TEXT("PostProcessSettings"), PpObj) && PpObj && *PpObj)
					ApplyCamPpSettings(CamC->PostProcessSettings, *PpObj);
			};
			if (Type == TEXT("CineCamera"))
			{
				if (ACineCameraActor* Cam = EditorWorld->SpawnActor<ACineCameraActor>(ACineCameraActor::StaticClass(), SpawnTransform, SpawnParams))
				{
					Cam->SetActorLabel(Name);
					ApplyWorldPartitionMeta(Cam, AObj);
					if (UCineCameraComponent* CC = Cam->GetCineCameraComponent())
					{
						ApplyBaseCam(CC);
						double Num = 0.0;
						bool bVal = false;
						FString S;
						if (AObj->TryGetNumberField(TEXT("SensorWidth"), Num)) CC->Filmback.SensorWidth = static_cast<float>(Num);
						if (AObj->TryGetNumberField(TEXT("SensorHeight"), Num)) CC->Filmback.SensorHeight = static_cast<float>(Num);
						if (AObj->TryGetNumberField(TEXT("SqueezeFactor"), Num)) CC->LensSettings.SqueezeFactor = static_cast<float>(Num);
						if (AObj->TryGetNumberField(TEXT("MinFocalLength"), Num)) CC->LensSettings.MinFocalLength = static_cast<float>(Num);
						if (AObj->TryGetNumberField(TEXT("MaxFocalLength"), Num)) CC->LensSettings.MaxFocalLength = static_cast<float>(Num);
						if (AObj->TryGetNumberField(TEXT("MinFStop"), Num)) CC->LensSettings.MinFStop = static_cast<float>(Num);
						if (AObj->TryGetNumberField(TEXT("MaxFStop"), Num)) CC->LensSettings.MaxFStop = static_cast<float>(Num);
						if (AObj->TryGetNumberField(TEXT("DiaphragmBladeCount"), Num)) CC->LensSettings.DiaphragmBladeCount = static_cast<int32>(Num);
						if (AObj->TryGetNumberField(TEXT("CurrentFocalLength"), Num)) CC->CurrentFocalLength = static_cast<float>(Num);
						if (AObj->TryGetNumberField(TEXT("CurrentAperture"), Num)) CC->CurrentAperture = static_cast<float>(Num);
						if (AObj->TryGetStringField(TEXT("FocusMethod"), S))
							CC->FocusSettings.FocusMethod = static_cast<ECameraFocusMethod>(ParseEnumVal(StaticEnum<ECameraFocusMethod>(), S, static_cast<int64>(CC->FocusSettings.FocusMethod)));
						if (AObj->TryGetNumberField(TEXT("ManualFocusDistance"), Num)) CC->FocusSettings.ManualFocusDistance = static_cast<float>(Num);
						if (AObj->TryGetNumberField(TEXT("FocusOffset"), Num)) CC->FocusSettings.FocusOffset = static_cast<float>(Num);
						if (AObj->TryGetBoolField(TEXT("bSmoothFocusChanges"), bVal)) CC->FocusSettings.bSmoothFocusChanges = bVal;
						if (AObj->TryGetNumberField(TEXT("FocusSmoothingInterpSpeed"), Num)) CC->FocusSettings.FocusSmoothingInterpSpeed = static_cast<float>(Num);
					}
				}
			}
			else
			{
				if (ACameraActor* Cam = EditorWorld->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), SpawnTransform, SpawnParams))
				{
					Cam->SetActorLabel(Name);
					ApplyWorldPartitionMeta(Cam, AObj);
					ApplyBaseCam(Cam->GetCameraComponent());
				}
			}
		}
	}

	// Import Landscapes ("LND1" heightmap + weightmaps + layer info assets + material + shared RVT assets & volumes)
	int32 ImportedLandscapeCount = 0;
	TMap<FString, URuntimeVirtualTexture*> SharedRvtsByName;
	TMap<FString, FBox> RvtBoundsByName;
	TSet<UMaterialInterface*> PatchedRvtMaterials;

	auto ParseRvtMatType = [](const FString& MtStr) -> ERuntimeVirtualTextureMaterialType
	{
		if (MtStr.Contains(TEXT("WorldHeight"), ESearchCase::IgnoreCase)) return ERuntimeVirtualTextureMaterialType::WorldHeight;
		if (MtStr.Contains(TEXT("Mask4"), ESearchCase::IgnoreCase)) return ERuntimeVirtualTextureMaterialType::Mask4;
		if (MtStr.Contains(TEXT("Displacement"), ESearchCase::IgnoreCase)) return ERuntimeVirtualTextureMaterialType::Displacement;
		if (MtStr.Contains(TEXT("BaseColor_Normal_Specular_Mask_YCoCg"), ESearchCase::IgnoreCase)) return ERuntimeVirtualTextureMaterialType::BaseColor_Normal_Specular_Mask_YCoCg;
		if (MtStr.Contains(TEXT("BaseColor_Normal_Specular_YCoCg"), ESearchCase::IgnoreCase)) return ERuntimeVirtualTextureMaterialType::BaseColor_Normal_Specular_YCoCg;
		if (MtStr.Contains(TEXT("BaseColor_Normal_Roughness"), ESearchCase::IgnoreCase)) return ERuntimeVirtualTextureMaterialType::BaseColor_Normal_Roughness;
		if (MtStr.Contains(TEXT("BaseColor_Normal_Specular"), ESearchCase::IgnoreCase)) return ERuntimeVirtualTextureMaterialType::BaseColor_Normal_Specular;
		return ERuntimeVirtualTextureMaterialType::BaseColor;
	};

	auto GetOrCreateSharedRvt = [&](const TSharedPtr<FJsonObject>& RvtObj) -> URuntimeVirtualTexture*
	{
		FString RawRvtName;
		if (!RvtObj.IsValid() || !RvtObj->TryGetStringField(TEXT("Name"), RawRvtName) || RawRvtName.IsEmpty())
			return nullptr;
		const FString SafeRvtName = SanitizeAssetName(RawRvtName);
		if (URuntimeVirtualTexture** Found = SharedRvtsByName.Find(SafeRvtName))
			return *Found;

		FString RvtPkgPath;
		RvtObj->TryGetStringField(TEXT("PackagePath"), RvtPkgPath);
		const FString RvtFolder = PackagePathToDestFolder(RvtPkgPath, MapDestFolder + TEXT("/VirtualTextures"));
		const FString FullPkg = FString::Printf(TEXT("%s/%s"), *RvtFolder, *SafeRvtName);
		const FString FullObj = FString::Printf(TEXT("%s.%s"), *FullPkg, *SafeRvtName);
		URuntimeVirtualTexture* Rvt = LoadObject<URuntimeVirtualTexture>(nullptr, *FullObj);
		bool bCreated = false;
		if (!Rvt)
		{
			if (UPackage* Pkg = CreatePackage(*FullPkg))
			{
				Rvt = NewObject<URuntimeVirtualTexture>(Pkg, FName(*SafeRvtName), RF_Public | RF_Standalone | RF_Transactional);
				bCreated = (Rvt != nullptr);
			}
		}
		if (Rvt)
		{
			FString MtStr;
			RvtObj->TryGetStringField(TEXT("MaterialType"), MtStr);
			const uint8 MtVal = static_cast<uint8>(ParseRvtMatType(MtStr));
			if (FProperty* MtProp = FindFProperty<FProperty>(URuntimeVirtualTexture::StaticClass(), TEXT("MaterialType")))
				*MtProp->ContainerPtrToValuePtr<uint8>(Rvt) = MtVal;
			double Num = 0.0;
			if (RvtObj->TryGetNumberField(TEXT("TileCount"), Num))
				if (FIntProperty* P = FindFProperty<FIntProperty>(URuntimeVirtualTexture::StaticClass(), TEXT("TileCount")))
					P->SetPropertyValue_InContainer(Rvt, FMath::Clamp(static_cast<int32>(Num), 0, 12));
			if (RvtObj->TryGetNumberField(TEXT("TileSize"), Num))
				if (FIntProperty* P = FindFProperty<FIntProperty>(URuntimeVirtualTexture::StaticClass(), TEXT("TileSize")))
					P->SetPropertyValue_InContainer(Rvt, FMath::Clamp(static_cast<int32>(Num), 0, 4));
			if (RvtObj->TryGetNumberField(TEXT("TileBorderSize"), Num))
				if (FIntProperty* P = FindFProperty<FIntProperty>(URuntimeVirtualTexture::StaticClass(), TEXT("TileBorderSize")))
					P->SetPropertyValue_InContainer(Rvt, FMath::Clamp(static_cast<int32>(Num), 0, 4));
			bool bFlag = false;
			if (RvtObj->TryGetBoolField(TEXT("bCompressTextures"), bFlag))
				if (FBoolProperty* P = FindFProperty<FBoolProperty>(URuntimeVirtualTexture::StaticClass(), TEXT("bCompressTextures")))
					P->SetPropertyValue_InContainer(Rvt, bFlag);
			if (RvtObj->TryGetBoolField(TEXT("bClearTextures"), bFlag))
				if (FBoolProperty* P = FindFProperty<FBoolProperty>(URuntimeVirtualTexture::StaticClass(), TEXT("bClearTextures")))
					P->SetPropertyValue_InContainer(Rvt, bFlag);
			if (RvtObj->TryGetBoolField(TEXT("bSinglePhysicalSpace"), bFlag))
				if (FBoolProperty* P = FindFProperty<FBoolProperty>(URuntimeVirtualTexture::StaticClass(), TEXT("bSinglePhysicalSpace")))
					P->SetPropertyValue_InContainer(Rvt, bFlag);
			if (RvtObj->TryGetBoolField(TEXT("bAdaptive"), bFlag))
				if (FBoolProperty* P = FindFProperty<FBoolProperty>(URuntimeVirtualTexture::StaticClass(), TEXT("bAdaptive")))
					P->SetPropertyValue_InContainer(Rvt, bFlag);
			Rvt->PostEditChange();
			Rvt->MarkPackageDirty();
			if (bCreated)
			{
				FAssetRegistryModule::AssetCreated(Rvt);
				UEditorLoadingAndSavingUtils::SavePackages({ Rvt->GetOutermost() }, false);
			}
			SharedRvtsByName.Add(SafeRvtName, Rvt);
		}
		return Rvt;
	};

	const TArray<TSharedPtr<FJsonValue>>* LandscapesArr = nullptr;
	if (WObj->TryGetArrayField(TEXT("Landscapes"), LandscapesArr) && LandscapesArr)
	{
		for (const TSharedPtr<FJsonValue>& LVal : *LandscapesArr)
		{
			const TSharedPtr<FJsonObject> LObj = LVal->AsObject();
			if (!LObj.IsValid()) continue;

			FString BinPath;
			if (!LObj->TryGetStringField(TEXT("LandscapeBin"), BinPath) || BinPath.IsEmpty() || !FPaths::FileExists(BinPath))
				continue;

			TArray<uint8> Raw;
			if (!FFileHelper::LoadFileToArray(Raw, *BinPath) || Raw.Num() < 40)
				continue;

			const uint8* Ptr = Raw.GetData();
			int32 Cursor = 0;
			auto ReadI32 = [&]() -> int32
			{
				int32 V = 0;
				if (Cursor + 4 <= Raw.Num()) { FMemory::Memcpy(&V, Ptr + Cursor, 4); Cursor += 4; }
				return V;
			};
			auto ReadU32 = [&]() -> uint32
			{
				uint32 V = 0;
				if (Cursor + 4 <= Raw.Num()) { FMemory::Memcpy(&V, Ptr + Cursor, 4); Cursor += 4; }
				return V;
			};
			auto ReadF32 = [&]() -> float
			{
				float V = 0.f;
				if (Cursor + 4 <= Raw.Num()) { FMemory::Memcpy(&V, Ptr + Cursor, 4); Cursor += 4; }
				return V;
			};

			const uint32 Magic = ReadU32();
			if (Magic != 0x31444E4Cu) // "LND1"
			{
				UE_LOG(LogUExplorerImporter, Warning, TEXT("Invalid landscape magic in '%s'"), *BinPath);
				continue;
			}

			const int32 MinX = ReadI32();
			const int32 MinY = ReadI32();
			const int32 MaxX = ReadI32();
			const int32 MaxY = ReadI32();
			const int32 NumSubsections = ReadI32();
			const int32 SubsectionSizeQuads = ReadI32();
			const int32 Width = ReadI32();
			const int32 Height = ReadI32();
			const int32 LayerCount = ReadI32();

			const int64 SampleCount = static_cast<int64>(Width) * static_cast<int64>(Height);
			if (Width <= 1 || Height <= 1 || NumSubsections <= 0 || SubsectionSizeQuads <= 0 || LayerCount < 0 ||
				SampleCount <= 0 || SampleCount > MAX_int32 ||
				Cursor + SampleCount * 2 > Raw.Num())
			{
				UE_LOG(LogUExplorerImporter, Warning, TEXT("Invalid landscape dimensions %dx%d in '%s'"), Width, Height, *BinPath);
				continue;
			}

			TArray<uint16> HeightData;
			HeightData.SetNumUninitialized(static_cast<int32>(SampleCount));
			FMemory::Memcpy(HeightData.GetData(), Ptr + Cursor, static_cast<size_t>(SampleCount * 2));
			Cursor += static_cast<int32>(SampleCount * 2);

			uint16 MinH = 65535, MaxH = 0;
			for (uint16 H : HeightData) { MinH = FMath::Min(MinH, H); MaxH = FMath::Max(MaxH, H); }

			FString LandName = SanitizeAssetName(LObj->GetStringField(TEXT("Name")));
			if (LandName.IsEmpty()) LandName = TEXT("ImportedLandscape");
			FString LandPkgPath;
			LObj->TryGetStringField(TEXT("PackagePath"), LandPkgPath);
			const FString LayerDestFolder = PackagePathToDestFolder(LandPkgPath, MapDestFolder) + TEXT("/LandscapeLayers");

			TArray<FLandscapeImportLayerInfo> ImportLayers;
			ImportLayers.Reserve(FMath::Max(0, LayerCount));
			for (int32 li = 0; li < LayerCount; ++li)
			{
				const int32 NameLen = ReadI32();
				if (NameLen < 0 || static_cast<int64>(Cursor) + NameLen + 16 + SampleCount > Raw.Num())
					break;
				FUTF8ToTCHAR Conv(reinterpret_cast<const ANSICHAR*>(Ptr + Cursor), NameLen);
				const FString LayerName(Conv.Length(), Conv.Get());
				Cursor += NameLen;

				const float DR = ReadF32(), DG = ReadF32(), DB = ReadF32(), DA = ReadF32();
				if (Cursor + SampleCount > Raw.Num())
					break;
				const FString SafeLayerName = SanitizeAssetName(LayerName);
				const FString LayerAssetPkg = FString::Printf(TEXT("%s/LI_%s_%s"), *LayerDestFolder, *LandName, *SafeLayerName);
				const FString LayerObjName = FString::Printf(TEXT("LI_%s_%s"), *LandName, *SafeLayerName);

				ULandscapeLayerInfoObject* LayerInfo = LoadObject<ULandscapeLayerInfoObject>(nullptr, *(LayerAssetPkg + TEXT(".") + LayerObjName));
				if (!LayerInfo)
				{
					UPackage* LayerPkg = CreatePackage(*LayerAssetPkg);
					if (LayerPkg)
					{
						LayerInfo = NewObject<ULandscapeLayerInfoObject>(LayerPkg, FName(*LayerObjName), RF_Public | RF_Standalone | RF_Transactional);
#if UE_VERSION_OLDER_THAN(5, 7, 0)
						LayerInfo->LayerName = FName(*LayerName);
						LayerInfo->LayerUsageDebugColor = FLinearColor(DR, DG, DB, DA);
#else
						LayerInfo->SetLayerName(FName(*LayerName), false);
						LayerInfo->SetLayerUsageDebugColor(FLinearColor(DR, DG, DB, DA), false, EPropertyChangeType::ValueSet);
#endif
						LayerInfo->MarkPackageDirty();
						FAssetRegistryModule::AssetCreated(LayerInfo);
						UEditorLoadingAndSavingUtils::SavePackages({ LayerPkg }, false);
					}
				}

				FLandscapeImportLayerInfo Entry{ FName(*LayerName) };
				Entry.LayerInfo = LayerInfo;
				Entry.LayerData.SetNumUninitialized(static_cast<int32>(SampleCount));
				FMemory::Memcpy(Entry.LayerData.GetData(), Ptr + Cursor, static_cast<size_t>(SampleCount));
				Cursor += static_cast<int32>(SampleCount);
				ImportLayers.Add(MoveTemp(Entry));
			}

			FVector Loc = FVector::ZeroVector;
			FRotator Rot = FRotator::ZeroRotator;
			FVector Scale(100.0, 100.0, 100.0);
			ParseTransformFromJson(LObj, Loc, Rot, Scale);
			FActorSpawnParameters LSpawn;
			LSpawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

			ALandscape* Landscape = EditorWorld->SpawnActor<ALandscape>(ALandscape::StaticClass(), FTransform(Rot, Loc, Scale), LSpawn);
			if (!Landscape) continue;

			Landscape->SetActorLabel(LandName);
			FString LandMatJson;
			if (LObj->TryGetStringField(TEXT("LandscapeMaterialJson"), LandMatJson) && !LandMatJson.IsEmpty())
			{
				if (UMaterialInterface* LandMat = ImportMaterialFromJson(LandMatJson))
				{
					Landscape->LandscapeMaterial = LandMat;
				}
			}

			const FGuid LandGuid = FGuid::NewGuid();
			TMap<FGuid, TArray<uint16>> HeightMapByLayer;
			HeightMapByLayer.Add(FGuid(), MoveTemp(HeightData));
			TMap<FGuid, TArray<FLandscapeImportLayerInfo>> MaterialLayersByLayer;
			MaterialLayersByLayer.Add(FGuid(), MoveTemp(ImportLayers));

			Landscape->Import(
				LandGuid,
				MinX, MinY, MaxX, MaxY,
				NumSubsections, SubsectionSizeQuads,
				HeightMapByLayer,
				nullptr,
				MaterialLayersByLayer,
				ELandscapeImportAlphamapType::Additive,
				TArrayView<const FLandscapeLayer>());

			if (ULandscapeInfo* LandInfo = Landscape->CreateLandscapeInfo())
			{
				LandInfo->UpdateLayerInfoMap(Landscape);
			}

			const FBox LandWorldBox(
				Loc + FVector(MinX * Scale.X, MinY * Scale.Y, (static_cast<double>(MinH) - 32768.0) * (1.0 / 128.0) * Scale.Z),
				Loc + FVector(MaxX * Scale.X, MaxY * Scale.Y, (static_cast<double>(MaxH) - 32768.0) * (1.0 / 128.0) * Scale.Z));
			const TArray<TSharedPtr<FJsonValue>>* RvtArr = nullptr;
			if (LObj->TryGetArrayField(TEXT("RuntimeVirtualTextures"), RvtArr) && RvtArr)
			{
				for (const TSharedPtr<FJsonValue>& RVal : *RvtArr)
				{
					const TSharedPtr<FJsonObject> RObj = RVal.IsValid() ? RVal->AsObject() : nullptr;
					if (URuntimeVirtualTexture* Rvt = GetOrCreateSharedRvt(RObj))
					{
						Landscape->RuntimeVirtualTextures.AddUnique(Rvt);
						const FString Key = Rvt->GetName();
						if (FBox* ExistingBox = RvtBoundsByName.Find(Key))
							*ExistingBox += LandWorldBox;
						else
							RvtBoundsByName.Add(Key, LandWorldBox);
					}
				}
				if (Landscape->RuntimeVirtualTextures.Num() > 0)
				{
					Landscape->VirtualTextureRenderPassType = ERuntimeVirtualTextureMainPassType::Always;
				}
			}

			if (Landscape->LandscapeMaterial && Landscape->RuntimeVirtualTextures.Num() > 0 && !PatchedRvtMaterials.Contains(Landscape->LandscapeMaterial))
			{
				PatchedRvtMaterials.Add(Landscape->LandscapeMaterial);
				if (UMaterial* BaseMat = Landscape->LandscapeMaterial->GetMaterial())
				{
					bool bRebindChanged = false;
					for (UMaterialExpression* Expr : BaseMat->GetExpressions())
					{
						if (UMaterialExpressionRuntimeVirtualTextureSample* RvtSample = Cast<UMaterialExpressionRuntimeVirtualTextureSample>(Expr))
						{
							if (!RvtSample->VirtualTexture || RvtSample->VirtualTexture->GetName().StartsWith(TEXT("DefaultRVT")))
							{
								const bool bWantHeight = (RvtSample->MaterialType == ERuntimeVirtualTextureMaterialType::WorldHeight ||
								                          RvtSample->MaterialType == ERuntimeVirtualTextureMaterialType::BaseColor);
								for (URuntimeVirtualTexture* Cand : Landscape->RuntimeVirtualTextures)
								{
									if (!Cand) continue;
									if (Cand->GetMaterialType() == RvtSample->MaterialType ||
									    (bWantHeight && Cand->GetMaterialType() == ERuntimeVirtualTextureMaterialType::WorldHeight) ||
									    (!bWantHeight && Cand->GetMaterialType() != ERuntimeVirtualTextureMaterialType::WorldHeight))
									{
										RvtSample->VirtualTexture = Cand;
										bRebindChanged = true;
										break;
									}
								}
							}
						}
					}
					if (bRebindChanged)
					{
						BaseMat->PostEditChange();
						BaseMat->MarkPackageDirty();
					}
				}
			}

			Landscape->RecreateComponentsState();
			++ImportedLandscapeCount;
			UE_LOG(LogUExplorerImporter, Display, TEXT("Imported Landscape '%s' (%dx%d, %d layers, %d RVTs)"), *LandName, Width, Height, LayerCount, Landscape->RuntimeVirtualTextures.Num());
		}

		for (const auto& Pair : SharedRvtsByName)
		{
			URuntimeVirtualTexture* Rvt = Pair.Value;
			if (!Rvt) continue;
			const FBox* Bounds = RvtBoundsByName.Find(Pair.Key);
			if (!Bounds || !Bounds->IsValid) continue;
			FVector BMin = Bounds->Min;
			FVector BMax = Bounds->Max;
			BMin.Z -= 5000.0;
			BMax.Z += 5000.0;
			const FVector BSize = (BMax - BMin).ComponentMax(FVector(1000.0, 1000.0, 10000.0));
			FActorSpawnParameters VSpawn;
			VSpawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (ARuntimeVirtualTextureVolume* Vol = EditorWorld->SpawnActor<ARuntimeVirtualTextureVolume>(ARuntimeVirtualTextureVolume::StaticClass(), FTransform(FRotator::ZeroRotator, BMin, BSize), VSpawn))
			{
				Vol->SetActorLabel(TEXT("RVTVolume_") + Pair.Key);
				if (Vol->VirtualTextureComponent)
				{
					Vol->VirtualTextureComponent->SetVirtualTexture(Rvt);
				}
				UE_LOG(LogUExplorerImporter, Display, TEXT("Spawned RVT Volume '%s' min=%s size=%s"), *Pair.Key, *BMin.ToString(), *BSize.ToString());
			}
		}
	}

	UEditorLoadingAndSavingUtils::SaveMap(EditorWorld, MapAssetPath);

	// Convert to UE 5.9 World Partition (OFPA) if the source world used World Partition
	bool bConvertedWp = false;
	const TSharedPtr<FJsonObject>* WpObj = nullptr;
	if (WObj->TryGetObjectField(TEXT("WorldPartition"), WpObj) && WpObj && WpObj->IsValid())
	{
		bool bIsPartitioned = false;
		(*WpObj)->TryGetBoolField(TEXT("IsPartitioned"), bIsPartitioned);
		if (bIsPartitioned && !EditorWorld->GetWorldPartition())
		{
			FWorldPartitionConverter::FParameters WpParams;
			WpParams.bConvertSubLevels = true;
			WpParams.bEnableStreaming = true;
			WpParams.bEnableLoadingInEditor = true;
			WpParams.bUseActorFolders = true;
			bConvertedWp = FWorldPartitionConverter::Convert(EditorWorld, WpParams);
			if (bConvertedWp)
			{
				UEditorLoadingAndSavingUtils::SaveMap(EditorWorld, MapAssetPath);
				UE_LOG(LogUExplorerImporter, Display, TEXT("Converted map '%s' to World Partition"), *MapAssetPath);
			}
		}
	}

	UE_LOG(LogUExplorerImporter, Display, TEXT("Saved imported world to new map '%s' (%d actors, %d landscapes, WP=%d)"), *MapAssetPath, Actors->Num(), ImportedLandscapeCount, bConvertedWp ? 1 : 0);
	FocusAssetInContentBrowser(MapAssetPath, SafeWorldName);
	return true;
}

void FUExplorerAssetImporter::FocusAssetInContentBrowser(const FString& PackageName, const FString& AssetName)
{
	if (PackageName.IsEmpty() || AssetName.IsEmpty()) return;
	// Content Browser sync needs the AssetTools/ContentBrowser editors and a live
	// Slate application. Commandlets and -nullrhi/-unattended runs have none, and
	// the ticker fires after the caller returns (asserting in Slate/AssetTools, as
	// reproduced on UE 5.7 headless world import).
	if (IsRunningCommandlet() || !FSlateApplication::IsInitialized())
	{
		return;
	}
	const FString CleanPkg = PackageName.Contains(TEXT(".")) ? PackageName.Left(PackageName.Find(TEXT("."))) : PackageName;
	const FString SoftPathStr = FString::Printf(TEXT("%s.%s"), *CleanPkg, *AssetName);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([SoftPathStr](float)
	{
		if (IsRunningCommandlet() || !FSlateApplication::IsInitialized())
			return false;
		if (!FModuleManager::Get().IsModuleLoaded(TEXT("ContentBrowser")))
			return false;
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		const FAssetData Data = Registry.GetAssetByObjectPath(FSoftObjectPath(SoftPathStr));
		if (Data.IsValid())
		{
			FContentBrowserModule& CB = FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser"));
			CB.Get().SyncBrowserToAssets({ Data }, /*bAllowLockedBrowsers=*/false, /*bFocusContentBrowser=*/true);
		}
		return false;
	}), 0.05f);
}

namespace
{
	bool WritePcmWavFile(const FString& OutWavPath, const TArray<uint8>& PcmData, int32 SampleRate, int32 NumChannels)
	{
		if (PcmData.Num() == 0 || SampleRate <= 0 || NumChannels <= 0) return false;
		const uint16 BitsPerSample = 16;
		const uint16 BlockAlign = static_cast<uint16>(NumChannels * (BitsPerSample / 8));
		const uint32 ByteRate = static_cast<uint32>(SampleRate) * BlockAlign;
		const uint32 DataSize = static_cast<uint32>(PcmData.Num());
		const uint32 RiffSize = 36 + DataSize;

		TArray<uint8> Wav;
		Wav.Reserve(44 + PcmData.Num());
		auto AppendBytes = [&](const void* Ptr, int32 Len)
		{
			const int32 Pos = Wav.AddUninitialized(Len);
			FMemory::Memcpy(Wav.GetData() + Pos, Ptr, Len);
		};
		auto AppendU16 = [&](uint16 V) { AppendBytes(&V, 2); };
		auto AppendU32 = [&](uint32 V) { AppendBytes(&V, 4); };

		AppendBytes("RIFF", 4);
		AppendU32(RiffSize);
		AppendBytes("WAVE", 4);
		AppendBytes("fmt ", 4);
		AppendU32(16); // PCM fmt chunk size
		AppendU16(1);  // PCM format
		AppendU16(static_cast<uint16>(NumChannels));
		AppendU32(static_cast<uint32>(SampleRate));
		AppendU32(ByteRate);
		AppendU16(BlockAlign);
		AppendU16(BitsPerSample);
		AppendBytes("data", 4);
		AppendU32(DataSize);
		AppendBytes(PcmData.GetData(), PcmData.Num());

		return FFileHelper::SaveArrayToFile(Wav, *OutWavPath);
	}
}

bool FUExplorerAssetImporter::DecodeAudioFileToPcm(const FString& AudioFilePath, const FString& Format, TArray<uint8>& OutPcmData, int32& OutSampleRate, int32& OutNumChannels)
{
	OutPcmData.Reset();
	OutSampleRate = 0;
	OutNumChannels = 0;

	TArray<uint8> RawBytes;
	if (!FFileHelper::LoadFileToArray(RawBytes, *AudioFilePath) || RawBytes.Num() < 12)
	{
		return false;
	}

	// Fast path: standard uncompressed RIFF PCM WAV
	if (RawBytes.Num() >= 44 &&
	    FMemory::Memcmp(RawBytes.GetData(), "RIFF", 4) == 0 &&
	    FMemory::Memcmp(RawBytes.GetData() + 8, "WAVE", 4) == 0)
	{
		FWaveModInfo WaveInfo;
		if (WaveInfo.ReadWaveInfo(RawBytes.GetData(), RawBytes.Num()) &&
		    WaveInfo.pFormatTag && *WaveInfo.pFormatTag == 1 &&
		    WaveInfo.pSamplesPerSec && WaveInfo.pChannels &&
		    WaveInfo.SampleDataStart && WaveInfo.SampleDataSize > 0)
		{
			OutSampleRate = static_cast<int32>(*WaveInfo.pSamplesPerSec);
			OutNumChannels = static_cast<int32>(*WaveInfo.pChannels);
			OutPcmData.Append(WaveInfo.SampleDataStart, static_cast<int32>(WaveInfo.SampleDataSize));
			return true;
		}
	}

	// Compressed formats (BINKA, OGG, OPUS, ADPCM, etc.) via UE's built-in IAudioInfoFactoryRegistry
	TArray<FName> CandidateFormats;
	const FString UpperFmt = Format.ToUpper();
	if (!UpperFmt.IsEmpty()) CandidateFormats.AddUnique(FName(*UpperFmt));
	if (UpperFmt == TEXT("OGG") || UpperFmt == TEXT("VORBIS"))
	{
		CandidateFormats.AddUnique(FName(TEXT("OGG")));
		CandidateFormats.AddUnique(FName(TEXT("VORBIS")));
	}
	if (UpperFmt == TEXT("WAV") || UpperFmt == TEXT("ADPCM") || UpperFmt == TEXT("PCM"))
	{
		CandidateFormats.AddUnique(FName(TEXT("ADPCM")));
		CandidateFormats.AddUnique(FName(TEXT("PCM")));
	}
	if (UpperFmt == TEXT("BINKA"))
	{
		CandidateFormats.AddUnique(FName(TEXT("BINKA")));
	}
	if (UpperFmt == TEXT("OPUS"))
	{
		CandidateFormats.AddUnique(FName(TEXT("OPUS")));
	}

	TUniquePtr<ICompressedAudioInfo> AudioInfo;
	for (const FName FmtName : CandidateFormats)
	{
		if (ICompressedAudioInfo* Created = IAudioInfoFactoryRegistry::Get().Create(FmtName))
		{
			AudioInfo.Reset(Created);
			break;
		}
	}
	if (!AudioInfo.IsValid())
	{
		UE_LOG(LogUExplorerImporter, Warning, TEXT("DecodeAudioFileToPcm: no UE decoder registered for format '%s'"), *Format);
		return false;
	}

	FSoundQualityInfo QualityInfo;
	if (!AudioInfo->ReadCompressedInfo(RawBytes.GetData(), static_cast<uint32>(RawBytes.Num()), &QualityInfo))
	{
		UE_LOG(LogUExplorerImporter, Warning, TEXT("DecodeAudioFileToPcm: ReadCompressedInfo failed for '%s' (format='%s')"), *AudioFilePath, *Format);
		return false;
	}

	OutSampleRate = static_cast<int32>(QualityInfo.SampleRate);
	OutNumChannels = static_cast<int32>(QualityInfo.NumChannels);
	if (OutSampleRate <= 0 || OutNumChannels <= 0)
	{
		return false;
	}

	if (QualityInfo.SampleDataSize > 0 && QualityInfo.SampleDataSize <= 64 * 1024 * 1024)
	{
		OutPcmData.SetNumUninitialized(static_cast<int32>(QualityInfo.SampleDataSize));
		AudioInfo->ReadCompressedData(OutPcmData.GetData(), /*bLooping=*/false, QualityInfo.SampleDataSize);
		return OutPcmData.Num() > 0;
	}

	// Fallback chunked read if SampleDataSize wasn't reported upfront
	constexpr uint32 ChunkBytes = 65536;
	constexpr int32 MaxTotalBytes = 64 * 1024 * 1024;
	TArray<uint8> Chunk;
	Chunk.SetNumUninitialized(ChunkBytes);
	while (OutPcmData.Num() < MaxTotalBytes)
	{
		const bool bFinished = AudioInfo->ReadCompressedData(Chunk.GetData(), /*bLooping=*/false, ChunkBytes);
		OutPcmData.Append(Chunk);
		if (bFinished) break;
	}
	return OutPcmData.Num() > 0;
}

USoundWave* FUExplorerAssetImporter::ImportSoundFromJson(const FString& SoundJsonPath)
{
	TSharedPtr<FJsonObject> Root = LoadJsonObjectFromFile(SoundJsonPath);
	if (!Root.IsValid()) return nullptr;

	const FString SoundName   = SanitizeAssetName(Root->GetStringField(TEXT("SoundName")));
	const FString PackagePath = Root->GetStringField(TEXT("PackagePath"));
	const FString AudioFile   = Root->GetStringField(TEXT("AudioFile"));
	const FString AudioFormat = Root->GetStringField(TEXT("AudioFormat"));

	if (AudioFile.IsEmpty() || !FPaths::FileExists(AudioFile))
	{
		UE_LOG(LogUExplorerImporter, Warning, TEXT("ImportSoundFromJson: missing audio file '%s'"), *AudioFile);
		return nullptr;
	}

	const FString DestFolder = PackagePathToDestFolder(PackagePath, TEXT("/Game/UExplorer/Sounds"));
	const FString FullAssetPath = FString::Printf(TEXT("%s/%s.%s"), *DestFolder, *SoundName, *SoundName);
	if (USoundWave* Existing = LoadObject<USoundWave>(nullptr, *FullAssetPath))
	{
		return Existing;
	}

	// Ensure we have a standard 16-bit PCM .wav file for USoundFactory / AutomatedAssetImportData
	FString WavToImport = AudioFile;
	bool bNeedsDecode = !AudioFormat.Equals(TEXT("WAV"), ESearchCase::IgnoreCase);
	if (!bNeedsDecode)
	{
		TArray<uint8> HeaderCheck;
		if (FFileHelper::LoadFileToArray(HeaderCheck, *AudioFile))
		{
			FWaveModInfo Info;
			if (!Info.ReadWaveInfo(HeaderCheck.GetData(), HeaderCheck.Num()) || !Info.pFormatTag || *Info.pFormatTag != 1)
			{
				bNeedsDecode = true;
			}
		}
	}

	if (bNeedsDecode)
	{
		TArray<uint8> PcmData;
		int32 SampleRate = 0, NumChannels = 0;
		if (!DecodeAudioFileToPcm(AudioFile, AudioFormat, PcmData, SampleRate, NumChannels))
		{
			UE_LOG(LogUExplorerImporter, Warning, TEXT("ImportSoundFromJson: failed to decode '%s' (%s) to PCM WAV"), *AudioFile, *AudioFormat);
			return nullptr;
		}
		WavToImport = FPaths::Combine(FPaths::GetPath(AudioFile), SoundName + TEXT("_decoded.wav"));
		if (!WritePcmWavFile(WavToImport, PcmData, SampleRate, NumChannels))
		{
			return nullptr;
		}
	}

	IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
	UAutomatedAssetImportData* ImportData = NewObject<UAutomatedAssetImportData>();
	ImportData->bReplaceExisting = true;
	ImportData->DestinationPath = DestFolder;
	ImportData->Filenames.Add(WavToImport);

	FScopedDisableInterchangeBrowserSync ScopeDisableBrowserSync;
	TArray<UObject*> Imported = AssetTools.ImportAssetsAutomated(ImportData);
	for (UObject* Obj : Imported)
	{
		if (USoundWave* Wave = Cast<USoundWave>(Obj))
		{
			// Rename if we imported from "<SoundName>_decoded.wav" so the asset keeps its exact 1:1 pak name
			if (Wave->GetName() != SoundName)
			{
				const FString DesiredPkgPath = DestFolder + TEXT("/") + SoundName;
				UPackage* DesiredPkg = CreatePackage(*DesiredPkgPath);
				if (DesiredPkg)
				{
					Wave->Rename(*SoundName, DesiredPkg, REN_DontCreateRedirectors | REN_NonTransactional);
				}
			}
			Wave->MarkPackageDirty();
			FAssetRegistryModule::AssetCreated(Wave);
			UEditorLoadingAndSavingUtils::SavePackages({ Wave->GetOutermost() }, false);
			UE_LOG(LogUExplorerImporter, Display, TEXT("Imported SoundWave '%s' -> %s"), *SoundName, *Wave->GetPathName());
			return Wave;
		}
	}
	return nullptr;
}

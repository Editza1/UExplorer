#include "UExplorerAssetImporter.h"
#include "AudioDecompress.h"
#include "Components/DecalComponent.h"
#include "Engine/DecalActor.h"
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
#include "Materials/MaterialExpressionComment.h"
#include "MaterialEditingLibrary.h"
#include "NiagaraSystem.h"
#include "NiagaraEmitter.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraMeshRendererProperties.h"
#include "NiagaraLightRendererProperties.h"
#include "NiagaraSystemFactoryNew.h"
#include "NiagaraEditorUtilities.h"
#include "NiagaraGraph.h"
#include "NiagaraNodeOutput.h"
#include "NiagaraNodeFunctionCall.h"
#include "NiagaraNodeAssignment.h"
#include "NiagaraScriptSource.h"
#include "NiagaraDataInterfaceCurve.h"
#include "NiagaraDataInterfaceColorCurve.h"
#include "NiagaraDataInterfaceVectorCurve.h"
#include "ViewModels/Stack/NiagaraStackGraphUtilities.h"
#include "ViewModels/Stack/NiagaraParameterHandle.h"
#include "EdGraphSchema_Niagara.h"
#include "Engine/Texture2D.h"
#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/PointLight.h"
#include "Engine/SpotLight.h"
#include "Engine/RectLight.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SCS_Node.h"
#include "Kismet2/KismetEditorUtilities.h"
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
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonReader.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogUExplorerImporter, Log, All);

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
		return ImportMaterialFromJson((*FilesObj)->GetStringField(TEXT("MaterialJson")), /*bForceRebuild=*/true) != nullptr;
	}
	if (Kind.Equals(TEXT("MaterialFunction"), ESearchCase::IgnoreCase))
	{
		return ImportMaterialFunctionFromJson((*FilesObj)->GetStringField(TEXT("MaterialFunctionJson")), /*bForceRebuild=*/true) != nullptr;
	}
	if (Kind.Equals(TEXT("StaticMesh"), ESearchCase::IgnoreCase))
	{
		return ImportStaticMeshFromJson((*FilesObj)->GetStringField(TEXT("MeshJson"))) != nullptr;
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
	if (Kind.Equals(TEXT("Sound"), ESearchCase::IgnoreCase))
	{
		return ImportSoundFromJson((*FilesObj)->GetStringField(TEXT("SoundJson"))) != nullptr;
	}
	if (Kind.Equals(TEXT("Texture"), ESearchCase::IgnoreCase) || Kind.Equals(TEXT("TextureCube"), ESearchCase::IgnoreCase))
	{
		return ImportTextureFromJson((*FilesObj)->GetStringField(TEXT("TextureJson"))) != nullptr;
	}

	UE_LOG(LogUExplorerImporter, Warning, TEXT("Unhandled AssetKind in manifest: %s"), *Kind);
	return false;
}

UTexture2D* FUExplorerAssetImporter::ImportTexturePng(const FString& PngFilePath, const FString& DestFolder, bool bIsNormalMap, bool bIsMask)
{
	if (!FPaths::FileExists(PngFilePath))
	{
		return nullptr;
	}

	const FString AssetName = SanitizeAssetName(FPaths::GetBaseFilename(PngFilePath));
	const FString FullAssetPath = FString::Printf(TEXT("%s/%s.%s"), *DestFolder, *AssetName, *AssetName);
	if (UTexture2D* Existing = LoadObject<UTexture2D>(nullptr, *FullAssetPath))
	{
		return Existing;
	}

	IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
	UAutomatedAssetImportData* ImportData = NewObject<UAutomatedAssetImportData>();
	ImportData->bReplaceExisting = true;
	ImportData->DestinationPath = DestFolder;
	ImportData->Filenames.Add(PngFilePath);

	TArray<UObject*> Imported = AssetTools.ImportAssetsAutomated(ImportData);
	for (UObject* Obj : Imported)
	{
		if (UTexture2D* Tex = Cast<UTexture2D>(Obj))
		{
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
			Tex->PostEditChange();
			return Tex;
		}
	}
	return nullptr;
}

UTexture* FUExplorerAssetImporter::ImportTextureFromJson(const FString& TextureJsonPath)
{
	TSharedPtr<FJsonObject> Root = LoadJsonObjectFromFile(TextureJsonPath);
	if (!Root.IsValid()) return nullptr;

	const FString TexName     = SanitizeAssetName(Root->GetStringField(TEXT("TextureName")));
	const FString PackagePath = Root->GetStringField(TEXT("PackagePath"));
	const FString ImageFile   = Root->GetStringField(TEXT("ImageFile"));
	const FString CompStr     = Root->GetStringField(TEXT("CompressionSettings"));
	bool bSRGB = true;
	Root->TryGetBoolField(TEXT("SRGB"), bSRGB);
	bool bIsCube = false;
	Root->TryGetBoolField(TEXT("IsCube"), bIsCube);
	bool bIsVirtual = false;
	Root->TryGetBoolField(TEXT("IsVirtualTexture"), bIsVirtual);

	if (ImageFile.IsEmpty() || !FPaths::FileExists(ImageFile))
	{
		return nullptr;
	}

	const FString DestFolder = PackagePathToDestFolder(PackagePath, TEXT("/Game/UExplorer/Textures"));
	const FString FullPath = FString::Printf(TEXT("%s/%s.%s"), *DestFolder, *TexName, *TexName);
	if (UTexture* Existing = LoadObject<UTexture>(nullptr, *FullPath))
	{
		return Existing;
	}

	const bool bIsNormal = CompStr.Contains(TEXT("Normalmap")) || TexName.Contains(TEXT("Normal")) || TexName.EndsWith(TEXT("_N"));
	const bool bIsMask   = !bIsNormal && (CompStr.Contains(TEXT("Masks")) || TexName.Contains(TEXT("_S")) || TexName.Contains(TEXT("Mask")) || TexName.Contains(TEXT("ORM")));

	UTexture2D* Tex = ImportTexturePng(ImageFile, DestFolder, bIsNormal, bIsMask);
	if (!Tex) return nullptr;

	Tex->SRGB = bIsNormal || bIsMask ? false : bSRGB;
	auto ParseAddress = [](const FString& S) -> TextureAddress
	{
		if (S.Contains(TEXT("Clamp"))) return TA_Clamp;
		if (S.Contains(TEXT("Mirror"))) return TA_Mirror;
		return TA_Wrap;
	};
	FString AddrXStr, AddrYStr, FilterStr;
	if (Root->TryGetStringField(TEXT("AddressX"), AddrXStr) && !AddrXStr.IsEmpty())
		Tex->AddressX = ParseAddress(AddrXStr);
	if (Root->TryGetStringField(TEXT("AddressY"), AddrYStr) && !AddrYStr.IsEmpty())
		Tex->AddressY = ParseAddress(AddrYStr);
	if (Root->TryGetStringField(TEXT("Filter"), FilterStr) && !FilterStr.IsEmpty())
	{
		if (FilterStr.Contains(TEXT("Nearest"))) Tex->Filter = TF_Nearest;
		else if (FilterStr.Contains(TEXT("Bilinear"))) Tex->Filter = TF_Bilinear;
		else if (FilterStr.Contains(TEXT("Trilinear"))) Tex->Filter = TF_Trilinear;
	}
	if (bIsVirtual)
	{
		Tex->VirtualTextureStreaming = true;
	}
	if (bIsCube)
	{
		// Preserve cubemap metadata & HDR/lat-long settings cleanly on the imported texture
		Tex->MipGenSettings = TMGS_NoMipmaps;
	}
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
	UEditorLoadingAndSavingUtils::SavePackages({ MF->GetOutermost() }, false);

	UE_LOG(LogUExplorerImporter, Log, TEXT("Imported UMaterialFunction '%s' -> %s (%d expressions)"),
		*AssetName, *FullPath, MF->GetExpressions().Num());
	return MF;
}

UMaterialInterface* FUExplorerAssetImporter::ImportMaterialFromJson(const FString& MaterialJsonPath, bool bForceRebuild)
{
	TSharedPtr<FJsonObject> MatObj = LoadJsonObjectFromFile(MaterialJsonPath);
	if (!MatObj.IsValid())
	{
		return nullptr;
	}

	const FString RawName = MatObj->GetStringField(TEXT("Name"));
	FString AssetName = SanitizeAssetName(RawName);
	bool bIsMid = false;
	MatObj->TryGetBoolField(TEXT("IsMaterialInstanceDynamic"), bIsMid);
	if ((bIsMid || RawName.StartsWith(TEXT("MaterialInstanceDynamic"), ESearchCase::IgnoreCase)))
	{
		// Ensure unique asset name per MID even if an older export didn't hash PackagePath
		FString PkgPath;
		if (!MatObj->TryGetStringField(TEXT("PackagePath"), PkgPath) || PkgPath.IsEmpty())
			PkgPath = MaterialJsonPath;
		const int32 LastUnderscore = AssetName.Find(TEXT("_"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
		const bool bAlreadyHasHex8 = (LastUnderscore != INDEX_NONE && AssetName.Len() - LastUnderscore - 1 == 8);
		if (!bAlreadyHasHex8)
		{
			uint32 Hash = 2166136261u;
			for (int32 ci = 0; ci < PkgPath.Len(); ++ci)
			{
				Hash ^= static_cast<uint32>(PkgPath[ci]);
				Hash *= 16777619u;
			}
			AssetName = FString::Printf(TEXT("%s_%08X"), *AssetName, Hash);
		}
	}
	FString MatPkgPath;
	MatObj->TryGetStringField(TEXT("PackagePath"), MatPkgPath);
	const FString DestFolder = PackagePathToDestFolder(MatPkgPath, TEXT("/Game/UExplorer/Materials"));
	const FString FallbackTexDestFolder = TEXT("/Game/UExplorer/Textures");
	const FString FullPath = FString::Printf(TEXT("%s/%s.%s"), *DestFolder, *AssetName, *AssetName);

	UMaterialInterface* Existing = LoadObject<UMaterialInterface>(nullptr, *FullPath);
	if (Existing && !bForceRebuild)
	{
		return Existing;
	}

	// 1. Import all referenced PNG textures
	TMap<FString, UTexture2D*> ImportedTextures;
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

	const TSharedPtr<FJsonObject>* TexturesObj = nullptr;
	if (MatObj->TryGetObjectField(TEXT("Textures"), TexturesObj) && TexturesObj)
	{
		for (const auto& Pair : (*TexturesObj)->Values)
		{
			const FString TexName(Pair.Key);
			const FString PngPath = Pair.Value->AsString();
			FString TexPkgPath;
			if (TexPathsObj && (*TexPathsObj).IsValid())
			{
				(*TexPathsObj)->TryGetStringField(TexName, TexPkgPath);
			}
			const FString TexDestFolder = PackagePathToDestFolder(TexPkgPath, FallbackTexDestFolder);

			TSharedPtr<FJsonObject> MetaObj;
			if (TexMetaRoot && (*TexMetaRoot).IsValid())
			{
				const TSharedPtr<FJsonObject>* FoundMeta = nullptr;
				if ((*TexMetaRoot)->TryGetObjectField(TexName, FoundMeta) && FoundMeta)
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
				bIsMask = !bIsNormal && (TexName.Contains(TEXT("_S")) || TexName.Contains(TEXT("Mask")) || TexName.Contains(TEXT("ARM")) || TexName.Contains(TEXT("ORM")));
			}

			if (UTexture2D* Tex = ImportTexturePng(PngPath, TexDestFolder, bIsNormal, bIsMask))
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
					if (bChanged)
					{
						Tex->PostEditChange();
						Tex->MarkPackageDirty();
					}
				}
				ImportedTextures.Add(TexName, Tex);
			}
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

	// 1b. Auto-export any referenced non-Engine MaterialFunctions that aren't in the UE project yet!
	const TArray<TSharedPtr<FJsonValue>>* RefMfs = nullptr;
	if (MatObj->TryGetArrayField(TEXT("ReferencedMaterialFunctions"), RefMfs) && RefMfs && RefMfs->Num() > 0)
	{
		static TSet<FString> ActiveAutoExportMfs;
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
			if (LoadObject<UMaterialFunction>(nullptr, *FullMfPath)) continue;
			if (ActiveAutoExportMfs.Contains(MfPakPath)) continue;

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
		if (UMaterialInterface* ParentMat = ImportMaterialFromJson(ParentMaterialJson, bForceRebuild))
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
							UTexture2D** FoundTex = ImportedTextures.Find(TexName);
							if (!FoundTex)
							{
								const FString SanitizedTarget = SanitizeAssetName(TexName);
								for (auto& Pair : ImportedTextures)
								{
									if (SanitizeAssetName(Pair.Key).Equals(SanitizedTarget, ESearchCase::IgnoreCase))
									{
										FoundTex = &Pair.Value;
										break;
									}
								}
							}
							if (FoundTex && *FoundTex)
							{
								MI->SetTextureParameterValueEditorOnly(MakeParamInfo(Name, AssocStr, static_cast<int32>(IndexD)), *FoundTex);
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
							if (UTexture2D** FoundTex = ImportedTextures.Find(TexName))
							{
								MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(FName(*ParamName)), *FoundTex);
							}
						}
					}
				}

				if (!ParentMaterialJson.Contains(TEXT("__Perm_")))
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

				MI->PostEditChange();
				MI->MarkPackageDirty();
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
		UMaterialEditingLibrary::DeleteAllMaterialExpressions(NewMat);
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
	if (bMultiShadingModels || ShadingModelStr.Contains(TEXT("FromMaterialExpression"))) NewMat->SetShadingModel(MSM_FromMaterialExpression);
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
	if (MatObj->TryGetStringField(TEXT("PixelShaderAsm"), PixelShaderAsm))
	{
		if (PixelShaderAsm.Contains(TEXT("PARTICLE_")) || VertexShaderAsm.Contains(TEXT("PARTICLE_")) ||
			(MatObj->TryGetBoolField(TEXT("IsParticleMaterial"), bBoolProp) && bBoolProp))
		{
			NewMat->bUsedWithParticleSprites = true;
			NewMat->bUsedWithBeamTrails = true;
			NewMat->bUsedWithMeshParticles = true;
			NewMat->bUsedWithNiagaraSprites = true;
			NewMat->bUsedWithNiagaraRibbons = true;
			NewMat->bUsedWithNiagaraMeshParticles = true;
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
	}

	// Prefer native C++ DXBC PixelShaderAsm -> UE5 Material Expression translator when available
	if (!PixelShaderAsm.IsEmpty())
	{
		if (FUExplorerShaderTranslator::TranslateMaterialShader(NewMat, PixelShaderAsm, MatObj, ImportedTextures))
		{
			UMaterialEditingLibrary::RecompileMaterial(NewMat);
			const FMaterialStatistics MatStats = UMaterialEditingLibrary::GetStatistics(NewMat);
			if (MatStats.NumPixelShaderInstructions <= 0)
			{
				UE_LOG(LogUExplorerImporter, Warning, TEXT("[UExplorerBridge] Translated material '%s' reported 0 PS instructions after compile."), *NewMat->GetName());
			}
			else
			{
				UE_LOG(LogUExplorerImporter, Display, TEXT("[UExplorerBridge] Translated material '%s': VS=%d PS=%d Samplers=%d TexSamples=%d"),
					*NewMat->GetName(), MatStats.NumVertexShaderInstructions, MatStats.NumPixelShaderInstructions,
					MatStats.NumSamplers, MatStats.NumPixelTextureSamples);
			}
			FUExplorerShaderTranslator::WriteMaterialHlslReport(NewMat, MatObj);
			NewMat->MarkPackageDirty();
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
				if (UTexture2D** FoundTex = ImportedTextures.Find(TexName))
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
		UE_LOG(LogTemp, Error, TEXT("[UExplorerBridge] Material '%s' failed to compile (0 PS instructions)."), *NewMat->GetName());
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

UStaticMesh* FUExplorerAssetImporter::ImportStaticMeshFromJson(const FString& MeshJsonPath)
{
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
	if (!Mesh && FPaths::FileExists(ObjFile))
	{
		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
		UAutomatedAssetImportData* ImportData = NewObject<UAutomatedAssetImportData>();
		ImportData->bReplaceExisting = true;
		ImportData->DestinationPath = DestFolder;
		ImportData->Filenames.Add(ObjFile);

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
		return nullptr;
	}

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
						Mesh->CommitMeshDescription(0);
						Mesh->Build(false);
					}
					else
					{
						UE_LOG(LogUExplorerImporter, Warning, TEXT("StaticMesh '%s' triangle count mismatch (%d*3 vs %d), skipping extra attribs"), *AssetName, NumTris, ICount);
					}
				}
			}
		}
	}

	// Import & assign all slot materials (and their textures!)
	const TArray<TSharedPtr<FJsonValue>>* MatsArr = nullptr;
	if (MeshObj->TryGetArrayField(TEXT("Materials"), MatsArr) && MatsArr)
	{
		for (const TSharedPtr<FJsonValue>& Val : *MatsArr)
		{
			const TSharedPtr<FJsonObject> SlotObj = Val->AsObject();
			if (!SlotObj.IsValid()) continue;
			const int32 SlotIdx = SlotObj->GetIntegerField(TEXT("SlotIndex"));
			const FString MatJson = SlotObj->GetStringField(TEXT("MaterialJson"));
			if (UMaterialInterface* Mat = ImportMaterialFromJson(MatJson))
			{
				Mesh->SetMaterial(SlotIdx, Mat);
			}
		}
		Mesh->PostEditChange();
		Mesh->MarkPackageDirty();
	}

	return Mesh;
}

bool FUExplorerAssetImporter::ImportNiagaraFromJson(const FString& NiagaraJsonPath)
{
	TSharedPtr<FJsonObject> NObj = LoadJsonObjectFromFile(NiagaraJsonPath);
	if (!NObj.IsValid())
	{
		return false;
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
		float Lifetime = 1.0f;
		float SpawnRate = 1.0f;
		int32 MaxParticles = 0;
		FLinearColor InitialColor = FLinearColor::White;
		FVector3f InitialSize = FVector3f(1.0f, 1.0f, 1.0f);
		bool bHasOrientation = false;
		FQuat4f Orientation = FQuat4f::Identity;
		FString SpawnShape;
		FVector3f SpawnCenter = FVector3f::ZeroVector;
		FVector3f SpawnSize = FVector3f::ZeroVector;
		float SpawnRadius = 0.0f;
		float SpawnInnerRadius = 0.0f;
		float SpawnHeight = 0.0f;
		TArray<FVector4f> VelocityKeys; // (age, x, y, z)
		TArray<FVector4f> ScaleKeys;    // (age, x, y, z)
		TArray<FFloatCurveKey> SizeKeys;
		TArray<FColorCurveKey> ColorKeys;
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
		B->TryGetStringField(TEXT("SpawnShape"), Out.SpawnShape);
		double Num = 0.0;
		if (B->TryGetNumberField(TEXT("Lifetime"), Num)) Out.Lifetime = FMath::Max(0.05f, static_cast<float>(Num));
		if (B->TryGetNumberField(TEXT("SpawnRate"), Num)) Out.SpawnRate = FMath::Max(0.01f, static_cast<float>(Num));
		if (B->TryGetNumberField(TEXT("SpawnRadius"), Num)) Out.SpawnRadius = static_cast<float>(Num);
		if (B->TryGetNumberField(TEXT("SpawnInnerRadius"), Num)) Out.SpawnInnerRadius = static_cast<float>(Num);
		if (B->TryGetNumberField(TEXT("SpawnHeight"), Num)) Out.SpawnHeight = static_cast<float>(Num);
		int32 IntVal = 0;
		if (B->TryGetNumberField(TEXT("MaxParticles"), IntVal)) Out.MaxParticles = IntVal;
		Vec3(TEXT("InitialSize"), Out.InitialSize);
		Vec3(TEXT("SpawnCenter"), Out.SpawnCenter);
		Vec3(TEXT("SpawnSize"), Out.SpawnSize);
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (B->TryGetArrayField(TEXT("InitialColor"), Arr) && Arr && Arr->Num() >= 4)
			Out.InitialColor = FLinearColor(F((*Arr)[0]), F((*Arr)[1]), F((*Arr)[2]), F((*Arr)[3]));
		if (B->TryGetArrayField(TEXT("Orientation"), Arr) && Arr && Arr->Num() >= 4)
		{
			Out.bHasOrientation = true;
			Out.Orientation = FQuat4f(F((*Arr)[0]), F((*Arr)[1]), F((*Arr)[2]), F((*Arr)[3]));
		}
		Rows(TEXT("VelocityKeys"), 4, [&](const TArray<TSharedPtr<FJsonValue>>& R) { Out.VelocityKeys.Add(FVector4f(F(R[0]), F(R[1]), F(R[2]), F(R[3]))); });
		Rows(TEXT("ScaleKeys"), 4, [&](const TArray<TSharedPtr<FJsonValue>>& R) { Out.ScaleKeys.Add(FVector4f(F(R[0]), F(R[1]), F(R[2]), F(R[3]))); });
		Rows(TEXT("SizeKeys"), 2, [&](const TArray<TSharedPtr<FJsonValue>>& R) { FFloatCurveKey K; K.Time = F(R[0]); K.Value = F(R[1]); Out.SizeKeys.Add(K); });
		Rows(TEXT("ColorKeys"), 5, [&](const TArray<TSharedPtr<FJsonValue>>& R) { FColorCurveKey K; K.Time = F(R[0]); K.Color = FLinearColor(F(R[1]), F(R[2]), F(R[3]), F(R[4])); Out.ColorKeys.Add(K); });
		Out.bValid = Out.VelocityKeys.Num() >= 2;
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
		TArray<FColorCurveKey> ColorCurve;
		TArray<FFloatCurveKey> ScaleCurve;
		TArray<FFloatCurveKey> LatheProfileCurve;
		TArray<FFloatCurveKey> ScaleRgbCurve;
		TArray<FFloatCurveKey> AlphaCurve;
		TArray<FFloatCurveKey> DynamicParam1Curve;
		TArray<FFloatCurveKey> DynamicParam2Curve;
		float DynamicParam3 = 0.0f;
		FBakedMotion Baked;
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

			// Reproduces the cooked VM motion: spawn distribution of the youngest particles + Particles.Velocity driven every frame
			// by the measured velocity-over-age curve (integrates back to the cooked mean path), color / size / scale over age.
			// Returns false (caller keeps the old module heuristics) when there is no baked data.
			auto ApplyBakedMotion = [&](FVersionedNiagaraEmitterData* EmitterData, const FString& UniqueName, const FBakedMotion& B, bool bIsMesh) -> bool
			{
				if (!EmitterData || !B.bValid) return false;
				UNiagaraScriptSource* Source = Cast<UNiagaraScriptSource>(EmitterData->GraphSource);
				if (!Source || !Source->NodeGraph) return false;
				UNiagaraNodeOutput* UpdateOut = Source->NodeGraph->FindEquivalentOutputNode(ENiagaraScriptUsage::ParticleUpdateScript, FGuid());
				if (!UpdateOut) return false;

				// Baked data is in system local space (that is how UExplorer simulates and draws it)
				EmitterData->bLocalSpace = true;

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

				// 2) Particles.Velocity = VelocityCurve(NormalizedAge) every frame, then integrate
				TArray<FNiagaraVariable> Vars;
				Vars.Add(FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), FName(TEXT("Particles.Velocity"))));
				TArray<FString> Defaults;
				Defaults.Add(FString());
				UNiagaraNodeAssignment* Assign = FNiagaraStackGraphUtilities::AddParameterModuleToStack(Vars, *UpdateOut, INDEX_NONE, Defaults);
				const bool bVelOk = Assign && SetVectorCurveXYZ(Assign, FName(TEXT("Particles.Velocity")), B.VelocityKeys);
				AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Solvers/SolveForcesAndVelocity.SolveForcesAndVelocity"));

				// 3) Color / size over age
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
				if (!bIsMesh && B.SizeKeys.Num() > 0)
				{
					if (UNiagaraNodeFunctionCall* ScaleSizeMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Size/ScaleSpriteSize.ScaleSpriteSize")))
					{
						SetStaticSwitchEnum(ScaleSizeMod, TEXT("Scale Sprite Size Mode"), TEXT("Uniform"));
						SetFloatCurveInput(ScaleSizeMod, TEXT("Uniform Scale Factor"), B.SizeKeys);
					}
				}
				if (bIsMesh && B.bHasOrientation)
				{
					if (UNiagaraNodeFunctionCall* InitOrient = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("/Niagara/Modules/Spawn/Orientation/V3/InitialMeshOrientation.InitialMeshOrientation")))
					{
						SetStaticSwitchEnum(InitOrient, TEXT("Mesh Orientation Mode"), TEXT("Orient to Quaternion"));
						SetRapidQuat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, InitOrient, TEXT("Orientation Quaternion"), B.Orientation);
					}
				}
				UE_LOG(LogUExplorerImporter, Log, TEXT("[UExplorerBridge] Baked motion '%s' model=%s spawn=%s life=%.3f rate=%.3f velocityCurve=%d"),
					*UniqueName, *B.Model, *B.SpawnShape, B.Lifetime, B.SpawnRate, bVelOk ? 1 : 0);
				return true;
			};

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
						}

						if (UNiagaraNodeFunctionCall* SpawnMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::EmitterUpdateScript, TEXT("/Niagara/Modules/Emitter/SpawnRate.SpawnRate")))
							SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::EmitterUpdateScript, SpawnMod, TEXT("SpawnRate"), SpriteInfo.SpawnRate);

						UNiagaraNodeFunctionCall* InitMod = FindExistingModule(EmitterData, TEXT("InitializeParticle"));
						if (!InitMod)
							InitMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("/Niagara/Modules/Spawn/Initialization/V2/InitializeParticle.InitializeParticle"));
						if (InitMod)
						{
							SetStaticSwitchEnum(InitMod, TEXT("Lifetime Mode"), TEXT("Direct"));
							SetStaticSwitchEnum(InitMod, TEXT("Color Mode"), TEXT("Direct"));
							SetStaticSwitchEnum(InitMod, TEXT("Sprite Size Mode"), TEXT("Non"));
							SetStaticSwitchEnum(InitMod, TEXT("Sprite Rotation Mode"), TEXT("Direct Angle"));
							SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, InitMod, TEXT("Lifetime"), SpriteInfo.Lifetime);
							SetRapidVec2(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, InitMod, TEXT("Sprite Size"), SpriteInfo.SpriteSize);
							SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, InitMod, TEXT("Sprite Rotation Angle"), SpriteInfo.SpriteRotation);
							SetRapidColor(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, InitMod, TEXT("Color"), SpriteInfo.Color);
						}

						const bool bSpriteBaked = ApplyBakedMotion(EmitterData, UniqueName, SpriteInfo.Baked, false);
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
						if (MaterialHasDynamicParameter(SpriteInfo.Material) &&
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
							if (UNiagaraSpriteRendererProperties* SpriteRenderer = Cast<UNiagaraSpriteRendererProperties>(Renderer))
							{
								if (SpriteInfo.Material)
								{
									if (UMaterial* BaseMat = SpriteInfo.Material->GetMaterial())
									{
										if (!BaseMat->bUsedWithNiagaraSprites)
										{
											BaseMat->bUsedWithNiagaraSprites = true;
											BaseMat->PostEditChange();
										}
									}
									SpriteRenderer->Material = SpriteInfo.Material;
								}
								SpriteRenderer->ColorBinding.SetValue(FName("Particles.Color"), Handle.GetInstance(), ENiagaraRendererSourceDataMode::Particles);
								SpriteRenderer->DynamicMaterialBinding.SetValue(FName("Particles.DynamicMaterialParameter"), Handle.GetInstance(), ENiagaraRendererSourceDataMode::Particles);
								SpriteRenderer->SubImageSize = SpriteInfo.SubImageSize;
								SpriteRenderer->PivotInUVSpace = SpriteInfo.PivotInUVSpace;
								SpriteRenderer->bSubImageBlend = SpriteInfo.bSubImageBlend;
								if (ImportedMeshes.Num() > 0 && SpriteInfo.Name.Contains(TEXT("Mover")))
									SpriteRenderer->SetIsEnabled(false);
								SpriteRenderer->PostEditChange();
							}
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
						}

						if (UNiagaraNodeFunctionCall* SpawnMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::EmitterUpdateScript, TEXT("/Niagara/Modules/Emitter/SpawnRate.SpawnRate")))
							SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::EmitterUpdateScript, SpawnMod, TEXT("SpawnRate"), MeshInfo.SpawnRate);

						UNiagaraNodeFunctionCall* InitMod = FindExistingModule(EmitterData, TEXT("InitializeParticle"));
						if (!InitMod)
							InitMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("/Niagara/Modules/Spawn/Initialization/V2/InitializeParticle.InitializeParticle"));
						if (InitMod)
						{
							SetStaticSwitchEnum(InitMod, TEXT("Lifetime Mode"), TEXT("Direct"));
							SetStaticSwitchEnum(InitMod, TEXT("Color Mode"), TEXT("Direct"));
							SetStaticSwitchEnum(InitMod, TEXT("Mesh Scale Mode"), TEXT("Non"));
							SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, InitMod, TEXT("Lifetime"), MeshInfo.Lifetime);
							SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, InitMod, TEXT("Mesh Scale"), MeshInfo.Scale);
							SetRapidColor(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleSpawnScript, InitMod, TEXT("Color"), MeshInfo.Color);
						}

						const bool bMeshBaked = ApplyBakedMotion(EmitterData, UniqueName, MeshInfo.Baked, true);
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
								// Orbiting swimming fish: add VortexForce centered on BoxCenter + Drag so they swim in a circular school inside the tank
								if (MeshInfo.Name.Contains(TEXT("Fish")))
								{
									if (UNiagaraNodeFunctionCall* VortexMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Forces/VortexForce.VortexForce")))
									{
										SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, VortexMod, TEXT("Vortex Force Amount"), 65.0f);
										SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, VortexMod, TEXT("Origin Pull Amount"), 35.0f);
										SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, VortexMod, TEXT("Vortex Axis"), FVector3f(0.0f, 0.0f, 1.0f));
										if (!MeshInfo.BoxCenter.IsNearlyZero())
											SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, VortexMod, TEXT("Vortex Origin"), MeshInfo.BoxCenter);
									}
									if (UNiagaraNodeFunctionCall* DragMod = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Forces/Drag.Drag")))
									{
										SetRapidFloat(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, DragMod, TEXT("Drag"), 1.2f);
									}
								}
								AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Solvers/SolveForcesAndVelocity.SolveForcesAndVelocity"));
							}

							if (!MeshInfo.SpinSpeedEuler.IsNearlyZero())
							{
								if (UNiagaraNodeFunctionCall* UpdOrient = AddNiagaraModule(EmitterData, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Orientation/V3/UpdateMeshOrientation.UpdateMeshOrientation")))
								{
									SetStaticSwitchEnum(UpdOrient, TEXT("Orientation"), TEXT("Rotation Rate"));
									SetRapidVec3(EmitterData, UniqueName, ENiagaraScriptUsage::ParticleUpdateScript, UpdOrient, TEXT("Rotation Rate"), MeshInfo.SpinSpeedEuler);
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
						if (MaterialHasDynamicParameter(MeshInfo.Material) &&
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
						// Keep velocity-facing meshes (like swimming Fish) upright and facing forward instead of flipping upside down
						if (MeshRenderer->FacingMode == ENiagaraMeshFacingMode::Velocity && !MeshRenderer->bLockedAxisEnable)
						{
							MeshRenderer->bLockedAxisEnable = true;
							MeshRenderer->LockedAxis = FVector(0.0, 0.0, 1.0);
							MeshRenderer->LockedAxisSpace = ENiagaraMeshLockedAxisSpace::Simulation;
						}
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
								if (!BaseMat->bUsedWithNiagaraMeshParticles)
								{
									BaseMat->bUsedWithNiagaraMeshParticles = true;
									BaseMat->PostEditChange();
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
		}

		System->RequestCompile(false);
		System->MarkPackageDirty();
		UE_LOG(LogUExplorerImporter, Log, TEXT("Populated UNiagaraSystem '%s' (%d sprite, %d mesh emitters)"),
			*AssetName, ImportedSprites.Num(), ImportedMeshes.Num());
	}

	return true;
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
			UE_LOG(LogUExplorerImporter, Warning, TEXT("Light function material for '%s' could not be imported"), *LightComp->GetOwner()->GetActorLabel());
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

	TSet<FString> RebuiltBpsThisImport;
	for (const TSharedPtr<FJsonValue>& Val : *Actors)
	{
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
												TemplateSMC->SetMaterial(MIdx, OverrideMat);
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
									SMC->SetMaterial(MatIdx, ResolvedOverrides[MatIdx]);
								}
							}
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
			if (ADecalActor* DecalActor = EditorWorld->SpawnActor<ADecalActor>(ADecalActor::StaticClass(), SpawnTransform, SpawnParams))
			{
				DecalActor->SetActorLabel(Name);
				if (UDecalComponent* DC = DecalActor->GetDecal())
				{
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
	}

	UEditorLoadingAndSavingUtils::SaveMap(EditorWorld, MapAssetPath);
	UE_LOG(LogUExplorerImporter, Display, TEXT("Saved imported world to new map '%s' (%d actors)"), *MapAssetPath, Actors->Num());
	return true;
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

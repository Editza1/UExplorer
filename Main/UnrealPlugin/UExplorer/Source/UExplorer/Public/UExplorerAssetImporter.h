#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

class UTexture;
class UTexture2D;
class UMaterialInterface;
class UMaterialFunction;
class UBlueprint;
class UStaticMesh;
class USkeletalMesh;
class USkeleton;
class UCurveBase;
class UCurveLinearColorAtlas;
class ULevelSequence;
class UWidgetBlueprint;
class UFont;
class UFontFace;
class USoundWave;

class UEXPLORER_API FUExplorerAssetImporter
{
public:
	static bool ImportManifestFile(const FString& ManifestPath);
	static bool ImportManifestJson(const FString& JsonText);

	static UTexture2D* ImportTexturePng(const FString& PngFilePath, const FString& DestFolder, bool bIsNormalMap = false, bool bIsMask = false, bool bDeferPostEditChange = false, bool* OutWasNewlyImported = nullptr);
	static UTexture* ImportTextureFromJson(const FString& TextureJsonPath);
	static UTexture* ImportRenderTargetFromJson(const FString& RtJsonPath);
	static UMaterialInterface* ImportMaterialFromJson(const FString& MaterialJsonPath, bool bForceRebuild = false);
	static UMaterialFunction* ImportMaterialFunctionFromJson(const FString& MaterialFunctionJsonPath, bool bForceRebuild = false);
	static UStaticMesh* ImportStaticMeshFromJson(const FString& MeshJsonPath, bool bForceRebuild = false);
	static USkeletalMesh* ImportSkeletalMeshFromJson(const FString& MeshJsonPath);
	static UCurveBase* ImportCurveFromJson(const FString& CurveJsonPath);
	static UCurveLinearColorAtlas* ImportCurveAtlasFromJson(const FString& AtlasJsonPath);
	static bool ImportNiagaraFromJson(const FString& NiagaraJsonPath);
	static UObject* ImportNiagaraParameterCollectionFromJson(const FString& NpcJsonPath);
	static UObject* ImportNiagaraParameterCollectionInstanceFromJson(const FString& NpciJsonPath);
	static bool ImportWorldFromJson(const FString& WorldJsonPath);
	/** Standalone Blueprint import: rebuilds the SimpleConstructionScript component tree (meshes only)
	 *  from a "blueprint.json" (BlueprintName/BlueprintPackagePath/Components). Deliberately does NOT
	 *  reconstruct the Kismet event graph — components only, matching the double-click ghost-item flow. */
	static UBlueprint* ImportBlueprintFromJson(const FString& BlueprintJsonPath);
	static ULevelSequence* ImportLevelSequenceFromJson(const FString& SequenceJsonPath);
	static UWidgetBlueprint* ImportWidgetFromJson(const FString& WidgetJsonPath);
	static UFont* ImportFontFromJson(const FString& FontJsonPath);
	static UFontFace* ImportFontFaceFromJson(const FString& FontFaceJsonPath);
	static USoundWave* ImportSoundFromJson(const FString& SoundJsonPath);
	/** Decode a pak-extracted audio file (WAV, ADPCM, OGG, BINKA, OPUS) to 16-bit PCM using UE's built-in audio decoders. */
	static bool DecodeAudioFileToPcm(const FString& AudioFilePath, const FString& Format, TArray<uint8>& OutPcmData, int32& OutSampleRate, int32& OutNumChannels);
	static FString SanitizeAssetName(const FString& InName);
	static FString PackagePathToDestFolder(const FString& RawPkgPath, const FString& FallbackFolder);
	static void FocusAssetInContentBrowser(const FString& PackageName, const FString& AssetName);
	static TSharedPtr<FJsonObject> LoadJsonObjectFromFile(const FString& FilePath);

	/** Route every import into the content plugin <PluginName> (pak layout). PluginPakContentRoots: pak plugin name -> pak content root. */
	static void SetOutputPlugin(const FString& PluginName, const TMap<FString, FString>& PluginPakContentRoots);
	static FString OutputPluginName;
	static TMap<FString, FString> PluginPakContentRoots;
};

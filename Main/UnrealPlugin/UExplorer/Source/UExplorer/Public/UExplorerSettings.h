#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "UExplorerSettings.generated.h"

/** Project Settings > Plugins > UExplorer. Replaces .uexmanif files. */
UCLASS(config = EditorPerProjectUserSettings, defaultconfig, meta = (DisplayName = "UExplorer"))
class UEXPLORER_API UUExplorerSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UUExplorerSettings();

	virtual FName GetContainerName() const override { return TEXT("Project"); }
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	/** Game's Paks folder (e.g. D:/Fortnite/FortniteGame/Content/Paks). */
	UPROPERTY(config, EditAnywhere, Category = "Game")
	FDirectoryPath GameDirectory;

	/** CUE4Parse engine version (EGame name), e.g. GAME_UE4_26, GAME_UE5_2. */
	UPROPERTY(config, EditAnywhere, Category = "Game", meta = (GetOptions = "GetEngineVersionOptions"))
	FString EngineVersion = TEXT("GAME_UE4_26");

	/** Fetch AES keys and stream mappings from the UExPakings GitHub API for the selected build. */
	UPROPERTY(config, EditAnywhere, Category = "Keys & Mappings")
	bool bUseUExPakings = true;

	/** UExPakings build (e.g. "Fortnite 17.50"). Empty = matched automatically from the game directory. */
	UPROPERTY(config, EditAnywhere, Category = "Keys & Mappings", meta = (EditCondition = "bUseUExPakings", GetOptions = "GetPakingsVersionOptions"))
	FString PakingsVersion;

	/** Status of the last UExPakings version fetch (or .NET 10 host error). */
	UPROPERTY(VisibleAnywhere, Transient, Category = "Keys & Mappings", meta = (DisplayName = "UExPakings Status"))
	FString UExPakingsStatus;

	/** Manual main AES key (0x... or 64 hex chars). Always editable; used when UExPakings is off or overrides its main key. */
	UPROPERTY(config, EditAnywhere, Category = "Keys & Mappings")
	FString MainAesKey;

	/** Additional manual dynamic AES keys. Each entry may be "0xKEY" (GUID auto-detected) or "GUID:0xKEY". */
	UPROPERTY(config, EditAnywhere, Category = "Keys & Mappings")
	TArray<FString> DynamicAesKeys;

	/** Local .usmap file path or http(s) URL override. Always editable; empty = UExPakings mapping when enabled. */
	UPROPERTY(config, EditAnywhere, Category = "Keys & Mappings")
	FString MappingsOverride;

	/** Content plugin that receives every imported asset with the pak layout. Empty = the game's root folder name (e.g. FortniteGame). */
	UPROPERTY(config, EditAnywhere, Category = "Output")
	FString OutputPluginName;

	/** Pak folders to import (e.g. FortniteGame/Plugins/GameFeatures/Mole). Empty = the whole game. */
	UPROPERTY(config, EditAnywhere, Category = "Import")
	TArray<FString> ImportFolders;

	UPROPERTY(config, EditAnywhere, Category = "Import") bool bImportStaticMeshes = true;
	UPROPERTY(config, EditAnywhere, Category = "Import") bool bImportMaterials = true;
	/** Textures used by materials are always imported with them; this also imports unreferenced ones. */
	UPROPERTY(config, EditAnywhere, Category = "Import") bool bImportTextures = true;
	UPROPERTY(config, EditAnywhere, Category = "Import") bool bImportNiagara = true;
	UPROPERTY(config, EditAnywhere, Category = "Import") bool bImportWidgets = true;
	UPROPERTY(config, EditAnywhere, Category = "Import") bool bImportLevelSequences = true;
	/** Maps rebuild every actor of the level (slow, large). */
	UPROPERTY(config, EditAnywhere, Category = "Import") bool bImportWorlds = false;

	/** Mount the paks when the editor starts. */
	UPROPERTY(config, EditAnywhere, Category = "Startup")
	bool bMountOnStartup = false;

	UFUNCTION()
	static TArray<FString> GetEngineVersionOptions();

	UFUNCTION()
	static TArray<FString> GetPakingsVersionOptions();

	/** Request JSON for UExplorer.Host "mount". */
	TSharedRef<class FJsonObject> MakeMountRequest() const;

	static const UUExplorerSettings& Get() { return *GetDefault<UUExplorerSettings>(); }
};

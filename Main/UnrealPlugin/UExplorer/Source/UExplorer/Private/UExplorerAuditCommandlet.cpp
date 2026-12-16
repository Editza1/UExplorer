#include "UExplorerAuditCommandlet.h"

#include "UExplorerAssetImporter.h"
#include "UExplorerDotNetHost.h"
#include "UExplorerSettings.h"

#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogUExplorerAudit, Log, All);

UUExplorerAuditCommandlet::UUExplorerAuditCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UUExplorerAuditCommandlet::Main(const FString& Params)
{
	UE_LOG(LogUExplorerAudit, Display, TEXT("=== UExplorer Headless HLSL Audit Starting ==="));

	// 1. Clear HLSLReports folder
	FString ReportsDir;
	if (TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("UExplorer")))
		ReportsDir = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Saved"), TEXT("HLSLReports"));
	else
		ReportsDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("UExplorer"), TEXT("HLSLReports"));

	if (IFileManager::Get().DirectoryExists(*ReportsDir))
	{
		TArray<FString> OldReports;
		IFileManager::Get().FindFiles(OldReports, *FPaths::Combine(ReportsDir, TEXT("*_hlslreport.txt")), true, false);
		IFileManager::Get().FindFiles(OldReports, *FPaths::Combine(ReportsDir, TEXT("*_audit.json")), true, false);
		for (const FString& F : OldReports)
		{
			IFileManager::Get().Delete(*FPaths::Combine(ReportsDir, F), false, true, true);
		}
		UE_LOG(LogUExplorerAudit, Display, TEXT("Cleared %d old HLSL reports in %s"), OldReports.Num(), *ReportsDir);
	}

	// 2. Load UExplorer.Host and mount paks synchronously
	FString HostErr;
	if (!FUExplorerDotNetHost::Get().EnsureLoaded(HostErr))
	{
		UE_LOG(LogUExplorerAudit, Error, TEXT("Failed to load UExplorer.Host: %s"), *HostErr);
		return 1;
	}

	const TSharedRef<FJsonObject> MountReq = UUExplorerSettings::Get().MakeMountRequest();
	FString CliGameDir, CliEngineVer, CliAesKey, CliMappings;
	if (FParse::Value(*Params, TEXT("GameDir="), CliGameDir) && !CliGameDir.IsEmpty())
		MountReq->SetStringField(TEXT("gameDirectory"), CliGameDir);
	if (FParse::Value(*Params, TEXT("EngineVersion="), CliEngineVer) && !CliEngineVer.IsEmpty())
		MountReq->SetStringField(TEXT("engineVersion"), CliEngineVer);
	if (FParse::Value(*Params, TEXT("MainAesKey="), CliAesKey) && !CliAesKey.IsEmpty())
		MountReq->SetStringField(TEXT("mainAesKey"), CliAesKey);
	if (FParse::Value(*Params, TEXT("Mappings="), CliMappings) && !CliMappings.IsEmpty())
		MountReq->SetStringField(TEXT("mappings"), CliMappings);
	const TSharedPtr<FJsonObject> MountRes = FUExplorerDotNetHost::Get().Call(MountReq);
	if (!MountRes.IsValid() || !MountRes->GetBoolField(TEXT("ok")))
	{
		UE_LOG(LogUExplorerAudit, Error, TEXT("Mount failed: %s"), MountRes.IsValid() ? *MountRes->GetStringField(TEXT("error")) : TEXT("null"));
		return 1;
	}

	TMap<FString, FString> PluginRoots;
	if (const TSharedPtr<FJsonObject> RootsRes = FUExplorerDotNetHost::Get().Call(TEXT("pluginroots")); RootsRes.IsValid())
	{
		const TSharedPtr<FJsonObject>* RootsObj = nullptr;
		if (RootsRes->TryGetObjectField(TEXT("roots"), RootsObj) && RootsObj)
		{
			for (const auto& Pair : (*RootsObj)->Values)
				PluginRoots.Add(FString(Pair.Key), Pair.Value->AsString());
		}
	}

	const FString OutputOverride = UUExplorerSettings::Get().OutputPluginName;
	const FString GameRoot = MountRes->GetStringField(TEXT("gameRoot"));
	const FString PluginName = OutputOverride.IsEmpty()
		? (GameRoot.IsEmpty() ? FString(TEXT("UExplorerGame")) : GameRoot)
		: OutputOverride;
	FUExplorerAssetImporter::SetOutputPlugin(PluginName, PluginRoots);

	UE_LOG(LogUExplorerAudit, Display, TEXT("Mounted %s (%d files), output plugin = /%s/"),
		*MountRes->GetStringField(TEXT("game")),
		static_cast<int32>(MountRes->GetNumberField(TEXT("files"))),
		*PluginName);

	// 3. Parse target materials list (or -Sample=N for diverse sampling)
	TArray<FString> Targets;
	int32 SampleCount = 0;
	if (FParse::Value(*Params, TEXT("Sample="), SampleCount) && SampleCount > 0)
	{
		TSharedRef<FJsonObject> SearchReq = MakeShared<FJsonObject>();
		SearchReq->SetStringField(TEXT("cmd"), TEXT("search"));
		SearchReq->SetStringField(TEXT("query"), TEXT("M_"));
		SearchReq->SetNumberField(TEXT("limit"), 10000);
		const TSharedPtr<FJsonObject> SearchRes = FUExplorerDotNetHost::Get().Call(SearchReq);
		const TArray<TSharedPtr<FJsonValue>>* Assets = nullptr;
		if (SearchRes.IsValid() && SearchRes->TryGetArrayField(TEXT("assets"), Assets) && Assets)
		{
			TArray<FString> AllMats;
			for (const TSharedPtr<FJsonValue>& V : *Assets)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				if (!O.IsValid()) continue;
				const FString Kind = O->GetStringField(TEXT("kind"));
				if (Kind.Equals(TEXT("Material"), ESearchCase::IgnoreCase))
				{
					AllMats.Add(O->GetStringField(TEXT("name")));
				}
			}
			const int32 Step = FMath::Max(1, AllMats.Num() / SampleCount);
			for (int32 i = 0; i < AllMats.Num() && Targets.Num() < SampleCount; i += Step)
			{
				Targets.Add(AllMats[i]);
			}
			UE_LOG(LogUExplorerAudit, Display, TEXT("Sampled %d diverse Materials (from %d total search hits, %d Material hits)"), Targets.Num(), Assets->Num(), AllMats.Num());
		}
	}
	else
	{
		FString MatListStr;
		if (!FParse::Value(*Params, TEXT("Materials="), MatListStr) || MatListStr.IsEmpty())
		{
			MatListStr = TEXT("M_UI_MoleCirclePulse,M_UI_MoleFactionLogo,M_UI_VotingStatusBG,M_UI_LevelUpEffects,M_UI_RestXPMarker,M_NewMole_AquariumGlass,M_OceanTop,M_WaterFall_Basev2,M_SCMachine_ActiveBeacon,M_VotingTargetOutline,M_MoleDecalMaster_Stain,M_TargetingRing_Decal,M_Fritter_Jabber,M_Mole_ElimDevice_Ring,M_BaseSimple_4Layers,M_Nex_Core_Shattered,M_Skyfire_energygrid_master");
		}
		const TCHAR* Delims[] = { TEXT(","), TEXT(";"), TEXT("+") };
		MatListStr.ParseIntoArray(Targets, Delims, 3, true);
	}

	int32 Succeeded = 0, Missing = 0, Failed = 0;
	for (FString Target : Targets)
	{
		Target = Target.TrimStartAndEnd();
		if (Target.IsEmpty()) continue;

		TSharedRef<FJsonObject> SearchReq = MakeShared<FJsonObject>();
		SearchReq->SetStringField(TEXT("cmd"), TEXT("search"));
		SearchReq->SetStringField(TEXT("query"), Target);
		SearchReq->SetNumberField(TEXT("limit"), 50);
		const TSharedPtr<FJsonObject> SearchRes = FUExplorerDotNetHost::Get().Call(SearchReq);

		FString MatchedPath;
		const TArray<TSharedPtr<FJsonValue>>* Assets = nullptr;
		if (SearchRes.IsValid() && SearchRes->TryGetArrayField(TEXT("assets"), Assets) && Assets)
		{
			for (const TSharedPtr<FJsonValue>& V : *Assets)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				if (!O.IsValid()) continue;
				const FString Name = O->GetStringField(TEXT("name"));
				if (Name.Equals(Target, ESearchCase::IgnoreCase))
				{
					MatchedPath = O->GetStringField(TEXT("path"));
					break;
				}
			}
			// Fallback: first material whose name contains Target
			if (MatchedPath.IsEmpty())
			{
				for (const TSharedPtr<FJsonValue>& V : *Assets)
				{
					const TSharedPtr<FJsonObject> O = V->AsObject();
					if (!O.IsValid()) continue;
					const FString Kind = O->GetStringField(TEXT("kind"));
					if (Kind == TEXT("Material") || Kind == TEXT("MaterialInstance"))
					{
						MatchedPath = O->GetStringField(TEXT("path"));
						Target = O->GetStringField(TEXT("name"));
						break;
					}
				}
			}
		}

		if (MatchedPath.IsEmpty())
		{
			UE_LOG(LogUExplorerAudit, Warning, TEXT("[MISS] '%s' not found in mounted paks"), *Target);
			++Missing;
			continue;
		}

		TSharedRef<FJsonObject> ExpReq = MakeShared<FJsonObject>();
		ExpReq->SetStringField(TEXT("cmd"), TEXT("export"));
		ExpReq->SetStringField(TEXT("path"), MatchedPath);
		ExpReq->SetStringField(TEXT("name"), Target);
		const TSharedPtr<FJsonObject> ExpRes = FUExplorerDotNetHost::Get().Call(ExpReq);

		if (!ExpRes.IsValid() || !ExpRes->GetBoolField(TEXT("ok")))
		{
			UE_LOG(LogUExplorerAudit, Warning, TEXT("[FAIL-EXP] '%s' (%s): %s"), *Target, *MatchedPath,
				ExpRes.IsValid() ? *ExpRes->GetStringField(TEXT("message")) : TEXT("null"));
			++Failed;
			continue;
		}

		const FString Manifest = ExpRes->GetStringField(TEXT("manifest"));
		const bool bOk = FUExplorerAssetImporter::ImportManifestFile(Manifest);
		if (bOk)
		{
			UE_LOG(LogUExplorerAudit, Display, TEXT("[OK] '%s' (%s)"), *Target, *MatchedPath);
			++Succeeded;
		}
		else
		{
			UE_LOG(LogUExplorerAudit, Warning, TEXT("[FAIL-IMP] '%s' (%s)"), *Target, *MatchedPath);
			++Failed;
		}
	}

	UE_LOG(LogUExplorerAudit, Display, TEXT("=== Audit Finished: Succeeded=%d, Missing=%d, Failed=%d (Reports in %s) ==="),
		Succeeded, Missing, Failed, *ReportsDir);
	return 0;
}

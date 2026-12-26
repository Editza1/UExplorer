#include "UExplorerSettings.h"
#include "UExplorerDotNetHost.h"
#include "Dom/JsonObject.h"

namespace
{
	FString TrimAndStripQuotes(const FString& Raw)
	{
		FString S = Raw.TrimStartAndEnd();
		if (S.Len() >= 2 && ((S[0] == '"' && S[S.Len() - 1] == '"') || (S[0] == '\'' && S[S.Len() - 1] == '\'')))
			S = S.Mid(1, S.Len() - 2).TrimStartAndEnd();
		return S;
	}

	void SetPakingsStatus(const FString& Status)
	{
		if (IsInGameThread() && UObjectInitialized())
			GetMutableDefault<UUExplorerSettings>()->UExPakingsStatus = Status;
	}
}

UUExplorerSettings::UUExplorerSettings()
{
}

TArray<FString> UUExplorerSettings::GetEngineVersionOptions()
{
	TArray<FString> Out;
	const TSharedPtr<FJsonObject> Res = FUExplorerDotNetHost::Get().Call(TEXT("engineversions"));
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (Res.IsValid() && Res->TryGetArrayField(TEXT("versions"), Arr) && Arr)
		for (const TSharedPtr<FJsonValue>& V : *Arr) Out.Add(V->AsString());
	if (Out.Num() == 0)
		Out = { TEXT("GAME_UE4_26"), TEXT("GAME_UE4_27"), TEXT("GAME_UE5_0"), TEXT("GAME_UE5_1"), TEXT("GAME_UE5_2"), TEXT("GAME_UE5_3") };
	return Out;
}

TArray<FString> UUExplorerSettings::GetPakingsVersionOptions()
{
	static TArray<FString> CachedVersions;
	static FString CachedStatus;
	static double NextFetchTime = 0.0;

	const double Now = FPlatformTime::Seconds();
	if (Now < NextFetchTime && CachedVersions.Num() > 0)
	{
		SetPakingsStatus(CachedStatus);
		return CachedVersions;
	}

	TArray<FString> Out;
	Out.Add(FString()); // auto
	const TSharedPtr<FJsonObject> Res = FUExplorerDotNetHost::Get().Call(TEXT("pakingsversions"));
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (Res.IsValid() && Res->TryGetArrayField(TEXT("versions"), Arr) && Arr)
		for (const TSharedPtr<FJsonValue>& V : *Arr) Out.Add(V->AsString());

	if (Out.Num() <= 1)
	{
		FString Err;
		if (Res.IsValid() && Res->TryGetStringField(TEXT("error"), Err) && !Err.IsEmpty())
			CachedStatus = FString::Printf(TEXT("ERROR: %s"), *Err);
		else
			CachedStatus = TEXT("ERROR: UExPakings returned 0 versions (check network or turn off Use UExPakings and enter manual keys).");
		UE_LOG(LogTemp, Warning, TEXT("UExplorer: UExPakings version list failed: %s"), *CachedStatus);
		NextFetchTime = Now + 15.0; // short cooldown so redraws don't stall the editor
	}
	else
	{
		CachedStatus = FString::Printf(TEXT("Loaded %d versions from UExPakings."), Out.Num() - 1);
		NextFetchTime = Now + 300.0;
	}

	CachedVersions = Out;
	SetPakingsStatus(CachedStatus);
	return Out;
}

TSharedRef<FJsonObject> UUExplorerSettings::MakeMountRequest() const
{
	TSharedRef<FJsonObject> Req = MakeShared<FJsonObject>();
	Req->SetStringField(TEXT("cmd"), TEXT("mount"));
	Req->SetStringField(TEXT("gameDirectory"), TrimAndStripQuotes(GameDirectory.Path));
	Req->SetStringField(TEXT("engineVersion"), EngineVersion.TrimStartAndEnd());
	Req->SetBoolField(TEXT("useUExPakings"), bUseUExPakings);
	Req->SetStringField(TEXT("pakingsVersion"), PakingsVersion.TrimStartAndEnd());
	Req->SetStringField(TEXT("mainAesKey"), TrimAndStripQuotes(MainAesKey));
	TArray<TSharedPtr<FJsonValue>> DynKeys;
	for (const FString& RawKey : DynamicAesKeys)
	{
		const FString Clean = TrimAndStripQuotes(RawKey);
		if (!Clean.IsEmpty())
			DynKeys.Add(MakeShared<FJsonValueString>(Clean));
	}
	Req->SetArrayField(TEXT("dynamicAesKeys"), DynKeys);
	Req->SetStringField(TEXT("mappings"), TrimAndStripQuotes(MappingsOverride));
	return Req;
}

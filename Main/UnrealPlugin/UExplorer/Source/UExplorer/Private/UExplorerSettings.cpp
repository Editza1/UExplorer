#include "UExplorerSettings.h"
#include "UExplorerDotNetHost.h"
#include "Dom/JsonObject.h"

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
	TArray<FString> Out;
	Out.Add(FString()); // auto
	const TSharedPtr<FJsonObject> Res = FUExplorerDotNetHost::Get().Call(TEXT("pakingsversions"));
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (Res.IsValid() && Res->TryGetArrayField(TEXT("versions"), Arr) && Arr)
		for (const TSharedPtr<FJsonValue>& V : *Arr) Out.Add(V->AsString());
	return Out;
}

TSharedRef<FJsonObject> UUExplorerSettings::MakeMountRequest() const
{
	TSharedRef<FJsonObject> Req = MakeShared<FJsonObject>();
	Req->SetStringField(TEXT("cmd"), TEXT("mount"));
	Req->SetStringField(TEXT("gameDirectory"), GameDirectory.Path);
	Req->SetStringField(TEXT("engineVersion"), EngineVersion);
	Req->SetBoolField(TEXT("useUExPakings"), bUseUExPakings);
	Req->SetStringField(TEXT("pakingsVersion"), PakingsVersion);
	Req->SetStringField(TEXT("mainAesKey"), MainAesKey);
	Req->SetStringField(TEXT("mappings"), MappingsOverride);
	return Req;
}

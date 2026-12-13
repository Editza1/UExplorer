#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

/**
 * Loads the .NET runtime into the editor process (hostfxr) and calls UExplorer.Host (CUE4Parse + UExplorer's exporter).
 * Managed files are expected in <Plugin>/Binaries/ThirdParty/UExplorerHost (dotnet publish output of UExplorer.Host).
 * Requires the .NET 10 Desktop Runtime (or SDK) to be installed.
 */
class UEXPLORER_API FUExplorerDotNetHost
{
public:
	static FUExplorerDotNetHost& Get();

	/** Loads hostfxr + the managed assembly once. Returns false with OutError on failure. */
	bool EnsureLoaded(FString& OutError);
	bool IsLoaded() const { return CallFn != nullptr; }

	/** JSON RPC into UExplorer.Host (thread safe; the managed side serializes mount / export). */
	TSharedPtr<FJsonObject> Call(const TSharedRef<FJsonObject>& Request);
	TSharedPtr<FJsonObject> Call(const FString& Cmd);

	FString GetManagedDirectory() const;

private:
	using FCallFn = char* (*)(const char*);
	using FFreeFn = void (*)(char*);

	FCallFn CallFn = nullptr;
	FFreeFn FreeFn = nullptr;
	void* HostFxrDll = nullptr;
	FCriticalSection LoadLock;
	FString LastError;
};

#include "UExplorerDotNetHost.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

DEFINE_LOG_CATEGORY_STATIC(LogUExplorerDotNet, Log, All);

// hostfxr ABI (from dotnet/runtime src/native/corehost/hostfxr.h + coreclr_delegates.h), declared here so no SDK headers are needed.
namespace UExplorerHostFxr
{
#if PLATFORM_WINDOWS
	using char_t = wchar_t;
#define UEX_HOST_CALLTYPE __stdcall
#else
	using char_t = char;
#define UEX_HOST_CALLTYPE
#endif
	using hostfxr_handle = void*;
	struct hostfxr_initialize_parameters
	{
		size_t size;
		const char_t* host_path;
		const char_t* dotnet_root;
	};
	enum hostfxr_delegate_type
	{
		hdt_com_activation,
		hdt_load_in_memory_assembly,
		hdt_winrt_activation,
		hdt_com_register,
		hdt_com_unregister,
		hdt_load_assembly_and_get_function_pointer,
		hdt_get_function_pointer,
	};
	using hostfxr_initialize_for_runtime_config_fn = int32 (UEX_HOST_CALLTYPE*)(const char_t* runtime_config_path, const hostfxr_initialize_parameters* parameters, hostfxr_handle* host_context_handle);
	using hostfxr_get_runtime_delegate_fn = int32 (UEX_HOST_CALLTYPE*)(const hostfxr_handle host_context_handle, hostfxr_delegate_type type, void** delegate);
	using hostfxr_close_fn = int32 (UEX_HOST_CALLTYPE*)(const hostfxr_handle host_context_handle);
	using load_assembly_and_get_function_pointer_fn = int32 (UEX_HOST_CALLTYPE*)(const char_t* assembly_path, const char_t* type_name, const char_t* method_name, const char_t* delegate_type_name, void* reserved, void** delegate);
	static const char_t* const UNMANAGEDCALLERSONLY_METHOD = reinterpret_cast<const char_t*>(static_cast<intptr_t>(-1));
}

FUExplorerDotNetHost& FUExplorerDotNetHost::Get()
{
	static FUExplorerDotNetHost Instance;
	return Instance;
}

FString FUExplorerDotNetHost::GetManagedDirectory() const
{
	if (const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("UExplorer")))
		return FPaths::ConvertRelativePathToFull(FPaths::Combine(Plugin->GetBaseDir(), TEXT("Binaries"), TEXT("ThirdParty"), TEXT("UExplorerHost")));
	return FString();
}

/** Highest version hostfxr.dll (preferring >= .NET 10) across DOTNET_ROOT, standard dotnet dirs, and VS bundled runtimes. */
static FString FindHostFxr(FString& OutDotnetRoot)
{
	TArray<FString> Roots;
	auto AddRootUnique = [&Roots](const FString& Path)
	{
		if (!Path.IsEmpty() && FPaths::DirectoryExists(Path) && !Roots.Contains(Path))
			Roots.Add(Path);
	};

	AddRootUnique(FPlatformMisc::GetEnvironmentVariable(TEXT("DOTNET_ROOT")));
	const FString ProgramFiles = FPlatformMisc::GetEnvironmentVariable(TEXT("ProgramFiles"));
	if (!ProgramFiles.IsEmpty())
	{
		AddRootUnique(FPaths::Combine(ProgramFiles, TEXT("dotnet")));
		for (const TCHAR* VsVer : { TEXT("2022"), TEXT("18"), TEXT("2026") })
		{
			for (const TCHAR* Ed : { TEXT("Community"), TEXT("Professional"), TEXT("Enterprise"), TEXT("BuildTools") })
				AddRootUnique(FPaths::Combine(ProgramFiles, TEXT("Microsoft Visual Studio"), VsVer, Ed, TEXT("dotnet"), TEXT("net10.0"), TEXT("runtime")));
		}
	}
	AddRootUnique(TEXT("C:/Program Files/dotnet"));
	const FString LocalAppData = FPlatformMisc::GetEnvironmentVariable(TEXT("LOCALAPPDATA"));
	if (!LocalAppData.IsEmpty())
		AddRootUnique(FPaths::Combine(LocalAppData, TEXT("Microsoft"), TEXT("dotnet")));

	struct FCandidate
	{
		int32 Major = 0;
		int32 Minor = 0;
		int32 Patch = 0;
		FString DllPath;
		FString RootPath;
	};
	TArray<FCandidate> Candidates;
	for (const FString& Root : Roots)
	{
		const FString FxrDir = FPaths::Combine(Root, TEXT("host"), TEXT("fxr"));
		TArray<FString> Versions;
		IFileManager::Get().FindFiles(Versions, *FPaths::Combine(FxrDir, TEXT("*")), false, true);
		for (const FString& Ver : Versions)
		{
			const FString Dll = FPaths::Combine(FxrDir, Ver, TEXT("hostfxr.dll"));
			if (!FPaths::FileExists(Dll)) continue;
			TArray<FString> Parts;
			Ver.ParseIntoArray(Parts, TEXT("."));
			FCandidate C;
			C.Major = Parts.IsValidIndex(0) ? FCString::Atoi(*Parts[0]) : 0;
			C.Minor = Parts.IsValidIndex(1) ? FCString::Atoi(*Parts[1]) : 0;
			C.Patch = Parts.IsValidIndex(2) ? FCString::Atoi(*Parts[2]) : 0;
			C.DllPath = Dll;
			C.RootPath = Root;
			Candidates.Add(MoveTemp(C));
		}
	}
	Candidates.Sort([](const FCandidate& A, const FCandidate& B)
	{
		if (A.Major != B.Major) return A.Major > B.Major;
		if (A.Minor != B.Minor) return A.Minor > B.Minor;
		return A.Patch > B.Patch;
	});
	if (Candidates.Num() > 0)
	{
		OutDotnetRoot = Candidates[0].RootPath;
		return Candidates[0].DllPath;
	}
	return FString();
}

bool FUExplorerDotNetHost::EnsureLoaded(FString& OutError)
{
	FScopeLock Lock(&LoadLock);
	if (CallFn) return true;
	if (!LastError.IsEmpty())
	{
		OutError = LastError; // don't retry a broken runtime every call; restart the editor after fixing it
		return false;
	}

	using namespace UExplorerHostFxr;
	const FString ManagedDir = GetManagedDirectory();
	const FString AssemblyPath = FPaths::Combine(ManagedDir, TEXT("UExplorer.Host.dll"));
	const FString RuntimeConfig = FPaths::Combine(ManagedDir, TEXT("UExplorer.Host.runtimeconfig.json"));
	if (!FPaths::FileExists(AssemblyPath) || !FPaths::FileExists(RuntimeConfig))
	{
		LastError = FString::Printf(TEXT("UExplorer.Host not found in '%s'. Run: dotnet publish UExplorer.Host/UExplorer.Host.csproj -c Release -o \"%s\""), *ManagedDir, *ManagedDir);
		OutError = LastError;
		return false;
	}

	FString DotnetRoot;
	const FString HostFxrPath = FindHostFxr(DotnetRoot);
	if (HostFxrPath.IsEmpty())
	{
		LastError = TEXT("hostfxr.dll not found. Install the .NET 10 Desktop Runtime (x64) or set DOTNET_ROOT.");
		OutError = LastError;
		return false;
	}

	HostFxrDll = FPlatformProcess::GetDllHandle(*HostFxrPath);
	if (!HostFxrDll)
	{
		LastError = FString::Printf(TEXT("Could not load %s"), *HostFxrPath);
		OutError = LastError;
		return false;
	}

	const auto InitFn = reinterpret_cast<hostfxr_initialize_for_runtime_config_fn>(FPlatformProcess::GetDllExport(HostFxrDll, TEXT("hostfxr_initialize_for_runtime_config")));
	const auto GetDelegateFn = reinterpret_cast<hostfxr_get_runtime_delegate_fn>(FPlatformProcess::GetDllExport(HostFxrDll, TEXT("hostfxr_get_runtime_delegate")));
	const auto CloseFn = reinterpret_cast<hostfxr_close_fn>(FPlatformProcess::GetDllExport(HostFxrDll, TEXT("hostfxr_close")));
	if (!InitFn || !GetDelegateFn || !CloseFn)
	{
		LastError = TEXT("hostfxr exports not found (hostfxr too old?)");
		OutError = LastError;
		return false;
	}

	hostfxr_initialize_parameters Params;
	Params.size = sizeof(hostfxr_initialize_parameters);
	Params.host_path = nullptr;
	Params.dotnet_root = *DotnetRoot;

	hostfxr_handle Ctx = nullptr;
	const int32 InitRc = InitFn(*RuntimeConfig, &Params, &Ctx);
	if (InitRc < 0 || !Ctx)
	{
		LastError = FString::Printf(TEXT("hostfxr_initialize_for_runtime_config failed (0x%08x). Is the .NET 10 Desktop Runtime installed?"), static_cast<uint32>(InitRc));
		if (Ctx) CloseFn(Ctx);
		OutError = LastError;
		return false;
	}

	void* LoadFnPtr = nullptr;
	const int32 DelRc = GetDelegateFn(Ctx, hdt_load_assembly_and_get_function_pointer, &LoadFnPtr);
	CloseFn(Ctx);
	if (DelRc < 0 || !LoadFnPtr)
	{
		LastError = FString::Printf(TEXT("hostfxr_get_runtime_delegate failed (0x%08x)"), static_cast<uint32>(DelRc));
		OutError = LastError;
		return false;
	}
	const auto LoadAssembly = reinterpret_cast<load_assembly_and_get_function_pointer_fn>(LoadFnPtr);

	const TCHAR* TypeName = TEXT("UExplorer.Host.HostExports, UExplorer.Host");
	void* CallPtr = nullptr;
	void* FreePtr = nullptr;
	int32 Rc = LoadAssembly(*AssemblyPath, TypeName, TEXT("Call"), UNMANAGEDCALLERSONLY_METHOD, nullptr, &CallPtr);
	if (Rc < 0 || !CallPtr)
	{
		LastError = FString::Printf(TEXT("Could not bind UExplorer.Host.HostExports.Call (0x%08x)"), static_cast<uint32>(Rc));
		OutError = LastError;
		return false;
	}
	Rc = LoadAssembly(*AssemblyPath, TypeName, TEXT("FreeString"), UNMANAGEDCALLERSONLY_METHOD, nullptr, &FreePtr);
	if (Rc < 0 || !FreePtr)
	{
		LastError = FString::Printf(TEXT("Could not bind UExplorer.Host.HostExports.FreeString (0x%08x)"), static_cast<uint32>(Rc));
		OutError = LastError;
		return false;
	}

	CallFn = reinterpret_cast<FCallFn>(CallPtr);
	FreeFn = reinterpret_cast<FFreeFn>(FreePtr);
	UE_LOG(LogUExplorerDotNet, Display, TEXT("UExplorer.Host loaded (%s, hostfxr %s)"), *AssemblyPath, *HostFxrPath);
	return true;
}

TSharedPtr<FJsonObject> FUExplorerDotNetHost::Call(const TSharedRef<FJsonObject>& Request)
{
	FString Error;
	if (!EnsureLoaded(Error))
	{
		TSharedPtr<FJsonObject> Err = MakeShared<FJsonObject>();
		Err->SetBoolField(TEXT("ok"), false);
		Err->SetStringField(TEXT("error"), Error);
		return Err;
	}

	FString RequestText;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&RequestText);
	FJsonSerializer::Serialize(Request, Writer);

	const FTCHARToUTF8 Utf8(*RequestText);
	char* Raw = CallFn(Utf8.Get());
	FString ResponseText = Raw ? FString(UTF8_TO_TCHAR(Raw)) : FString();
	if (Raw) FreeFn(Raw);

	TSharedPtr<FJsonObject> Response;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(ResponseText);
	if (!FJsonSerializer::Deserialize(Reader, Response) || !Response.IsValid())
	{
		Response = MakeShared<FJsonObject>();
		Response->SetBoolField(TEXT("ok"), false);
		Response->SetStringField(TEXT("error"), TEXT("Invalid response from UExplorer.Host: ") + ResponseText.Left(400));
	}
	return Response;
}

TSharedPtr<FJsonObject> FUExplorerDotNetHost::Call(const FString& Cmd)
{
	TSharedRef<FJsonObject> Req = MakeShared<FJsonObject>();
	Req->SetStringField(TEXT("cmd"), Cmd);
	return Call(Req);
}

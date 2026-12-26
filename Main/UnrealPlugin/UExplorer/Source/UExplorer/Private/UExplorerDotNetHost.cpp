#include "UExplorerDotNetHost.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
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

struct FRequiredFramework
{
	FString Name;
	int32 Major = 10;
	int32 Minor = 0;
	bool bRollForwardLatestMajor = true;
};

struct FHostFxrCandidate
{
	int32 Major = 0;
	int32 Minor = 0;
	int32 Patch = 0;
	int32 Score = 0; // higher = better match for required frameworks
	FString DllPath;
	FString RootPath;
};

static TArray<FRequiredFramework> ReadRequiredFrameworks(const FString& RuntimeConfigPath)
{
	TArray<FRequiredFramework> Required;
	FString JsonText;
	if (!FFileHelper::LoadFileToString(JsonText, *RuntimeConfigPath))
		return Required;

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		return Required;

	const TSharedPtr<FJsonObject>* RuntimeOptions = nullptr;
	if (!Root->TryGetObjectField(TEXT("runtimeOptions"), RuntimeOptions) || !RuntimeOptions || !RuntimeOptions->IsValid())
		return Required;

	bool bLatestMajor = true;
	FString RollForward;
	if ((*RuntimeOptions)->TryGetStringField(TEXT("rollForward"), RollForward))
		bLatestMajor = RollForward.Equals(TEXT("LatestMajor"), ESearchCase::IgnoreCase) || RollForward.Equals(TEXT("Major"), ESearchCase::IgnoreCase);

	auto AddFramework = [&Required, bLatestMajor](const TSharedPtr<FJsonObject>& FwObj)
	{
		if (!FwObj.IsValid()) return;
		FString Name, Ver;
		if (!FwObj->TryGetStringField(TEXT("name"), Name) || Name.IsEmpty()) return;
		FwObj->TryGetStringField(TEXT("version"), Ver);
		TArray<FString> Parts;
		Ver.ParseIntoArray(Parts, TEXT("."));
		FRequiredFramework F;
		F.Name = Name;
		F.Major = Parts.IsValidIndex(0) ? FCString::Atoi(*Parts[0]) : 10;
		F.Minor = Parts.IsValidIndex(1) ? FCString::Atoi(*Parts[1]) : 0;
		F.bRollForwardLatestMajor = bLatestMajor;
		Required.Add(MoveTemp(F));
	};

	const TArray<TSharedPtr<FJsonValue>>* Frameworks = nullptr;
	if ((*RuntimeOptions)->TryGetArrayField(TEXT("frameworks"), Frameworks) && Frameworks)
	{
		for (const TSharedPtr<FJsonValue>& Val : *Frameworks)
			AddFramework(Val->AsObject());
	}
	else
	{
		const TSharedPtr<FJsonObject>* SingleFw = nullptr;
		if ((*RuntimeOptions)->TryGetObjectField(TEXT("framework"), SingleFw) && SingleFw)
			AddFramework(*SingleFw);
	}
	return Required;
}

static bool RootHasFramework(const FString& Root, const FRequiredFramework& Fw, bool& bOutExactMajor)
{
	bOutExactMajor = false;
	const FString FwDir = FPaths::Combine(Root, TEXT("shared"), Fw.Name);
	if (!FPaths::DirectoryExists(FwDir))
		return false;

	TArray<FString> Versions;
	IFileManager::Get().FindFiles(Versions, *FPaths::Combine(FwDir, TEXT("*")), false, true);
	for (const FString& Ver : Versions)
	{
		TArray<FString> Parts;
		Ver.ParseIntoArray(Parts, TEXT("."));
		const int32 Major = Parts.IsValidIndex(0) ? FCString::Atoi(*Parts[0]) : 0;
		const int32 Minor = Parts.IsValidIndex(1) ? FCString::Atoi(*Parts[1]) : 0;
		if (Major == Fw.Major && Minor >= Fw.Minor)
		{
			bOutExactMajor = true;
			return true;
		}
		if (Fw.bRollForwardLatestMajor && Major > Fw.Major)
			return true;
	}
	return false;
}

/** Enumerate all candidate hostfxr.dll roots, preferring roots that actually contain every required shared framework. */
static TArray<FHostFxrCandidate> FindHostFxrCandidates(const FString& ManagedDir, const TArray<FRequiredFramework>& Required)
{
	TArray<FString> Roots;
	auto AddRootUnique = [&Roots](const FString& RawPath)
	{
		if (RawPath.IsEmpty()) return;
		FString Norm = FPaths::ConvertRelativePathToFull(RawPath);
		FPaths::NormalizeDirectoryName(Norm);
		if (!FPaths::DirectoryExists(Norm)) return;
		for (const FString& Existing : Roots)
			if (Existing.Equals(Norm, ESearchCase::IgnoreCase)) return;
		Roots.Add(MoveTemp(Norm));
	};

	const FString BundledRoot = !ManagedDir.IsEmpty()
		? FPaths::ConvertRelativePathToFull(FPaths::Combine(ManagedDir, TEXT("dotnet")))
		: FString();
	const FString EngineDotNetRoot = FPaths::ConvertRelativePathToFull(
		FPaths::Combine(FPaths::EngineDir(), TEXT("Binaries"), TEXT("ThirdParty"), TEXT("DotNet"), TEXT("10.0"), TEXT("win-x64")));

	AddRootUnique(BundledRoot);
	AddRootUnique(EngineDotNetRoot);
	AddRootUnique(FPlatformMisc::GetEnvironmentVariable(TEXT("DOTNET_ROOT_X64")));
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

	TArray<FHostFxrCandidate> Candidates;
	for (const FString& Root : Roots)
	{
		bool bAllPresent = Required.Num() > 0;
		bool bAllExact = Required.Num() > 0;
		for (const FRequiredFramework& Fw : Required)
		{
			bool bExact = false;
			if (!RootHasFramework(Root, Fw, bExact))
			{
				bAllPresent = false;
				bAllExact = false;
				break;
			}
			if (!bExact) bAllExact = false;
		}

		const FString FxrDir = FPaths::Combine(Root, TEXT("host"), TEXT("fxr"));
		TArray<FString> Versions;
		IFileManager::Get().FindFiles(Versions, *FPaths::Combine(FxrDir, TEXT("*")), false, true);
		for (const FString& Ver : Versions)
		{
			const FString Dll = FPaths::Combine(FxrDir, Ver, TEXT("hostfxr.dll"));
			if (!FPaths::FileExists(Dll)) continue;
			TArray<FString> Parts;
			Ver.ParseIntoArray(Parts, TEXT("."));
			FHostFxrCandidate C;
			C.Major = Parts.IsValidIndex(0) ? FCString::Atoi(*Parts[0]) : 0;
			C.Minor = Parts.IsValidIndex(1) ? FCString::Atoi(*Parts[1]) : 0;
			C.Patch = Parts.IsValidIndex(2) ? FCString::Atoi(*Parts[2]) : 0;
			// Prefer plugin-bundled private runtime, then Unreal's own bundled DotNet 10, then system/VS installs
			int32 SourceBonus = 0;
			if (!BundledRoot.IsEmpty() && Root.Equals(BundledRoot, ESearchCase::IgnoreCase)) SourceBonus = 80;
			else if (!EngineDotNetRoot.IsEmpty() && Root.Equals(EngineDotNetRoot, ESearchCase::IgnoreCase)) SourceBonus = 60;
			C.Score = (bAllPresent ? (bAllExact ? 200 : 100) : 0) + (C.Major >= 10 ? 10 : 0) + SourceBonus;
			C.DllPath = Dll;
			C.RootPath = Root;
			Candidates.Add(MoveTemp(C));
		}
	}
	Candidates.Sort([](const FHostFxrCandidate& A, const FHostFxrCandidate& B)
	{
		if (A.Score != B.Score) return A.Score > B.Score;
		if (A.Major != B.Major) return A.Major > B.Major;
		if (A.Minor != B.Minor) return A.Minor > B.Minor;
		return A.Patch > B.Patch;
	});
	return Candidates;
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

	const TArray<FRequiredFramework> RequiredFrameworks = ReadRequiredFrameworks(RuntimeConfig);
	const TArray<FHostFxrCandidate> Candidates = FindHostFxrCandidates(ManagedDir, RequiredFrameworks);
	if (Candidates.Num() == 0)
	{
		LastError = TEXT("hostfxr.dll not found. Install the .NET 10 Desktop Runtime (x64) or set DOTNET_ROOT.");
		OutError = LastError;
		return false;
	}

	FString AttemptSummary;
	for (const FHostFxrCandidate& Candidate : Candidates)
	{
		void* DllHandle = FPlatformProcess::GetDllHandle(*Candidate.DllPath);
		if (!DllHandle)
		{
			AttemptSummary += FString::Printf(TEXT(" [%s: LoadLibrary failed]"), *Candidate.RootPath);
			continue;
		}

		const auto InitFn = reinterpret_cast<hostfxr_initialize_for_runtime_config_fn>(FPlatformProcess::GetDllExport(DllHandle, TEXT("hostfxr_initialize_for_runtime_config")));
		const auto GetDelegateFn = reinterpret_cast<hostfxr_get_runtime_delegate_fn>(FPlatformProcess::GetDllExport(DllHandle, TEXT("hostfxr_get_runtime_delegate")));
		const auto CloseFn = reinterpret_cast<hostfxr_close_fn>(FPlatformProcess::GetDllExport(DllHandle, TEXT("hostfxr_close")));
		if (!InitFn || !GetDelegateFn || !CloseFn)
		{
			AttemptSummary += FString::Printf(TEXT(" [%s: missing hostfxr exports]"), *Candidate.RootPath);
			FPlatformProcess::FreeDllHandle(DllHandle);
			continue;
		}

		FString NativeRoot = Candidate.RootPath;
		FString NativeConfig = RuntimeConfig;
		FString NativeAssembly = AssemblyPath;
		FPaths::MakePlatformFilename(NativeRoot);
		FPaths::MakePlatformFilename(NativeConfig);
		FPaths::MakePlatformFilename(NativeAssembly);

		hostfxr_initialize_parameters Params;
		Params.size = sizeof(hostfxr_initialize_parameters);
		Params.host_path = nullptr;
		Params.dotnet_root = *NativeRoot;

		hostfxr_handle Ctx = nullptr;
		const int32 InitRc = InitFn(*NativeConfig, &Params, &Ctx);
		if (InitRc < 0 || !Ctx)
		{
			UE_LOG(LogUExplorerDotNet, Warning, TEXT("hostfxr candidate '%s' (%s) failed with 0x%08x; trying next candidate"), *NativeRoot, *Candidate.DllPath, static_cast<uint32>(InitRc));
			AttemptSummary += FString::Printf(TEXT(" [%s: 0x%08x]"), *NativeRoot, static_cast<uint32>(InitRc));
			if (Ctx) CloseFn(Ctx);
			FPlatformProcess::FreeDllHandle(DllHandle);
			continue;
		}

		void* LoadFnPtr = nullptr;
		const int32 DelRc = GetDelegateFn(Ctx, hdt_load_assembly_and_get_function_pointer, &LoadFnPtr);
		CloseFn(Ctx);
		if (DelRc < 0 || !LoadFnPtr)
		{
			UE_LOG(LogUExplorerDotNet, Warning, TEXT("hostfxr delegate failed for '%s' (%s) with 0x%08x; trying next candidate"), *NativeRoot, *Candidate.DllPath, static_cast<uint32>(DelRc));
			AttemptSummary += FString::Printf(TEXT(" [%s: delegate 0x%08x]"), *NativeRoot, static_cast<uint32>(DelRc));
			FPlatformProcess::FreeDllHandle(DllHandle);
			continue;
		}
		const auto LoadAssembly = reinterpret_cast<load_assembly_and_get_function_pointer_fn>(LoadFnPtr);

		const TCHAR* TypeName = TEXT("UExplorer.Host.HostExports, UExplorer.Host");
		void* CallPtr = nullptr;
		void* FreePtr = nullptr;
		int32 Rc = LoadAssembly(*NativeAssembly, TypeName, TEXT("Call"), UNMANAGEDCALLERSONLY_METHOD, nullptr, &CallPtr);
		if (Rc < 0 || !CallPtr)
		{
			LastError = FString::Printf(TEXT("Could not bind UExplorer.Host.HostExports.Call (0x%08x) using '%s'"), static_cast<uint32>(Rc), *NativeRoot);
			HostFxrDll = DllHandle;
			OutError = LastError;
			return false;
		}
		Rc = LoadAssembly(*NativeAssembly, TypeName, TEXT("FreeString"), UNMANAGEDCALLERSONLY_METHOD, nullptr, &FreePtr);
		if (Rc < 0 || !FreePtr)
		{
			LastError = FString::Printf(TEXT("Could not bind UExplorer.Host.HostExports.FreeString (0x%08x) using '%s'"), static_cast<uint32>(Rc), *Candidate.RootPath);
			HostFxrDll = DllHandle;
			OutError = LastError;
			return false;
		}

		HostFxrDll = DllHandle;
		CallFn = reinterpret_cast<FCallFn>(CallPtr);
		FreeFn = reinterpret_cast<FFreeFn>(FreePtr);
		UE_LOG(LogUExplorerDotNet, Display, TEXT("UExplorer.Host loaded (%s, hostfxr %s, root %s)"), *AssemblyPath, *Candidate.DllPath, *Candidate.RootPath);
		return true;
	}

	LastError = FString::Printf(TEXT("Could not initialize .NET 10 Desktop Runtime (x64) for UExplorer.Host. Install .NET 10 Desktop Runtime (x64) and restart the editor. Tried:%s"), *AttemptSummary);
	OutError = LastError;
	return false;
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

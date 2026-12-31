#include "UExplorerShaderTranslator.h"
#include "UExplorerAssetImporter.h"
#include "MaterialShared.h"
#include "Shader.h"
#include "ShaderCompiler.h"
#include "VertexFactory.h"
#include "Misc/Compression.h"
#include "HAL/PlatformProcess.h"
#include "Interfaces/IPluginManager.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionIf.h"
#include "Materials/MaterialExpressionPanner.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionRuntimeVirtualTextureSample.h"
#include "Materials/MaterialExpressionRuntimeVirtualTextureSampleParameter.h"
#if !defined(UEXPLORER_HEADLESS)
#include "Misc/EngineVersionComparison.h"
#include "UObject/UnrealType.h"
#include "Serialization/MemoryLayout.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialFunction.h"
#endif
#include "Materials/MaterialExpressionDesaturation.h"
#include "Materials/MaterialExpressionFresnel.h"
#include "Engine/Texture2D.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Serialization/JsonSerializer.h"
#if !defined(UEXPLORER_HEADLESS)
#include "Serialization/JsonWriter.h"
#endif

#include "UExplorerShaderOutputs.h"

using UExplorer::Shader::FRootOutputSlot;
using UExplorer::Shader::CollectRootOutputSlots;

DEFINE_LOG_CATEGORY_STATIC(LogUExplorerShaderReport, Log, All);

FString FUExplorerShaderTranslator::WriteMaterialHlslReport(
	UMaterial* Material,
	const TSharedPtr<FJsonObject>& MatObj)
{
	if (!Material) return FString();

	FString BaseDir;
	if (TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("UExplorer")))
	{
		BaseDir = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Saved"), TEXT("HLSLReports"));
	}
	else
	{
		BaseDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("UExplorer"), TEXT("HLSLReports"));
	}
	IFileManager::Get().MakeDirectory(*BaseDir, true);

	const FString SafeMatName = FUExplorerAssetImporter::SanitizeAssetName(Material->GetName());
	const FString ReportPath = FPaths::Combine(BaseDir, SafeMatName + TEXT("_hlslreport.txt"));

	// Collect UE graph stats
	int32 TotalNodes = 0, IfCount = 0, TexSampleCount = 0, MfCount = 0, ParamCount = 0;
	TArray<FString> UsedMfNames;
	for (UMaterialExpression* E : Material->GetExpressions())
	{
		if (!E) continue;
		++TotalNodes;
		if (Cast<UMaterialExpressionIf>(E)) ++IfCount;
		if (Cast<UMaterialExpressionTextureBase>(E) || Cast<UMaterialExpressionRuntimeVirtualTextureSample>(E)) ++TexSampleCount;
		if (Cast<UMaterialExpressionScalarParameter>(E) || Cast<UMaterialExpressionVectorParameter>(E) ||
		    Cast<UMaterialExpressionTextureSampleParameter2D>(E) || Cast<UMaterialExpressionRuntimeVirtualTextureSampleParameter>(E))
			++ParamCount;
		if (const UMaterialExpressionMaterialFunctionCall* MF = Cast<UMaterialExpressionMaterialFunctionCall>(E))
		{
			++MfCount;
			if (MF->MaterialFunction) UsedMfNames.AddUnique(MF->MaterialFunction->GetName());
		}
		else if (Cast<UMaterialExpressionDesaturation>(E)) UsedMfNames.AddUnique(TEXT("Desaturation"));
		else if (Cast<UMaterialExpressionPanner>(E)) UsedMfNames.AddUnique(TEXT("Panner"));
		else if (Cast<UMaterialExpressionFresnel>(E)) UsedMfNames.AddUnique(TEXT("Fresnel"));
	}

	TArray<FRootOutputSlot> ConnectedSlots;
	CollectRootOutputSlots(Material, ConnectedSlots);
	TArray<FString> ConnectedNames;
	for (const FRootOutputSlot& S : ConnectedSlots) ConnectedNames.Add(S.Name);

	FString PakPkgPath, BlendModeStr, ShadingModelStr, DomainStr, PsShaderType, PsVertexFactory, VsShaderType;
	FString PakPsAsm, PakVsAsm, PakDistAsm;
	if (MatObj.IsValid())
	{
		MatObj->TryGetStringField(TEXT("PackagePath"), PakPkgPath);
		MatObj->TryGetStringField(TEXT("BlendMode"), BlendModeStr);
		MatObj->TryGetStringField(TEXT("ShadingModel"), ShadingModelStr);
		MatObj->TryGetStringField(TEXT("MaterialDomain"), DomainStr);
		MatObj->TryGetStringField(TEXT("PsShaderType"), PsShaderType);
		MatObj->TryGetStringField(TEXT("PsVertexFactory"), PsVertexFactory);
		MatObj->TryGetStringField(TEXT("VsShaderType"), VsShaderType);
		MatObj->TryGetStringField(TEXT("PixelShaderAsm"), PakPsAsm);
		MatObj->TryGetStringField(TEXT("VertexShaderAsm"), PakVsAsm);
		MatObj->TryGetStringField(TEXT("DistortionShaderAsm"), PakDistAsm);
	}

	// Extract UE compiled HLSL + compile & disassemble SM5 DXBC (Pixel + Vertex/WPO + Distortion)
	FString UeCompiledHlsl;
	FString UePsDxbcAsm, UeVsDxbcAsm, UeDistDxbcAsm;
	FString RawUePsDxbcAsm, RawUeVsDxbcAsm, RawUeDistDxbcAsm;
	FString UePsShaderType, UeVsShaderType, UeDistShaderType, UeDecalEmissiveShaderType;
	FString RawUeDecalEmissiveDxbcAsm;
	TArray<FString> CompileErrors;
#if !defined(UEXPLORER_HEADLESS)
	TMap<FString, FString> PsUniformBuffers, VsUniformBuffers, DecalEmissiveUniformBuffers;
	TMap<FString, uint32> ViewCbMembers;
	TArray<TSharedPtr<FJsonValue>> UeTextures2DJson;
	TArray<TSharedPtr<FJsonValue>> UeTextures3DJson;
	TArray<TSharedPtr<FJsonValue>> UeVsCompactionJson;
	TArray<TSharedPtr<FJsonValue>> PsSrvsJson, VsSrvsJson, DecalEmissiveSrvsJson;
	TArray<TSharedPtr<FJsonValue>> PsUbSlotsJson, VsUbSlotsJson, DecalEmissiveUbSlotsJson;
	int32 UePreshaderFloat4Count = 0;
	int32 PsMaterialCbIndex = -1, VsMaterialCbIndex = -1, DecalEmissiveMaterialCbIndex = -1;
	int32 BestDecalEmissiveScore = -1000000;
#endif

	auto IsDxbcDclOpcode = [](uint32 Op) -> bool
	{
		// DCL_RESOURCE..DCL_GLOBAL_FLAGS, DCL_STREAM..DCL_RESOURCE_STRUCTURED,
		// DCL_GS_INSTANCE_COUNT. LD_STRUCTURED (167) is executable.
		return (Op >= 88u && Op <= 106u) || (Op >= 143u && Op <= 162u) || Op == 206u;
	};
	auto ParseShexOperand = [](auto& Self, const uint32* Dw, int32 Count, int32& Pos, TArray<TArray<uint32>>& OutImms) -> void
	{
		if (Pos >= Count) return;
		const uint32 Tok0 = Dw[Pos++];
		uint32 Ext = (Tok0 >> 31) & 1u;
		while (Ext && Pos < Count)
		{
			const uint32 Et = Dw[Pos++];
			Ext = (Et >> 31) & 1u;
		}
		const uint32 NumComp = Tok0 & 0x3u;
		const uint32 OpType = (Tok0 >> 12) & 0xFFu;
		const uint32 IdxDim = (Tok0 >> 20) & 0x3u;
		if (OpType == 4u)
		{
			const int32 Cnt = (NumComp == 1u) ? 1 : ((NumComp == 2u) ? 4 : 0);
			TArray<uint32> Words;
			Words.Reserve(Cnt);
			for (int32 c = 0; c < Cnt && Pos < Count; ++c)
				Words.Add(Dw[Pos++]);
			OutImms.Add(MoveTemp(Words));
		}
		else if (OpType == 5u)
		{
			const int32 Skip = (NumComp == 1u) ? 2 : ((NumComp == 2u) ? 8 : 0);
			Pos += Skip;
		}
		for (uint32 d = 0; d < IdxDim; ++d)
		{
			const uint32 Rep = (Tok0 >> (22u + 3u * d)) & 0x7u;
			if (Rep == 0u) Pos += 1;
			else if (Rep == 1u) Pos += 2;
			else if (Rep == 2u || Rep == 3u || Rep == 4u)
			{
				if (Rep == 3u) Pos += 1;
				else if (Rep == 4u) Pos += 2;
				Self(Self, Dw, Count, Pos, OutImms);
			}
		}
	};
	auto ExtractDxbcInstImms = [&](const uint8* DxbcPtr, uint32 DxbcLen) -> TArray<TArray<TArray<uint32>>>
	{
		TArray<TArray<TArray<uint32>>> Result;
		if (!DxbcPtr || DxbcLen < 32) return Result;
		uint32 ChunkCnt = 0;
		FMemory::Memcpy(&ChunkCnt, DxbcPtr + 28, sizeof(uint32));
		if (32u + ChunkCnt * 4u > DxbcLen) return Result;
		const uint8* ShexPtr = nullptr;
		uint32 ShexSize = 0;
		for (uint32 ci = 0; ci < ChunkCnt; ++ci)
		{
			uint32 Off = 0;
			FMemory::Memcpy(&Off, DxbcPtr + 32 + ci * 4, sizeof(uint32));
			if (Off + 8u > DxbcLen) continue;
			if ((DxbcPtr[Off] == 'S' && DxbcPtr[Off + 1] == 'H' && DxbcPtr[Off + 2] == 'E' && DxbcPtr[Off + 3] == 'X') ||
				(DxbcPtr[Off] == 'S' && DxbcPtr[Off + 1] == 'H' && DxbcPtr[Off + 2] == 'D' && DxbcPtr[Off + 3] == 'R'))
			{
				FMemory::Memcpy(&ShexSize, DxbcPtr + Off + 4, sizeof(uint32));
				if (Off + 8u + ShexSize <= DxbcLen)
					ShexPtr = DxbcPtr + Off + 8;
				break;
			}
		}
		if (!ShexPtr || ShexSize < 8u) return Result;
		const uint32 NumDw = ShexSize / 4u;
		TArray<uint32> Dwords;
		Dwords.SetNumUninitialized(static_cast<int32>(NumDw));
		FMemory::Memcpy(Dwords.GetData(), ShexPtr, NumDw * sizeof(uint32));
		const int32 TotalDw = static_cast<int32>(FMath::Min(NumDw, Dwords[1]));
		int32 p = 2;
		while (p < TotalDw)
		{
			const uint32 Tok0 = Dwords[p];
			const uint32 Op = Tok0 & 0x7FFu;
			if (Op == 53u) // CUSTOMDATA (including immediate constant buffers)
			{
				const uint32 CLen = (p + 1 < TotalDw) ? Dwords[p + 1] : 0u;
				if (CLen < 2u || CLen > static_cast<uint32>(TotalDw - p)) return {};
				p += static_cast<int32>(CLen);
				continue;
			}
			const uint32 ILen = (Tok0 >> 24) & 0x7Fu;
			if (ILen == 0u || p + static_cast<int32>(ILen) > TotalDw) break;
			const int32 InstStart = p;
			const int32 InstEnd = p + static_cast<int32>(ILen);
			p = InstEnd;
			if (IsDxbcDclOpcode(Op)) continue;
			int32 OpPos = InstStart + 1;
			uint32 Ext = (Tok0 >> 31) & 1u;
			while (Ext && OpPos < InstEnd)
			{
				const uint32 Et = Dwords[OpPos++];
				Ext = (Et >> 31) & 1u;
			}
			TArray<TArray<uint32>> InstImms;
			while (OpPos < InstEnd)
				ParseShexOperand(ParseShexOperand, Dwords.GetData(), InstEnd, OpPos, InstImms);
			Result.Add(MoveTemp(InstImms));
		}
		return Result;
	};
	auto RestoreExactDxbcFloats = [&](const uint8* DxbcPtr, uint32 DxbcLen, const FString& FcAsm) -> FString
	{
		const TArray<TArray<TArray<uint32>>> InstImms = ExtractDxbcInstImms(DxbcPtr, DxbcLen);
		if (InstImms.Num() == 0) return FcAsm;
		TArray<FString> Lines;
		FcAsm.ParseIntoArrayLines(Lines, false);
		TArray<int32> ExecIdxs;
		int32 IcbDepth = 0;
		for (int32 li = 0; li < Lines.Num(); ++li)
		{
			const FString S = Lines[li].TrimStartAndEnd();
			if (S.IsEmpty() || S.StartsWith(TEXT("//"))) continue;
			if (IcbDepth > 0 || S.StartsWith(TEXT("dcl_immediateConstantBuffer")))
			{
				for (int32 i = 0; i < S.Len(); ++i)
				{
					if (S[i] == TEXT('{')) ++IcbDepth;
					if (S[i] == TEXT('}')) --IcbDepth;
				}
				continue;
			}
			if (S.StartsWith(TEXT("vs_")) || S.StartsWith(TEXT("ps_")) || S.StartsWith(TEXT("cs_")) ||
				S.StartsWith(TEXT("gs_")) || S.StartsWith(TEXT("hs_")) || S.StartsWith(TEXT("ds_")) ||
				S.StartsWith(TEXT("dcl_")))
				continue;
			ExecIdxs.Add(li);
		}
		if (ExecIdxs.Num() != InstImms.Num())
		{
			UE_LOG(LogUExplorerShaderReport, Warning, TEXT("DXBC literal restoration skipped: %d assembly instructions vs %d bytecode instructions"), ExecIdxs.Num(), InstImms.Num());
			return FcAsm;
		}
		for (int32 ei = 0; ei < ExecIdxs.Num(); ++ei)
		{
			const TArray<TArray<uint32>>& ImmList = InstImms[ei];
			if (ImmList.Num() == 0) continue;
			const int32 LineIdx = ExecIdxs[ei];
			const FString& Ln = Lines[LineIdx];
			int32 CmtPos = Ln.Find(TEXT("//"));
			const FString CodePart = (CmtPos != INDEX_NONE) ? Ln.Left(CmtPos) : Ln;
			const FString CmtPart = (CmtPos != INDEX_NONE) ? Ln.Mid(CmtPos) : FString();

			struct FLitSpan { int32 Start; int32 End; FString Inner; };
			TArray<FLitSpan> Spans;
			int32 SearchFrom = 0;
			while (SearchFrom < CodePart.Len())
			{
				const int32 LPos = CodePart.Find(TEXT("l("), ESearchCase::CaseSensitive, ESearchDir::FromStart, SearchFrom);
				if (LPos == INDEX_NONE) break;
				const int32 RPos = CodePart.Find(TEXT(")"), ESearchCase::CaseSensitive, ESearchDir::FromStart, LPos + 2);
				if (RPos == INDEX_NONE) break;
				const bool bValidPrefix = (LPos == 0) || (!FChar::IsAlnum(CodePart[LPos - 1]) && CodePart[LPos - 1] != TEXT('_'));
				if (bValidPrefix)
					Spans.Add({ LPos, RPos + 1, CodePart.Mid(LPos + 2, RPos - LPos - 2) });
				SearchFrom = RPos + 1;
			}
			if (Spans.Num() == 0 || Spans.Num() != ImmList.Num()) continue;
			FString NewCode;
			int32 Last = 0;
			for (int32 mi = 0; mi < Spans.Num(); ++mi)
			{
				NewCode += CodePart.Mid(Last, Spans[mi].Start - Last);
				TArray<FString> Toks;
				Spans[mi].Inner.ParseIntoArray(Toks, TEXT(","), true);
				const TArray<uint32>& Words = ImmList[mi];
				if (Toks.Num() == Words.Num())
				{
					TArray<FString> NewToks;
					NewToks.Reserve(Toks.Num());
					for (int32 ti = 0; ti < Toks.Num(); ++ti)
					{
						const FString Tok = Toks[ti].TrimStartAndEnd();
						if (!Tok.Contains(TEXT("0x"), ESearchCase::IgnoreCase) && (Tok.Contains(TEXT(".")) || Tok.Contains(TEXT("e"), ESearchCase::IgnoreCase)))
						{
							float Fv = 0.0f;
							FMemory::Memcpy(&Fv, &Words[ti], sizeof(float));
							if (FMath::IsFinite(Fv))
							{
								FString Rep = FString::Printf(TEXT("%.9g"), Fv);
								if (!Rep.Contains(TEXT(".")) && !Rep.Contains(TEXT("e"), ESearchCase::IgnoreCase))
									Rep += TEXT(".0");
								NewToks.Add(Rep);
								continue;
							}
						}
						NewToks.Add(Tok);
					}
					NewCode += TEXT("l(") + FString::Join(NewToks, TEXT(", ")) + TEXT(")");
				}
				else
				{
					NewCode += CodePart.Mid(Spans[mi].Start, Spans[mi].End - Spans[mi].Start);
				}
				Last = Spans[mi].End;
			}
			NewCode += CodePart.Mid(Last);
			Lines[LineIdx] = NewCode + CmtPart;
		}
		return FString::Join(Lines, TEXT("\n"));
	};

	auto DisassembleDxbcBuffer = [&](const uint8* Data, int32 Size) -> FString
	{
		if (!Data || Size < 32) return FString();
		// Locate "DXBC" magic inside UE's shader code container
		int32 DxbcOffset = -1;
		for (int32 i = 0; i <= Size - 32; ++i)
		{
			if (Data[i] == 'D' && Data[i + 1] == 'X' && Data[i + 2] == 'B' && Data[i + 3] == 'C')
			{
				uint32 BlobSize = 0;
				FMemory::Memcpy(&BlobSize, Data + i + 24, sizeof(uint32));
				if (BlobSize >= 32 && static_cast<int64>(i) + static_cast<int64>(BlobSize) <= Size)
				{
					DxbcOffset = i;
					break;
				}
			}
		}
		if (DxbcOffset < 0) return FString();
		uint32 DxbcSize = 0;
		FMemory::Memcpy(&DxbcSize, Data + DxbcOffset + 24, sizeof(uint32));

#if PLATFORM_WINDOWS
		static void* D3DCompilerDll = FPlatformProcess::GetDllHandle(TEXT("d3dcompiler_47.dll"));
		struct ID3DBlobMin
		{
			virtual long __stdcall QueryInterface(const void*, void**) = 0;
			virtual unsigned long __stdcall AddRef() = 0;
			virtual unsigned long __stdcall Release() = 0;
			virtual void* __stdcall GetBufferPointer() = 0;
			virtual SIZE_T __stdcall GetBufferSize() = 0;
		};
		typedef long(__stdcall* PFN_D3DDisassemble)(const void*, SIZE_T, uint32, const char*, ID3DBlobMin**);
		static PFN_D3DDisassemble FnDisassemble = D3DCompilerDll
			? reinterpret_cast<PFN_D3DDisassemble>(FPlatformProcess::GetDllExport(D3DCompilerDll, TEXT("D3DDisassemble")))
			: nullptr;
		if (!FnDisassemble) return FString();

		ID3DBlobMin* OutBlob = nullptr;
		const long Hr = FnDisassemble(Data + DxbcOffset, DxbcSize, 0, nullptr, &OutBlob);
		if (Hr >= 0 && OutBlob)
		{
			const char* Txt = static_cast<const char*>(OutBlob->GetBufferPointer());
			// D3DDisassemble includes its terminating NUL in GetBufferSize().
			// A counted copy would treat it as an extra instruction after ret.
			FString Result(UTF8_TO_TCHAR(Txt));
			OutBlob->Release();
			return RestoreExactDxbcFloats(Data + DxbcOffset, DxbcSize, Result);
		}
#endif
		return FString();
	};

	{
		// Always target SP_PCD3D_SM5 so UE compiles real DXBC (matching Fortnite Pak SM5 DXBC 1:1)
		FMaterialResource* TempResPtr = new FMaterialResource();
		FMaterialResource& TempRes = *TempResPtr;
#if !defined(UEXPLORER_HEADLESS)
#if UE_VERSION_OLDER_THAN(5, 7, 0)
		TempRes.SetMaterial(Material, nullptr, ERHIFeatureLevel::SM5, EMaterialQualityLevel::High);
#else
		TempRes.SetMaterial(Material, nullptr, SP_PCD3D_SM5, EMaterialQualityLevel::High);
#endif
#else
		TempRes.SetMaterial(Material, nullptr, SP_PCD3D_SM5, EMaterialQualityLevel::High);
#endif
		TempRes.GetMaterialExpressionSource(UeCompiledHlsl);
		CompileErrors = TempRes.GetCompileErrors();

		if (CompileErrors.Num() == 0 && GShaderCompilingManager)
		{
#if !defined(UEXPLORER_HEADLESS)
#if UE_VERSION_OLDER_THAN(5, 7, 0)
			TempRes.CacheShaders(SP_PCD3D_SM5, EMaterialShaderPrecompileMode::Default);
#else
			TempRes.CacheShaders(EMaterialShaderPrecompileMode::Default);
#endif
#else
			TempRes.CacheShaders(EMaterialShaderPrecompileMode::Default);
#endif
			TempRes.FinishCompilation();

			FMaterialShaderMap* ShaderMap = TempRes.GetGameThreadShaderMap();
			FShaderMapResourceCode* ResCode = ShaderMap ? ShaderMap->GetResourceCode() : nullptr;
			if (ShaderMap && ResCode)
			{
				TMap<FShaderId, TShaderRef<FShader>> ShaderList;
				ShaderMap->GetShaderList(ShaderList);
				UE_LOG(LogUExplorerShaderReport, Display, TEXT("DXBC Extract '%s': ShaderList=%d, ResCode=%d"),
					*Material->GetName(), ShaderList.Num(), ResCode->ShaderCodeResources.Num());

				int32 BestPsScore = -1000000, BestVsScore = -1000000, BestDistScore = -1000000;

				for (const TPair<FShaderId, TShaderRef<FShader>>& Pair : ShaderList)
				{
					const TShaderRef<FShader>& SRef = Pair.Value;
					if (!SRef.IsValid()) continue;
					const int32 ResIdx = SRef->GetResourceIndex();
					if (!ResCode->ShaderCodeResources.IsValidIndex(ResIdx)) continue;

					const FString TypeName = SRef.GetType() ? FString(SRef.GetType()->GetName()) : FString();
					const EShaderFrequency Freq = SRef->GetFrequency();
					FString VfName;
					int32 PermId = 0;
#if !defined(UEXPLORER_HEADLESS)
					VfName = Pair.Key.VFType ? FString(Pair.Key.VFType->GetName()) : FString();
					PermId = Pair.Key.PermutationId;
#endif

					// Prefer BasePass / Decal / Slate / PostProcess / LightFunction / Distortion shaders
					const bool bIsDecalEmissivePS = (Freq == SF_Pixel) &&
						Material->MaterialDomain == MD_DeferredDecal &&
						TypeName.Contains(TEXT("DeferredDecalEmissivePS"));
					const bool bIsPreferredPS = (Freq == SF_Pixel) && (
						TypeName.Contains(TEXT("BasePassPS")) || TypeName.Contains(TEXT("DeferredDecalPS")) ||
						TypeName.Contains(TEXT("SlateMaterialShaderPS")) || TypeName.Contains(TEXT("PostProcessMaterialPS")) ||
						TypeName.Contains(TEXT("LightFunctionPS")));
					const bool bIsPreferredVS = (Freq == SF_Vertex) && (
						TypeName.Contains(TEXT("BasePassVS")) || TypeName.Contains(TEXT("DeferredDecalVS")) ||
						TypeName.Contains(TEXT("SlateMaterialShaderVS")) || TypeName.Contains(TEXT("PostProcessMaterialVS")));
					const bool bIsDistPS = (Freq == SF_Pixel) && TypeName.Contains(TEXT("Distortion"));

					if (!bIsPreferredPS && !bIsPreferredVS && !bIsDistPS && !bIsDecalEmissivePS) continue;

					int32 Score = 0;
					if (!PsShaderType.IsEmpty() && Freq == SF_Pixel && TypeName.Equals(PsShaderType, ESearchCase::IgnoreCase)) Score += 1000;
					if (!VsShaderType.IsEmpty() && Freq == SF_Vertex && TypeName.Equals(VsShaderType, ESearchCase::IgnoreCase)) Score += 1000;
					if (Material->MaterialDomain == MD_DeferredDecal && TypeName.Contains(TEXT("DeferredDecal"))) Score += 500;
					else if (Material->MaterialDomain == MD_PostProcess && TypeName.Contains(TEXT("PostProcessMaterial"))) Score += 500;
					else if (Material->MaterialDomain == MD_UI && TypeName.Contains(TEXT("SlateMaterialShader"))) Score += 500;
					else if (Material->MaterialDomain == MD_LightFunction && TypeName.Contains(TEXT("LightFunction"))) Score += 500;
					if (TypeName.Contains(TEXT("NoLightMapPolicy"))) Score += 200;
					else if (TypeName.Contains(TEXT("LightMap"))) Score -= 100;
					// UE4's extended sprite factory was folded into UE5's sprite factory.
					// Only the pixel stage has a source factory recorded in the export.
					if (Freq == SF_Pixel && PsVertexFactory == TEXT("FNiagaraSpriteVertexFactoryEx") &&
						VfName == TEXT("FNiagaraSpriteVertexFactory")) Score += 160;
					else if (!PsVertexFactory.IsEmpty() && !VfName.IsEmpty() && VfName.Contains(PsVertexFactory)) Score += 160;
					else if (VfName == TEXT("FLocalVertexFactory")) Score += 120;
					else if (VfName.Contains(TEXT("LocalVertexFactory"))) Score += 100;
					if (TypeName.Contains(TEXT("InstancedStereo"))) Score -= 60;
					if (PermId == 0) Score += 20;
					else Score -= FMath::Min(PermId, 50);

					if (bIsDistPS && Score <= BestDistScore) continue;
					if (bIsDecalEmissivePS)
					{
#if !defined(UEXPLORER_HEADLESS)
						if (Score <= BestDecalEmissiveScore) continue;
#else
						continue;
#endif
					}
					if (!bIsDistPS && !bIsDecalEmissivePS && bIsPreferredPS && Score <= BestPsScore) continue;
					if (bIsPreferredVS && Score <= BestVsScore) continue;

					const FShaderCodeResource& CodeRes = ResCode->ShaderCodeResources[ResIdx];
					FSharedBuffer CodeBuf = CodeRes.GetCodeBuffer();
					TConstArrayView<uint8> View = CodeRes.GetCodeView();
					TArray<uint8> Uncompressed;
					const int32 UncompSize = CodeRes.GetUncompressedSize();
					if (static_cast<int32>(CodeBuf.GetSize()) != UncompSize && UncompSize > 0)
					{
						Uncompressed.SetNumUninitialized(UncompSize);
						if (FCompression::UncompressMemory(GetShaderCompressionFormat(), Uncompressed.GetData(), UncompSize, CodeBuf.GetData(), static_cast<int32>(CodeBuf.GetSize())))
						{
							View = MakeConstArrayView(Uncompressed.GetData(), UncompSize);
						}
					}

					const FString Disasm = DisassembleDxbcBuffer(View.GetData(), View.Num());
					if (Disasm.IsEmpty()) continue;

					// Strip engine-only boilerplate for quick human-readable inspection
					auto StripEngineBoilerplate = [](const FString& InAsm) -> FString
					{
						TArray<FString> InLines;
						InAsm.ParseIntoArrayLines(InLines, false);
						FString Out;
						Out.Reserve(InAsm.Len());
						int32 IfDepth = 0;
						bool bInElse = false;
						for (const FString& Raw : InLines)
						{
							FString L = Raw.TrimStartAndEnd();
							if (L.IsEmpty() || L.StartsWith(TEXT("//")) || L.StartsWith(TEXT("dcl_")))
								continue;
							if (L.StartsWith(TEXT("if_nz")) || L.StartsWith(TEXT("if_z"))) { ++IfDepth; bInElse = false; continue; }
							if (L.StartsWith(TEXT("else"))) { if (IfDepth == 1) bInElse = true; continue; }
							if (L.StartsWith(TEXT("endif"))) { if (IfDepth > 0) --IfDepth; if (IfDepth == 0) bInElse = false; continue; }
							if (IfDepth > 0 && !bInElse) continue;
							if (L.StartsWith(TEXT("ld_structured_indexable")) || L.StartsWith(TEXT("imad ")) ||
							    L.StartsWith(TEXT("imul ")) || L.StartsWith(TEXT("ult ")) || L.StartsWith(TEXT("ine ")) ||
							    L.StartsWith(TEXT("ieq ")) || L.StartsWith(TEXT("ushr ")) || L.StartsWith(TEXT("utof ")))
								continue;
							Out += L + TEXT("\n");
						}
						return Out;
					};

					const FString Header = FString::Printf(TEXT("%s | VF=%s | Perm=%d"), *TypeName, VfName.IsEmpty() ? TEXT("None") : *VfName, PermId);
					const FString CleanDisasm = StripEngineBoilerplate(Disasm);
					const FString RawWithHeader = FString::Printf(TEXT("// UE ShaderType: %s\n%s"), *Header, *Disasm);
#if !defined(UEXPLORER_HEADLESS)
					auto ExtractBindingsMeta = [&ViewCbMembers](const TShaderRef<FShader>& ShaderRef, bool bPreferVsMatUb,
						TMap<FString, FString>& OutUbs, int32& OutMatCbIdx,
						TArray<TSharedPtr<FJsonValue>>& OutSrvs, TArray<TSharedPtr<FJsonValue>>& OutUbSlots)
					{
						OutUbs.Empty();
						OutSrvs.Reset();
						OutUbSlots.Reset();
						OutMatCbIdx = -1;

						const FShaderUniformBufferParameter& DirectMatUb = ShaderRef->GetUniformBufferParameter(FHashedName(TEXT("Material")));
						if (DirectMatUb.IsBound())
						{
							OutMatCbIdx = static_cast<int32>(DirectMatUb.GetBaseIndex());
						}
						else if (const FShaderType* SType = ShaderRef.GetType())
						{
							static const FTypeLayoutDesc* MatShaderDesc = FTypeLayoutDesc::Find(FHashedName(TEXT("FMaterialShader")).GetHash());
							if (MatShaderDesc && SType->GetLayout().IsDerivedFrom(*MatShaderDesc))
							{
								const uint32 BaseOff = SType->GetLayout().GetOffsetToBase(*MatShaderDesc);
								const uint8* ShaderBytes = reinterpret_cast<const uint8*>(ShaderRef.GetShader());
								uint32 OffPs = MAX_uint32, OffVs = MAX_uint32;
								for (const FFieldLayoutDesc* F = MatShaderDesc->Fields; F; F = F->Next)
								{
									if (F->Name && FCString::Strcmp(F->Name, TEXT("MaterialUniformBuffer")) == 0) OffPs = F->Offset;
									else if (F->Name && FCString::Strcmp(F->Name, TEXT("MaterialUniformBufferVS")) == 0) OffVs = F->Offset;
								}
								auto TryReadUb = [&](uint32 FieldOff) -> int32
								{
									if (FieldOff == MAX_uint32 || !ShaderBytes) return -1;
									const FShaderUniformBufferParameter* Param = reinterpret_cast<const FShaderUniformBufferParameter*>(ShaderBytes + BaseOff + FieldOff);
									return (Param && Param->IsBound()) ? static_cast<int32>(Param->GetBaseIndex()) : -1;
								};
								const int32 PrimaryIdx = TryReadUb(bPreferVsMatUb ? OffVs : OffPs);
								const int32 SecondaryIdx = TryReadUb(bPreferVsMatUb ? OffPs : OffVs);
								OutMatCbIdx = (PrimaryIdx >= 0) ? PrimaryIdx : SecondaryIdx;
							}
						}

						for (int32 CbIdx = 0; CbIdx < 16; ++CbIdx)
						{
							if (const FShaderParametersMetadata* UbMeta = ShaderRef->FindAutomaticallyBoundUniformBufferStruct(CbIdx))
							{
								const FString UbName(UbMeta->GetShaderVariableName());
								OutUbs.Add(FString::FromInt(CbIdx), UbName);
								if (UbName.Equals(TEXT("View")) && ViewCbMembers.Num() == 0)
								{
									for (const FShaderParametersMetadata::FMember& M : UbMeta->GetMembers())
									{
										ViewCbMembers.Add(M.GetName(), M.GetOffset());
									}
								}
							}
						}
						for (const FShaderUniformBufferParameterInfo& UbInfo : ShaderRef->ParameterMapInfo.UniformBuffers)
						{
							OutUbSlots.Add(MakeShared<FJsonValueNumber>(static_cast<int32>(UbInfo.BaseIndex)));
						}
						for (const FShaderResourceParameterInfo& SrvInfo : ShaderRef->ParameterMapInfo.SRVs)
						{
							TSharedRef<FJsonObject> SObj = MakeShared<FJsonObject>();
							SObj->SetNumberField(TEXT("t"), static_cast<int32>(SrvInfo.BaseIndex));
							SObj->SetNumberField(TEXT("cb"), static_cast<int32>(SrvInfo.BufferIndex));
							SObj->SetNumberField(TEXT("type"), static_cast<int32>(SrvInfo.Type));
							OutSrvs.Add(MakeShared<FJsonValueObject>(SObj));
						}
					};
#endif
					if (bIsDistPS)
					{
						BestDistScore = Score;
						UeDistShaderType = Header;
						RawUeDistDxbcAsm = RawWithHeader;
						UeDistDxbcAsm = FString::Printf(TEXT("// UE ShaderType: %s (boilerplate-stripped)\n%s"), *Header, *CleanDisasm);
					}
					else if (bIsDecalEmissivePS)
					{
#if !defined(UEXPLORER_HEADLESS)
						BestDecalEmissiveScore = Score;
						UeDecalEmissiveShaderType = Header;
						RawUeDecalEmissiveDxbcAsm = RawWithHeader;
						ExtractBindingsMeta(SRef, false, DecalEmissiveUniformBuffers, DecalEmissiveMaterialCbIndex, DecalEmissiveSrvsJson, DecalEmissiveUbSlotsJson);
#endif
					}
					else if (bIsPreferredPS)
					{
						BestPsScore = Score;
						UePsShaderType = Header;
						RawUePsDxbcAsm = RawWithHeader;
						UePsDxbcAsm = FString::Printf(TEXT("// UE ShaderType: %s (boilerplate-stripped)\n%s"), *Header, *CleanDisasm);
#if !defined(UEXPLORER_HEADLESS)
						ExtractBindingsMeta(SRef, false, PsUniformBuffers, PsMaterialCbIndex, PsSrvsJson, PsUbSlotsJson);
#endif
					}
					else if (bIsPreferredVS)
					{
						BestVsScore = Score;
						UeVsShaderType = Header;
						RawUeVsDxbcAsm = RawWithHeader;
						UeVsDxbcAsm = FString::Printf(TEXT("// UE ShaderType: %s (boilerplate-stripped)\n%s"), *Header, *CleanDisasm);
#if !defined(UEXPLORER_HEADLESS)
						ExtractBindingsMeta(SRef, true, VsUniformBuffers, VsMaterialCbIndex, VsSrvsJson, VsUbSlotsJson);
#endif
					}
				}
#if !defined(UEXPLORER_HEADLESS)
				const FUniformExpressionSet& ExprSet = ShaderMap->GetUniformExpressionSet();
				for (int32 Ti = 0; Ti < ExprSet.GetNumTextures(EMaterialTextureParameterType::Standard2D); ++Ti)
				{
					const FMaterialTextureParameterInfo& TInfo = ExprSet.GetTextureParameter(EMaterialTextureParameterType::Standard2D, Ti);
					UTexture* TexVal = nullptr;
					ExprSet.GetGameThreadTextureValue(EMaterialTextureParameterType::Standard2D, Ti, Material, TempRes, TexVal);
					TSharedRef<FJsonObject> TObj = MakeShared<FJsonObject>();
					TObj->SetNumberField(TEXT("Index"), Ti);
					TObj->SetStringField(TEXT("Param"), TInfo.GetParameterName().ToString());
					TObj->SetStringField(TEXT("Texture"), TexVal ? TexVal->GetName() : TEXT(""));
					UeTextures2DJson.Add(MakeShared<FJsonValueObject>(TObj));
				}
				for (int32 Ti = 0; Ti < ExprSet.GetNumTextures(EMaterialTextureParameterType::Volume); ++Ti)
				{
					const FMaterialTextureParameterInfo& TInfo = ExprSet.GetTextureParameter(EMaterialTextureParameterType::Volume, Ti);
					UTexture* TexVal = nullptr;
					ExprSet.GetGameThreadTextureValue(EMaterialTextureParameterType::Volume, Ti, Material, TempRes, TexVal);
					TSharedRef<FJsonObject> TObj = MakeShared<FJsonObject>();
					TObj->SetNumberField(TEXT("Index"), Ti);
					TObj->SetStringField(TEXT("Param"), TInfo.GetParameterName().ToString());
					TObj->SetStringField(TEXT("Texture"), TexVal ? TexVal->GetName() : TEXT(""));
					UeTextures3DJson.Add(MakeShared<FJsonValueObject>(TObj));
				}
				const FRHIUniformBufferLayout* MatLayout = ShaderMap->GetUniformBufferLayout();
#if UE_VERSION_OLDER_THAN(5, 8, 0)
				UePreshaderFloat4Count = (MatLayout && MatLayout->ConstantBufferSize > 0)
					? static_cast<int32>(MatLayout->ConstantBufferSize / 16)
					: 0;
#else
				UePreshaderFloat4Count = static_cast<int32>(ExprSet.GetUniformBufferSize());
				if (UePreshaderFloat4Count == 0 && MatLayout && MatLayout->ConstantBufferSize > 0)
				{
					UePreshaderFloat4Count = static_cast<int32>(MatLayout->ConstantBufferSize / 16);
				}
				if (const FCompactUniformExpressionSet* CompactVS = ExprSet.GetCompactUniformsVS())
				{
					for (const FCompactionMetaDataSegment& Seg : CompactVS->CompactionSegments)
					{
						TSharedRef<FJsonObject> SObj = MakeShared<FJsonObject>();
						SObj->SetNumberField(TEXT("src"), Seg.SrcOffset);
						SObj->SetNumberField(TEXT("dst"), Seg.DestOffset);
						SObj->SetNumberField(TEXT("size"), Seg.SizeToCopy);
						UeVsCompactionJson.Add(MakeShared<FJsonValueObject>(SObj));
					}
				}
#endif
#endif
			}
		}
#if !defined(UEXPLORER_HEADLESS)
		TempResPtr->CancelCompilation();
		TempResPtr->SetGameThreadShaderMap(nullptr);
		ENQUEUE_RENDER_COMMAND(UExplorerReleaseTempShaderMap)(
			[TempResPtr](FRHICommandListImmediate&)
			{
				TRefCountPtr<FMaterialShaderMap> NullMap;
				TempResPtr->SetRenderingThreadShaderMap(NullMap);
			});
		FlushRenderingCommands();
#endif
		FMaterial::DeferredDelete(TempResPtr);
		FlushRenderingCommands();
	}

	FString Report;
	Report.Reserve(PakPsAsm.Len() + PakVsAsm.Len() + UeCompiledHlsl.Len() + 4096);
	Report += FString::Printf(TEXT("================================================================================\n"));
	Report += FString::Printf(TEXT("UEXPLORER HLSL COMPARISON REPORT: %s\n"), *Material->GetName());
	Report += FString::Printf(TEXT("================================================================================\n"));
	Report += FString::Printf(TEXT("PackagePath       : %s\n"), *PakPkgPath);
	Report += FString::Printf(TEXT("UE Asset Path     : %s\n"), *Material->GetPathName());
	Report += FString::Printf(TEXT("MaterialDomain    : %s (UE=%d)\n"), *DomainStr, static_cast<int32>(Material->MaterialDomain.GetValue()));
	Report += FString::Printf(TEXT("BlendMode         : %s (UE=%d)\n"), *BlendModeStr, static_cast<int32>(Material->BlendMode.GetValue()));
	Report += FString::Printf(TEXT("ShadingModel      : %s\n"), *ShadingModelStr);
	Report += FString::Printf(TEXT("TwoSided          : %s\n"), Material->TwoSided ? TEXT("true") : TEXT("false"));
	Report += FString::Printf(TEXT("PsShaderType      : %s\n"), *PsShaderType);
	Report += FString::Printf(TEXT("UE Graph Stats    : Nodes=%d, IfNodes=%d, TexSamples=%d, Params=%d, EngineMFs=%d [%s]\n"),
		TotalNodes, IfCount, TexSampleCount, ParamCount, MfCount, *FString::Join(UsedMfNames, TEXT(", ")));
	Report += FString::Printf(TEXT("Connected Outputs : %s\n"), *FString::Join(ConnectedNames, TEXT(", ")));
	if (CompileErrors.Num() > 0)
	{
		Report += TEXT("UE Compile Errors :\n");
		for (const FString& Err : CompileErrors)
		{
			Report += TEXT("  - ") + Err + TEXT("\n");
		}
	}
	else
	{
		Report += TEXT("UE Compile Errors : (none)\n");
	}

	Report += TEXT("\n================================================================================\n");
	Report += TEXT("SECTION 1: PAK SHADERMAP — PIXEL SHADER (DXBC ASM)\n");
	Report += TEXT("================================================================================\n");
	Report += PakPsAsm.IsEmpty() ? TEXT("(empty)\n") : (PakPsAsm + TEXT("\n"));

	Report += TEXT("\n================================================================================\n");
	Report += TEXT("SECTION 2: PAK SHADERMAP — VERTEX SHADER / WPO (DXBC ASM)\n");
	Report += TEXT("================================================================================\n");
	Report += PakVsAsm.IsEmpty() ? TEXT("(empty)\n") : (PakVsAsm + TEXT("\n"));

	if (!PakDistAsm.IsEmpty())
	{
		Report += TEXT("\n================================================================================\n");
		Report += TEXT("SECTION 3: PAK SHADERMAP — DISTORTION / REFRACTION SHADER (DXBC ASM)\n");
		Report += TEXT("================================================================================\n");
		Report += PakDistAsm + TEXT("\n");
	}

	Report += TEXT("\n================================================================================\n");
	Report += TEXT("SECTION 4: UNREAL COMPILED PIXEL SHADER (SM5 DXBC ASM)\n");
	Report += TEXT("================================================================================\n");
	Report += UePsDxbcAsm.IsEmpty() ? TEXT("(DXBC unavailable)\n") : (UePsDxbcAsm + TEXT("\n"));

	Report += TEXT("\n================================================================================\n");
	Report += TEXT("SECTION 5: UNREAL COMPILED VERTEX SHADER / WPO (SM5 DXBC ASM)\n");
	Report += TEXT("================================================================================\n");
	Report += UeVsDxbcAsm.IsEmpty() ? TEXT("(DXBC unavailable)\n") : (UeVsDxbcAsm + TEXT("\n"));

	if (!UeDistDxbcAsm.IsEmpty())
	{
		Report += TEXT("\n================================================================================\n");
		Report += TEXT("SECTION 6: UNREAL COMPILED DISTORTION SHADER (SM5 DXBC ASM)\n");
		Report += TEXT("================================================================================\n");
		Report += UeDistDxbcAsm + TEXT("\n");
	}

	Report += TEXT("\n================================================================================\n");
	Report += TEXT("SECTION 7: UNREAL COMPILED MATERIAL HLSL (PIXEL + VERTEX / WPO)\n");
	Report += TEXT("================================================================================\n");
	Report += UeCompiledHlsl.IsEmpty() ? TEXT("(HLSL source unavailable — material may not have finished compiling)\n") : (UeCompiledHlsl + TEXT("\n"));

	if (FFileHelper::SaveStringToFile(Report, *ReportPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		UE_LOG(LogUExplorerShaderReport, Log, TEXT("Wrote HLSL diff report -> %s"), *ReportPath);
	}

#if !defined(UEXPLORER_HEADLESS)
	const FString RawUePsPath = FPaths::Combine(BaseDir, SafeMatName + TEXT("_ue_ps.asm"));
	const FString RawUeVsPath = FPaths::Combine(BaseDir, SafeMatName + TEXT("_ue_vs.asm"));
	const FString RawUeDistPath = FPaths::Combine(BaseDir, SafeMatName + TEXT("_ue_dist.asm"));
	const FString RawUeDecalEmissivePath = FPaths::Combine(BaseDir, SafeMatName + TEXT("_ue_decal_emissive_ps.asm"));
	const FString UeHlslPath = FPaths::Combine(BaseDir, SafeMatName + TEXT("_ue_hlsl.txt"));
	const FString PakMatJsonPath = FPaths::Combine(BaseDir, SafeMatName + TEXT("_pak.json"));
	auto WriteOrClearOptionalFile = [](const FString& Path, const FString& Content) -> FString
	{
		if (!Content.IsEmpty() && FFileHelper::SaveStringToFile(Content, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			return Path;
		}
		IFileManager::Get().Delete(*Path, false, false, true);
		return FString();
	};
	const FString SavedUePsPath = WriteOrClearOptionalFile(RawUePsPath, RawUePsDxbcAsm);
	const FString SavedUeVsPath = WriteOrClearOptionalFile(RawUeVsPath, RawUeVsDxbcAsm);
	const FString SavedUeDistPath = WriteOrClearOptionalFile(RawUeDistPath, RawUeDistDxbcAsm);
	const FString SavedUeDecalEmissivePath = WriteOrClearOptionalFile(RawUeDecalEmissivePath, RawUeDecalEmissiveDxbcAsm);
	const FString SavedUeHlslPath = WriteOrClearOptionalFile(UeHlslPath, UeCompiledHlsl);
	FString SavedPakJsonPath;
	if (MatObj.IsValid())
	{
		FString PakJsonStr;
		TSharedRef<TJsonWriter<>> PakWriter = TJsonWriterFactory<>::Create(&PakJsonStr);
		if (FJsonSerializer::Serialize(MatObj.ToSharedRef(), PakWriter) &&
		    FFileHelper::SaveStringToFile(PakJsonStr, *PakMatJsonPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			SavedPakJsonPath = PakMatJsonPath;
		}
	}

	const FString AuditJsonPath = FPaths::Combine(BaseDir, SafeMatName + TEXT("_audit.json"));
	TSharedRef<FJsonObject> AuditObj = MakeShared<FJsonObject>();
	AuditObj->SetStringField(TEXT("MaterialName"), Material->GetName());
	AuditObj->SetStringField(TEXT("PackagePath"), PakPkgPath);
	AuditObj->SetStringField(TEXT("AssetPath"), Material->GetPathName());
	AuditObj->SetStringField(TEXT("MaterialDomain"), DomainStr);
	AuditObj->SetStringField(TEXT("BlendMode"), BlendModeStr);
	AuditObj->SetStringField(TEXT("ShadingModel"), ShadingModelStr);
	AuditObj->SetStringField(TEXT("PakPsShaderType"), PsShaderType);
	AuditObj->SetStringField(TEXT("PakPsVertexFactory"), PsVertexFactory);
	AuditObj->SetStringField(TEXT("PakVsShaderType"), VsShaderType);
	AuditObj->SetStringField(TEXT("UePsShaderType"), UePsShaderType);
	AuditObj->SetStringField(TEXT("UeVsShaderType"), UeVsShaderType);
	AuditObj->SetStringField(TEXT("UeDistShaderType"), UeDistShaderType);
	AuditObj->SetStringField(TEXT("UeDecalEmissiveShaderType"), UeDecalEmissiveShaderType);
	AuditObj->SetNumberField(TEXT("NodeCount"), TotalNodes);
	AuditObj->SetNumberField(TEXT("IfCount"), IfCount);
	AuditObj->SetNumberField(TEXT("TexSampleCount"), TexSampleCount);
	AuditObj->SetNumberField(TEXT("ParamCount"), ParamCount);
	AuditObj->SetBoolField(TEXT("HasUePsDxbc"), !RawUePsDxbcAsm.IsEmpty());
	AuditObj->SetBoolField(TEXT("HasUeVsDxbc"), !RawUeVsDxbcAsm.IsEmpty());
	AuditObj->SetBoolField(TEXT("HasUeHlsl"), !UeCompiledHlsl.IsEmpty());
	AuditObj->SetStringField(TEXT("ReportPath"), ReportPath);
	AuditObj->SetStringField(TEXT("UePsAsmPath"), SavedUePsPath);
	AuditObj->SetStringField(TEXT("UeVsAsmPath"), SavedUeVsPath);
	AuditObj->SetStringField(TEXT("UeDistAsmPath"), SavedUeDistPath);
	AuditObj->SetStringField(TEXT("UeDecalEmissiveAsmPath"), SavedUeDecalEmissivePath);
	AuditObj->SetStringField(TEXT("UeHlslPath"), SavedUeHlslPath);
	AuditObj->SetStringField(TEXT("PakMatJsonPath"), SavedPakJsonPath);
	TArray<TSharedPtr<FJsonValue>> ConnArr, ErrArr, MfArr;
	for (const FString& C : ConnectedNames) ConnArr.Add(MakeShared<FJsonValueString>(C));
	for (const FString& Err : CompileErrors) ErrArr.Add(MakeShared<FJsonValueString>(Err));
	for (const FString& M : UsedMfNames) MfArr.Add(MakeShared<FJsonValueString>(M));
	AuditObj->SetArrayField(TEXT("ConnectedOutputs"), ConnArr);
	AuditObj->SetArrayField(TEXT("CompileErrors"), ErrArr);
	AuditObj->SetArrayField(TEXT("UsedMaterialFunctions"), MfArr);
	auto SerializeUbMap = [](const TMap<FString, FString>& Map) -> TSharedRef<FJsonObject>
	{
		TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
		for (const TPair<FString, FString>& P : Map) Obj->SetStringField(P.Key, P.Value);
		return Obj;
	};
	AuditObj->SetObjectField(TEXT("PsUniformBuffers"), SerializeUbMap(PsUniformBuffers));
	AuditObj->SetObjectField(TEXT("VsUniformBuffers"), SerializeUbMap(VsUniformBuffers));
	AuditObj->SetObjectField(TEXT("DecalEmissiveUniformBuffers"), SerializeUbMap(DecalEmissiveUniformBuffers));
	AuditObj->SetNumberField(TEXT("PsMaterialCbIndex"), PsMaterialCbIndex);
	AuditObj->SetNumberField(TEXT("VsMaterialCbIndex"), VsMaterialCbIndex);
	AuditObj->SetNumberField(TEXT("DecalEmissiveMaterialCbIndex"), DecalEmissiveMaterialCbIndex);
	AuditObj->SetArrayField(TEXT("PsUniformBufferSlots"), PsUbSlotsJson);
	AuditObj->SetArrayField(TEXT("VsUniformBufferSlots"), VsUbSlotsJson);
	AuditObj->SetArrayField(TEXT("DecalEmissiveUniformBufferSlots"), DecalEmissiveUbSlotsJson);
	AuditObj->SetArrayField(TEXT("PsSrvs"), PsSrvsJson);
	AuditObj->SetArrayField(TEXT("VsSrvs"), VsSrvsJson);
	AuditObj->SetArrayField(TEXT("DecalEmissiveSrvs"), DecalEmissiveSrvsJson);
	TSharedRef<FJsonObject> ViewCbObj = MakeShared<FJsonObject>();
	for (const TPair<FString, uint32>& P : ViewCbMembers) ViewCbObj->SetNumberField(P.Key, P.Value);
	AuditObj->SetObjectField(TEXT("ViewCbOffsets"), ViewCbObj);
	AuditObj->SetArrayField(TEXT("UeTextures2D"), UeTextures2DJson);
	AuditObj->SetArrayField(TEXT("UeTextures3D"), UeTextures3DJson);
	AuditObj->SetNumberField(TEXT("UePreshaderFloat4Count"), UePreshaderFloat4Count);
	AuditObj->SetArrayField(TEXT("UeVsCompactionSegments"), UeVsCompactionJson);
	TSharedRef<FJsonObject> ScalarParamsObj = MakeShared<FJsonObject>();
	TSharedRef<FJsonObject> VectorParamsObj = MakeShared<FJsonObject>();
	for (const UMaterialExpression* E : Material->GetExpressions())
	{
		if (const UMaterialExpressionScalarParameter* SP = Cast<UMaterialExpressionScalarParameter>(E))
		{
			ScalarParamsObj->SetNumberField(SP->ParameterName.ToString(), SP->DefaultValue);
		}
		else if (const UMaterialExpressionVectorParameter* VP = Cast<UMaterialExpressionVectorParameter>(E))
		{
			TArray<TSharedPtr<FJsonValue>> Arr;
			Arr.Add(MakeShared<FJsonValueNumber>(VP->DefaultValue.R));
			Arr.Add(MakeShared<FJsonValueNumber>(VP->DefaultValue.G));
			Arr.Add(MakeShared<FJsonValueNumber>(VP->DefaultValue.B));
			Arr.Add(MakeShared<FJsonValueNumber>(VP->DefaultValue.A));
			VectorParamsObj->SetArrayField(VP->ParameterName.ToString(), Arr);
		}
	}
	AuditObj->SetObjectField(TEXT("UeScalarParams"), ScalarParamsObj);
	AuditObj->SetObjectField(TEXT("UeVectorParams"), VectorParamsObj);
	FString AuditStr;
	TSharedRef<TJsonWriter<>> AuditWriter = TJsonWriterFactory<>::Create(&AuditStr);
	if (FJsonSerializer::Serialize(AuditObj, AuditWriter))
	{
		FFileHelper::SaveStringToFile(AuditStr, *AuditJsonPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}
#endif
	return ReportPath;
}

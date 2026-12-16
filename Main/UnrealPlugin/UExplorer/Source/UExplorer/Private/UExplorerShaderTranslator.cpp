#include "UExplorerShaderTranslator.h"
#include "UExplorerAssetImporter.h"
#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "Factories/MaterialFactoryNew.h"
#include "MaterialEditingLibrary.h"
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
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionDivide.h"
#include "Materials/MaterialExpressionPower.h"
#include "Materials/MaterialExpressionSquareRoot.h"
#include "Materials/MaterialExpressionDotProduct.h"
#include "Materials/MaterialExpressionCrossProduct.h"
#include "Materials/MaterialExpressionNormalize.h"
#include "Materials/MaterialExpressionDistance.h"
#include "Materials/MaterialExpressionClamp.h"
#include "Materials/MaterialExpressionMin.h"
#include "Materials/MaterialExpressionMax.h"
#include "Materials/MaterialExpressionIf.h"
#include "Materials/MaterialExpressionSaturate.h"
#include "Materials/MaterialExpressionPanner.h"
#include "Materials/MaterialExpressionAbs.h"
#include "Materials/MaterialExpressionOneMinus.h"
#include "Materials/MaterialExpressionFrac.h"
#include "Materials/MaterialExpressionFloor.h"
#include "Materials/MaterialExpressionCeil.h"
#include "Materials/MaterialExpressionRound.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionSine.h"
#include "Materials/MaterialExpressionCosine.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant2Vector.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionConstant4Vector.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionAppendVector.h"
#include "Materials/MaterialExpressionParticleColor.h"
#include "Materials/MaterialExpressionDynamicParameter.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionVertexTangentWS.h"
#include "Materials/MaterialExpressionSceneColor.h"
#include "Materials/MaterialExpressionSceneTexture.h"
#include "Materials/MaterialExpressionRuntimeVirtualTextureSample.h"
#include "Materials/MaterialExpressionRuntimeVirtualTextureSampleParameter.h"
#include "VT/RuntimeVirtualTexture.h"
#include "Materials/MaterialExpressionDivide.h"
#include "Materials/MaterialExpressionMax.h"
#if !defined(UEXPLORER_HEADLESS)
#include "UObject/UnrealType.h"
#include "Serialization/MemoryLayout.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialExpressionFunctionInput.h"
#include "Materials/MaterialExpressionFunctionOutput.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialExpressionParticleRandom.h"
#include "Materials/MaterialExpressionParticleRelativeTime.h"
#include "Materials/MaterialExpressionParticlePositionWS.h"
#include "Materials/MaterialExpressionParticleRadius.h"
#include "Materials/MaterialExpressionParticleSize.h"
#include "Materials/MaterialExpressionParticleDirection.h"
#include "Materials/MaterialExpressionParticleSpeed.h"
#endif
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionTwoSidedSign.h"
#include "Materials/MaterialExpressionNamedReroute.h"
#include "Materials/MaterialExpressionComment.h"
#include "Materials/MaterialExpressionDesaturation.h"
#include "Materials/MaterialExpressionFresnel.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionPixelNormalWS.h"
#include "Materials/MaterialExpressionObjectPositionWS.h"
#include "Materials/MaterialExpressionActorPositionWS.h"
#include "Materials/MaterialExpressionScreenPosition.h"
#include "Materials/MaterialExpressionParticleMacroUV.h"
#include "Materials/MaterialExpressionLogarithm2.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionPreSkinnedPosition.h"
#include "Materials/MaterialExpressionPreSkinnedNormal.h"
#include "Materials/MaterialExpressionPreSkinnedLocalBounds.h"
#include "Materials/MaterialExpressionObjectOrientation.h"
#include "Materials/MaterialExpressionPerInstanceRandom.h"
#include "Materials/MaterialExpressionViewProperty.h"
#include "Materials/MaterialExpressionSingleLayerWaterMaterialOutput.h"
#include "Materials/MaterialExpressionSkyAtmosphereLightDirection.h"
#include "Materials/MaterialExpressionSkyAtmosphereLightIlluminance.h"
#include "Materials/MaterialExpressionSkyAtmosphereViewLuminance.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialExpressionObjectPositionWS.h"
#include "Materials/MaterialExpressionObjectRadius.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionPixelDepth.h"
#include "Materials/MaterialExpressionDepthFade.h"
#include "Materials/MaterialExpressionShadingModel.h"
#include "Materials/MaterialExpressionDDX.h"
#include "Materials/MaterialExpressionDDY.h"
#include "Engine/Texture2D.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Serialization/JsonSerializer.h"
#if !defined(UEXPLORER_HEADLESS)
#include "Serialization/JsonWriter.h"
#endif
#include "Serialization/JsonReader.h"

DEFINE_LOG_CATEGORY_STATIC(LogUExplorerShaderTranslator, Log, All);

namespace
{
	struct FExprPin
	{
		UMaterialExpression* Expr = nullptr;
		FString OutputPin;
		int32 NumChannels = 1;
		int32 Depth = 0;
		bool bIsBoilerplate = false;
		bool bIsSelectionColor = false;

		bool IsValid() const { return Expr != nullptr && !bIsBoilerplate; }
	};

	static bool IsScalarCollectionParam(const UMaterialExpressionCollectionParameter* CP)
	{
		if (!CP || !CP->Collection) return false;
		for (const FCollectionScalarParameter& SP : CP->Collection->ScalarParameters)
		{
			if (SP.ParameterName == CP->ParameterName) return true;
		}
		return false;
	}

	enum class EInputSemantic : uint8
	{
		Unknown,
		TexCoord0,
		UiTexCoord1,
		TexCoord2,
		TexCoord4,
		VertexColor,
		VertexNormalWS,
		VertexTangentWS,
		IsFrontFace,
		SvPosition,
		TranslatedWorldPos,
		VertexFog,
		ParticleColor,
		ParticleRandom,
		ParticleTime,
		ParticlePosition,
		ParticleSize,
		ParticleVelocity,
		DynamicParameter,
		LocalPosition,
		Boilerplate
	};

	static void ConnectSmart(UMaterialExpression* From, const FString& FromPin, UMaterialExpression* To, const FString& ToPin)
	{
		if (!From || !To) return;
		if (UMaterialEditingLibrary::ConnectMaterialExpressions(From, FromPin, To, ToPin)) return;
		if (!FromPin.IsEmpty() && UMaterialEditingLibrary::ConnectMaterialExpressions(From, TEXT(""), To, ToPin)) return;
		if (ToPin.IsEmpty())
		{
			UMaterialEditingLibrary::ConnectMaterialExpressions(From, TEXT(""), To, TEXT(""));
		}
	}

	static void ConnectToRootSmart(UMaterialExpression* From, const FString& FromPin, EMaterialProperty Prop)
	{
		if (!From) return;
		if (UMaterialEditingLibrary::ConnectMaterialProperty(From, FromPin, Prop)) return;
		if (!FromPin.IsEmpty())
			UMaterialEditingLibrary::ConnectMaterialProperty(From, TEXT(""), Prop);
	}

	static float ParseDxbcNumber(const FString& RawNum)
	{
		FString S = RawNum.TrimStartAndEnd();
		auto ParseHex = [](const FString& HexStr) -> uint64
		{
			uint64 Acc = 0;
			for (int32 i = 0; i < HexStr.Len(); ++i)
			{
				const TCHAR C = HexStr[i];
				if (C >= TEXT('0') && C <= TEXT('9')) Acc = (Acc << 4) | static_cast<uint64>(C - TEXT('0'));
				else if (C >= TEXT('a') && C <= TEXT('f')) Acc = (Acc << 4) | static_cast<uint64>(10 + (C - TEXT('a')));
				else if (C >= TEXT('A') && C <= TEXT('F')) Acc = (Acc << 4) | static_cast<uint64>(10 + (C - TEXT('A')));
				else break;
			}
			return Acc;
		};
		if (S.StartsWith(TEXT("-0x"), ESearchCase::IgnoreCase))
			return -static_cast<float>(ParseHex(S.Mid(3)));
		if (S.StartsWith(TEXT("0x"), ESearchCase::IgnoreCase))
			return static_cast<float>(ParseHex(S.Mid(2)));
		return FCString::Atof(*S);
	}

	// Decode 32-bit hex literal as IEEE-754 float bitcast when its exponent is normal (or -0.0f) for bitwise float selects
	static float ParseDxbcHexOrFloat(const FString& RawNum)
	{
		FString S = RawNum.TrimStartAndEnd();
		if (S.StartsWith(TEXT("0x"), ESearchCase::IgnoreCase))
		{
			uint64 Acc = 0;
			const FString HexStr = S.Mid(2);
			for (int32 i = 0; i < HexStr.Len(); ++i)
			{
				const TCHAR C = HexStr[i];
				if (C >= TEXT('0') && C <= TEXT('9')) Acc = (Acc << 4) | static_cast<uint64>(C - TEXT('0'));
				else if (C >= TEXT('a') && C <= TEXT('f')) Acc = (Acc << 4) | static_cast<uint64>(10 + (C - TEXT('a')));
				else if (C >= TEXT('A') && C <= TEXT('F')) Acc = (Acc << 4) | static_cast<uint64>(10 + (C - TEXT('A')));
				else break;
			}
			const uint32 Bits = static_cast<uint32>(Acc & 0xFFFFFFFFull);
			const uint32 Exp = (Bits >> 23) & 0xFFu;
			if (Bits == 0x80000000u) return 0.0f;
			if (Exp > 0u && Exp < 0xFFu)
			{
				float FVal = 0.0f;
				FMemory::Memcpy(&FVal, &Bits, sizeof(float));
				return FVal;
			}
			return static_cast<float>(Bits);
		}
		return ParseDxbcNumber(S);
	}

	static bool TryParseSingleLiteral(const FString& Op, float& OutVal)
	{
		FString Trim = Op.TrimStartAndEnd();
		if (!Trim.StartsWith(TEXT("l(")) || !Trim.EndsWith(TEXT(")"))) return false;
		FString Inner = Trim.Mid(2, Trim.Len() - 3);
		TArray<FString> Parts;
		Inner.ParseIntoArray(Parts, TEXT(","), true);
		if (Parts.Num() == 0) return false;
		OutVal = ParseDxbcNumber(Parts[0]);
		return true;
	}

	static bool TryParseLiteralArray4(const FString& Op, float OutVals[4])
	{
		FString Trim = Op.TrimStartAndEnd();
		if (!Trim.StartsWith(TEXT("l(")) || !Trim.EndsWith(TEXT(")"))) return false;
		FString Inner = Trim.Mid(2, Trim.Len() - 3);
		TArray<FString> Parts;
		Inner.ParseIntoArray(Parts, TEXT(","), true);
		if (Parts.Num() == 0) return false;
		for (int32 k = 0; k < 4; ++k)
		{
			OutVals[k] = (Parts.Num() == 1)
				? ParseDxbcNumber(Parts[0])
				: ((k < Parts.Num()) ? ParseDxbcNumber(Parts[k]) : 0.0f);
		}
		return true;
	}

	static bool TryParseUniformLiteral(const FString& Op, const FString& DstMask, float& OutVal)
	{
		FString Trim = Op.TrimStartAndEnd();
		if (!Trim.StartsWith(TEXT("l(")) || !Trim.EndsWith(TEXT(")"))) return false;
		FString Inner = Trim.Mid(2, Trim.Len() - 3);
		TArray<FString> Parts;
		Inner.ParseIntoArray(Parts, TEXT(","), true);
		if (Parts.Num() == 0) return false;
		if (Parts.Num() == 1 || DstMask.Len() <= 1)
		{
			const int32 Lane = (DstMask == TEXT("y")) ? 1 : (DstMask == TEXT("z")) ? 2 : (DstMask == TEXT("w")) ? 3 : 0;
			OutVal = ParseDxbcNumber(Parts[FMath::Min(Lane, Parts.Num() - 1)]);
			return true;
		}
		bool bFirst = true;
		for (int32 k = 0; k < DstMask.Len(); ++k)
		{
			const TCHAR C = DstMask[k];
			const int32 Lane = (C == TEXT('y')) ? 1 : (C == TEXT('z')) ? 2 : (C == TEXT('w')) ? 3 : 0;
			const float V = ParseDxbcNumber(Parts[FMath::Min(Lane, Parts.Num() - 1)]);
			if (bFirst) { OutVal = V; bFirst = false; }
			else if (!FMath::IsNearlyEqual(V, OutVal, 1e-4f)) return false;
		}
		return !bFirst;
	}

	static void SplitRegSwizzle(const FString& Raw, FString& OutBase, FString& OutSwizzle)
	{
		int32 DotIdx = INDEX_NONE;
		int32 RBr = INDEX_NONE;
		const bool bHasBracket = Raw.FindLastChar(TEXT(']'), RBr);
		if (Raw.FindLastChar(TEXT('.'), DotIdx) && (!bHasBracket || DotIdx > RBr))
		{
			OutBase = Raw.Left(DotIdx);
			OutSwizzle = Raw.Mid(DotIdx + 1);
		}
		else
		{
			OutBase = Raw;
			OutSwizzle.Empty();
		}
	}

	struct FDxbcInstruction
	{
		FString OpCode;
		bool bSaturate = false;
		bool bIsTex3D = false;
		bool bIsUint = false;
		TArray<FString> Args;
	};

	static bool ParseInstruction(const FString& RawLine, FDxbcInstruction& OutInst)
	{
		// Strip DXBC [precise...] annotations wherever disassembled (e.g. "op [precise(xyz)](...)" or "op [precise(x)] r0.x")
		FString Line = RawLine;
		for (;;)
		{
			int32 PIdx = Line.Find(TEXT("[precise"), ESearchCase::IgnoreCase);
			if (PIdx == INDEX_NONE) break;
			int32 RelEnd = Line.Mid(PIdx).Find(TEXT("]"));
			if (RelEnd == INDEX_NONE) break;
			const int32 EndIdx = PIdx + RelEnd;
			const bool bHadLeadingSpace = (PIdx > 0 && Line[PIdx - 1] == TEXT(' '));
			const int32 RemStart = bHadLeadingSpace ? (PIdx - 1) : PIdx;
			Line = (Line.Left(RemStart) + Line.Mid(EndIdx + 1)).TrimStartAndEnd();
		}

		int32 SpaceIdx = INDEX_NONE;
		int32 OpParenDepth = 0;
		for (int32 i = 0; i < Line.Len(); ++i)
		{
			const TCHAR Ch = Line[i];
			if (Ch == TEXT('(')) OpParenDepth++;
			else if (Ch == TEXT(')')) OpParenDepth = FMath::Max(0, OpParenDepth - 1);
			else if (Ch == TEXT(' ') && OpParenDepth == 0) { SpaceIdx = i; break; }
		}

		if (SpaceIdx == INDEX_NONE)
		{
			OutInst.OpCode = Line.ToLower();
			return !OutInst.OpCode.IsEmpty();
		}

		OutInst.OpCode = Line.Left(SpaceIdx).ToLower();
		OutInst.bIsTex3D = OutInst.OpCode.Contains(TEXT("(texture3d)"));
		OutInst.bIsUint = OutInst.OpCode.Contains(TEXT("(uint"));
		int32 ParenInOp = INDEX_NONE;
		if (OutInst.OpCode.FindChar(TEXT('('), ParenInOp))
			OutInst.OpCode = OutInst.OpCode.Left(ParenInOp);
		if (OutInst.OpCode.EndsWith(TEXT("_sat")))
		{
			OutInst.bSaturate = true;
			OutInst.OpCode.LeftChopInline(4);
		}

		FString ArgsStr = Line.Mid(SpaceIdx + 1);
		int32 ParenDepth = 0;
		int32 BracketDepth = 0;
		int32 TokenStart = 0;
		for (int32 i = 0; i < ArgsStr.Len(); ++i)
		{
			const TCHAR Ch = ArgsStr[i];
			if (Ch == TEXT('(')) ParenDepth++;
			else if (Ch == TEXT(')')) ParenDepth = FMath::Max(0, ParenDepth - 1);
			else if (Ch == TEXT('[')) BracketDepth++;
			else if (Ch == TEXT(']')) BracketDepth = FMath::Max(0, BracketDepth - 1);
			else if (Ch == TEXT(',') && ParenDepth == 0 && BracketDepth == 0)
			{
				OutInst.Args.Add(ArgsStr.Mid(TokenStart, i - TokenStart).TrimStartAndEnd());
				TokenStart = i + 1;
			}
		}
		OutInst.Args.Add(ArgsStr.Mid(TokenStart).TrimStartAndEnd());
		return true;
	}

	struct FDxbcTranslatorContext
	{
		UMaterial* Material = nullptr;
		TArray<TPair<FString, float>> ScalarParams;
		TArray<TPair<FString, FLinearColor>> VectorParams;
		TArray<TPair<FString, UTexture2D*>> OrderedTextures;
		TMap<FString, UTexture2D*> TextureByName;
		TMap<FString, FString> PsTextureSlots;
		// Texture registers bound as loose shader parameters (not in any uniform buffer): PostProcessInput_N in post process shaders
		TSet<FString> PsLooseTextureRegs;
		// Light function: the emissive color before the engine's greyscale dot(Color, 0.3) (UE5 does that greyscale itself)
		FExprPin CapturedLightFunctionColor;
		TMap<FString, FString> VsTextureSlots;
		TMap<FString, FString> PsTextureParamNames;
		TMap<FString, FString> VsTextureParamNames;
		struct FPreshaderAstNode
		{
			FString Op;
			FLinearColor ConstValue = FLinearColor(0, 0, 0, 0);
			FLinearColor DefaultValue = FLinearColor(0, 0, 0, 0);
			FString ParamName;
			bool bHasDynamicParam = false;
			int32 SwizzleCount = 0;
			int32 SwizzleIndices[4] = { 0, 1, 2, 3 };
			int32 AppendComponentsA = 1;
			int32 TextureIndex = -1;
			int32 VectorIndex = -1;
			TArray<FPreshaderAstNode> Args;
		};
		struct FPreshaderSlotAst
		{
			int32 SlotIndex = 0;
			int32 ComponentOffset = 0;
			int32 ComponentCount = 1;
			bool bIsScalar = true;
			FLinearColor EvaluatedValue = FLinearColor(0, 0, 0, 0);
			FPreshaderAstNode Root;
		};

		TArray<FLinearColor> EvaluatedCbSlots;
		TMap<FString, FString> CbSlotParamNames;
		TMap<int32, FPreshaderSlotAst> PreshaderVectorSlots;
		TMap<int32, FPreshaderSlotAst> PreshaderScalarLanes;
		TMap<int32, FExprPin> PreshaderVectorExprCache;
		TMap<int32, FExprPin> PreshaderScalarExprCache;

		static void ReadVec4FromJson(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field, FLinearColor& OutC)
		{
			const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
			if (Obj.IsValid() && Obj->TryGetArrayField(Field, Arr) && Arr && Arr->Num() >= 1)
			{
				OutC.R = static_cast<float>((*Arr)[0]->AsNumber());
				OutC.G = (Arr->Num() > 1) ? static_cast<float>((*Arr)[1]->AsNumber()) : OutC.R;
				OutC.B = (Arr->Num() > 2) ? static_cast<float>((*Arr)[2]->AsNumber()) : 0.0f;
				OutC.A = (Arr->Num() > 3) ? static_cast<float>((*Arr)[3]->AsNumber()) : 0.0f;
			}
		}

		static FPreshaderAstNode ParsePreshaderAstNode(const TSharedPtr<FJsonObject>& Obj)
		{
			FPreshaderAstNode Node;
			if (!Obj.IsValid()) return Node;
			Obj->TryGetStringField(TEXT("Op"), Node.Op);
			ReadVec4FromJson(Obj, TEXT("ConstValue"), Node.ConstValue);
			ReadVec4FromJson(Obj, TEXT("DefaultValue"), Node.DefaultValue);
			Obj->TryGetStringField(TEXT("ParamName"), Node.ParamName);
			Obj->TryGetBoolField(TEXT("HasDynamicParam"), Node.bHasDynamicParam);
			double NumD = 0.0;
			if (Obj->TryGetNumberField(TEXT("SwizzleCount"), NumD)) Node.SwizzleCount = static_cast<int32>(NumD);
			if (Obj->TryGetNumberField(TEXT("AppendComponentsA"), NumD)) Node.AppendComponentsA = static_cast<int32>(NumD);
			if (Obj->TryGetNumberField(TEXT("TextureIndex"), NumD)) Node.TextureIndex = static_cast<int32>(NumD);
			if (Obj->TryGetNumberField(TEXT("VectorIndex"), NumD)) Node.VectorIndex = static_cast<int32>(NumD);
			const TArray<TSharedPtr<FJsonValue>>* SwIdxArr = nullptr;
			if (Obj->TryGetArrayField(TEXT("SwizzleIndices"), SwIdxArr) && SwIdxArr)
			{
				for (int32 si = 0; si < FMath::Min(4, SwIdxArr->Num()); ++si)
					Node.SwizzleIndices[si] = FMath::Clamp(static_cast<int32>((*SwIdxArr)[si]->AsNumber()), 0, 3);
			}
			const TArray<TSharedPtr<FJsonValue>>* ArgsArr = nullptr;
			if (Obj->TryGetArrayField(TEXT("Args"), ArgsArr) && ArgsArr)
			{
				for (const TSharedPtr<FJsonValue>& AV : *ArgsArr)
				{
					const TSharedPtr<FJsonObject> AObj = AV.IsValid() ? AV->AsObject() : nullptr;
					if (AObj.IsValid())
						Node.Args.Add(ParsePreshaderAstNode(AObj));
				}
			}
			return Node;
		}
		UMaterialParameterCollection* PrimaryMpc = nullptr;
		TArray<UMaterialParameterCollection*> Mpcs;
		TMap<FString, int32> PsMpcCbSlots;
		TMap<FString, int32> VsMpcCbSlots;
		int32 CbVectorCount = 0;
		int32 PsMaterialCbSlot = -1;
		int32 PsViewCbSlot = -1;
		int32 PsMpcCbSlot = -1;
		int32 VsMaterialCbSlot = -1;
		int32 VsViewCbSlot = -1;
		int32 VsMpcCbSlot = -1;
		FString PsVertexFactory;

		// Input signature map parsed from DXBC comments (e.g. "v2" -> TexCoord0, "v3" -> ParticleColor, "v4" -> DynamicParameter)
		TMap<FString, EInputSemantic> InputSemantics;
		TMap<FString, int32> InputDynParamIndex;
		FString MaterialCbPrefix = TEXT("cb2");
		FString ViewCbPrefix = TEXT("cb0");
		FString MpcCbPrefix;
		FString NiagaraVfCbPrefix;

		enum class ECompareOp : uint8 { Ge, Lt, Eq, Ne };
		struct FCompareCond
		{
			FExprPin A;
			FExprPin B;
			ECompareOp Op = ECompareOp::Ge;
		};

		TMap<FString, FExprPin> RegValues;
		TMap<FString, FExprPin> ParamCache;
		TSet<FString> PowCondRegs;
		TMap<FString, FExprPin> PowLogBases;
		TMap<FString, FCompareCond> CompareConds;
		FString PixelDepthCondReg;
		FString SvPosReg;
		TSet<FString> SvPosRectRegs;
		TSet<FString> PixelDepthRegs;
		TSet<FString> SceneDepthRegs;
		TSet<FString> SceneDepthDiffRegs;
		TSet<FString> SceneColorUvRegs;
		TSet<FString> ClipScreenPosRegs;
		TSet<FString> ClipScreenPosWRegs;
		TMap<FString, ESceneTextureId> PpDeviceZRegs_Unused;
		struct FPpSceneTexSample
		{
			ESceneTextureId Id = PPI_SceneDepth;
			FExprPin UvPin;
			int32 Depth = 6;
		};
		TMap<FString, FPpSceneTexSample> PpDeviceZSamples;
		TMap<FString, FPpSceneTexSample> PpDeviceZMulZSamples;
		TMap<FString, FPpSceneTexSample> PpDeviceZAddZSamples;
		TMap<FString, FPpSceneTexSample> PpDeviceZInvZSamples;
		TMap<FString, FString> PpDeviceZTexReg;
		FString PpPrimaryDepthTexReg;
		TSet<FString> EngineWorldNormalRawRegs;
		TSet<FString> SkyViewTexRegs;
		bool bSuppressRootConnections = false;
		bool bIsSingleLayerWater = false;
		FExprPin CapturedSlwScattering;
		FExprPin CapturedSlwAbsorption;
		FExprPin CapturedSlwPhaseG;
		FExprPin CapturedSlwEmissive;
		TMap<FString, FExprPin> SlwExtScatMap;
		TMap<FString, FExprPin> SlwExtAbsMap;
		TSet<FString> SlwHgPhaseRegs;
		TMap<FString, FString> SlwPhaseGArgMap;
		UMaterialExpressionViewProperty* CachedViewSizeProp = nullptr;
		UMaterialExpressionSkyAtmosphereLightDirection* CachedSkyLightDir0 = nullptr;
		UMaterialExpressionSkyAtmosphereViewLuminance* CachedSkyViewLum = nullptr;
		UMaterialExpressionSkyAtmosphereLightIlluminanceOnGround* CachedSkyGroundLum0 = nullptr;
		UMaterialExpressionSkyAtmosphereLightDiskLuminance* CachedSkyDiskLum0 = nullptr;
		TSet<FString> SkyDiskTestRegs;
		TSet<FString> MacroUvOffsetRegs;
		struct FRvtUniformDesc
		{
			int32 TextureIndex = -1;
			FString ParamName;
			int32 OriginSlot = -1;
			int32 USlot = -1;
			int32 VSlot = -1;
			int32 HeightUnpackSlot = -1;
		};
		struct FRvtSampleState
		{
			int32 TexIdx = -1;
			FString ParamName;
			UMaterialExpressionRuntimeVirtualTextureSample* Expr = nullptr;
			FExprPin WorldPosPin;
			FExprPin CoordPin;
			bool bCustomWorldPos = false;
			bool bYCoCg = false;
			bool bHasMask = false;
			int32 LayerCount = 0;
			TMap<FString, int32> TexRegToLayer;
		};
		struct FRvtLinearTerm
		{
			int32 SampleIdx = -1;
			int32 Y = 0;
			int32 Co = 0;
			int32 Cg = 0;
			bool IsValid() const { return SampleIdx >= 0; }
		};
		TMap<int32, FRvtUniformDesc> RvtUniformDescs;
		TMap<int32, int32> RvtCbSlotToTexIdx;
		TArray<FRvtSampleState> RvtSamples;
		TMap<int32, int32> RvtTexIdxToSampleIdx;
		TMap<FString, int32> RvtUvSampleMap;
		TMap<FString, int32> RvtPageTableMap;
		TMap<FString, int32> RvtNormalXyRawMap;
		TMap<FString, int32> RvtNormalSignZRawMap;
		TMap<FString, int32> RvtUnpackedNormXyMap;
		TMap<FString, int32> RvtNormalSignZScaledMap;
		TMap<FString, int32> RvtNormalDot2Map;
		TMap<FString, int32> RvtNormalSqrtZMap;
		TMap<FString, int32> RvtYCoCgCoRawMap;
		TMap<FString, int32> RvtYCoCgCgRawMap;
		TMap<FString, int32> RvtYCoCgScaleRawMap;
		TMap<FString, int32> RvtYCoCgScaleDenomMap;
		TMap<FString, int32> RvtYCoCgScaleMap;
		TMap<FString, int32> RvtYCoCgShiftedCoMap;
		TMap<FString, int32> RvtYCoCgShiftedCgMap;
		TMap<FString, FRvtLinearTerm> RvtYCoCgLinearMap;
		TMap<FString, FString> RvtPhysicalTexToSampleKey;
		TMap<FString, int32> PrimStructRowOffsets;
		TSet<FString> PrimIdRegs;
		bool bInVertexShader = false;
		UMaterialExpressionParticleColor* CachedParticleColor = nullptr;
		UMaterialExpressionDynamicParameter* CachedDynamicParam = nullptr;
		TMap<int32, UMaterialExpressionDynamicParameter*> CachedDynamicParams;
		TMap<int32, FExprPin> CachedTexCoords;
		UMaterialExpressionVertexColor* CachedVertexColor = nullptr;
		UMaterialExpressionVertexNormalWS* CachedVertexNormalWS = nullptr;
		UMaterialExpressionVertexTangentWS* CachedVertexTangentWS = nullptr;
		UMaterialExpressionTwoSidedSign* CachedTwoSidedSign = nullptr;
		UMaterialExpression* CachedScreenPos = nullptr;
		FExprPin CachedObjectPos;
		UMaterialExpressionWorldPosition* CachedWorldPos = nullptr;
		UMaterialExpressionCameraVectorWS* CachedCameraVec = nullptr;
		UMaterialExpressionTime* CachedTime = nullptr;
		FString TranslatedWorldPosReg;
		FString TranslatedWorldPosMask;
		FString CameraVecRsqReg;
		FString CameraVecRsqBase;
		TCHAR CameraVecRsqLane = TEXT('w');
		FString CurrentDstMask;
		FString CurrentOpCode;
		int32 GraphYOffset = 0;
		int32 FirstMaterialTexSlot = 0;
		bool bSawSceneDepthSample = false;
		FExprPin CapturedOpacityPin;
		FExprPin CapturedOpacityMaskPin;
		FExprPin CapturedNormalPin;
		FExprPin CapturedBaseColorPin;
		FExprPin CapturedRoughnessPin;
		bool bIsDeferredGBuffer = false;

		void SetActiveInst(const FDxbcInstruction& ActiveInst)
		{
			CurrentOpCode = ActiveInst.OpCode;
			CurrentDstMask.Empty();
			if (ActiveInst.OpCode == TEXT("sincos") && ActiveInst.Args.Num() >= 2 &&
				ActiveInst.Args[0].Equals(TEXT("null"), ESearchCase::IgnoreCase))
			{
				FString TmpBase;
				SplitRegSwizzle(ActiveInst.Args[1], TmpBase, CurrentDstMask);
			}
			else if (ActiveInst.Args.Num() >= 1)
			{
				FString TmpBase;
				SplitRegSwizzle(ActiveInst.Args[0], TmpBase, CurrentDstMask);
			}
		}

		FExprPin MakeConstVec(float X, float Y, float Z, float W, int32 NumChannels, int32 Depth)
		{
			if (NumChannels <= 1)
				return MakeConst(X, Depth);
			if (NumChannels == 2)
			{
				UMaterialExpressionConstant2Vector* C2 = Spawn<UMaterialExpressionConstant2Vector>(Depth);
				if (C2) { C2->R = X; C2->G = Y; }
				return { C2, TEXT(""), 2, Depth, false };
			}
			if (NumChannels == 3)
			{
				UMaterialExpressionConstant3Vector* C3 = Spawn<UMaterialExpressionConstant3Vector>(Depth);
				if (C3) C3->Constant = FLinearColor(X, Y, Z, 1.0f);
				return { C3, TEXT(""), 3, Depth, false };
			}
			UMaterialExpressionConstant4Vector* C4 = Spawn<UMaterialExpressionConstant4Vector>(Depth);
			if (C4) C4->Constant = FLinearColor(X, Y, Z, W);
			return { C4, TEXT(""), 4, Depth, false };
		}

		static FString RemapSwizzleThroughMask(const FString& SrcEff, const FString& OrigWriteMask)
		{
			if (OrigWriteMask.IsEmpty() || SrcEff.IsEmpty())
				return SrcEff;
			const TCHAR Lanes[] = TEXT("xyzw");
			FString Out;
			Out.Reserve(SrcEff.Len());
			for (int32 i = 0; i < SrcEff.Len(); ++i)
			{
				const TCHAR Ch = SrcEff[i];
				int32 Pos = INDEX_NONE;
				if (OrigWriteMask.FindChar(Ch, Pos) && Pos >= 0 && Pos < 4)
				{
					Out.AppendChar(Lanes[Pos]);
				}
				else if (OrigWriteMask.Len() == 1)
				{
					Out.AppendChar(TEXT('x'));
				}
				else
				{
					const int32 Clamped = FMath::Clamp(SwizzleCharToIndex(Ch), 0, FMath::Max(0, OrigWriteMask.Len() - 1));
					Out.AppendChar(Lanes[Clamped]);
				}
			}
			return Out;
		}

		FExprPin BroadcastPinChannels(const FExprPin& Pin, int32 TargetChannels)
		{
			if (!Pin.IsValid() || TargetChannels <= 1 || Pin.NumChannels == TargetChannels)
				return Pin;
			if (Pin.NumChannels > TargetChannels)
				return ApplyMask(Pin, FString(TEXT("xyzw")).Left(TargetChannels), true);
			FExprPin Fill = (Pin.NumChannels == 1)
				? Pin
				: ApplyMask(Pin, FString::Chr(TEXT("xyzw")[Pin.NumChannels - 1]), true);
			FExprPin Acc = Pin;
			for (int32 ch = Pin.NumChannels; ch < TargetChannels; ++ch)
			{
				UMaterialExpressionAppendVector* App = Spawn<UMaterialExpressionAppendVector>(Pin.Depth);
				ConnectSmart(Acc.Expr, Acc.OutputPin, App, TEXT("A"));
				ConnectSmart(Fill.Expr, Fill.OutputPin, App, TEXT("B"));
				Acc = { App, TEXT(""), ch + 1, Pin.Depth, false };
			}
			return Acc;
		}

		FExprPin PermutePinBySwizzle(const FExprPin& Src, const FString& Swizzle)
		{
			if (!Src.IsValid() || Swizzle.IsEmpty())
				return Src;
			if (Src.NumChannels <= 1)
			{
				return (Swizzle.Len() <= 1) ? Src : BroadcastPinChannels(Src, Swizzle.Len());
			}
			const TCHAR Lanes[] = TEXT("xyzw");
			FString Clamped;
			Clamped.Reserve(Swizzle.Len());
			for (int32 i = 0; i < Swizzle.Len(); ++i)
			{
				const int32 Idx = FMath::Clamp(SwizzleCharToIndex(Swizzle[i]), 0, Src.NumChannels - 1);
				Clamped.AppendChar(Lanes[Idx]);
			}
			if (Clamped.Equals(FString(TEXT("xyzw")).Left(Src.NumChannels)))
				return Src;
			return ApplyMask(Src, Clamped, true);
		}

		static bool TryParseUInt32Token(const FString& RawTok, uint32& OutVal)
		{
			FString S = RawTok.TrimStartAndEnd();
			if (S.IsEmpty()) return false;
			bool bNeg = false;
			if (S.StartsWith(TEXT("-")))
			{
				bNeg = true;
				S = S.Mid(1).TrimStartAndEnd();
			}
			else if (S.StartsWith(TEXT("+")))
			{
				S = S.Mid(1).TrimStartAndEnd();
			}
			if (S.StartsWith(TEXT("0x"), ESearchCase::IgnoreCase))
			{
				uint64 Acc = 0;
				const FString Hex = S.Mid(2);
				if (Hex.IsEmpty()) return false;
				for (int32 i = 0; i < Hex.Len(); ++i)
				{
					const TCHAR C = Hex[i];
					if (C >= TEXT('0') && C <= TEXT('9')) Acc = (Acc << 4) | static_cast<uint64>(C - TEXT('0'));
					else if (C >= TEXT('a') && C <= TEXT('f')) Acc = (Acc << 4) | static_cast<uint64>(10 + (C - TEXT('a')));
					else if (C >= TEXT('A') && C <= TEXT('F')) Acc = (Acc << 4) | static_cast<uint64>(10 + (C - TEXT('A')));
					else return false;
				}
				OutVal = bNeg ? static_cast<uint32>(-static_cast<int64>(Acc)) : static_cast<uint32>(Acc);
				return true;
			}
			if (S.Contains(TEXT(".")))
			{
				const float F = (bNeg ? -1.0f : 1.0f) * FCString::Atof(*S);
				uint32 Bits = 0;
				FMemory::Memcpy(&Bits, &F, sizeof(uint32));
				OutVal = Bits;
				return true;
			}
			uint64 Acc = 0;
			for (int32 i = 0; i < S.Len(); ++i)
			{
				const TCHAR C = S[i];
				if (C < TEXT('0') || C > TEXT('9')) return false;
				Acc = Acc * 10 + static_cast<uint64>(C - TEXT('0'));
			}
			OutVal = bNeg ? static_cast<uint32>(-static_cast<int64>(Acc)) : static_cast<uint32>(Acc);
			return true;
		}

		static bool TryParseUInt32Array4(const FString& RawOp, uint32 OutVals[4])
		{
			FString S = RawOp.TrimStartAndEnd();
			if (S.StartsWith(TEXT("-"))) return false;
			if (!S.StartsWith(TEXT("l("), ESearchCase::IgnoreCase) || !S.EndsWith(TEXT(")")))
				return false;
			FString Inner = S.Mid(2, S.Len() - 3);
			TArray<FString> Parts;
			Inner.ParseIntoArray(Parts, TEXT(","), true);
			if (Parts.Num() == 0 || Parts.Num() > 4) return false;
			for (int32 i = 0; i < Parts.Num(); ++i)
			{
				if (!TryParseUInt32Token(Parts[i], OutVals[i]))
					return false;
			}
			for (int32 i = Parts.Num(); i < 4; ++i)
				OutVals[i] = OutVals[0];
			return true;
		}

		bool TryHandleRand3DPCG16AndBitAnd(const TArray<FDxbcInstruction>& Insts, int32& InOutIdx)
		{
			const int32 i = InOutIdx;
			const FDxbcInstruction& Inst = Insts[i];

			// Pattern A: UE4.27 Rand3DPCG16 (initial imad *0x0019660d +0x3c6ef35f, 6 cross imads, final ushr 16)
			if (Inst.OpCode == TEXT("imad") && Inst.Args.Num() >= 4 && i + 7 < Insts.Num())
			{
				uint32 MulK[4] = {}, AddK[4] = {}, ShiftK[4] = {};
				const FDxbcInstruction& UshrInst = Insts[i + 7];
				if (UshrInst.OpCode == TEXT("ushr") && UshrInst.Args.Num() >= 3 &&
					TryParseUInt32Array4(Inst.Args[2], MulK) && MulK[0] == 0x0019660du && MulK[1] == 0x0019660du && MulK[2] == 0x0019660du &&
					TryParseUInt32Array4(Inst.Args[3], AddK) && AddK[0] == 0x3c6ef35fu && AddK[1] == 0x3c6ef35fu && AddK[2] == 0x3c6ef35fu &&
					TryParseUInt32Array4(UshrInst.Args[2], ShiftK) && ShiftK[0] == 16u && ShiftK[1] == 16u && ShiftK[2] == 16u)
				{
					bool bMidImad = true;
					for (int32 k = 1; k <= 6; ++k)
					{
						if (Insts[i + k].OpCode != TEXT("imad") || Insts[i + k].Args.Num() < 4)
						{
							bMidImad = false;
							break;
						}
					}
					FString Dst0Base, Dst0Mask, UshrSrcBase, UshrSrcSwiz;
					SplitRegSwizzle(Inst.Args[0], Dst0Base, Dst0Mask);
					SplitRegSwizzle(UshrInst.Args[1], UshrSrcBase, UshrSrcSwiz);
					if (bMidImad && Dst0Base.Equals(UshrSrcBase, ESearchCase::IgnoreCase))
					{
						FExprPin PPin = ResolveOperand(Inst.Args[1]);
						if (PPin.IsValid() && !PPin.bIsBoilerplate)
						{
							PPin = BroadcastPinChannels(PPin, 3);
							const int32 D = FMath::Max(0, PPin.Depth - 1);
							UMaterialExpressionCustom* Cust = Spawn<UMaterialExpressionCustom>(D);
							if (Cust)
							{
								Cust->Description = TEXT("Rand3DPCG16");
								Cust->OutputType = CMOT_Float3;
								Cust->Code = TEXT("uint3 v = uint3(int3(p));\nv = v * 1664525u + 1013904223u;\nv.x += v.y * v.z;\nv.y += v.z * v.x;\nv.z += v.x * v.y;\nv.x += v.y * v.z;\nv.y += v.z * v.x;\nv.z += v.x * v.y;\nreturn float3(v >> 16u);");
								FCustomInput InP;
								InP.InputName = TEXT("p");
								Cust->Inputs.Add(InP);
								Cust->RebuildOutputs();
								ConnectSmart(PPin.Expr, PPin.OutputPin, Cust, TEXT("p"));
							}
							SetActiveInst(UshrInst);
							SetReg(UshrInst.Args[0], { Cust, TEXT(""), 3, D, false });
							InOutIdx = i + 7;
							return true;
						}
					}
				}
			}

			// Pattern B: Integer bitmask AND (<= 0xFFFF per active channel, e.g., GradientNoise 0x8000 / 0x4000 / 8192)
			if (Inst.OpCode == TEXT("and") && Inst.Args.Num() >= 3)
			{
				uint32 MaskVals[4] = {};
				int32 LitIdx = -1;
				if (TryParseUInt32Array4(Inst.Args[2], MaskVals)) LitIdx = 2;
				else if (TryParseUInt32Array4(Inst.Args[1], MaskVals)) LitIdx = 1;
				if (LitIdx >= 0)
				{
					const FString& SrcArg = Inst.Args[LitIdx == 2 ? 1 : 2];
					FString SrcBase, SrcSwiz;
					SplitRegSwizzle(SrcArg, SrcBase, SrcSwiz);
					const FString DstM = CurrentDstMask.IsEmpty() ? FString(TEXT("x")) : CurrentDstMask;
					const int32 DstLen = FMath::Clamp(DstM.Len(), 1, 4);
					bool bSmallIntMask = true;
					uint32 ActiveMasks[4] = {};
					for (int32 li = 0; li < DstLen; ++li)
					{
						const int32 ChIdx = SwizzleCharToIndex(DstM[li]);
						ActiveMasks[li] = MaskVals[FMath::Clamp(ChIdx, 0, 3)];
						if (ActiveMasks[li] > 0xFFFFu)
						{
							bSmallIntMask = false;
							break;
						}
					}
					if (bSmallIntMask && !CompareConds.Contains(SrcBase) && !SkyDiskTestRegs.Contains(SrcBase))
					{
						FExprPin SrcPin = ResolveOperand(SrcArg);
						if (SrcPin.IsValid() && !SrcPin.bIsBoilerplate)
						{
							SrcPin = BroadcastPinChannels(SrcPin, DstLen);
							const int32 D = FMath::Max(0, SrcPin.Depth - 1);
							UMaterialExpressionCustom* Cust = Spawn<UMaterialExpressionCustom>(D);
							if (Cust)
							{
								Cust->Description = TEXT("BitMaskAnd");
								Cust->OutputType = (DstLen == 1) ? CMOT_Float1
									: (DstLen == 2) ? CMOT_Float2
									: (DstLen == 3) ? CMOT_Float3 : CMOT_Float4;
								if (DstLen == 1)
									Cust->Code = FString::Printf(TEXT("return float(uint(A) & %uu);"), ActiveMasks[0]);
								else if (DstLen == 2)
									Cust->Code = FString::Printf(TEXT("return float2(uint2(A) & uint2(%uu, %uu));"), ActiveMasks[0], ActiveMasks[1]);
								else if (DstLen == 3)
									Cust->Code = FString::Printf(TEXT("return float3(uint3(A) & uint3(%uu, %uu, %uu));"), ActiveMasks[0], ActiveMasks[1], ActiveMasks[2]);
								else
									Cust->Code = FString::Printf(TEXT("return float4(uint4(A) & uint4(%uu, %uu, %uu, %uu));"), ActiveMasks[0], ActiveMasks[1], ActiveMasks[2], ActiveMasks[3]);
								FCustomInput InA;
								InA.InputName = TEXT("A");
								Cust->Inputs.Add(InA);
								Cust->RebuildOutputs();
								ConnectSmart(SrcPin.Expr, SrcPin.OutputPin, Cust, TEXT("A"));
							}
							SetReg(Inst.Args[0], { Cust, TEXT(""), DstLen, D, false });
							return true;
						}
					}
				}
			}

			return false;
		}

		int32 NodeCounter = 0;
		TMap<int32, int32> DepthRowCounters;

		FDxbcTranslatorContext(UMaterial* InMat, const TSharedPtr<FJsonObject>& MatObj, const TMap<FString, UTexture2D*>& InTextures)
			: Material(InMat)
		{
			for (const auto& Pair : InTextures)
			{
				OrderedTextures.Add(TPair<FString, UTexture2D*>(Pair.Key, Pair.Value));
				TextureByName.Add(Pair.Key, Pair.Value);
			}

			if (MatObj.IsValid())
			{
				double NumVal = 0.0;
				if (MatObj->TryGetNumberField(TEXT("CbVectorCount"), NumVal))
					CbVectorCount = static_cast<int32>(NumVal);
				if (MatObj->TryGetNumberField(TEXT("PsMaterialCbSlot"), NumVal))
					PsMaterialCbSlot = static_cast<int32>(NumVal);
				if (MatObj->TryGetNumberField(TEXT("PsViewCbSlot"), NumVal))
					PsViewCbSlot = static_cast<int32>(NumVal);
				if (MatObj->TryGetNumberField(TEXT("PsMpcCbSlot"), NumVal))
					PsMpcCbSlot = static_cast<int32>(NumVal);
				if (MatObj->TryGetNumberField(TEXT("VsMaterialCbSlot"), NumVal))
					VsMaterialCbSlot = static_cast<int32>(NumVal);
				if (MatObj->TryGetNumberField(TEXT("VsViewCbSlot"), NumVal))
					VsViewCbSlot = static_cast<int32>(NumVal);
				if (MatObj->TryGetNumberField(TEXT("VsMpcCbSlot"), NumVal))
					VsMpcCbSlot = static_cast<int32>(NumVal);
				MatObj->TryGetStringField(TEXT("PsVertexFactory"), PsVertexFactory);

				const TSharedPtr<FJsonObject>* TexSlotsObj = nullptr;
				if (MatObj->TryGetObjectField(TEXT("PsTextureSlots"), TexSlotsObj) && TexSlotsObj)
				{
					for (const auto& Pair : (*TexSlotsObj)->Values)
						PsTextureSlots.Add(FString(Pair.Key), Pair.Value->AsString());
				}
				const TArray<TSharedPtr<FJsonValue>>* LooseArr = nullptr;
				if (MatObj->TryGetArrayField(TEXT("PsLooseTextureRegs"), LooseArr) && LooseArr)
				{
					for (const TSharedPtr<FJsonValue>& V : *LooseArr)
						PsLooseTextureRegs.Add(V->AsString());
				}
				const TSharedPtr<FJsonObject>* VsTexSlotsObj = nullptr;
				if (MatObj->TryGetObjectField(TEXT("VsTextureSlots"), VsTexSlotsObj) && VsTexSlotsObj)
				{
					for (const auto& Pair : (*VsTexSlotsObj)->Values)
						VsTextureSlots.Add(FString(Pair.Key), Pair.Value->AsString());
				}
				const TSharedPtr<FJsonObject>* PsTexParamNamesObj = nullptr;
				if (MatObj->TryGetObjectField(TEXT("PsTextureParamNames"), PsTexParamNamesObj) && PsTexParamNamesObj)
				{
					for (const auto& Pair : (*PsTexParamNamesObj)->Values)
						PsTextureParamNames.Add(FString(Pair.Key), Pair.Value->AsString());
				}
				const TSharedPtr<FJsonObject>* VsTexParamNamesObj = nullptr;
				if (MatObj->TryGetObjectField(TEXT("VsTextureParamNames"), VsTexParamNamesObj) && VsTexParamNamesObj)
				{
					for (const auto& Pair : (*VsTexParamNamesObj)->Values)
						VsTextureParamNames.Add(FString(Pair.Key), Pair.Value->AsString());
				}
				const TSharedPtr<FJsonObject>* PsMpcSlotsObj = nullptr;
				if (MatObj->TryGetObjectField(TEXT("PsMpcCbSlots"), PsMpcSlotsObj) && PsMpcSlotsObj)
				{
					for (const auto& Pair : (*PsMpcSlotsObj)->Values)
						PsMpcCbSlots.Add(FString(Pair.Key).ToLower(), static_cast<int32>(Pair.Value->AsNumber()));
				}
				const TSharedPtr<FJsonObject>* VsMpcSlotsObj = nullptr;
				if (MatObj->TryGetObjectField(TEXT("VsMpcCbSlots"), VsMpcSlotsObj) && VsMpcSlotsObj)
				{
					for (const auto& Pair : (*VsMpcSlotsObj)->Values)
						VsMpcCbSlots.Add(FString(Pair.Key).ToLower(), static_cast<int32>(Pair.Value->AsNumber()));
				}

				const TSharedPtr<FJsonObject>* ParamNamesObj = nullptr;
				if (MatObj->TryGetObjectField(TEXT("CbSlotParamNames"), ParamNamesObj) && ParamNamesObj)
				{
					for (const auto& Pair : (*ParamNamesObj)->Values)
						CbSlotParamNames.Add(FString(Pair.Key), Pair.Value->AsString());
				}

				const TArray<TSharedPtr<FJsonValue>>* MpcArr = nullptr;
				if (MatObj->TryGetArrayField(TEXT("ParameterCollections"), MpcArr) && MpcArr && MpcArr->Num() > 0)
				{
					for (const TSharedPtr<FJsonValue>& MpcVal : *MpcArr)
					{
						UMaterialParameterCollection* LoadedMpc = nullptr;
						if (const TSharedPtr<FJsonObject> MpcRef = MpcVal->AsObject(); MpcRef.IsValid())
						{
							FString MpcRawName;
							if (MpcRef->TryGetStringField(TEXT("Name"), MpcRawName) && !MpcRawName.IsEmpty())
							{
								const FString SanitizedMpc = FUExplorerAssetImporter::SanitizeAssetName(MpcRawName);
								FString MpcJsonPath;
								if (MpcRef->TryGetStringField(TEXT("MpcJson"), MpcJsonPath) && !MpcJsonPath.IsEmpty())
								{
									if (TSharedPtr<FJsonObject> MpcObj = FUExplorerAssetImporter::LoadJsonObjectFromFile(MpcJsonPath); MpcObj.IsValid())
									{
										FString MpcPkgPath;
										if (MpcObj->TryGetStringField(TEXT("PackagePath"), MpcPkgPath) && !MpcPkgPath.IsEmpty())
										{
											const FString PakFolder = FUExplorerAssetImporter::PackagePathToDestFolder(MpcPkgPath, TEXT("/Game/UExplorer/MPC"));
											const FString PakAssetPath = FString::Printf(TEXT("%s/%s.%s"), *PakFolder, *SanitizedMpc, *SanitizedMpc);
											LoadedMpc = LoadObject<UMaterialParameterCollection>(nullptr, *PakAssetPath);
										}
									}
								}
								if (!LoadedMpc)
								{
									const FString MpcAssetPath = FString::Printf(TEXT("/Game/UExplorer/MPC/%s.%s"), *SanitizedMpc, *SanitizedMpc);
									LoadedMpc = LoadObject<UMaterialParameterCollection>(nullptr, *MpcAssetPath);
								}
#if defined(UEXPLORER_HEADLESS)
								if (!LoadedMpc && !MpcJsonPath.IsEmpty())
								{
									LoadedMpc = FUExplorerAssetImporter::ImportMpcFromJson(MpcJsonPath);
								}
#endif
							}
						}
						Mpcs.Add(LoadedMpc);
					}
					for (UMaterialParameterCollection* M : Mpcs)
					{
						if (M) { PrimaryMpc = M; break; }
					}
				}

				const TArray<TSharedPtr<FJsonValue>>* EvalSlots = nullptr;
				if (MatObj->TryGetArrayField(TEXT("EvaluatedCbSlots"), EvalSlots) && EvalSlots)
				{
					for (const TSharedPtr<FJsonValue>& SV : *EvalSlots)
					{
						const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
						if (SV->TryGetArray(Arr) && Arr && Arr->Num() >= 4)
						{
							EvaluatedCbSlots.Add(FLinearColor(
								static_cast<float>((*Arr)[0]->AsNumber()),
								static_cast<float>((*Arr)[1]->AsNumber()),
								static_cast<float>((*Arr)[2]->AsNumber()),
								static_cast<float>((*Arr)[3]->AsNumber())));
						}
					}
				}

				const TArray<TSharedPtr<FJsonValue>>* AstSlots = nullptr;
				if (MatObj->TryGetArrayField(TEXT("PreshaderSlotAsts"), AstSlots) && AstSlots)
				{
					for (const TSharedPtr<FJsonValue>& SV : *AstSlots)
					{
						const TSharedPtr<FJsonObject> SObj = SV.IsValid() ? SV->AsObject() : nullptr;
						if (!SObj.IsValid()) continue;
						FPreshaderSlotAst SlotAst;
						double DVal = 0.0;
						if (SObj->TryGetNumberField(TEXT("SlotIndex"), DVal)) SlotAst.SlotIndex = static_cast<int32>(DVal);
						if (SObj->TryGetNumberField(TEXT("ComponentOffset"), DVal)) SlotAst.ComponentOffset = static_cast<int32>(DVal);
						if (SObj->TryGetNumberField(TEXT("ComponentCount"), DVal)) SlotAst.ComponentCount = static_cast<int32>(DVal);
						SObj->TryGetBoolField(TEXT("IsScalar"), SlotAst.bIsScalar);
						ReadVec4FromJson(SObj, TEXT("EvaluatedValue"), SlotAst.EvaluatedValue);
						const TSharedPtr<FJsonObject>* RootObj = nullptr;
						if (SObj->TryGetObjectField(TEXT("Root"), RootObj) && RootObj)
							SlotAst.Root = ParsePreshaderAstNode(*RootObj);
						if (SlotAst.bIsScalar)
							PreshaderScalarLanes.Add(SlotAst.SlotIndex * 4 + FMath::Clamp(SlotAst.ComponentOffset, 0, 3), MoveTemp(SlotAst));
						else if (!PreshaderVectorSlots.Contains(SlotAst.SlotIndex))
							PreshaderVectorSlots.Add(SlotAst.SlotIndex, MoveTemp(SlotAst));
					}
					for (const auto& Pair : PreshaderVectorSlots)
					{
						const FPreshaderSlotAst& S = Pair.Value;
						if (S.Root.Op == TEXT("RvtUniform"))
						{
							const int32 Key = (S.Root.TextureIndex >= 0) ? S.Root.TextureIndex : -1;
							FRvtUniformDesc& Desc = RvtUniformDescs.FindOrAdd(Key);
							Desc.TextureIndex = Key;
							if (Desc.ParamName.IsEmpty() && !S.Root.ParamName.IsEmpty())
								Desc.ParamName = S.Root.ParamName;
							if (S.Root.VectorIndex == 0) Desc.OriginSlot = S.SlotIndex;
							else if (S.Root.VectorIndex == 1) Desc.USlot = S.SlotIndex;
							else if (S.Root.VectorIndex == 2) Desc.VSlot = S.SlotIndex;
							else if (S.Root.VectorIndex == 3) Desc.HeightUnpackSlot = S.SlotIndex;
							RvtCbSlotToTexIdx.Add(S.SlotIndex, Key);
						}
					}
				}

				const TArray<TSharedPtr<FJsonValue>>* OrderedScalars = nullptr;
				if (MatObj->TryGetArrayField(TEXT("OrderedScalarParams"), OrderedScalars) && OrderedScalars && OrderedScalars->Num() > 0)
				{
					for (const TSharedPtr<FJsonValue>& V : *OrderedScalars)
					{
						if (const TSharedPtr<FJsonObject> Obj = V->AsObject(); Obj.IsValid())
						{
							const FString Key = Obj->GetStringField(TEXT("Name"));
							const float Val = static_cast<float>(Obj->GetNumberField(TEXT("Value")));
							ScalarParams.Add(TPair<FString, float>(Key, Val));
						}
					}
				}
				else
				{
					const TSharedPtr<FJsonObject>* ScalarsObj = nullptr;
					if (MatObj->TryGetObjectField(TEXT("ScalarParameters"), ScalarsObj) && ScalarsObj)
					{
						for (const auto& Pair : (*ScalarsObj)->Values)
						{
							const FString Key(Pair.Key);
							if (Key.Equals(TEXT("RefractionDepthBias"), ESearchCase::IgnoreCase)) continue;
							ScalarParams.Add(TPair<FString, float>(Key, static_cast<float>(Pair.Value->AsNumber())));
						}
					}
				}

				const TArray<TSharedPtr<FJsonValue>>* OrderedVectors = nullptr;
				if (MatObj->TryGetArrayField(TEXT("OrderedVectorParams"), OrderedVectors) && OrderedVectors && OrderedVectors->Num() > 0)
				{
					for (const TSharedPtr<FJsonValue>& V : *OrderedVectors)
					{
						if (const TSharedPtr<FJsonObject> Obj = V->AsObject(); Obj.IsValid())
						{
							const FString Key = Obj->GetStringField(TEXT("Name"));
							const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
							if (Obj->TryGetArrayField(TEXT("Value"), Arr) && Arr && Arr->Num() >= 3)
							{
								const float R = static_cast<float>((*Arr)[0]->AsNumber());
								const float G = static_cast<float>((*Arr)[1]->AsNumber());
								const float B = static_cast<float>((*Arr)[2]->AsNumber());
								const float A = Arr->Num() >= 4 ? static_cast<float>((*Arr)[3]->AsNumber()) : 1.0f;
								VectorParams.Add(TPair<FString, FLinearColor>(Key, FLinearColor(R, G, B, A)));
							}
						}
					}
				}
				else
				{
					const TSharedPtr<FJsonObject>* VectorsObj = nullptr;
					if (MatObj->TryGetObjectField(TEXT("VectorParameters"), VectorsObj) && VectorsObj)
					{
						for (const auto& Pair : (*VectorsObj)->Values)
						{
							const FString Key(Pair.Key);
							if (Key.Equals(TEXT("SelectionColor"), ESearchCase::IgnoreCase)) continue;
							const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
							if (Pair.Value->TryGetArray(Arr) && Arr && Arr->Num() >= 3)
							{
								const float R = static_cast<float>((*Arr)[0]->AsNumber());
								const float G = static_cast<float>((*Arr)[1]->AsNumber());
								const float B = static_cast<float>((*Arr)[2]->AsNumber());
								const float A = Arr->Num() >= 4 ? static_cast<float>((*Arr)[3]->AsNumber()) : 1.0f;
								VectorParams.Add(TPair<FString, FLinearColor>(Key, FLinearColor(R, G, B, A)));
							}
						}
					}
				}
			}
		}

		template<typename TExpr>
		TExpr* Spawn(int32 Depth)
		{
			int32& Row = DepthRowCounters.FindOrAdd(Depth);
			const int32 PosX = -260 - Depth * 240;
			const int32 PosY = -140 + Row * 150 + GraphYOffset;
			Row++;
			NodeCounter++;
			return Cast<TExpr>(UMaterialEditingLibrary::CreateMaterialExpression(Material, TExpr::StaticClass(), PosX, PosY));
		}

		UMaterialExpression* SpawnByClassPath(const TCHAR* ClassPath, int32 Depth)
		{
			UClass* ExprClass = StaticLoadClass(UMaterialExpression::StaticClass(), nullptr, ClassPath);
			if (!ExprClass) return nullptr;
			int32& Row = DepthRowCounters.FindOrAdd(Depth);
			const int32 PosX = -260 - Depth * 240;
			const int32 PosY = -140 + Row * 150 + GraphYOffset;
			Row++;
			NodeCounter++;
			return UMaterialEditingLibrary::CreateMaterialExpression(Material, ExprClass, PosX, PosY);
		}

		FExprPin MakeConst(float Val, int32 Depth)
		{
			UMaterialExpressionConstant* C = Spawn<UMaterialExpressionConstant>(Depth);
			if (C) C->R = Val;
			return { C, TEXT(""), 1, Depth, false };
		}

		FExprPin MakeDemotedWS(UMaterialExpression* WsNode, int32 Depth)
		{
			UMaterialExpressionConstant3Vector* Zero3 = Spawn<UMaterialExpressionConstant3Vector>(Depth + 1);
			if (Zero3) Zero3->Constant = FLinearColor(0.0f, 0.0f, 0.0f, 1.0f);
			UMaterialExpressionSubtract* Demote = Spawn<UMaterialExpressionSubtract>(Depth);
			ConnectSmart(WsNode, TEXT(""), Demote, TEXT("A"));
			ConnectSmart(Zero3, TEXT(""), Demote, TEXT("B"));
			return { Demote, TEXT(""), 3, Depth, false };
		}

		static bool IsAllZeroLit(const FString& Op)
		{
			FString Trim = Op.TrimStartAndEnd();
			if (!Trim.StartsWith(TEXT("l(")) || !Trim.EndsWith(TEXT(")"))) return false;
			FString Inner = Trim.Mid(2, Trim.Len() - 3);
			TArray<FString> Parts;
			Inner.ParseIntoArray(Parts, TEXT(","), true);
			if (Parts.Num() == 0) return false;
			for (const FString& P : Parts)
			{
				if (!FMath::IsNearlyZero(FCString::Atof(*P.TrimStartAndEnd())))
					return false;
			}
			return true;
		}

		static TCHAR NormalizeSwizzleChar(TCHAR C)
		{
			switch (C)
			{
			case TEXT('r'): return TEXT('x');
			case TEXT('g'): return TEXT('y');
			case TEXT('b'): return TEXT('z');
			case TEXT('a'): return TEXT('w');
			default: return C;
			}
		}

		static int32 SwizzleCharToIndex(TCHAR C)
		{
			switch (NormalizeSwizzleChar(C))
			{
			case TEXT('x'): return 0;
			case TEXT('y'): return 1;
			case TEXT('z'): return 2;
			case TEXT('w'): return 3;
			default: return 0;
			}
		}

		FString ComputeEffectiveSwizzle(const FString& Swizzle, bool bIgnoreDstMask = false) const
		{
			if (Swizzle.IsEmpty()) return TEXT("");

			FString Eff;
			if (Swizzle.Len() == 4)
			{
				if (CurrentOpCode == TEXT("dp2") || CurrentOpCode.StartsWith(TEXT("sample")))
				{
					Eff = Swizzle.Left(2);
				}
				else if (CurrentOpCode == TEXT("dp3"))
				{
					Eff = Swizzle.Left(3);
				}
				else if (!bIgnoreDstMask && !CurrentDstMask.IsEmpty() && CurrentOpCode != TEXT("dp4"))
				{
					if (CurrentDstMask.Contains(TEXT("x"))) Eff.AppendChar(Swizzle[0]);
					if (CurrentDstMask.Contains(TEXT("y"))) Eff.AppendChar(Swizzle[1]);
					if (CurrentDstMask.Contains(TEXT("z"))) Eff.AppendChar(Swizzle[2]);
					if (CurrentDstMask.Contains(TEXT("w"))) Eff.AppendChar(Swizzle[3]);
				}
				if (Eff.IsEmpty()) Eff = Swizzle;
			}
			else
			{
				Eff = Swizzle;
			}

			for (int32 i = 0; i < Eff.Len(); ++i)
				Eff[i] = NormalizeSwizzleChar(Eff[i]);
			return Eff;
		}

		FExprPin ApplyMask(const FExprPin& Src, const FString& Swizzle, bool bIgnoreDstMask = false)
		{
			if (!Src.IsValid() || Swizzle.IsEmpty()) return Src;

			FString Eff = ComputeEffectiveSwizzle(Swizzle, bIgnoreDstMask);
			if (Eff.IsEmpty()) return Src;

			// Fast-path: Texture / VectorParameter / ParticleColor / VertexColor expose dedicated RGB and A pins!
			const bool bIsVertexColor = Src.Expr->IsA<UMaterialExpressionVertexColor>();
			const bool bHasRgbaPins =
				Src.Expr->IsA<UMaterialExpressionTextureBase>() ||
				Src.Expr->IsA<UMaterialExpressionVectorParameter>() ||
				Src.Expr->IsA<UMaterialExpressionParticleColor>() ||
				bIsVertexColor;
			const FString RgbPinName = bIsVertexColor ? TEXT("") : TEXT("RGB");

			bool bAllSameChar = (Eff.Len() >= 1);
			for (int32 i = 1; i < Eff.Len(); ++i)
			{
				if (Eff[i] != Eff[0]) { bAllSameChar = false; break; }
			}

			if (bHasRgbaPins)
			{
				if (bAllSameChar && Eff[0] == TEXT('w'))
					return { Src.Expr, TEXT("A"), 1, Src.Depth, false };
				if (Eff.Equals(TEXT("xyz")))
					return { Src.Expr, RgbPinName, 3, Src.Depth, false };
			}

			if (Src.NumChannels == 1) return Src;
			if (Eff.Equals(TEXT("xyzw")) && Src.NumChannels == 4) return Src;

			// Replicated scalar lane (e.g. "xxx", "wwww") collapses to float1 outside texture UVs / dot products
			if (bAllSameChar && Eff.Len() > 1 && !CurrentOpCode.StartsWith(TEXT("sample")) && !CurrentOpCode.StartsWith(TEXT("dp")))
				Eff = Eff.Left(1);

			auto ExtractSingleChannel = [&](TCHAR Ch) -> FExprPin
			{
				int32 Idx = SwizzleCharToIndex(Ch);
				if (bHasRgbaPins && Idx == 3 && Src.NumChannels >= 4)
					return { Src.Expr, TEXT("A"), 1, Src.Depth, false };
				if (Idx >= Src.NumChannels) Idx = FMath::Max(0, Src.NumChannels - 1);
				if (Src.NumChannels == 1) return Src;
				const int32 D = FMath::Max(0, Src.Depth - 1);
				UMaterialExpressionComponentMask* M = Spawn<UMaterialExpressionComponentMask>(D);
				if (!M) return Src;
				M->R = (Idx == 0) ? 1u : 0u;
				M->G = (Idx == 1) ? 1u : 0u;
				M->B = (Idx == 2) ? 1u : 0u;
				M->A = (Idx == 3) ? 1u : 0u;
				ConnectSmart(Src.Expr, Src.OutputPin, M, TEXT(""));
				return { M, TEXT(""), 1, D, false };
			};

			bool bStrictlyAscending = true;
			for (int32 i = 1; i < Eff.Len(); ++i)
			{
				if (SwizzleCharToIndex(Eff[i]) <= SwizzleCharToIndex(Eff[i - 1]))
				{
					bStrictlyAscending = false;
					break;
				}
			}

			if (bStrictlyAscending)
			{
				uint32 R = Eff.Contains(TEXT("x")) ? 1u : 0u;
				uint32 G = Eff.Contains(TEXT("y")) ? 1u : 0u;
				uint32 B = Eff.Contains(TEXT("z")) ? 1u : 0u;
				uint32 A = Eff.Contains(TEXT("w")) ? 1u : 0u;

				// Clamp mask bits to available channels so SM6 NEVER errors with "Not enough components for component mask"
				if (Src.NumChannels < 4) A = 0;
				if (Src.NumChannels < 3) B = 0;
				if (Src.NumChannels < 2) G = 0;
				if (R + G + B + A == 0) R = 1;

				// No-op mask check (e.g. masking RG on an existing float2)
				const int32 OutCh = static_cast<int32>(R + G + B + A);
				if (OutCh == Src.NumChannels &&
					((OutCh == 2 && R && G) || (OutCh == 3 && R && G && B) || (OutCh == 4 && R && G && B && A)))
				{
					return Src;
				}

				const int32 D = FMath::Max(0, Src.Depth - 1);
				UMaterialExpressionComponentMask* Mask = Spawn<UMaterialExpressionComponentMask>(D);
				if (!Mask) return Src;
				Mask->R = R; Mask->G = G; Mask->B = B; Mask->A = A;
				ConnectSmart(Src.Expr, Src.OutputPin, Mask, TEXT(""));
				return { Mask, TEXT(""), OutCh, D, false };
			}

			// Permuted or repeated swizzle (e.g. "yzx", "zxy", "zy", "xxy") -> extract per-lane and AppendVector
			FExprPin Acc = ExtractSingleChannel(Eff[0]);
			for (int32 i = 1; i < Eff.Len(); ++i)
			{
				FExprPin Lane = ExtractSingleChannel(Eff[i]);
				const int32 D = FMath::Max(0, FMath::Min(Acc.Depth, Lane.Depth) - 1);
				UMaterialExpressionAppendVector* App = Spawn<UMaterialExpressionAppendVector>(D);
				if (!App) break;
				ConnectSmart(Acc.Expr, Acc.OutputPin, App, TEXT("A"));
				ConnectSmart(Lane.Expr, Lane.OutputPin, App, TEXT("B"));
				Acc = { App, TEXT(""), Acc.NumChannels + 1, D, false };
			}
			return Acc;
		}

		// Infer true UE5 output channel count so stale FExprPin metadata never causes LWCVector3 op float2 errors
		static int32 InferExprChannels(const UMaterialExpression* E, const FString& OutPin, int32 Fallback, int32 Depth = 0)
		{
			if (!E || Depth > 12) return Fallback;
			if (OutPin.Equals(TEXT("R"), ESearchCase::IgnoreCase) || OutPin.Equals(TEXT("G"), ESearchCase::IgnoreCase) ||
			    OutPin.Equals(TEXT("B"), ESearchCase::IgnoreCase) || OutPin.Equals(TEXT("A"), ESearchCase::IgnoreCase))
				return 1;
			if (OutPin.Equals(TEXT("RGB"), ESearchCase::IgnoreCase)) return 3;
			if (OutPin.Equals(TEXT("RGBA"), ESearchCase::IgnoreCase)) return 4;
			if (Cast<UMaterialExpressionConstant>(E) || Cast<UMaterialExpressionScalarParameter>(E) ||
			    Cast<UMaterialExpressionTime>(E) || Cast<UMaterialExpressionPixelDepth>(E) ||
			    Cast<UMaterialExpressionDotProduct>(E) || Cast<UMaterialExpressionFresnel>(E) ||
			    Cast<UMaterialExpressionDistance>(E) || Cast<UMaterialExpressionParticleRandom>(E))
				return 1;
			if (Cast<UMaterialExpressionConstant2Vector>(E) || Cast<UMaterialExpressionTextureCoordinate>(E) ||
			    Cast<UMaterialExpressionPanner>(E) || Cast<UMaterialExpressionScreenPosition>(E) ||
			    Cast<UMaterialExpressionParticleMacroUV>(E))
				return 2;
			if (Cast<UMaterialExpressionConstant3Vector>(E) || Cast<UMaterialExpressionWorldPosition>(E) ||
			    Cast<UMaterialExpressionObjectPositionWS>(E) || Cast<UMaterialExpressionActorPositionWS>(E) ||
			    Cast<UMaterialExpressionCameraPositionWS>(E) || Cast<UMaterialExpressionCameraVectorWS>(E) ||
			    Cast<UMaterialExpressionVertexNormalWS>(E) || Cast<UMaterialExpressionPixelNormalWS>(E) ||
			    Cast<UMaterialExpressionVectorParameter>(E) || Cast<UMaterialExpressionTextureBase>(E) ||
			    Cast<UMaterialExpressionVertexColor>(E) || Cast<UMaterialExpressionParticleColor>(E) ||
			    Cast<UMaterialExpressionCrossProduct>(E))
				return 3;
			if (Cast<UMaterialExpressionConstant4Vector>(E) || Cast<UMaterialExpressionSceneTexture>(E)) return 4;
			if (Cast<UMaterialExpressionRuntimeVirtualTextureSample>(E))
			{
				if (OutPin.Equals(TEXT("Specular"), ESearchCase::IgnoreCase) ||
				    OutPin.Equals(TEXT("Roughness"), ESearchCase::IgnoreCase) ||
				    OutPin.Equals(TEXT("WorldHeight"), ESearchCase::IgnoreCase) ||
				    OutPin.Equals(TEXT("Mask"), ESearchCase::IgnoreCase) ||
				    OutPin.Equals(TEXT("Displacement"), ESearchCase::IgnoreCase))
					return 1;
				if (OutPin.Equals(TEXT("Mask4"), ESearchCase::IgnoreCase))
					return 4;
				return 3;
			}
			if (const UMaterialExpressionCollectionParameter* CP = Cast<UMaterialExpressionCollectionParameter>(E))
				return IsScalarCollectionParam(CP) ? 1 : 4;
			if (const UMaterialExpressionComponentMask* Mask = Cast<UMaterialExpressionComponentMask>(E))
			{
				const int32 C = static_cast<int32>(Mask->R + Mask->G + Mask->B + Mask->A);
				return C > 0 ? C : Fallback;
			}
			auto InferInput = [&](const FExpressionInput& In) -> int32
			{
				if (!In.Expression) return 1;
				// Check multi-output nodes (VectorParameter, TextureSample, VertexColor, ParticleColor, DynamicParameter)
				if (Cast<UMaterialExpressionVectorParameter>(In.Expression) ||
				    Cast<UMaterialExpressionTextureBase>(In.Expression) ||
				    Cast<UMaterialExpressionVertexColor>(In.Expression) ||
				    Cast<UMaterialExpressionParticleColor>(In.Expression))
				{
					if (In.OutputIndex >= 1 && In.OutputIndex <= 4) return 1; // R, G, B, A
					if (In.OutputIndex == 5) return 4; // RGBA
					return 3; // RGB (OutputIndex 0)
				}
				if (Cast<UMaterialExpressionDynamicParameter>(In.Expression))
				{
					return (In.OutputIndex <= 3) ? 1 : 4;
				}
				if (Cast<UMaterialExpressionRuntimeVirtualTextureSample>(In.Expression))
				{
					if (In.OutputIndex == 0 || In.OutputIndex == 3) return 3;
					if (In.OutputIndex == 7) return 4;
					return 1;
				}
				return InferExprChannels(In.Expression, TEXT(""), 1, Depth + 1);
			};
			if (const UMaterialExpressionAppendVector* App = Cast<UMaterialExpressionAppendVector>(E))
			{
				if (App->A.Expression && App->B.Expression)
					return InferInput(App->A) + InferInput(App->B);
			}
			auto InferBin = [&](const FExpressionInput& InA, const FExpressionInput& InB) -> int32
			{
				return FMath::Max(InferInput(InA), InferInput(InB));
			};
			if (const UMaterialExpressionAdd* N = Cast<UMaterialExpressionAdd>(E)) return InferBin(N->A, N->B);
			if (const UMaterialExpressionSubtract* N = Cast<UMaterialExpressionSubtract>(E)) return InferBin(N->A, N->B);
			if (const UMaterialExpressionMultiply* N = Cast<UMaterialExpressionMultiply>(E)) return InferBin(N->A, N->B);
			if (const UMaterialExpressionDivide* N = Cast<UMaterialExpressionDivide>(E)) return InferBin(N->A, N->B);
			if (const UMaterialExpressionMin* N = Cast<UMaterialExpressionMin>(E)) return InferBin(N->A, N->B);
			if (const UMaterialExpressionMax* N = Cast<UMaterialExpressionMax>(E)) return InferBin(N->A, N->B);
			if (const UMaterialExpressionDDX* N = Cast<UMaterialExpressionDDX>(E)) return InferInput(N->Value);
			if (const UMaterialExpressionDDY* N = Cast<UMaterialExpressionDDY>(E)) return InferInput(N->Value);
			if (Cast<UMaterialExpressionVertexTangentWS>(E) || Cast<UMaterialExpressionParticlePositionWS>(E) ||
			    Cast<UMaterialExpressionParticleDirection>(E))
				return 3;
			if (Cast<UMaterialExpressionParticleSize>(E))
				return 2;
			if (Cast<UMaterialExpressionParticleRadius>(E) || Cast<UMaterialExpressionParticleRelativeTime>(E) ||
			    Cast<UMaterialExpressionParticleSpeed>(E) || Cast<UMaterialExpressionShadingModel>(E))
				return 1;
			if (const UMaterialExpressionNormalize* N = Cast<UMaterialExpressionNormalize>(E)) return InferInput(N->VectorInput);
			if (const UMaterialExpressionOneMinus* N = Cast<UMaterialExpressionOneMinus>(E)) return InferInput(N->Input);
			if (const UMaterialExpressionSaturate* N = Cast<UMaterialExpressionSaturate>(E)) return InferInput(N->Input);
			if (const UMaterialExpressionAbs* N = Cast<UMaterialExpressionAbs>(E)) return InferInput(N->Input);
			if (const UMaterialExpressionFloor* N = Cast<UMaterialExpressionFloor>(E)) return InferInput(N->Input);
			if (const UMaterialExpressionCeil* N = Cast<UMaterialExpressionCeil>(E)) return InferInput(N->Input);
			if (const UMaterialExpressionRound* N = Cast<UMaterialExpressionRound>(E)) return InferInput(N->Input);
			if (const UMaterialExpressionFrac* N = Cast<UMaterialExpressionFrac>(E)) return InferInput(N->Input);
			if (const UMaterialExpressionSine* N = Cast<UMaterialExpressionSine>(E)) return InferInput(N->Input);
			if (const UMaterialExpressionCosine* N = Cast<UMaterialExpressionCosine>(E)) return InferInput(N->Input);
			if (const UMaterialExpressionSquareRoot* N = Cast<UMaterialExpressionSquareRoot>(E)) return InferInput(N->Input);
			if (const UMaterialExpressionPower* N = Cast<UMaterialExpressionPower>(E)) return FMath::Max(InferInput(N->Base), InferInput(N->Exponent));
			if (const UMaterialExpressionLinearInterpolate* N = Cast<UMaterialExpressionLinearInterpolate>(E)) return InferBin(N->A, N->B);
			if (const UMaterialExpressionClamp* N = Cast<UMaterialExpressionClamp>(E)) return InferInput(N->Input);
			if (const UMaterialExpressionIf* N = Cast<UMaterialExpressionIf>(E)) return InferBin(N->AGreaterThanB, N->ALessThanB);
			return Fallback;
		}

		bool TrySimplifyUiDefaultUvMul(const FExprPin& A, const FExprPin& B, FExprPin& OutUv)
		{
			if (!Material || Material->MaterialDomain != MD_UI || !A.IsValid() || !B.IsValid())
				return false;
			auto ExtractTc = [](const FExprPin& P, int32& OutTcIdx, FString& OutMask) -> bool
			{
				if (const UMaterialExpressionTextureCoordinate* TC = Cast<UMaterialExpressionTextureCoordinate>(P.Expr))
				{
					OutTcIdx = TC->CoordinateIndex;
					OutMask = TEXT("xy");
					return P.OutputPin.IsEmpty();
				}
				if (const UMaterialExpressionComponentMask* CM = Cast<UMaterialExpressionComponentMask>(P.Expr))
				{
					if (const UMaterialExpressionTextureCoordinate* TC = Cast<UMaterialExpressionTextureCoordinate>(CM->Input.Expression))
					{
						OutTcIdx = TC->CoordinateIndex;
						OutMask.Empty();
						if (CM->R) OutMask.AppendChar(TEXT('x'));
						if (CM->G) OutMask.AppendChar(TEXT('y'));
						return !CM->B && !CM->A && !OutMask.IsEmpty();
					}
				}
				return false;
			};
			int32 IdxA = -1, IdxB = -1;
			FString MaskA, MaskB;
			if (!ExtractTc(A, IdxA, MaskA) || !ExtractTc(B, IdxB, MaskB))
				return false;
			if (!((IdxA == 1 && IdxB == 2) || (IdxA == 2 && IdxB == 1)) || MaskA != MaskB)
				return false;
			FExprPin Tc0 = GetOrSpawnTexCoord(0);
			OutUv = MaskA.Equals(TEXT("xy")) ? Tc0 : ApplyMask(Tc0, MaskA, true);
			return OutUv.IsValid();
		}

		// Shared helper to construct Constant / Constant2 / Constant3 / Constant4 from DXBC l(...) lanes
		FExprPin MakeLitPinFromInner(const FString& LitOp, const FString& DstMask, const FString& OpCode, bool bHexFloatBits)
		{
			FString Inner = LitOp.Mid(2, LitOp.Len() - 3);
			TArray<FString> Parts;
			Inner.ParseIntoArray(Parts, TEXT(","), true);
			TArray<float> Vals;
			for (FString& P : Parts)
			{
				P.TrimStartAndEndInline();
				Vals.Add(bHexFloatBits ? ParseDxbcHexOrFloat(P) : ParseDxbcNumber(P));
			}
			// In DXBC, 4-lane literals l(a,b,c,d) are aligned to the destination write mask (e.g. .zw -> (c,d), .xzw -> (a,c,d)),
			// EXCEPT for dot products (dp2/dp3/dp4) which always consume lanes xy/xyz/xyzw regardless of dst mask!
			if (Vals.Num() == 4 && !DstMask.IsEmpty() && !DstMask.Equals(TEXT("xyzw")) && !OpCode.StartsWith(TEXT("dp")))
			{
				TArray<float> Aligned;
				if (DstMask.Contains(TEXT("x"))) Aligned.Add(Vals[0]);
				if (DstMask.Contains(TEXT("y"))) Aligned.Add(Vals[1]);
				if (DstMask.Contains(TEXT("z"))) Aligned.Add(Vals[2]);
				if (DstMask.Contains(TEXT("w"))) Aligned.Add(Vals[3]);
				if (Aligned.Num() > 0)
					Vals = MoveTemp(Aligned);
			}
			else if (Vals.Num() == 4 && OpCode == TEXT("dp2"))
			{
				Vals.SetNum(2);
			}
			else if (Vals.Num() == 4 && OpCode == TEXT("dp3"))
			{
				Vals.SetNum(3);
			}
			bool bAllSameLit = (Vals.Num() >= 1);
			for (int32 vi = 1; vi < Vals.Num(); ++vi)
			{
				if (!FMath::IsNearlyEqual(Vals[vi], Vals[0], 1e-6f)) { bAllSameLit = false; break; }
			}
			if (bAllSameLit || Vals.Num() <= 1)
				return MakeConst(Vals.Num() >= 1 ? Vals[0] : 0.0f, 6);
			if (Vals.Num() == 2 || (Vals.Num() == 4 && !DstMask.IsEmpty() && DstMask.Len() <= 2 && FMath::IsNearlyZero(Vals[2]) && FMath::IsNearlyZero(Vals[3])))
			{
				UMaterialExpressionConstant2Vector* C2 = Spawn<UMaterialExpressionConstant2Vector>(6);
				if (C2) { C2->R = Vals[0]; C2->G = Vals[1]; }
				return { C2, TEXT(""), 2, 6, false };
			}
			if (Vals.Num() == 3 || (Vals.Num() == 4 && DstMask.Len() != 4 && FMath::IsNearlyZero(Vals[3])))
			{
				UMaterialExpressionConstant3Vector* C3 = Spawn<UMaterialExpressionConstant3Vector>(6);
				if (C3) C3->Constant = FLinearColor(Vals[0], Vals[1], Vals[2], 1.0f);
				return { C3, TEXT(""), 3, 6, false };
			}
			UMaterialExpressionConstant4Vector* C4 = Spawn<UMaterialExpressionConstant4Vector>(6);
			if (C4) C4->Constant = FLinearColor(Vals[0], Vals[1], Vals[2], Vals[3]);
			return { C4, TEXT(""), 4, 6, false };
		}

		// Ensure two vector operands have compatible channel counts for UE5 SM6 binary ops (e.g. float4 vs float3 -> float3)
		void MatchBinaryChannels(FExprPin& A, FExprPin& B)
		{
			if (!A.IsValid() || !B.IsValid()) return;
			A.NumChannels = InferExprChannels(A.Expr, A.OutputPin, A.NumChannels);
			B.NumChannels = InferExprChannels(B.Expr, B.OutputPin, B.NumChannels);

			if (A.NumChannels == 1 || B.NumChannels == 1 || A.NumChannels == B.NumChannels) return;
			const int32 TargetCh = FMath::Min(A.NumChannels, B.NumChannels);
			const FString MaskStr = (TargetCh == 2) ? TEXT("xy") : (TargetCh == 3) ? TEXT("xyz") : TEXT("x");
			if (A.NumChannels > TargetCh) A = ApplyMask(A, MaskStr, true);
			if (B.NumChannels > TargetCh) B = ApplyMask(B, MaskStr, true);
		}

		static bool MasksOverlap(const FString& A, const FString& B)
		{
			for (int32 i = 0; i < B.Len(); ++i)
			{
				if (A.Contains(FString::Chr(B[i]))) return true;
			}
			return false;
		}

		FExprPin CombinePins(const FExprPin& A, const FExprPin& B)
		{
			if (A.bIsBoilerplate && B.bIsBoilerplate) return A;
			if (!A.IsValid()) return B;
			if (!B.IsValid()) return A;
			if (UMaterialExpressionComponentMask* MA = Cast<UMaterialExpressionComponentMask>(A.Expr))
			{
				if (UMaterialExpressionComponentMask* MB = Cast<UMaterialExpressionComponentMask>(B.Expr);
					MB && MA->Input.Expression && MA->Input.Expression == MB->Input.Expression &&
					MA->Input.OutputIndex == MB->Input.OutputIndex &&
					A.OutputPin.IsEmpty() && B.OutputPin.IsEmpty())
				{
					// Merge contiguous sequential masks on the same underlying pin (e.g. X+Y -> XY, XY+Z -> pin)
					const uint32 MaskA = (MA->R ? 1u : 0u) | (MA->G ? 2u : 0u) | (MA->B ? 4u : 0u) | (MA->A ? 8u : 0u);
					const uint32 MaskB = (MB->R ? 1u : 0u) | (MB->G ? 2u : 0u) | (MB->B ? 4u : 0u) | (MB->A ? 8u : 0u);
					if ((MaskA == 1u && MaskB == 2u) || (MaskA == 3u && MaskB == 4u) || (MaskA == 7u && MaskB == 8u))
					{
						const uint32 Combined = MaskA | MaskB;
						const int32 OutCh = (Combined == 3u) ? 2 : (Combined == 7u) ? 3 : 4;
						FString OrigPinName;
						if (MA->Input.Expression->GetOutputs().IsValidIndex(MA->Input.OutputIndex))
						{
							OrigPinName = MA->Input.Expression->GetOutputs()[MA->Input.OutputIndex].OutputName.ToString();
							if (OrigPinName.Equals(TEXT("None"), ESearchCase::IgnoreCase)) OrigPinName.Empty();
						}
						if (OrigPinName.IsEmpty() && MA->Input.OutputIndex == 0 && MA->Input.MaskR && MA->Input.MaskG && MA->Input.MaskB && !MA->Input.MaskA)
							OrigPinName = TEXT("RGB");
						else if (OrigPinName.IsEmpty() && MA->Input.OutputIndex == 5)
							OrigPinName = TEXT("RGBA");
						const int32 BaseCh = InferExprChannels(MA->Input.Expression, OrigPinName, OutCh);
						if (OutCh == BaseCh)
						{
							return { MA->Input.Expression, OrigPinName, OutCh, FMath::Max(A.Depth, B.Depth), false };
						}
						const int32 Dm = FMath::Max(0, FMath::Min(A.Depth, B.Depth));
						UMaterialExpressionComponentMask* Merged = Spawn<UMaterialExpressionComponentMask>(Dm);
						if (Merged)
						{
							Merged->R = (Combined & 1u) ? 1u : 0u;
							Merged->G = (Combined & 2u) ? 1u : 0u;
							Merged->B = (Combined & 4u) ? 1u : 0u;
							Merged->A = (Combined & 8u) ? 1u : 0u;
							ConnectSmart(MA->Input.Expression, OrigPinName, Merged, TEXT(""));
							return { Merged, TEXT(""), OutCh, Dm, false };
						}
					}
				}
			}
			const int32 D = FMath::Max(0, FMath::Min(A.Depth, B.Depth) - 1);
			UMaterialExpressionAppendVector* App = Spawn<UMaterialExpressionAppendVector>(D);
			if (!App) return A;
			ConnectSmart(A.Expr, A.OutputPin, App, TEXT("A"));
			ConnectSmart(B.Expr, B.OutputPin, App, TEXT("B"));
			return { App, TEXT(""), A.NumChannels + B.NumChannels, D, false };
		}

		FExprPin WrapNormalMapToRaw01(const UMaterialExpressionTextureSampleParameter2D* TexNode, const FExprPin& Pin, int32 D)
		{
			if (!TexNode || TexNode->SamplerType != SAMPLERTYPE_Normal || !Pin.IsValid())
				return Pin;
			// SAMPLERTYPE_Normal already unpacks [0,1] -> [-1,1], whereas DXBC sample returns [0,1] before mad *2 - 1.
			const int32 Dn = FMath::Max(0, D - 1);
			UMaterialExpressionMultiply* Half = Spawn<UMaterialExpressionMultiply>(Dn);
			if (Half) Half->ConstB = 0.5f;
			ConnectSmart(Pin.Expr, Pin.OutputPin, Half, TEXT("A"));
			UMaterialExpressionAdd* Bias = Spawn<UMaterialExpressionAdd>(Dn);
			if (Bias) Bias->ConstB = 0.5f;
			ConnectSmart(Half, TEXT(""), Bias, TEXT("A"));
			return { Bias, TEXT(""), Pin.NumChannels, Dn, false };
		}

		static FString CanonicalSingleRegLane(const FString& Arg)
		{
			FString Base, Swiz;
			SplitRegSwizzle(Arg, Base, Swiz);
			if (Base.IsEmpty() || Swiz.IsEmpty()) return FString();
			return FString::Printf(TEXT("%s.%c"), *Base, Swiz[0]);
		}

		template<typename TVal>
		static void ClearTrackedRegMap(TMap<FString, TVal>& Map, const FString& Base, const FString& Mask)
		{
			Map.Remove(Base);
			const FString Prefix = Base + TEXT(".");
			if (Mask.IsEmpty() || Mask.Equals(TEXT("xyzw")))
			{
				Map.Remove(Prefix + TEXT("x"));
				Map.Remove(Prefix + TEXT("y"));
				Map.Remove(Prefix + TEXT("z"));
				Map.Remove(Prefix + TEXT("w"));
			}
			else
			{
				for (int32 m = 0; m < Mask.Len(); ++m)
					Map.Remove(Prefix + FString::Chr(NormalizeSwizzleChar(Mask[m])));
			}
		}

		void AddTrackedReg(TSet<FString>& Set, const FString& DstRaw)
		{
			FString Base, Mask;
			SplitRegSwizzle(DstRaw, Base, Mask);
			if (Base.IsEmpty() || Base.Equals(TEXT("null"), ESearchCase::IgnoreCase)) return;
			if (Mask.IsEmpty() || Mask.Equals(TEXT("xyzw")))
			{
				Set.Add(Base);
				Set.Add(Base + TEXT(".x"));
				Set.Add(Base + TEXT(".y"));
				Set.Add(Base + TEXT(".z"));
				Set.Add(Base + TEXT(".w"));
			}
			else
			{
				Set.Add(Base + TEXT(".") + Mask);
				for (int32 k = 0; k < Mask.Len(); ++k)
					Set.Add(FString::Printf(TEXT("%s.%c"), *Base, NormalizeSwizzleChar(Mask[k])));
			}
		}

		bool IsTrackedReg(const TSet<FString>& Set, FString RawOp) const
		{
			RawOp.TrimStartAndEndInline();
			if (RawOp.StartsWith(TEXT("-"))) RawOp.RightChopInline(1);
			if (RawOp.StartsWith(TEXT("|")) && RawOp.EndsWith(TEXT("|"))) RawOp = RawOp.Mid(1, RawOp.Len() - 2);
			if (RawOp.IsEmpty()) return false;
			if (Set.Contains(RawOp)) return true;
			FString Base, Swiz;
			SplitRegSwizzle(RawOp, Base, Swiz);
			if (Set.Contains(Base)) return true;
			FString Eff = ComputeEffectiveSwizzle(Swiz, false);
			if (!Eff.IsEmpty())
			{
				if (Set.Contains(Base + TEXT(".") + Eff)) return true;
				if (Set.Contains(FString::Printf(TEXT("%s.%c"), *Base, Eff[0]))) return true;
			}
			return false;
		}

		static void ClearTrackedRegSet(TSet<FString>& Set, const FString& Base, const FString& Mask)
		{
			Set.Remove(Base);
			const FString Prefix = Base + TEXT(".");
			if (Mask.IsEmpty() || Mask.Equals(TEXT("xyzw")))
			{
				for (auto It = Set.CreateIterator(); It; ++It)
				{
					if (It->StartsWith(Prefix)) It.RemoveCurrent();
				}
			}
			else
			{
				Set.Remove(FString::Printf(TEXT("%s.%s"), *Base, *Mask));
				for (auto It = Set.CreateIterator(); It; ++It)
				{
					if (It->StartsWith(Prefix) && MasksOverlap(It->Mid(Prefix.Len()), Mask))
						It.RemoveCurrent();
				}
			}
		}

		void ClearCondsForWrite(const FString& Base, const FString& Mask)
		{
			if (!Mask.IsEmpty() && !Mask.Equals(TEXT("xyzw")))
			{
				PowCondRegs.Remove(Base);
				PowCondRegs.Remove(FString::Printf(TEXT("%s.%s"), *Base, *Mask));
				PowLogBases.Remove(FString::Printf(TEXT("%s.%s"), *Base, *Mask));
				CompareConds.Remove(FString::Printf(TEXT("%s.%s"), *Base, *Mask));
				for (int32 i = 0; i < Mask.Len(); ++i)
				{
					const FString LaneKey = FString::Printf(TEXT("%s.%c"), *Base, Mask[i]);
					PowCondRegs.Remove(LaneKey);
					PowLogBases.Remove(LaneKey);
					CompareConds.Remove(LaneKey);
				}
				const FString Prefix = Base + TEXT(".");
				for (auto It = CompareConds.CreateIterator(); It; ++It)
				{
					if (It.Key().StartsWith(Prefix) && MasksOverlap(It.Key().Mid(Prefix.Len()), Mask))
						It.RemoveCurrent();
				}
			}
			else
			{
				PowCondRegs.Remove(Base);
				PowLogBases.Remove(Base);
				CompareConds.Remove(Base);
				const FString Prefix = Base + TEXT(".");
				for (auto It = CompareConds.CreateIterator(); It; ++It)
				{
					if (It.Key().StartsWith(Prefix)) It.RemoveCurrent();
				}
			}
			if (Base.Equals(TranslatedWorldPosReg) && (Mask.IsEmpty() || Mask.Contains(TEXT("x")) || Mask.Contains(TEXT("y")) || Mask.Contains(TEXT("z")) || (!TranslatedWorldPosMask.IsEmpty() && MasksOverlap(Mask, TranslatedWorldPosMask))))
			{
				TranslatedWorldPosReg.Empty();
				TranslatedWorldPosMask.Empty();
			}
			if (Base.Equals(CameraVecRsqBase) && (Mask.IsEmpty() || Mask.Contains(FString::Chr(CameraVecRsqLane))))
				CameraVecRsqReg.Empty();
			ClearTrackedRegSet(SvPosRectRegs, Base, Mask);
			ClearTrackedRegSet(PixelDepthRegs, Base, Mask);
			ClearTrackedRegSet(SceneDepthRegs, Base, Mask);
			ClearTrackedRegSet(SceneDepthDiffRegs, Base, Mask);
			ClearTrackedRegSet(ClipScreenPosRegs, Base, Mask);
			ClearTrackedRegSet(ClipScreenPosWRegs, Base, Mask);
			ClearTrackedRegMap(PpDeviceZSamples, Base, Mask);
			ClearTrackedRegMap(PpDeviceZMulZSamples, Base, Mask);
			ClearTrackedRegMap(PpDeviceZAddZSamples, Base, Mask);
			ClearTrackedRegMap(PpDeviceZInvZSamples, Base, Mask);
			ClearTrackedRegMap(PpDeviceZTexReg, Base, Mask);
			ClearTrackedRegSet(EngineWorldNormalRawRegs, Base, Mask);
			ClearTrackedRegSet(SkyViewTexRegs, Base, Mask);
			ClearTrackedRegMap(SlwExtScatMap, Base, Mask);
			ClearTrackedRegMap(SlwExtAbsMap, Base, Mask);
			ClearTrackedRegSet(SlwHgPhaseRegs, Base, Mask);
			ClearTrackedRegMap(SlwPhaseGArgMap, Base, Mask);
			ClearTrackedRegSet(SkyDiskTestRegs, Base, Mask);
			ClearTrackedRegSet(MacroUvOffsetRegs, Base, Mask);
			ClearTrackedRegMap(RvtUvSampleMap, Base, Mask);
			ClearTrackedRegMap(RvtPageTableMap, Base, Mask);
			ClearTrackedRegMap(RvtNormalXyRawMap, Base, Mask);
			ClearTrackedRegMap(RvtNormalSignZRawMap, Base, Mask);
			ClearTrackedRegMap(RvtUnpackedNormXyMap, Base, Mask);
			ClearTrackedRegMap(RvtNormalSignZScaledMap, Base, Mask);
			ClearTrackedRegMap(RvtNormalDot2Map, Base, Mask);
			ClearTrackedRegMap(RvtNormalSqrtZMap, Base, Mask);
			ClearTrackedRegMap(RvtYCoCgCoRawMap, Base, Mask);
			ClearTrackedRegMap(RvtYCoCgCgRawMap, Base, Mask);
			ClearTrackedRegMap(RvtYCoCgScaleRawMap, Base, Mask);
			ClearTrackedRegMap(RvtYCoCgScaleDenomMap, Base, Mask);
			ClearTrackedRegMap(RvtYCoCgScaleMap, Base, Mask);
			ClearTrackedRegMap(RvtYCoCgShiftedCoMap, Base, Mask);
			ClearTrackedRegMap(RvtYCoCgShiftedCgMap, Base, Mask);
			ClearTrackedRegMap(RvtYCoCgLinearMap, Base, Mask);
			PrimStructRowOffsets.Remove(Base);
			if (Mask.IsEmpty() || Mask.Equals(TEXT("xyzw")))
			{
				const FString Prefix = Base + TEXT(".");
				for (auto It = PowCondRegs.CreateIterator(); It; ++It)
				{
					if (It->StartsWith(Prefix)) It.RemoveCurrent();
				}
				for (auto It = PowLogBases.CreateIterator(); It; ++It)
				{
					if (It.Key().StartsWith(Prefix)) It.RemoveCurrent();
				}
				for (auto It = CompareConds.CreateIterator(); It; ++It)
				{
					if (It.Key().StartsWith(Prefix)) It.RemoveCurrent();
				}
				for (auto It = PrimStructRowOffsets.CreateIterator(); It; ++It)
				{
					if (It.Key().StartsWith(Prefix)) It.RemoveCurrent();
				}
			}
			else
			{
				PowCondRegs.Remove(Base);
				PowCondRegs.Remove(FString::Printf(TEXT("%s.%s"), *Base, *Mask));
				PowLogBases.Remove(FString::Printf(TEXT("%s.%s"), *Base, *Mask));
				CompareConds.Remove(FString::Printf(TEXT("%s.%s"), *Base, *Mask));
				const FString Prefix = Base + TEXT(".");
				for (auto It = PowCondRegs.CreateIterator(); It; ++It)
				{
					if (It->StartsWith(Prefix) && MasksOverlap(It->Mid(Prefix.Len()), Mask))
						It.RemoveCurrent();
				}
				for (auto It = PowLogBases.CreateIterator(); It; ++It)
				{
					if (It.Key().StartsWith(Prefix) && MasksOverlap(It.Key().Mid(Prefix.Len()), Mask))
						It.RemoveCurrent();
				}
				for (auto It = CompareConds.CreateIterator(); It; ++It)
				{
					if (It.Key().StartsWith(Prefix) && MasksOverlap(It.Key().Mid(Prefix.Len()), Mask))
						It.RemoveCurrent();
				}
				for (auto It = PrimStructRowOffsets.CreateIterator(); It; ++It)
				{
					if (It.Key().StartsWith(Prefix) && MasksOverlap(It.Key().Mid(Prefix.Len()), Mask))
						It.RemoveCurrent();
				}
			}
		}

		void SetReg(const FString& DstRaw, const FExprPin& Pin)
		{
			FString Base, Mask;
			SplitRegSwizzle(DstRaw, Base, Mask);
			if (Base.IsEmpty() || Base.Equals(TEXT("null"), ESearchCase::IgnoreCase)) return;

			ClearCondsForWrite(Base, Mask);

			if (Mask.IsEmpty() || Mask.Equals(TEXT("xyzw")))
			{
				static const TCHAR* AllSubs[] = { TEXT("x"), TEXT("y"), TEXT("z"), TEXT("w"),
					TEXT("xyz"), TEXT("xzw"), TEXT("xyw"), TEXT("yzw"),
					TEXT("xy"), TEXT("yz"), TEXT("zw"), TEXT("xz"), TEXT("xw"), TEXT("yw") };
				for (const TCHAR* Sub : AllSubs)
					RegValues.Remove(FString::Printf(TEXT("%s.%s"), *Base, Sub));
				RegValues.Add(Base, Pin);
				return;
			}

			// Split any existing overlapping aggregate sub-register into unaffected scalar lanes before overwriting
			struct FSubRegDef { const TCHAR* KeySuffix; const TCHAR* Lanes; };
			static const FSubRegDef Aggregates[] = {
				{ TEXT(""), TEXT("xyzw") },
				{ TEXT(".xyz"), TEXT("xyz") },
				{ TEXT(".xzw"), TEXT("xzw") },
				{ TEXT(".xyw"), TEXT("xyw") },
				{ TEXT(".yzw"), TEXT("yzw") },
				{ TEXT(".xy"), TEXT("xy") },
				{ TEXT(".yz"), TEXT("yz") },
				{ TEXT(".zw"), TEXT("zw") },
				{ TEXT(".xz"), TEXT("xz") },
				{ TEXT(".xw"), TEXT("xw") },
				{ TEXT(".yw"), TEXT("yw") }
			};

			for (const FSubRegDef& Def : Aggregates)
			{
				if (!MasksOverlap(Def.Lanes, Mask)) continue;
				const FString AggKey = Base + Def.KeySuffix;
				if (FExprPin* ExistingPtr = RegValues.Find(AggKey))
				{
					FExprPin OldPin = *ExistingPtr;
					RegValues.Remove(AggKey);
					if ((OldPin.IsValid() || OldPin.bIsBoilerplate) && !FString(Def.Lanes).Equals(Mask))
					{
						const bool bHasRgba = OldPin.IsValid() && (
							OldPin.Expr->IsA<UMaterialExpressionTextureBase>() ||
							OldPin.Expr->IsA<UMaterialExpressionVectorParameter>() ||
							OldPin.Expr->IsA<UMaterialExpressionParticleColor>() ||
							OldPin.Expr->IsA<UMaterialExpressionVertexColor>());
						const FString LanesStr(Def.Lanes);
						for (int32 k = 0; k < LanesStr.Len(); ++k)
						{
							const TCHAR LaneCh = LanesStr[k];
							if (!Mask.Contains(FString::Chr(LaneCh)) &&
								(OldPin.bIsBoilerplate || OldPin.NumChannels == 1 || k < OldPin.NumChannels || (bHasRgba && k == 3)))
							{
								FExprPin Preserved;
								if (OldPin.bIsBoilerplate || OldPin.NumChannels == 1)
								{
									Preserved = OldPin;
								}
								else if (bHasRgba && k == 3)
								{
									Preserved = { OldPin.Expr, TEXT("A"), 1, OldPin.Depth, false };
								}
								else
								{
									const TCHAR SrcCh[2] = { TEXT("xyzw")[k], 0 };
									Preserved = ApplyMask(OldPin, SrcCh, true);
								}
								RegValues.Add(FString::Printf(TEXT("%s.%c"), *Base, LaneCh), Preserved);
							}
						}
					}
				}
			}

			for (int32 i = 0; i < Mask.Len(); ++i)
				RegValues.Remove(FString::Printf(TEXT("%s.%c"), *Base, Mask[i]));
			RegValues.Remove(FString::Printf(TEXT("%s.%s"), *Base, *Mask));

			// Never store non-x-prefix multi-lane aggregates (e.g. .xw, .zw, .yzw, .xzw):
			// decompose per-lane so ExtractLaneFromMap/ResolveReg never misalign lane indices.
			const bool bContiguousPrefix = Mask.Equals(TEXT("xy")) || Mask.Equals(TEXT("xyz")) || Mask.Equals(TEXT("xyzw"));
			if (Mask.Len() > 1 && !bContiguousPrefix)
			{
				for (int32 k = 0; k < Mask.Len(); ++k)
				{
					FExprPin LanePin = Pin;
					if (Pin.IsValid() && !Pin.bIsBoilerplate && Pin.NumChannels > 1)
					{
						int32 SrcIdx = k;
						if (Pin.NumChannels == Mask.Len())
							SrcIdx = k;
						else if (Pin.NumChannels >= 4)
							SrcIdx = SwizzleCharToIndex(Mask[k]);
						else
							SrcIdx = FMath::Min(SwizzleCharToIndex(Mask[k]), Pin.NumChannels - 1);
						const TCHAR SrcCh[2] = { TEXT("xyzw")[FMath::Clamp(SrcIdx, 0, 3)], 0 };
						LanePin = ApplyMask(Pin, SrcCh, true);
					}
					if (LanePin.IsValid() || LanePin.bIsBoilerplate)
						RegValues.Add(FString::Printf(TEXT("%s.%c"), *Base, Mask[k]), LanePin);
				}
				return;
			}

			if (Mask.Len() > 1 && Pin.NumChannels == 1 && Pin.IsValid() && !Pin.bIsBoilerplate)
			{
				FExprPin Acc = Pin;
				for (int32 i = 1; i < Mask.Len(); ++i)
					Acc = CombinePins(Acc, Pin);
				RegValues.Add(FString::Printf(TEXT("%s.%s"), *Base, *Mask), Acc);
			}
			else if (!Pin.IsValid() && !Pin.bIsBoilerplate)
			{
				RegValues.Remove(FString::Printf(TEXT("%s.%s"), *Base, *Mask));
			}
			else
			{
				FExprPin StorePin = Pin;
				if (StorePin.IsValid() && !StorePin.bIsBoilerplate && StorePin.NumChannels > Mask.Len())
				{
					const TCHAR* TrimMask = (Mask.Len() == 1) ? TEXT("x") : (Mask.Len() == 2) ? TEXT("xy") : TEXT("xyz");
					StorePin = ApplyMask(StorePin, TrimMask, true);
				}
				RegValues.Add(FString::Printf(TEXT("%s.%s"), *Base, *Mask), StorePin);
			}
		}

		bool ExtractLaneFromMap(const TMap<FString, FExprPin>& Map, const FString& Base, TCHAR Ch, FExprPin& OutPin, bool bAllowWholeBase = true)
		{
			const FString LaneKey = FString::Printf(TEXT("%s.%c"), *Base, Ch);
			if (const FExprPin* Direct = Map.Find(LaneKey))
			{
				OutPin = *Direct;
				return OutPin.IsValid() || OutPin.bIsBoilerplate;
			}

			struct FSubRegDef { const TCHAR* KeySuffix; const TCHAR* Lanes; };
			static const FSubRegDef Sources[] = {
				{ TEXT(".xyz"), TEXT("xyz") },
				{ TEXT(".xzw"), TEXT("xzw") },
				{ TEXT(".xyw"), TEXT("xyw") },
				{ TEXT(".yzw"), TEXT("yzw") },
				{ TEXT(".xy"), TEXT("xy") },
				{ TEXT(".yz"), TEXT("yz") },
				{ TEXT(".zw"), TEXT("zw") },
				{ TEXT(".xz"), TEXT("xz") },
				{ TEXT(".xw"), TEXT("xw") },
				{ TEXT(".yw"), TEXT("yw") },
				{ TEXT(""), TEXT("xyzw") }
			};

			for (const FSubRegDef& Def : Sources)
			{
				if (!bAllowWholeBase && Def.KeySuffix[0] == 0) continue;
				const FString LanesStr(Def.Lanes);
				int32 LocalIdx = INDEX_NONE;
				if (!LanesStr.FindChar(Ch, LocalIdx)) continue;
				if (const FExprPin* SrcPtr = Map.Find(Base + Def.KeySuffix))
				{
					FExprPin SrcPin = *SrcPtr;
					if (SrcPin.bIsBoilerplate)
					{
						OutPin = SrcPin;
						return true;
					}
					if (!SrcPin.IsValid()) continue;
					if (SrcPin.NumChannels > 1 && LocalIdx >= SrcPin.NumChannels) continue;
					const TCHAR SrcCh[2] = { TEXT("xyzw")[LocalIdx], 0 };
					OutPin = (SrcPin.NumChannels == 1) ? SrcPin : ApplyMask(SrcPin, SrcCh, true);
					return OutPin.IsValid() || OutPin.bIsBoilerplate;
				}
			}
			return false;
		}

		bool ExtractLaneFromStored(const FString& Base, TCHAR Ch, FExprPin& OutPin, bool bAllowWholeBase = true)
		{
			return ExtractLaneFromMap(RegValues, Base, Ch, OutPin, bAllowWholeBase);
		}

		bool ResolveReg(const FString& Base, const FString& RawSwizzle, FExprPin& OutPin)
		{
			struct FSubRegDef { const TCHAR* KeySuffix; const TCHAR* Lanes; };
			static const FSubRegDef SubDefs[] = {
				{ TEXT(".xyz"), TEXT("xyz") },
				{ TEXT(".xzw"), TEXT("xzw") },
				{ TEXT(".xyw"), TEXT("xyw") },
				{ TEXT(".yzw"), TEXT("yzw") },
				{ TEXT(".xy"), TEXT("xy") },
				{ TEXT(".yz"), TEXT("yz") },
				{ TEXT(".zw"), TEXT("zw") },
				{ TEXT(".xz"), TEXT("xz") },
				{ TEXT(".xw"), TEXT("xw") },
				{ TEXT(".yw"), TEXT("yw") }
			};
			static const TCHAR* FallbackSubs[] = {
				TEXT(".xyz"), TEXT(".xzw"), TEXT(".xyw"), TEXT(".yzw"),
				TEXT(".xy"), TEXT(".yz"), TEXT(".zw"), TEXT(".xz"), TEXT(".xw"), TEXT(".yw"),
				TEXT(".x"), TEXT(".y"), TEXT(".z"), TEXT(".w")
			};

			FString Eff = ComputeEffectiveSwizzle(RawSwizzle, false);
			if (Eff.IsEmpty())
			{
				if (FExprPin* Whole = RegValues.Find(Base))
				{
					OutPin = *Whole;
					return OutPin.IsValid() || OutPin.bIsBoilerplate;
				}
				FExprPin* Xy = RegValues.Find(Base + TEXT(".xy"));
				FExprPin* Zw = RegValues.Find(Base + TEXT(".zw"));
				if (Xy && Zw)
				{
					FExprPin XyC = *Xy, ZwC = *Zw;
					OutPin = CombinePins(XyC, ZwC);
					RegValues.Add(Base, OutPin);
					return true;
				}
				FExprPin* Xyz = RegValues.Find(Base + TEXT(".xyz"));
				FExprPin* WOnly = RegValues.Find(Base + TEXT(".w"));
				if (Xyz && WOnly)
				{
					FExprPin XyzC = *Xyz, WC = *WOnly;
					OutPin = CombinePins(XyzC, WC);
					RegValues.Add(Base, OutPin);
					return true;
				}
				for (const TCHAR* Sub : FallbackSubs)
				{
					if (FExprPin* Found = RegValues.Find(Base + Sub))
					{
						OutPin = *Found;
						return OutPin.IsValid() || OutPin.bIsBoilerplate;
					}
				}
				return false;
			}

			bool bAllSame = (Eff.Len() >= 1);
			for (int32 i = 1; i < Eff.Len(); ++i)
			{
				if (Eff[i] != Eff[0]) { bAllSame = false; break; }
			}
			if (bAllSame && Eff.Len() > 1 && !CurrentOpCode.StartsWith(TEXT("sample")) && CurrentOpCode != TEXT("dp4"))
				Eff = Eff.Left(1);

			// 1. Exact register / exact sub-register match
			if (Eff.Equals(TEXT("xyzw")))
			{
				if (FExprPin* Whole = RegValues.Find(Base))
				{
					OutPin = *Whole;
					return OutPin.IsValid() || OutPin.bIsBoilerplate;
				}
			}
			else if (FExprPin* Exact = RegValues.Find(Base + TEXT(".") + Eff))
			{
				OutPin = *Exact;
				return OutPin.IsValid() || OutPin.bIsBoilerplate;
			}

			// 2. Whole register stored -> slice Eff directly
			if (FExprPin* Whole = RegValues.Find(Base))
			{
				FExprPin WholeCopy = *Whole;
				if (WholeCopy.bIsBoilerplate)
				{
					OutPin = WholeCopy;
					return true;
				}
				OutPin = (Eff.Equals(TEXT("xyzw")) && WholeCopy.NumChannels == 4) ? WholeCopy : ApplyMask(WholeCopy, Eff, true);
				return OutPin.IsValid();
			}

			// 3. Single-lane query
			if (Eff.Len() == 1)
			{
				FExprPin Extracted;
				if (ExtractLaneFromStored(Base, Eff[0], Extracted, false))
				{
					RegValues.Add(Base + TEXT(".") + Eff, Extracted);
					OutPin = Extracted;
					return true;
				}
				return false;
			}

			// 4. Single stored sub-register remap (e.g. "yzx" inside ".xyz", "yzw" inside ".yzw", "zxw" inside ".xzw")
			for (const FSubRegDef& Def : SubDefs)
			{
				if (FExprPin* SubPtr = RegValues.Find(Base + Def.KeySuffix))
				{
					const FString LanesStr(Def.Lanes);
					FString LocalSwiz;
					bool bAllCovered = true;
					for (int32 k = 0; k < Eff.Len(); ++k)
					{
						int32 LocalIdx = INDEX_NONE;
						if (!LanesStr.FindChar(Eff[k], LocalIdx))
						{
							bAllCovered = false;
							break;
						}
						LocalSwiz.AppendChar(TEXT("xyzw")[LocalIdx]);
					}
					if (bAllCovered)
					{
						FExprPin SubCopy = *SubPtr;
						if (SubCopy.bIsBoilerplate)
						{
							OutPin = SubCopy;
							return true;
						}
						if (SubCopy.IsValid())
						{
							OutPin = ApplyMask(SubCopy, LocalSwiz, true);
							return OutPin.IsValid();
						}
					}
				}
			}

			// 5. Multi-fragment assembly
			if (Eff.Equals(TEXT("xyzw")))
			{
				FExprPin* Xy = RegValues.Find(Base + TEXT(".xy"));
				FExprPin* Zw = RegValues.Find(Base + TEXT(".zw"));
				if (Xy && Zw)
				{
					FExprPin XyC = *Xy, ZwC = *Zw;
					OutPin = CombinePins(XyC, ZwC);
					RegValues.Add(Base, OutPin);
					return OutPin.IsValid() || OutPin.bIsBoilerplate;
				}
				FExprPin* Xyz = RegValues.Find(Base + TEXT(".xyz"));
				FExprPin* WOnly = RegValues.Find(Base + TEXT(".w"));
				if (Xyz && WOnly)
				{
					FExprPin XyzC = *Xyz, WC = *WOnly;
					OutPin = CombinePins(XyzC, WC);
					RegValues.Add(Base, OutPin);
					return OutPin.IsValid() || OutPin.bIsBoilerplate;
				}
			}
			else if (Eff.Len() == 3)
			{
				FExprPin Extra;
				if (FExprPin* Prefix2 = RegValues.Find(Base + TEXT(".") + Eff.Left(2)))
				{
					FExprPin P2C = *Prefix2;
					if (ExtractLaneFromStored(Base, Eff[2], Extra, false))
					{
						OutPin = CombinePins(P2C, Extra);
						bool bAsc = SwizzleCharToIndex(Eff[0]) < SwizzleCharToIndex(Eff[1]) && SwizzleCharToIndex(Eff[1]) < SwizzleCharToIndex(Eff[2]);
						if (bAsc) RegValues.Add(Base + TEXT(".") + Eff, OutPin);
						return OutPin.IsValid() || OutPin.bIsBoilerplate;
					}
				}
				if (FExprPin* Suffix2 = RegValues.Find(Base + TEXT(".") + Eff.Right(2)))
				{
					FExprPin S2C = *Suffix2;
					if (ExtractLaneFromStored(Base, Eff[0], Extra, false))
					{
						OutPin = CombinePins(Extra, S2C);
						bool bAsc = SwizzleCharToIndex(Eff[0]) < SwizzleCharToIndex(Eff[1]) && SwizzleCharToIndex(Eff[1]) < SwizzleCharToIndex(Eff[2]);
						if (bAsc) RegValues.Add(Base + TEXT(".") + Eff, OutPin);
						return OutPin.IsValid() || OutPin.bIsBoilerplate;
					}
				}
			}

			TArray<FExprPin> AssembledLanes;
			AssembledLanes.Reserve(Eff.Len());
			bool bAllFound = true;
			bool bAnyValid = false;
			for (int32 k = 0; k < Eff.Len(); ++k)
			{
				FExprPin LanePin;
				if (!ExtractLaneFromStored(Base, Eff[k], LanePin, false))
				{
					bAllFound = false;
					break;
				}
				if (LanePin.IsValid()) bAnyValid = true;
				AssembledLanes.Add(LanePin);
			}
			if (bAllFound && AssembledLanes.Num() == Eff.Len())
			{
				if (!bAnyValid)
				{
					OutPin = AssembledLanes[0];
					return true;
				}
				FExprPin Acc = AssembledLanes[0];
				for (int32 k = 1; k < AssembledLanes.Num(); ++k)
					Acc = CombinePins(Acc, AssembledLanes[k]);

				bool bStrictlyAsc = true;
				for (int32 k = 1; k < Eff.Len(); ++k)
				{
					if (SwizzleCharToIndex(Eff[k]) <= SwizzleCharToIndex(Eff[k - 1])) { bStrictlyAsc = false; break; }
				}
				if (bStrictlyAsc)
					RegValues.Add(Eff.Equals(TEXT("xyzw")) ? Base : (Base + TEXT(".") + Eff), Acc);

				OutPin = Acc;
				return OutPin.IsValid() || OutPin.bIsBoilerplate;
			}

			// 6. Partial fallback (only if stored lanes actually overlap the requested swizzle!)
			for (const TCHAR* Sub : FallbackSubs)
			{
				if (!MasksOverlap(Sub + 1, Eff)) continue;
				if (FExprPin* Found = RegValues.Find(Base + Sub))
				{
					FExprPin FoundCopy = *Found;
					if (FoundCopy.bIsBoilerplate)
					{
						OutPin = FoundCopy;
						return true;
					}
					OutPin = (FoundCopy.NumChannels > 1) ? ApplyMask(FoundCopy, Eff, true) : FoundCopy;
					return OutPin.IsValid();
				}
			}
			return false;
		}

		UMaterialExpressionParticleColor* GetOrSpawnParticleColor()
		{
			if (!CachedParticleColor)
				CachedParticleColor = Spawn<UMaterialExpressionParticleColor>(3);
			return CachedParticleColor;
		}

		UMaterialExpressionDynamicParameter* GetOrSpawnDynamicParam(int32 ParamIndex = 0)
		{
			if (UMaterialExpressionDynamicParameter** Found = CachedDynamicParams.Find(ParamIndex))
				return *Found;
			UMaterialExpressionDynamicParameter* DP = Spawn<UMaterialExpressionDynamicParameter>(4);
			if (DP)
			{
				DP->ParameterIndex = static_cast<uint32>(FMath::Clamp(ParamIndex, 0, 3));
				CachedDynamicParam = DP;
			}
			CachedDynamicParams.Add(ParamIndex, DP);
			return DP;
		}

		static FString DynamicParamPinForLane(UMaterialExpressionDynamicParameter* DP, int32 DynIdx)
		{
			if (DP)
			{
				const TArray<FExpressionOutput>& Outs = DP->GetOutputs();
				if (Outs.IsValidIndex(DynIdx) && !Outs[DynIdx].OutputName.IsNone())
					return Outs[DynIdx].OutputName.ToString();
			}
			return (DynIdx == 1) ? TEXT("G") : (DynIdx == 2) ? TEXT("B") : (DynIdx == 3) ? TEXT("A") : TEXT("R");
		}

		FExprPin GetOrSpawnTexCoord(int32 CoordIdx)
		{
			if (FExprPin* Cached = CachedTexCoords.Find(CoordIdx))
				return *Cached;
			UMaterialExpressionTextureCoordinate* UV = Spawn<UMaterialExpressionTextureCoordinate>(7);
			if (UV) UV->CoordinateIndex = CoordIdx;
			FExprPin Pin = { UV, TEXT(""), 2, 7, false };
			CachedTexCoords.Add(CoordIdx, Pin);
			return Pin;
		}

		FExprPin ResolveOperand(FString RawOp)
		{
			RawOp.TrimStartAndEndInline();
			bool bNegate = false;
			bool bAbs = false;
			if (RawOp.StartsWith(TEXT("-")))
			{
				bNegate = true;
				RawOp.RightChopInline(1);
			}
			if (RawOp.StartsWith(TEXT("|")) && RawOp.EndsWith(TEXT("|")))
			{
				bAbs = true;
				RawOp = RawOp.Mid(1, RawOp.Len() - 2);
			}

			FExprPin Result;
			if (RawOp.StartsWith(TEXT("l(")) && RawOp.EndsWith(TEXT(")")))
			{
				Result = MakeLitPinFromInner(RawOp, CurrentDstMask, CurrentOpCode, false);
			}
			else
			{
				FString Base, Swizzle;
				SplitRegSwizzle(RawOp, Base, Swizzle);

				// Check parsed DXBC input semantics (v0..v11)
				if (const EInputSemantic* Sem = InputSemantics.Find(Base))
				{
					if (*Sem == EInputSemantic::Boilerplate || *Sem == EInputSemantic::SvPosition)
					{
						Result.bIsBoilerplate = true;
						return Result;
					}
					if (*Sem == EInputSemantic::TranslatedWorldPos)
					{
						if (!CachedWorldPos) CachedWorldPos = Spawn<UMaterialExpressionWorldPosition>(8);
						FExprPin WpPin = MakeDemotedWS(CachedWorldPos, 7);
						FString Eff = ComputeEffectiveSwizzle(Swizzle.IsEmpty() ? TEXT("xyz") : Swizzle, false);
						Result = (Eff.IsEmpty() || Eff.Equals(TEXT("xyz"))) ? WpPin : ApplyMask(WpPin, Eff, true);
					}
					else if (*Sem == EInputSemantic::VertexFog)
					{
						FString Eff = ComputeEffectiveSwizzle(Swizzle.IsEmpty() ? TEXT("xyzw") : Swizzle, false);
						if (Eff.IsEmpty()) Eff = TEXT("xyzw");
						if (Eff.Len() == 1)
						{
							Result = MakeConst(Eff[0] == TEXT('w') ? 1.0f : 0.0f, 7);
						}
						else if (Eff.Equals(TEXT("xyzw")))
						{
							UMaterialExpressionConstant4Vector* C4 = Spawn<UMaterialExpressionConstant4Vector>(7);
							if (C4) C4->Constant = FLinearColor(0.0f, 0.0f, 0.0f, 1.0f);
							Result = { C4, TEXT(""), 4, 7, false };
						}
						else
						{
							UMaterialExpressionConstant4Vector* C4 = Spawn<UMaterialExpressionConstant4Vector>(7);
							if (C4) C4->Constant = FLinearColor(0.0f, 0.0f, 0.0f, 1.0f);
							Result = ApplyMask({ C4, TEXT(""), 4, 7, false }, Eff, true);
						}
					}
					else if (*Sem == EInputSemantic::ParticleColor)
					{
						UMaterialExpressionParticleColor* PC = GetOrSpawnParticleColor();
						FString Eff = ComputeEffectiveSwizzle(Swizzle.IsEmpty() ? TEXT("xyzw") : Swizzle, false);
						bool bAllW = !Eff.IsEmpty();
						for (int32 k = 0; k < Eff.Len(); ++k)
						{
							if (Eff[k] != TEXT('w')) { bAllW = false; break; }
						}
						if (bAllW)
							Result = { PC, TEXT("A"), 1, 3, false };
						else
							Result = ApplyMask({ PC, TEXT("RGB"), 3, 3, false }, Eff, true);
					}
					else if (*Sem == EInputSemantic::VertexColor)
					{
						if (!CachedVertexColor) CachedVertexColor = Spawn<UMaterialExpressionVertexColor>(7);
						FString Eff = ComputeEffectiveSwizzle(Swizzle.IsEmpty() ? TEXT("xyzw") : Swizzle, false);
						bool bAllW = !Eff.IsEmpty();
						for (int32 k = 0; k < Eff.Len(); ++k)
						{
							if (Eff[k] != TEXT('w')) { bAllW = false; break; }
						}
						if (bAllW)
							Result = { CachedVertexColor, TEXT("A"), 1, 7, false };
						else if (Eff.Equals(TEXT("xyzw")))
							Result = CombinePins({ CachedVertexColor, TEXT(""), 3, 7, false }, { CachedVertexColor, TEXT("A"), 1, 7, false });
						else
							Result = ApplyMask({ CachedVertexColor, TEXT(""), 3, 7, false }, Eff, true);
					}
					else if (*Sem == EInputSemantic::VertexNormalWS)
					{
						FString Eff = ComputeEffectiveSwizzle(Swizzle.IsEmpty() ? TEXT("xyz") : Swizzle, false);
						bool bAllW = !Eff.IsEmpty();
						for (int32 k = 0; k < Eff.Len(); ++k)
						{
							if (Eff[k] != TEXT('w')) { bAllW = false; break; }
						}
						if (bAllW)
						{
							Result = MakeConst(1.0f, 7);
						}
						else
						{
							if (!CachedVertexNormalWS) CachedVertexNormalWS = Spawn<UMaterialExpressionVertexNormalWS>(7);
							Result = ApplyMask({ CachedVertexNormalWS, TEXT(""), 3, 7, false }, Eff, true);
						}
					}
					else if (*Sem == EInputSemantic::VertexTangentWS)
					{
						FString Eff = ComputeEffectiveSwizzle(Swizzle.IsEmpty() ? TEXT("xyz") : Swizzle, false);
						bool bAllW = !Eff.IsEmpty();
						for (int32 k = 0; k < Eff.Len(); ++k)
						{
							if (Eff[k] != TEXT('w')) { bAllW = false; break; }
						}
						if (bAllW)
						{
							Result = MakeConst(0.0f, 7);
						}
						else
						{
							if (!CachedVertexTangentWS) CachedVertexTangentWS = Spawn<UMaterialExpressionVertexTangentWS>(7);
							Result = ApplyMask({ CachedVertexTangentWS, TEXT(""), 3, 7, false }, Eff, true);
						}
					}
					else if (*Sem == EInputSemantic::IsFrontFace)
					{
						if (!CachedTwoSidedSign) CachedTwoSidedSign = Spawn<UMaterialExpressionTwoSidedSign>(7);
						Result = { CachedTwoSidedSign, TEXT(""), 1, 7, false };
					}
					else if (*Sem == EInputSemantic::LocalPosition)
					{
						FString Eff = ComputeEffectiveSwizzle(Swizzle.IsEmpty() ? TEXT("xyz") : Swizzle, false);
						if (Eff.Equals(TEXT("w")))
						{
							Result = MakeConst(1.0f, 7);
						}
						else
						{
							UMaterialExpressionPreSkinnedPosition* LocalPos = Spawn<UMaterialExpressionPreSkinnedPosition>(7);
							FExprPin LPosPin = { LocalPos, TEXT(""), 3, 7, false };
							if (Eff.Contains(TEXT("w")))
							{
								LPosPin = CombinePins(LPosPin, MakeConst(1.0f, 7));
							}
							Result = ApplyMask(LPosPin, Eff, true);
						}
					}
					else if (*Sem == EInputSemantic::ParticleRandom)
					{
#if !defined(UEXPLORER_HEADLESS)
						Result = { Spawn<UMaterialExpressionParticleRandom>(7), TEXT(""), 1, 7, false };
#else
						Result = MakeConst(0.5f, 7);
#endif
					}
					else if (*Sem == EInputSemantic::ParticleTime)
					{
#if !defined(UEXPLORER_HEADLESS)
						Result = { Spawn<UMaterialExpressionParticleRelativeTime>(7), TEXT(""), 1, 7, false };
#else
						Result = MakeConst(0.5f, 7);
#endif
					}
					else if (*Sem == EInputSemantic::ParticlePosition)
					{
#if !defined(UEXPLORER_HEADLESS)
						FString Eff = ComputeEffectiveSwizzle(Swizzle.IsEmpty() ? TEXT("xyz") : Swizzle, false);
						if (Eff.Equals(TEXT("w")))
						{
							Result = { Spawn<UMaterialExpressionParticleRadius>(7), TEXT(""), 1, 7, false };
						}
						else
						{
							FExprPin PosPin = MakeDemotedWS(Spawn<UMaterialExpressionParticlePositionWS>(8), 7);
							Result = ApplyMask(PosPin, Eff, true);
						}
#else
						Result = MakeConst(0.0f, 7);
#endif
					}
					else if (*Sem == EInputSemantic::ParticleSize)
					{
#if !defined(UEXPLORER_HEADLESS)
						FString Eff = ComputeEffectiveSwizzle(Swizzle.IsEmpty() ? TEXT("xy") : Swizzle, false);
						Result = ApplyMask({ Spawn<UMaterialExpressionParticleSize>(7), TEXT(""), 2, 7, false }, Eff, true);
#else
						Result = MakeConst(1.0f, 7);
#endif
					}
					else if (*Sem == EInputSemantic::ParticleVelocity)
					{
#if !defined(UEXPLORER_HEADLESS)
						FString Eff = ComputeEffectiveSwizzle(Swizzle.IsEmpty() ? TEXT("xyz") : Swizzle, false);
						if (Eff.Equals(TEXT("w")))
						{
							Result = { Spawn<UMaterialExpressionParticleSpeed>(7), TEXT(""), 1, 7, false };
						}
						else
						{
							Result = ApplyMask({ Spawn<UMaterialExpressionParticleDirection>(7), TEXT(""), 3, 7, false }, Eff, true);
						}
#else
						Result = MakeConst(0.0f, 7);
#endif
					}
					else if (*Sem == EInputSemantic::DynamicParameter)
					{
						const int32* IdxPtr = InputDynParamIndex.Find(Base);
						const int32 ParamIdx = IdxPtr ? *IdxPtr : 0;
						UMaterialExpressionDynamicParameter* DP = GetOrSpawnDynamicParam(ParamIdx);
						FString Eff = ComputeEffectiveSwizzle(Swizzle.IsEmpty() ? TEXT("x") : Swizzle, false);
						if (Eff.IsEmpty()) Eff = TEXT("x");
						if (Eff.Equals(TEXT("xyz")))
						{
							Result = { DP, TEXT("RGB"), 3, 4, false };
						}
						else if (Eff.Equals(TEXT("xyzw")))
						{
							Result = { DP, TEXT("RGBA"), 4, 4, false };
						}
						else
						{
							FExprPin Acc = { DP, DynamicParamPinForLane(DP, SwizzleCharToIndex(Eff[0])), 1, 4, false };
							for (int32 k = 1; k < Eff.Len(); ++k)
							{
								FExprPin NextLane = { DP, DynamicParamPinForLane(DP, SwizzleCharToIndex(Eff[k])), 1, 4, false };
								Acc = CombinePins(Acc, NextLane);
							}
							Result = Acc;
						}
					}
					else if (*Sem == EInputSemantic::TexCoord0 || *Sem == EInputSemantic::UiTexCoord1 || *Sem == EInputSemantic::TexCoord2 || *Sem == EInputSemantic::TexCoord4)
					{
						const int32 BaseCoordIdx = (*Sem == EInputSemantic::TexCoord0) ? 0
							: (*Sem == EInputSemantic::UiTexCoord1) ? 1
							: (*Sem == EInputSemantic::TexCoord2) ? 2 : 4;
						FString Eff = ComputeEffectiveSwizzle(Swizzle.IsEmpty() ? TEXT("xy") : Swizzle, false);
						if (Eff.IsEmpty()) Eff = TEXT("xy");
						const bool bHasLow = Eff.Contains(TEXT("x")) || Eff.Contains(TEXT("y"));
						const bool bHasHigh = Eff.Contains(TEXT("z")) || Eff.Contains(TEXT("w"));
						if (bHasLow && !bHasHigh)
						{
							Result = ApplyMask(GetOrSpawnTexCoord(BaseCoordIdx), Eff, true);
						}
						else if (bHasHigh && !bHasLow)
						{
							FString Remapped;
							for (int32 k = 0; k < Eff.Len(); ++k)
								Remapped.AppendChar(Eff[k] == TEXT('z') ? TEXT('x') : TEXT('y'));
							Result = ApplyMask(GetOrSpawnTexCoord(BaseCoordIdx + 1), Remapped, true);
						}
						else
						{
							auto ExtractUvLane = [&](TCHAR Ch) -> FExprPin
							{
								const bool bIsHigh = (Ch == TEXT('z') || Ch == TEXT('w'));
								const TCHAR LocalCh[2] = { (Ch == TEXT('y') || Ch == TEXT('w')) ? TEXT('y') : TEXT('x'), 0 };
								return ApplyMask(GetOrSpawnTexCoord(bIsHigh ? (BaseCoordIdx + 1) : BaseCoordIdx), LocalCh, true);
							};
							FExprPin Acc = ExtractUvLane(Eff[0]);
							for (int32 k = 1; k < Eff.Len(); ++k)
								Acc = CombinePins(Acc, ExtractUvLane(Eff[k]));
							Result = Acc;
						}
					}
				}
				else if (Base.StartsWith(TEXT("cb")))
				{
					FString Eff = ComputeEffectiveSwizzle(Swizzle.IsEmpty() ? TEXT("xyzw") : Swizzle, false);
					if (Eff.IsEmpty()) Eff = TEXT("xyzw");
					bool bAllSameEff = (Eff.Len() >= 1);
					for (int32 k = 1; k < Eff.Len(); ++k)
					{
						if (Eff[k] != Eff[0]) { bAllSameEff = false; break; }
					}
					if (bAllSameEff && Eff.Len() > 1 && !CurrentOpCode.StartsWith(TEXT("dp")) && !CurrentOpCode.StartsWith(TEXT("sample")))
						Eff = Eff.Left(1);

					// View constant buffer special slots (GameTime, VS camera basis, CameraPositionWS, NormalOverrideParameter)
					if (Base.Equals(ViewCbPrefix + TEXT("[142]")) && (Eff.Contains(TEXT("z")) || Eff.Contains(TEXT("w"))))
					{
						if (!CachedTime) CachedTime = Spawn<UMaterialExpressionTime>(7);
						Result = { CachedTime, TEXT(""), 1, 7, false };
					}
					else if (Base.Equals(ViewCbPrefix + TEXT("[12]")) || Base.Equals(ViewCbPrefix + TEXT("[16]")) || Base.Equals(ViewCbPrefix + TEXT("[24]")))
					{
						UMaterialExpressionConstant3Vector* C3 = Spawn<UMaterialExpressionConstant3Vector>(7);
						if (C3) C3->Constant = FLinearColor(1.0f, 0.0f, 0.0f, 1.0f);
						Result = ApplyMask({ C3, TEXT(""), 3, 7, false }, Eff, true);
					}
					else if (Base.Equals(ViewCbPrefix + TEXT("[13]")) || Base.Equals(ViewCbPrefix + TEXT("[17]")) || Base.Equals(ViewCbPrefix + TEXT("[25]")))
					{
						UMaterialExpressionConstant3Vector* C3 = Spawn<UMaterialExpressionConstant3Vector>(7);
						if (C3) C3->Constant = FLinearColor(0.0f, 1.0f, 0.0f, 1.0f);
						Result = ApplyMask({ C3, TEXT(""), 3, 7, false }, Eff, true);
					}
					else if (Base.Equals(ViewCbPrefix + TEXT("[14]")) || Base.Equals(ViewCbPrefix + TEXT("[18]")))
					{
						UMaterialExpressionConstant3Vector* C3 = Spawn<UMaterialExpressionConstant3Vector>(7);
						if (C3) C3->Constant = FLinearColor(0.0f, 0.0f, 1.0f, 1.0f);
						Result = ApplyMask({ C3, TEXT(""), 3, 7, false }, Eff, true);
					}
					else if (Base.Equals(ViewCbPrefix + TEXT("[185]")))
					{
						UMaterialExpressionConstant3Vector* C3 = Spawn<UMaterialExpressionConstant3Vector>(7);
						if (C3) C3->Constant = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
						Result = ApplyMask({ C3, TEXT(""), 3, 7, false }, Eff, true);
					}
					else if (Base.Equals(ViewCbPrefix + TEXT("[67]")))
					{
						FExprPin CamPosPin;
						const FString CamKey = ViewCbPrefix + TEXT("[67]");
						if (FExprPin* Cached = ParamCache.Find(CamKey))
						{
							CamPosPin = *Cached;
						}
						else
						{
							UMaterialExpressionCameraPositionWS* CamPos = Spawn<UMaterialExpressionCameraPositionWS>(8);
							CamPosPin = MakeDemotedWS(CamPos, 7);
							ParamCache.Add(CamKey, CamPosPin);
						}
						Result = ApplyMask(CamPosPin, Eff, true);
					}
					else if (Base.Equals(ViewCbPrefix + TEXT("[70]")))
					{
						// View.PreViewTranslation is 0 in material-local world space (since WorldPosition already includes no offset)
						if (Eff.Len() == 1)
						{
							Result = MakeConst(0.0f, 7);
						}
						else
						{
							UMaterialExpressionConstant3Vector* C3 = Spawn<UMaterialExpressionConstant3Vector>(7);
							if (C3) C3->Constant = FLinearColor(0.0f, 0.0f, 0.0f, 1.0f);
							Result = ApplyMask({ C3, TEXT(""), 3, 7, false }, Eff, true);
						}
					}
					else if (Base.Equals(ViewCbPrefix + TEXT("[130]")))
					{
						if (!CachedViewSizeProp)
						{
							CachedViewSizeProp = Spawn<UMaterialExpressionViewProperty>(8);
							if (CachedViewSizeProp) CachedViewSizeProp->Property = MEVP_ViewSize;
						}
						FExprPin ViewSizePin = { CachedViewSizeProp, TEXT(""), 2, 7, false };
						const bool bNeedsXY = Eff.Contains(TEXT("x")) || Eff.Contains(TEXT("y"));
						const bool bNeedsZW = Eff.Contains(TEXT("z")) || Eff.Contains(TEXT("w"));
						if (!bNeedsZW)
						{
							Result = ApplyMask(ViewSizePin, Eff, true);
						}
						else
						{
							UMaterialExpressionConstant2Vector* One2 = Spawn<UMaterialExpressionConstant2Vector>(9);
							if (One2) { One2->R = 1.0f; One2->G = 1.0f; }
							UMaterialExpressionDivide* InvSize = Spawn<UMaterialExpressionDivide>(8);
							ConnectSmart(One2, TEXT(""), InvSize, TEXT("A"));
							ConnectSmart(ViewSizePin.Expr, ViewSizePin.OutputPin, InvSize, TEXT("B"));
							FExprPin InvSizePin = { InvSize, TEXT(""), 2, 7, false };
							if (!bNeedsXY)
							{
								FString Remapped;
								for (int32 ci = 0; ci < Eff.Len(); ++ci)
									Remapped.AppendChar(Eff[ci] == TEXT('z') ? TEXT('x') : TEXT('y'));
								Result = ApplyMask(InvSizePin, Remapped, true);
							}
							else
							{
								UMaterialExpressionAppendVector* App = Spawn<UMaterialExpressionAppendVector>(7);
								ConnectSmart(ViewSizePin.Expr, ViewSizePin.OutputPin, App, TEXT("A"));
								ConnectSmart(InvSizePin.Expr, InvSizePin.OutputPin, App, TEXT("B"));
								Result = ApplyMask({ App, TEXT(""), 4, 7, false }, Eff, true);
							}
						}
					}
					else if (Base.Equals(ViewCbPrefix + TEXT("[135]")))
					{
						// View.PreExposure / OneOverPreExposure = 1.0 in neutral lighting evaluation
						if (Eff.Len() == 1)
						{
							Result = MakeConst(1.0f, 7);
						}
						else
						{
							UMaterialExpressionConstant4Vector* C4 = Spawn<UMaterialExpressionConstant4Vector>(7);
							if (C4) C4->Constant = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
							Result = ApplyMask({ C4, TEXT(""), 4, 7, false }, Eff, true);
						}
					}
					else if (Base.Equals(ViewCbPrefix + TEXT("[161]")))
					{
						if (!CachedSkyLightDir0)
						{
							CachedSkyLightDir0 = Spawn<UMaterialExpressionSkyAtmosphereLightDirection>(7);
							if (CachedSkyLightDir0) CachedSkyLightDir0->LightIndex = 0;
						}
						Result = ApplyMask({ CachedSkyLightDir0, TEXT(""), 3, 7, false }, Eff, true);
					}
					else if (Base.Equals(ViewCbPrefix + TEXT("[183]")))
					{
						// View.RenderingReflectionCaptureMask = 0.0 during normal scene rendering (enables SkyDisk & ClearCoat path)
						if (Eff.Len() == 1)
						{
							Result = MakeConst(0.0f, 7);
						}
						else
						{
							UMaterialExpressionConstant4Vector* C4 = Spawn<UMaterialExpressionConstant4Vector>(7);
							if (C4) C4->Constant = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
							Result = ApplyMask({ C4, TEXT(""), 4, 7, false }, Eff, true);
						}
					}
					else if (Base.Equals(ViewCbPrefix + TEXT("[138]")))
					{
						if (Eff.Len() == 1)
						{
							Result = MakeConst(Eff[0] == TEXT('w') ? 1.0f : 0.0f, 7);
						}
						else
						{
							UMaterialExpressionConstant4Vector* C4 = Spawn<UMaterialExpressionConstant4Vector>(7);
							if (C4) C4->Constant = FLinearColor(0.0f, 0.0f, 0.0f, 1.0f);
							Result = ApplyMask({ C4, TEXT(""), 4, 7, false }, Eff, true);
						}
					}
					else if (Material && Material->MaterialDomain == MD_UI && !Base.StartsWith(MaterialCbPrefix + TEXT("[")) &&
						(Base.Equals(ViewCbPrefix + TEXT("[1]")) || Base.Equals(ViewCbPrefix + TEXT("[3]"))))
					{
						// SlateElementPixelShader View/Slate uniform block: cb[1]=(InvGamma=1,InvDispGamma=1,1,Contrast=1), cb[3].x=ShaderFlags(0)
						const bool bIsFlags = Base.Equals(ViewCbPrefix + TEXT("[3]"));
						const float V = bIsFlags ? 0.0f : 1.0f;
						if (Eff.Len() == 1)
						{
							Result = MakeConst(V, 7);
						}
						else
						{
							UMaterialExpressionConstant4Vector* C4 = Spawn<UMaterialExpressionConstant4Vector>(7);
							if (C4) C4->Constant = FLinearColor(V, V, V, V);
							Result = ApplyMask({ C4, TEXT(""), 4, 7, false }, Eff, true);
						}
					}
					else if (Material && Material->MaterialDomain == MD_PostProcess && Base.StartsWith(TEXT("cb0[")) &&
						!MaterialCbPrefix.Equals(TEXT("cb0")) && !ViewCbPrefix.Equals(TEXT("cb0")) &&
						(Base.Equals(TEXT("cb0[4]")) || Base.Equals(TEXT("cb0[5]")) || Base.Equals(TEXT("cb0[6]")) ||
						 Base.Equals(TEXT("cb0[37]")) || Base.Equals(TEXT("cb0[38]"))))
					{
						FLinearColor Val(0.0f, 0.0f, 0.0f, 0.0f);
						if (Base.Equals(TEXT("cb0[5]"))) Val = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
						else if (Base.Equals(TEXT("cb0[6]"))) Val = FLinearColor(0.0f, 0.0f, 1.0f, 1.0f);
						else if (Base.Equals(TEXT("cb0[38]"))) Val = FLinearColor(1920.0f, 1080.0f, 1.0f / 1920.0f, 1.0f / 1080.0f);
						UMaterialExpressionConstant4Vector* C4 = Spawn<UMaterialExpressionConstant4Vector>(7);
						if (C4) C4->Constant = Val;
						Result = ApplyMask({ C4, TEXT(""), 4, 7, false }, Eff, true);
					}
					else if (!Base.StartsWith(MaterialCbPrefix + TEXT("[")))
					{
						int32 CbBr = INDEX_NONE;
						const FString CbName = Base.FindChar(TEXT('['), CbBr) ? Base.Left(CbBr).ToLower() : Base.ToLower();
						const TMap<FString, int32>& MpcSlotsMap = bInVertexShader ? VsMpcCbSlots : PsMpcCbSlots;
						int32 MpcCollectionIdx = 0;
						bool bIsMpc = false;
						if (const int32* MappedMpcIdx = MpcSlotsMap.Find(CbName))
						{
							bIsMpc = true;
							MpcCollectionIdx = *MappedMpcIdx;
						}
						else if (!MpcCbPrefix.IsEmpty() && Base.StartsWith(MpcCbPrefix + TEXT("[")))
						{
							bIsMpc = true;
							MpcCollectionIdx = 0;
						}
						if (bIsMpc)
						{
							const FString CacheKey = Base + TEXT("|") + Eff;
							if (FExprPin* Cached = ParamCache.Find(CacheKey))
							{
								Result = *Cached;
							}
							else
							{
								int32 LBr = INDEX_NONE, RBr = INDEX_NONE, SlotIdx = 0;
								if (Base.FindChar(TEXT('['), LBr) && Base.FindChar(TEXT(']'), RBr) && RBr > LBr)
									SlotIdx = FCString::Atoi(*Base.Mid(LBr + 1, RBr - LBr - 1));

								UMaterialParameterCollection* TargetMpc = Mpcs.IsValidIndex(MpcCollectionIdx)
									? Mpcs[MpcCollectionIdx]
									: (MpcCollectionIdx == 0 ? PrimaryMpc : nullptr);

								if (TargetMpc)
								{
									const int32 ScalarCount = TargetMpc->ScalarParameters.Num();
									const int32 ScalarVectors = FMath::DivideAndRoundUp(ScalarCount, 4);
									if (SlotIdx < ScalarVectors)
									{
										auto MakeMpcScalar = [&](int32 ScalarIdx) -> FExprPin
										{
											if (!TargetMpc->ScalarParameters.IsValidIndex(ScalarIdx))
												return MakeConst(0.0f, 6);
											const FCollectionScalarParameter& SP = TargetMpc->ScalarParameters[ScalarIdx];
											const FString LaneKey = FString::Printf(TEXT("MPC|%d|S|%d"), MpcCollectionIdx, ScalarIdx);
											if (FExprPin* CachedLane = ParamCache.Find(LaneKey))
												return *CachedLane;
											UMaterialExpressionCollectionParameter* CP = Spawn<UMaterialExpressionCollectionParameter>(6);
											if (CP)
											{
												CP->Collection = TargetMpc;
												CP->ParameterName = SP.ParameterName;
												CP->ParameterId = SP.Id;
											}
											FExprPin Pin = { CP, TEXT(""), 1, 6, false };
											ParamCache.Add(LaneKey, Pin);
											return Pin;
										};
										FExprPin Acc = MakeMpcScalar(SlotIdx * 4 + SwizzleCharToIndex(Eff[0]));
										for (int32 k = 1; k < Eff.Len(); ++k)
											Acc = CombinePins(Acc, MakeMpcScalar(SlotIdx * 4 + SwizzleCharToIndex(Eff[k])));
										Result = Acc;
									}
									else if (TargetMpc->VectorParameters.IsValidIndex(SlotIdx - ScalarVectors))
									{
										const int32 VecIdx = SlotIdx - ScalarVectors;
										const FString VecKey = FString::Printf(TEXT("MPC|%d|V|%d"), MpcCollectionIdx, VecIdx);
										FExprPin VecPin;
										if (FExprPin* CachedVec = ParamCache.Find(VecKey))
										{
											VecPin = *CachedVec;
										}
										else
										{
											const FCollectionVectorParameter& VP = TargetMpc->VectorParameters[VecIdx];
											UMaterialExpressionCollectionParameter* CP = Spawn<UMaterialExpressionCollectionParameter>(6);
											if (CP)
											{
												CP->Collection = TargetMpc;
												CP->ParameterName = VP.ParameterName;
												CP->ParameterId = VP.Id;
											}
											VecPin = { CP, TEXT(""), 4, 6, false };
											ParamCache.Add(VecKey, VecPin);
										}
										Result = Eff.Equals(TEXT("xyzw")) ? VecPin : ApplyMask(VecPin, Eff, true);
									}
								}

								if (!Result.IsValid())
								{
									if (Eff.Len() == 4 || CurrentOpCode == TEXT("dp4"))
									{
										UMaterialExpressionConstant4Vector* C4 = Spawn<UMaterialExpressionConstant4Vector>(6);
										if (C4) C4->Constant = FLinearColor(0.25f, 0.25f, 0.25f, 0.25f);
										Result = { C4, TEXT(""), 4, 6, false };
									}
									else if (Eff.Len() == 2)
									{
										UMaterialExpressionConstant2Vector* C2 = Spawn<UMaterialExpressionConstant2Vector>(6);
										if (C2) { C2->R = 0.5f; C2->G = 0.5f; }
										Result = { C2, TEXT(""), 2, 6, false };
									}
									else
									{
										Result = MakeConst(1.0f, 6);
									}
								}
								ParamCache.Add(CacheKey, Result);
							}
						}
						else
						{
							// Check if this is Primitive.cb1 in FMeshParticleVertexFactory / single-draw-primitive shaders
							int32 LBr = INDEX_NONE, RBr = INDEX_NONE, PrimSlotIdx = -1;
							if (CbName.Equals(TEXT("cb1")) && !MaterialCbPrefix.Equals(TEXT("cb1")) &&
								Base.FindChar(TEXT('['), LBr) && Base.FindChar(TEXT(']'), RBr) && RBr > LBr)
							{
								PrimSlotIdx = FCString::Atoi(*Base.Mid(LBr + 1, RBr - LBr - 1));
							}
							if ((PrimSlotIdx == 3 || PrimSlotIdx == 5 || PrimSlotIdx == 18) && (Eff.Len() >= 3 || (Eff.Len() == 1 && Eff[0] != TEXT('w'))))
							{
								if (!CachedObjectPos.IsValid())
								{
									UMaterialExpressionObjectPositionWS* ObjPos = Spawn<UMaterialExpressionObjectPositionWS>(8);
									CachedObjectPos = MakeDemotedWS(ObjPos, 7);
								}
								Result = (Eff.Len() == 1) ? ApplyMask(CachedObjectPos, Eff, true) : CachedObjectPos;
							}
							else if (PrimSlotIdx == 5 && Eff == TEXT("w"))
							{
								UMaterialExpressionObjectRadius* ObjRad = Spawn<UMaterialExpressionObjectRadius>(7);
								Result = { ObjRad, TEXT(""), 1, 7, false };
							}
							else if ((PrimSlotIdx >= 0 && PrimSlotIdx <= 2 || PrimSlotIdx >= 6 && PrimSlotIdx <= 8) && Eff.Len() >= 3)
							{
								const bool bWorldToLocal = (PrimSlotIdx >= 6);
								const int32 Axis = bWorldToLocal ? (PrimSlotIdx - 6) : PrimSlotIdx;
								UMaterialExpressionConstant3Vector* Basis = Spawn<UMaterialExpressionConstant3Vector>(8);
								if (Basis)
								{
									Basis->Constant = (Axis == 0) ? FLinearColor(1.0f, 0.0f, 0.0f, 1.0f)
										: (Axis == 1) ? FLinearColor(0.0f, 1.0f, 0.0f, 1.0f)
										: FLinearColor(0.0f, 0.0f, 1.0f, 1.0f);
								}
								UMaterialExpressionTransform* Xf = Spawn<UMaterialExpressionTransform>(7);
								if (Xf)
								{
									Xf->TransformSourceType = bWorldToLocal ? TRANSFORMSOURCE_World : TRANSFORMSOURCE_Local;
									Xf->TransformType = bWorldToLocal ? TRANSFORM_Local : TRANSFORM_World;
									ConnectSmart(Basis, TEXT(""), Xf, TEXT(""));
								}
								FExprPin BasisPin = { Xf ? static_cast<UMaterialExpression*>(Xf) : static_cast<UMaterialExpression*>(Basis), TEXT(""), 3, 7, false };
								Result = ApplyMask(BasisPin, Eff, true);
							}
							else if (CbName.Equals(TEXT("cb4")) && PrimSlotIdx == -1)
							{
								int32 LBr4 = INDEX_NONE, RBr4 = INDEX_NONE, Cb4Slot = -1;
								if (Base.FindChar(TEXT('['), LBr4) && Base.FindChar(TEXT(']'), RBr4) && RBr4 > LBr4)
									Cb4Slot = FCString::Atoi(*Base.Mid(LBr4 + 1, RBr4 - LBr4 - 1));
								if (Cb4Slot == 24 || Cb4Slot == 25)
								{
									const float V4 = (Cb4Slot == 24) ? 0.25f : 1.0f;
									UMaterialExpressionConstant4Vector* C4 = Spawn<UMaterialExpressionConstant4Vector>(7);
									if (C4) C4->Constant = FLinearColor(V4, V4, V4, V4);
									Result = ApplyMask({ C4, TEXT(""), 4, 7, false }, Eff, true);
								}
								else
								{
									Result.bIsBoilerplate = true;
									return Result;
								}
							}
							else
							{
								Result.bIsBoilerplate = true;
								return Result;
							}
							if (Result.IsValid())
								ParamCache.Add(Base + TEXT("|") + Eff, Result);
						}
					}
					else
					{
						// Resolve Material constant buffer slots using exact CbSlotParamNames & EvaluatedCbSlots when available
						const FString CacheKey = Base + TEXT("|") + Eff;
						if (FExprPin* Cached = ParamCache.Find(CacheKey))
						{
							Result = *Cached;
						}
						else
						{
							int32 LBr = INDEX_NONE, RBr = INDEX_NONE, SlotIdx = 0;
							if (Base.FindChar(TEXT('['), LBr) && Base.FindChar(TEXT(']'), RBr) && RBr > LBr)
								SlotIdx = FCString::Atoi(*Base.Mid(LBr + 1, RBr - LBr - 1));

							const bool bHasWholeName = CbSlotParamNames.Contains(FString::Printf(TEXT("%d"), SlotIdx));
							const bool bHasCompNames =
								CbSlotParamNames.Contains(FString::Printf(TEXT("%d.x"), SlotIdx)) ||
								CbSlotParamNames.Contains(FString::Printf(TEXT("%d.y"), SlotIdx)) ||
								CbSlotParamNames.Contains(FString::Printf(TEXT("%d.z"), SlotIdx)) ||
								CbSlotParamNames.Contains(FString::Printf(TEXT("%d.w"), SlotIdx));
							const bool bHasPreshaderScalar =
								PreshaderScalarLanes.Contains(SlotIdx * 4 + 0) ||
								PreshaderScalarLanes.Contains(SlotIdx * 4 + 1) ||
								PreshaderScalarLanes.Contains(SlotIdx * 4 + 2) ||
								PreshaderScalarLanes.Contains(SlotIdx * 4 + 3);
							const bool bHasPreshaderVector = PreshaderVectorSlots.Contains(SlotIdx);
							const bool bIsPackedScalarSlot = bHasPreshaderScalar ||
								(!bHasPreshaderVector && !bHasWholeName && (bHasCompNames || (CbVectorCount > 0 && SlotIdx >= CbVectorCount)));

							auto MakeVectorConstantPin = [&](const FLinearColor& C, int32 Comps, int32 Depth) -> FExprPin
							{
								if (Comps <= 1) return MakeConst(C.R, Depth);
								if (Comps == 2)
								{
									UMaterialExpressionConstant2Vector* C2 = Spawn<UMaterialExpressionConstant2Vector>(Depth);
									if (C2) { C2->R = C.R; C2->G = C.G; }
									return { C2, TEXT(""), 2, Depth, false };
								}
								if (Comps == 3)
								{
									UMaterialExpressionConstant3Vector* C3 = Spawn<UMaterialExpressionConstant3Vector>(Depth);
									if (C3) C3->Constant = FLinearColor(C.R, C.G, C.B, 1.0f);
									return { C3, TEXT(""), 3, Depth, false };
								}
								UMaterialExpressionConstant4Vector* C4 = Spawn<UMaterialExpressionConstant4Vector>(Depth);
								if (C4) C4->Constant = C;
								return { C4, TEXT(""), 4, Depth, false };
							};

							auto BuildPreshaderNodeImpl = [&](auto& Self, const FPreshaderAstNode& Ast) -> FExprPin
							{
								if (Ast.ParamName.Equals(TEXT("SelectionColor"), ESearchCase::IgnoreCase) ||
									Ast.ParamName.Equals(TEXT("SelectionColor.a"), ESearchCase::IgnoreCase))
								{
									return { MakeConst(0.0f, 6).Expr, TEXT(""), 1, 6, false, true };
								}
								if (Ast.Op == TEXT("Const") || Ast.Op == TEXT("RvtUniform") || Ast.Op == TEXT("TextureSize") ||
									Ast.Op == TEXT("TexelSize") || Ast.Op == TEXT("ExternalTextureCoordinateScaleRotation") ||
									Ast.Op == TEXT("ExternalTextureCoordinateOffset"))
								{
									const FLinearColor& C = Ast.ConstValue;
									if (FMath::IsNearlyEqual(C.R, C.G, 1e-6f) && FMath::IsNearlyEqual(C.R, C.B, 1e-6f) && FMath::IsNearlyEqual(C.R, C.A, 1e-6f))
										return MakeConst(C.R, 6);
									return MakeVectorConstantPin(C, 4, 6);
								}
								if (Ast.Op == TEXT("ScalarParam") && !Ast.ParamName.IsEmpty())
								{
									const FString PKey = TEXT("AST_S|") + Ast.ParamName;
									if (FExprPin* CachedP = ParamCache.Find(PKey)) return *CachedP;
									UMaterialExpressionScalarParameter* P = Spawn<UMaterialExpressionScalarParameter>(6);
									if (P) { P->ParameterName = FName(*Ast.ParamName); P->DefaultValue = Ast.ConstValue.R; }
									FExprPin OutP = { P, TEXT(""), 1, 6, false, false };
									ParamCache.Add(PKey, OutP);
									return OutP;
								}
								if (Ast.Op == TEXT("VectorParam") && !Ast.ParamName.IsEmpty())
								{
									const FString PKey = TEXT("AST_V|") + Ast.ParamName;
									if (FExprPin* CachedP = ParamCache.Find(PKey)) return *CachedP;
									UMaterialExpressionVectorParameter* P = Spawn<UMaterialExpressionVectorParameter>(6);
									if (P) { P->ParameterName = FName(*Ast.ParamName); P->DefaultValue = Ast.ConstValue; }
									FExprPin OutP = CombinePins({ P, TEXT("RGB"), 3, 6, false }, { P, TEXT("A"), 1, 6, false });
									ParamCache.Add(PKey, OutP);
									return OutP;
								}
								if (Ast.Op == TEXT("Swizzle") && Ast.Args.Num() >= 1 && Ast.SwizzleCount > 0)
								{
									FExprPin Child = Self(Self, Ast.Args[0]);
									if (!Child.IsValid()) return Child;
									static const TCHAR IdxToSwiz[] = { TEXT('x'), TEXT('y'), TEXT('z'), TEXT('w') };
									FExprPin Acc;
									for (int32 si = 0; si < Ast.SwizzleCount; ++si)
									{
										const int32 Idx = FMath::Clamp(Ast.SwizzleIndices[si], 0, 3);
										FExprPin Lane = (Child.NumChannels == 1 && Idx == 0) ? Child : ApplyMask(Child, FString::Chr(IdxToSwiz[Idx]), true);
										Acc = (si == 0) ? Lane : CombinePins(Acc, Lane);
									}
									return Acc;
								}
								if (Ast.Op == TEXT("Append") && Ast.Args.Num() >= 2)
								{
									FExprPin A = Self(Self, Ast.Args[0]);
									FExprPin B = Self(Self, Ast.Args[1]);
									if (A.IsValid() && B.IsValid())
									{
										if (A.NumChannels > Ast.AppendComponentsA && Ast.AppendComponentsA >= 1 && Ast.AppendComponentsA <= 3)
										{
											static const TCHAR* Masks[] = { TEXT("x"), TEXT("xy"), TEXT("xyz") };
											A = ApplyMask(A, Masks[Ast.AppendComponentsA - 1], true);
										}
										return CombinePins(A, B);
									}
									return A.IsValid() ? A : B;
								}
								if ((Ast.Op == TEXT("Add") || Ast.Op == TEXT("Sub") || Ast.Op == TEXT("Mul") ||
									 Ast.Op == TEXT("Div") || Ast.Op == TEXT("Max") || Ast.Op == TEXT("Min") ||
									 Ast.Op == TEXT("Dot") || Ast.Op == TEXT("Pow")) && Ast.Args.Num() >= 2)
								{
									FExprPin A = Self(Self, Ast.Args[0]);
									FExprPin B = Self(Self, Ast.Args[1]);
									if (!A.IsValid() || !B.IsValid()) return A.IsValid() ? A : B;
									const int32 D = FMath::Max(0, FMath::Min(A.Depth, B.Depth) - 1);
									if (Ast.Op == TEXT("Dot"))
									{
										UMaterialExpressionDotProduct* Node = Spawn<UMaterialExpressionDotProduct>(D);
										ConnectSmart(A.Expr, A.OutputPin, Node, TEXT("A"));
										ConnectSmart(B.Expr, B.OutputPin, Node, TEXT("B"));
										return { Node, TEXT(""), 1, D, false };
									}
									MatchBinaryChannels(A, B);
									UMaterialExpression* Node = nullptr;
									if (Ast.Op == TEXT("Add"))
									{
										UMaterialExpressionAdd* N = Spawn<UMaterialExpressionAdd>(D);
										ConnectSmart(A.Expr, A.OutputPin, N, TEXT("A"));
										ConnectSmart(B.Expr, B.OutputPin, N, TEXT("B"));
										Node = N;
									}
									else if (Ast.Op == TEXT("Sub"))
									{
										UMaterialExpressionSubtract* N = Spawn<UMaterialExpressionSubtract>(D);
										ConnectSmart(A.Expr, A.OutputPin, N, TEXT("A"));
										ConnectSmart(B.Expr, B.OutputPin, N, TEXT("B"));
										Node = N;
									}
									else if (Ast.Op == TEXT("Mul"))
									{
										UMaterialExpressionMultiply* N = Spawn<UMaterialExpressionMultiply>(D);
										ConnectSmart(A.Expr, A.OutputPin, N, TEXT("A"));
										ConnectSmart(B.Expr, B.OutputPin, N, TEXT("B"));
										Node = N;
									}
									else if (Ast.Op == TEXT("Div"))
									{
										UMaterialExpressionDivide* N = Spawn<UMaterialExpressionDivide>(D);
										ConnectSmart(A.Expr, A.OutputPin, N, TEXT("A"));
										ConnectSmart(B.Expr, B.OutputPin, N, TEXT("B"));
										Node = N;
									}
									else if (Ast.Op == TEXT("Max"))
									{
										UMaterialExpressionMax* N = Spawn<UMaterialExpressionMax>(D);
										ConnectSmart(A.Expr, A.OutputPin, N, TEXT("A"));
										ConnectSmart(B.Expr, B.OutputPin, N, TEXT("B"));
										Node = N;
									}
									else if (Ast.Op == TEXT("Min"))
									{
										UMaterialExpressionMin* N = Spawn<UMaterialExpressionMin>(D);
										ConnectSmart(A.Expr, A.OutputPin, N, TEXT("A"));
										ConnectSmart(B.Expr, B.OutputPin, N, TEXT("B"));
										Node = N;
									}
									else
									{
										UMaterialExpressionPower* N = Spawn<UMaterialExpressionPower>(D);
										ConnectSmart(A.Expr, A.OutputPin, N, TEXT("Base"));
										ConnectSmart(B.Expr, B.OutputPin, N, TEXT("Exp"));
										Node = N;
									}
									return { Node, TEXT(""), FMath::Max(A.NumChannels, B.NumChannels), D, false };
								}
								if (Ast.Op == TEXT("Clamp") && Ast.Args.Num() >= 3)
								{
									FExprPin V = Self(Self, Ast.Args[0]);
									FExprPin Mn = Self(Self, Ast.Args[1]);
									FExprPin Mx = Self(Self, Ast.Args[2]);
									if (!V.IsValid()) return V;
									const int32 D = FMath::Max(0, V.Depth - 1);
									UMaterialExpressionClamp* Cl = Spawn<UMaterialExpressionClamp>(D);
									ConnectSmart(V.Expr, V.OutputPin, Cl, TEXT("Input"));
									if (Mn.IsValid()) ConnectSmart(Mn.Expr, Mn.OutputPin, Cl, TEXT("Min"));
									if (Mx.IsValid()) ConnectSmart(Mx.Expr, Mx.OutputPin, Cl, TEXT("Max"));
									return { Cl, TEXT(""), V.NumChannels, D, false };
								}
								if (Ast.Args.Num() >= 1)
								{
									FExprPin A = Self(Self, Ast.Args[0]);
									if (!A.IsValid()) return A;
									const int32 D = FMath::Max(0, A.Depth - 1);
									if (Ast.Op == TEXT("Neg"))
									{
										UMaterialExpressionMultiply* N = Spawn<UMaterialExpressionMultiply>(D);
										if (N) N->ConstB = -1.0f;
										ConnectSmart(A.Expr, A.OutputPin, N, TEXT("A"));
										return { N, TEXT(""), A.NumChannels, D, false };
									}
									if (Ast.Op == TEXT("Sin") || Ast.Op == TEXT("Cos"))
									{
										if (Ast.Op == TEXT("Sin"))
										{
											UMaterialExpressionSine* N = Spawn<UMaterialExpressionSine>(D);
											if (N) N->Period = UE_TWO_PI;
											ConnectSmart(A.Expr, A.OutputPin, N, TEXT(""));
											return { N, TEXT(""), A.NumChannels, D, false };
										}
										UMaterialExpressionCosine* N = Spawn<UMaterialExpressionCosine>(D);
										if (N) N->Period = UE_TWO_PI;
										ConnectSmart(A.Expr, A.OutputPin, N, TEXT(""));
										return { N, TEXT(""), A.NumChannels, D, false };
									}
									UMaterialExpression* Node = nullptr;
									if (Ast.Op == TEXT("Saturate")) Node = Spawn<UMaterialExpressionSaturate>(D);
									else if (Ast.Op == TEXT("Abs")) Node = Spawn<UMaterialExpressionAbs>(D);
									else if (Ast.Op == TEXT("Ceil")) Node = Spawn<UMaterialExpressionCeil>(D);
									else if (Ast.Op == TEXT("Floor")) Node = Spawn<UMaterialExpressionFloor>(D);
									else if (Ast.Op == TEXT("Frac") || Ast.Op == TEXT("Fractional")) Node = Spawn<UMaterialExpressionFrac>(D);
									else if (Ast.Op == TEXT("Round")) Node = Spawn<UMaterialExpressionRound>(D);
									else if (Ast.Op == TEXT("Sqrt") || Ast.Op == TEXT("SquareRoot")) Node = Spawn<UMaterialExpressionSquareRoot>(D);
									else if (Ast.Op == TEXT("Log2")) Node = Spawn<UMaterialExpressionLogarithm2>(D);
									if (Node)
									{
										ConnectSmart(A.Expr, A.OutputPin, Node, TEXT(""));
										return { Node, TEXT(""), A.NumChannels, D, false };
									}
								}
								return MakeVectorConstantPin(Ast.ConstValue, 4, 6);
							};
							auto BuildPreshaderNode = [&](const FPreshaderAstNode& Ast) -> FExprPin
							{
								return BuildPreshaderNodeImpl(BuildPreshaderNodeImpl, Ast);
							};

							auto ResolvePreshaderScalarLane = [&](int32 InSlot, int32 CompOff) -> FExprPin
							{
								const int32 Key = InSlot * 4 + FMath::Clamp(CompOff, 0, 3);
								if (FExprPin* CachedAst = PreshaderScalarExprCache.Find(Key)) return *CachedAst;
								if (const FPreshaderSlotAst* SlotAst = PreshaderScalarLanes.Find(Key))
								{
									FExprPin Pin;
									if (!SlotAst->Root.bHasDynamicParam)
									{
										if (SlotAst->Root.ParamName.Equals(TEXT("SelectionColor"), ESearchCase::IgnoreCase) ||
											SlotAst->Root.ParamName.Equals(TEXT("SelectionColor.a"), ESearchCase::IgnoreCase))
											Pin = { MakeConst(0.0f, 6).Expr, TEXT(""), 1, 6, false, true };
										else
											Pin = MakeConst(SlotAst->EvaluatedValue.R, 6);
									}
									else
									{
										Pin = BuildPreshaderNode(SlotAst->Root);
									}
									if (Pin.IsValid() && !Pin.bIsSelectionColor && Pin.NumChannels > 1)
										Pin = ApplyMask(Pin, TEXT("x"), true);
									PreshaderScalarExprCache.Add(Key, Pin);
									return Pin;
								}
								if (const FPreshaderSlotAst* VecAst = PreshaderVectorSlots.Find(InSlot))
								{
									FExprPin VPin;
									if (FExprPin* CachedV = PreshaderVectorExprCache.Find(InSlot)) VPin = *CachedV;
									else
									{
										if (!VecAst->Root.bHasDynamicParam)
										{
											if (VecAst->Root.ParamName.Equals(TEXT("SelectionColor"), ESearchCase::IgnoreCase))
												VPin = { MakeConst(0.0f, 6).Expr, TEXT(""), 4, 6, false, true };
											else
												VPin = MakeVectorConstantPin(VecAst->EvaluatedValue, 4, 6);
										}
										else if (VecAst->Root.Op == TEXT("VectorParam") && !VecAst->Root.ParamName.IsEmpty())
										{
											const FString PKey = TEXT("AST_V_RAW|") + VecAst->Root.ParamName;
											if (FExprPin* C = ParamCache.Find(PKey)) VPin = *C;
											else
											{
												UMaterialExpressionVectorParameter* P = Spawn<UMaterialExpressionVectorParameter>(6);
												if (P) { P->ParameterName = FName(*VecAst->Root.ParamName); P->DefaultValue = VecAst->Root.ConstValue; }
												VPin = { P, TEXT("RGB"), 3, 6, false, false };
												ParamCache.Add(PKey, VPin);
											}
										}
										else
										{
											VPin = BuildPreshaderNode(VecAst->Root);
										}
										PreshaderVectorExprCache.Add(InSlot, VPin);
									}
									static const TCHAR* LaneChars[] = { TEXT("x"), TEXT("y"), TEXT("z"), TEXT("w") };
									FExprPin OutLane;
									if (VPin.bIsSelectionColor || VPin.bIsBoilerplate) OutLane = VPin;
									else if (Cast<UMaterialExpressionVectorParameter>(VPin.Expr) && CompOff == 3) OutLane = { VPin.Expr, TEXT("A"), 1, VPin.Depth, false };
									else OutLane = ApplyMask(VPin, LaneChars[FMath::Clamp(CompOff, 0, 3)], true);
									PreshaderScalarExprCache.Add(Key, OutLane);
									return OutLane;
								}
								return FExprPin();
							};

							auto ResolveMaterialScalarLane = [&](int32 InSlot, int32 CompOff) -> FExprPin
							{
								static const TCHAR CompChars[] = { TEXT('x'), TEXT('y'), TEXT('z'), TEXT('w') };
								const TCHAR CompChar = CompChars[FMath::Clamp(CompOff, 0, 3)];
								const FString LaneKey = FString::Printf(TEXT("MAT|%s|%c"), *Base, CompChar);
								if (FExprPin* CachedLane = ParamCache.Find(LaneKey))
									return *CachedLane;

								FExprPin PreScalar = ResolvePreshaderScalarLane(InSlot, CompOff);
								if (PreScalar.IsValid() || PreScalar.bIsSelectionColor)
								{
									ParamCache.Add(LaneKey, PreScalar);
									return PreScalar;
								}

								FString ExactName;
								if (const FString* FoundComp = CbSlotParamNames.Find(FString::Printf(TEXT("%d.%c"), InSlot, CompChar)))
									ExactName = *FoundComp;
								else if (const FString* FoundWhole = CbSlotParamNames.Find(FString::Printf(TEXT("%d"), InSlot)))
									ExactName = *FoundWhole;

								if (ExactName.Equals(TEXT("SelectionColor"), ESearchCase::IgnoreCase) ||
									ExactName.Equals(TEXT("SelectionColor.a"), ESearchCase::IgnoreCase))
								{
									FExprPin SelPin = { MakeConst(0.0f, 6).Expr, TEXT(""), 1, 6, false, true };
									ParamCache.Add(LaneKey, SelPin);
									return SelPin;
								}

								FExprPin OutScalar;
								if (EvaluatedCbSlots.IsValidIndex(InSlot))
								{
									const FLinearColor& SlotVal = EvaluatedCbSlots[InSlot];
									const float ExactFloat = (CompOff == 1) ? SlotVal.G : (CompOff == 2) ? SlotVal.B : (CompOff == 3) ? SlotVal.A : SlotVal.R;
									FString MatchedName = ExactName;
									if (MatchedName.IsEmpty())
									{
										for (const auto& SP : ScalarParams)
										{
											if (!SP.Key.StartsWith(TEXT("SelectionColor"), ESearchCase::IgnoreCase) &&
												FMath::IsNearlyEqual(SP.Value, ExactFloat, 0.001f))
											{
												MatchedName = SP.Key;
												break;
											}
										}
									}
									if (MatchedName.IsEmpty())
										MatchedName = FString::Printf(TEXT("Param_%d_%d"), InSlot, CompOff);
									UMaterialExpressionScalarParameter* Param = Spawn<UMaterialExpressionScalarParameter>(6);
									if (Param) { Param->ParameterName = FName(*MatchedName); Param->DefaultValue = ExactFloat; }
									OutScalar = { Param, TEXT(""), 1, 6, false, false };
								}
								else if (!ExactName.IsEmpty())
								{
									float DefaultVal = 0.0f;
									for (const auto& SP : ScalarParams)
									{
										if (SP.Key.Equals(ExactName, ESearchCase::IgnoreCase))
										{
											DefaultVal = SP.Value;
											break;
										}
									}
									UMaterialExpressionScalarParameter* Param = Spawn<UMaterialExpressionScalarParameter>(6);
									if (Param) { Param->ParameterName = FName(*ExactName); Param->DefaultValue = DefaultVal; }
									OutScalar = { Param, TEXT(""), 1, 6, false, false };
								}
								else if (ScalarParams.Num() > 0)
								{
									const int32 ScalarBase = (CbVectorCount > 0) ? FMath::Max(0, InSlot - CbVectorCount) : InSlot;
									const int32 ScalarIdx = FMath::Max(0, ScalarBase * 4 + CompOff) % ScalarParams.Num();
									const auto& SP = ScalarParams[ScalarIdx];
									UMaterialExpressionScalarParameter* Param = Spawn<UMaterialExpressionScalarParameter>(6);
									if (Param) { Param->ParameterName = FName(*SP.Key); Param->DefaultValue = SP.Value; }
									OutScalar = { Param, TEXT(""), 1, 6, false, false };
								}
								else
								{
									OutScalar.bIsBoilerplate = true;
									return OutScalar;
								}
								ParamCache.Add(LaneKey, OutScalar);
								return OutScalar;
							};

							auto ResolveMaterialVectorSlot = [&](int32 InSlot) -> FExprPin
							{
								const FString VecKey = FString::Printf(TEXT("MAT|%s|VEC"), *Base);
								if (FExprPin* CachedVec = ParamCache.Find(VecKey))
									return *CachedVec;

								if (const FPreshaderSlotAst* VecAst = PreshaderVectorSlots.Find(InSlot))
								{
									FExprPin PreVec;
									if (FExprPin* CachedPre = PreshaderVectorExprCache.Find(InSlot))
									{
										PreVec = *CachedPre;
									}
									else
									{
										if (!VecAst->Root.bHasDynamicParam)
										{
											if (VecAst->Root.ParamName.Equals(TEXT("SelectionColor"), ESearchCase::IgnoreCase))
												PreVec = { MakeConst(0.0f, 6).Expr, TEXT(""), 4, 6, false, true };
											else
												PreVec = MakeVectorConstantPin(VecAst->EvaluatedValue, 4, 6);
										}
										else if (VecAst->Root.Op == TEXT("VectorParam") && !VecAst->Root.ParamName.IsEmpty())
										{
											const FString PKey = TEXT("AST_V_RAW|") + VecAst->Root.ParamName;
											if (FExprPin* C = ParamCache.Find(PKey)) PreVec = *C;
											else
											{
												UMaterialExpressionVectorParameter* P = Spawn<UMaterialExpressionVectorParameter>(6);
												if (P) { P->ParameterName = FName(*VecAst->Root.ParamName); P->DefaultValue = VecAst->Root.ConstValue; }
												PreVec = { P, TEXT("RGB"), 3, 6, false, false };
												ParamCache.Add(PKey, PreVec);
											}
										}
										else
										{
											PreVec = BuildPreshaderNode(VecAst->Root);
										}
										PreshaderVectorExprCache.Add(InSlot, PreVec);
									}
									if (PreVec.IsValid() || PreVec.bIsSelectionColor)
									{
										ParamCache.Add(VecKey, PreVec);
										return PreVec;
									}
								}

								FString ExactName;
								if (const FString* FoundWhole = CbSlotParamNames.Find(FString::Printf(TEXT("%d"), InSlot)))
									ExactName = *FoundWhole;

								if (ExactName.Equals(TEXT("SelectionColor"), ESearchCase::IgnoreCase))
								{
									FExprPin SelPin = { MakeConst(0.0f, 6).Expr, TEXT(""), 3, 6, false, true };
									ParamCache.Add(VecKey, SelPin);
									return SelPin;
								}

								FExprPin OutVec;
								if (EvaluatedCbSlots.IsValidIndex(InSlot))
								{
									const FLinearColor& SlotVal = EvaluatedCbSlots[InSlot];
									FString MatchedName = ExactName;
									if (MatchedName.IsEmpty())
									{
										for (const auto& VP : VectorParams)
										{
											if (!VP.Key.Equals(TEXT("SelectionColor"), ESearchCase::IgnoreCase) &&
												FMath::IsNearlyEqual(VP.Value.R, SlotVal.R, 0.01f) &&
												FMath::IsNearlyEqual(VP.Value.G, SlotVal.G, 0.01f) &&
												FMath::IsNearlyEqual(VP.Value.B, SlotVal.B, 0.01f))
											{
												MatchedName = VP.Key;
												break;
											}
										}
									}
									if (MatchedName.IsEmpty())
										MatchedName = FString::Printf(TEXT("Color_%d"), InSlot);
									UMaterialExpressionVectorParameter* Param = Spawn<UMaterialExpressionVectorParameter>(6);
									if (Param) { Param->ParameterName = FName(*MatchedName); Param->DefaultValue = SlotVal; }
									OutVec = { Param, TEXT("RGB"), 3, 6, false, false };
								}
								else if (!ExactName.IsEmpty())
								{
									FLinearColor DefaultVal = FLinearColor::White;
									for (const auto& VP : VectorParams)
									{
										if (VP.Key.Equals(ExactName, ESearchCase::IgnoreCase))
										{
											DefaultVal = VP.Value;
											break;
										}
									}
									UMaterialExpressionVectorParameter* Param = Spawn<UMaterialExpressionVectorParameter>(6);
									if (Param) { Param->ParameterName = FName(*ExactName); Param->DefaultValue = DefaultVal; }
									OutVec = { Param, TEXT("RGB"), 3, 6, false, false };
								}
								else
								{
									TArray<TPair<FString, FLinearColor>> NonSelVectors;
									for (const auto& VP : VectorParams)
									{
										if (!VP.Key.Equals(TEXT("SelectionColor"), ESearchCase::IgnoreCase))
											NonSelVectors.Add(VP);
									}
									if (NonSelVectors.Num() > 0)
									{
										const auto& VP = NonSelVectors[InSlot % NonSelVectors.Num()];
										UMaterialExpressionVectorParameter* Param = Spawn<UMaterialExpressionVectorParameter>(6);
										if (Param) { Param->ParameterName = FName(*VP.Key); Param->DefaultValue = VP.Value; }
										OutVec = { Param, TEXT("RGB"), 3, 6, false, false };
									}
									else
									{
										OutVec.bIsBoilerplate = true;
										return OutVec;
									}
								}
								ParamCache.Add(VecKey, OutVec);
								return OutVec;
							};

							if (bIsPackedScalarSlot)
							{
								FExprPin Acc = ResolveMaterialScalarLane(SlotIdx, SwizzleCharToIndex(Eff[0]));
								for (int32 k = 1; k < Eff.Len(); ++k)
								{
									FExprPin NextLane = ResolveMaterialScalarLane(SlotIdx, SwizzleCharToIndex(Eff[k]));
									const bool bAnySel = Acc.bIsSelectionColor || NextLane.bIsSelectionColor;
									Acc = CombinePins(Acc, NextLane);
									Acc.bIsSelectionColor = bAnySel;
								}
								Result = Acc;
							}
							else if (Eff.Len() == 1)
							{
								const FString* ExplicitComp = CbSlotParamNames.Find(FString::Printf(TEXT("%d.%c"), SlotIdx, Eff[0]));
								const FString* WholeSlotName = CbSlotParamNames.Find(FString::Printf(TEXT("%d"), SlotIdx));
								const bool bDistinctCompParam = ExplicitComp && (
									ExplicitComp->Equals(TEXT("SelectionColor.a"), ESearchCase::IgnoreCase) ||
									!WholeSlotName || !ExplicitComp->Equals(*WholeSlotName, ESearchCase::IgnoreCase));
								if (bDistinctCompParam)
								{
									Result = ResolveMaterialScalarLane(SlotIdx, SwizzleCharToIndex(Eff[0]));
								}
								else
								{
									FExprPin VecPin = ResolveMaterialVectorSlot(SlotIdx);
									if (VecPin.bIsSelectionColor || VecPin.bIsBoilerplate)
									{
										Result = VecPin;
									}
									else if (Eff[0] == TEXT('w'))
									{
										Result = { VecPin.Expr, TEXT("A"), 1, VecPin.Depth, false, false };
									}
									else
									{
										Result = ApplyMask(VecPin, Eff, true);
									}
								}
							}
							else
							{
								FExprPin VecPin = ResolveMaterialVectorSlot(SlotIdx);
								if (VecPin.bIsSelectionColor || VecPin.bIsBoilerplate)
								{
									Result = VecPin;
								}
								else if (Eff.Equals(TEXT("xyz")))
								{
									Result = VecPin;
								}
								else if (Eff.Equals(TEXT("xyzw")))
								{
									if (Cast<UMaterialExpressionVectorParameter>(VecPin.Expr))
										Result = CombinePins(VecPin, { VecPin.Expr, TEXT("A"), 1, VecPin.Depth, false, false });
									else
										Result = VecPin;
								}
								else
								{
									Result = ApplyMask(VecPin, Eff, true);
								}
							}

							if (Result.bIsBoilerplate)
								return Result;
							ParamCache.Add(CacheKey, Result);
						}
					}
				}
				else
				{
					ResolveReg(Base, Swizzle, Result);
				}
			}

			if (bAbs && Result.IsValid())
			{
				const int32 D = FMath::Max(0, Result.Depth - 1);
				UMaterialExpressionAbs* AbsNode = Spawn<UMaterialExpressionAbs>(D);
				ConnectSmart(Result.Expr, Result.OutputPin, AbsNode, TEXT(""));
				Result = { AbsNode, TEXT(""), Result.NumChannels, D, false, Result.bIsSelectionColor };
			}
			if (bNegate && Result.IsValid())
			{
				const int32 D = FMath::Max(0, Result.Depth - 1);
				UMaterialExpressionMultiply* NegNode = Spawn<UMaterialExpressionMultiply>(D);
				if (NegNode) NegNode->ConstB = -1.0f;
				ConnectSmart(Result.Expr, Result.OutputPin, NegNode, TEXT("A"));
				Result = { NegNode, TEXT(""), Result.NumChannels, D, false, Result.bIsSelectionColor };
			}
			return Result;
		}

		FExprPin EmitCompareIf(const FCompareCond& Cmp, FExprPin TrueVal, FExprPin FalseVal)
		{
			if (!Cmp.A.IsValid() || !Cmp.B.IsValid() || !TrueVal.IsValid() || !FalseVal.IsValid())
				return FExprPin();

			// 1. Identical branches -> no If node needed
			if (TrueVal.Expr == FalseVal.Expr && TrueVal.OutputPin == FalseVal.OutputPin)
			{
				return TrueVal;
			}

			// 2. Constant-fold when both comparison operands are scalar constants
			if (const UMaterialExpressionConstant* CA = Cast<UMaterialExpressionConstant>(Cmp.A.Expr))
			{
				if (const UMaterialExpressionConstant* CB = Cast<UMaterialExpressionConstant>(Cmp.B.Expr))
				{
					bool bRes = false;
					switch (Cmp.Op)
					{
						case ECompareOp::Ge: bRes = (CA->R >= CB->R); break;
						case ECompareOp::Lt: bRes = (CA->R <  CB->R); break;
						case ECompareOp::Eq: bRes = FMath::IsNearlyEqual(CA->R, CB->R); break;
						case ECompareOp::Ne: bRes = !FMath::IsNearlyEqual(CA->R, CB->R); break;
					}
					return bRes ? TrueVal : FalseVal;
				}
			}

			FExprPin CmpA = (Cmp.A.NumChannels > 1) ? ApplyMask(Cmp.A, TEXT("x"), true) : Cmp.A;
			FExprPin CmpB = (Cmp.B.NumChannels > 1) ? ApplyMask(Cmp.B, TEXT("x"), true) : Cmp.B;

			auto SameExpr = [](const FExprPin& X, const FExprPin& Y) -> bool
			{
				return X.Expr == Y.Expr && X.OutputPin == Y.OutputPin;
			};

			// 3. Collapse branchless Max / Min patterns (DXBC ge/lt + movc) into native Max / Min nodes
			if (Cmp.Op == ECompareOp::Ge || Cmp.Op == ECompareOp::Lt)
			{
				const bool bIsMax = (Cmp.Op == ECompareOp::Ge && SameExpr(TrueVal, CmpA) && SameExpr(FalseVal, CmpB)) ||
				                    (Cmp.Op == ECompareOp::Lt && SameExpr(TrueVal, CmpB) && SameExpr(FalseVal, CmpA));
				const bool bIsMin = (Cmp.Op == ECompareOp::Lt && SameExpr(TrueVal, CmpA) && SameExpr(FalseVal, CmpB)) ||
				                    (Cmp.Op == ECompareOp::Ge && SameExpr(TrueVal, CmpB) && SameExpr(FalseVal, CmpA));
				if (bIsMax)
				{
					const int32 D = FMath::Max(0, FMath::Min(CmpA.Depth, CmpB.Depth) - 1);
					UMaterialExpressionMax* MaxNode = Spawn<UMaterialExpressionMax>(D);
					ConnectSmart(CmpA.Expr, CmpA.OutputPin, MaxNode, TEXT("A"));
					ConnectSmart(CmpB.Expr, CmpB.OutputPin, MaxNode, TEXT("B"));
					return { MaxNode, TEXT(""), FMath::Max(CmpA.NumChannels, CmpB.NumChannels), D, false };
				}
				if (bIsMin)
				{
					const int32 D = FMath::Max(0, FMath::Min(CmpA.Depth, CmpB.Depth) - 1);
					UMaterialExpressionMin* MinNode = Spawn<UMaterialExpressionMin>(D);
					ConnectSmart(CmpA.Expr, CmpA.OutputPin, MinNode, TEXT("A"));
					ConnectSmart(CmpB.Expr, CmpB.OutputPin, MinNode, TEXT("B"));
					return { MinNode, TEXT(""), FMath::Max(CmpA.NumChannels, CmpB.NumChannels), D, false };
				}
			}

			auto IsZeroConstant = [](const UMaterialExpression* E) -> bool
			{
				if (const UMaterialExpressionConstant* C1 = Cast<UMaterialExpressionConstant>(E))
					return FMath::IsNearlyZero(C1->R);
				if (const UMaterialExpressionConstant2Vector* C2 = Cast<UMaterialExpressionConstant2Vector>(E))
					return FMath::IsNearlyZero(C2->R) && FMath::IsNearlyZero(C2->G);
				if (const UMaterialExpressionConstant3Vector* C3 = Cast<UMaterialExpressionConstant3Vector>(E))
					return FMath::IsNearlyZero(C3->Constant.R) && FMath::IsNearlyZero(C3->Constant.G) && FMath::IsNearlyZero(C3->Constant.B);
				if (const UMaterialExpressionConstant4Vector* C4 = Cast<UMaterialExpressionConstant4Vector>(E))
					return FMath::IsNearlyZero(C4->Constant.R) && FMath::IsNearlyZero(C4->Constant.G) && FMath::IsNearlyZero(C4->Constant.B) && FMath::IsNearlyZero(C4->Constant.A);
				return false;
			};

			auto TryGetScalarConstant = [](const UMaterialExpression* E, float& OutVal) -> bool
			{
				if (const UMaterialExpressionConstant* C1 = Cast<UMaterialExpressionConstant>(E))
				{
					OutVal = C1->R;
					return true;
				}
				if (const UMaterialExpressionComponentMask* Mask = Cast<UMaterialExpressionComponentMask>(E))
				{
					if (const UMaterialExpressionConstant2Vector* C2 = Cast<UMaterialExpressionConstant2Vector>(Mask->Input.Expression))
					{
						OutVal = Mask->G && !Mask->R ? C2->G : C2->R;
						return true;
					}
					if (const UMaterialExpressionConstant3Vector* C3 = Cast<UMaterialExpressionConstant3Vector>(Mask->Input.Expression))
					{
						OutVal = Mask->B ? C3->Constant.B : (Mask->G ? C3->Constant.G : C3->Constant.R);
						return true;
					}
					if (const UMaterialExpressionConstant4Vector* C4 = Cast<UMaterialExpressionConstant4Vector>(Mask->Input.Expression))
					{
						OutVal = Mask->A ? C4->Constant.A : (Mask->B ? C4->Constant.B : (Mask->G ? C4->Constant.G : C4->Constant.R));
						return true;
					}
				}
				return false;
			};

			// 3b. Collapse UE's 2-movc If pattern (`lt 0.00001, |A-B|` wrapping an inner UMaterialExpressionIf)
			//     back into a single 1:1 UMaterialExpressionIf by wiring AEqualsB on the inner If node!
			if (Cmp.Op == ECompareOp::Lt)
			{
				float EpsVal = 0.0f;
				if (TryGetScalarConstant(CmpA.Expr, EpsVal) && FMath::IsNearlyEqual(EpsVal, 0.00001f, 0.0001f))
				{
					if (UMaterialExpressionIf* InnerIf = Cast<UMaterialExpressionIf>(TrueVal.Expr))
					{
						MatchBinaryChannels(TrueVal, FalseVal);
						InnerIf->EqualsThreshold = EpsVal;
						if (!UMaterialEditingLibrary::ConnectMaterialExpressions(FalseVal.Expr, FalseVal.OutputPin, InnerIf, TEXT("A == B")))
						{
							UMaterialEditingLibrary::ConnectMaterialExpressions(FalseVal.Expr, TEXT(""), InnerIf, TEXT("A == B"));
						}
						return TrueVal;
					}
				}
			}

			// 4. Eliminate DXBC SafePow (ge(0, x) ? 0 : pow/exp), SignedFrac (ge(x, -x) ? frac(|x|) : -frac(|x|)),
			//    and LinearToSRGB (ge(x, 0.003131) ? srgb : linear*12.92) If-node bloat
			if (Cmp.Op == ECompareOp::Ge)
			{
				// SafePow: if (0 >= x) ? 0 : FalseVal -> FalseVal (UE Power handles x<=0 safely)
				if (const UMaterialExpressionConstant* CA = Cast<UMaterialExpressionConstant>(CmpA.Expr))
				{
					if (FMath::IsNearlyZero(CA->R) && IsZeroConstant(TrueVal.Expr))
					{
						return FalseVal;
					}
				}
				// SignedFrac: if (x >= -x) ? frc(|x|) : -frc(|x|) -> frc(x)
				if (Cast<UMaterialExpressionFrac>(TrueVal.Expr))
				{
					if (const UMaterialExpressionMultiply* NegF = Cast<UMaterialExpressionMultiply>(FalseVal.Expr))
					{
						if (NegF->A.Expression == TrueVal.Expr && !NegF->B.Expression && FMath::IsNearlyEqual(NegF->ConstB, -1.0f, 0.01f))
						{
							return TrueVal;
						}
					}
				}
				// LinearToSRGB threshold (0.003131) in Slate/PostProcess epilogue -> pass through linear value
				if (const UMaterialExpressionConstant* CB = Cast<UMaterialExpressionConstant>(CmpB.Expr))
				{
					if (FMath::IsNearlyEqual(CB->R, 0.003131f, 0.0005f))
					{
						return CmpA;
					}
				}
			}

			MatchBinaryChannels(TrueVal, FalseVal);
			const int32 D = FMath::Max(0, FMath::Min3(CmpA.Depth, TrueVal.Depth, FalseVal.Depth) - 1);
			UMaterialExpressionIf* IfNode = Spawn<UMaterialExpressionIf>(D);
			auto ConnectIfPin = [&](const FExprPin& Src, const TCHAR* PinA, const TCHAR* PinB, FExpressionInput* DirectInput)
			{
				if (!Src.IsValid() || !IfNode) return;
				if (UMaterialEditingLibrary::ConnectMaterialExpressions(Src.Expr, Src.OutputPin, IfNode, PinA)) return;
				if (!Src.OutputPin.IsEmpty() && UMaterialEditingLibrary::ConnectMaterialExpressions(Src.Expr, TEXT(""), IfNode, PinA)) return;
				if (UMaterialEditingLibrary::ConnectMaterialExpressions(Src.Expr, Src.OutputPin, IfNode, PinB)) return;
				if (!Src.OutputPin.IsEmpty() && UMaterialEditingLibrary::ConnectMaterialExpressions(Src.Expr, TEXT(""), IfNode, PinB)) return;
#if !defined(UEXPLORER_HEADLESS)
				if (DirectInput && !DirectInput->Expression)
				{
					int32 OutIdx = 0;
					if (!Src.OutputPin.IsEmpty())
					{
						const TArray<FExpressionOutput>& Outs = Src.Expr->GetOutputs();
						for (int32 oi = 0; oi < Outs.Num(); ++oi)
						{
							if (Outs[oi].OutputName.ToString().Equals(Src.OutputPin, ESearchCase::IgnoreCase))
							{
								OutIdx = oi;
								break;
							}
						}
					}
					DirectInput->Connect(OutIdx, Src.Expr);
				}
#endif
			};
			ConnectIfPin(CmpA, TEXT("A"), TEXT("A"), IfNode ? &IfNode->A : nullptr);
			ConnectIfPin(CmpB, TEXT("B"), TEXT("B"), IfNode ? &IfNode->B : nullptr);
			if (Cmp.Op == ECompareOp::Ge)
			{
				ConnectIfPin(TrueVal, TEXT("A > B"), TEXT("AGreaterThanB"), IfNode ? &IfNode->AGreaterThanB : nullptr);
				ConnectIfPin(TrueVal, TEXT("A == B"), TEXT("AEqualsB"), IfNode ? &IfNode->AEqualsB : nullptr);
				ConnectIfPin(FalseVal, TEXT("A < B"), TEXT("ALessThanB"), IfNode ? &IfNode->ALessThanB : nullptr);
			}
			else if (Cmp.Op == ECompareOp::Lt)
			{
				ConnectIfPin(FalseVal, TEXT("A > B"), TEXT("AGreaterThanB"), IfNode ? &IfNode->AGreaterThanB : nullptr);
				ConnectIfPin(FalseVal, TEXT("A == B"), TEXT("AEqualsB"), IfNode ? &IfNode->AEqualsB : nullptr);
				ConnectIfPin(TrueVal, TEXT("A < B"), TEXT("ALessThanB"), IfNode ? &IfNode->ALessThanB : nullptr);
			}
			else if (Cmp.Op == ECompareOp::Eq)
			{
				ConnectIfPin(FalseVal, TEXT("A > B"), TEXT("AGreaterThanB"), IfNode ? &IfNode->AGreaterThanB : nullptr);
				ConnectIfPin(TrueVal, TEXT("A == B"), TEXT("AEqualsB"), IfNode ? &IfNode->AEqualsB : nullptr);
				ConnectIfPin(FalseVal, TEXT("A < B"), TEXT("ALessThanB"), IfNode ? &IfNode->ALessThanB : nullptr);
			}
			else // Ne
			{
				ConnectIfPin(TrueVal, TEXT("A > B"), TEXT("AGreaterThanB"), IfNode ? &IfNode->AGreaterThanB : nullptr);
				ConnectIfPin(FalseVal, TEXT("A == B"), TEXT("AEqualsB"), IfNode ? &IfNode->AEqualsB : nullptr);
				ConnectIfPin(TrueVal, TEXT("A < B"), TEXT("ALessThanB"), IfNode ? &IfNode->ALessThanB : nullptr);
			}
			return { IfNode, TEXT(""), FMath::Max(TrueVal.NumChannels, FalseVal.NumChannels), D, false };
		}

		FExprPin ExtractTexSamplePin(UMaterialExpressionTextureSampleParameter2D* TexNode, const FString& DstMask, const FString& TexSwiz, int32 Depth)
		{
			auto PinForCh = [](TCHAR Ch) -> FString
			{
				const TCHAR N = NormalizeSwizzleChar(Ch);
				return (N == TEXT('y')) ? TEXT("G") : (N == TEXT('z')) ? TEXT("B") : (N == TEXT('w')) ? TEXT("A") : TEXT("R");
			};
			const FString ActiveMask = DstMask.IsEmpty() ? TEXT("xyzw") : DstMask;
			const FString EffectiveTexSwiz = (TexSwiz.Len() >= 4) ? TexSwiz : TEXT("xyzw");
			FString SampledSeq;
			for (int32 k = 0; k < ActiveMask.Len(); ++k)
			{
				const int32 DstLane = SwizzleCharToIndex(ActiveMask[k]);
				const TCHAR SrcCh = EffectiveTexSwiz.IsValidIndex(DstLane) ? EffectiveTexSwiz[DstLane] : TEXT("xyzw")[DstLane];
				SampledSeq.AppendChar(NormalizeSwizzleChar(SrcCh));
			}

			if (SampledSeq.Len() == 1)
			{
				return { TexNode, PinForCh(SampledSeq[0]), 1, Depth, false };
			}
			if (SampledSeq.Equals(TEXT("xyz")))
			{
				return { TexNode, TEXT("RGB"), 3, Depth, false };
			}
			if (SampledSeq.Equals(TEXT("xyzw")))
			{
				return CombinePins({ TexNode, TEXT("RGB"), 3, Depth, false }, { TexNode, TEXT("A"), 1, Depth, false });
			}
			if (SampledSeq.Equals(TEXT("xy")))
			{
				return ApplyMask({ TexNode, TEXT("RGB"), 3, Depth, false }, TEXT("xy"), true);
			}
			FExprPin Acc = { TexNode, PinForCh(SampledSeq[0]), 1, Depth, false };
			for (int32 k = 1; k < SampledSeq.Len(); ++k)
			{
				FExprPin NextLane = { TexNode, PinForCh(SampledSeq[k]), 1, Depth, false };
				Acc = CombinePins(Acc, NextLane);
			}
			return Acc;
		}

		struct FBranchFrame
		{
			bool bInvert = false;
			FCompareCond Cond;
			bool bHasCond = false;
			TMap<FString, FExprPin> PreRegs;
			TMap<FString, FCompareCond> PreCmps;
			FExprPin PreOp, PreOpMask, PreNorm, PreBC, PreWpo;
			TMap<FString, FExprPin> ThenRegs;
			FExprPin ThenOp, ThenOpMask, ThenNorm, ThenBC, ThenWpo;
			bool bHasElse = false;
		};

		static void SplitRegKey(const FString& Key, FString& OutBase, FString& OutMask)
		{
			int32 Dot = INDEX_NONE;
			if (Key.FindChar(TEXT('.'), Dot))
			{
				OutBase = Key.Left(Dot);
				OutMask = Key.Mid(Dot + 1);
			}
			else
			{
				OutBase = Key;
				OutMask = TEXT("");
			}
		}

		static bool TryEvalScalarConstPin(const FExprPin& Pin, float& OutVal)
		{
			if (!Pin.IsValid() || Pin.bIsBoilerplate) return false;
			if (const UMaterialExpressionConstant* C = Cast<UMaterialExpressionConstant>(Pin.Expr))
			{
				OutVal = C->R;
				return true;
			}
			if (const UMaterialExpressionComponentMask* M = Cast<UMaterialExpressionComponentMask>(Pin.Expr))
			{
				if ((M->R + M->G + M->B + M->A) != 1 || !M->Input.Expression) return false;
				const UMaterialExpression* Inner = M->Input.Expression;
				if (const UMaterialExpressionConstant* C1 = Cast<UMaterialExpressionConstant>(Inner))
				{
					OutVal = C1->R;
					return true;
				}
				if (const UMaterialExpressionConstant2Vector* C2 = Cast<UMaterialExpressionConstant2Vector>(Inner))
				{
					OutVal = M->R ? C2->R : C2->G;
					return true;
				}
				if (const UMaterialExpressionConstant3Vector* C3 = Cast<UMaterialExpressionConstant3Vector>(Inner))
				{
					OutVal = M->R ? C3->Constant.R : M->G ? C3->Constant.G : C3->Constant.B;
					return true;
				}
				if (const UMaterialExpressionConstant4Vector* C4 = Cast<UMaterialExpressionConstant4Vector>(Inner))
				{
					OutVal = M->R ? C4->Constant.R : M->G ? C4->Constant.G : M->B ? C4->Constant.B : C4->Constant.A;
					return true;
				}
			}
			return false;
		}

		void PreprocessAsmLines(const TArray<FString>& Lines, bool bIsVs, TArray<FDxbcInstruction>& OutInsts)
		{
			TArray<FString> CleanLines;
			for (FString Line : Lines)
			{
				Line.TrimStartAndEndInline();
				if (Line.IsEmpty() || Line.StartsWith(TEXT("//")) || Line.StartsWith(TEXT("dcl_")) ||
					Line.StartsWith(bIsVs ? TEXT("vs_") : TEXT("ps_")) ||
					(!bIsVs && Line.StartsWith(TEXT("ret"))) ||
					Line.StartsWith(TEXT("[")) || Line.StartsWith(TEXT("status=")) ||
					Line.StartsWith(TEXT("target=")) || Line.StartsWith(TEXT("ue ")) ||
					Line.StartsWith(TEXT("(")))
				{
					continue;
				}
				CleanLines.Add(MoveTemp(Line));
			}

			auto IsBoilerplateIfBlock = [&](int32 StartIdx) -> bool
			{
				const FString& IfLine = CleanLines[StartIdx];
				const FString View140 = ViewCbPrefix + TEXT("[140]");
				const FString View154 = ViewCbPrefix + TEXT("[154]");
				const FString View145 = ViewCbPrefix + TEXT("[145]");
				auto HasVsWindCb = [&](const FString& S) -> bool
				{
					return bIsVs && (S.Contains(ViewCbPrefix + TEXT("[229]")) || S.Contains(ViewCbPrefix + TEXT("[230]")) ||
						S.Contains(ViewCbPrefix + TEXT("[231]")) || S.Contains(ViewCbPrefix + TEXT("[232]")));
				};
				if (IfLine.Contains(View140) || IfLine.Contains(View154) || IfLine.Contains(TEXT("[114].w")) ||
					IfLine.Contains(TEXT("[26].w")) || IfLine.Contains(TEXT("cb2[86]")) || HasVsWindCb(IfLine))
					return true;
				for (int32 back = FMath::Max(0, StartIdx - 4); back < StartIdx; ++back)
				{
					const FString& Prev = CleanLines[back];
					if (Prev.Contains(View140) || Prev.Contains(View154) || Prev.Contains(View145) ||
						Prev.Contains(TEXT("cb1[26].w")) || Prev.Contains(TEXT("cb2[114].w")) ||
						Prev.Contains(TEXT("cb1[34]")) || Prev.Contains(TEXT("cb2[86]")) || HasVsWindCb(Prev))
						return true;
				}
				int32 Depth = 0;
				for (int32 fwd = StartIdx; fwd < CleanLines.Num(); ++fwd)
				{
					const FString& F = CleanLines[fwd];
					if (F.StartsWith(TEXT("if_nz")) || F.StartsWith(TEXT("if_z"))) Depth++;
					else if (F.StartsWith(TEXT("endif"))) { if (--Depth <= 0) break; }
					else if (F.StartsWith(TEXT("store_uav_typed")) || F.Contains(TEXT("sample_l_indexable(texture3d)")) || HasVsWindCb(F))
						return true;
				}
				return false;
			};

			int32 SkipLoopDepth = 0;
			int32 SkipBpIfDepth = 0;
			bool bSkipBpInElse = false;
			bool bSkipBpIsIfZ = false;
			TArray<uint8> IfIsBpStack;

			for (int32 li = 0; li < CleanLines.Num(); ++li)
			{
				const FString& Line = CleanLines[li];
				if (Line.StartsWith(TEXT("loop"))) { SkipLoopDepth++; continue; }
				if (Line.StartsWith(TEXT("endloop"))) { if (SkipLoopDepth > 0) SkipLoopDepth--; continue; }
				if (SkipLoopDepth > 0) continue;

				if (Line.StartsWith(TEXT("if_nz")) || Line.StartsWith(TEXT("if_z")))
				{
					if (SkipBpIfDepth > 0)
					{
						SkipBpIfDepth++;
						IfIsBpStack.Add(1);
						continue;
					}
					if (IsBoilerplateIfBlock(li))
					{
						SkipBpIfDepth = 1;
						bSkipBpInElse = false;
						bSkipBpIsIfZ = Line.StartsWith(TEXT("if_z"));
						IfIsBpStack.Add(1);
						continue;
					}
					IfIsBpStack.Add(0);
				}
				else if (Line.StartsWith(TEXT("else")))
				{
					if (SkipBpIfDepth > 0)
					{
						if (SkipBpIfDepth == 1) bSkipBpInElse = true;
						continue;
					}
				}
				else if (Line.StartsWith(TEXT("endif")))
				{
					bool bWasBp = false;
					if (IfIsBpStack.Num() > 0) { bWasBp = (IfIsBpStack.Last() != 0); IfIsBpStack.Pop(); }
					if (bWasBp || SkipBpIfDepth > 0)
					{
						if (SkipBpIfDepth > 0) SkipBpIfDepth--;
						if (SkipBpIfDepth == 0) { bSkipBpInElse = false; bSkipBpIsIfZ = false; }
						continue;
					}
				}
				if (SkipBpIfDepth > 0 && (!bSkipBpInElse || bSkipBpIsIfZ)) continue;

				FDxbcInstruction Inst;
				if (!ParseInstruction(Line, Inst)) continue;
				OutInsts.Add(MoveTemp(Inst));
			}
		}

		FExprPin MergeBranchPin(const FBranchFrame& Frame, const FExprPin& TPin, const FExprPin& EPin)
		{
			if (TPin.Expr == EPin.Expr && TPin.OutputPin == EPin.OutputPin && TPin.bIsBoilerplate == EPin.bIsBoilerplate)
				return TPin;
			float TConst = 0.0f, EConst = 0.0f;
			if (TryEvalScalarConstPin(TPin, TConst) && TryEvalScalarConstPin(EPin, EConst) &&
				FMath::IsNearlyEqual(TConst, EConst, 1e-5f))
			{
				return MakeConst(TConst, FMath::Max(TPin.Depth, EPin.Depth));
			}
			const FExprPin& TrueVal = Frame.bInvert ? EPin : TPin;
			const FExprPin& FalseVal = Frame.bInvert ? TPin : EPin;
			if (Frame.bHasCond && TrueVal.IsValid() && FalseVal.IsValid())
			{
				FExprPin Merged = EmitCompareIf(Frame.Cond, TrueVal, FalseVal);
				if (Merged.IsValid()) return Merged;
			}
			if (TPin.IsValid() && !TPin.bIsBoilerplate) return TPin;
			if (EPin.IsValid() && !EPin.bIsBoilerplate) return EPin;
			return TPin.IsValid() ? TPin : EPin;
		}

		void PushBranchFrame(const FDxbcInstruction& Inst, TArray<FBranchFrame>& BranchStack, const FExprPin& WpoPin = FExprPin())
		{
			FBranchFrame Frame;
			Frame.bInvert = (Inst.OpCode == TEXT("if_z"));
			if (Inst.Args.Num() >= 1)
			{
				if (const FCompareCond* CmpPtr = CompareConds.Find(Inst.Args[0]))
				{
					Frame.Cond = *CmpPtr;
					Frame.bHasCond = Frame.Cond.A.IsValid() && Frame.Cond.B.IsValid();
				}
				else
				{
					FString CB, CS; SplitRegSwizzle(Inst.Args[0], CB, CS);
					FString Eff = ComputeEffectiveSwizzle(CS, false);
					const FCompareCond* C2 = CompareConds.Find(Eff.IsEmpty() ? CB : (CB + TEXT(".") + Eff.Left(1)));
					if (!C2) C2 = CompareConds.Find(CB);
					if (C2)
					{
						Frame.Cond = *C2;
						Frame.bHasCond = Frame.Cond.A.IsValid() && Frame.Cond.B.IsValid();
					}
					else
					{
						FExprPin CVal = ResolveOperand(Inst.Args[0]);
						if (CVal.IsValid())
						{
							Frame.Cond = { CVal, MakeConst(0.0f, CVal.Depth), ECompareOp::Ne };
							Frame.bHasCond = true;
						}
					}
				}
			}
			Frame.PreRegs = RegValues;
			Frame.PreCmps = CompareConds;
			Frame.PreOp = CapturedOpacityPin;
			Frame.PreOpMask = CapturedOpacityMaskPin;
			Frame.PreNorm = CapturedNormalPin;
			Frame.PreBC = CapturedBaseColorPin;
			Frame.PreWpo = WpoPin;
			BranchStack.Add(MoveTemp(Frame));
		}

		void FlipBranchFrameToElse(TArray<FBranchFrame>& BranchStack, FExprPin& WpoPin)
		{
			if (BranchStack.Num() <= 0) return;
			FBranchFrame& Top = BranchStack.Last();
			Top.ThenRegs = MoveTemp(RegValues);
			Top.ThenOp = CapturedOpacityPin;
			Top.ThenOpMask = CapturedOpacityMaskPin;
			Top.ThenNorm = CapturedNormalPin;
			Top.ThenBC = CapturedBaseColorPin;
			Top.ThenWpo = WpoPin;
			RegValues = Top.PreRegs;
			CompareConds = Top.PreCmps;
			CapturedOpacityPin = Top.PreOp;
			CapturedOpacityMaskPin = Top.PreOpMask;
			CapturedNormalPin = Top.PreNorm;
			CapturedBaseColorPin = Top.PreBC;
			WpoPin = Top.PreWpo;
			Top.bHasElse = true;
		}

		void PopAndMergeBranchFrame(TArray<FBranchFrame>& BranchStack, FExprPin& WpoPin)
		{
			if (BranchStack.Num() <= 0) return;
			FBranchFrame Frame = MoveTemp(BranchStack.Last());
			BranchStack.Pop();
			TMap<FString, FExprPin> ElseRegs = Frame.bHasElse ? MoveTemp(RegValues) : Frame.PreRegs;
			FExprPin ElseOp = Frame.bHasElse ? CapturedOpacityPin : Frame.PreOp;
			FExprPin ElseOpMask = Frame.bHasElse ? CapturedOpacityMaskPin : Frame.PreOpMask;
			FExprPin ElseNorm = Frame.bHasElse ? CapturedNormalPin : Frame.PreNorm;
			FExprPin ElseBC = Frame.bHasElse ? CapturedBaseColorPin : Frame.PreBC;
			FExprPin ElseWpo = Frame.bHasElse ? WpoPin : Frame.PreWpo;
			const TMap<FString, FExprPin>& ThenRegsRef = Frame.bHasElse ? Frame.ThenRegs : RegValues;
			FExprPin ThenOp = Frame.bHasElse ? Frame.ThenOp : CapturedOpacityPin;
			FExprPin ThenOpMask = Frame.bHasElse ? Frame.ThenOpMask : CapturedOpacityMaskPin;
			FExprPin ThenNorm = Frame.bHasElse ? Frame.ThenNorm : CapturedNormalPin;
			FExprPin ThenBC = Frame.bHasElse ? Frame.ThenBC : CapturedBaseColorPin;
			FExprPin ThenWpo = Frame.bHasElse ? Frame.ThenWpo : WpoPin;

			TSet<FString> Bases;
			TMap<FString, TArray<FString>> ThenByBase, ElseByBase;
			for (const auto& KV : ThenRegsRef)
			{
				FString B, M; SplitRegKey(KV.Key, B, M);
				Bases.Add(B); ThenByBase.FindOrAdd(B).Add(KV.Key);
			}
			for (const auto& KV : ElseRegs)
			{
				FString B, M; SplitRegKey(KV.Key, B, M);
				Bases.Add(B); ElseByBase.FindOrAdd(B).Add(KV.Key);
			}

			TMap<FString, FExprPin> MergedRegs;
			for (const FString& B : Bases)
			{
				const TArray<FString>* TKeys = ThenByBase.Find(B);
				const TArray<FString>* EKeys = ElseByBase.Find(B);
				if (TKeys && EKeys && TKeys->Num() == EKeys->Num())
				{
					bool bIdentical = true;
					for (const FString& K : *TKeys)
					{
						const FExprPin* TP = ThenRegsRef.Find(K);
						const FExprPin* EP = ElseRegs.Find(K);
						if (!TP || !EP || TP->Expr != EP->Expr || TP->OutputPin != EP->OutputPin ||
							TP->bIsBoilerplate != EP->bIsBoilerplate)
						{
							bIdentical = false;
							break;
						}
					}
					if (bIdentical)
					{
						for (const FString& K : *TKeys)
						{
							if (const FExprPin* TP = ThenRegsRef.Find(K))
								MergedRegs.Add(K, *TP);
						}
						continue;
					}
				}

				static const TCHAR Lanes[4] = { TEXT('x'), TEXT('y'), TEXT('z'), TEXT('w') };
				for (int32 li = 0; li < 4; ++li)
				{
					FExprPin TV, EV;
					const bool bT = ExtractLaneFromMap(ThenRegsRef, B, Lanes[li], TV, true);
					const bool bE = ExtractLaneFromMap(ElseRegs, B, Lanes[li], EV, true);
					if (!bT && !bE) continue;
					FExprPin M = MergeBranchPin(Frame, TV, EV);
					if (M.IsValid() || M.bIsBoilerplate)
						MergedRegs.Add(FString::Printf(TEXT("%s.%c"), *B, Lanes[li]), M);
				}
			}
			RegValues = MoveTemp(MergedRegs);
			CompareConds = MoveTemp(Frame.PreCmps);
			CapturedOpacityPin = MergeBranchPin(Frame, ThenOp, ElseOp);
			CapturedOpacityMaskPin = MergeBranchPin(Frame, ThenOpMask, ElseOpMask);
			CapturedNormalPin = MergeBranchPin(Frame, ThenNorm, ElseNorm);
			CapturedBaseColorPin = MergeBranchPin(Frame, ThenBC, ElseBC);
			WpoPin = MergeBranchPin(Frame, ThenWpo, ElseWpo);
		}

		bool TryHandleCompareInstruction(const FDxbcInstruction& Inst)
		{
			if ((Inst.OpCode != TEXT("ge") && Inst.OpCode != TEXT("lt") && Inst.OpCode != TEXT("eq") && Inst.OpCode != TEXT("ne") &&
				 Inst.OpCode != TEXT("ilt") && Inst.OpCode != TEXT("ige") && Inst.OpCode != TEXT("ieq") && Inst.OpCode != TEXT("ine") &&
				 Inst.OpCode != TEXT("ult") && Inst.OpCode != TEXT("uge")) || Inst.Args.Num() < 3)
			{
				return false;
			}
			FExprPin A = ResolveOperand(Inst.Args[1]);
			FExprPin B = ResolveOperand(Inst.Args[2]);
			FString CmpBase, CmpMask;
			SplitRegSwizzle(Inst.Args[0], CmpBase, CmpMask);
			if (A.IsValid() && B.IsValid())
			{
				const ECompareOp Op = (Inst.OpCode == TEXT("lt") || Inst.OpCode == TEXT("ilt") || Inst.OpCode == TEXT("ult")) ? ECompareOp::Lt
					: (Inst.OpCode == TEXT("eq") || Inst.OpCode == TEXT("ieq")) ? ECompareOp::Eq
					: (Inst.OpCode == TEXT("ne") || Inst.OpCode == TEXT("ine")) ? ECompareOp::Ne
					: ECompareOp::Ge;
				SetReg(Inst.Args[0], FExprPin());
				FCompareCond Cmp{ A, B, Op };
				CompareConds.Add(Inst.Args[0], Cmp);
				if (CmpMask.Len() > 1)
				{
					for (int32 k = 0; k < CmpMask.Len(); ++k)
					{
						const TCHAR LaneCh = CmpMask[k];
						const TCHAR SrcCh[2] = { TEXT("xyzw")[FMath::Min(k, 3)], 0 };
						FExprPin ALane = (A.NumChannels > 1) ? ApplyMask(A, SrcCh, true) : A;
						FExprPin BLane = (B.NumChannels > 1) ? ApplyMask(B, SrcCh, true) : B;
						CompareConds.Add(FString::Printf(TEXT("%s.%c"), *CmpBase, LaneCh), FCompareCond{ ALane, BLane, Op });
					}
				}
			}
			else
			{
				CompareConds.Remove(Inst.Args[0]);
				CompareConds.Remove(CmpBase);
			}
			return true;
		}

		bool TryHandleStandardMovc(const FDxbcInstruction& Inst, const FString& CondBase, const FString& CondEff, const FString& CondEffKey, FExprPin& OutPin)
		{
			auto FindCmpLane = [&](const FString& Key) -> FCompareCond*
			{
				if (FCompareCond* P = CompareConds.Find(Key)) return P;
				return nullptr;
			};
			FCompareCond* CmpPtr = FindCmpLane(Inst.Args[1]);
			if (!CmpPtr) CmpPtr = FindCmpLane(CondEffKey);
			if (!CmpPtr && CondEff.Len() >= 1)
				CmpPtr = FindCmpLane(FString::Printf(TEXT("%s.%c"), *CondBase, CondEff[0]));
			if (!CmpPtr) CmpPtr = FindCmpLane(CondBase);
			FCompareCond CmpCopy;
			const bool bHasCmp = (CmpPtr != nullptr);
			if (bHasCmp) CmpCopy = *CmpPtr;

			FExprPin TrueVal = ResolveOperand(Inst.Args[2]);
			FExprPin FalseVal = ResolveOperand(Inst.Args[3]);
			if (bHasCmp && TrueVal.IsValid() && FalseVal.IsValid())
			{
				bool bMultiLaneCmp = false;
				if (CurrentDstMask.Len() > 1 && CondEff.Len() >= CurrentDstMask.Len())
				{
					for (int32 li = 1; li < CurrentDstMask.Len(); ++li)
					{
						if (CondEff[li] != CondEff[0]) { bMultiLaneCmp = true; break; }
					}
				}
				if (bMultiLaneCmp)
				{
					FExprPin Acc;
					for (int32 li = 0; li < CurrentDstMask.Len(); ++li)
					{
						FCompareCond* LaneCmp = FindCmpLane(FString::Printf(TEXT("%s.%c"), *CondBase, CondEff[li]));
						if (!LaneCmp) LaneCmp = &CmpCopy;
						const TCHAR LaneCh[2] = { TEXT("xyzw")[FMath::Min(li, 3)], 0 };
						FExprPin TL = (TrueVal.NumChannels > 1) ? ApplyMask(TrueVal, LaneCh, true) : TrueVal;
						FExprPin FL = (FalseVal.NumChannels > 1) ? ApplyMask(FalseVal, LaneCh, true) : FalseVal;
						FExprPin ResL = EmitCompareIf(*LaneCmp, TL, FL);
						Acc = (li == 0) ? ResL : CombinePins(Acc, ResL);
					}
					OutPin = Acc;
				}
				else
				{
					OutPin = EmitCompareIf(CmpCopy, TrueVal, FalseVal);
				}
				return true;
			}
			if (IsAllZeroLit(Inst.Args[2]) && FalseVal.IsValid())
			{
				OutPin = FalseVal;
				return true;
			}
			if (TrueVal.IsValid())
			{
				OutPin = TrueVal;
				return true;
			}
			if (FalseVal.IsValid())
			{
				OutPin = FalseVal;
				return true;
			}
			if (TrueVal.bIsBoilerplate || FalseVal.bIsBoilerplate)
			{
				FExprPin Bp; Bp.bIsBoilerplate = true;
				OutPin = Bp;
				return true;
			}
			return false;
		}

		bool TryHandleUnaryOp(const FDxbcInstruction& Inst, FExprPin& OutPin)
		{
			if ((Inst.OpCode != TEXT("sqrt") && Inst.OpCode != TEXT("rsq") && Inst.OpCode != TEXT("rcp") &&
				 Inst.OpCode != TEXT("exp") && Inst.OpCode != TEXT("log") && Inst.OpCode != TEXT("frc") &&
				 Inst.OpCode != TEXT("round_ni") && Inst.OpCode != TEXT("round_pi") && Inst.OpCode != TEXT("round_ne") &&
				 Inst.OpCode != TEXT("utof") && Inst.OpCode != TEXT("itof") && Inst.OpCode != TEXT("ftoi") &&
				 Inst.OpCode != TEXT("ftou") && Inst.OpCode != TEXT("ineg") &&
				 !Inst.OpCode.StartsWith(TEXT("deriv_rtx")) && !Inst.OpCode.StartsWith(TEXT("deriv_rty"))) || Inst.Args.Num() < 2)
			{
				return false;
			}

			FExprPin A = ResolveOperand(Inst.Args[1]);
			if (A.bIsBoilerplate)
			{
				OutPin.bIsBoilerplate = true;
				return true;
			}
			if (!A.IsValid()) return true;

			const int32 D = FMath::Max(0, A.Depth - 1);
			if (Inst.OpCode == TEXT("rcp"))
			{
				UMaterialExpressionDivide* Div = Spawn<UMaterialExpressionDivide>(D);
				if (Div) Div->ConstA = 1.0f;
				ConnectSmart(A.Expr, A.OutputPin, Div, TEXT("B"));
				OutPin = { Div, TEXT(""), A.NumChannels, D, false };
			}
			else if (Inst.OpCode == TEXT("utof") || Inst.OpCode == TEXT("itof") ||
					 Inst.OpCode == TEXT("ftoi") || Inst.OpCode == TEXT("ftou"))
			{
				OutPin = A;
			}
			else if (Inst.OpCode == TEXT("ineg"))
			{
				UMaterialExpressionMultiply* Neg = Spawn<UMaterialExpressionMultiply>(D);
				if (Neg) Neg->ConstB = -1.0f;
				ConnectSmart(A.Expr, A.OutputPin, Neg, TEXT("A"));
				OutPin = { Neg, TEXT(""), A.NumChannels, D, false };
			}
			else if (Inst.OpCode.StartsWith(TEXT("deriv_rtx")))
			{
				UMaterialExpressionDDX* Ddx = Spawn<UMaterialExpressionDDX>(D);
				ConnectSmart(A.Expr, A.OutputPin, Ddx, TEXT("Value"));
				OutPin = { Ddx, TEXT(""), A.NumChannels, D, false };
			}
			else if (Inst.OpCode.StartsWith(TEXT("deriv_rty")))
			{
				UMaterialExpressionDDY* Ddy = Spawn<UMaterialExpressionDDY>(D);
				ConnectSmart(A.Expr, A.OutputPin, Ddy, TEXT("Value"));
				OutPin = { Ddy, TEXT(""), A.NumChannels, D, false };
			}
			else if (Inst.OpCode == TEXT("rsq"))
			{
				UMaterialExpressionSquareRoot* Sq = Spawn<UMaterialExpressionSquareRoot>(D);
				ConnectSmart(A.Expr, A.OutputPin, Sq, TEXT(""));
				const int32 D2 = FMath::Max(0, D - 1);
				UMaterialExpressionDivide* Div = Spawn<UMaterialExpressionDivide>(D2);
				if (Div) Div->ConstA = 1.0f;
				ConnectSmart(Sq, TEXT(""), Div, TEXT("B"));
				OutPin = { Div, TEXT(""), A.NumChannels, D2, false };
			}
			else if (Inst.OpCode == TEXT("exp"))
			{
				FExprPin Two = MakeConstVec(2.0f, 2.0f, 2.0f, 2.0f, A.NumChannels, D + 1);
				UMaterialExpressionPower* Pow = Spawn<UMaterialExpressionPower>(D);
				ConnectSmart(Two.Expr, Two.OutputPin, Pow, TEXT("Base"));
				ConnectSmart(A.Expr, A.OutputPin, Pow, TEXT("Exp"));
				OutPin = { Pow, TEXT(""), A.NumChannels, D, false };
			}
			else if (Inst.OpCode == TEXT("log"))
			{
				UMaterialExpressionLogarithm2* Log2Node = Spawn<UMaterialExpressionLogarithm2>(D);
				ConnectSmart(A.Expr, A.OutputPin, Log2Node, TEXT(""));
				OutPin = { Log2Node, TEXT(""), A.NumChannels, D, false };
			}
			else if (Inst.OpCode == TEXT("round_ne"))
			{
				UMaterialExpressionRound* Rnd = Spawn<UMaterialExpressionRound>(D);
				ConnectSmart(A.Expr, A.OutputPin, Rnd, TEXT(""));
				OutPin = { Rnd, TEXT(""), A.NumChannels, D, false };
			}
			else
			{
				UMaterialExpression* Node = nullptr;
				if (Inst.OpCode == TEXT("sqrt")) Node = Spawn<UMaterialExpressionSquareRoot>(D);
				else if (Inst.OpCode == TEXT("frc")) Node = Spawn<UMaterialExpressionFrac>(D);
				else if (Inst.OpCode == TEXT("round_ni")) Node = Spawn<UMaterialExpressionFloor>(D);
				else Node = Spawn<UMaterialExpressionCeil>(D);
				ConnectSmart(A.Expr, A.OutputPin, Node, TEXT(""));
				OutPin = { Node, TEXT(""), A.NumChannels, D, false };
			}
			return true;
		}

		template<typename TVal>
		void AddRvtMapLanes(TMap<FString, TVal>& Map, const FString& DstRaw, const TVal& Val, bool bAlsoBase = false)
		{
			FString Base, Mask;
			SplitRegSwizzle(DstRaw, Base, Mask);
			if (Base.IsEmpty() || Base.Equals(TEXT("null"), ESearchCase::IgnoreCase)) return;
			if (bAlsoBase) Map.Add(Base, Val);
			if (Mask.IsEmpty() || Mask.Equals(TEXT("xyzw")))
			{
				Map.Add(Base + TEXT(".x"), Val);
				Map.Add(Base + TEXT(".y"), Val);
				Map.Add(Base + TEXT(".z"), Val);
				Map.Add(Base + TEXT(".w"), Val);
			}
			else
			{
				for (int32 k = 0; k < Mask.Len(); ++k)
					Map.Add(FString::Printf(TEXT("%s.%c"), *Base, NormalizeSwizzleChar(Mask[k])), Val);
			}
		}

		template<typename TVal>
		bool FindRvtMapVal(const TMap<FString, TVal>& Map, FString RawOp, TVal& OutVal) const
		{
			RawOp.TrimStartAndEndInline();
			if (RawOp.StartsWith(TEXT("-"))) RawOp.RightChopInline(1);
			if (RawOp.StartsWith(TEXT("|")) && RawOp.EndsWith(TEXT("|"))) RawOp = RawOp.Mid(1, RawOp.Len() - 2);
			FString Base, Swiz;
			SplitRegSwizzle(RawOp, Base, Swiz);
			if (Base.IsEmpty()) return false;
			if (const TVal* Found = Map.Find(Base))
			{
				OutVal = *Found;
				return true;
			}
			if (!Swiz.IsEmpty())
			{
				for (int32 i = 0; i < Swiz.Len(); ++i)
				{
					const FString Key = FString::Printf(TEXT("%s.%c"), *Base, NormalizeSwizzleChar(Swiz[i]));
					if (const TVal* FoundLane = Map.Find(Key))
					{
						OutVal = *FoundLane;
						return true;
					}
				}
			}
			return false;
		}

		template<typename TVal>
		bool FindRvtMapLane(const TMap<FString, TVal>& Map, FString RawOp, int32 EffLaneIdx, TVal& OutVal, bool& OutNeg) const
		{
			RawOp.TrimStartAndEndInline();
			OutNeg = false;
			if (RawOp.StartsWith(TEXT("-"))) { OutNeg = true; RawOp.RightChopInline(1); }
			if (RawOp.StartsWith(TEXT("|")) && RawOp.EndsWith(TEXT("|"))) RawOp = RawOp.Mid(1, RawOp.Len() - 2);
			FString Base, Swiz;
			SplitRegSwizzle(RawOp, Base, Swiz);
			if (Base.IsEmpty()) return false;
			TCHAR Ch = TEXT('x');
			if (Swiz.IsEmpty())
			{
				static const TCHAR Lanes[] = { TEXT('x'), TEXT('y'), TEXT('z'), TEXT('w') };
				Ch = Lanes[FMath::Clamp(EffLaneIdx, 0, 3)];
			}
			else
			{
				Ch = NormalizeSwizzleChar(Swiz[FMath::Clamp(EffLaneIdx, 0, Swiz.Len() - 1)]);
			}
			if (const TVal* Found = Map.Find(FString::Printf(TEXT("%s.%c"), *Base, Ch)))
			{
				OutVal = *Found;
				return true;
			}
			if (const TVal* FoundBase = Map.Find(Base))
			{
				OutVal = *FoundBase;
				return true;
			}
			return false;
		}

		bool TryParseMatCbSlot(FString RawOp, int32& OutSlot, bool& OutNeg) const
		{
			RawOp.TrimStartAndEndInline();
			OutNeg = false;
			if (RawOp.StartsWith(TEXT("-"))) { OutNeg = true; RawOp.RightChopInline(1); }
			if (RawOp.StartsWith(TEXT("|")) && RawOp.EndsWith(TEXT("|"))) RawOp = RawOp.Mid(1, RawOp.Len() - 2);
			const FString Prefix = MaterialCbPrefix + TEXT("[");
			if (!RawOp.StartsWith(Prefix)) return false;
			const int32 CloseIdx = RawOp.Find(TEXT("]"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Prefix.Len());
			if (CloseIdx == INDEX_NONE) return false;
			const FString NumStr = RawOp.Mid(Prefix.Len(), CloseIdx - Prefix.Len());
			if (NumStr.IsEmpty() || !NumStr.IsNumeric()) return false;
			OutSlot = FCString::Atoi(*NumStr);
			return true;
		}

		void SyncDefaultRvtAsset(UMaterialExpressionRuntimeVirtualTextureSample* Expr)
		{
			if (!Expr) return;
#if defined(UEXPLORER_HEADLESS)
			if (!Expr->VirtualTexture)
				Expr->VirtualTexture = NewObject<URuntimeVirtualTexture>(Material);
			if (Expr->VirtualTexture)
			{
				Expr->VirtualTexture->MaterialType = Expr->MaterialType;
				Expr->VirtualTexture->bSinglePhysicalSpace = Expr->bSinglePhysicalSpace;
				Expr->VirtualTexture->bAdaptive = Expr->bAdaptive;
			}
#else
			UObject* OuterObj = Material ? static_cast<UObject*>(Material->GetOutermost()) : GetTransientPackage();
			if (!Expr->VirtualTexture)
			{
				const FName RvtName = MakeUniqueObjectName(OuterObj, URuntimeVirtualTexture::StaticClass(), TEXT("DefaultRVT"));
				Expr->VirtualTexture = NewObject<URuntimeVirtualTexture>(OuterObj, RvtName, RF_Public);
			}
			if (Expr->VirtualTexture)
			{
				if (FProperty* MtProp = FindFProperty<FProperty>(URuntimeVirtualTexture::StaticClass(), TEXT("MaterialType")))
				{
					uint8* Ptr = MtProp->ContainerPtrToValuePtr<uint8>(Expr->VirtualTexture);
					*Ptr = static_cast<uint8>(Expr->MaterialType);
				}
				if (FBoolProperty* SingleProp = FindFProperty<FBoolProperty>(URuntimeVirtualTexture::StaticClass(), TEXT("bSinglePhysicalSpace")))
					SingleProp->SetPropertyValue_InContainer(Expr->VirtualTexture, Expr->bSinglePhysicalSpace);
				if (FBoolProperty* AdaptProp = FindFProperty<FBoolProperty>(URuntimeVirtualTexture::StaticClass(), TEXT("bAdaptive")))
					AdaptProp->SetPropertyValue_InContainer(Expr->VirtualTexture, Expr->bAdaptive);
			}
#endif
		}

		void UpdateRvtMaterialType(int32 SampleIdx)
		{
			if (!RvtSamples.IsValidIndex(SampleIdx)) return;
			FRvtSampleState& S = RvtSamples[SampleIdx];
			if (!S.Expr) return;
			if (S.bYCoCg || S.LayerCount >= 3)
			{
				S.Expr->MaterialType = S.bHasMask
					? ERuntimeVirtualTextureMaterialType::BaseColor_Normal_Specular_Mask_YCoCg
					: ERuntimeVirtualTextureMaterialType::BaseColor_Normal_Specular_YCoCg;
			}
			else if (S.LayerCount == 2)
			{
				S.Expr->MaterialType = ERuntimeVirtualTextureMaterialType::BaseColor_Normal_Specular;
			}
			else
			{
				S.Expr->MaterialType = ERuntimeVirtualTextureMaterialType::BaseColor;
			}
			SyncDefaultRvtAsset(S.Expr);
		}

		int32 GetOrCreateRvtSampleState(int32 TexIdx)
		{
			if (TexIdx >= 0)
			{
				if (const int32* Found = RvtTexIdxToSampleIdx.Find(TexIdx))
					return *Found;
			}
			const int32 NewIdx = RvtSamples.Num();
			RvtSamples.Add(FRvtSampleState());
			FRvtSampleState& S = RvtSamples[NewIdx];
			S.TexIdx = TexIdx;
			if (const FRvtUniformDesc* Desc = RvtUniformDescs.Find(TexIdx))
				S.ParamName = Desc->ParamName;
			else if (RvtUniformDescs.Num() == 1)
				for (const auto& Pair : RvtUniformDescs) { S.ParamName = Pair.Value.ParamName; break; }
			if (TexIdx >= 0)
				RvtTexIdxToSampleIdx.Add(TexIdx, NewIdx);
			return NewIdx;
		}

		UMaterialExpressionRuntimeVirtualTextureSample* GetOrSpawnRvtExpr(int32 SampleIdx, int32 Depth)
		{
			if (!RvtSamples.IsValidIndex(SampleIdx)) return nullptr;
			FRvtSampleState& S = RvtSamples[SampleIdx];
			if (S.Expr) return S.Expr;
			if (!S.ParamName.IsEmpty())
			{
				UMaterialExpressionRuntimeVirtualTextureSampleParameter* ParamExpr =
					Spawn<UMaterialExpressionRuntimeVirtualTextureSampleParameter>(Depth);
				if (ParamExpr)
				{
					ParamExpr->ParameterName = FName(*S.ParamName);
					S.Expr = ParamExpr;
				}
			}
			if (!S.Expr)
			{
				S.Expr = Spawn<UMaterialExpressionRuntimeVirtualTextureSample>(Depth);
			}
			if (S.Expr)
			{
				S.Expr->bSinglePhysicalSpace = true;
				S.Expr->bAdaptive = false;
				if (S.CoordPin.IsValid() && !S.CoordPin.bIsBoilerplate)
				{
					FExprPin SafeUv = S.CoordPin.NumChannels > 2 ? ApplyMask(S.CoordPin, TEXT("xy"), true) : S.CoordPin;
					ConnectSmart(SafeUv.Expr, SafeUv.OutputPin, S.Expr, TEXT("Coordinates"));
				}
				else if (S.bCustomWorldPos && S.WorldPosPin.IsValid() && !S.WorldPosPin.bIsBoilerplate)
				{
					ConnectSmart(S.WorldPosPin.Expr, S.WorldPosPin.OutputPin, S.Expr, TEXT("WorldPosition"));
				}
				UpdateRvtMaterialType(SampleIdx);
			}
			return S.Expr;
		}

		bool IsBareWorldPosPin(const FExprPin& P) const
		{
			if (!P.IsValid() || !P.Expr) return false;
			if (P.Expr == CachedWorldPos) return true;
			if (const UMaterialExpressionSubtract* Sub = Cast<UMaterialExpressionSubtract>(P.Expr))
				return Sub->A.Expression == CachedWorldPos && Sub->B.Expression && Cast<UMaterialExpressionConstant3Vector>(Sub->B.Expression);
			return false;
		}

		bool TryHandleRvtInstruction(const FDxbcInstruction& Inst)
		{
			if (Inst.Args.Num() < 2) return false;
			FString DstBase, DstMask;
			SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
			if (DstMask.IsEmpty()) DstMask = TEXT("xyzw");

			// 1. PageTable uint load
			if (Inst.OpCode == TEXT("ld_indexable") && Inst.Args.Num() >= 3 && Inst.bIsUint)
			{
				int32 SampleIdx = -1;
				if (!FindRvtMapVal(RvtUvSampleMap, Inst.Args[1], SampleIdx))
				{
					int32 OnlyTexIdx = -1;
					if (RvtUniformDescs.Num() == 1)
					{
						for (const auto& Pair : RvtUniformDescs) { OnlyTexIdx = Pair.Key; break; }
					}
					SampleIdx = GetOrCreateRvtSampleState(OnlyTexIdx);
					FExprPin Coord = ResolveOperand(Inst.Args[1]);
					if (Coord.IsValid() && !Coord.bIsBoilerplate && RvtSamples.IsValidIndex(SampleIdx))
						RvtSamples[SampleIdx].CoordPin = Coord;
				}
				FExprPin Bp; Bp.bIsBoilerplate = true;
				SetReg(Inst.Args[0], Bp);
				AddRvtMapLanes(RvtPageTableMap, Inst.Args[0], SampleIdx, true);
				AddTrackedReg(SceneDepthRegs, Inst.Args[0]);
				return true;
			}

			// 2. Normal Unpack (BC5/BC1) and YCoCg BaseColor Unpack
			if (Inst.OpCode == TEXT("mad") && Inst.Args.Num() >= 4)
			{
				// Normal xy unpack: mad dst.xy, rawNormXY, l(2.007874, 2.007874, ...), l(-1.0, -1.0, ...)
				int32 NormSampleIdx = -1;
				float LScale = 0.0f, LBias = 0.0f;
				if (FindRvtMapVal(RvtNormalXyRawMap, Inst.Args[1], NormSampleIdx) &&
					TryParseSingleLiteral(Inst.Args[2], LScale) && FMath::IsNearlyEqual(LScale, 2.0f, 0.02f) &&
					TryParseSingleLiteral(Inst.Args[3], LBias) && FMath::IsNearlyEqual(LBias, -1.0f, 0.02f))
				{
					UMaterialExpressionRuntimeVirtualTextureSample* RvtExpr = GetOrSpawnRvtExpr(NormSampleIdx, 6);
					const FExprPin NormBase = { RvtExpr, TEXT("Normal"), 3, 6, false };
					FString EffIn;
					FString B1, S1;
					SplitRegSwizzle(Inst.Args[1], B1, S1);
					EffIn = S1.IsEmpty() ? TEXT("xyzw") : S1;
					TArray<TPair<FString, int32>> TagUpdates;
					FExprPin Combined;
					for (int32 k = 0; k < DstMask.Len(); ++k)
					{
						const int32 DstLaneIdx = SwizzleCharToIndex(DstMask[k]);
						const TCHAR InLane = NormalizeSwizzleChar(EffIn[FMath::Clamp(DstLaneIdx, 0, EffIn.Len() - 1)]);
						int32 Axis = -1;
						const bool bFoundAxis = FindRvtMapVal(RvtNormalXyRawMap, FString::Printf(TEXT("%s.%c"), *B1, InLane), Axis);
						const FString ChMask = (k == 0) ? TEXT("x") : TEXT("y");
						FExprPin LP = bFoundAxis ? ApplyMask(NormBase, ChMask, true) : FExprPin();
						Combined = (k == 0) ? LP : CombinePins(Combined, LP);
						TagUpdates.Add(TPair<FString, int32>(FString::Printf(TEXT("%s.%c"), *DstBase, NormalizeSwizzleChar(DstMask[k])), NormSampleIdx));
					}
					if (Combined.IsValid()) SetReg(Inst.Args[0], Combined);
					for (const auto& U : TagUpdates) RvtUnpackedNormXyMap.Add(U.Key, U.Value);
					return true;
				}
				// Normal Z sign: mad dst, rawSignZ, l(2.0), l(-1.0)
				int32 SignSampleIdx = -1;
				if (FindRvtMapVal(RvtNormalSignZRawMap, Inst.Args[1], SignSampleIdx) &&
					TryParseSingleLiteral(Inst.Args[2], LScale) && FMath::IsNearlyEqual(LScale, 2.0f, 0.02f) &&
					TryParseSingleLiteral(Inst.Args[3], LBias) && FMath::IsNearlyEqual(LBias, -1.0f, 0.02f))
				{
					FExprPin Bp; Bp.bIsBoilerplate = true;
					SetReg(Inst.Args[0], Bp);
					AddRvtMapLanes(RvtNormalSignZScaledMap, Inst.Args[0], SignSampleIdx);
					return true;
				}
				// YCoCg Scale denom: mad dst, rawScale, l(31.875), l(1.0)
				int32 YcScaleSampleIdx = -1;
				if (FindRvtMapVal(RvtYCoCgScaleRawMap, Inst.Args[1], YcScaleSampleIdx) &&
					TryParseSingleLiteral(Inst.Args[2], LScale) && FMath::IsNearlyEqual(LScale, 31.875f, 0.25f) &&
					TryParseSingleLiteral(Inst.Args[3], LBias) && FMath::IsNearlyEqual(LBias, 1.0f, 0.02f))
				{
					if (RvtSamples.IsValidIndex(YcScaleSampleIdx))
					{
						RvtSamples[YcScaleSampleIdx].bYCoCg = true;
						UpdateRvtMaterialType(YcScaleSampleIdx);
					}
					FExprPin Bp; Bp.bIsBoilerplate = true;
					SetReg(Inst.Args[0], Bp);
					AddRvtMapLanes(RvtYCoCgScaleDenomMap, Inst.Args[0], YcScaleSampleIdx);
					return true;
				}
				// YCoCg Linear Recombine: mad dst, +/-Chroma, Scale, BaseTerm
				TArray<TPair<FString, FRvtLinearTerm>> NewLinTerms;
				FExprPin OutLinPin;
				bool bAnyLin = false;
				bool bAllLin = true;
				for (int32 k = 0; k < DstMask.Len(); ++k)
				{
					const int32 DstLaneIdx = SwizzleCharToIndex(DstMask[k]);
					int32 ScaleSIdx = -1, ChromaSIdx = -1;
					bool bNegScale = false, bNegChroma = false, bNegC = false;
					bool bIsCo = false, bIsCg = false;
					const bool bAScale = FindRvtMapLane(RvtYCoCgScaleMap, Inst.Args[1], DstLaneIdx, ScaleSIdx, bNegScale);
					const bool bBScale = FindRvtMapLane(RvtYCoCgScaleMap, Inst.Args[2], DstLaneIdx, ScaleSIdx, bNegScale);
					if (bAScale && !bBScale)
					{
						bIsCo = FindRvtMapLane(RvtYCoCgShiftedCoMap, Inst.Args[2], DstLaneIdx, ChromaSIdx, bNegChroma);
						if (!bIsCo) bIsCg = FindRvtMapLane(RvtYCoCgShiftedCgMap, Inst.Args[2], DstLaneIdx, ChromaSIdx, bNegChroma);
					}
					else if (bBScale && !bAScale)
					{
						bIsCo = FindRvtMapLane(RvtYCoCgShiftedCoMap, Inst.Args[1], DstLaneIdx, ChromaSIdx, bNegChroma);
						if (!bIsCo) bIsCg = FindRvtMapLane(RvtYCoCgShiftedCgMap, Inst.Args[1], DstLaneIdx, ChromaSIdx, bNegChroma);
					}
					FRvtLinearTerm BaseTerm;
					const bool bHasBase = FindRvtMapLane(RvtYCoCgLinearMap, Inst.Args[3], DstLaneIdx, BaseTerm, bNegC);
					if ((bIsCo || bIsCg) && bHasBase && !bNegC && ScaleSIdx == ChromaSIdx && BaseTerm.SampleIdx == ScaleSIdx)
					{
						bAnyLin = true;
						const int32 Delta = (bNegChroma != bNegScale) ? -1 : 1;
						FRvtLinearTerm NextTerm = BaseTerm;
						if (bIsCo) NextTerm.Co += Delta;
						if (bIsCg) NextTerm.Cg += Delta;
						NewLinTerms.Add({ FString::Printf(TEXT("%s.%c"), *DstBase, NormalizeSwizzleChar(DstMask[k])), NextTerm });

						UMaterialExpressionRuntimeVirtualTextureSample* RvtExpr = GetOrSpawnRvtExpr(ScaleSIdx, 6);
						const FExprPin BcBase = { RvtExpr, TEXT("BaseColor"), 3, 6, false };
						FExprPin LanePin;
						if (NextTerm.Y == 1 && NextTerm.Co == 1 && NextTerm.Cg == -1)
							LanePin = ApplyMask(BcBase, TEXT("x"), true);
						else if (NextTerm.Y == 1 && NextTerm.Co == 0 && NextTerm.Cg == 1)
							LanePin = ApplyMask(BcBase, TEXT("y"), true);
						else if (NextTerm.Y == 1 && NextTerm.Co == -1 && NextTerm.Cg == -1)
							LanePin = ApplyMask(BcBase, TEXT("z"), true);
						else
							LanePin.bIsBoilerplate = true;
						OutLinPin = (k == 0) ? LanePin : CombinePins(OutLinPin, LanePin);
					}
					else
					{
						bAllLin = false;
					}
				}
				if (bAnyLin && bAllLin)
				{
					SetReg(Inst.Args[0], OutLinPin);
					for (const auto& P : NewLinTerms) RvtYCoCgLinearMap.Add(P.Key, P.Value);
					return true;
				}
			}

			// YCoCg Scale inv: div dst, l(1.0), denom OR rcp dst, denom
			if ((Inst.OpCode == TEXT("div") && Inst.Args.Num() >= 3) || (Inst.OpCode == TEXT("rcp") && Inst.Args.Num() >= 2))
			{
				const FString& DenArg = (Inst.OpCode == TEXT("div")) ? Inst.Args[2] : Inst.Args[1];
				float OneLit = 1.0f;
				int32 SIdx = -1;
				if ((Inst.OpCode == TEXT("rcp") || (TryParseSingleLiteral(Inst.Args[1], OneLit) && FMath::IsNearlyEqual(OneLit, 1.0f, 0.01f))) &&
					FindRvtMapVal(RvtYCoCgScaleDenomMap, DenArg, SIdx))
				{
					FExprPin Bp; Bp.bIsBoilerplate = true;
					SetReg(Inst.Args[0], Bp);
					AddRvtMapLanes(RvtYCoCgScaleMap, Inst.Args[0], SIdx);
					return true;
				}
			}

			// YCoCg Chroma shift: add dst.zw, rawYCoCg, l(..., -0.501961, -0.501961)
			if (Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3)
			{
				float Lits[4] = { 0, 0, 0, 0 };
				if (TryParseLiteralArray4(Inst.Args[2], Lits) || TryParseLiteralArray4(Inst.Args[1], Lits))
				{
					const FString& RegArg = TryParseLiteralArray4(Inst.Args[2], Lits) ? Inst.Args[1] : Inst.Args[2];
					const FString& LitArg = TryParseLiteralArray4(Inst.Args[2], Lits) ? Inst.Args[2] : Inst.Args[1];
					TryParseLiteralArray4(LitArg, Lits);
					TArray<TPair<FString, int32>> CoUpdates, CgUpdates;
					for (int32 k = 0; k < DstMask.Len(); ++k)
					{
						const int32 DstLaneIdx = SwizzleCharToIndex(DstMask[k]);
						if (!FMath::IsNearlyEqual(Lits[DstLaneIdx], -128.0f / 255.0f, 0.01f)) continue;
						int32 SIdx = -1;
						bool bNeg = false;
						const FString Key = FString::Printf(TEXT("%s.%c"), *DstBase, NormalizeSwizzleChar(DstMask[k]));
						if (FindRvtMapLane(RvtYCoCgCoRawMap, RegArg, DstLaneIdx, SIdx, bNeg) && !bNeg)
							CoUpdates.Add({ Key, SIdx });
						else if (FindRvtMapLane(RvtYCoCgCgRawMap, RegArg, DstLaneIdx, SIdx, bNeg) && !bNeg)
							CgUpdates.Add({ Key, SIdx });
					}
					if (CoUpdates.Num() + CgUpdates.Num() > 0)
					{
						FExprPin Bp; Bp.bIsBoilerplate = true;
						SetReg(Inst.Args[0], Bp);
						for (const auto& P : CoUpdates) RvtYCoCgShiftedCoMap.Add(P.Key, P.Value);
						for (const auto& P : CgUpdates) RvtYCoCgShiftedCgMap.Add(P.Key, P.Value);
						return true;
					}
				}
			}

			// Normal Z reconstruction: dp2 -> add (1 - .) -> max (., 0) -> sqrt -> mul (signZ * sqrtZ)
			if (Inst.OpCode == TEXT("dp2") && Inst.Args.Num() >= 3)
			{
				int32 SIdx = -1;
				if (FindRvtMapVal(RvtUnpackedNormXyMap, Inst.Args[1], SIdx) || FindRvtMapVal(RvtUnpackedNormXyMap, Inst.Args[2], SIdx))
				{
					FExprPin Bp; Bp.bIsBoilerplate = true;
					SetReg(Inst.Args[0], Bp);
					AddRvtMapLanes(RvtNormalDot2Map, Inst.Args[0], SIdx);
					return true;
				}
			}
			if (Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3)
			{
				int32 SIdx = -1;
				float OneL = 0.0f;
				if ((Inst.Args[1].StartsWith(TEXT("-")) && FindRvtMapVal(RvtNormalDot2Map, Inst.Args[1], SIdx) &&
				     TryParseSingleLiteral(Inst.Args[2], OneL) && FMath::IsNearlyEqual(OneL, 1.0f, 0.01f)) ||
				    (Inst.Args[2].StartsWith(TEXT("-")) && FindRvtMapVal(RvtNormalDot2Map, Inst.Args[2], SIdx) &&
				     TryParseSingleLiteral(Inst.Args[1], OneL) && FMath::IsNearlyEqual(OneL, 1.0f, 0.01f)))
				{
					FExprPin Bp; Bp.bIsBoilerplate = true;
					SetReg(Inst.Args[0], Bp);
					AddRvtMapLanes(RvtNormalDot2Map, Inst.Args[0], SIdx);
					return true;
				}
			}
			if (Inst.OpCode == TEXT("max") && Inst.Args.Num() >= 3)
			{
				int32 SIdx = -1;
				float ZeroL = 1.0f;
				if ((FindRvtMapVal(RvtNormalDot2Map, Inst.Args[1], SIdx) && TryParseSingleLiteral(Inst.Args[2], ZeroL) && FMath::IsNearlyZero(ZeroL, 0.01f)) ||
				    (FindRvtMapVal(RvtNormalDot2Map, Inst.Args[2], SIdx) && TryParseSingleLiteral(Inst.Args[1], ZeroL) && FMath::IsNearlyZero(ZeroL, 0.01f)))
				{
					FExprPin Bp; Bp.bIsBoilerplate = true;
					SetReg(Inst.Args[0], Bp);
					AddRvtMapLanes(RvtNormalDot2Map, Inst.Args[0], SIdx);
					return true;
				}
			}
			if (Inst.OpCode == TEXT("sqrt") && Inst.Args.Num() >= 2)
			{
				int32 SIdx = -1;
				if (FindRvtMapVal(RvtNormalDot2Map, Inst.Args[1], SIdx))
				{
					UMaterialExpressionRuntimeVirtualTextureSample* RvtExpr = GetOrSpawnRvtExpr(SIdx, 6);
					FExprPin ZPin = ApplyMask({ RvtExpr, TEXT("Normal"), 3, 6, false }, TEXT("z"), true);
					SetReg(Inst.Args[0], ZPin);
					AddRvtMapLanes(RvtNormalSqrtZMap, Inst.Args[0], SIdx);
					return true;
				}
			}
			if (Inst.OpCode == TEXT("mul") && Inst.Args.Num() >= 3)
			{
				int32 SignSIdx = -1, SqrtSIdx = -1;
				const bool bMatch12 = FindRvtMapVal(RvtNormalSignZScaledMap, Inst.Args[1], SignSIdx) && FindRvtMapVal(RvtNormalSqrtZMap, Inst.Args[2], SqrtSIdx);
				const bool bMatch21 = FindRvtMapVal(RvtNormalSignZScaledMap, Inst.Args[2], SignSIdx) && FindRvtMapVal(RvtNormalSqrtZMap, Inst.Args[1], SqrtSIdx);
				if ((bMatch12 || bMatch21) && SignSIdx == SqrtSIdx)
				{
					UMaterialExpressionRuntimeVirtualTextureSample* RvtExpr = GetOrSpawnRvtExpr(SignSIdx, 6);
					FExprPin ZPin = ApplyMask({ RvtExpr, TEXT("Normal"), 3, 6, false }, TEXT("z"), true);
					SetReg(Inst.Args[0], ZPin);
					return true;
				}
			}

			// 3. WorldToUV Transform & PageTable Index Math Propagation (before regular ALU)
			if (Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3)
			{
				for (int32 OpIdx = 1; OpIdx <= 2; ++OpIdx)
				{
					int32 CbSlot = -1;
					bool bNeg = false;
					if (TryParseMatCbSlot(Inst.Args[OpIdx], CbSlot, bNeg) && bNeg)
					{
						if (const int32* TexIdxPtr = RvtCbSlotToTexIdx.Find(CbSlot))
						{
							const FRvtUniformDesc* Desc = RvtUniformDescs.Find(*TexIdxPtr);
							if (Desc && Desc->OriginSlot == CbSlot)
							{
								const FString& OtherArg = Inst.Args[3 - OpIdx];
								FExprPin WpPin = ResolveOperand(OtherArg);
								const int32 SampleIdx = GetOrCreateRvtSampleState(*TexIdxPtr);
								if (RvtSamples.IsValidIndex(SampleIdx) && WpPin.IsValid() && !WpPin.bIsBoilerplate)
								{
									RvtSamples[SampleIdx].WorldPosPin = WpPin;
									RvtSamples[SampleIdx].bCustomWorldPos = !IsBareWorldPosPin(WpPin);
								}
								FExprPin Bp; Bp.bIsBoilerplate = true;
								SetReg(Inst.Args[0], Bp);
								AddRvtMapLanes(RvtUvSampleMap, Inst.Args[0], SampleIdx, true);
								return true;
							}
						}
					}
				}
			}
			if (Inst.OpCode == TEXT("dp3") && Inst.Args.Num() >= 3)
			{
				for (int32 OpIdx = 1; OpIdx <= 2; ++OpIdx)
				{
					int32 CbSlot = -1;
					bool bNeg = false;
					if (TryParseMatCbSlot(Inst.Args[OpIdx], CbSlot, bNeg))
					{
						if (const int32* TexIdxPtr = RvtCbSlotToTexIdx.Find(CbSlot))
						{
							const FRvtUniformDesc* Desc = RvtUniformDescs.Find(*TexIdxPtr);
							if (Desc && (Desc->USlot == CbSlot || Desc->VSlot == CbSlot))
							{
								const int32 SampleIdx = GetOrCreateRvtSampleState(*TexIdxPtr);
								FExprPin Bp; Bp.bIsBoilerplate = true;
								SetReg(Inst.Args[0], Bp);
								AddRvtMapLanes(RvtUvSampleMap, Inst.Args[0], SampleIdx, true);
								return true;
							}
						}
					}
				}
			}

			static const TCHAR* RvtPropOps[] = {
				TEXT("mul"), TEXT("mad"), TEXT("add"), TEXT("iadd"), TEXT("sub"), TEXT("div"),
				TEXT("min"), TEXT("max"), TEXT("imin"), TEXT("imax"), TEXT("umin"), TEXT("umax"),
				TEXT("ubfe"), TEXT("ushr"), TEXT("ishr"), TEXT("ishl"), TEXT("and"), TEXT("or"),
				TEXT("itof"), TEXT("utof"), TEXT("ftou"), TEXT("ftoi"), TEXT("frc"), TEXT("round_ni"),
				TEXT("log"), TEXT("mov"), TEXT("movc")
			};
			bool bIsPropOp = Inst.OpCode.StartsWith(TEXT("deriv_rtx")) || Inst.OpCode.StartsWith(TEXT("deriv_rty"));
			for (const TCHAR* PO : RvtPropOps)
			{
				if (Inst.OpCode == PO) { bIsPropOp = true; break; }
			}
			if (bIsPropOp)
			{
				int32 PropSampleIdx = -1;
				for (int32 a = 1; a < Inst.Args.Num(); ++a)
				{
					if (FindRvtMapVal(RvtPageTableMap, Inst.Args[a], PropSampleIdx) ||
					    FindRvtMapVal(RvtUvSampleMap, Inst.Args[a], PropSampleIdx))
						break;
				}
				if (PropSampleIdx >= 0)
				{
					FExprPin Bp; Bp.bIsBoilerplate = true;
					SetReg(Inst.Args[0], Bp);
					AddRvtMapLanes(RvtUvSampleMap, Inst.Args[0], PropSampleIdx, true);
					AddTrackedReg(SceneDepthRegs, Inst.Args[0]);
					return true;
				}
			}
			return false;
		}

		bool TryHandleRvtPhysicalSample(const FDxbcInstruction& Inst)
		{
			if (Inst.Args.Num() < 3 || Inst.bIsTex3D) return false;
			FString TexBase, TexSwiz;
			SplitRegSwizzle(Inst.Args[2], TexBase, TexSwiz);
			if (PsTextureSlots.Contains(TexBase)) return false;

			int32 SampleIdx = -1;
			if (!FindRvtMapVal(RvtUvSampleMap, Inst.Args[1], SampleIdx) &&
			    !FindRvtMapVal(RvtPageTableMap, Inst.Args[1], SampleIdx))
				return false;
			if (!RvtSamples.IsValidIndex(SampleIdx)) return false;

			FRvtSampleState& S = RvtSamples[SampleIdx];
			int32 LayerIdx = 0;
			if (const int32* ExistingLayer = S.TexRegToLayer.Find(TexBase))
			{
				LayerIdx = *ExistingLayer;
			}
			else
			{
				LayerIdx = S.TexRegToLayer.Num();
				S.TexRegToLayer.Add(TexBase, LayerIdx);
				S.LayerCount = FMath::Max(S.LayerCount, LayerIdx + 1);
			}

			const int32 D = 6;
			UMaterialExpressionRuntimeVirtualTextureSample* RvtExpr = GetOrSpawnRvtExpr(SampleIdx, D);
			UpdateRvtMaterialType(SampleIdx);

			FString DstBase, DstMask;
			SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
			if (DstMask.IsEmpty()) DstMask = TEXT("xyzw");
			FString EffTexSwiz = TexSwiz.IsEmpty() ? TEXT("xyzw") : TexSwiz;

			if (LayerIdx == 0)
			{
				// Fallback BaseColor pin in case non-YCoCg layout; record raw YCoCg lanes too
				FExprPin OutPin = { RvtExpr, TEXT("BaseColor"), 3, D, false };
				if (Inst.bSaturate && OutPin.IsValid())
				{
					UMaterialExpressionSaturate* Sat = Spawn<UMaterialExpressionSaturate>(D);
					ConnectSmart(OutPin.Expr, OutPin.OutputPin, Sat, TEXT(""));
					OutPin = { Sat, TEXT(""), OutPin.NumChannels, D, false };
				}
				SetReg(Inst.Args[0], OutPin);
				for (int32 k = 0; k < DstMask.Len(); ++k)
				{
					const int32 DstLaneIdx = SwizzleCharToIndex(DstMask[k]);
					const TCHAR SrcCh = NormalizeSwizzleChar(EffTexSwiz[FMath::Clamp(DstLaneIdx, 0, EffTexSwiz.Len() - 1)]);
					const FString DstLane = FString::Printf(TEXT("%s.%c"), *DstBase, NormalizeSwizzleChar(DstMask[k]));
					if (SrcCh == TEXT('x')) RvtYCoCgCoRawMap.Add(DstLane, SampleIdx);
					else if (SrcCh == TEXT('y')) RvtYCoCgCgRawMap.Add(DstLane, SampleIdx);
					else if (SrcCh == TEXT('z')) RvtYCoCgScaleRawMap.Add(DstLane, SampleIdx);
					else if (SrcCh == TEXT('w')) RvtYCoCgLinearMap.Add(DstLane, { SampleIdx, 1, 0, 0 });
				}
			}
			else if (LayerIdx == 1)
			{
				TArray<TPair<FString, int32>> NormRaw;
				FExprPin OutPin;
				for (int32 k = 0; k < DstMask.Len(); ++k)
				{
					const int32 DstLaneIdx = SwizzleCharToIndex(DstMask[k]);
					const TCHAR SrcCh = NormalizeSwizzleChar(EffTexSwiz[FMath::Clamp(DstLaneIdx, 0, EffTexSwiz.Len() - 1)]);
					const FString DstLane = FString::Printf(TEXT("%s.%c"), *DstBase, NormalizeSwizzleChar(DstMask[k]));
					if (SrcCh == TEXT('x') || SrcCh == TEXT('y'))
						NormRaw.Add({ DstLane, SampleIdx });
					FExprPin LP = ApplyMask({ RvtExpr, TEXT("Normal"), 3, D, false }, (SrcCh == TEXT('x')) ? TEXT("x") : TEXT("y"), true);
					OutPin = (k == 0) ? LP : CombinePins(OutPin, LP);
				}
				SetReg(Inst.Args[0], OutPin);
				for (const auto& P : NormRaw) RvtNormalXyRawMap.Add(P.Key, P.Value);
			}
			else
			{
				TArray<FString> SignZLanes;
				FExprPin OutPin;
				for (int32 k = 0; k < DstMask.Len(); ++k)
				{
					const int32 DstLaneIdx = SwizzleCharToIndex(DstMask[k]);
					const TCHAR SrcCh = NormalizeSwizzleChar(EffTexSwiz[FMath::Clamp(DstLaneIdx, 0, EffTexSwiz.Len() - 1)]);
					const FString DstLane = FString::Printf(TEXT("%s.%c"), *DstBase, NormalizeSwizzleChar(DstMask[k]));
					FExprPin LP;
					if (SrcCh == TEXT('x')) LP = { RvtExpr, TEXT("Specular"), 1, D, false };
					else if (SrcCh == TEXT('y')) LP = { RvtExpr, TEXT("Roughness"), 1, D, false };
					else if (SrcCh == TEXT('z')) { LP.bIsBoilerplate = true; SignZLanes.Add(DstLane); }
					else if (SrcCh == TEXT('w')) { LP = { RvtExpr, TEXT("Mask"), 1, D, false }; S.bHasMask = true; }
					OutPin = (k == 0) ? LP : CombinePins(OutPin, LP);
				}
				if (S.bHasMask) UpdateRvtMaterialType(SampleIdx);
				SetReg(Inst.Args[0], OutPin);
				for (const FString& Lane : SignZLanes) RvtNormalSignZRawMap.Add(Lane, SampleIdx);
			}
			return true;
		}

		void ParseHeaderAndSignature(const TArray<FString>& Lines)
		{
			InputSemantics.Empty();
			InputDynParamIndex.Empty();
			SvPosReg.Empty();
			PrimIdRegs.Empty();

			bool bInInputSig = false;
			int32 MaxCbIndex = 2;
			int32 ParsedViewCb = -1;
			const bool bIsNiagaraSprite = PsVertexFactory.Contains(TEXT("NiagaraSprite"));
			const bool bIsNiagaraMesh = PsVertexFactory.Contains(TEXT("NiagaraMesh"));
			const bool bIsNiagaraRibbon = PsVertexFactory.Contains(TEXT("NiagaraRibbon"));
			const bool bIsCascadeBeam = PsVertexFactory.Contains(TEXT("ParticleBeam"));
			const bool bIsCascadeParticle = PsVertexFactory.Contains(TEXT("ParticleSprite")) ||
				PsVertexFactory.Contains(TEXT("GPUSprite")) || PsVertexFactory.Contains(TEXT("MeshParticle"));

			bool bHasTexCoord0Sig = false;
			bool bHasColor1Sig = false;
			{
				bool bScanSig = false;
				for (const FString& RawLine : Lines)
				{
					FString L = RawLine.TrimStartAndEnd();
					if (L.Contains(TEXT("Input signature:"))) { bScanSig = true; continue; }
					if (L.Contains(TEXT("Output signature:"))) { bScanSig = false; continue; }
					if (bScanSig && L.StartsWith(TEXT("//")))
					{
						TArray<FString> Cols;
						L.Mid(2).TrimStartAndEnd().ParseIntoArrayWS(Cols);
						if (Cols.Num() >= 5 && Cols[3].IsNumeric())
						{
							const int32 SIdx = FCString::Atoi(*Cols[1]);
							if (Cols[0].Equals(TEXT("TEXCOORD")) && SIdx == 0) bHasTexCoord0Sig = true;
							else if (Cols[0].Equals(TEXT("COLOR")) && SIdx == 1) bHasColor1Sig = true;
						}
					}
				}
			}

			for (const FString& RawLine : Lines)
			{
				FString Line = RawLine.TrimStartAndEnd();
				if (Line.StartsWith(TEXT("ue uniformBuffer View cb=")))
				{
					ParsedViewCb = FCString::Atoi(*Line.Mid(25));
				}
				else if (Line.StartsWith(TEXT("ue uniformBuffer NiagaraMeshVF cb=")))
				{
					NiagaraVfCbPrefix = FString::Printf(TEXT("cb%d"), FCString::Atoi(*Line.Mid(34)));
				}
				else if (Line.StartsWith(TEXT("dcl_constantbuffer CB")))
				{
					int32 Idx = FCString::Atoi(*Line.Mid(21));
					if (Idx > MaxCbIndex) MaxCbIndex = Idx;
				}
				else if (Line.StartsWith(TEXT("dcl_output o3")))
				{
					bIsDeferredGBuffer = true;
				}
				else if (Line.StartsWith(TEXT("dcl_resource_structured t0")))
				{
					FirstMaterialTexSlot = 1;
				}
				else if (Line.Contains(TEXT("Input signature:")))
				{
					bInInputSig = true;
					continue;
				}
				else if (Line.Contains(TEXT("Output signature:")))
				{
					bInInputSig = false;
					continue;
				}

				if (bInInputSig && Line.StartsWith(TEXT("//")))
				{
					FString Body = Line.Mid(2).TrimStartAndEnd();
					TArray<FString> Cols;
					Body.ParseIntoArrayWS(Cols);
					// Format: Name Index Mask Register SysValue Format [Used]
					if (Cols.Num() >= 5 && Cols[3].IsNumeric())
					{
						const FString SemName = Cols[0];
						const int32 SemIdx = FCString::Atoi(*Cols[1]);
						const FString RegName = FString::Printf(TEXT("v%d"), FCString::Atoi(*Cols[3]));

						if (SemName.Equals(TEXT("SV_Position"), ESearchCase::IgnoreCase))
						{
							InputSemantics.Add(RegName, EInputSemantic::SvPosition);
							SvPosReg = RegName;
						}
						else if (SemName.Equals(TEXT("SV_IsFrontFace"), ESearchCase::IgnoreCase))
						{
							InputSemantics.Add(RegName, EInputSemantic::IsFrontFace);
						}
						else if (SemName.Equals(TEXT("PRIMITIVE_ID"), ESearchCase::IgnoreCase))
						{
							InputSemantics.Add(RegName, EInputSemantic::Boilerplate);
							PrimIdRegs.Add(RegName);
						}
						else if ((SemName.Equals(TEXT("TEXCOORD")) && SemIdx == 10) || SemName.Equals(TEXT("TANGENTX")))
						{
							InputSemantics.Add(RegName, EInputSemantic::VertexTangentWS);
						}
						else if ((SemName.Equals(TEXT("TEXCOORD")) && SemIdx == 11) || SemName.Equals(TEXT("TANGENTZ")))
						{
							InputSemantics.Add(RegName, EInputSemantic::VertexNormalWS);
						}
						else if (SemName.Equals(TEXT("PARTICLE_DYNAMIC_PARAM")))
						{
							InputSemantics.Add(RegName, EInputSemantic::DynamicParameter);
							InputDynParamIndex.Add(RegName, SemIdx);
						}
						else if (bIsNiagaraSprite && SemName.Equals(TEXT("TEXCOORD")) && SemIdx == 0)
						{
							InputSemantics.Add(RegName, EInputSemantic::ParticleColor);
						}
						else if (bIsNiagaraSprite && SemName.Equals(TEXT("TEXCOORD")) && SemIdx == 1)
						{
							InputSemantics.Add(RegName, EInputSemantic::TexCoord0);
						}
						else if (bIsNiagaraMesh && !bHasTexCoord0Sig && SemName.Equals(TEXT("TEXCOORD")) && SemIdx == 1)
						{
							InputSemantics.Add(RegName, EInputSemantic::TexCoord0);
						}
						else if (bIsNiagaraMesh && !bHasTexCoord0Sig && SemName.Equals(TEXT("TEXCOORD")) && SemIdx == 2)
						{
							InputSemantics.Add(RegName, EInputSemantic::TexCoord2);
						}
						else if (bIsCascadeBeam && SemName.Equals(TEXT("TEXCOORD")) && SemIdx == 2)
						{
							InputSemantics.Add(RegName, EInputSemantic::TexCoord0);
						}
						else if (bIsCascadeBeam && SemName.Equals(TEXT("TEXCOORD")) && SemIdx == 3)
						{
							InputSemantics.Add(RegName, EInputSemantic::TexCoord2);
						}
						else if (bIsCascadeParticle && !bHasColor1Sig && SemName.Equals(TEXT("TEXCOORD")) && SemIdx == 5)
						{
							InputSemantics.Add(RegName, EInputSemantic::ParticleColor);
						}
						else if (SemName.Equals(TEXT("TEXCOORD")) && SemIdx == 7)
						{
							InputSemantics.Add(RegName, EInputSemantic::VertexFog);
						}
						else if (SemName.Equals(TEXT("TEXCOORD")) && SemIdx == 9)
						{
							InputSemantics.Add(RegName, EInputSemantic::TranslatedWorldPos);
						}
						else if (SemName.Equals(TEXT("PARTICLE_SUBUVS")))
						{
							InputSemantics.Add(RegName, EInputSemantic::TexCoord0);
						}
						else if (SemName.Equals(TEXT("PARTICLE_RANDOM")))
						{
							InputSemantics.Add(RegName, EInputSemantic::ParticleRandom);
						}
						else if (SemName.Equals(TEXT("PARTICLE_TIME")))
						{
							InputSemantics.Add(RegName, EInputSemantic::ParticleTime);
						}
						else if (SemName.Equals(TEXT("PARTICLE_POSITION")))
						{
							InputSemantics.Add(RegName, EInputSemantic::ParticlePosition);
						}
						else if (SemName.Equals(TEXT("PARTICLE_SIZE")))
						{
							InputSemantics.Add(RegName, EInputSemantic::ParticleSize);
						}
						else if (SemName.Equals(TEXT("PARTICLE_VELOCITY")))
						{
							InputSemantics.Add(RegName, EInputSemantic::ParticleVelocity);
						}
						else if (bIsNiagaraRibbon && SemName.Equals(TEXT("TEXCOORD")) && SemIdx == 2)
						{
							InputSemantics.Add(RegName, EInputSemantic::ParticleColor);
						}
						else if (bIsNiagaraRibbon && SemName.Equals(TEXT("TEXCOORD")) && SemIdx == 3)
						{
							InputSemantics.Add(RegName, EInputSemantic::TexCoord0);
						}
						else if (SemName.Equals(TEXT("TEXCOORD")) && SemIdx == 0)
						{
							InputSemantics.Add(RegName, EInputSemantic::TexCoord0);
						}
						else if (SemName.Equals(TEXT("TEXCOORD")) && SemIdx == 1)
						{
							// In TSlateMaterialShaderPSDefault (MD_UI), TEXCOORD1 (v4) carries SLATE_UV0 (.xy -> TexCoord1) and SLATE_UV1 (.zw -> TexCoord2)
							if (Material && Material->MaterialDomain == MD_UI)
								InputSemantics.Add(RegName, EInputSemantic::UiTexCoord1);
							else
								InputSemantics.Add(RegName, EInputSemantic::TexCoord2);
						}
						else if (SemName.Equals(TEXT("TEXCOORD")) && SemIdx == 2)
						{
							// In MD_UI, TEXCOORD2 (v5) carries UV2 (.xy) and UV3 (.zw)
							if (Material && Material->MaterialDomain == MD_UI)
								InputSemantics.Add(RegName, EInputSemantic::TexCoord2);
							else
								InputSemantics.Add(RegName, EInputSemantic::TexCoord4);
						}
						else if (SemName.Equals(TEXT("TEXCOORD")) && SemIdx == 3)
						{
							// In MD_UI, TEXCOORD3 (v6) carries UV4 (.xy) and UV5 (.zw)
							InputSemantics.Add(RegName, EInputSemantic::TexCoord4);
						}
						else if (SemName.Equals(TEXT("COLOR")) && SemIdx == 0)
						{
							InputSemantics.Add(RegName, EInputSemantic::VertexColor);
						}
						else if (SemName.Equals(TEXT("COLOR")) && SemIdx == 1)
						{
							InputSemantics.Add(RegName, EInputSemantic::ParticleColor);
						}
						else if (SemName.Equals(TEXT("COLOR")) && SemIdx >= 2 && SemIdx <= 5)
						{
							InputSemantics.Add(RegName, EInputSemantic::DynamicParameter);
							InputDynParamIndex.Add(RegName, SemIdx - 2);
						}
						else if (SemName.Equals(TEXT("ATTRIBUTE")) && SemIdx == 0)
						{
							InputSemantics.Add(RegName, EInputSemantic::LocalPosition);
						}
						else
						{
							InputSemantics.Add(RegName, EInputSemantic::Boilerplate);
						}
					}
				}
			}

			// Use exact View, Material & MPC CB slot indices from shader info when available
			if (PsViewCbSlot >= 0)
				ViewCbPrefix = FString::Printf(TEXT("cb%d"), PsViewCbSlot);
			else if (ParsedViewCb >= 0)
				ViewCbPrefix = FString::Printf(TEXT("cb%d"), ParsedViewCb);
			else
				ViewCbPrefix = TEXT("cb0");

			if (PsMaterialCbSlot >= 0)
				MaterialCbPrefix = FString::Printf(TEXT("cb%d"), PsMaterialCbSlot);
			else
				MaterialCbPrefix = FString::Printf(TEXT("cb%d"), MaxCbIndex);

			if (PsMpcCbSlot >= 0)
				MpcCbPrefix = FString::Printf(TEXT("cb%d"), PsMpcCbSlot);
		}

		void ParseAndBuild(const FString& Asm)
		{
			PowCondRegs.Empty();
			PowLogBases.Empty();
			CompareConds.Empty();
			PixelDepthCondReg.Empty();
			SvPosRectRegs.Empty();
			PixelDepthRegs.Empty();
			SceneDepthRegs.Empty();
			SceneDepthDiffRegs.Empty();
			SceneColorUvRegs.Empty();
			ClipScreenPosRegs.Empty();
			ClipScreenPosWRegs.Empty();
			PpDeviceZSamples.Empty();
			PpDeviceZMulZSamples.Empty();
			PpDeviceZAddZSamples.Empty();
			PpDeviceZInvZSamples.Empty();
			PpDeviceZTexReg.Empty();
			PpPrimaryDepthTexReg.Empty();
			EngineWorldNormalRawRegs.Empty();
			SkyViewTexRegs.Empty();
			bIsSingleLayerWater = (Material && Material->GetShadingModels().HasShadingModel(MSM_SingleLayerWater));
			CapturedSlwScattering = FExprPin();
			CapturedSlwAbsorption = FExprPin();
			CapturedSlwPhaseG = FExprPin();
			CapturedSlwEmissive = FExprPin();
			SlwExtScatMap.Empty();
			SlwExtAbsMap.Empty();
			SlwHgPhaseRegs.Empty();
			SlwPhaseGArgMap.Empty();
			CachedViewSizeProp = nullptr;
			CachedSkyLightDir0 = nullptr;
			CachedSkyViewLum = nullptr;
			CachedSkyGroundLum0 = nullptr;
			CachedSkyDiskLum0 = nullptr;
			SkyDiskTestRegs.Empty();
			MacroUvOffsetRegs.Empty();
			PrimStructRowOffsets.Empty();
			RvtSamples.Empty();
			RvtTexIdxToSampleIdx.Empty();
			RvtUvSampleMap.Empty();
			RvtPageTableMap.Empty();
			RvtNormalXyRawMap.Empty();
			RvtNormalSignZRawMap.Empty();
			RvtUnpackedNormXyMap.Empty();
			RvtNormalSignZScaledMap.Empty();
			RvtNormalDot2Map.Empty();
			RvtNormalSqrtZMap.Empty();
			RvtYCoCgCoRawMap.Empty();
			RvtYCoCgCgRawMap.Empty();
			RvtYCoCgScaleRawMap.Empty();
			RvtYCoCgScaleDenomMap.Empty();
			RvtYCoCgScaleMap.Empty();
			RvtYCoCgShiftedCoMap.Empty();
			RvtYCoCgShiftedCgMap.Empty();
			RvtYCoCgLinearMap.Empty();
			CachedTexCoords.Empty();
			CachedDynamicParams.Empty();
			CachedVertexColor = nullptr;
			CachedVertexNormalWS = nullptr;
			CachedVertexTangentWS = nullptr;
			CachedTwoSidedSign = nullptr;
			CachedScreenPos = nullptr;
			CachedObjectPos = FExprPin();
			TranslatedWorldPosReg.Empty();
			TranslatedWorldPosMask.Empty();
			CameraVecRsqReg.Empty();
			bSawSceneDepthSample = false;
			GraphYOffset = 0;
			bInVertexShader = false;

			TArray<FString> Lines;
			Asm.ParseIntoArrayLines(Lines, true);
			ParseHeaderAndSignature(Lines);

			TArray<FDxbcInstruction> Insts;
			PreprocessAsmLines(Lines, false, Insts);

			TArray<FBranchFrame> BranchStack;
			FExprPin UnusedWpoPin;
			int32 LastSlwEndifIdx = -100;
			FString SlwElseZeroBase;

			// 2. Walk instructions with exact UE FHLSLMaterialTranslator idiom reversal
			for (int32 i = 0; i < Insts.Num(); ++i)
			{
				const FDxbcInstruction& Inst = Insts[i];
				if (Inst.OpCode == TEXT("if_nz") || Inst.OpCode == TEXT("if_z"))
				{
					PushBranchFrame(Inst, BranchStack);
					continue;
				}
				if (Inst.OpCode == TEXT("else"))
				{
					FlipBranchFrameToElse(BranchStack, UnusedWpoPin);
					SlwElseZeroBase.Empty();
					continue;
				}
				if (Inst.OpCode == TEXT("endif"))
				{
					PopAndMergeBranchFrame(BranchStack, UnusedWpoPin);
					LastSlwEndifIdx = i;
					continue;
				}
				if (Inst.Args.Num() < 2 && Inst.OpCode != TEXT("discard_nz") && Inst.OpCode != TEXT("discard_z")) continue;
				SetActiveInst(Inst);

				if (bIsSingleLayerWater && Inst.OpCode == TEXT("mov") && Inst.Args.Num() >= 2 && IsAllZeroLit(Inst.Args[1]))
				{
					FString ZBase, ZMask;
					SplitRegSwizzle(Inst.Args[0], ZBase, ZMask);
					if (ZMask.Len() >= 3) SlwElseZeroBase = ZBase;
				}

				// MD_LightFunction: FLightFunctionPS computes LightFunctionUV in r0.xy[zw] via mad(..., 0.5, 0.5) + movc -> TexCoord0!
				if (Material && Material->MaterialDomain == MD_LightFunction &&
					Inst.OpCode == TEXT("movc") && Inst.Args.Num() >= 4 &&
					(CurrentDstMask.Equals(TEXT("xy")) || CurrentDstMask.Equals(TEXT("xyz")) || CurrentDstMask.Equals(TEXT("xyzw"))) &&
					i > 0 && Insts[i - 1].OpCode == TEXT("mad") && Insts[i - 1].Args.Num() >= 4 &&
					Insts[i - 1].Args[2].Contains(TEXT("0.500000")) && Insts[i - 1].Args[3].Contains(TEXT("0.500000")))
				{
					FExprPin TC0 = GetOrSpawnTexCoord(0);
					FString DstBase, DstMask;
					SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
					SetReg(DstBase + TEXT(".xy"), TC0);
					if (CurrentDstMask.Len() > 2)
						SetReg(DstBase + TEXT(".zw"), TC0);
					continue;
				}

				// Global Fix #1: UE SvPosition -> TranslatedWorldPosition -> AbsoluteWorldPosition
				//   add r1.xyzw, r1.xyzw, cb0[47].xyzw
				//   div r1.xyz, r1.xyzx, r1.wwww
				//   add r2.xyz, r1.xyzx, -cb0[70].xyzx  (PreViewTranslation) -> WorldPosition!
				if (Inst.OpCode == TEXT("div") && Inst.Args.Num() >= 3 &&
					Inst.Args[2].EndsWith(TEXT(".wwww")) &&
					i > 0 && Insts[i - 1].OpCode == TEXT("add") && Insts[i - 1].Args.Num() >= 3 &&
					(Insts[i - 1].Args[1].Contains(ViewCbPrefix + TEXT("[47]")) || Insts[i - 1].Args[2].Contains(ViewCbPrefix + TEXT("[47]"))))
				{
					FString Base, Swiz;
					SplitRegSwizzle(Inst.Args[0], Base, Swiz);
					FExprPin Bp; Bp.bIsBoilerplate = true;
					SetReg(Inst.Args[0], Bp);
					TranslatedWorldPosReg = Base;
					TranslatedWorldPosMask = Swiz.IsEmpty() ? TEXT("xyz") : Swiz;
					continue;
				}
				if (Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3 &&
					Inst.Args[2].Contains(ViewCbPrefix + TEXT("[70]")) &&
					!TranslatedWorldPosReg.IsEmpty())
				{
					FString Src1Base, Src1Swiz;
					SplitRegSwizzle(Inst.Args[1], Src1Base, Src1Swiz);
					if (Src1Base.Equals(TranslatedWorldPosReg))
					{
						// Demote UE5 LWC FWSVector3 WorldPosition -> float3 so SM6 never hits LWC mismatch
						if (!CachedWorldPos) CachedWorldPos = Spawn<UMaterialExpressionWorldPosition>(8);
						FExprPin WPosPin = MakeDemotedWS(CachedWorldPos, 7);
						FString B70, S70;
						SplitRegSwizzle(Inst.Args[2], B70, S70);
						FString Eff70 = RemapSwizzleThroughMask(ComputeEffectiveSwizzle(S70, false), TranslatedWorldPosMask);
						if (!Eff70.IsEmpty() && !Eff70.Equals(TEXT("xyz")))
							WPosPin = ApplyMask(WPosPin, Eff70, true);
						SetReg(Inst.Args[0], WPosPin);
						continue;
					}
				}

				// Global Fix #1b: MD_DeferredDecal OSPosition = [-1, 1] (`div rX.xyz, rX.xyzx, rX.wwww` before box-clip discard_nz)
				// DeferredDecal.usf: DecalVector = OSPosition * 0.5 + 0.5, SwizzlePos = DecalVector.zyx, UV = SwizzlePos.xy
				// So OSPosition.y = TexCoord0.v * 2 - 1, OSPosition.z = TexCoord0.u * 2 - 1, OSPosition.x = 0.0
				if (Material && Material->MaterialDomain == MD_DeferredDecal &&
					Inst.OpCode == TEXT("div") && Inst.Args.Num() >= 3 &&
					CurrentDstMask.Equals(TEXT("xyz")) && Inst.Args[2].EndsWith(TEXT(".wwww")))
				{
					FString BaseD, SwD, Base1, Sw1, Base2, Sw2;
					SplitRegSwizzle(Inst.Args[0], BaseD, SwD);
					SplitRegSwizzle(Inst.Args[1], Base1, Sw1);
					SplitRegSwizzle(Inst.Args[2], Base2, Sw2);
					if (BaseD.Equals(Base1, ESearchCase::IgnoreCase) && BaseD.Equals(Base2, ESearchCase::IgnoreCase))
					{
						bool bHasBoxClip = false;
						for (int32 la = i + 1; la < FMath::Min(Insts.Num(), i + 12); ++la)
						{
							if (Insts[la].OpCode == TEXT("discard_nz")) { bHasBoxClip = true; break; }
						}
						if (bHasBoxClip)
						{
							FExprPin TC0 = GetOrSpawnTexCoord(0);
							auto ToSigned = [&](const FExprPin& UVLane) -> FExprPin
							{
								const int32 D = FMath::Max(0, UVLane.Depth - 1);
								UMaterialExpressionMultiply* Mul2 = Spawn<UMaterialExpressionMultiply>(D);
								ConnectSmart(UVLane.Expr, UVLane.OutputPin, Mul2, TEXT("A"));
								ConnectSmart(MakeConst(2.0f, D).Expr, TEXT(""), Mul2, TEXT("B"));
								UMaterialExpressionAdd* Sub1 = Spawn<UMaterialExpressionAdd>(FMath::Max(0, D - 1));
								ConnectSmart(Mul2, TEXT(""), Sub1, TEXT("A"));
								ConnectSmart(MakeConst(-1.0f, FMath::Max(0, D - 1)).Expr, TEXT(""), Sub1, TEXT("B"));
								return { Sub1, TEXT(""), 1, FMath::Max(0, D - 1), false };
							};
							FExprPin OsY = ToSigned(ApplyMask(TC0, TEXT("y"), false));
							FExprPin OsZ = ToSigned(ApplyMask(TC0, TEXT("x"), false));
							FExprPin OsPos = CombinePins(CombinePins(MakeConst(0.0f, 7), OsY), OsZ);
							SetReg(Inst.Args[0], OsPos);
							continue;
						}
					}
				}

				// ScreenPosition: PixelPosition (add dst, vSvPos, -View[129]) & ViewSize AspectRatio (div View[130].x, View[130].y)
				if (Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3 && !SvPosReg.IsEmpty())
				{
					FString Base1, Sw1, Base2, Sw2;
					SplitRegSwizzle(Inst.Args[1], Base1, Sw1);
					SplitRegSwizzle(Inst.Args[2], Base2, Sw2);
					const bool bSvPos129 =
						(Base1.Equals(SvPosReg, ESearchCase::IgnoreCase) && !Inst.Args[1].StartsWith(TEXT("-")) && (Inst.Args[2].Contains(ViewCbPrefix + TEXT("[129]")) || Material->MaterialDomain == MD_PostProcess)) ||
						(Base2.Equals(SvPosReg, ESearchCase::IgnoreCase) && !Inst.Args[2].StartsWith(TEXT("-")) && (Inst.Args[1].Contains(ViewCbPrefix + TEXT("[129]")) || Material->MaterialDomain == MD_PostProcess));
					if (bSvPos129)
					{
						if (!CachedScreenPos) CachedScreenPos = SpawnByClassPath(TEXT("/Script/Engine.MaterialExpressionScreenPosition"), 7);
						FExprPin PixPin = { CachedScreenPos, TEXT("PixelPosition"), 2, 7, false };
						if (CurrentDstMask.Len() == 1 && !Inst.Args[1].StartsWith(TEXT("-")))
							PixPin = ApplyMask(PixPin, Sw1.IsEmpty() ? CurrentDstMask : ComputeEffectiveSwizzle(Sw1, false), true);
						SetReg(Inst.Args[0], PixPin);
						AddTrackedReg(SvPosRectRegs, Inst.Args[0]);
						continue;
					}
				}
				if (Inst.OpCode == TEXT("div") && Inst.Args.Num() >= 3 &&
					Inst.Args[1].StartsWith(ViewCbPrefix + TEXT("[130]")) &&
					Inst.Args[2].StartsWith(ViewCbPrefix + TEXT("[130]")))
				{
					SetReg(Inst.Args[0], MakeConst(1.777778f, 7));
					continue;
				}

				// ScreenPosition ViewportUV (mul / mad <SvPosRectReg>, <ViewCb>[130].zw [, offset])
				if ((Inst.OpCode == TEXT("mul") || Inst.OpCode == TEXT("mad")) && Inst.Args.Num() >= 3)
				{
					const bool bArg1Rect = IsTrackedReg(SvPosRectRegs, Inst.Args[1]);
					const bool bArg2Rect = IsTrackedReg(SvPosRectRegs, Inst.Args[2]);
					const bool bArg1Cb130 = Inst.Args[1].StartsWith(ViewCbPrefix + TEXT("[130]")) ||
						(Material && Material->MaterialDomain == MD_PostProcess && Inst.Args[1].StartsWith(TEXT("cb0[38]")));
					const bool bArg2Cb130 = Inst.Args[2].StartsWith(ViewCbPrefix + TEXT("[130]")) ||
						(Material && Material->MaterialDomain == MD_PostProcess && Inst.Args[2].StartsWith(TEXT("cb0[38]")));
					if ((bArg1Rect && bArg2Cb130) || (bArg2Rect && bArg1Cb130))
					{
						const FString& RectOp = bArg1Rect ? Inst.Args[1] : Inst.Args[2];
						const FString& CbOp = bArg1Rect ? Inst.Args[2] : Inst.Args[1];
						const bool bNegRect = RectOp.StartsWith(TEXT("-"));
						FString CbBase, CbSwiz;
						SplitRegSwizzle(CbOp, CbBase, CbSwiz);
						FString CbEff = ComputeEffectiveSwizzle(CbSwiz.IsEmpty() ? TEXT("zw") : CbSwiz, false);
						bool bValidInvViewSize = !CbEff.IsEmpty();
						FString UvSwiz;
						for (int32 k = 0; k < CbEff.Len(); ++k)
						{
							if (CbEff[k] == TEXT('z')) UvSwiz.AppendChar(TEXT('x'));
							else if (CbEff[k] == TEXT('w')) UvSwiz.AppendChar(TEXT('y'));
							else { bValidInvViewSize = false; break; }
						}
						if (bValidInvViewSize)
						{
							if (!CachedScreenPos) CachedScreenPos = SpawnByClassPath(TEXT("/Script/Engine.MaterialExpressionScreenPosition"), 7);
							FExprPin UvPin = { CachedScreenPos, TEXT("ViewportUV"), 2, 7, false };
							if (!UvSwiz.Equals(TEXT("xy")))
								UvPin = ApplyMask(UvPin, UvSwiz, true);
							if (Inst.OpCode == TEXT("mad") && Inst.Args.Num() >= 4)
							{
								float AddLit = 0.0f;
								if (bNegRect && TryParseSingleLiteral(Inst.Args[3], AddLit) && FMath::IsNearlyEqual(AddLit, 1.0f, 0.001f))
								{
									const int32 Do = FMath::Max(0, UvPin.Depth - 1);
									UMaterialExpressionOneMinus* OneMinus = Spawn<UMaterialExpressionOneMinus>(Do);
									ConnectSmart(UvPin.Expr, UvPin.OutputPin, OneMinus, TEXT(""));
									UvPin = { OneMinus, TEXT(""), UvPin.NumChannels, Do, false };
								}
								else
								{
									if (bNegRect)
									{
										const int32 Dn = FMath::Max(0, UvPin.Depth - 1);
										UMaterialExpressionMultiply* Neg = Spawn<UMaterialExpressionMultiply>(Dn);
										if (Neg) Neg->ConstB = -1.0f;
										ConnectSmart(UvPin.Expr, UvPin.OutputPin, Neg, TEXT("A"));
										UvPin = { Neg, TEXT(""), UvPin.NumChannels, Dn, false };
									}
									FExprPin AddOp = ResolveOperand(Inst.Args[3]);
									if (AddOp.IsValid())
									{
										MatchBinaryChannels(UvPin, AddOp);
										const int32 Da = FMath::Max(0, FMath::Min(UvPin.Depth, AddOp.Depth) - 1);
										UMaterialExpressionAdd* AddN = Spawn<UMaterialExpressionAdd>(Da);
										ConnectSmart(UvPin.Expr, UvPin.OutputPin, AddN, TEXT("A"));
										ConnectSmart(AddOp.Expr, AddOp.OutputPin, AddN, TEXT("B"));
										UvPin = { AddN, TEXT(""), FMath::Max(UvPin.NumChannels, AddOp.NumChannels), Da, false };
									}
								}
							}
							else if (bNegRect)
							{
								const int32 Dn = FMath::Max(0, UvPin.Depth - 1);
								UMaterialExpressionMultiply* Neg = Spawn<UMaterialExpressionMultiply>(Dn);
								if (Neg) Neg->ConstB = -1.0f;
								ConnectSmart(UvPin.Expr, UvPin.OutputPin, Neg, TEXT("A"));
								UvPin = { Neg, TEXT(""), UvPin.NumChannels, Dn, false };
							}
							SetReg(Inst.Args[0], UvPin);
							continue;
						}
					}
				}

				// Clip-space SvPositionToScreenPosition uses vSvPos.w: preserve ViewportUV-0.5 across (src * vSvPos.w) / vSvPos.w
				if (Inst.OpCode == TEXT("mul") && Inst.Args.Num() >= 3 && !SvPosReg.IsEmpty())
				{
					FString Base1, Sw1, Base2, Sw2;
					SplitRegSwizzle(Inst.Args[1], Base1, Sw1);
					SplitRegSwizzle(Inst.Args[2], Base2, Sw2);
					const bool b1Sv = Base1.Equals(SvPosReg, ESearchCase::IgnoreCase);
					const bool b2Sv = Base2.Equals(SvPosReg, ESearchCase::IgnoreCase);
					if (b1Sv || b2Sv)
					{
						FExprPin OtherPin = ResolveOperand(b1Sv ? Inst.Args[2] : Inst.Args[1]);
						if (OtherPin.IsValid() && !OtherPin.bIsBoilerplate)
						{
							SetReg(Inst.Args[0], OtherPin);
							AddTrackedReg(ClipScreenPosRegs, Inst.Args[0]);
						}
						else
						{
							FExprPin Bp; Bp.bIsBoilerplate = true;
							SetReg(Inst.Args[0], Bp);
						}
						continue;
					}
				}

				// Global Fix #2: UE CameraVectorWS = normalize(-TranslatedWorldPosition)
				//   dp3 r1.z, -r1.xyzx, -r1.xyzx
				//   rsq r1.z, r1.z
				//   mad/mul dst, -TWP, Rsq [, Offset]  (or Rsq, -TWP)
				if (Inst.OpCode == TEXT("dp3") && Inst.Args.Num() >= 3 &&
					!TranslatedWorldPosReg.IsEmpty() &&
					Inst.Args[1].StartsWith(FString::Printf(TEXT("-%s"), *TranslatedWorldPosReg)) &&
					i + 1 < Insts.Num() && Insts[i + 1].OpCode == TEXT("rsq"))
				{
					CameraVecRsqReg = Insts[i + 1].Args[0];
					FString RsqMask;
					SplitRegSwizzle(Insts[i + 1].Args[0], CameraVecRsqBase, RsqMask);
					CameraVecRsqLane = RsqMask.IsEmpty() ? TEXT('w') : RsqMask[0];
					i += 1;
					continue;
				}
				if ((Inst.OpCode == TEXT("mad") || Inst.OpCode == TEXT("mul")) && Inst.Args.Num() >= 3 &&
					!TranslatedWorldPosReg.IsEmpty() && !CameraVecRsqReg.IsEmpty())
				{
					const FString NegTwpPrefix = FString::Printf(TEXT("-%s"), *TranslatedWorldPosReg);
					const bool bArg1NegTwp = Inst.Args[1].StartsWith(NegTwpPrefix);
					const bool bArg2NegTwp = Inst.Args[2].StartsWith(NegTwpPrefix);
					const FString& OtherArg = bArg1NegTwp ? Inst.Args[2] : Inst.Args[1];
					FString OtherBase, OtherSwiz;
					SplitRegSwizzle(OtherArg, OtherBase, OtherSwiz);
					const bool bOtherIsRsq = OtherArg.StartsWith(CameraVecRsqReg) ||
						(OtherBase.Equals(CameraVecRsqBase) && (OtherSwiz.IsEmpty() || OtherSwiz.Contains(FString::Chr(CameraVecRsqLane))));
					if ((bArg1NegTwp || bArg2NegTwp) && bOtherIsRsq)
					{
						if (!CachedCameraVec) CachedCameraVec = Spawn<UMaterialExpressionCameraVectorWS>(7);
						FExprPin CamPin = { CachedCameraVec, TEXT(""), 3, 7, false };
						const FString& TwpOp = bArg1NegTwp ? Inst.Args[1] : Inst.Args[2];
						FString TwpBase, TwpSwiz;
						SplitRegSwizzle(TwpOp.Mid(1), TwpBase, TwpSwiz);
						FString TwpEff = RemapSwizzleThroughMask(ComputeEffectiveSwizzle(TwpSwiz, false), TranslatedWorldPosMask);
						if (!TwpEff.IsEmpty() && !TwpEff.Equals(TEXT("xyz")))
							CamPin = ApplyMask(CamPin, TwpEff, true);
						else if (CurrentDstMask.Len() > 0 && CurrentDstMask.Len() < 3 && (TranslatedWorldPosMask.IsEmpty() || TranslatedWorldPosMask.Equals(TEXT("xyz"))))
							CamPin = ApplyMask(CamPin, CurrentDstMask, true);

						if (Inst.OpCode == TEXT("mad") && Inst.Args.Num() >= 4)
						{
							FExprPin Off = ResolveOperand(Inst.Args[3]);
							if (Off.IsValid())
							{
								MatchBinaryChannels(CamPin, Off);
								UMaterialExpressionAdd* AddNode = Spawn<UMaterialExpressionAdd>(6);
								ConnectSmart(CamPin.Expr, CamPin.OutputPin, AddNode, TEXT("A"));
								ConnectSmart(Off.Expr, Off.OutputPin, AddNode, TEXT("B"));
								CamPin = { AddNode, TEXT(""), FMath::Max(CamPin.NumChannels, Off.NumChannels), 6, false };
							}
						}
						SetReg(Inst.Args[0], CamPin);
						CameraVecRsqReg.Empty();
						CameraVecRsqBase.Empty();
						continue;
					}
				}

				// PS Primitive structured buffer indexing (LocalToWorld basis / ObjectPositionWS / DeterminantSign)
				if (Inst.OpCode == TEXT("imul") && Inst.Args.Num() >= 4 && Inst.Args[0].Equals(TEXT("null"), ESearchCase::IgnoreCase))
				{
					FString SrcBase, SrcSwiz;
					SplitRegSwizzle(Inst.Args[2], SrcBase, SrcSwiz);
					if (PrimIdRegs.Contains(SrcBase))
					{
						FString DstBase, DstMask;
						SplitRegSwizzle(Inst.Args[1], DstBase, DstMask);
						if (!DstBase.IsEmpty())
						{
							if (DstMask.IsEmpty())
								PrimStructRowOffsets.Add(DstBase, 0);
							else
								for (int32 k = 0; k < DstMask.Len(); ++k)
									PrimStructRowOffsets.Add(FString::Printf(TEXT("%s.%c"), *DstBase, DstMask[k]), 0);
						}
					}
					continue;
				}
				if (Inst.OpCode == TEXT("imad") && Inst.Args.Num() >= 4)
				{
					FString SrcBase, SrcSwiz;
					SplitRegSwizzle(Inst.Args[1], SrcBase, SrcSwiz);
					if (PrimIdRegs.Contains(SrcBase))
					{
						FString DstBase, DstMask;
						SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
						FString Trim = Inst.Args[3].TrimStartAndEnd();
						TArray<int32> OffVals;
						if (Trim.StartsWith(TEXT("l(")) && Trim.EndsWith(TEXT(")")))
						{
							TArray<FString> Parts;
							Trim.Mid(2, Trim.Len() - 3).ParseIntoArray(Parts, TEXT(","), true);
							for (const FString& P : Parts) OffVals.Add(FCString::Atoi(*P.TrimStartAndEnd()));
						}
						if (OffVals.Num() == 4 && !DstMask.IsEmpty() && !DstMask.Equals(TEXT("xyzw")))
						{
							for (int32 k = 0; k < DstMask.Len(); ++k)
							{
								const int32 LaneIdx = SwizzleCharToIndex(DstMask[k]);
								PrimStructRowOffsets.Add(FString::Printf(TEXT("%s.%c"), *DstBase, DstMask[k]), OffVals.IsValidIndex(LaneIdx) ? OffVals[LaneIdx] : 0);
							}
						}
						else if (OffVals.Num() >= 1)
						{
							if (DstMask.IsEmpty())
								PrimStructRowOffsets.Add(DstBase, OffVals[0]);
							else
								for (int32 k = 0; k < DstMask.Len(); ++k)
									PrimStructRowOffsets.Add(FString::Printf(TEXT("%s.%c"), *DstBase, DstMask[k]), OffVals[FMath::Min(k, OffVals.Num() - 1)]);
						}
					}
					continue;
				}
				if (Inst.OpCode == TEXT("ld_structured_indexable") && Inst.Args.Num() >= 4)
				{
					FString IdxBase, IdxSwiz;
					SplitRegSwizzle(Inst.Args[1], IdxBase, IdxSwiz);
					FString IdxEff = ComputeEffectiveSwizzle(IdxSwiz, true);
					int32 RowOff = -1;
					if (const int32* ExactOff = PrimStructRowOffsets.Find(Inst.Args[1])) RowOff = *ExactOff;
					else if (!IdxEff.IsEmpty())
					{
						if (const int32* LaneOff = PrimStructRowOffsets.Find(FString::Printf(TEXT("%s.%c"), *IdxBase, IdxEff[0])))
							RowOff = *LaneOff;
					}
					if (RowOff < 0)
					{
						if (const int32* BaseOff = PrimStructRowOffsets.Find(IdxBase)) RowOff = *BaseOff;
					}

					int32 ByteOffComp = 0;
					{
						FString ByteArg = Inst.Args[2].TrimStartAndEnd();
						if (ByteArg.StartsWith(TEXT("l(")) && ByteArg.EndsWith(TEXT(")")))
							ByteOffComp = FMath::Clamp(FCString::Atoi(*ByteArg.Mid(2, ByteArg.Len() - 3)) / 4, 0, 3);
					}
					{
						FString LDstBase, LDstMask;
						SplitRegSwizzle(Inst.Args[0], LDstBase, LDstMask);
						const FString ClrMask = LDstMask.IsEmpty() ? FString(TEXT("xyzw")) : LDstMask;
						for (int32 ci = 0; ci < ClrMask.Len(); ++ci)
							PrimStructRowOffsets.Remove(FString::Printf(TEXT("%s.%c"), *LDstBase, ClrMask[ci]));
					}

					if ((RowOff >= 0 && RowOff <= 2) || (RowOff >= 6 && RowOff <= 8))
					{
						const int32 Axis = (RowOff >= 6) ? (RowOff - 6) : RowOff;
						UMaterialExpressionConstant3Vector* Basis = Spawn<UMaterialExpressionConstant3Vector>(8);
						if (Basis)
							Basis->Constant = (Axis == 0) ? FLinearColor(1, 0, 0, 1) : (Axis == 1) ? FLinearColor(0, 1, 0, 1) : FLinearColor(0, 0, 1, 1);
						UMaterialExpressionTransform* Xf = Spawn<UMaterialExpressionTransform>(7);
						if (Xf)
						{
							Xf->TransformSourceType = (RowOff >= 6) ? TRANSFORMSOURCE_World : TRANSFORMSOURCE_Local;
							Xf->TransformType = (RowOff >= 6) ? TRANSFORM_Local : TRANSFORM_World;
							ConnectSmart(Basis, TEXT(""), Xf, TEXT(""));
						}
						FExprPin BasisPin = { Xf ? static_cast<UMaterialExpression*>(Xf) : static_cast<UMaterialExpression*>(Basis), TEXT(""), 3, 7, false };
						if (!CurrentDstMask.IsEmpty() && CurrentDstMask.Len() < 3) BasisPin = ApplyMask(BasisPin, CurrentDstMask, true);
						SetReg(Inst.Args[0], BasisPin);
					}
					else if (RowOff == 3 || RowOff == 5 || RowOff == 18)
					{
						if (ByteOffComp == 3 && RowOff == 5)
						{
							UMaterialExpressionObjectRadius* ObjRad = Spawn<UMaterialExpressionObjectRadius>(7);
							SetReg(Inst.Args[0], { ObjRad, TEXT(""), 1, 7, false });
						}
						else
						{
							if (!CachedObjectPos.IsValid())
							{
								UMaterialExpressionObjectPositionWS* ObjPos = Spawn<UMaterialExpressionObjectPositionWS>(8);
								CachedObjectPos = MakeDemotedWS(ObjPos, 7);
							}
							FExprPin ObjPin = CachedObjectPos;
							if (ByteOffComp > 0 && ByteOffComp < 3)
							{
								const TCHAR CompCh[2] = { TEXT("xyz")[ByteOffComp], 0 };
								ObjPin = ApplyMask(ObjPin, CompCh, true);
							}
							else if (CurrentDstMask.Len() == 1)
							{
								ObjPin = ApplyMask(ObjPin, CurrentDstMask, true);
							}
							SetReg(Inst.Args[0], ObjPin);
						}
					}
					else if (RowOff >= 32 && RowOff <= 35 && (!Material || Material->MaterialDomain != MD_UI))
					{
						FString SrcBase, SrcSwiz;
						if (Inst.Args.Num() >= 4) SplitRegSwizzle(Inst.Args[3], SrcBase, SrcSwiz);
						if (SrcSwiz.IsEmpty()) SrcSwiz = TEXT("xyzw");
						FString LDstBase, LDstMask;
						SplitRegSwizzle(Inst.Args[0], LDstBase, LDstMask);
						const FString UseMask = LDstMask.IsEmpty() ? FString(TEXT("xyzw")) : LDstMask;
						auto GetOrMakeCpdPin = [&](int32 FloatIdx) -> FExprPin
						{
							const int32 ClampedIdx = FMath::Clamp(FloatIdx, 0, 35);
							const FString CacheKey = FString::Printf(TEXT("CPD_%d"), ClampedIdx);
							if (FExprPin* Existing = ParamCache.Find(CacheKey))
								return *Existing;
							UMaterialExpressionScalarParameter* CpdParam = Spawn<UMaterialExpressionScalarParameter>(7);
							if (CpdParam)
							{
								CpdParam->ParameterName = FName(*CacheKey);
								CpdParam->DefaultValue = 0.0f;
								CpdParam->bUseCustomPrimitiveData = true;
								CpdParam->PrimitiveDataIndex = static_cast<uint8>(ClampedIdx);
							}
							FExprPin Pin = { CpdParam, TEXT(""), 1, 7, false };
							ParamCache.Add(CacheKey, Pin);
							return Pin;
						};
						for (int32 ci = 0; ci < UseMask.Len(); ++ci)
						{
							const int32 DstLane = FMath::Clamp(SwizzleCharToIndex(UseMask[ci]), 0, 3);
							const TCHAR SwCh = SrcSwiz[FMath::Min(DstLane, SrcSwiz.Len() - 1)];
							const int32 SrcChan = FMath::Clamp(SwizzleCharToIndex(SwCh), 0, 3);
							const int32 FloatIdx = (RowOff - 32) * 4 + ByteOffComp + SrcChan;
							const FExprPin CpdPin = GetOrMakeCpdPin(FloatIdx);
							if (UseMask.Len() == 1)
								SetReg(Inst.Args[0], CpdPin);
							else
								SetReg(FString::Printf(TEXT("%s.%c"), *LDstBase, UseMask[ci]), CpdPin);
						}
					}
					else if (RowOff == 4)
					{
						SetReg(Inst.Args[0], MakeConst(1.0f, 7));
					}
					else if (RowOff == 20 || RowOff == 21)
					{
						UMaterialExpressionObjectOrientation* ObjOrient = Spawn<UMaterialExpressionObjectOrientation>(8);
						FExprPin OrientPin = { ObjOrient, TEXT(""), 3, 8, false };
						if (!CurrentDstMask.IsEmpty() && CurrentDstMask.Len() < 3)
							OrientPin = ApplyMask(OrientPin, CurrentDstMask, true);
						SetReg(Inst.Args[0], OrientPin);
					}
					else if (RowOff == 23 || RowOff == 24 || RowOff == 25 || RowOff == 26)
					{
						UMaterialExpressionPreSkinnedLocalBounds* BoundsNode = Spawn<UMaterialExpressionPreSkinnedLocalBounds>(8);
						const TCHAR* PinName = (RowOff == 23 || RowOff == 25) ? TEXT("Min") : TEXT("Max");
						FExprPin BoundsPin = { BoundsNode, PinName, 3, 8, false };
						if (!CurrentDstMask.IsEmpty() && CurrentDstMask.Len() < 3)
							BoundsPin = ApplyMask(BoundsPin, CurrentDstMask, true);
						SetReg(Inst.Args[0], BoundsPin);
					}
					else if (RowOff == 27 && ByteOffComp == 3)
					{
						UMaterialExpressionPerInstanceRandom* RandNode = Spawn<UMaterialExpressionPerInstanceRandom>(8);
						SetReg(Inst.Args[0], { RandNode, TEXT(""), 1, 8, false });
					}
					else if (CurrentDstMask.Len() >= 3)
					{
						if (!CachedObjectPos.IsValid())
						{
							UMaterialExpressionObjectPositionWS* ObjPos = Spawn<UMaterialExpressionObjectPositionWS>(8);
							CachedObjectPos = MakeDemotedWS(ObjPos, 7);
						}
						SetReg(Inst.Args[0], CachedObjectPos);
					}
					else
					{
						FExprPin Bp; Bp.bIsBoilerplate = true;
						SetReg(Inst.Args[0], Bp);
					}
					continue;
				}
				if (Inst.OpCode == TEXT("ld_indexable") && Inst.Args.Num() >= 3)
				{
					if (TryHandleRvtInstruction(Inst))
						continue;
					FExprPin Bp; Bp.bIsBoilerplate = true;
					SetReg(Inst.Args[0], Bp);
					continue;
				}
				if (TryHandleRvtInstruction(Inst))
					continue;

				// Idiom 1: UE FHLSLMaterialTranslator::DynamicParameter -> GetDynamicParameter(Parameters.Particle, Default, Index)
				//   and rT, NiagaraVF.DynamicParamMask, l(1)
				//   movc rT, rT, vColor2.<x|y|z|w>, l(DefaultVal)
				if (Inst.OpCode == TEXT("and") && Inst.Args.Num() >= 3 && i + 1 < Insts.Num() &&
					Insts[i + 1].OpCode == TEXT("movc") && Insts[i + 1].Args.Num() >= 4 &&
					!CurrentDstMask.Equals(TEXT("xyzw")))
				{
					FString DynBase, DynSwizzle;
					SplitRegSwizzle(Insts[i + 1].Args[2], DynBase, DynSwizzle);
					if (const EInputSemantic* Sem = InputSemantics.Find(DynBase); Sem && *Sem == EInputSemantic::DynamicParameter)
					{
						const FString NextCond = Insts[i + 1].Args[1];
						const FString AndDst = Inst.Args[0];
						FString AndBase, AndMask, NextCondBase, NextCondSwiz;
						SplitRegSwizzle(AndDst, AndBase, AndMask);
						SplitRegSwizzle(NextCond, NextCondBase, NextCondSwiz);
						if (AndBase.Equals(NextCondBase))
						{
							const int32* ParamIdxPtr = InputDynParamIndex.Find(DynBase);
							const int32 ParamIdx = ParamIdxPtr ? *ParamIdxPtr : 0;
							float DefaultVals[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
							TryParseLiteralArray4(Insts[i + 1].Args[3], DefaultVals);

							UMaterialExpressionDynamicParameter* DP = GetOrSpawnDynamicParam(ParamIdx);
							FString NextDstBase, NextDstMask;
							SplitRegSwizzle(Insts[i + 1].Args[0], NextDstBase, NextDstMask);
							if (NextDstMask.IsEmpty()) NextDstMask = TEXT("xyzw");

							FExprPin CombinedPin;
							for (int32 k = 0; k < NextDstMask.Len(); ++k)
							{
								const int32 CompIdx = SwizzleCharToIndex(NextDstMask[k]);
								TCHAR DynChar = TEXT('x');
								if (!DynSwizzle.IsEmpty())
									DynChar = (CompIdx < DynSwizzle.Len()) ? DynSwizzle[CompIdx] : DynSwizzle[0];
								const int32 DynIdx = (DynChar == TEXT('y')) ? 1 : (DynChar == TEXT('z')) ? 2 : (DynChar == TEXT('w')) ? 3 : 0;
								const float DefVal = DefaultVals[CompIdx];
								if (DP)
								{
									if (DynIdx == 0) DP->DefaultValue.R = DefVal;
									else if (DynIdx == 1) DP->DefaultValue.G = DefVal;
									else if (DynIdx == 2) DP->DefaultValue.B = DefVal;
									else if (DynIdx == 3) DP->DefaultValue.A = DefVal;
								}
								const FString PinName = DynamicParamPinForLane(DP, DynIdx);
								const FExprPin LanePin = { DP, PinName, 1, 4, false };
								CombinedPin = (k == 0) ? LanePin : CombinePins(CombinedPin, LanePin);
							}
							SetActiveInst(Insts[i + 1]);
							SetReg(Insts[i + 1].Args[0], CombinedPin);
							i += 1;
							continue;
						}
					}
				}

				// Idiom 2: UE FHLSLMaterialTranslator::Power -> PositiveClampedPow(Base, Exp)
				//   [optional max X, X, l(0.0)]
				//   ge rT, l(0.0), X ; log Y, X ; mul Y, Y, Exp ; exp Y, Y ; ... ; movc Dst, rT, l(0), ...
				if (Inst.OpCode == TEXT("max") && Inst.Args.Num() >= 3 && i + 1 < Insts.Num())
				{
					float ZeroLit = 1.0f;
					if (TryParseSingleLiteral(Inst.Args[2], ZeroLit) && FMath::IsNearlyZero(ZeroLit))
					{
						bool bFeedsPow = false;
						if (i + 4 < Insts.Num() &&
							Insts[i + 1].OpCode == TEXT("ge") &&
							Insts[i + 2].OpCode == TEXT("log") &&
							Insts[i + 3].OpCode == TEXT("mul") &&
							Insts[i + 4].OpCode == TEXT("exp"))
						{
							FString MaxDstBase, MaxDstSwiz;
							SplitRegSwizzle(Inst.Args[0], MaxDstBase, MaxDstSwiz);
							FString LogBase, LogSwiz;
							SplitRegSwizzle(Insts[i + 2].Args.Num() >= 2 ? Insts[i + 2].Args[1] : TEXT(""), LogBase, LogSwiz);
							if (MaxDstBase.Equals(LogBase, ESearchCase::IgnoreCase))
								bFeedsPow = true;
						}
						if (bFeedsPow)
						{
							FExprPin PassPin = ResolveOperand(Inst.Args[1]);
							if (PassPin.IsValid())
								SetReg(Inst.Args[0], PassPin);
							continue;
						}
					}
				}

				auto EmitPowFromBaseAndExpArg = [&](const FExprPin& BasePin, const FString& ExpArg, bool bSaturate) -> FExprPin
				{
					FExprPin ExpPin;
					float ExpLit = 0.0f;
					const bool bLitExp = TryParseSingleLiteral(ExpArg, ExpLit);
					if (!bLitExp)
						ExpPin = ResolveOperand(ExpArg);

					const int32 D = FMath::Max(1, BasePin.Depth - 1);
					const int32 TargetCh = FMath::Max(BasePin.NumChannels, (!bLitExp && ExpPin.IsValid()) ? ExpPin.NumChannels : 1);
					FExprPin WideBase = BroadcastPinChannels(BasePin, TargetCh);
					if (!bLitExp && ExpPin.IsValid())
						ExpPin = BroadcastPinChannels(ExpPin, TargetCh);
					UMaterialExpressionPower* PowNode = Spawn<UMaterialExpressionPower>(D);
					if (PowNode)
					{
						ConnectSmart(WideBase.Expr, WideBase.OutputPin, PowNode, TEXT("Base"));
						if (bLitExp)
							PowNode->ConstExponent = ExpLit;
						else if (ExpPin.IsValid())
							ConnectSmart(ExpPin.Expr, ExpPin.OutputPin, PowNode, TEXT("Exp"));
					}
					const int32 OutCh = TargetCh;
					FExprPin PowPin = { PowNode, TEXT(""), OutCh, D, false };
					if (bSaturate && PowPin.IsValid())
					{
						const int32 Ds = FMath::Max(0, D - 1);
						UMaterialExpressionSaturate* Sat = Spawn<UMaterialExpressionSaturate>(Ds);
						ConnectSmart(PowPin.Expr, PowPin.OutputPin, Sat, TEXT(""));
						PowPin = { Sat, TEXT(""), PowPin.NumChannels, Ds, false };
					}
					return PowPin;
				};

				if (Inst.OpCode == TEXT("ge") && i + 3 < Insts.Num() &&
					Insts[i + 1].OpCode == TEXT("log") &&
					Insts[i + 2].OpCode == TEXT("mul") &&
					Insts[i + 3].OpCode == TEXT("exp"))
				{
					SetActiveInst(Insts[i + 1]);
					FExprPin BasePin = ResolveOperand(Insts[i + 1].Args[1]);

					SetActiveInst(Insts[i + 2]);
					FString LogDstBase, LogDstMask, Mul1Base, Mul1Swiz, Mul2Base, Mul2Swiz;
					SplitRegSwizzle(Insts[i + 1].Args[0], LogDstBase, LogDstMask);
					SplitRegSwizzle(Insts[i + 2].Args[1], Mul1Base, Mul1Swiz);
					SplitRegSwizzle(Insts[i + 2].Args[2], Mul2Base, Mul2Swiz);
					FString Mul1Eff = ComputeEffectiveSwizzle(Mul1Swiz, false);
					FString Mul2Eff = ComputeEffectiveSwizzle(Mul2Swiz, false);
					const bool bArg1IsLog = !LogDstBase.IsEmpty() && Mul1Base.Equals(LogDstBase) &&
						(LogDstMask.IsEmpty() || Mul1Eff.IsEmpty() || LogDstMask.Contains(Mul1Eff.Left(1)));
					const FString& ExpArg = bArg1IsLog ? Insts[i + 2].Args[2] : Insts[i + 2].Args[1];
					const FString& UsedLogEff = bArg1IsLog ? Mul1Eff : Mul2Eff;

					if (BasePin.IsValid())
					{
						FExprPin SwizzledBase = BasePin;
						if (!UsedLogEff.IsEmpty() && BasePin.NumChannels > 1)
						{
							const FString LogSrcMask = LogDstMask.IsEmpty() ? FString(TEXT("xyzw")) : LogDstMask;
							FString RemapLog = RemapSwizzleThroughMask(UsedLogEff, LogSrcMask);
							if (!CurrentDstMask.IsEmpty() && RemapLog.Len() > CurrentDstMask.Len())
								RemapLog = RemapLog.Left(CurrentDstMask.Len());
							SwizzledBase = PermutePinBySwizzle(BasePin, RemapLog);
						}
						FExprPin PowPin = EmitPowFromBaseAndExpArg(SwizzledBase, ExpArg, Insts[i + 3].bSaturate);
						SetActiveInst(Insts[i + 3]);
						FString ExpSrcB, ExpSrcS;
						SplitRegSwizzle(Insts[i + 3].Args[1], ExpSrcB, ExpSrcS);
						FString MulDstB, MulDstM;
						SplitRegSwizzle(Insts[i + 2].Args[0], MulDstB, MulDstM);
						FString ExpSrcEff = ComputeEffectiveSwizzle(ExpSrcS, false);
						if (!ExpSrcEff.IsEmpty() && PowPin.NumChannels > 1)
						{
							const FString MulMask = MulDstM.IsEmpty() ? FString(TEXT("xyzw")) : MulDstM;
							FString RemapExp = RemapSwizzleThroughMask(ExpSrcEff, MulMask);
							if (!CurrentDstMask.IsEmpty() && RemapExp.Len() > CurrentDstMask.Len())
								RemapExp = RemapExp.Left(CurrentDstMask.Len());
							PowPin = PermutePinBySwizzle(PowPin, RemapExp);
						}
						SetReg(Insts[i + 3].Args[0], PowPin);
						FString ExpDstBase, ExpDstMask;
						SplitRegSwizzle(Insts[i + 3].Args[0], ExpDstBase, ExpDstMask);
						if (!LogDstBase.IsEmpty() &&
							(!LogDstBase.Equals(ExpDstBase) || (!LogDstMask.IsEmpty() && !ExpDstMask.IsEmpty() && !MasksOverlap(LogDstMask, ExpDstMask))))
						{
							PowLogBases.Add(Insts[i + 1].Args[0], BasePin);
						}
						FString CondBase, CondMask;
						SplitRegSwizzle(Inst.Args[0], CondBase, CondMask);
						if (CondMask.IsEmpty())
						{
							PowCondRegs.Add(CondBase);
						}
						else
						{
							for (int32 ci = 0; ci < CondMask.Len(); ++ci)
								PowCondRegs.Add(FString::Printf(TEXT("%s.%c"), *CondBase, CondMask[ci]));
						}
						i += 3;
						continue;
					}
				}

				// Idiom 2b: Secondary pow(Base, Exp2) reusing a shared log2(Base) register from Idiom 2
				if (Inst.OpCode == TEXT("mul") && Inst.Args.Num() >= 3 && i + 1 < Insts.Num() &&
					Insts[i + 1].OpCode == TEXT("exp") && Insts[i + 1].Args.Num() >= 2 && PowLogBases.Num() > 0)
				{
					const FExprPin* LogBase1 = PowLogBases.Find(Inst.Args[1]);
					const FExprPin* LogBase2 = LogBase1 ? nullptr : PowLogBases.Find(Inst.Args[2]);
					if (LogBase1 || LogBase2)
					{
						FString MulDstBase, MulDstMask, ExpSrcBase, ExpSrcSwiz;
						SplitRegSwizzle(Inst.Args[0], MulDstBase, MulDstMask);
						SplitRegSwizzle(Insts[i + 1].Args[1], ExpSrcBase, ExpSrcSwiz);
						if (MulDstBase.Equals(ExpSrcBase))
						{
							const FExprPin SavedBase = *(LogBase1 ? LogBase1 : LogBase2);
							const FString& ExpArg = LogBase1 ? Inst.Args[2] : Inst.Args[1];
							SetActiveInst(Inst);
							FExprPin PowPin = EmitPowFromBaseAndExpArg(SavedBase, ExpArg, Insts[i + 1].bSaturate);
							SetActiveInst(Insts[i + 1]);
							SetReg(Insts[i + 1].Args[0], PowPin);
							i += 1;
							continue;
						}
					}
				}

				// Idiom 3: UE SelectionColor overlay lerp stripping
				//   Pattern A: add rDiff, -X, cbMat[Sel] ; mad Dst, cbMat[SelA], rDiff, X
				if (Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3 && i + 1 < Insts.Num() &&
					Insts[i + 1].OpCode == TEXT("mad") && Insts[i + 1].Args.Num() >= 4)
				{
					bool bIsSelColor = (CbSlotParamNames.Num() == 0 && VectorParams.Num() == 0 &&
						Inst.Args[2].StartsWith(MaterialCbPrefix + TEXT("[")) &&
						Insts[i + 1].Args[1].StartsWith(MaterialCbPrefix + TEXT("[")));
					if (!bIsSelColor)
					{
						if (Inst.Args[2].StartsWith(MaterialCbPrefix + TEXT("[")))
						{
							SetActiveInst(Inst);
							if (ResolveOperand(Inst.Args[2]).bIsSelectionColor) bIsSelColor = true;
						}
						if (!bIsSelColor && Inst.Args[1].StartsWith(MaterialCbPrefix + TEXT("[")))
						{
							SetActiveInst(Inst);
							if (ResolveOperand(Inst.Args[1]).bIsSelectionColor) bIsSelColor = true;
						}
						if (!bIsSelColor && Insts[i + 1].Args[1].StartsWith(MaterialCbPrefix + TEXT("[")))
						{
							SetActiveInst(Insts[i + 1]);
							if (ResolveOperand(Insts[i + 1].Args[1]).bIsSelectionColor) bIsSelColor = true;
						}
					}
					if (bIsSelColor)
					{
						SetActiveInst(Insts[i + 1]);
						FExprPin BaseX = ResolveOperand(Insts[i + 1].Args[3]);
						if (BaseX.IsValid())
							SetReg(Insts[i + 1].Args[0], BaseX);
						i += 1;
						continue;
					}
					SetActiveInst(Inst);
				}

				//   Pattern B: mad rDiff, -X, S, cbMat[Sel] ; mad Dst, cbMat[SelA], rDiff, XScaled
				if (Inst.OpCode == TEXT("mad") && Inst.Args.Num() >= 4 && i + 1 < Insts.Num() &&
					Insts[i + 1].OpCode == TEXT("mad") && Insts[i + 1].Args.Num() >= 4)
				{
					bool bIsSelColor = false;
					if (Inst.Args[3].StartsWith(MaterialCbPrefix + TEXT("[")))
					{
						SetActiveInst(Inst);
						if (ResolveOperand(Inst.Args[3]).bIsSelectionColor) bIsSelColor = true;
					}
					if (!bIsSelColor && Insts[i + 1].Args[1].StartsWith(MaterialCbPrefix + TEXT("[")))
					{
						SetActiveInst(Insts[i + 1]);
						if (ResolveOperand(Insts[i + 1].Args[1]).bIsSelectionColor) bIsSelColor = true;
					}
					if (bIsSelColor)
					{
						SetActiveInst(Insts[i + 1]);
						FExprPin BaseX = ResolveOperand(Insts[i + 1].Args[3]);
						if (BaseX.IsValid())
							SetReg(Insts[i + 1].Args[0], BaseX);
						i += 1;
						continue;
					}
					SetActiveInst(Inst);
				}

				// Idiom 3b: General UE FHLSLMaterialTranslator::Lerp -> lerp(A, B, Alpha):
				//   add rDiff, B, -A  (or add rDiff, -A, B)
				//   mad Dst, Alpha, rDiff, A
				if (Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3 && i + 1 < Insts.Num() &&
					Insts[i + 1].OpCode == TEXT("mad") && Insts[i + 1].Args.Num() >= 4)
				{
					FString DiffDstBase, DiffDstMask;
					SplitRegSwizzle(Inst.Args[0], DiffDstBase, DiffDstMask);
					FString MadSrc2Base, MadSrc2Mask, MadDstBase, MadDstMask;
					SplitRegSwizzle(Insts[i + 1].Args[2], MadSrc2Base, MadSrc2Mask);
					SplitRegSwizzle(Insts[i + 1].Args[0], MadDstBase, MadDstMask);
					const bool bNegA = Inst.Args[1].StartsWith(TEXT("-")) || Inst.Args[2].StartsWith(TEXT("-"));
					if (bNegA && DiffDstBase.Equals(MadSrc2Base) && DiffDstMask.Equals(MadDstMask))
					{
						const FString& NegArg = Inst.Args[1].StartsWith(TEXT("-")) ? Inst.Args[1] : Inst.Args[2];
						const FString& RawB = Inst.Args[1].StartsWith(TEXT("-")) ? Inst.Args[2] : Inst.Args[1];
						FString NegBase, NegSwiz, ABase, ASwiz;
						SplitRegSwizzle(NegArg.Mid(1), NegBase, NegSwiz);
						SplitRegSwizzle(Insts[i + 1].Args[3], ABase, ASwiz);
						if (NegBase.Equals(ABase))
						{
							SetActiveInst(Inst);
							FExprPin PinB = ResolveOperand(RawB);
							SetActiveInst(Insts[i + 1]);
							FExprPin PinA = ResolveOperand(Insts[i + 1].Args[3]);
							FExprPin PinAlpha = ResolveOperand(Insts[i + 1].Args[1]);

							if (PinA.bIsSelectionColor || PinB.bIsSelectionColor || PinAlpha.bIsSelectionColor)
							{
								if (PinA.IsValid()) SetReg(Insts[i + 1].Args[0], PinA);
								i += 1;
								continue;
							}
							if ((PinA.bIsBoilerplate && PinB.bIsBoilerplate) ||
								((PinA.bIsBoilerplate || PinB.bIsBoilerplate) && Inst.Args[1].Contains(ViewCbPrefix + TEXT("["))))
							{
								const bool bLerpSceneDepth = IsTrackedReg(SceneDepthRegs, RawB) ||
									IsTrackedReg(SceneDepthRegs, Insts[i + 1].Args[3]);
								FExprPin Bp; Bp.bIsBoilerplate = true;
								SetReg(Insts[i + 1].Args[0], Bp);
								if (bLerpSceneDepth) AddTrackedReg(SceneDepthRegs, Insts[i + 1].Args[0]);
								i += 1;
								continue;
							}
							if (PinA.IsValid() && PinB.IsValid() && PinAlpha.IsValid())
						{
							MatchBinaryChannels(PinA, PinB);
							const int32 D = FMath::Max(0, FMath::Min3(PinA.Depth, PinB.Depth, PinAlpha.Depth) - 1);
							UMaterialExpressionLinearInterpolate* LerpNode = Spawn<UMaterialExpressionLinearInterpolate>(D);
							ConnectSmart(PinA.Expr, PinA.OutputPin, LerpNode, TEXT("A"));
							ConnectSmart(PinB.Expr, PinB.OutputPin, LerpNode, TEXT("B"));
							ConnectSmart(PinAlpha.Expr, PinAlpha.OutputPin, LerpNode, TEXT("Alpha"));
							FExprPin LerpPin = { LerpNode, TEXT(""), FMath::Max(PinA.NumChannels, PinB.NumChannels), D, false };
							if (Insts[i + 1].bSaturate && LerpPin.IsValid())
							{
								const int32 Ds = FMath::Max(0, D - 1);
								UMaterialExpressionSaturate* Sat = Spawn<UMaterialExpressionSaturate>(Ds);
								ConnectSmart(LerpPin.Expr, LerpPin.OutputPin, Sat, TEXT(""));
								LerpPin = { Sat, TEXT(""), LerpPin.NumChannels, Ds, false };
							}
								SetReg(Insts[i + 1].Args[0], LerpPin);
								i += 1;
								continue;
							}
						}
					}
				}

				// Idiom 4: Additive/Translucent Opacity capture (mov_sat rN.w, src) - strictly alpha lane .w, never GBuffer o2/o5!
				if (Inst.OpCode == TEXT("mov") && Inst.bSaturate && Inst.Args.Num() >= 2 && CurrentDstMask.Equals(TEXT("w")) &&
					!Inst.Args[0].StartsWith(TEXT("o2"), ESearchCase::IgnoreCase) &&
					!Inst.Args[0].StartsWith(TEXT("o5"), ESearchCase::IgnoreCase) &&
					Material && Material->BlendMode != BLEND_Opaque && Material->BlendMode != BLEND_Masked)
				{
					FExprPin OpacSrc = ResolveOperand(Inst.Args[1]);
					if (OpacSrc.IsValid())
					{
						const int32 Ds = FMath::Max(0, OpacSrc.Depth - 1);
						UMaterialExpressionSaturate* SatOp = Spawn<UMaterialExpressionSaturate>(Ds);
						ConnectSmart(OpacSrc.Expr, OpacSrc.OutputPin, SatOp, TEXT(""));
						FExprPin SatPin = { SatOp, TEXT(""), OpacSrc.NumChannels, Ds, false };
						CapturedOpacityPin = SatPin;
						SetReg(Inst.Args[0], SatPin);
						continue;
					}
				}

				// Idiom 5: mad dst, -|src|, l(M), l(1.0) -> OneMinus(Multiply(Abs(src), M))
				if (Inst.OpCode == TEXT("mad") && Inst.Args.Num() >= 4)
				{
					float MulLit = 0.0f, AddLit = 0.0f;
					if (Inst.Args[1].StartsWith(TEXT("-")) &&
						TryParseSingleLiteral(Inst.Args[2], MulLit) &&
						TryParseSingleLiteral(Inst.Args[3], AddLit) &&
						FMath::IsNearlyEqual(AddLit, 1.0f, 0.001f))
					{
						FExprPin PosSrc = ResolveOperand(Inst.Args[1].Mid(1));
						if (PosSrc.IsValid())
						{
							FExprPin Scaled = PosSrc;
							if (!FMath::IsNearlyEqual(MulLit, 1.0f, 0.001f))
							{
								const int32 Dm = FMath::Max(1, PosSrc.Depth - 1);
								UMaterialExpressionMultiply* MulNode = Spawn<UMaterialExpressionMultiply>(Dm);
								if (MulNode)
								{
									MulNode->ConstB = MulLit;
									ConnectSmart(PosSrc.Expr, PosSrc.OutputPin, MulNode, TEXT("A"));
									Scaled = { MulNode, TEXT(""), PosSrc.NumChannels, Dm, false };
								}
							}
							const int32 Do = FMath::Max(0, Scaled.Depth - 1);
							UMaterialExpressionOneMinus* OneMinus = Spawn<UMaterialExpressionOneMinus>(Do);
							ConnectSmart(Scaled.Expr, Scaled.OutputPin, OneMinus, TEXT(""));
							SetReg(Inst.Args[0], { OneMinus, TEXT(""), Scaled.NumChannels, Do, false });
							continue;
						}
					}
				}

				// DepthFade difference: add dst, SceneDepth, -PixelDepth
				if (Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3)
				{
					const bool bSD1 = IsTrackedReg(SceneDepthRegs, Inst.Args[1]);
					const bool bPD1 = IsTrackedReg(PixelDepthRegs, Inst.Args[1]);
					const bool bSD2 = IsTrackedReg(SceneDepthRegs, Inst.Args[2]);
					const bool bPD2 = IsTrackedReg(PixelDepthRegs, Inst.Args[2]);
					if ((bSD1 && bPD2) || (bPD1 && bSD2))
					{
						FExprPin Bp; Bp.bIsBoilerplate = true;
						SetReg(Inst.Args[0], Bp);
						AddTrackedReg(SceneDepthDiffRegs, Inst.Args[0]);
						continue;
					}
				}

				// Idiom 6: add dst, src, l(-C) -> Subtract(src, C)
				if (Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3)
				{
					float LitB = 0.0f;
					if (TryParseUniformLiteral(Inst.Args[2], CurrentDstMask, LitB) && LitB < 0.0f)
					{
						FExprPin A = ResolveOperand(Inst.Args[1]);
						if (A.IsValid())
						{
							const int32 D = FMath::Max(0, A.Depth - 1);
							UMaterialExpressionSubtract* Sub = Spawn<UMaterialExpressionSubtract>(D);
							if (Sub)
							{
								Sub->ConstB = -LitB;
								ConnectSmart(A.Expr, A.OutputPin, Sub, TEXT("A"));
								SetReg(Inst.Args[0], { Sub, TEXT(""), A.NumChannels, D, false });
							}
							continue;
						}
					}
				}

				// Idiom 7: DepthFade reconstruction (div_sat or reciprocal mul_sat after SceneDepth - PixelDepth)
				if ((!Material || Material->MaterialDomain != MD_PostProcess) && (Inst.OpCode == TEXT("div") || Inst.OpCode == TEXT("mul")) && Inst.bSaturate && Inst.Args.Num() >= 3)
				{
					const bool bArg1Diff = IsTrackedReg(SceneDepthDiffRegs, Inst.Args[1]) ||
						(Inst.OpCode == TEXT("div") && SceneDepthDiffRegs.Num() == 0 && bSawSceneDepthSample && IsTrackedReg(SceneDepthRegs, Inst.Args[1]));
					const bool bArg2Diff = (Inst.OpCode == TEXT("mul")) && IsTrackedReg(SceneDepthDiffRegs, Inst.Args[2]);
					if (bArg1Diff || bArg2Diff)
					{
						const FString& FadeArg = bArg1Diff ? Inst.Args[2] : Inst.Args[1];
						UMaterialExpressionDepthFade* DF = Spawn<UMaterialExpressionDepthFade>(5);
						if (DF) DF->OpacityDefault = 1.0f;
						if (Inst.OpCode == TEXT("div"))
						{
							FExprPin FadeDist = ResolveOperand(FadeArg);
							if (DF && FadeDist.IsValid())
								ConnectSmart(FadeDist.Expr, FadeDist.OutputPin, DF, TEXT("FadeDistance"));
						}
						else
						{
							float InvLit = 0.0f;
							if (TryParseSingleLiteral(FadeArg, InvLit) && FMath::Abs(InvLit) > 1e-6f)
							{
								if (DF) DF->FadeDistanceDefault = 1.0f / InvLit;
							}
							else
							{
								FExprPin InvPin = ResolveOperand(FadeArg);
								if (DF && InvPin.IsValid())
								{
									UMaterialExpressionDivide* Recip = Spawn<UMaterialExpressionDivide>(6);
									if (Recip) Recip->ConstA = 1.0f;
									ConnectSmart(InvPin.Expr, InvPin.OutputPin, Recip, TEXT("B"));
									ConnectSmart(Recip, TEXT(""), DF, TEXT("FadeDistance"));
								}
							}
						}
						SetReg(Inst.Args[0], { DF, TEXT(""), 1, 5, false });
						continue;
					}
				}

				// Compare instructions (lt / ge / eq / ne + integer ige / ilt / uge / ult / ieq / ine) saved for movc / and / if
				if ((Inst.OpCode == TEXT("lt") || Inst.OpCode == TEXT("ge") || Inst.OpCode == TEXT("eq") || Inst.OpCode == TEXT("ne") ||
					 Inst.OpCode == TEXT("ilt") || Inst.OpCode == TEXT("ige") || Inst.OpCode == TEXT("ieq") || Inst.OpCode == TEXT("ine") ||
					 Inst.OpCode == TEXT("ult") || Inst.OpCode == TEXT("uge")) && Inst.Args.Num() >= 3)
				{
					if ((Inst.OpCode == TEXT("lt") || Inst.OpCode == TEXT("ult")) && Inst.Args[1].Contains(ViewCbPrefix + TEXT("[31]")))
					{
						PixelDepthCondReg = Inst.Args[0];
						continue;
					}
					if ((Inst.OpCode == TEXT("lt") || Inst.OpCode == TEXT("ult")) &&
						(Inst.Args[1].Contains(ViewCbPrefix + TEXT("[169]")) || Inst.Args[2].Contains(ViewCbPrefix + TEXT("[169]"))))
					{
						FString DstB, DstM;
						SplitRegSwizzle(Inst.Args[0], DstB, DstM);
						SetReg(Inst.Args[0], FExprPin());
						CompareConds.Remove(Inst.Args[0]);
						CompareConds.Remove(DstB);
						SkyDiskTestRegs.Add(DstB);
						continue;
					}
					TryHandleCompareInstruction(Inst);
					continue;
				}

				// Standard instructions
				FExprPin OutPin;
				if (Inst.OpCode == TEXT("and") && Inst.Args.Num() >= 3)
				{
					if (TryHandleRand3DPCG16AndBitAnd(Insts, i))
						continue;
					{
						FString Op1B, Op1S, Op2B, Op2S;
						SplitRegSwizzle(Inst.Args[1], Op1B, Op1S);
						SplitRegSwizzle(Inst.Args[2], Op2B, Op2S);
						const bool bSky1 = SkyDiskTestRegs.Contains(Op1B);
						const bool bSky2 = SkyDiskTestRegs.Contains(Op2B);
						if (bSky1 || bSky2)
						{
							FExprPin DiskPin = ResolveOperand(bSky1 ? Inst.Args[2] : Inst.Args[1]);
							if ((!DiskPin.IsValid() || DiskPin.bIsBoilerplate) && CachedSkyDiskLum0)
								DiskPin = { CachedSkyDiskLum0, TEXT(""), 3, 6, false };
							if (DiskPin.IsValid() && !DiskPin.bIsBoilerplate)
								SetReg(Inst.Args[0], DiskPin);
							continue;
						}
					}
					auto FindCompare = [&](const FString& Op) -> const FCompareCond*
					{
						if (const FCompareCond* P = CompareConds.Find(Op)) return P;
						FString B, S; SplitRegSwizzle(Op, B, S);
						FString Eff = ComputeEffectiveSwizzle(S, false);
						const FString EffKey = Eff.IsEmpty() ? B : (B + TEXT(".") + Eff);
						if (const FCompareCond* P = CompareConds.Find(EffKey)) return P;
						if (Eff.Len() >= 1)
						{
							if (const FCompareCond* P1 = CompareConds.Find(FString::Printf(TEXT("%s.%c"), *B, Eff[0]))) return P1;
						}
						return CompareConds.Find(B);
					};
					auto ResolveAndMaskVal = [&](const FString& Arg, const FString& DstMaskStr) -> FExprPin
					{
						FString Trim = Arg.TrimStartAndEnd();
						if (Trim.StartsWith(TEXT("l(")) && Trim.EndsWith(TEXT(")")))
							return MakeLitPinFromInner(Trim, DstMaskStr, CurrentOpCode, true);
						return ResolveOperand(Arg);
					};
					const FCompareCond* Cmp1 = FindCompare(Inst.Args[1]);
					const FCompareCond* Cmp2 = FindCompare(Inst.Args[2]);
					if (Cmp1 && Cmp2)
					{
						FCompareCond C1 = *Cmp1, C2 = *Cmp2;
						FString DstB, DstM; SplitRegSwizzle(Inst.Args[0], DstB, DstM);
						FString Op1B, Op1S; SplitRegSwizzle(Inst.Args[1], Op1B, Op1S);
						FString Op2B, Op2S; SplitRegSwizzle(Inst.Args[2], Op2B, Op2S);
						FString Eff1 = ComputeEffectiveSwizzle(Op1S, false);
						FString Eff2 = ComputeEffectiveSwizzle(Op2S, false);
						if (DstM.Len() > 1 && Eff1.Len() >= DstM.Len() && Eff2.Len() >= DstM.Len())
						{
							for (int32 li = 0; li < DstM.Len(); ++li)
							{
								const int32 DstLaneIdx = FMath::Clamp(SwizzleCharToIndex(DstM[li]), 0, 3);
								const FCompareCond* LC1 = Eff1.IsValidIndex(DstLaneIdx) ? FindCompare(FString::Printf(TEXT("%s.%c"), *Op1B, Eff1[DstLaneIdx])) : nullptr;
								const FCompareCond* LC2 = Eff2.IsValidIndex(DstLaneIdx) ? FindCompare(FString::Printf(TEXT("%s.%c"), *Op2B, Eff2[DstLaneIdx])) : nullptr;
								FExprPin P1 = EmitCompareIf(LC1 ? *LC1 : C1, MakeConst(1.0f, 5), MakeConst(0.0f, 5));
								FExprPin P2 = EmitCompareIf(LC2 ? *LC2 : C2, MakeConst(1.0f, 5), MakeConst(0.0f, 5));
								UMaterialExpressionMultiply* Prod = Spawn<UMaterialExpressionMultiply>(4);
								ConnectSmart(P1.Expr, P1.OutputPin, Prod, TEXT("A"));
								ConnectSmart(P2.Expr, P2.OutputPin, Prod, TEXT("B"));
								const FString LaneDst = FString::Printf(TEXT("%s.%c"), *DstB, DstM[li]);
								SetReg(LaneDst, FExprPin());
								CompareConds.Add(LaneDst, FCompareCond{ { Prod, TEXT(""), 1, 4, false }, MakeConst(0.5f, 4), ECompareOp::Ge });
							}
						}
						FExprPin P1 = EmitCompareIf(C1, MakeConst(1.0f, 5), MakeConst(0.0f, 5));
						FExprPin P2 = EmitCompareIf(C2, MakeConst(1.0f, 5), MakeConst(0.0f, 5));
						UMaterialExpressionMultiply* Prod = Spawn<UMaterialExpressionMultiply>(4);
						ConnectSmart(P1.Expr, P1.OutputPin, Prod, TEXT("A"));
						ConnectSmart(P2.Expr, P2.OutputPin, Prod, TEXT("B"));
						SetReg(Inst.Args[0], FExprPin());
						CompareConds.Add(Inst.Args[0], FCompareCond{ { Prod, TEXT(""), 1, 4, false }, MakeConst(0.5f, 4), ECompareOp::Ge });
						continue;
					}
					else if (Cmp2 || Cmp1)
					{
						FCompareCond CmpCopy = *(Cmp2 ? Cmp2 : Cmp1);
						const FString& CmpArg = Cmp2 ? Inst.Args[2] : Inst.Args[1];
						const FString& ValArg = Cmp2 ? Inst.Args[1] : Inst.Args[2];
						FExprPin Val = ResolveAndMaskVal(ValArg, CurrentDstMask);
						FString DstB, DstM; SplitRegSwizzle(Inst.Args[0], DstB, DstM);
						FString OpB, OpS; SplitRegSwizzle(CmpArg, OpB, OpS);
						FString OpEff = ComputeEffectiveSwizzle(OpS, false);
						FString ValB, ValS; SplitRegSwizzle(ValArg, ValB, ValS);
						FString ValEff = ComputeEffectiveSwizzle(ValS, false);
						const bool bValIsLit = ValArg.TrimStartAndEnd().StartsWith(TEXT("l("));
						if (DstM.Len() > 1 && (OpEff.Len() >= 1) && Val.IsValid())
						{
							for (int32 li = 0; li < DstM.Len(); ++li)
							{
								const int32 DstLaneIdx = FMath::Clamp(SwizzleCharToIndex(DstM[li]), 0, 3);
								const TCHAR CmpCh = OpEff[FMath::Min(DstLaneIdx, OpEff.Len() - 1)];
								const FString LaneOp = FString::Printf(TEXT("%s.%c"), *OpB, CmpCh);
								const FString LaneDst = FString::Printf(TEXT("%s.%c"), *DstB, DstM[li]);
								FExprPin ValLane = Val;
								if (!bValIsLit && !ValB.IsEmpty() && !ValEff.IsEmpty())
								{
									const TCHAR VCh = ValEff[FMath::Min(DstLaneIdx, ValEff.Len() - 1)];
									ValLane = ResolveOperand(FString::Printf(TEXT("%s.%c"), *ValB, VCh));
								}
								else if (Val.NumChannels > 1)
								{
									const TCHAR LaneSw[2] = { TEXT("xyzw")[FMath::Min(li, 3)], 0 };
									ValLane = ApplyMask(Val, LaneSw, true);
								}
								if (const FCompareCond* LCmp = FindCompare(LaneOp))
									SetReg(LaneDst, EmitCompareIf(*LCmp, ValLane, MakeConst(0.0f, ValLane.Depth)));
								else
									SetReg(LaneDst, EmitCompareIf(CmpCopy, ValLane, MakeConst(0.0f, ValLane.Depth)));
							}
							continue;
						}
						if (Val.IsValid())
							OutPin = EmitCompareIf(CmpCopy, Val, MakeConst(0.0f, Val.Depth));
						else
							OutPin.bIsBoilerplate = true;
					}
					else
					{
						OutPin.bIsBoilerplate = true;
					}
				}
				else if (Inst.OpCode == TEXT("or") && Inst.Args.Num() >= 3)
				{
					auto FindCompare = [&](const FString& Op) -> const FCompareCond*
					{
						if (const FCompareCond* P = CompareConds.Find(Op)) return P;
						FString B, S; SplitRegSwizzle(Op, B, S);
						FString Eff = ComputeEffectiveSwizzle(S, false);
						const FString EffKey = Eff.IsEmpty() ? B : (B + TEXT(".") + Eff);
						if (const FCompareCond* P = CompareConds.Find(EffKey)) return P;
						if (Eff.Len() >= 1)
						{
							if (const FCompareCond* P1 = CompareConds.Find(FString::Printf(TEXT("%s.%c"), *B, Eff[0]))) return P1;
						}
						return CompareConds.Find(B);
					};
					const FCompareCond* Cmp1 = FindCompare(Inst.Args[1]);
					const FCompareCond* Cmp2 = FindCompare(Inst.Args[2]);
					if (Cmp1 && Cmp2)
					{
						FCompareCond C1 = *Cmp1, C2 = *Cmp2;
						FExprPin P1 = EmitCompareIf(C1, MakeConst(1.0f, 5), MakeConst(0.0f, 5));
						FExprPin P2 = EmitCompareIf(C2, MakeConst(1.0f, 5), MakeConst(0.0f, 5));
						UMaterialExpressionAdd* Sum = Spawn<UMaterialExpressionAdd>(4);
						ConnectSmart(P1.Expr, P1.OutputPin, Sum, TEXT("A"));
						ConnectSmart(P2.Expr, P2.OutputPin, Sum, TEXT("B"));
						CompareConds.Add(Inst.Args[0], FCompareCond{ { Sum, TEXT(""), 1, 4, false }, MakeConst(0.5f, 4), ECompareOp::Ge });
						continue;
					}
					else
					{
						FExprPin A = ResolveOperand(Inst.Args[1]);
						FExprPin B = ResolveOperand(Inst.Args[2]);
						float LitVal = 0.0f;
						const bool bBIsConst = TryParseSingleLiteral(Inst.Args[2], LitVal);
						if (A.IsValid() && !A.bIsBoilerplate && bBIsConst && LitVal >= 16.0f)
						{
							const int32 UpperMask = static_cast<int32>(LitVal) & 0xF0;
							if (UpperMask != 0)
							{
								const int32 D = FMath::Max(0, A.Depth - 1);
								UMaterialExpressionAdd* AddN = Spawn<UMaterialExpressionAdd>(D);
								if (AddN) AddN->ConstB = static_cast<float>(UpperMask);
								ConnectSmart(A.Expr, A.OutputPin, AddN, TEXT("A"));
								OutPin = { AddN, TEXT(""), A.NumChannels, D, false };
							}
							else
							{
								OutPin = A;
							}
						}
						else if (A.IsValid() && B.IsValid() && !A.bIsBoilerplate && !B.bIsBoilerplate)
						{
							MatchBinaryChannels(A, B);
							const int32 D = FMath::Max(0, FMath::Min(A.Depth, B.Depth) - 1);
							UMaterialExpressionMax* MaxN = Spawn<UMaterialExpressionMax>(D);
							ConnectSmart(A.Expr, A.OutputPin, MaxN, TEXT("A"));
							ConnectSmart(B.Expr, B.OutputPin, MaxN, TEXT("B"));
							OutPin = { MaxN, TEXT(""), FMath::Max(A.NumChannels, B.NumChannels), D, false };
						}
					}
				}
				else if (Inst.OpCode == TEXT("movc") && Inst.Args.Num() >= 4)
				{
					FString CondBase, CondSwiz;
					SplitRegSwizzle(Inst.Args[1], CondBase, CondSwiz);
					FString CondEff = ComputeEffectiveSwizzle(CondSwiz, false);
					const FString CondEffKey = CondEff.IsEmpty() ? CondBase : (CondBase + TEXT(".") + CondEff);

					// In TSlateMaterialShaderPS (MD_UI), cb0[1] / cb0[3] comparisons are Slate engine epilogue
					// (DrawDisabledEffect, Contrast, LinearToSRGB) — always take the unmodified FalseVal branch!
					if (Material && Material->MaterialDomain == MD_UI &&
					    (Inst.Args[1].StartsWith(TEXT("r")) && !CompareConds.Contains(Inst.Args[1]) && !CompareConds.Contains(CondEffKey) && !CompareConds.Contains(CondBase)))
					{
						FExprPin FalseVal = ResolveOperand(Inst.Args[3]);
						if (FalseVal.IsValid())
						{
							SetReg(Inst.Args[0], FalseVal);
							continue;
						}
					}

					// PixelDepth (lt rFlag, View[31].w, 1.0 ... movc dst, rFlag, rSceneW, rLinearZ)
					if (!PixelDepthCondReg.IsEmpty() &&
						(Inst.Args[1].Equals(PixelDepthCondReg) || CondEffKey.Equals(PixelDepthCondReg) || CondBase.Equals(PixelDepthCondReg)))
					{
						PixelDepthCondReg.Empty();
						UMaterialExpressionPixelDepth* PD = Spawn<UMaterialExpressionPixelDepth>(7);
						OutPin = { PD, TEXT(""), 1, 7, false };
						SetReg(Inst.Args[0], OutPin);
						AddTrackedReg(PixelDepthRegs, Inst.Args[0]);
						continue;
					}
					else if (const EInputSemantic* CondSem = InputSemantics.Find(CondBase); CondSem && *CondSem == EInputSemantic::IsFrontFace)
					{
						float TVal = 0.0f, FVal = 0.0f;
						const bool bTLit = TryParseSingleLiteral(Inst.Args[2], TVal);
						const bool bFLit = TryParseSingleLiteral(Inst.Args[3], FVal);
						if (!CachedTwoSidedSign) CachedTwoSidedSign = Spawn<UMaterialExpressionTwoSidedSign>(7);
						FExprPin SignPin = { CachedTwoSidedSign, TEXT(""), 1, 7, false };
						if (bTLit && bFLit && FMath::IsNearlyEqual(TVal, 1.0f, 0.001f) && FMath::IsNearlyEqual(FVal, -1.0f, 0.001f))
						{
							OutPin = SignPin;
						}
						else if (bTLit && bFLit && FMath::IsNearlyEqual(TVal, -1.0f, 0.001f) && FMath::IsNearlyEqual(FVal, 1.0f, 0.001f))
						{
							UMaterialExpressionMultiply* NegSign = Spawn<UMaterialExpressionMultiply>(6);
							if (NegSign) NegSign->ConstB = -1.0f;
							ConnectSmart(SignPin.Expr, SignPin.OutputPin, NegSign, TEXT("A"));
							OutPin = { NegSign, TEXT(""), 1, 6, false };
						}
						else
						{
							FExprPin TrueVal = ResolveOperand(Inst.Args[2]);
							FExprPin FalseVal = ResolveOperand(Inst.Args[3]);
							if (TrueVal.IsValid() && FalseVal.IsValid())
								OutPin = EmitCompareIf({ SignPin, MakeConst(0.0f, 7), ECompareOp::Ge }, TrueVal, FalseVal);
							else if (TrueVal.IsValid())
								OutPin = TrueVal;
							else if (FalseVal.IsValid())
								OutPin = FalseVal;
						}
					}
					else
					{
						if (PowCondRegs.Contains(Inst.Args[1]) || PowCondRegs.Contains(CondEffKey) || PowCondRegs.Contains(CondBase))
						{
							FExprPin FalseVal = ResolveOperand(Inst.Args[3]);
							if (FalseVal.bIsBoilerplate) { SetReg(Inst.Args[0], FalseVal); continue; }
							if (FalseVal.IsValid()) OutPin = FalseVal;
						}
						else
						{
							if (TryHandleStandardMovc(Inst, CondBase, CondEff, CondEffKey, OutPin) && OutPin.bIsBoilerplate)
							{
								SetReg(Inst.Args[0], OutPin);
								continue;
							}
						}
					}
				}
				else if (Inst.OpCode == TEXT("mov") && Inst.Args.Num() >= 2)
				{
					// Skip UE Additive boilerplate `mov o0.w, l(0)` while preserving Translucent `mov o0.w, rX.w`
					if (Inst.Args[0].Equals(TEXT("o0.w"), ESearchCase::IgnoreCase) && IsAllZeroLit(Inst.Args[1]))
						continue;
					if (!SvPosReg.IsEmpty())
					{
						FString SrcBase, SrcSwiz;
						SplitRegSwizzle(Inst.Args[1], SrcBase, SrcSwiz);
						if (SrcBase.Equals(SvPosReg, ESearchCase::IgnoreCase) && (SrcSwiz.Contains(TEXT("w")) || SrcSwiz.Contains(TEXT("z"))))
						{
							FExprPin Bp; Bp.bIsBoilerplate = true;
							SetReg(Inst.Args[0], Bp);
							AddTrackedReg(ClipScreenPosWRegs, Inst.Args[0]);
							continue;
						}
					}
					OutPin = ResolveOperand(Inst.Args[1]);
					if (OutPin.bIsBoilerplate)
					{
						SetReg(Inst.Args[0], OutPin);
						continue;
					}
					if (Inst.Args[0].Equals(TEXT("o0.w"), ESearchCase::IgnoreCase) && OutPin.IsValid())
						CapturedOpacityPin = OutPin;
				}
				else if ((Inst.OpCode == TEXT("add") || Inst.OpCode == TEXT("iadd") ||
					Inst.OpCode == TEXT("mul") || Inst.OpCode == TEXT("div") ||
					Inst.OpCode == TEXT("min") || Inst.OpCode == TEXT("imin") || Inst.OpCode == TEXT("umin") ||
					Inst.OpCode == TEXT("max") || Inst.OpCode == TEXT("imax") || Inst.OpCode == TEXT("umax")) && Inst.Args.Num() >= 3)
				{
					const bool bInSceneDepth = IsTrackedReg(SceneDepthRegs, Inst.Args[1]) || IsTrackedReg(SceneDepthRegs, Inst.Args[2]);
					const bool bClipPosDiv = Inst.OpCode == TEXT("div") &&
						IsTrackedReg(ClipScreenPosRegs, Inst.Args[1]) &&
						IsTrackedReg(ClipScreenPosWRegs, Inst.Args[2]);
					const bool bClipPosScale = Inst.OpCode == TEXT("mul") &&
						(IsTrackedReg(ClipScreenPosRegs, Inst.Args[1]) || IsTrackedReg(ClipScreenPosRegs, Inst.Args[2]));
					const bool bHadClipWOnDst = IsTrackedReg(ClipScreenPosWRegs, Inst.Args[0]);
					if (Material && Material->MaterialDomain == MD_PostProcess)
					{
						if (Inst.OpCode == TEXT("div"))
						{
							float OneLit = 0.0f;
							const FString SrcLane = CanonicalSingleRegLane(Inst.Args[2]);
							const FPpSceneTexSample* FoundMulZ = PpDeviceZMulZSamples.Find(SrcLane);
							if (FoundMulZ && TryParseSingleLiteral(Inst.Args[1], OneLit) && FMath::IsNearlyEqual(OneLit, 1.0f, 0.001f))
							{
								const FPpSceneTexSample Smp = *FoundMulZ;
								FExprPin Bp; Bp.bIsBoilerplate = true;
								SetReg(Inst.Args[0], Bp);
								AddTrackedReg(SceneDepthRegs, Inst.Args[0]);
								const FString DstLane = CanonicalSingleRegLane(Inst.Args[0]);
								if (!DstLane.IsEmpty()) PpDeviceZInvZSamples.Add(DstLane, Smp);
								continue;
							}
						}
						else if (Inst.OpCode == TEXT("add"))
						{
							const FString L1 = CanonicalSingleRegLane(Inst.Args[1]);
							const FString L2 = CanonicalSingleRegLane(Inst.Args[2]);
							const FPpSceneTexSample* InvZ1 = PpDeviceZInvZSamples.Find(L1);
							const FPpSceneTexSample* AddZ2 = PpDeviceZAddZSamples.Find(L2);
							const FPpSceneTexSample* InvZ2 = PpDeviceZInvZSamples.Find(L2);
							const FPpSceneTexSample* AddZ1 = PpDeviceZAddZSamples.Find(L1);
							if ((InvZ1 && AddZ2) || (InvZ2 && AddZ1))
							{
								const FPpSceneTexSample& Smp = InvZ1 ? *InvZ1 : *InvZ2;
								UMaterialExpressionSceneTexture* St = Spawn<UMaterialExpressionSceneTexture>(Smp.Depth);
								if (St)
								{
									St->SceneTextureId = Smp.Id;
									St->bFiltered = false;
									if (Smp.UvPin.IsValid() && !Smp.UvPin.bIsBoilerplate && Smp.UvPin.Expr)
									{
										FExprPin SafeUv = Smp.UvPin.NumChannels > 2 ? ApplyMask(Smp.UvPin, TEXT("xy"), true) : Smp.UvPin;
										ConnectSmart(SafeUv.Expr, SafeUv.OutputPin, St, TEXT("Coordinates"));
									}
								}
								FExprPin DepthPin = ApplyMask({ St, TEXT("Color"), 4, Smp.Depth, false }, TEXT("x"), true);
								SetReg(Inst.Args[0], DepthPin);
								continue;
							}
						}
					}
					const bool bIsMacroUvOffsetAdd = Inst.OpCode == TEXT("add") &&
						((IsTrackedReg(ClipScreenPosRegs, Inst.Args[1]) && Inst.Args[2].Contains(TEXT("[4].")) &&
						  !Inst.Args[2].StartsWith(ViewCbPrefix + TEXT("[")) && !Inst.Args[2].StartsWith(TEXT("-") + ViewCbPrefix + TEXT("["))) ||
						 (IsTrackedReg(ClipScreenPosRegs, Inst.Args[2]) && Inst.Args[1].Contains(TEXT("[4].")) &&
						  !Inst.Args[1].StartsWith(ViewCbPrefix + TEXT("[")) && !Inst.Args[1].StartsWith(TEXT("-") + ViewCbPrefix + TEXT("["))));
					FExprPin A = ResolveOperand(Inst.Args[1]);
					FExprPin B = ResolveOperand(Inst.Args[2]);

					if (Inst.OpCode == TEXT("mul"))
					{
						FString B1, S1, B2, S2;
						SplitRegSwizzle(Inst.Args[1], B1, S1);
						SplitRegSwizzle(Inst.Args[2], B2, S2);
						if ((SkyViewTexRegs.Contains(B1) && Inst.Args[2].Contains(ViewCbPrefix + TEXT("[178]"))) ||
							(SkyViewTexRegs.Contains(B2) && Inst.Args[1].Contains(ViewCbPrefix + TEXT("[178]"))))
						{
							const FExprPin& SV = SkyViewTexRegs.Contains(B1) ? A : B;
							if (SV.IsValid() && !SV.bIsBoilerplate)
							{
								SetReg(Inst.Args[0], SV);
								AddTrackedReg(SkyViewTexRegs, Inst.Args[0]);
								continue;
							}
						}
						if (CachedSkyDiskLum0 &&
							((A.Expr == CachedSkyDiskLum0 && Inst.Args[2].Contains(ViewCbPrefix + TEXT("[167]"))) ||
							 (B.Expr == CachedSkyDiskLum0 && Inst.Args[1].Contains(ViewCbPrefix + TEXT("[167]")))))
						{
							const FExprPin& SD = (A.Expr == CachedSkyDiskLum0) ? A : B;
							SetReg(Inst.Args[0], SD);
							continue;
						}
					}
					if (Material && Material->MaterialDomain == MD_PostProcess && !MaterialCbPrefix.Equals(TEXT("cb0")) && !ViewCbPrefix.Equals(TEXT("cb0")) &&
						(Inst.OpCode == TEXT("max") || Inst.OpCode == TEXT("min")) &&
						((Inst.Args[2].StartsWith(TEXT("cb0[6]")) && A.IsValid() && !A.bIsBoilerplate) ||
						 (Inst.Args[1].StartsWith(TEXT("cb0[6]")) && B.IsValid() && !B.bIsBoilerplate)))
					{
						SetReg(Inst.Args[0], Inst.Args[2].StartsWith(TEXT("cb0[6]")) ? A : B);
						continue;
					}
					if (bIsSingleLayerWater && Inst.OpCode == TEXT("add"))
					{
						if (i == LastSlwEndifIdx + 1 && !CapturedSlwEmissive.IsValid())
						{
							FString DstB, DstM, B1, S1, B2, S2;
							SplitRegSwizzle(Inst.Args[0], DstB, DstM);
							SplitRegSwizzle(Inst.Args[1], B1, S1);
							SplitRegSwizzle(Inst.Args[2], B2, S2);
							const bool b1Zero = !SlwElseZeroBase.IsEmpty() ? B1.Equals(SlwElseZeroBase, ESearchCase::IgnoreCase) : B1.Equals(DstB, ESearchCase::IgnoreCase);
							const FExprPin& EmCand = b1Zero ? B : A;
							if (EmCand.IsValid() && !EmCand.bIsBoilerplate)
								CapturedSlwEmissive = EmCand;
						}
						if (i + 1 < Insts.Num() && Insts[i + 1].OpCode == TEXT("max") && Insts[i + 1].Args.Num() >= 3)
						{
							float EpsLit = 0.0f;
							if (TryParseSingleLiteral(Insts[i + 1].Args[2], EpsLit) && FMath::IsNearlyEqual(EpsLit, 0.00001f, 5e-6f))
							{
								FString DstB, DstM, B1, S1, B2, S2;
								SplitRegSwizzle(Inst.Args[0], DstB, DstM);
								SplitRegSwizzle(Inst.Args[1], B1, S1);
								SplitRegSwizzle(Inst.Args[2], B2, S2);
								const bool bArg1Overwritten = DstB.Equals(B1, ESearchCase::IgnoreCase);
								const FExprPin& ScatCand = bArg1Overwritten ? B : A;
								const FExprPin& AbsCand = bArg1Overwritten ? A : B;
								if (ScatCand.IsValid() && !ScatCand.bIsBoilerplate && !CapturedSlwScattering.IsValid())
									CapturedSlwScattering = ScatCand;
								if (AbsCand.IsValid() && !AbsCand.bIsBoilerplate && !CapturedSlwAbsorption.IsValid())
									CapturedSlwAbsorption = AbsCand;
							}
						}
					}

					if (bIsMacroUvOffsetAdd)
					{
						const FExprPin& LivePin = IsTrackedReg(ClipScreenPosRegs, Inst.Args[1]) ? A : B;
						if (LivePin.IsValid() && !LivePin.bIsBoilerplate)
						{
							SetReg(Inst.Args[0], LivePin);
							AddTrackedReg(MacroUvOffsetRegs, Inst.Args[0]);
							continue;
						}
					}
					if (bClipPosDiv && A.IsValid() && !A.bIsBoilerplate)
					{
						SetReg(Inst.Args[0], A);
						AddTrackedReg(ClipScreenPosRegs, Inst.Args[0]);
						continue;
					}
					if (bClipPosScale && A.IsValid() && !A.bIsBoilerplate && B.IsValid() && !B.bIsBoilerplate)
					{
						// e.g. mul r1.xyz, r1.xyzx, l(2.0, -2.0, 1.0) -> scale XY clip screen pos while preserving W in Z
						FExprPin ScaleA = (A.NumChannels > 2) ? ApplyMask(A, TEXT("xy"), true) : A;
						FExprPin ScaleB = (B.NumChannels > 2) ? ApplyMask(B, TEXT("xy"), true) : B;
						MatchBinaryChannels(ScaleA, ScaleB);
						const int32 D = FMath::Max(0, FMath::Min(ScaleA.Depth, ScaleB.Depth) - 1);
						UMaterialExpressionMultiply* MulN = Spawn<UMaterialExpressionMultiply>(D);
						ConnectSmart(ScaleA.Expr, ScaleA.OutputPin, MulN, TEXT("A"));
						ConnectSmart(ScaleB.Expr, ScaleB.OutputPin, MulN, TEXT("B"));
						FString DstB, DstM;
						SplitRegSwizzle(Inst.Args[0], DstB, DstM);
						SetReg(DstB + TEXT(".xy"), { MulN, TEXT(""), 2, D, false });
						AddTrackedReg(ClipScreenPosRegs, DstB + TEXT(".xy"));
						if (bHadClipWOnDst) AddTrackedReg(ClipScreenPosWRegs, DstB + TEXT(".z"));
						continue;
					}

					// Propagate engine boilerplate (ScreenPosition/SceneDepth math vs live Fog/PreExposure passthrough)
					if ((A.bIsBoilerplate && B.bIsBoilerplate) ||
						(A.bIsBoilerplate && !B.IsValid()) ||
						(B.bIsBoilerplate && !A.IsValid()) ||
						(Inst.OpCode == TEXT("div") && (A.bIsBoilerplate || B.bIsBoilerplate)) ||
						(bInSceneDepth && (A.bIsBoilerplate || B.bIsBoilerplate)) ||
						(A.bIsBoilerplate && Inst.Args[2].StartsWith(TEXT("l("))) ||
						(B.bIsBoilerplate && Inst.Args[1].StartsWith(TEXT("l("))))
					{
						FExprPin Bp; Bp.bIsBoilerplate = true;
						SetReg(Inst.Args[0], Bp);
						if (bInSceneDepth) AddTrackedReg(SceneDepthRegs, Inst.Args[0]);
						continue;
					}
					if (A.bIsBoilerplate && B.IsValid()) { SetReg(Inst.Args[0], B); continue; }
					if (B.bIsBoilerplate && A.IsValid()) { SetReg(Inst.Args[0], A); continue; }
					if (!A.IsValid() || !B.IsValid()) continue;

					// UE4 DecodeSceneColorForMaterialNode = pow(SceneColorCopy, 4) * 10 * OneOverPreExposure (SceneColorCopyTexture is
					// stored encoded). UE5's SceneColor node already returns linear HDR color, so the WHOLE decode must go:
					// both self-squarings (below) and the "* 10" (here; the literal may be folded into a register with OneOverPreExposure).
					if (Inst.OpCode == TEXT("mul"))
					{
						auto IsTen = [&](const FExprPin& P, const FString& Arg) -> bool
						{
							float Lit = 0.0f;
							if (TryParseSingleLiteral(Arg, Lit) && FMath::IsNearlyEqual(Lit, 10.0f, 0.01f)) return true;
							if (UMaterialExpressionConstant* C = Cast<UMaterialExpressionConstant>(P.Expr))
								return FMath::IsNearlyEqual(C->R, 10.0f, 0.01f);
							if (UMaterialExpressionConstant3Vector* C3 = Cast<UMaterialExpressionConstant3Vector>(P.Expr))
								return FMath::IsNearlyEqual(C3->Constant.R, 10.0f, 0.01f) && FMath::IsNearlyEqual(C3->Constant.G, 10.0f, 0.01f) && FMath::IsNearlyEqual(C3->Constant.B, 10.0f, 0.01f);
							return false;
						};
						if (A.Expr && A.Expr->IsA<UMaterialExpressionSceneColor>() && IsTen(B, Inst.Args[2])) { SetReg(Inst.Args[0], A); continue; }
						if (B.Expr && B.Expr->IsA<UMaterialExpressionSceneColor>() && IsTen(A, Inst.Args[1])) { SetReg(Inst.Args[0], B); continue; }
					}

					// Strip UE4 engine DecodeSceneColor self-squaring (mul r, r, r immediately after SceneColor before cb0[135].z OneOverPreExposure)
					if (Inst.OpCode == TEXT("mul") && A.IsValid() && A.Expr && B.Expr == A.Expr &&
						A.Expr->IsA<UMaterialExpressionSceneColor>())
					{
						SetReg(Inst.Args[0], A);
						continue;
					}

					// Strip Forward Translucent spherical-harmonic diffuse lobe (mul r7, rSH, l(0.886228))
					float ShMulLit = 0.0f;
					if (Inst.OpCode == TEXT("mul") &&
						((Inst.Args[2].StartsWith(TEXT("l(")) && TryParseSingleLiteral(Inst.Args[2], ShMulLit) && FMath::IsNearlyEqual(FMath::Abs(ShMulLit), 0.886228f, 0.001f)) ||
						 (Inst.Args[1].StartsWith(TEXT("l(")) && TryParseSingleLiteral(Inst.Args[1], ShMulLit) && FMath::IsNearlyEqual(FMath::Abs(ShMulLit), 0.886228f, 0.001f))))
					{
						FExprPin Bp; Bp.bIsBoilerplate = true;
						SetReg(Inst.Args[0], Bp);
						continue;
					}

					// Universal DXBC CrossProduct idiom:
					//   mul rT.xyz, A.zxyz, B.yzxy
					//   mad rD.xyz, A.yzxy, B.zxyz, -rT.xyzx   -->  CrossProduct(A, B)
					// (or swapped: A.yzxy * B.zxyz then mad A.zxyz, B.yzxy, -rT  -->  CrossProduct(B, A))
					if (Inst.OpCode == TEXT("mul") && CurrentDstMask.Equals(TEXT("xyz")) &&
						i + 1 < Insts.Num() && Insts[i + 1].OpCode == TEXT("mad") && Insts[i + 1].Args.Num() >= 4)
					{
						FString Dst0Base, Dst0Mask, MadDstBase, MadDstMask;
						SplitRegSwizzle(Inst.Args[0], Dst0Base, Dst0Mask);
						SplitRegSwizzle(Insts[i + 1].Args[0], MadDstBase, MadDstMask);
						if (MadDstMask.Equals(TEXT("xyz")) && Insts[i + 1].Args[3].StartsWith(TEXT("-") + Dst0Base))
						{
							FString A1Base, A1Swiz, B1Base, B1Swiz, A2Base, A2Swiz, B2Base, B2Swiz;
							SplitRegSwizzle(Inst.Args[1], A1Base, A1Swiz);
							SplitRegSwizzle(Inst.Args[2], B1Base, B1Swiz);
							SplitRegSwizzle(Insts[i + 1].Args[1], A2Base, A2Swiz);
							SplitRegSwizzle(Insts[i + 1].Args[2], B2Base, B2Swiz);
							const bool bMulZxyYzx = A1Swiz.StartsWith(TEXT("zxy")) && B1Swiz.StartsWith(TEXT("yzx"));
							const bool bMulYzxZxy = A1Swiz.StartsWith(TEXT("yzx")) && B1Swiz.StartsWith(TEXT("zxy"));
							const bool bMadYzxZxy = A2Swiz.StartsWith(TEXT("yzx")) && B2Swiz.StartsWith(TEXT("zxy"));
							const bool bMadZxyYzx = A2Swiz.StartsWith(TEXT("zxy")) && B2Swiz.StartsWith(TEXT("yzx"));
							const bool bSameRegs = A1Base.Equals(A2Base, ESearchCase::IgnoreCase) && B1Base.Equals(B2Base, ESearchCase::IgnoreCase);
							const bool bSwappedRegs = A1Base.Equals(B2Base, ESearchCase::IgnoreCase) && B1Base.Equals(A2Base, ESearchCase::IgnoreCase);
							if ((bSameRegs || bSwappedRegs) && ((bMulZxyYzx && bMadYzxZxy) || (bMulYzxZxy && bMadZxyYzx)))
							{
								FExprPin VecA = ResolveOperand(A1Base + TEXT(".xyzx"));
								FExprPin VecB = ResolveOperand(B1Base + TEXT(".xyzx"));
								if (VecA.IsValid() && VecB.IsValid() && !VecA.bIsBoilerplate && !VecB.bIsBoilerplate)
								{
									// Cross(X, Y) = X.yzx * Y.zxy - X.zxy * Y.yzx
									const bool bForward = (bSameRegs && bMulZxyYzx && bMadYzxZxy) || (bSwappedRegs && bMulYzxZxy && bMadZxyYzx);
									FExprPin Lhs = bForward ? VecA : VecB;
									FExprPin Rhs = bForward ? VecB : VecA;
									const int32 D = FMath::Max(0, FMath::Min(Lhs.Depth, Rhs.Depth) - 1);
									if (UMaterialExpressionCrossProduct* CrossN = Spawn<UMaterialExpressionCrossProduct>(D))
									{
										ConnectSmart(Lhs.Expr, Lhs.OutputPin, CrossN, TEXT("A"));
										ConnectSmart(Rhs.Expr, Rhs.OutputPin, CrossN, TEXT("B"));
										SetActiveInst(Insts[i + 1]);
										SetReg(Insts[i + 1].Args[0], { CrossN, TEXT(""), 3, D, false });
										i += 1;
										continue;
									}
								}
							}
						}
					}

					// Strip TSlateMaterialShaderPS built-in `OutColor *= InVertex.Color` (mul rX.xyzw, rMat.xyzw, v1.xyzw)
					// so MD_UI materials don't double-multiply Slate's VertexColor!
					if (Inst.OpCode == TEXT("mul") && Material && Material->MaterialDomain == MD_UI &&
						(CurrentDstMask.IsEmpty() || CurrentDstMask.Equals(TEXT("xyzw"))))
					{
						FString B1, S1, B2, S2;
						SplitRegSwizzle(Inst.Args[1], B1, S1);
						SplitRegSwizzle(Inst.Args[2], B2, S2);
						const EInputSemantic* Sem1 = InputSemantics.Find(B1);
						const EInputSemantic* Sem2 = InputSemantics.Find(B2);
						if (Sem2 && *Sem2 == EInputSemantic::VertexColor && A.IsValid())
						{
							SetReg(Inst.Args[0], A);
							continue;
						}
						if (Sem1 && *Sem1 == EInputSemantic::VertexColor && B.IsValid())
						{
							SetReg(Inst.Args[0], B);
							continue;
						}
					}

					// In UE 5.9 BasePassPixelShader (non-UI), BLEND_Additive ignores MP_Opacity, so preserve Emissive * Opacity inline
					if (Inst.OpCode == TEXT("mul") && CurrentDstMask.Equals(TEXT("xyz")) &&
						Material->MaterialDomain == MD_UI && Material->BlendMode == BLEND_Additive &&
						i + 1 < Insts.Num() && Insts[i + 1].Args.Num() >= 2 && Insts[i + 1].Args[0].StartsWith(TEXT("o0")))
					{
						if (A.NumChannels == 1 && B.NumChannels >= 3) { CapturedOpacityPin = A; SetReg(Inst.Args[0], B); continue; }
						if (B.NumChannels == 1 && A.NumChannels >= 3) { CapturedOpacityPin = B; SetReg(Inst.Args[0], A); continue; }
					}

					// Skip BasePassPS Additive Opacity premultiply only for MD_UI where Opacity is evaluated separately
					if (Inst.OpCode == TEXT("mul") && Material->MaterialDomain == MD_UI && Material->BlendMode == BLEND_Additive && CapturedOpacityPin.IsValid() &&
						(A.Expr == CapturedOpacityPin.Expr && A.OutputPin == CapturedOpacityPin.OutputPin))
					{
						SetReg(Inst.Args[0], B);
						continue;
					}
					if (Inst.OpCode == TEXT("mul") && Material->MaterialDomain == MD_UI && Material->BlendMode == BLEND_Additive && CapturedOpacityPin.IsValid() &&
						(B.Expr == CapturedOpacityPin.Expr && B.OutputPin == CapturedOpacityPin.OutputPin))
					{
						SetReg(Inst.Args[0], A);
						continue;
					}

					// Direct Subtract emission for `add Dst, A, -B` and `add Dst, -A, B` (UE 5.8 LWC requires Subtract for FWSVector3 - FWSVector3)
					if (Inst.OpCode == TEXT("add") &&
						((Inst.Args[2].StartsWith(TEXT("-")) && !Inst.Args[1].StartsWith(TEXT("-"))) ||
						 (Inst.Args[1].StartsWith(TEXT("-")) && !Inst.Args[2].StartsWith(TEXT("-")))))
					{
						const bool bSubSecond = Inst.Args[2].StartsWith(TEXT("-"));
						FExprPin PosA = ResolveOperand(bSubSecond ? Inst.Args[1] : Inst.Args[2]);
						FExprPin PosB = ResolveOperand(bSubSecond ? Inst.Args[2].Mid(1) : Inst.Args[1].Mid(1));
						if (PosA.IsValid() && !PosA.bIsBoilerplate && PosB.IsValid() && !PosB.bIsBoilerplate)
						{
							MatchBinaryChannels(PosA, PosB);
							const int32 D = FMath::Max(0, FMath::Min(PosA.Depth, PosB.Depth) - 1);
							UMaterialExpressionSubtract* SubNode = Spawn<UMaterialExpressionSubtract>(D);
							ConnectSmart(PosA.Expr, PosA.OutputPin, SubNode, TEXT("A"));
							ConnectSmart(PosB.Expr, PosB.OutputPin, SubNode, TEXT("B"));
							FExprPin SubPin = { SubNode, TEXT(""), FMath::Max(PosA.NumChannels, PosB.NumChannels), D, false };
							if (Inst.bSaturate)
							{
								UMaterialExpressionSaturate* Sat = Spawn<UMaterialExpressionSaturate>(FMath::Max(0, D - 1));
								ConnectSmart(SubPin.Expr, SubPin.OutputPin, Sat, TEXT(""));
								SubPin = { Sat, TEXT(""), SubPin.NumChannels, FMath::Max(0, D - 1), false };
							}
							SetReg(Inst.Args[0], SubPin);
							continue;
						}
					}

					FExprPin SimplifiedUiUv;
					if (Inst.OpCode == TEXT("mul") && TrySimplifyUiDefaultUvMul(A, B, SimplifiedUiUv))
					{
						OutPin = SimplifiedUiUv;
					}
					else
					{
						MatchBinaryChannels(A, B);
						const int32 D = FMath::Max(0, FMath::Min(A.Depth, B.Depth) - 1);
						UMaterialExpression* Node = nullptr;
						if (Inst.OpCode == TEXT("add") || Inst.OpCode == TEXT("iadd")) Node = Spawn<UMaterialExpressionAdd>(D);
						else if (Inst.OpCode == TEXT("mul")) Node = Spawn<UMaterialExpressionMultiply>(D);
						else if (Inst.OpCode == TEXT("div")) Node = Spawn<UMaterialExpressionDivide>(D);
						else if (Inst.OpCode == TEXT("min") || Inst.OpCode == TEXT("imin") || Inst.OpCode == TEXT("umin")) Node = Spawn<UMaterialExpressionMin>(D);
						else Node = Spawn<UMaterialExpressionMax>(D);
						ConnectSmart(A.Expr, A.OutputPin, Node, TEXT("A"));
						ConnectSmart(B.Expr, B.OutputPin, Node, TEXT("B"));
						OutPin = { Node, TEXT(""), FMath::Max(A.NumChannels, B.NumChannels), D, false };
					}
				}
				else if (Inst.OpCode == TEXT("imad") && Inst.Args.Num() >= 4)
				{
					if (TryHandleRand3DPCG16AndBitAnd(Insts, i))
						continue;

					FExprPin A = ResolveOperand(Inst.Args[1]);
					FExprPin B = ResolveOperand(Inst.Args[2]);
					FExprPin C = ResolveOperand(Inst.Args[3]);
					if (A.IsValid() && B.IsValid() && C.IsValid() && !A.bIsBoilerplate && !B.bIsBoilerplate && !C.bIsBoilerplate)
					{
						MatchBinaryChannels(A, B);
						const int32 D = FMath::Max(0, FMath::Min(A.Depth, B.Depth) - 1);
						UMaterialExpressionMultiply* MulNode = Spawn<UMaterialExpressionMultiply>(D);
						ConnectSmart(A.Expr, A.OutputPin, MulNode, TEXT("A"));
						ConnectSmart(B.Expr, B.OutputPin, MulNode, TEXT("B"));
						FExprPin Prod = { MulNode, TEXT(""), FMath::Max(A.NumChannels, B.NumChannels), D, false };
						MatchBinaryChannels(Prod, C);
						const int32 D2 = FMath::Max(0, FMath::Min(Prod.Depth, C.Depth) - 1);
						UMaterialExpressionAdd* AddNode = Spawn<UMaterialExpressionAdd>(D2);
						ConnectSmart(Prod.Expr, Prod.OutputPin, AddNode, TEXT("A"));
						ConnectSmart(C.Expr, C.OutputPin, AddNode, TEXT("B"));
						OutPin = { AddNode, TEXT(""), FMath::Max(Prod.NumChannels, C.NumChannels), D2, false };
					}
					else if (A.bIsBoilerplate || B.bIsBoilerplate || C.bIsBoilerplate)
					{
						OutPin.bIsBoilerplate = true;
					}
				}
				else if (Inst.OpCode == TEXT("imul") && Inst.Args.Num() >= 4)
				{
					FExprPin A = ResolveOperand(Inst.Args[2]);
					FExprPin B = ResolveOperand(Inst.Args[3]);
					if (A.IsValid() && B.IsValid() && !A.bIsBoilerplate && !B.bIsBoilerplate)
					{
						MatchBinaryChannels(A, B);
						const int32 D = FMath::Max(0, FMath::Min(A.Depth, B.Depth) - 1);
						UMaterialExpressionMultiply* MulNode = Spawn<UMaterialExpressionMultiply>(D);
						ConnectSmart(A.Expr, A.OutputPin, MulNode, TEXT("A"));
						ConnectSmart(B.Expr, B.OutputPin, MulNode, TEXT("B"));
						FExprPin Prod = { MulNode, TEXT(""), FMath::Max(A.NumChannels, B.NumChannels), D, false };
						if (!Inst.Args[1].Equals(TEXT("null"), ESearchCase::IgnoreCase))
							SetReg(Inst.Args[1], Prod);
						if (!Inst.Args[0].Equals(TEXT("null"), ESearchCase::IgnoreCase))
							SetReg(Inst.Args[0], MakeConst(0.0f, D));
						continue;
					}
				}
				else if (Inst.OpCode == TEXT("mad") && Inst.Args.Num() >= 4)
				{
					const bool bInSceneDepth = IsTrackedReg(SceneDepthRegs, Inst.Args[1]) ||
						IsTrackedReg(SceneDepthRegs, Inst.Args[2]) ||
						IsTrackedReg(SceneDepthRegs, Inst.Args[3]);
					if (Material && Material->MaterialDomain == MD_PostProcess &&
						Inst.Args[2].Contains(ViewCbPrefix + TEXT("[65]")) && Inst.Args[3].Contains(ViewCbPrefix + TEXT("[65]")))
					{
						const FString SrcLane = CanonicalSingleRegLane(Inst.Args[1]);
						if (const FPpSceneTexSample* FoundZ = PpDeviceZSamples.Find(SrcLane))
						{
							const FPpSceneTexSample Smp = *FoundZ;
							FString Cb2B, Cb2S;
							SplitRegSwizzle(Inst.Args[2], Cb2B, Cb2S);
							FExprPin Bp; Bp.bIsBoilerplate = true;
							SetReg(Inst.Args[0], Bp);
							AddTrackedReg(SceneDepthRegs, Inst.Args[0]);
							const FString DstLane = CanonicalSingleRegLane(Inst.Args[0]);
							if (!DstLane.IsEmpty())
							{
								if (Cb2S.StartsWith(TEXT("z"))) PpDeviceZMulZSamples.Add(DstLane, Smp);
								else if (Cb2S.StartsWith(TEXT("x"))) PpDeviceZAddZSamples.Add(DstLane, Smp);
							}
							continue;
						}
					}
					if ((IsTrackedReg(MacroUvOffsetRegs, Inst.Args[1]) || IsTrackedReg(ClipScreenPosRegs, Inst.Args[1])) &&
						Inst.Args[2].Contains(TEXT("[4].")) &&
						!Inst.Args[2].StartsWith(ViewCbPrefix + TEXT("[")) &&
						!Inst.Args[2].StartsWith(TEXT("-")))
					{
						float LitC[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
						if (TryParseLiteralArray4(Inst.Args[3], LitC) &&
							FMath::IsNearlyEqual(LitC[0], 0.5f, 0.01f) &&
							FMath::IsNearlyEqual(LitC[1], 0.5f, 0.01f))
						{
							if (UMaterialExpression* MacroUV = SpawnByClassPath(TEXT("/Script/Engine.MaterialExpressionParticleMacroUV"), 7))
							{
								SetReg(Inst.Args[0], { MacroUV, TEXT(""), 2, 7, false });
								continue;
							}
						}
					}
					// MD_DeferredDecal: `mad r0.xyz, r0.xyzx, l(0.5, 0.5, 0.5, 0), l(0.5, 0.5, 0.5, 0)` maps
					// decal projection space [-1..1] to Decal UV [0..1] where .yz is TexCoord0!
					if (Material && Material->MaterialDomain == MD_DeferredDecal && CurrentDstMask.Equals(TEXT("xyz")))
					{
						float LitB = 0.0f, LitC = 0.0f;
						if (TryParseSingleLiteral(Inst.Args[2], LitB) && TryParseSingleLiteral(Inst.Args[3], LitC) &&
						    FMath::IsNearlyEqual(LitB, 0.5f, 0.01f) && FMath::IsNearlyEqual(LitC, 0.5f, 0.01f))
						{
							// DeferredDecal.usf swaps .zyx -> .xy for UV, so DecalPos.y=UV.v and DecalPos.z=UV.u
							FExprPin TC0 = GetOrSpawnTexCoord(0);
							FExprPin TC0U = ApplyMask(TC0, TEXT("x"), false);
							FExprPin TC0V = ApplyMask(TC0, TEXT("y"), false);
							FExprPin DecalPos = CombinePins(CombinePins(MakeConst(0.5f, 7), TC0V), TC0U);
							SetReg(Inst.Args[0], DecalPos);
							continue;
						}
					}

					// ViewportUVToBufferUV passthrough (ViewCb[130].xy + ViewCb[129].xy) & PPInput0 (cb0[5] + cb0[4])
					if ((Inst.Args[1].Contains(ViewCbPrefix + TEXT("[130]")) || Inst.Args[2].Contains(ViewCbPrefix + TEXT("[130]"))) &&
						Inst.Args[3].Contains(ViewCbPrefix + TEXT("[129]")))
					{
						FExprPin UvPin = ResolveOperand(Inst.Args[1].Contains(ViewCbPrefix + TEXT("[130]")) ? Inst.Args[2] : Inst.Args[1]);
						if (UvPin.IsValid() && !UvPin.bIsBoilerplate)
						{
							SetReg(Inst.Args[0], UvPin);
							continue;
						}
					}
					if (Material && Material->MaterialDomain == MD_PostProcess && !MaterialCbPrefix.Equals(TEXT("cb0")) && !ViewCbPrefix.Equals(TEXT("cb0")) &&
						(Inst.Args[1].Contains(TEXT("cb0[5]")) || Inst.Args[2].Contains(TEXT("cb0[5]"))) &&
						Inst.Args[3].Contains(TEXT("cb0[4]")))
					{
						FExprPin UvPin = ResolveOperand(Inst.Args[1].Contains(TEXT("cb0[5]")) ? Inst.Args[2] : Inst.Args[1]);
						if (UvPin.IsValid() && !UvPin.bIsBoilerplate)
						{
							SetReg(Inst.Args[0], UvPin);
							continue;
						}
					}
					// Engine PPI_WorldNormal already returns [-1,1], so strip redundant `mad dst, norm, 2.0, -1.0`
					if (IsTrackedReg(EngineWorldNormalRawRegs, Inst.Args[1]))
					{
						float LitB4[4] = {}, LitC4[4] = {};
						if (TryParseLiteralArray4(Inst.Args[2], LitB4) && TryParseLiteralArray4(Inst.Args[3], LitC4))
						{
							const int32 Ch0 = SwizzleCharToIndex(CurrentDstMask.IsEmpty() ? TEXT('x') : CurrentDstMask[0]);
							if (FMath::IsNearlyEqual(LitB4[Ch0], 2.0f, 0.01f) && FMath::IsNearlyEqual(LitC4[Ch0], -1.0f, 0.01f))
							{
								FExprPin NormPin = ResolveOperand(Inst.Args[1]);
								if (NormPin.IsValid() && !NormPin.bIsBoilerplate)
								{
									SetReg(Inst.Args[0], NormPin);
									continue;
								}
							}
						}
					}

					FExprPin A = ResolveOperand(Inst.Args[1]);
					FExprPin B = ResolveOperand(Inst.Args[2]);
					FExprPin C = ResolveOperand(Inst.Args[3]);

					if (bIsSingleLayerWater && A.IsValid() && !A.bIsBoilerplate && Inst.Args[3].StartsWith(TEXT("-")))
					{
						float Lit155 = 0.0f;
						if (TryParseSingleLiteral(Inst.Args[2], Lit155) && FMath::IsNearlyEqual(Lit155, 1.55f, 0.01f) &&
							!CapturedSlwPhaseG.IsValid())
						{
							CapturedSlwPhaseG = A;
						}
					}

					const bool bALit = Inst.Args[1].StartsWith(TEXT("l("));
					const bool bBLit = Inst.Args[2].StartsWith(TEXT("l("));
					const bool bACb0 = Inst.Args[1].Contains(ViewCbPrefix + TEXT("["));
					const bool bBCb0 = Inst.Args[2].Contains(ViewCbPrefix + TEXT("["));
					// Capture tangent-space normal at View[138] (NormalOverrideParameter: xyz=0, w=1)
					if (Inst.Args[3].Contains(ViewCbPrefix + TEXT("[138]")) && A.IsValid() && B.IsValid())
					{
						FExprPin NormPin;
						if (Inst.Args[1].Contains(ViewCbPrefix + TEXT("[138]")) && !B.bIsBoilerplate)
						{
							NormPin = B;
						}
						else if (Inst.Args[2].Contains(ViewCbPrefix + TEXT("[138]")) && !A.bIsBoilerplate)
						{
							NormPin = A;
						}
						else if (!A.bIsBoilerplate && !B.bIsBoilerplate)
						{
							MatchBinaryChannels(A, B);
							const int32 D = FMath::Max(0, FMath::Min(A.Depth, B.Depth) - 1);
							UMaterialExpressionMultiply* MulNode = Spawn<UMaterialExpressionMultiply>(D);
							ConnectSmart(A.Expr, A.OutputPin, MulNode, TEXT("A"));
							ConnectSmart(B.Expr, B.OutputPin, MulNode, TEXT("B"));
							NormPin = { MulNode, TEXT(""), FMath::Max(A.NumChannels, B.NumChannels), D, false };
						}
						if (NormPin.IsValid())
						{
							if (!CapturedNormalPin.IsValid())
							{
								CapturedNormalPin = NormPin;
							}
							SetReg(Inst.Args[0], NormPin);
							continue;
						}
					}
					else if ((Inst.Args[1].Contains(ViewCbPrefix + TEXT("[138]")) || Inst.Args[2].Contains(ViewCbPrefix + TEXT("[138]"))) && A.IsValid() && B.IsValid())
					{
						FExprPin WsNorm = Inst.Args[1].Contains(ViewCbPrefix + TEXT("[138]")) ? B : A;
						if (WsNorm.IsValid() && !WsNorm.bIsBoilerplate)
						{
							if (!CapturedNormalPin.IsValid())
							{
								CapturedNormalPin = WsNorm;
								if (Material) Material->bTangentSpaceNormal = false;
							}
							SetReg(Inst.Args[0], WsNorm);
							continue;
						}
					}
					const bool bIsView139 = Inst.Args[1].Contains(ViewCbPrefix + TEXT("[139]")) || Inst.Args[2].Contains(ViewCbPrefix + TEXT("[139]"));
					if (bIsView139)
					{
						if (A.IsValid() && B.bIsBoilerplate && (C.bIsBoilerplate || !C.IsValid()))
						{
							if (!CapturedRoughnessPin.IsValid() && Material && Material->BlendMode == BLEND_Translucent)
								CapturedRoughnessPin = A;
							SetReg(Inst.Args[0], A);
							continue;
						}
						if (B.IsValid() && A.bIsBoilerplate && (C.bIsBoilerplate || !C.IsValid()))
						{
							if (!CapturedRoughnessPin.IsValid() && Material && Material->BlendMode == BLEND_Translucent)
								CapturedRoughnessPin = B;
							SetReg(Inst.Args[0], B);
							continue;
						}
					}
					const bool bIsView136 = Inst.Args[1].Contains(ViewCbPrefix + TEXT("[136]")) || Inst.Args[2].Contains(ViewCbPrefix + TEXT("[136]"));
					if (bIsView136)
					{
						if (A.IsValid() && !A.bIsBoilerplate && B.bIsBoilerplate && (C.bIsBoilerplate || !C.IsValid()))
						{
							if (!CapturedBaseColorPin.IsValid() && Material && Material->BlendMode == BLEND_Translucent)
								CapturedBaseColorPin = A;
							SetReg(Inst.Args[0], A);
							continue;
						}
						if (B.IsValid() && !B.bIsBoilerplate && A.bIsBoilerplate && (C.bIsBoilerplate || !C.IsValid()))
						{
							if (!CapturedBaseColorPin.IsValid() && Material && Material->BlendMode == BLEND_Translucent)
								CapturedBaseColorPin = B;
							SetReg(Inst.Args[0], B);
							continue;
						}
					}
					const bool bIsView145 = Inst.Args[1].Contains(ViewCbPrefix + TEXT("[145]")) || Inst.Args[2].Contains(ViewCbPrefix + TEXT("[145]"));
					if (bIsView145)
					{
						if (bIsDeferredGBuffer && Material->BlendMode != BLEND_Translucent && Material->BlendMode != BLEND_Additive &&
							!Material->GetShadingModels().HasShadingModel(MSM_Unlit) && C.IsValid() && !C.bIsBoilerplate)
						{
							SetReg(Inst.Args[0], C);
						}
						else
						{
							FExprPin Bp; Bp.bIsBoilerplate = true;
							SetReg(Inst.Args[0], Bp);
						}
						continue;
					}
					// Convert ScreenPositionScaleBias (cb0[66]) Clip UV [-1,1] -> ViewportUV [0,1] for SceneColor
					if (Inst.Args[2].Contains(ViewCbPrefix + TEXT("[66]")) && Inst.Args[3].Contains(ViewCbPrefix + TEXT("[66]")) &&
						A.IsValid() && !A.bIsBoilerplate)
					{
						const int32 D = FMath::Max(0, A.Depth - 2);
						UMaterialExpressionConstant2Vector* ScaleC2 = Spawn<UMaterialExpressionConstant2Vector>(D + 2);
						if (ScaleC2) { ScaleC2->R = 0.5f; ScaleC2->G = -0.5f; }
						UMaterialExpressionConstant2Vector* BiasC2 = Spawn<UMaterialExpressionConstant2Vector>(D + 1);
						if (BiasC2) { BiasC2->R = 0.5f; BiasC2->G = 0.5f; }
						UMaterialExpressionMultiply* MulN = Spawn<UMaterialExpressionMultiply>(D + 1);
						ConnectSmart(A.Expr, A.OutputPin, MulN, TEXT("A"));
						ConnectSmart(ScaleC2, TEXT(""), MulN, TEXT("B"));
						UMaterialExpressionAdd* AddN = Spawn<UMaterialExpressionAdd>(D);
						ConnectSmart(MulN, TEXT(""), AddN, TEXT("A"));
						ConnectSmart(BiasC2, TEXT(""), AddN, TEXT("B"));
						FString DstBase, DstMask;
						SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
						SceneColorUvRegs.Add(DstBase);
						SetReg(Inst.Args[0], { AddN, TEXT(""), 2, D, false });
						continue;
					}
					if ((bACb0 || bBCb0) && (bALit || bBLit || (A.bIsBoilerplate && B.bIsBoilerplate)) && C.bIsBoilerplate)
					{
						FExprPin Bp; Bp.bIsBoilerplate = true;
						SetReg(Inst.Args[0], Bp);
						if (bInSceneDepth) AddTrackedReg(SceneDepthRegs, Inst.Args[0]);
						continue;
					}
					if ((bACb0 || bBCb0) && (bALit || bBLit) && C.IsValid() &&
						(Inst.Args[1].Contains(TEXT("[136]")) || Inst.Args[2].Contains(TEXT("[136]")) ||
						 Inst.Args[1].Contains(TEXT("[137]")) || Inst.Args[2].Contains(TEXT("[137]"))))
					{
						SetReg(Inst.Args[0], C);
						continue;
					}
					// Strip Forward Translucent spherical-harmonic diffuse lobe (mul rSH, rBaseColor, vInterpolator; mul r7, rSH, l(0.886228))
					float ShLit = 0.0f;
					if (bBLit && TryParseSingleLiteral(Inst.Args[2], ShLit) && FMath::IsNearlyEqual(FMath::Abs(ShLit), 0.886228f, 0.001f))
					{
						FExprPin Bp; Bp.bIsBoilerplate = true;
						SetReg(Inst.Args[0], Bp);
						continue;
					}
					if ((bACb0 || bBCb0) && bInSceneDepth)
					{
						if (A.bIsBoilerplate && B.bIsBoilerplate && C.IsValid())
						{
							SetReg(Inst.Args[0], C);
							continue;
						}
						FExprPin Bp; Bp.bIsBoilerplate = true;
						SetReg(Inst.Args[0], Bp);
						AddTrackedReg(SceneDepthRegs, Inst.Args[0]);
						continue;
					}
					if (bInSceneDepth)
					{
						if ((A.bIsBoilerplate || B.bIsBoilerplate) && C.bIsBoilerplate)
						{
							FExprPin Bp; Bp.bIsBoilerplate = true;
							SetReg(Inst.Args[0], Bp);
							AddTrackedReg(SceneDepthRegs, Inst.Args[0]);
							continue;
						}
						if (C.bIsBoilerplate && A.IsValid() && B.IsValid())
						{
							MatchBinaryChannels(A, B);
							const int32 D = FMath::Max(0, FMath::Min(A.Depth, B.Depth) - 1);
							UMaterialExpressionMultiply* MulNode = Spawn<UMaterialExpressionMultiply>(D);
							ConnectSmart(A.Expr, A.OutputPin, MulNode, TEXT("A"));
							ConnectSmart(B.Expr, B.OutputPin, MulNode, TEXT("B"));
							OutPin = { MulNode, TEXT(""), FMath::Max(A.NumChannels, B.NumChannels), D, false };
							SetReg(Inst.Args[0], OutPin);
							continue;
						}
					}
					if (A.IsValid() && !bALit && B.bIsBoilerplate && (C.bIsBoilerplate || !C.IsValid()))
					{
						SetReg(Inst.Args[0], A);
						continue;
					}
					if (B.IsValid() && !bBLit && A.bIsBoilerplate && (C.bIsBoilerplate || !C.IsValid()))
					{
						SetReg(Inst.Args[0], B);
						continue;
					}
					if ((A.bIsBoilerplate || B.bIsBoilerplate) && (C.bIsBoilerplate || !C.IsValid() || Inst.Args[3].StartsWith(TEXT("l("))))
					{
						FExprPin Bp; Bp.bIsBoilerplate = true;
						SetReg(Inst.Args[0], Bp);
						if (bInSceneDepth) AddTrackedReg(SceneDepthRegs, Inst.Args[0]);
						continue;
					}
					if ((A.bIsBoilerplate || B.bIsBoilerplate) && C.IsValid())
					{
						SetReg(Inst.Args[0], C);
						continue;
					}
					if (A.IsValid() && B.IsValid())
					{
						FExprPin Prod;
						if (!TrySimplifyUiDefaultUvMul(A, B, Prod))
						{
							MatchBinaryChannels(A, B);
							const int32 D = FMath::Max(0, FMath::Min(A.Depth, B.Depth) - 1);
							UMaterialExpressionMultiply* MulNode = Spawn<UMaterialExpressionMultiply>(D);
							ConnectSmart(A.Expr, A.OutputPin, MulNode, TEXT("A"));
							ConnectSmart(B.Expr, B.OutputPin, MulNode, TEXT("B"));
							Prod = { MulNode, TEXT(""), FMath::Max(A.NumChannels, B.NumChannels), D, false };
						}
						if (C.IsValid() && !C.bIsBoilerplate)
						{
							MatchBinaryChannels(Prod, C);
							const int32 D2 = FMath::Max(0, FMath::Min(Prod.Depth, C.Depth) - 1);
							UMaterialExpressionAdd* AddNode = Spawn<UMaterialExpressionAdd>(D2);
							ConnectSmart(Prod.Expr, Prod.OutputPin, AddNode, TEXT("A"));
							ConnectSmart(C.Expr, C.OutputPin, AddNode, TEXT("B"));
							OutPin = { AddNode, TEXT(""), FMath::Max(Prod.NumChannels, C.NumChannels), D2, false };
						}
						else
						{
							OutPin = Prod;
						}
					}
					else if (C.IsValid() && !C.bIsBoilerplate)
					{
						OutPin = C;
					}
				}
				else if ((Inst.OpCode == TEXT("dp2") || Inst.OpCode == TEXT("dp3") || Inst.OpCode == TEXT("dp4")) && Inst.Args.Num() >= 3)
				{
					FExprPin A = ResolveOperand(Inst.Args[1]);
					FExprPin B = ResolveOperand(Inst.Args[2]);
					// LightFunctionPixelShader: GreyScale = dot(Color, .3f/.3333f). Keep the color itself; UE5 applies the same greyscale.
					if (Material && Material->MaterialDomain == MD_LightFunction && Inst.OpCode == TEXT("dp3"))
					{
						float Lit = 0.0f;
						if (TryParseSingleLiteral(Inst.Args[2], Lit) && FMath::IsNearlyEqual(Lit, 0.3f, 0.04f) && A.IsValid() && !A.bIsBoilerplate)
							CapturedLightFunctionColor = A;
						else if (TryParseSingleLiteral(Inst.Args[1], Lit) && FMath::IsNearlyEqual(Lit, 0.3f, 0.04f) && B.IsValid() && !B.bIsBoilerplate)
							CapturedLightFunctionColor = B;
					}
					if (Inst.OpCode == TEXT("dp3"))
					{
						if (A.bIsBoilerplate && B.IsValid() && B.NumChannels >= 3)
						{
							if (!CachedVertexNormalWS) CachedVertexNormalWS = Spawn<UMaterialExpressionVertexNormalWS>(7);
							A = { CachedVertexNormalWS, TEXT(""), 3, 7, false };
						}
						else if (B.bIsBoilerplate && A.IsValid() && A.NumChannels >= 3)
						{
							if (!CachedVertexNormalWS) CachedVertexNormalWS = Spawn<UMaterialExpressionVertexNormalWS>(7);
							B = { CachedVertexNormalWS, TEXT(""), 3, 7, false };
						}
					}
					if (A.IsValid() && B.IsValid())
					{
						MatchBinaryChannels(A, B);
						const int32 D = FMath::Max(0, FMath::Min(A.Depth, B.Depth) - 1);
						UMaterialExpressionDotProduct* Dot = Spawn<UMaterialExpressionDotProduct>(D);
						ConnectSmart(A.Expr, A.OutputPin, Dot, TEXT("A"));
						ConnectSmart(B.Expr, B.OutputPin, Dot, TEXT("B"));
						OutPin = { Dot, TEXT(""), 1, D, false };
					}
					else if (A.bIsBoilerplate || B.bIsBoilerplate)
					{
						OutPin.bIsBoilerplate = true;
					}
				}
				else if (TryHandleUnaryOp(Inst, OutPin))
				{
				}
				else if (Inst.OpCode == TEXT("sincos") && Inst.Args.Num() >= 3)
				{
					FExprPin Angle = ResolveOperand(Inst.Args[2]);
					if (Angle.IsValid())
					{
						const int32 D = FMath::Max(0, Angle.Depth - 1);
						if (!Inst.Args[0].Equals(TEXT("null"), ESearchCase::IgnoreCase))
						{
							UMaterialExpressionSine* SinNode = Spawn<UMaterialExpressionSine>(D);
							if (SinNode) SinNode->Period = UE_TWO_PI;
							ConnectSmart(Angle.Expr, Angle.OutputPin, SinNode, TEXT(""));
							SetReg(Inst.Args[0], { SinNode, TEXT(""), Angle.NumChannels, D, false });
						}
						if (!Inst.Args[1].Equals(TEXT("null"), ESearchCase::IgnoreCase))
						{
							UMaterialExpressionCosine* CosNode = Spawn<UMaterialExpressionCosine>(D);
							if (CosNode) CosNode->Period = UE_TWO_PI;
							ConnectSmart(Angle.Expr, Angle.OutputPin, CosNode, TEXT(""));
							SetReg(Inst.Args[1], { CosNode, TEXT(""), Angle.NumChannels, D, false });
						}
						continue;
					}
				}
				else if ((Inst.OpCode == TEXT("discard_nz") || Inst.OpCode == TEXT("discard_z")) && Inst.Args.Num() >= 1)
				{
					FExprPin MaskPin;
					FString CondBase, CondSwiz;
					SplitRegSwizzle(Inst.Args[0], CondBase, CondSwiz);
					const FString CondLane = CondSwiz.IsEmpty() ? TEXT("x") : CondSwiz.Left(1);
					const FString CondKey = CondBase + TEXT(".") + CondLane;
					const float ClipVal = Material ? Material->OpacityMaskClipValue : 0.3333f;
					auto IsZeroConstExpr = [](UMaterialExpression* E) -> bool
					{
						const UMaterialExpressionConstant* C = Cast<UMaterialExpressionConstant>(E);
						return C && FMath::IsNearlyZero(C->R, 1e-4f);
					};
					if (const FCompareCond* Cmp = CompareConds.Find(CondKey))
					{
						// Discard when (discard_nz && cond_true) or (discard_z && !cond_true):
						// Keep when (A - B >= 0) for (lt+discard_nz) or (ge+discard_z), or (B - A >= 0) for (ge+discard_nz) or (lt+discard_z)
						const bool bUseBMinusA =
							(Cmp->Op == ECompareOp::Ge && Inst.OpCode == TEXT("discard_nz")) ||
							(Cmp->Op == ECompareOp::Lt && Inst.OpCode == TEXT("discard_z"));
						const FExprPin& PosSide = bUseBMinusA ? Cmp->B : Cmp->A;
						const FExprPin& NegSide = bUseBMinusA ? Cmp->A : Cmp->B;

						if (PosSide.IsValid() && (!NegSide.IsValid() || IsZeroConstExpr(NegSide.Expr)))
						{
							MaskPin = PosSide;
							if (UMaterialExpressionSubtract* Sub = Cast<UMaterialExpressionSubtract>(MaskPin.Expr))
							{
								float SubVal = 0.0f;
								bool bHasSubVal = false;
								if (!Sub->B.Expression) { SubVal = Sub->ConstB; bHasSubVal = true; }
								else if (const UMaterialExpressionConstant* BC = Cast<UMaterialExpressionConstant>(Sub->B.Expression)) { SubVal = BC->R; bHasSubVal = true; }
								if (Sub->A.Expression && bHasSubVal)
								{
									if (FMath::IsNearlyEqual(SubVal, ClipVal, 1e-3f))
									{
										MaskPin = { Sub->A.Expression, TEXT(""), 1, MaskPin.Depth + 1, false };
									}
									else
									{
										UMaterialExpressionAdd* Rebias = Spawn<UMaterialExpressionAdd>(MaskPin.Depth);
										if (Rebias) Rebias->ConstB = ClipVal - SubVal;
										ConnectSmart(Sub->A.Expression, TEXT(""), Rebias, TEXT("A"));
										MaskPin = { Rebias, TEXT(""), 1, MaskPin.Depth, false };
									}
								}
							}
							else if (UMaterialExpressionAdd* AddN = Cast<UMaterialExpressionAdd>(MaskPin.Expr))
							{
								float AddVal = 0.0f;
								bool bHasAddVal = false;
								if (!AddN->B.Expression) { AddVal = AddN->ConstB; bHasAddVal = true; }
								else if (const UMaterialExpressionConstant* BC = Cast<UMaterialExpressionConstant>(AddN->B.Expression)) { AddVal = BC->R; bHasAddVal = true; }
								if (AddN->A.Expression && bHasAddVal && AddVal < 0.0f)
								{
									const float SubVal = -AddVal;
									if (FMath::IsNearlyEqual(SubVal, ClipVal, 1e-3f))
									{
										MaskPin = { AddN->A.Expression, TEXT(""), 1, MaskPin.Depth + 1, false };
									}
									else
									{
										UMaterialExpressionAdd* Rebias = Spawn<UMaterialExpressionAdd>(MaskPin.Depth);
										if (Rebias) Rebias->ConstB = ClipVal - SubVal;
										ConnectSmart(AddN->A.Expression, TEXT(""), Rebias, TEXT("A"));
										MaskPin = { Rebias, TEXT(""), 1, MaskPin.Depth, false };
									}
								}
							}
						}
						else if (PosSide.IsValid() && NegSide.IsValid())
						{
							if (const UMaterialExpressionConstant* NC = Cast<UMaterialExpressionConstant>(NegSide.Expr);
								NC && FMath::IsNearlyEqual(NC->R, ClipVal, 1e-3f))
							{
								MaskPin = PosSide;
							}
							else
							{
								FExprPin PA = PosSide, PB = NegSide;
								MatchBinaryChannels(PA, PB);
								const int32 D = FMath::Max(0, FMath::Min(PA.Depth, PB.Depth) - 1);
								UMaterialExpressionSubtract* SubN = Spawn<UMaterialExpressionSubtract>(D);
								ConnectSmart(PA.Expr, PA.OutputPin, SubN, TEXT("A"));
								ConnectSmart(PB.Expr, PB.OutputPin, SubN, TEXT("B"));
								UMaterialExpressionAdd* Rebias = Spawn<UMaterialExpressionAdd>(FMath::Max(0, D - 1));
								if (Rebias) Rebias->ConstB = ClipVal;
								ConnectSmart(SubN, TEXT(""), Rebias, TEXT("A"));
								MaskPin = { Rebias, TEXT(""), 1, FMath::Max(0, D - 1), false };
							}
						}
					}
					if (!MaskPin.IsValid())
					{
						MaskPin = ResolveOperand(Inst.Args[0]);
					}
					if (MaskPin.IsValid())
						CapturedOpacityMaskPin = MaskPin;
					continue;
				}
				else if (Inst.OpCode.StartsWith(TEXT("sample")) && Inst.Args.Num() >= 3)
				{
					FExprPin UV = ResolveOperand(Inst.Args[1]);
					// Post process material: loose texture = PostProcessInput_0 (SceneTexture:PostProcessInput0 in UE5)
					if (Material && Material->MaterialDomain == MD_PostProcess && PsLooseTextureRegs.Num() > 0 && !Inst.bIsTex3D)
					{
						FString LTexBase, LTexSwiz;
						SplitRegSwizzle(Inst.Args[2], LTexBase, LTexSwiz);
						if (PsLooseTextureRegs.Contains(LTexBase))
						{
							const int32 D = FMath::Max(1, UV.IsValid() ? UV.Depth - 1 : 6);
							UMaterialExpressionSceneTexture* St = Spawn<UMaterialExpressionSceneTexture>(D);
							if (St)
							{
								St->SceneTextureId = PPI_PostProcessInput0;
								St->bFiltered = Inst.OpCode.StartsWith(TEXT("sample"));
								if (UV.IsValid() && !UV.bIsBoilerplate && UV.Expr)
								{
									FExprPin SafeUv = UV.NumChannels > 2 ? ApplyMask(UV, TEXT("xy"), true) : UV;
									if (SafeUv.Expr)
										ConnectSmart(SafeUv.Expr, SafeUv.OutputPin, St, TEXT("Coordinates"));
								}
							}
							FExprPin StPin = { St, TEXT("Color"), 4, D, false };
							if (!LTexSwiz.IsEmpty() && !LTexSwiz.Equals(TEXT("xyzw"), ESearchCase::IgnoreCase))
								StPin = ApplyMask(StPin, LTexSwiz, false);
							SetReg(Inst.Args[0], StPin);
							continue;
						}
					}
					if (TryHandleRvtPhysicalSample(Inst))
					{
						continue;
					}
					FString TexReg = Inst.Args[2];
					FString TexBase, TexSwiz;
					SplitRegSwizzle(TexReg, TexBase, TexSwiz);

					if (!PsTextureSlots.Contains(TexBase) && !Inst.bIsTex3D && Inst.OpCode == TEXT("sample_l"))
					{
						FString DstB, DstM;
						SplitRegSwizzle(Inst.Args[0], DstB, DstM);
						const FExprPin CleanUv = (UV.IsValid() && !UV.bIsBoilerplate) ? UV : FExprPin();
						const int32 SampleD = FMath::Max(1, CleanUv.IsValid() ? CleanUv.Depth - 1 : 6);
						auto MaskToBits = [](const FString& M) -> uint8
						{
							if (M.IsEmpty()) return 0xF;
							uint8 Bits = 0;
							for (int32 ci = 0; ci < M.Len(); ++ci)
								Bits |= static_cast<uint8>(1u << SwizzleCharToIndex(M[ci]));
							return Bits;
						};
						auto ReadUsesMask = [&](const FString& Op, const FString& TargetBase, uint8 ActiveBits) -> bool
						{
							FString OB, OS;
							SplitRegSwizzle(Op, OB, OS);
							if (!OB.Equals(TargetBase, ESearchCase::IgnoreCase)) return false;
							FString OE = ComputeEffectiveSwizzle(OS, false);
							if (OE.IsEmpty()) return true;
							for (int32 ci = 0; ci < OE.Len(); ++ci)
							{
								if ((ActiveBits & (1u << SwizzleCharToIndex(OE[ci]))) != 0)
									return true;
							}
							return false;
						};
						uint8 ActiveMask = MaskToBits(DstM);
						bool bIsSkyView = false, bIsSkyDisk = false, bFeedsCb65 = false, bFeedsWorldNormal = false, bFeedsCb46 = false;
						for (int32 k = i + 1; k < Insts.Num() && ActiveMask != 0; ++k)
						{
							const FDxbcInstruction& NI = Insts[k];
							if (NI.OpCode == TEXT("mul") && NI.Args.Num() >= 3 && k <= i + 6)
							{
								if (k == i + 1 &&
									((ReadUsesMask(NI.Args[1], DstB, ActiveMask) && NI.Args[2].Contains(ViewCbPrefix + TEXT("[178]"))) ||
									 (ReadUsesMask(NI.Args[2], DstB, ActiveMask) && NI.Args[1].Contains(ViewCbPrefix + TEXT("[178]")))))
								{
									bIsSkyView = true;
									break;
								}
								if ((ReadUsesMask(NI.Args[1], DstB, ActiveMask) && NI.Args[2].Contains(ViewCbPrefix + TEXT("[167]"))) ||
									(ReadUsesMask(NI.Args[2], DstB, ActiveMask) && NI.Args[1].Contains(ViewCbPrefix + TEXT("[167]"))))
								{
									bIsSkyDisk = true;
									break;
								}
							}
							if (NI.OpCode == TEXT("max") && NI.Args.Num() >= 3 && k <= i + 5 &&
								(ReadUsesMask(NI.Args[1], DstB, ActiveMask) || ReadUsesMask(NI.Args[2], DstB, ActiveMask)) &&
								k + 1 < Insts.Num() && Insts[k + 1].Args.Num() >= 3 &&
								Insts[k + 1].Args[2].Contains(ViewCbPrefix + TEXT("[46]")))
							{
								bFeedsCb46 = true;
								break;
							}
							if (NI.OpCode == TEXT("mad") && NI.Args.Num() >= 4 && ReadUsesMask(NI.Args[1], DstB, ActiveMask))
							{
								if (NI.Args[2].Contains(ViewCbPrefix + TEXT("[65]")) && NI.Args[3].Contains(ViewCbPrefix + TEXT("[65]")))
								{
									bFeedsCb65 = true;
									break;
								}
								if (NI.Args[2].Contains(ViewCbPrefix + TEXT("[46]")))
								{
									bFeedsCb46 = true;
									break;
								}
								if (k <= i + 6)
								{
									float LitB4[4] = {}, LitC4[4] = {};
									if (TryParseLiteralArray4(NI.Args[2], LitB4) && TryParseLiteralArray4(NI.Args[3], LitC4))
									{
										FString NDstB, NDstM;
										SplitRegSwizzle(NI.Args[0], NDstB, NDstM);
										const int32 Ch0 = SwizzleCharToIndex(NDstM.IsEmpty() ? TEXT('x') : NDstM[0]);
										if (FMath::IsNearlyEqual(LitB4[Ch0], 2.0f, 0.01f) && FMath::IsNearlyEqual(LitC4[Ch0], -1.0f, 0.01f))
										{
											bFeedsWorldNormal = true;
											break;
										}
									}
								}
							}
							if (NI.Args.Num() >= 1 && !NI.OpCode.StartsWith(TEXT("if")) && !NI.OpCode.Equals(TEXT("else")) && !NI.OpCode.Equals(TEXT("endif")))
							{
								FString WDstB, WDstM;
								SplitRegSwizzle(NI.Args[0], WDstB, WDstM);
								if (WDstB.Equals(DstB, ESearchCase::IgnoreCase))
								{
									ActiveMask &= ~MaskToBits(WDstM);
								}
							}
						}
						auto SwizSceneTexPin = [&](UMaterialExpression* Expr, int32 DepthVal) -> FExprPin
						{
							FExprPin BasePin = { Expr, TEXT("Color"), 4, DepthVal, false };
							if (TexSwiz.IsEmpty() && DstM.IsEmpty()) return BasePin;
							const FString FullSwiz = TexSwiz.Len() >= 4 ? TexSwiz : (TexSwiz + FString(TEXT("xyzw")).Mid(TexSwiz.Len()));
							const FString UseMask = DstM.IsEmpty() ? FString(TEXT("xyzw")) : DstM;
							FString MapSwiz;
							for (int32 li = 0; li < UseMask.Len(); ++li)
							{
								const int32 SlotIdx = FMath::Clamp(SwizzleCharToIndex(UseMask[li]), 0, FullSwiz.Len() - 1);
								MapSwiz.AppendChar(FullSwiz[SlotIdx]);
							}
							if (MapSwiz.Equals(TEXT("xyzw"))) return BasePin;
							return ApplyMask(BasePin, MapSwiz, true);
						};
						if (bIsSkyView)
						{
							if (!CachedSkyViewLum) CachedSkyViewLum = Spawn<UMaterialExpressionSkyAtmosphereViewLuminance>(7);
							FExprPin SkyPin = { CachedSkyViewLum, TEXT(""), 3, 7, false };
							if (!DstM.IsEmpty() && !DstM.Equals(TEXT("xyz")))
								SkyPin = ApplyMask(SkyPin, DstM, true);
							SetReg(Inst.Args[0], SkyPin);
							AddTrackedReg(SkyViewTexRegs, Inst.Args[0]);
							continue;
						}
						if (bIsSkyDisk)
						{
							if (!CachedSkyDiskLum0)
							{
								CachedSkyDiskLum0 = Spawn<UMaterialExpressionSkyAtmosphereLightDiskLuminance>(7);
								if (CachedSkyDiskLum0) CachedSkyDiskLum0->LightIndex = 0;
							}
							FExprPin DiskPin = { CachedSkyDiskLum0, TEXT(""), 3, 7, false };
							if (!DstM.IsEmpty() && !DstM.Equals(TEXT("xyz")))
								DiskPin = ApplyMask(DiskPin, DstM, true);
							SetReg(Inst.Args[0], DiskPin);
							continue;
						}
						if (bFeedsCb65)
						{
							ESceneTextureId DepthId = PPI_SceneDepth;
							if (PpPrimaryDepthTexReg.IsEmpty() || PpPrimaryDepthTexReg.Equals(TexBase, ESearchCase::IgnoreCase))
								PpPrimaryDepthTexReg = TexBase;
							else
								DepthId = PPI_CustomDepth;
							const FString DstLane = CanonicalSingleRegLane(Inst.Args[0]);
							if (!DstLane.IsEmpty())
								PpDeviceZSamples.Add(DstLane, { DepthId, CleanUv, SampleD });
							bSawSceneDepthSample = true;
							FExprPin Bp; Bp.bIsBoilerplate = true;
							SetReg(Inst.Args[0], Bp);
							AddTrackedReg(SceneDepthRegs, Inst.Args[0]);
							continue;
						}
						if (bFeedsWorldNormal)
						{
							UMaterialExpressionSceneTexture* St = Spawn<UMaterialExpressionSceneTexture>(SampleD);
							if (St)
							{
								St->SceneTextureId = PPI_WorldNormal;
								St->bFiltered = false;
								if (CleanUv.IsValid() && CleanUv.Expr)
								{
									FExprPin SafeUv = CleanUv.NumChannels > 2 ? ApplyMask(CleanUv, TEXT("xy"), true) : CleanUv;
									ConnectSmart(SafeUv.Expr, SafeUv.OutputPin, St, TEXT("Coordinates"));
								}
							}
							SetReg(Inst.Args[0], SwizSceneTexPin(St, SampleD));
							AddTrackedReg(EngineWorldNormalRawRegs, Inst.Args[0]);
							continue;
						}
						if (!bFeedsCb46 && Material && Material->MaterialDomain == MD_PostProcess)
						{
							UMaterialExpressionSceneTexture* St = Spawn<UMaterialExpressionSceneTexture>(SampleD);
							if (St)
							{
								St->SceneTextureId = PPI_AmbientOcclusion;
								St->bFiltered = false;
								if (CleanUv.IsValid() && CleanUv.Expr)
								{
									FExprPin SafeUv = CleanUv.NumChannels > 2 ? ApplyMask(CleanUv, TEXT("xy"), true) : CleanUv;
									ConnectSmart(SafeUv.Expr, SafeUv.OutputPin, St, TEXT("Coordinates"));
								}
							}
							SetReg(Inst.Args[0], SwizSceneTexPin(St, SampleD));
							continue;
						}
					}
					if (UV.bIsBoilerplate || Inst.bIsTex3D)
					{
						bSawSceneDepthSample = true;
						FExprPin Bp; Bp.bIsBoilerplate = true;
						SetReg(Inst.Args[0], Bp);
						AddTrackedReg(SceneDepthRegs, Inst.Args[0]);
						continue;
					}

					// Screen-space engine texture samples (SceneDepth / SceneColor) using cb0[66] ScreenPositionToBufferUV
					// Must be detected BEFORE PsTextureSlots / OrderedTextures fallback (crucial for 0-texture materials like M_SCMachine_ActiveBeacon!)
					{
						FString UvBase, UvSwiz;
						SplitRegSwizzle(Inst.Args[1], UvBase, UvSwiz);
						const bool bIsMatTex = PsTextureSlots.Contains(TexBase);
						if (!bIsMatTex && SceneColorUvRegs.Contains(UvBase))
						{
							if (Inst.OpCode == TEXT("sample_indexable") && !UV.bIsBoilerplate && UV.IsValid())
							{
								const int32 D = FMath::Max(1, UV.Depth - 1);
								UMaterialExpressionSceneColor* ScNode = Spawn<UMaterialExpressionSceneColor>(D);
								if (ScNode)
								{
									ScNode->InputMode = EMaterialSceneAttributeInputMode::Coordinates;
									FExprPin SafeUv = UV.NumChannels > 2 ? ApplyMask(UV, TEXT("xy"), true) : UV;
									int32 OutIdx = 0;
									if (SafeUv.Expr && !SafeUv.OutputPin.IsEmpty())
									{
										const TArray<FExpressionOutput>& Outs = SafeUv.Expr->GetOutputs();
										for (int32 oi = 0; oi < Outs.Num(); ++oi)
										{
											if (Outs[oi].OutputName.ToString().Equals(SafeUv.OutputPin, ESearchCase::IgnoreCase))
											{
												OutIdx = oi;
												break;
											}
										}
									}
									if (SafeUv.Expr)
										ScNode->Input.Connect(OutIdx, SafeUv.Expr);
								}
								SetReg(Inst.Args[0], { ScNode, TEXT(""), 4, D, false });
								continue;
							}
							// sample_l_indexable at ScreenPositionToBufferUV -> SceneDepth
							bSawSceneDepthSample = true;
							FExprPin Bp; Bp.bIsBoilerplate = true;
							SetReg(Inst.Args[0], Bp);
							AddTrackedReg(SceneDepthRegs, Inst.Args[0]);
							continue;
						}
					}

					// When exact PsTextureSlots mapping is available, skip non-material textures (e.g. SceneDepth t1)
					UTexture2D* ResolvedTex = nullptr;
					FString ResolvedTexName;
					FString ResolvedParamName;
					if (PsTextureSlots.Num() > 0)
					{
						if (const FString* ExactName = PsTextureSlots.Find(TexBase))
						{
							ResolvedTexName = *ExactName;
							if (UTexture2D** Found = TextureByName.Find(*ExactName))
							{
								ResolvedTex = *Found;
							}
							else
							{
								// Case-insensitive & sanitized-name fallback so biome / shared-name textures never fall back to Engine DefaultTexture
								const FString SanitizedExact = FUExplorerAssetImporter::SanitizeAssetName(*ExactName);
								for (const auto& Pair : TextureByName)
								{
									if (Pair.Key.Equals(*ExactName, ESearchCase::IgnoreCase) ||
									    FUExplorerAssetImporter::SanitizeAssetName(Pair.Key).Equals(SanitizedExact, ESearchCase::IgnoreCase))
									{
										ResolvedTex = Pair.Value;
										break;
									}
								}
							}
							if (const FString* ParamName = PsTextureParamNames.Find(TexBase); ParamName && !ParamName->IsEmpty())
								ResolvedParamName = *ParamName;
						}
						else
						{
							FString UvBase, UvSwiz;
							SplitRegSwizzle(Inst.Args[1], UvBase, UvSwiz);
							if (Inst.OpCode == TEXT("sample_indexable") &&
								!UV.bIsBoilerplate && UV.IsValid() && SceneColorUvRegs.Contains(UvBase))
							{
								const int32 D = FMath::Max(1, UV.Depth - 1);
								UMaterialExpressionSceneColor* ScNode = Spawn<UMaterialExpressionSceneColor>(D);
								if (ScNode)
								{
									ScNode->InputMode = EMaterialSceneAttributeInputMode::Coordinates;
									FExprPin SafeUv = UV.NumChannels > 2 ? ApplyMask(UV, TEXT("xy"), true) : UV;
									int32 OutIdx = 0;
									if (SafeUv.Expr && !SafeUv.OutputPin.IsEmpty())
									{
										const TArray<FExpressionOutput>& Outs = SafeUv.Expr->GetOutputs();
										for (int32 oi = 0; oi < Outs.Num(); ++oi)
										{
											if (Outs[oi].OutputName.ToString().Equals(SafeUv.OutputPin, ESearchCase::IgnoreCase))
											{
												OutIdx = oi;
												break;
											}
										}
									}
									if (SafeUv.Expr)
										ScNode->Input.Connect(OutIdx, SafeUv.Expr);
								}
								SetReg(Inst.Args[0], { ScNode, TEXT(""), 4, D, false });
								continue;
							}
							bSawSceneDepthSample = true;
							FExprPin Bp; Bp.bIsBoilerplate = true;
							SetReg(Inst.Args[0], Bp);
							AddTrackedReg(SceneDepthRegs, Inst.Args[0]);
							continue; // Engine texture (SceneDepth / VolumetricFog), not a material texture
						}
					}
					else if (OrderedTextures.Num() > 0)
					{
						int32 RawTexIdx = TexBase.StartsWith(TEXT("t")) ? FCString::Atoi(*TexBase.Mid(1)) : 0;
						int32 TexIdx = FMath::Max(0, RawTexIdx - FirstMaterialTexSlot);
						const auto& TP = OrderedTextures[TexIdx % OrderedTextures.Num()];
						ResolvedTexName = TP.Key;
						ResolvedTex = TP.Value;
					}

					const int32 D = FMath::Max(1, UV.Depth - 1);
					UMaterialExpressionTextureSampleParameter2D* TexNode = Spawn<UMaterialExpressionTextureSampleParameter2D>(D);
					if (TexNode)
					{
						const FString& FinalParamName = !ResolvedParamName.IsEmpty() ? ResolvedParamName : ResolvedTexName;
						if (!FinalParamName.IsEmpty())
						{
							TexNode->ParameterName = FName(*FinalParamName);
						}
						if (ResolvedTex)
						{
							TexNode->Texture = ResolvedTex;
							TexNode->AutoSetSampleType();
						}
						if (UV.IsValid())
						{
							FExprPin SafeUV = UV.NumChannels > 2 ? ApplyMask(UV, TEXT("xy"), true) : UV;
							ConnectSmart(SafeUV.Expr, SafeUV.OutputPin, TexNode, TEXT("UVs"));
						}
					}
					FString DstBase, DstMask;
					SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
					OutPin = ExtractTexSamplePin(TexNode, DstMask, TexSwiz, D);
					OutPin = WrapNormalMapToRaw01(TexNode, OutPin, D);
				}

				if (Inst.bSaturate && OutPin.IsValid())
				{
					const int32 D = FMath::Max(0, OutPin.Depth - 1);
					UMaterialExpressionSaturate* Sat = Spawn<UMaterialExpressionSaturate>(D);
					ConnectSmart(OutPin.Expr, OutPin.OutputPin, Sat, TEXT(""));
					OutPin = { Sat, TEXT(""), OutPin.NumChannels, D, false };
				}

				if (OutPin.IsValid() || OutPin.bIsBoilerplate)
				{
					SetReg(Inst.Args[0], OutPin);
				}
			}

			// Connect final outputs to UE5 Material Root
			CurrentOpCode.Empty();
			CurrentDstMask.Empty();
			if (bSuppressRootConnections) return;
			const bool bIsUnlit = Material->GetShadingModels().HasShadingModel(MSM_Unlit);
			const bool bIsAdditiveOrUnlit =
				Material->BlendMode == BLEND_Additive ||
				Material->BlendMode == BLEND_Translucent ||
				Material->BlendMode == BLEND_AlphaComposite ||
				Material->BlendMode == BLEND_AlphaHoldout ||
				bIsUnlit;

			const EMaterialDomain Domain = Material->MaterialDomain;
			auto FindOut = [&](const TCHAR* Reg, const TCHAR* Mask) -> FExprPin
			{
				FExprPin P;
				const FString Full = FString::Printf(TEXT("%s.%s"), Reg, Mask);
				if (FExprPin* Exact = RegValues.Find(Full)) return *Exact;
				if (FExprPin* Whole = RegValues.Find(Reg))
					return Whole->NumChannels > FString(Mask).Len() ? ApplyMask(*Whole, Mask, true) : *Whole;
				if (ResolveReg(Reg, Mask, P) && (P.IsValid() || P.bIsBoilerplate)) return P;
				return FExprPin();
			};
			if (Domain == MD_LightFunction)
			{
				// FLightFunctionPS: o0 = EncodeLightAttenuation(lerp(1, dot(Emissive, .3), fade)); feed the emissive color itself
				FExprPin Src = CapturedLightFunctionColor.IsValid() ? CapturedLightFunctionColor : FindOut(TEXT("o0"), TEXT("x"));
				if (Src.IsValid())
					ConnectToRootSmart(Src.Expr, Src.OutputPin, MP_EmissiveColor);
				CapturedOpacityPin = FExprPin();
				CapturedOpacityMaskPin = FExprPin();
			}
			else if (Domain == MD_Volume)
			{
				// TVoxelizeVolumePS: o0 = (Albedo * Extinction, Extinction), o1 = (Emissive, 0)
				FExprPin Scattering = FindOut(TEXT("o0"), TEXT("xyz"));
				FExprPin Extinction = FindOut(TEXT("o0"), TEXT("w"));
				FExprPin Emissive = FindOut(TEXT("o1"), TEXT("xyz"));
				if (Extinction.IsValid())
				{
					ConnectToRootSmart(Extinction.Expr, Extinction.OutputPin, MP_SubsurfaceColor); // "Extinction" pin of volume materials
					if (Scattering.IsValid())
					{
						UMaterialExpressionMax* SafeExt = Spawn<UMaterialExpressionMax>(1);
						UMaterialExpressionDivide* Albedo = Spawn<UMaterialExpressionDivide>(0);
						if (SafeExt && Albedo)
						{
							ConnectSmart(Extinction.Expr, Extinction.OutputPin, SafeExt, TEXT("A"));
							SafeExt->ConstB = 0.0001f;
							ConnectSmart(Scattering.Expr, Scattering.OutputPin, Albedo, TEXT("A"));
							ConnectSmart(SafeExt, TEXT(""), Albedo, TEXT("B"));
							ConnectToRootSmart(Albedo, TEXT(""), MP_BaseColor);
						}
					}
				}
				else if (Scattering.IsValid())
				{
					ConnectToRootSmart(Scattering.Expr, Scattering.OutputPin, MP_BaseColor);
				}
				if (Emissive.IsValid())
					ConnectToRootSmart(Emissive.Expr, Emissive.OutputPin, MP_EmissiveColor);
				CapturedOpacityPin = FExprPin();
				CapturedOpacityMaskPin = FExprPin();
			}
			else if (Domain == MD_DeferredDecal)
			{
				// 4-target FDeferredDecalPS: o0=(Emissive, Opacity), o1=Normal, o2=(Metallic,Specular,Roughness), o3=BaseColor
				// 3-target Unlit/no-normal: o0=(Emissive, Opacity), o1=(Metallic,Specular,Roughness), o2=BaseColor
				FExprPin Em = FindOut(TEXT("o0"), TEXT("xyz"));
				if (Em.IsValid()) ConnectToRootSmart(Em.Expr, Em.OutputPin, MP_EmissiveColor);
				if (!bIsUnlit)
				{
					FExprPin BC = FindOut(TEXT("o3"), TEXT("xyz"));
					const bool bFourTargets = BC.IsValid();
					if (!bFourTargets) BC = FindOut(TEXT("o2"), TEXT("xyz"));
					if (BC.IsValid()) ConnectToRootSmart(BC.Expr, BC.OutputPin, MP_BaseColor);
					const TCHAR* MsrReg = bFourTargets ? TEXT("o2") : TEXT("o1");
					FExprPin MsrX, MsrY, MsrZ;
					if (ResolveReg(MsrReg, TEXT("x"), MsrX) && MsrX.IsValid()) ConnectToRootSmart(MsrX.Expr, MsrX.OutputPin, MP_Metallic);
					if (ResolveReg(MsrReg, TEXT("y"), MsrY) && MsrY.IsValid()) ConnectToRootSmart(MsrY.Expr, MsrY.OutputPin, MP_Specular);
					if (ResolveReg(MsrReg, TEXT("z"), MsrZ) && MsrZ.IsValid()) ConnectToRootSmart(MsrZ.Expr, MsrZ.OutputPin, MP_Roughness);
					if (CapturedNormalPin.IsValid()) ConnectToRootSmart(CapturedNormalPin.Expr, CapturedNormalPin.OutputPin, MP_Normal);
				}
				FExprPin DecalAlpha = FindOut(TEXT("o0"), TEXT("w"));
				if (DecalAlpha.IsValid()) CapturedOpacityPin = DecalAlpha;
				CapturedOpacityMaskPin = FExprPin(); // discard_nz in decals is the volume box clip, not OpacityMask
			}
			else if (Domain == MD_PostProcess || Domain == MD_UI)
			{
				// FPostProcessMaterialPS / TSlateMaterialShaderPS: o0 = (Emissive/FinalColor, Opacity)
				if (Domain == MD_UI)
				{
					Material->SetShadingModel(MSM_Unlit);
				}
				FExprPin Color = FindOut(TEXT("o0"), TEXT("xyz"));
				if (Color.IsValid())
					ConnectToRootSmart(Color.Expr, Color.OutputPin, MP_EmissiveColor);
				if (!CapturedOpacityPin.IsValid())
				{
					FExprPin Alpha = FindOut(TEXT("o0"), TEXT("w"));
					if (Alpha.IsValid()) CapturedOpacityPin = Alpha;
				}
				if (Domain == MD_UI && Material->BlendMode == BLEND_Opaque && CapturedOpacityPin.IsValid())
				{
					Material->BlendMode = BLEND_Translucent;
				}
			}
			else if (bIsDeferredGBuffer && !bIsAdditiveOrUnlit)
			{
				// UE Deferred GBuffer layout: o0=Emissive, o1=WorldNormal, o2=(Metallic,Specular,Roughness), o3=BaseColor
				FExprPin O3Pin = FindOut(TEXT("o3"), TEXT("xyz"));
				if (O3Pin.IsValid() && !O3Pin.bIsBoilerplate)
					ConnectToRootSmart(O3Pin.Expr, O3Pin.OutputPin, MP_BaseColor);

				const bool bSlwMat = bIsSingleLayerWater || Material->GetShadingModels().HasShadingModel(MSM_SingleLayerWater);
				if (bSlwMat)
				{
					if (CapturedSlwEmissive.IsValid() && !CapturedSlwEmissive.bIsBoilerplate)
						ConnectToRootSmart(CapturedSlwEmissive.Expr, CapturedSlwEmissive.OutputPin, MP_EmissiveColor);
				}
				else
				{
					FExprPin O0Pin = FindOut(TEXT("o0"), TEXT("xyz"));
					if (O0Pin.IsValid() && !O0Pin.bIsBoilerplate)
						ConnectToRootSmart(O0Pin.Expr, O0Pin.OutputPin, MP_EmissiveColor);
				}

				FExprPin O2X, O2Y, O2Z, O2W;
				if (ResolveReg(TEXT("o2"), TEXT("x"), O2X) && O2X.IsValid())
					ConnectToRootSmart(O2X.Expr, O2X.OutputPin, MP_Metallic);
				if (ResolveReg(TEXT("o2"), TEXT("y"), O2Y) && O2Y.IsValid())
					ConnectToRootSmart(O2Y.Expr, O2Y.OutputPin, MP_Specular);
				if (ResolveReg(TEXT("o2"), TEXT("z"), O2Z) && O2Z.IsValid())
					ConnectToRootSmart(O2Z.Expr, O2Z.OutputPin, MP_Roughness);
				else if (O2Z.bIsBoilerplate)
					ConnectToRootSmart(MakeConst(0.0f, 1).Expr, TEXT(""), MP_Roughness);
				if (ResolveReg(TEXT("o2"), TEXT("w"), O2W) && O2W.IsValid() && !O2W.bIsBoilerplate)
				{
					auto ExtractScalarLane = [&](auto& ExtractSelf, UMaterialExpression* Expr, int32 LaneIdx, int32 Depth) -> UMaterialExpression*
					{
						if (!Expr || Depth > 16) return nullptr;
						if (const UMaterialExpressionAppendVector* App = Cast<UMaterialExpressionAppendVector>(Expr))
						{
							if (App->A.Expression && App->B.Expression)
							{
								const int32 ChA = InferExprChannels(App->A.Expression, TEXT(""), 1, Depth + 1);
								if (LaneIdx < ChA) return ExtractSelf(ExtractSelf, App->A.Expression, LaneIdx, Depth + 1);
								return ExtractSelf(ExtractSelf, App->B.Expression, LaneIdx - ChA, Depth + 1);
							}
						}
						return (LaneIdx == 0) ? Expr : nullptr;
					};
					auto ConvertO2WToSm = [&](auto& Self, const FExprPin& InPin, int32& OutStaticId, bool& bOutIsDynamic, bool bUnpackedInt) -> FExprPin
					{
						if (!InPin.IsValid()) return FExprPin();
						if (const UMaterialExpressionComponentMask* Mask = Cast<UMaterialExpressionComponentMask>(InPin.Expr))
						{
							if (Mask->Input.Expression && (Mask->R + Mask->G + Mask->B + Mask->A) == 1)
							{
								const int32 LaneIdx = Mask->R ? 0 : (Mask->G ? 1 : (Mask->B ? 2 : 3));
								if (UMaterialExpression* Inner = ExtractScalarLane(ExtractScalarLane, Mask->Input.Expression, LaneIdx, 0))
								{
									FExprPin Res = Self(Self, { Inner, TEXT(""), 1, InPin.Depth + 1, false }, OutStaticId, bOutIsDynamic, bUnpackedInt);
									if (Res.IsValid()) return Res;
								}
							}
						}
						if (const UMaterialExpressionConstant* C = Cast<UMaterialExpressionConstant>(InPin.Expr))
						{
							float V = C->R;
							if (!bUnpackedInt && V <= 1.01f) V *= 255.0f;
							OutStaticId = FMath::Clamp(FMath::RoundToInt(V) & 0xF, 0, 11);
							bOutIsDynamic = false;
							UMaterialExpressionShadingModel* SmN = Spawn<UMaterialExpressionShadingModel>(1);
							if (SmN) SmN->ShadingModel = static_cast<EMaterialShadingModel>(OutStaticId);
							return { SmN, TEXT(""), 1, 1, false };
						}
						if (const UMaterialExpressionMultiply* Mul = Cast<UMaterialExpressionMultiply>(InPin.Expr))
						{
							UMaterialExpression* OtherExpr = nullptr;
							float K = Mul->ConstB;
							if (Mul->A.Expression)
							{
								if (const UMaterialExpressionConstant* CB = Cast<UMaterialExpressionConstant>(Mul->B.Expression)) K = CB->R;
								if (FMath::IsNearlyEqual(K, 1.0f / 255.0f, 1e-4f)) OtherExpr = Mul->A.Expression;
							}
							if (!OtherExpr && Mul->B.Expression)
							{
								float KA = Mul->ConstA;
								if (const UMaterialExpressionConstant* CA = Cast<UMaterialExpressionConstant>(Mul->A.Expression)) KA = CA->R;
								if (FMath::IsNearlyEqual(KA, 1.0f / 255.0f, 1e-4f)) OtherExpr = Mul->B.Expression;
							}
							if (OtherExpr)
								return Self(Self, { OtherExpr, TEXT(""), 1, InPin.Depth + 1, false }, OutStaticId, bOutIsDynamic, true);
						}
						if (const UMaterialExpressionAdd* AddN = Cast<UMaterialExpressionAdd>(InPin.Expr))
						{
							UMaterialExpression* OtherExpr = nullptr;
							float K = AddN->ConstB;
							if (AddN->A.Expression)
							{
								if (const UMaterialExpressionConstant* CB = Cast<UMaterialExpressionConstant>(AddN->B.Expression)) K = CB->R;
								if (K >= 15.0f) OtherExpr = AddN->A.Expression;
							}
							if (!OtherExpr && AddN->B.Expression)
							{
								float KA = AddN->ConstA;
								if (const UMaterialExpressionConstant* CA = Cast<UMaterialExpressionConstant>(AddN->A.Expression)) KA = CA->R;
								if (KA >= 15.0f) OtherExpr = AddN->B.Expression;
							}
							if (OtherExpr)
								return Self(Self, { OtherExpr, TEXT(""), 1, InPin.Depth + 1, false }, OutStaticId, bOutIsDynamic, true);
						}
						if (const UMaterialExpressionIf* IfN = Cast<UMaterialExpressionIf>(InPin.Expr))
						{
							int32 S1 = 1, S2 = 1, S3 = 1;
							bool D1 = false, D2 = false, D3 = false;
							FExprPin Gt = IfN->AGreaterThanB.Expression ? Self(Self, { IfN->AGreaterThanB.Expression, TEXT(""), 1, InPin.Depth + 1, false }, S1, D1, bUnpackedInt) : FExprPin();
							FExprPin Eq = IfN->AEqualsB.Expression ? Self(Self, { IfN->AEqualsB.Expression, TEXT(""), 1, InPin.Depth + 1, false }, S2, D2, bUnpackedInt) : FExprPin();
							FExprPin Lt = IfN->ALessThanB.Expression ? Self(Self, { IfN->ALessThanB.Expression, TEXT(""), 1, InPin.Depth + 1, false }, S3, D3, bUnpackedInt) : FExprPin();
							if (Gt.IsValid() && Lt.IsValid())
							{
								if (!D1 && !D3 && S1 == S3 && (!Eq.IsValid() || (!D2 && S2 == S1)))
								{
									OutStaticId = S1; bOutIsDynamic = false;
									return Gt;
								}
								bOutIsDynamic = true;
								UMaterialExpressionIf* OutIf = Spawn<UMaterialExpressionIf>(FMath::Max(0, InPin.Depth));
								if (OutIf)
								{
									OutIf->ConstB = IfN->ConstB;
									if (IfN->A.Expression) OutIf->A.Connect(IfN->A.OutputIndex, IfN->A.Expression);
									if (IfN->B.Expression) OutIf->B.Connect(IfN->B.OutputIndex, IfN->B.Expression);
									ConnectSmart(Gt.Expr, Gt.OutputPin, OutIf, TEXT("AGreaterThanB"));
									if (Eq.IsValid()) ConnectSmart(Eq.Expr, Eq.OutputPin, OutIf, TEXT("AEqualsB"));
									ConnectSmart(Lt.Expr, Lt.OutputPin, OutIf, TEXT("ALessThanB"));
								}
								return { OutIf, TEXT(""), 1, FMath::Max(0, InPin.Depth), false };
							}
						}
						return FExprPin();
					};
					int32 StaticSmId = 1;
					bool bIsDynSm = false;
					FExprPin SmPin = ConvertO2WToSm(ConvertO2WToSm, O2W, StaticSmId, bIsDynSm, false);
					if (SmPin.IsValid())
					{
						if (bIsDynSm)
						{
							Material->SetShadingModel(MSM_FromMaterialExpression);
							ConnectToRootSmart(SmPin.Expr, SmPin.OutputPin, MP_ShadingModel);
						}
						else
						{
							Material->SetShadingModel(static_cast<EMaterialShadingModel>(StaticSmId));
							if (Material->GetShadingModels().HasShadingModel(MSM_FromMaterialExpression))
								ConnectToRootSmart(SmPin.Expr, SmPin.OutputPin, MP_ShadingModel);
						}
					}
				}
				if (CapturedNormalPin.IsValid())
					ConnectToRootSmart(CapturedNormalPin.Expr, CapturedNormalPin.OutputPin, MP_Normal);

				if (bIsSingleLayerWater || Material->GetShadingModels().HasShadingModel(MSM_SingleLayerWater))
				{
					UMaterialExpressionSingleLayerWaterMaterialOutput* SlwOut = Spawn<UMaterialExpressionSingleLayerWaterMaterialOutput>(0);
					if (SlwOut)
					{
						if (CapturedSlwScattering.IsValid() && !CapturedSlwScattering.bIsBoilerplate)
							ConnectSmart(CapturedSlwScattering.Expr, CapturedSlwScattering.OutputPin, SlwOut, TEXT("ScatteringCoefficients"));
						if (CapturedSlwAbsorption.IsValid() && !CapturedSlwAbsorption.bIsBoilerplate)
							ConnectSmart(CapturedSlwAbsorption.Expr, CapturedSlwAbsorption.OutputPin, SlwOut, TEXT("AbsorptionCoefficients"));
						if (CapturedSlwPhaseG.IsValid() && !CapturedSlwPhaseG.bIsBoilerplate)
							ConnectSmart(CapturedSlwPhaseG.Expr, CapturedSlwPhaseG.OutputPin, SlwOut, TEXT("PhaseG"));
						FExprPin OneScale = MakeConst(1.0f, 1);
						ConnectSmart(OneScale.Expr, OneScale.OutputPin, SlwOut, TEXT("ColorScaleBehindWater"));
					}
				}
				if (Material->GetShadingModels().HasShadingModel(MSM_ClearCoat))
				{
					FExprPin O5X = FindOut(TEXT("o5"), TEXT("x"));
					if (O5X.IsValid() && !O5X.bIsBoilerplate)
						ConnectToRootSmart(O5X.Expr, O5X.OutputPin, MP_CustomData0);
					FExprPin O5Y = FindOut(TEXT("o5"), TEXT("y"));
					if (O5Y.IsValid() && !O5Y.bIsBoilerplate)
						ConnectToRootSmart(O5Y.Expr, O5Y.OutputPin, MP_CustomData1);
				}
				else
				{
					FExprPin O5Xyz = FindOut(TEXT("o5"), TEXT("xyz"));
					if (O5Xyz.IsValid() && !O5Xyz.bIsBoilerplate)
					{
						const UMaterialExpressionConstant3Vector* C3 = Cast<UMaterialExpressionConstant3Vector>(O5Xyz.Expr);
						const UMaterialExpressionConstant4Vector* C4 = Cast<UMaterialExpressionConstant4Vector>(O5Xyz.Expr);
						const UMaterialExpressionConstant* C1 = Cast<UMaterialExpressionConstant>(O5Xyz.Expr);
						const bool bZeroConst =
							(C1 && FMath::IsNearlyZero(C1->R, 1e-4f)) ||
							(C3 && FMath::IsNearlyZero(C3->Constant.R, 1e-4f) && FMath::IsNearlyZero(C3->Constant.G, 1e-4f) && FMath::IsNearlyZero(C3->Constant.B, 1e-4f)) ||
							(C4 && FMath::IsNearlyZero(C4->Constant.R, 1e-4f) && FMath::IsNearlyZero(C4->Constant.G, 1e-4f) && FMath::IsNearlyZero(C4->Constant.B, 1e-4f));
						if (!bZeroConst)
						{
							const int32 Ds = FMath::Max(0, O5Xyz.Depth - 1);
							UMaterialExpressionMultiply* SqSub = Spawn<UMaterialExpressionMultiply>(Ds);
							ConnectSmart(O5Xyz.Expr, O5Xyz.OutputPin, SqSub, TEXT("A"));
							ConnectSmart(O5Xyz.Expr, O5Xyz.OutputPin, SqSub, TEXT("B"));
							ConnectToRootSmart(SqSub, TEXT(""), MP_SubsurfaceColor);
						}
					}
					FExprPin O5W = FindOut(TEXT("o5"), TEXT("w"));
					if (O5W.IsValid() && !O5W.bIsBoilerplate)
					{
						const UMaterialExpressionConstant* Cw = Cast<UMaterialExpressionConstant>(O5W.Expr);
						if (!Cw || !FMath::IsNearlyEqual(Cw->R, 1.0f, 1e-4f))
							ConnectToRootSmart(O5W.Expr, O5W.OutputPin, MP_Opacity);
					}
				}
			}
			else
			{
				FExprPin O0Pin = FindOut(TEXT("o0"), TEXT("xyz"));
				if (O0Pin.IsValid() && !O0Pin.bIsBoilerplate)
				{
					FExprPin OutColorPin = O0Pin;
					if (Material->BlendMode == BLEND_Additive && Material->MaterialDomain == MD_UI && CapturedOpacityPin.IsValid())
					{
						if (const UMaterialExpressionConstant* OpC = Cast<UMaterialExpressionConstant>(CapturedOpacityPin.Expr);
							OpC && FMath::IsNearlyZero(OpC->R, 1e-5f))
						{
							CapturedOpacityPin = FExprPin();
						}
						else if (UMaterialExpressionMultiply* MulO0 = Cast<UMaterialExpressionMultiply>(OutColorPin.Expr))
						{
							if (MulO0->B.Expression == CapturedOpacityPin.Expr && MulO0->A.Expression)
								OutColorPin = { MulO0->A.Expression, TEXT(""), OutColorPin.NumChannels, OutColorPin.Depth + 1, false };
							else if (MulO0->A.Expression == CapturedOpacityPin.Expr && MulO0->B.Expression)
								OutColorPin = { MulO0->B.Expression, TEXT(""), OutColorPin.NumChannels, OutColorPin.Depth + 1, false };
						}
					}
					ConnectToRootSmart(OutColorPin.Expr, OutColorPin.OutputPin, (bIsAdditiveOrUnlit || Material->MaterialDomain == MD_PostProcess) ? MP_EmissiveColor : MP_BaseColor);
					if (bIsUnlit && Material->MaterialDomain != MD_PostProcess)
						ConnectToRootSmart(OutColorPin.Expr, OutColorPin.OutputPin, MP_BaseColor);
					if (Material->BlendMode == BLEND_Translucent && !bIsUnlit && Material->MaterialDomain == MD_Surface)
					{
						if (CapturedBaseColorPin.IsValid())
						{
							ConnectToRootSmart(CapturedBaseColorPin.Expr, CapturedBaseColorPin.OutputPin, MP_BaseColor);
							if (Material->TranslucencyLightingMode == TLM_VolumetricNonDirectional)
								Material->TranslucencyLightingMode = TLM_SurfacePerPixelLighting;
							// Preserve inner emissive/energy output when O0 differs from BaseColor (e.g. M_Nex_Core_Shattered, M_Skyfire_energygrid_master)
							if (O0Pin.Expr != CapturedBaseColorPin.Expr)
							{
								ConnectToRootSmart(O0Pin.Expr, O0Pin.OutputPin, MP_EmissiveColor);
							}
						}
						if (CapturedRoughnessPin.IsValid())
						{
							ConnectToRootSmart(CapturedRoughnessPin.Expr, CapturedRoughnessPin.OutputPin, MP_Roughness);
						}
						if (CapturedNormalPin.IsValid())
						{
							ConnectToRootSmart(CapturedNormalPin.Expr, CapturedNormalPin.OutputPin, MP_Normal);
						}
					}
				}
			}

			if ((Material->BlendMode == BLEND_AlphaComposite || Material->BlendMode == BLEND_AlphaHoldout) && !CapturedOpacityPin.IsValid())
			{
				FExprPin AlphaOut = FindOut(TEXT("o0"), TEXT("w"));
				if (AlphaOut.IsValid())
				{
					CapturedOpacityPin = AlphaOut;
				}
			}
			if (Material->BlendMode == BLEND_Additive && Material->MaterialDomain == MD_UI && !CapturedOpacityPin.IsValid() && CapturedOpacityMaskPin.IsValid())
			{
				CapturedOpacityPin = CapturedOpacityMaskPin;
				CapturedOpacityMaskPin = FExprPin();
			}
			if (CapturedOpacityPin.IsValid() && Material->BlendMode != BLEND_Opaque && Material->BlendMode != BLEND_Masked &&
				(Material->BlendMode != BLEND_Additive || Material->MaterialDomain == MD_UI))
				ConnectToRootSmart(CapturedOpacityPin.Expr, CapturedOpacityPin.OutputPin, MP_Opacity);
			if (CapturedOpacityMaskPin.IsValid() && Material->BlendMode == BLEND_Masked)
				ConnectToRootSmart(CapturedOpacityMaskPin.Expr, CapturedOpacityMaskPin.OutputPin, MP_OpacityMask);
		}

		// Translate Vertex Shader DXBC WPO (GetMaterialWorldPositionOffset) -> MP_WorldPositionOffset
		bool TranslateVertexWpo(const FString& VertexShaderAsm)
		{
			if (VertexShaderAsm.IsEmpty()) return false;

			// 1. Parse VS header lines for View/Material CB slots, structured resource register, and clip-space SV_POSITION output
			TArray<FString> Lines;
			VertexShaderAsm.ParseIntoArrayLines(Lines, false);

			FString StructuredTexReg = TEXT("t0");
			FString PosOutputReg = TEXT("o5");
			int32 ParsedVsViewCb = -1;
			int32 MaxVsCb = 2;
			int32 ScannedViewCb = -1;

			for (const FString& RawHdr : Lines)
			{
				FString H = RawHdr.TrimStartAndEnd();
				if (H.StartsWith(TEXT("ue uniformBuffer View cb=")))
				{
					ParsedVsViewCb = FCString::Atoi(*H.Mid(25));
				}
				else if (H.StartsWith(TEXT("dcl_constantbuffer CB")))
				{
					int32 Idx = FCString::Atoi(*H.Mid(21));
					if (Idx > MaxVsCb) MaxVsCb = Idx;
				}
				else if (H.StartsWith(TEXT("dcl_resource_structured ")))
				{
					FString Rest = H.Mid(24).TrimStartAndEnd();
					int32 CommaIdx = INDEX_NONE;
					StructuredTexReg = Rest.FindChar(TEXT(','), CommaIdx) ? Rest.Left(CommaIdx).TrimStartAndEnd() : Rest;
				}
				else if (H.StartsWith(TEXT("dcl_output_siv ")))
				{
					FString Rest = H.Mid(15).TrimStartAndEnd();
					int32 DotIdx = INDEX_NONE, CommaIdx = INDEX_NONE;
					if (Rest.FindChar(TEXT('.'), DotIdx))
						PosOutputReg = Rest.Left(DotIdx).TrimStartAndEnd();
					else if (Rest.FindChar(TEXT(','), CommaIdx))
						PosOutputReg = Rest.Left(CommaIdx).TrimStartAndEnd();
				}
				else if (ScannedViewCb < 0)
				{
					int32 CbPos = H.Find(TEXT("cb"), ESearchCase::IgnoreCase);
					while (CbPos != INDEX_NONE)
					{
						int32 LBr = H.Find(TEXT("["), ESearchCase::CaseSensitive, ESearchDir::FromStart, CbPos);
						int32 RBr = (LBr != INDEX_NONE) ? H.Find(TEXT("]"), ESearchCase::CaseSensitive, ESearchDir::FromStart, LBr) : INDEX_NONE;
						if (LBr == CbPos + 3 || LBr == CbPos + 4)
						{
							FString CbIdxStr = H.Mid(CbPos + 2, LBr - (CbPos + 2));
							FString SlotStr = (RBr > LBr) ? H.Mid(LBr + 1, RBr - LBr - 1) : TEXT("");
							if (CbIdxStr.IsNumeric() && (SlotStr.Equals(TEXT("70")) || SlotStr.Equals(TEXT("142"))))
							{
								ScannedViewCb = FCString::Atoi(*CbIdxStr);
								break;
							}
						}
						CbPos = H.Find(TEXT("cb"), ESearchCase::IgnoreCase, ESearchDir::FromStart, CbPos + 2);
					}
				}
			}

			const FString SavedMatCbPrefix = MaterialCbPrefix;
			const FString SavedViewCbPrefix = ViewCbPrefix;
			const FString SavedMpcCbPrefix = MpcCbPrefix;
			const int32 SavedGraphYOffset = GraphYOffset;
			const TMap<int32, int32> SavedDepthRowCounters = DepthRowCounters;
			const TSet<FString> SavedPowCondRegs = PowCondRegs;
			const TMap<FString, FExprPin> SavedPowLogBases = PowLogBases;
			const TMap<FString, FCompareCond> SavedCompareConds = CompareConds;
			const bool SavedInVertexShader = bInVertexShader;
			const TMap<FString, EInputSemantic> SavedInputSemantics = InputSemantics;
			const TMap<FString, FExprPin> SavedParamCache = ParamCache;
			UMaterialExpressionWorldPosition* SavedWorldPos = CachedWorldPos;
			UMaterialExpressionTime* SavedTime = CachedTime;

			if (VsViewCbSlot >= 0)
				ViewCbPrefix = FString::Printf(TEXT("cb%d"), VsViewCbSlot);
			else if (ParsedVsViewCb >= 0)
				ViewCbPrefix = FString::Printf(TEXT("cb%d"), ParsedVsViewCb);
			else if (ScannedViewCb >= 0)
				ViewCbPrefix = FString::Printf(TEXT("cb%d"), ScannedViewCb);
			else
				ViewCbPrefix = TEXT("cb0");

			if (VsMaterialCbSlot >= 0)
				MaterialCbPrefix = FString::Printf(TEXT("cb%d"), VsMaterialCbSlot);
			else
				MaterialCbPrefix = TEXT("cb999");

			MpcCbPrefix = (VsMpcCbSlot >= 0) ? FString::Printf(TEXT("cb%d"), VsMpcCbSlot) : TEXT("");

			auto RestoreState = [&]()
			{
				MaterialCbPrefix = SavedMatCbPrefix;
				ViewCbPrefix = SavedViewCbPrefix;
				MpcCbPrefix = SavedMpcCbPrefix;
				GraphYOffset = SavedGraphYOffset;
				DepthRowCounters = SavedDepthRowCounters;
				PowCondRegs = SavedPowCondRegs;
				PowLogBases = SavedPowLogBases;
				CompareConds = SavedCompareConds;
				bInVertexShader = SavedInVertexShader;
				InputSemantics = SavedInputSemantics;
				ParamCache = SavedParamCache;
				CachedWorldPos = SavedWorldPos;
				CachedTime = SavedTime;
			};

			// Bail out immediately if VS doesn't touch Material CB, Time, CameraPositionWS (SplineThicken), Trig, or Texture
			if (!VertexShaderAsm.Contains(MaterialCbPrefix + TEXT("[")) &&
				!VertexShaderAsm.Contains(ViewCbPrefix + TEXT("[142]")) &&
				!VertexShaderAsm.Contains(ViewCbPrefix + TEXT("[67]")) &&
				!VertexShaderAsm.Contains(TEXT("sincos")) &&
				!VertexShaderAsm.Contains(TEXT("sample_l")))
			{
				UE_LOG(LogUExplorerShaderTranslator, Log,
					TEXT("TranslateVertexWpo bailed out for '%s' (no %s[, %s[142], sincos, or sample_l in VS)"),
					*Material->GetName(), *MaterialCbPrefix, *ViewCbPrefix);
				RestoreState();
				return false;
			}

			GraphYOffset = 900;
			DepthRowCounters.Empty();
			RegValues.Empty();
			PowCondRegs.Empty();
			PowLogBases.Empty();
			CompareConds.Empty();
			PrimStructRowOffsets.Empty();
			InputSemantics.Empty();
			ParamCache.Empty();
			CachedWorldPos = nullptr;
			CachedTime = nullptr;
			bInVertexShader = true;

			const int32 StartNodeCount = NodeCounter;
			FString PreViewAddDst;
			FString VsTranslatedWorldPosReg;
			FString VsTranslatedWorldPosMask;
			TSet<FString> ObjPosRegs;
			TSet<FString> PrimBasisRegs;
			FExprPin CapturedWpoPin;
			bool bInWpoRegion = false;
			int32 VsEvenUvIdx = 0;
			int32 VsOddUvIdx = 1;
			FString LocalVfCbPrefix;
			TSet<FString> ColorIdxRegs;
			TSet<FString> TangentXIdxRegs;
			TSet<FString> TangentZIdxRegs;
			TMap<FString, int32> UvIdxRegs;
			TMap<FString, int32> UvClampOffsetRegs;
			TSet<FString> UvClampSubRegs;
			FString ColorBufferReg;
			FString TangentBufferReg;

			auto ExpandDstKeys = [](const FString& DstArg, TArray<FString>& OutKeys)
			{
				FString Base, Mask;
				SplitRegSwizzle(DstArg, Base, Mask);
				if (Base.IsEmpty() || Base.Equals(TEXT("null"), ESearchCase::IgnoreCase)) return;
				if (Mask.IsEmpty() || Mask.Equals(TEXT("xyzw")))
				{
					OutKeys.Add(Base);
					for (TCHAR C : { TEXT('x'), TEXT('y'), TEXT('z'), TEXT('w') })
						OutKeys.Add(FString::Printf(TEXT("%s.%c"), *Base, C));
				}
				else
				{
					for (int32 k = 0; k < Mask.Len(); ++k)
						OutKeys.Add(FString::Printf(TEXT("%s.%c"), *Base, Mask[k]));
				}
			};
			auto ClearVfIdxForDst = [&](const FString& DstArg)
			{
				TArray<FString> Keys;
				ExpandDstKeys(DstArg, Keys);
				for (const FString& K : Keys)
				{
					ColorIdxRegs.Remove(K);
					TangentXIdxRegs.Remove(K);
					TangentZIdxRegs.Remove(K);
					UvIdxRegs.Remove(K);
					UvClampOffsetRegs.Remove(K);
					UvClampSubRegs.Remove(K);
				}
			};
			auto RegIdxKey = [](const FString& Arg) -> FString
			{
				FString Base, Swiz;
				SplitRegSwizzle(Arg, Base, Swiz);
				if (Swiz.IsEmpty()) return Base;
				return FString::Printf(TEXT("%s.%c"), *Base, Swiz[0]);
			};
			auto ParseIntLit = [](const FString& Arg, int32& OutVal) -> bool
			{
				FString S = Arg.TrimStartAndEnd();
				if (!S.StartsWith(TEXT("l(")) || !S.EndsWith(TEXT(")"))) return false;
				FString Inner = S.Mid(2, S.Len() - 3).TrimStartAndEnd();
				if (Inner.Contains(TEXT(",")) || Inner.Contains(TEXT("."))) return false;
				const FString Digits = Inner.StartsWith(TEXT("-")) ? Inner.Mid(1) : Inner;
				if (Digits.IsEmpty() || !Digits.IsNumeric()) return false;
				OutVal = FCString::Atoi(*Inner);
				return true;
			};
			auto IsLocalVfSlot = [&](const FString& Arg, int32 SlotNum, TCHAR CompChar, FString* OutCb = nullptr) -> bool
			{
				FString Base, Swiz;
				SplitRegSwizzle(Arg, Base, Swiz);
				int32 Bracket = INDEX_NONE;
				if (!Base.StartsWith(TEXT("cb"), ESearchCase::IgnoreCase) || !Base.FindChar(TEXT('['), Bracket)) return false;
				const FString Cb = Base.Left(Bracket);
				if (Cb.Equals(ViewCbPrefix, ESearchCase::IgnoreCase) ||
					Cb.Equals(MaterialCbPrefix, ESearchCase::IgnoreCase) ||
					(!MpcCbPrefix.IsEmpty() && Cb.Equals(MpcCbPrefix, ESearchCase::IgnoreCase)))
					return false;
				if (!LocalVfCbPrefix.IsEmpty() && !Cb.Equals(LocalVfCbPrefix, ESearchCase::IgnoreCase)) return false;
				const FString SlotStr = Base.Mid(Bracket + 1, Base.Len() - Bracket - 2);
				if (!SlotStr.IsNumeric() || FCString::Atoi(*SlotStr) != SlotNum) return false;
				const bool bMatch = Swiz.IsEmpty() || Swiz[0] == CompChar;
				if (bMatch && OutCb) *OutCb = Cb;
				return bMatch;
			};
			auto EmitVertexColorFromBuffer = [&](const FString& DstArg, const FString& SrcBufArg)
			{
				if (!CachedVertexColor) CachedVertexColor = Spawn<UMaterialExpressionVertexColor>(8);
				// LocalVF.VertexFetch_ColorComponentsBuffer stores BGRA in memory (swizzled .zyxw / .bgra)
				FExprPin VcRgb = { CachedVertexColor, TEXT(""), 3, 8, false };
				FExprPin RawChans[4] = {
					ApplyMask(VcRgb, TEXT("z"), true),
					ApplyMask(VcRgb, TEXT("y"), true),
					ApplyMask(VcRgb, TEXT("x"), true),
					{ CachedVertexColor, TEXT("A"), 1, 8, false }
				};
				FString DstBase, DstMask;
				SplitRegSwizzle(DstArg, DstBase, DstMask);
				if (DstMask.IsEmpty()) DstMask = CurrentDstMask.IsEmpty() ? TEXT("xyzw") : CurrentDstMask;
				FString SrcBase, SrcSwiz;
				SplitRegSwizzle(SrcBufArg, SrcBase, SrcSwiz);
				if (SrcSwiz.IsEmpty()) SrcSwiz = TEXT("xyzw");
				for (int32 k = 0; k < DstMask.Len(); ++k)
				{
					const int32 LaneIdx = FMath::Clamp(SwizzleCharToIndex(DstMask[k]), 0, 3);
					const TCHAR SrcCh = SrcSwiz.IsValidIndex(LaneIdx) ? SrcSwiz[LaneIdx] : TEXT("xyzw")[LaneIdx];
					const int32 SrcIdx = FMath::Clamp(SwizzleCharToIndex(SrcCh), 0, 3);
					SetReg(FString::Printf(TEXT("%s.%c"), *DstBase, DstMask[k]), RawChans[SrcIdx]);
				}
			};
			auto TrackVsLocalVfIndex = [&](const FDxbcInstruction& InInst) -> bool
			{
				FString CandCb;
				if (!bInWpoRegion && InInst.OpCode == TEXT("iadd") && InInst.Args.Num() >= 3 &&
					IsLocalVfSlot(InInst.Args[2], 0, TEXT('w'), &CandCb))
				{
					LocalVfCbPrefix = CandCb;
					ClearVfIdxForDst(InInst.Args[0]);
					return false;
				}
				if (InInst.OpCode == TEXT("and") && InInst.Args.Num() >= 3 &&
					IsLocalVfSlot(InInst.Args[2], 0, TEXT('x'), &CandCb))
				{
					if (LocalVfCbPrefix.IsEmpty()) LocalVfCbPrefix = CandCb;
					ClearVfIdxForDst(InInst.Args[0]);
					TArray<FString> Keys;
					ExpandDstKeys(InInst.Args[0], Keys);
					for (const FString& K : Keys) ColorIdxRegs.Add(K);
					return bInWpoRegion;
				}
				int32 Imm1 = 0, Imm2 = 0, Imm4 = 0;
				if (!bInWpoRegion && InInst.OpCode == TEXT("ishl") && InInst.Args.Num() >= 3 &&
					ParseIntLit(InInst.Args[2], Imm1) && Imm1 == 1)
				{
					ClearVfIdxForDst(InInst.Args[0]);
					TArray<FString> Keys;
					ExpandDstKeys(InInst.Args[0], Keys);
					for (const FString& K : Keys) TangentXIdxRegs.Add(K);
					return false;
				}
				if (!bInWpoRegion && InInst.OpCode == TEXT("bfi") && InInst.Args.Num() >= 5 &&
					ParseIntLit(InInst.Args[1], Imm1) && Imm1 == 31 &&
					ParseIntLit(InInst.Args[2], Imm2) && Imm2 == 1 &&
					ParseIntLit(InInst.Args[4], Imm4) && Imm4 == 1)
				{
					ClearVfIdxForDst(InInst.Args[0]);
					TArray<FString> Keys;
					ExpandDstKeys(InInst.Args[0], Keys);
					for (const FString& K : Keys) TangentZIdxRegs.Add(K);
					return false;
				}
				if (InInst.OpCode == TEXT("imul") && InInst.Args.Num() >= 4 &&
					InInst.Args[0].Equals(TEXT("null"), ESearchCase::IgnoreCase) &&
					IsLocalVfSlot(InInst.Args[3], 0, TEXT('y'), &CandCb))
				{
					if (LocalVfCbPrefix.IsEmpty()) LocalVfCbPrefix = CandCb;
					ClearVfIdxForDst(InInst.Args[1]);
					TArray<FString> Keys;
					ExpandDstKeys(InInst.Args[1], Keys);
					for (const FString& K : Keys) UvIdxRegs.Add(K, 0);
					return true;
				}
				if (InInst.OpCode == TEXT("iadd") && InInst.Args.Num() >= 3 &&
					IsLocalVfSlot(InInst.Args[1], 0, TEXT('y'), &CandCb) &&
					ParseIntLit(InInst.Args[2], Imm2) && Imm2 == -1)
				{
					ClearVfIdxForDst(InInst.Args[0]);
					TArray<FString> Keys;
					ExpandDstKeys(InInst.Args[0], Keys);
					for (const FString& K : Keys) UvClampSubRegs.Add(K);
					return bInWpoRegion;
				}
				if (InInst.OpCode == TEXT("umin") && InInst.Args.Num() >= 3 &&
					UvClampSubRegs.Contains(RegIdxKey(InInst.Args[1])) &&
					ParseIntLit(InInst.Args[2], Imm2))
				{
					ClearVfIdxForDst(InInst.Args[0]);
					TArray<FString> Keys;
					ExpandDstKeys(InInst.Args[0], Keys);
					for (const FString& K : Keys) UvClampOffsetRegs.Add(K, Imm2);
					return bInWpoRegion;
				}
				if (InInst.OpCode == TEXT("imad") && InInst.Args.Num() >= 4 &&
					IsLocalVfSlot(InInst.Args[1], 0, TEXT('y'), &CandCb))
				{
					if (LocalVfCbPrefix.IsEmpty()) LocalVfCbPrefix = CandCb;
					int32 UvIdx = 1;
					if (const int32* Clamped = UvClampOffsetRegs.Find(RegIdxKey(InInst.Args[3])))
						UvIdx = *Clamped;
					else if (ParseIntLit(InInst.Args[3], Imm1))
						UvIdx = Imm1;
					ClearVfIdxForDst(InInst.Args[0]);
					TArray<FString> Keys;
					ExpandDstKeys(InInst.Args[0], Keys);
					for (const FString& K : Keys) UvIdxRegs.Add(K, UvIdx);
					return true;
				}
				return false;
			};

			auto TrackVsPrimStructOffsets = [&](const FDxbcInstruction& InInst) -> bool
			{
				if (InInst.OpCode == TEXT("imul") && InInst.Args.Num() >= 4 && InInst.Args[0].Equals(TEXT("null"), ESearchCase::IgnoreCase))
				{
					FString DstBase, DstMask;
					SplitRegSwizzle(InInst.Args[1], DstBase, DstMask);
					if (DstMask.IsEmpty())
						PrimStructRowOffsets.Add(DstBase, 0);
					else
						for (int32 k = 0; k < DstMask.Len(); ++k)
							PrimStructRowOffsets.Add(FString::Printf(TEXT("%s.%c"), *DstBase, DstMask[k]), 0);
					return true;
				}
				if (InInst.OpCode == TEXT("imad") && InInst.Args.Num() >= 4)
				{
					FString DstBase, DstMask;
					SplitRegSwizzle(InInst.Args[0], DstBase, DstMask);
					FString Lit = InInst.Args[3].TrimStartAndEnd();
					if (Lit.StartsWith(TEXT("l(")) && Lit.EndsWith(TEXT(")")))
					{
						FString Inner = Lit.Mid(2, Lit.Len() - 3);
						TArray<FString> Parts;
						Inner.ParseIntoArray(Parts, TEXT(","), true);
						TArray<int32> OffVals;
						for (const FString& P : Parts) OffVals.Add(FCString::Atoi(*P.TrimStartAndEnd()));
						if (OffVals.Num() == 4 && !DstMask.IsEmpty() && !DstMask.Equals(TEXT("xyzw")))
						{
							for (int32 k = 0; k < DstMask.Len(); ++k)
							{
								const int32 LaneIdx = SwizzleCharToIndex(DstMask[k]);
								PrimStructRowOffsets.Add(FString::Printf(TEXT("%s.%c"), *DstBase, DstMask[k]), OffVals.IsValidIndex(LaneIdx) ? OffVals[LaneIdx] : 0);
							}
						}
						else if (OffVals.Num() >= 1)
						{
							if (DstMask.IsEmpty())
								PrimStructRowOffsets.Add(DstBase, OffVals[0]);
							else
								for (int32 k = 0; k < DstMask.Len(); ++k)
									PrimStructRowOffsets.Add(FString::Printf(TEXT("%s.%c"), *DstBase, DstMask[k]), OffVals[FMath::Min(k, OffVals.Num() - 1)]);
						}
					}
					return true;
				}
				return false;
			};

			auto HandleVsStructuredLoad = [&](const FDxbcInstruction& InInst) -> bool
			{
				if (InInst.OpCode != TEXT("ld_structured_indexable") || InInst.Args.Num() < 4)
					return false;
				FString TexBase, TexSwiz;
				SplitRegSwizzle(InInst.Args[3], TexBase, TexSwiz);
				if (!TexBase.Equals(StructuredTexReg, ESearchCase::IgnoreCase))
					return true;

				FString IdxBase, IdxSwiz;
				SplitRegSwizzle(InInst.Args[1], IdxBase, IdxSwiz);
				FString IdxEff = ComputeEffectiveSwizzle(IdxSwiz, true);
				int32 RowOff = -1;
				if (const int32* ExactOff = PrimStructRowOffsets.Find(InInst.Args[1])) RowOff = *ExactOff;
				else if (!IdxEff.IsEmpty())
				{
					if (const int32* LaneOff = PrimStructRowOffsets.Find(FString::Printf(TEXT("%s.%c"), *IdxBase, IdxEff[0])))
						RowOff = *LaneOff;
				}
				if (RowOff < 0)
				{
					if (const int32* BaseOff = PrimStructRowOffsets.Find(IdxBase)) RowOff = *BaseOff;
				}

				float ByteOffVal = 0.0f;
				const int32 CompIdx = TryParseSingleLiteral(InInst.Args[2], ByteOffVal) ? FMath::Clamp(static_cast<int32>(ByteOffVal) / 4, 0, 3) : 0;
				FString StructDstBase, StructDstMask;
				SplitRegSwizzle(InInst.Args[0], StructDstBase, StructDstMask);
				if ((RowOff >= 0 && RowOff <= 2) || (RowOff >= 6 && RowOff <= 8))
				{
					const bool bWorldToLocal = (RowOff >= 6);
					if (!bWorldToLocal) PrimBasisRegs.Add(StructDstBase);
					else PrimBasisRegs.Remove(StructDstBase);
					const int32 Axis = bWorldToLocal ? (RowOff - 6) : RowOff;
					UMaterialExpressionConstant3Vector* Basis = Spawn<UMaterialExpressionConstant3Vector>(9);
					if (Basis)
						Basis->Constant = (Axis == 0) ? FLinearColor(1, 0, 0, 1) : (Axis == 1) ? FLinearColor(0, 1, 0, 1) : FLinearColor(0, 0, 1, 1);
					UMaterialExpressionTransform* Xf = Spawn<UMaterialExpressionTransform>(8);
					if (Xf)
					{
						Xf->TransformSourceType = bWorldToLocal ? TRANSFORMSOURCE_World : TRANSFORMSOURCE_Local;
						Xf->TransformType = bWorldToLocal ? TRANSFORM_Local : TRANSFORM_World;
						ConnectSmart(Basis, TEXT(""), Xf, TEXT(""));
					}
					FExprPin BasisPin = { Xf ? static_cast<UMaterialExpression*>(Xf) : static_cast<UMaterialExpression*>(Basis), TEXT(""), 3, 8, false };
					if (CurrentDstMask.Len() == 1 && CompIdx > 0)
					{
						const TCHAR CompChars[4] = { TEXT('x'), TEXT('y'), TEXT('z'), TEXT('w') };
						SetReg(InInst.Args[0], ApplyMask(BasisPin, FString::Chr(CompChars[CompIdx]), true));
					}
					else
					{
						if (!CurrentDstMask.IsEmpty() && CurrentDstMask.Len() < 3) BasisPin = ApplyMask(BasisPin, CurrentDstMask, true);
						SetReg(InInst.Args[0], BasisPin);
					}
				}
				else if (RowOff == 3 || RowOff == 5 || RowOff == 18)
				{
					PrimBasisRegs.Remove(StructDstBase);
					if (CompIdx == 3 && RowOff == 5)
					{
						UMaterialExpressionObjectRadius* ObjRad = Spawn<UMaterialExpressionObjectRadius>(7);
						SetReg(InInst.Args[0], { ObjRad, TEXT(""), 1, 7, false });
					}
					else if (RowOff == 5 && CurrentDstMask.Len() >= 4)
					{
						FString DstBase, DstMask;
						SplitRegSwizzle(InInst.Args[0], DstBase, DstMask);
						ObjPosRegs.Add(DstBase);
						UMaterialExpressionObjectPositionWS* ObjPos = Spawn<UMaterialExpressionObjectPositionWS>(8);
						UMaterialExpressionObjectRadius* ObjRad = Spawn<UMaterialExpressionObjectRadius>(7);
						SetReg(InInst.Args[0], CombinePins(MakeDemotedWS(ObjPos, 7), { ObjRad, TEXT(""), 1, 7, false }));
					}
					else
					{
						FString DstBase, DstMask;
						SplitRegSwizzle(InInst.Args[0], DstBase, DstMask);
						ObjPosRegs.Add(DstBase);
						UMaterialExpressionObjectPositionWS* ObjPos = Spawn<UMaterialExpressionObjectPositionWS>(8);
						SetReg(InInst.Args[0], MakeDemotedWS(ObjPos, 7));
					}
				}
				else if (RowOff == 9)
				{
					PrimBasisRegs.Remove(StructDstBase);
					UMaterialExpressionObjectPositionWS* ObjPos = Spawn<UMaterialExpressionObjectPositionWS>(9);
					FExprPin PosPin = MakeDemotedWS(ObjPos, 8);
					UMaterialExpressionMultiply* NegPos = Spawn<UMaterialExpressionMultiply>(8);
					if (NegPos) { NegPos->ConstB = -1.0f; ConnectSmart(PosPin.Expr, PosPin.OutputPin, NegPos, TEXT("A")); }
					UMaterialExpressionTransform* Xf = Spawn<UMaterialExpressionTransform>(7);
					if (Xf)
					{
						Xf->TransformSourceType = TRANSFORMSOURCE_World;
						Xf->TransformType = TRANSFORM_Local;
						ConnectSmart(NegPos, TEXT(""), Xf, TEXT(""));
					}
					FExprPin Out9 = { Xf, TEXT(""), 3, 7, false };
					if (!CurrentDstMask.IsEmpty() && CurrentDstMask.Len() < 3) Out9 = ApplyMask(Out9, CurrentDstMask, true);
					SetReg(InInst.Args[0], Out9);
				}
				else if (RowOff == 4)
				{
					PrimBasisRegs.Remove(StructDstBase);
					UMaterialExpressionConstant3Vector* One3 = Spawn<UMaterialExpressionConstant3Vector>(9);
					if (One3) One3->Constant = FLinearColor(1, 1, 1, 1);
					UMaterialExpressionTransform* Xf = Spawn<UMaterialExpressionTransform>(8);
					if (Xf)
					{
						Xf->TransformSourceType = TRANSFORMSOURCE_World;
						Xf->TransformType = TRANSFORM_Local;
						ConnectSmart(One3, TEXT(""), Xf, TEXT(""));
					}
					FExprPin InvScalePin = { Xf, TEXT(""), 3, 8, false };
					SetReg(InInst.Args[0], CombinePins(InvScalePin, MakeConst(1.0f, 8)));
				}
				else if (RowOff == 20 || RowOff == 21)
				{
					PrimBasisRegs.Remove(StructDstBase);
					UMaterialExpressionObjectOrientation* ObjOrient = Spawn<UMaterialExpressionObjectOrientation>(8);
					FExprPin OrientPin = { ObjOrient, TEXT(""), 3, 8, false };
					if (!CurrentDstMask.IsEmpty() && CurrentDstMask.Len() < 3)
						OrientPin = ApplyMask(OrientPin, CurrentDstMask, true);
					SetReg(InInst.Args[0], OrientPin);
				}
				else if (RowOff == 23 || RowOff == 24 || RowOff == 25 || RowOff == 26)
				{
					PrimBasisRegs.Remove(StructDstBase);
					UMaterialExpressionPreSkinnedLocalBounds* BoundsNode = Spawn<UMaterialExpressionPreSkinnedLocalBounds>(8);
					const TCHAR* PinName = (RowOff == 23 || RowOff == 25) ? TEXT("Min") : TEXT("Max");
					FExprPin BoundsPin = { BoundsNode, PinName, 3, 8, false };
					if (!CurrentDstMask.IsEmpty() && CurrentDstMask.Len() < 3)
						BoundsPin = ApplyMask(BoundsPin, CurrentDstMask, true);
					SetReg(InInst.Args[0], BoundsPin);
				}
				else if (RowOff == 27 && CompIdx == 3)
				{
					PrimBasisRegs.Remove(StructDstBase);
					UMaterialExpressionPerInstanceRandom* RandNode = Spawn<UMaterialExpressionPerInstanceRandom>(8);
					SetReg(InInst.Args[0], { RandNode, TEXT(""), 1, 8, false });
				}
				else
				{
					PrimBasisRegs.Remove(StructDstBase);
					// Unmapped structured primitive rows (e.g. CustomPrimitiveData) -> mark as boilerplate
					FExprPin Bp; Bp.bIsBoilerplate = true;
					SetReg(InInst.Args[0], Bp);
				}
				return true;
			};

			TArray<FDxbcInstruction> VsInsts;
			PreprocessAsmLines(Lines, true, VsInsts);
			TArray<FBranchFrame> BranchStack;
			TSet<FString> VsTangentLocalRegs, VsBinormalLocalRegs, VsNormalLocalRegs;

			for (int32 vi = 0; vi < VsInsts.Num(); ++vi)
			{
				const FDxbcInstruction& Inst = VsInsts[vi];
				SetActiveInst(Inst);

				if (Inst.OpCode == TEXT("ret"))
					break;

				// Stop once we reach clip-space projection inside WPO region (mul ..., <ViewCb>[1] or add <PosOutputReg>, ...)
				if (bInWpoRegion)
				{
					if (Inst.OpCode == TEXT("mul") && Inst.Args.Num() >= 3 &&
						(Inst.Args[1].Contains(ViewCbPrefix + TEXT("[1]")) || Inst.Args[2].Contains(ViewCbPrefix + TEXT("[1]"))))
					{
						break;
					}
					if (Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3)
					{
						FString DstBase, DstMask;
						SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
						if (DstBase.Equals(PosOutputReg, ESearchCase::IgnoreCase))
							break;
					}
					if (Inst.OpCode == TEXT("if_nz") || Inst.OpCode == TEXT("if_z"))
					{
						PushBranchFrame(Inst, BranchStack, CapturedWpoPin);
						continue;
					}
					if (Inst.OpCode == TEXT("else"))
					{
						FlipBranchFrameToElse(BranchStack, CapturedWpoPin);
						continue;
					}
					if (Inst.OpCode == TEXT("endif"))
					{
						PopAndMergeBranchFrame(BranchStack, CapturedWpoPin);
						continue;
					}
				}

				// Phase 1: Detect BasePassVS boilerplate establishing LocalToWorld basis, ObjectWorldPosition, and TranslatedWorldPosition
				if (TrackVsLocalVfIndex(Inst))
					continue;
				if (!bInWpoRegion)
				{
					if (TrackVsPrimStructOffsets(Inst) || HandleVsStructuredLoad(Inst))
						continue;
					if (Inst.OpCode == TEXT("ld_indexable") && Inst.Args.Num() >= 3 && !Inst.bIsTex3D)
					{
						FString SrcB, SrcSw;
						SplitRegSwizzle(Inst.Args[2], SrcB, SrcSw);
						const FString IdxK = RegIdxKey(Inst.Args[1]);
						if (ColorIdxRegs.Contains(IdxK) || (!ColorBufferReg.IsEmpty() && SrcB.Equals(ColorBufferReg, ESearchCase::IgnoreCase)))
						{
							ColorBufferReg = SrcB;
							EmitVertexColorFromBuffer(Inst.Args[0], Inst.Args[2]);
							ClearVfIdxForDst(Inst.Args[0]);
							continue;
						}
						if (TangentXIdxRegs.Contains(IdxK) || TangentZIdxRegs.Contains(IdxK) || (!TangentBufferReg.IsEmpty() && SrcB.Equals(TangentBufferReg, ESearchCase::IgnoreCase)))
						{
							TangentBufferReg = SrcB;
							FString DstBase, DstMask;
							SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
							if (TangentZIdxRegs.Contains(IdxK))
							{
								VsTangentLocalRegs.Remove(DstBase);
								VsBinormalLocalRegs.Remove(DstBase);
								VsNormalLocalRegs.Add(DstBase);
							}
							else
							{
								VsNormalLocalRegs.Remove(DstBase);
								VsBinormalLocalRegs.Remove(DstBase);
								VsTangentLocalRegs.Add(DstBase);
							}
							ClearVfIdxForDst(Inst.Args[0]);
							SetReg(Inst.Args[0], FExprPin());
							continue;
						}
						if (CurrentDstMask.Equals(TEXT("xyzw")))
						{
							EmitVertexColorFromBuffer(Inst.Args[0], Inst.Args[2]);
							ClearVfIdxForDst(Inst.Args[0]);
							continue;
						}
					}
					// Phase 1 tangent-frame cross products: Cross(Normal, Tangent) -> Binormal, Cross(Normal, Binormal) -> Tangent
					if (Inst.OpCode == TEXT("mad") && Inst.Args.Num() >= 4 && Inst.Args[3].StartsWith(TEXT("-")) &&
						vi >= 1 && VsInsts[vi - 1].OpCode == TEXT("mul") && VsInsts[vi - 1].Args.Num() >= 3)
					{
						FString B1, S1, B2, S2, DstB, DstM;
						SplitRegSwizzle(Inst.Args[1], B1, S1);
						SplitRegSwizzle(Inst.Args[2], B2, S2);
						SplitRegSwizzle(Inst.Args[0], DstB, DstM);
						if (VsTangentLocalRegs.Contains(B1) || VsTangentLocalRegs.Contains(B2))
						{
							VsTangentLocalRegs.Remove(DstB);
							VsNormalLocalRegs.Remove(DstB);
							VsBinormalLocalRegs.Add(DstB);
						}
						else if (VsBinormalLocalRegs.Contains(B1) || VsBinormalLocalRegs.Contains(B2))
						{
							VsBinormalLocalRegs.Remove(DstB);
							VsNormalLocalRegs.Remove(DstB);
							VsTangentLocalRegs.Add(DstB);
						}
					}
					// Phase 1 tangent-to-world 3x3 basis transform (`mul T1, F.y, M1; mad T2, F.x, M0, T1; mad Dst, F.z, M2, T2`)
					if (Inst.OpCode == TEXT("mad") && Inst.Args.Num() >= 4 && CurrentDstMask.Len() == 3 &&
						vi >= 2 && VsInsts[vi - 1].OpCode == TEXT("mad") && VsInsts[vi - 2].OpCode == TEXT("mul"))
					{
						FString FacB, FacSw, MatRowB, MatRowSwiz, DstB, DstM;
						SplitRegSwizzle(Inst.Args[1], FacB, FacSw);
						SplitRegSwizzle(Inst.Args[2], MatRowB, MatRowSwiz);
						SplitRegSwizzle(Inst.Args[0], DstB, DstM);
						const FExprPin MatCheck = ResolveOperand(Inst.Args[2]);
						const bool bIsMatBasisRow = MatCheck.bIsBoilerplate || PrimBasisRegs.Contains(MatRowB);
						const bool bIsTangentBasis = VsTangentLocalRegs.Contains(FacB) || DstB.Equals(TEXT("o0"), ESearchCase::IgnoreCase);
						const bool bIsNormalBasis = !bIsTangentBasis && (VsNormalLocalRegs.Contains(FacB) || DstB.Equals(TEXT("o1"), ESearchCase::IgnoreCase));
						const bool bIsBinormalBasis = !bIsTangentBasis && !bIsNormalBasis &&
							(VsBinormalLocalRegs.Contains(FacB) || Inst.Args[2].Contains(TEXT(".yyzx")) || DstB.Equals(TEXT("r0"), ESearchCase::IgnoreCase));
						if (bIsMatBasisRow && (bIsTangentBasis || bIsNormalBasis || bIsBinormalBasis))
						{
							if (DstB.Equals(TEXT("r0"), ESearchCase::IgnoreCase))
								ObjPosRegs.Remove(TEXT("r0"));
							const FString EffMatSwiz = ComputeEffectiveSwizzle(MatRowSwiz, false);
							const FString OutSwiz = (EffMatSwiz.Len() >= 3) ? EffMatSwiz.Left(3) : TEXT("xyz");
							if (bIsTangentBasis)
							{
								if (!CachedVertexTangentWS) CachedVertexTangentWS = Spawn<UMaterialExpressionVertexTangentWS>(8);
								FExprPin TPin = { CachedVertexTangentWS, TEXT(""), 3, 8, false };
								if (!OutSwiz.Equals(TEXT("xyz"))) TPin = ApplyMask(TPin, OutSwiz, true);
								SetReg(Inst.Args[0], TPin);
								continue;
							}
							if (bIsNormalBasis)
							{
								if (!CachedVertexNormalWS) CachedVertexNormalWS = Spawn<UMaterialExpressionVertexNormalWS>(8);
								FExprPin NPin = { CachedVertexNormalWS, TEXT(""), 3, 8, false };
								if (!OutSwiz.Equals(TEXT("xyz"))) NPin = ApplyMask(NPin, OutSwiz, true);
								SetReg(Inst.Args[0], NPin);
								continue;
							}
							if (!CachedVertexNormalWS) CachedVertexNormalWS = Spawn<UMaterialExpressionVertexNormalWS>(8);
							if (!CachedVertexTangentWS) CachedVertexTangentWS = Spawn<UMaterialExpressionVertexTangentWS>(8);
							FExprPin NPin = { CachedVertexNormalWS, TEXT(""), 3, 8, false };
							FExprPin TPin = { CachedVertexTangentWS, TEXT(""), 3, 8, false };
							UMaterialExpressionCrossProduct* CrossNode = Spawn<UMaterialExpressionCrossProduct>(7);
							ConnectSmart(NPin.Expr, NPin.OutputPin, CrossNode, TEXT("A"));
							ConnectSmart(TPin.Expr, TPin.OutputPin, CrossNode, TEXT("B"));
							FExprPin CrossPin = { CrossNode, TEXT(""), 3, 7, false };
							if (!OutSwiz.Equals(TEXT("xyz"))) CrossPin = ApplyMask(CrossPin, OutSwiz, true);
							SetReg(Inst.Args[0], CrossPin);
							continue;
						}
					}
					if (Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3)
					{
						if (Inst.Args[2].Contains(ViewCbPrefix + TEXT("[70]")) && !Inst.Args[2].StartsWith(TEXT("-")))
						{
							FString DstBase, DstMask;
							SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
							FString ObjBase, ObjSwiz;
							SplitRegSwizzle(Inst.Args[1], ObjBase, ObjSwiz);

							// Ordering A: ObjPos + PreViewTranslation (before Local*M + ...)
							if (ObjPosRegs.Contains(ObjBase))
							{
								PreViewAddDst = DstBase;
								FString ObjEff = ComputeEffectiveSwizzle(ObjSwiz, false);
								UMaterialExpressionObjectPositionWS* ObjPos = Spawn<UMaterialExpressionObjectPositionWS>(8);
								FExprPin ObjPin = MakeDemotedWS(ObjPos, 7);
								if (ObjEff.Len() == 3)
									SetReg(ObjBase + TEXT(".") + ObjEff, ObjPin);
								else
									SetReg(ObjBase + TEXT(".xyz"), ObjPin);
								continue;
							}
							// Ordering B: (Local*M + ObjPos) + PreViewTranslation (e.g. precise LocalVF)
							VsTranslatedWorldPosReg = DstBase;
							VsTranslatedWorldPosMask = DstMask.IsEmpty() ? TEXT("xyz") : DstMask;
							bInWpoRegion = true;
							continue;
						}
						if (!PreViewAddDst.IsEmpty())
						{
							FString Base1, Sw1, Base2, Sw2;
							SplitRegSwizzle(Inst.Args[1], Base1, Sw1);
							SplitRegSwizzle(Inst.Args[2], Base2, Sw2);
							if (Base1.Equals(PreViewAddDst) || Base2.Equals(PreViewAddDst))
							{
								FString DstBase, DstMask;
								SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
								VsTranslatedWorldPosReg = DstBase;
								VsTranslatedWorldPosMask = DstMask.IsEmpty() ? TEXT("xyz") : DstMask;
								bInWpoRegion = true;
								continue;
							}
						}
					}
					// If Phase 1 arithmetic overwrote an ObjPos register (e.g. ObjPos + Local*M -> AWP), it is no longer raw ObjPos
					if (Inst.OpCode == TEXT("mul") && Inst.Args.Num() >= 3)
					{
						FString DstB, DstM, B1, S1, B2, S2;
						SplitRegSwizzle(Inst.Args[0], DstB, DstM);
						SplitRegSwizzle(Inst.Args[1], B1, S1);
						SplitRegSwizzle(Inst.Args[2], B2, S2);
						if ((PrimBasisRegs.Contains(B1) || PrimBasisRegs.Contains(B2)) &&
							!VsTangentLocalRegs.Contains(B1) && !VsNormalLocalRegs.Contains(B1) && !VsBinormalLocalRegs.Contains(B1) &&
							!VsTangentLocalRegs.Contains(B2) && !VsNormalLocalRegs.Contains(B2) && !VsBinormalLocalRegs.Contains(B2))
						{
							PrimBasisRegs.Add(DstB);
						}
						else
						{
							PrimBasisRegs.Remove(DstB);
						}
					}
					else if (Inst.Args.Num() >= 1 && !Inst.OpCode.Equals(TEXT("imul")))
					{
						FString WD, WM;
						SplitRegSwizzle(Inst.Args[0], WD, WM);
						PrimBasisRegs.Remove(WD);
					}
					if (Inst.Args.Num() >= 1)
					{
						FString WD, WM;
						SplitRegSwizzle(Inst.Args[0], WD, WM);
						ObjPosRegs.Remove(WD);
					}
					continue;
				}

				// Phase 2: Translate WPO math between TranslatedWorldPosition and clip-space projection
				if (TrackVsPrimStructOffsets(Inst) || HandleVsStructuredLoad(Inst))
					continue;

				if (Inst.OpCode == TEXT("ld_indexable") && Inst.Args.Num() >= 3 && !Inst.bIsTex3D)
				{
					FString SrcB, SrcSw;
					SplitRegSwizzle(Inst.Args[2], SrcB, SrcSw);
					const FString IdxK = RegIdxKey(Inst.Args[1]);
					if (ColorIdxRegs.Contains(IdxK) || (!ColorBufferReg.IsEmpty() && SrcB.Equals(ColorBufferReg, ESearchCase::IgnoreCase)))
					{
						ColorBufferReg = SrcB;
						EmitVertexColorFromBuffer(Inst.Args[0], Inst.Args[2]);
						ClearVfIdxForDst(Inst.Args[0]);
						continue;
					}
					if (PsVertexFactory.Contains(TEXT("NiagaraSprite")) || PsVertexFactory.Contains(TEXT("ParticleSprite")))
					{
						FExprPin Bp; Bp.bIsBoilerplate = true;
						SetReg(Inst.Args[0], Bp);
						ClearVfIdxForDst(Inst.Args[0]);
						continue;
					}
					int32 CoordIdx = 0;
					if (const int32* TrackedUv = UvIdxRegs.Find(IdxK))
					{
						CoordIdx = *TrackedUv;
					}
					else
					{
						const bool bOddUv = CurrentDstMask.Contains(TEXT("z")) || CurrentDstMask.Contains(TEXT("w")) ||
							SrcSw.StartsWith(TEXT("zw")) || SrcSw.StartsWith(TEXT("wz"));
						CoordIdx = bOddUv ? FMath::Min(VsOddUvIdx, 3) : FMath::Min(VsEvenUvIdx, 2);
						if (bOddUv) VsOddUvIdx += 2; else VsEvenUvIdx += 2;
					}
					UMaterialExpressionTextureCoordinate* UV = Spawn<UMaterialExpressionTextureCoordinate>(8);
					if (UV) UV->CoordinateIndex = CoordIdx;
					FExprPin UvPin = { UV, TEXT(""), 2, 8, false };
					if (CurrentDstMask.Len() == 1)
					{
						const int32 LaneIdx = SwizzleCharToIndex(CurrentDstMask[0]);
						const TCHAR Ch = SrcSw.IsValidIndex(LaneIdx) ? NormalizeSwizzleChar(SrcSw[LaneIdx]) : CurrentDstMask[0];
						UvPin = ApplyMask(UvPin, (Ch == TEXT('y') || Ch == TEXT('w')) ? TEXT("y") : TEXT("x"), true);
						SetReg(Inst.Args[0], UvPin);
					}
					else
					{
						FString Mapped;
						for (int32 k = 0; k < CurrentDstMask.Len(); ++k)
						{
							const int32 LaneIdx = FMath::Clamp(SwizzleCharToIndex(CurrentDstMask[k]), 0, 3);
							const TCHAR Ch = SrcSw.IsValidIndex(LaneIdx) ? NormalizeSwizzleChar(SrcSw[LaneIdx]) : TEXT("xyzw")[LaneIdx];
							Mapped.AppendChar((Ch == TEXT('y') || Ch == TEXT('w')) ? TEXT('y') : TEXT('x'));
						}
						if (Mapped.Equals(TEXT("xy")))
							SetReg(Inst.Args[0], UvPin);
						else
							SetReg(Inst.Args[0], ApplyMask(UvPin, Mapped, true));
					}
					ClearVfIdxForDst(Inst.Args[0]);
					continue;
				}
				if (Inst.Args.Num() >= 2 && Inst.OpCode == TEXT("sincos") && Inst.Args[0].Equals(TEXT("null"), ESearchCase::IgnoreCase))
					ClearVfIdxForDst(Inst.Args[1]);
				else if (Inst.Args.Num() >= 1 && !Inst.OpCode.Equals(TEXT("if_nz")) && !Inst.OpCode.Equals(TEXT("if_z")) &&
					!Inst.OpCode.Equals(TEXT("else")) && !Inst.OpCode.Equals(TEXT("endif")))
					ClearVfIdxForDst(Inst.Args[0]);

				if (TryHandleRand3DPCG16AndBitAnd(VsInsts, vi))
					continue;

				// AbsoluteWorldPosition = TranslatedWorldPosition - PreViewTranslation (<ViewCb>[70])
				if (Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3 &&
					Inst.Args[2].Contains(TEXT("-") + ViewCbPrefix + TEXT("[70]")))
				{
					FString Base2, Sw2;
					SplitRegSwizzle(Inst.Args[2], Base2, Sw2);
					FString Eff2 = ComputeEffectiveSwizzle(Sw2, false);
					UMaterialExpressionWorldPosition* WP = Spawn<UMaterialExpressionWorldPosition>(8);
					FExprPin WpPin = MakeDemotedWS(WP, 7);
					if (!Eff2.IsEmpty() && !Eff2.Equals(TEXT("xyz"))) WpPin = ApplyMask(WpPin, Eff2, true);
					SetReg(Inst.Args[0], WpPin);
					continue;
				}

				// Final WPO addition: add rFinal.xyz, rWpo, rTranslatedWP  OR  mad rFinal.xyz, rA, rB, rTranslatedWP
				if (Inst.OpCode == TEXT("mad") && Inst.Args.Num() >= 4 && !VsTranslatedWorldPosReg.IsEmpty() && CurrentDstMask.Len() == 3)
				{
					FString Base3, Sw3;
					SplitRegSwizzle(Inst.Args[3], Base3, Sw3);
					if (Base3 == VsTranslatedWorldPosReg && !Inst.Args[3].StartsWith(TEXT("-")) &&
						(VsTranslatedWorldPosMask.IsEmpty() || ComputeEffectiveSwizzle(Sw3, false).Equals(VsTranslatedWorldPosMask)))
					{
						FExprPin A = ResolveOperand(Inst.Args[1]);
						FExprPin B = ResolveOperand(Inst.Args[2]);
						if (A.IsValid() && B.IsValid() && !A.bIsBoilerplate && !B.bIsBoilerplate)
						{
							MatchBinaryChannels(A, B);
							const int32 D = FMath::Max(0, FMath::Min(A.Depth, B.Depth) - 1);
							UMaterialExpressionMultiply* MulNode = Spawn<UMaterialExpressionMultiply>(D);
							ConnectSmart(A.Expr, A.OutputPin, MulNode, TEXT("A"));
							ConnectSmart(B.Expr, B.OutputPin, MulNode, TEXT("B"));
							CapturedWpoPin = { MulNode, TEXT(""), FMath::Max(A.NumChannels, B.NumChannels), D, false };
							FString DstBase, DstMask;
							SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
							VsTranslatedWorldPosReg = DstBase;
							VsTranslatedWorldPosMask = DstMask.IsEmpty() ? TEXT("xyz") : DstMask;
							continue;
						}
					}
				}
				if (Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3 && !VsTranslatedWorldPosReg.IsEmpty() && CurrentDstMask.Len() == 3)
				{
					FString Base1, Sw1, Base2, Sw2;
					SplitRegSwizzle(Inst.Args[1], Base1, Sw1);
					SplitRegSwizzle(Inst.Args[2], Base2, Sw2);
					if (Base1 == VsTranslatedWorldPosReg && !Inst.Args[1].StartsWith(TEXT("-")) &&
						(VsTranslatedWorldPosMask.IsEmpty() || ComputeEffectiveSwizzle(Sw1, false).Equals(VsTranslatedWorldPosMask)))
					{
						FExprPin Candidate = ResolveOperand(Inst.Args[2]);
						FString DstBase, DstMask;
						SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
						VsTranslatedWorldPosReg = DstBase;
						VsTranslatedWorldPosMask = DstMask.IsEmpty() ? TEXT("xyz") : DstMask;
						if (Candidate.IsValid() && !Candidate.bIsBoilerplate) { CapturedWpoPin = Candidate; }
						continue;
					}
					if (Base2 == VsTranslatedWorldPosReg && !Inst.Args[2].StartsWith(TEXT("-")) &&
						(VsTranslatedWorldPosMask.IsEmpty() || ComputeEffectiveSwizzle(Sw2, false).Equals(VsTranslatedWorldPosMask)))
					{
						FExprPin Candidate = ResolveOperand(Inst.Args[1]);
						FString DstBase, DstMask;
						SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
						VsTranslatedWorldPosReg = DstBase;
						VsTranslatedWorldPosMask = DstMask.IsEmpty() ? TEXT("xyz") : DstMask;
						if (Candidate.IsValid() && !Candidate.bIsBoilerplate) { CapturedWpoPin = Candidate; }
						continue;
					}
				}

				// Compare instructions saved for movc / if_nz
				if (TryHandleCompareInstruction(Inst))
				{
					continue;
				}

				// sincos dstSin, dstCos, srcRadians
				if (Inst.OpCode == TEXT("sincos") && Inst.Args.Num() >= 3)
				{
					FExprPin Angle = ResolveOperand(Inst.Args[2]);
					if (Angle.IsValid())
					{
						const int32 D = FMath::Max(0, Angle.Depth - 1);
						if (!Inst.Args[0].Equals(TEXT("null"), ESearchCase::IgnoreCase))
						{
							UMaterialExpressionSine* SinNode = Spawn<UMaterialExpressionSine>(D);
							if (SinNode) SinNode->Period = UE_TWO_PI;
							ConnectSmart(Angle.Expr, Angle.OutputPin, SinNode, TEXT(""));
							SetReg(Inst.Args[0], { SinNode, TEXT(""), Angle.NumChannels, D, false });
						}
						if (!Inst.Args[1].Equals(TEXT("null"), ESearchCase::IgnoreCase))
						{
							UMaterialExpressionCosine* CosNode = Spawn<UMaterialExpressionCosine>(D);
							if (CosNode) CosNode->Period = UE_TWO_PI;
							ConnectSmart(Angle.Expr, Angle.OutputPin, CosNode, TEXT(""));
							SetReg(Inst.Args[1], { CosNode, TEXT(""), Angle.NumChannels, D, false });
						}
					}
					continue;
				}

				FExprPin OutPin;
				if (Inst.OpCode == TEXT("movc") && Inst.Args.Num() >= 4)
				{
					FString CondBase, CondSwiz;
					SplitRegSwizzle(Inst.Args[1], CondBase, CondSwiz);
					FString CondEff = ComputeEffectiveSwizzle(CondSwiz, false);
					const FString CondEffKey = CondEff.IsEmpty() ? CondBase : (CondBase + TEXT(".") + CondEff);
					if (TryHandleStandardMovc(Inst, CondBase, CondEff, CondEffKey, OutPin) && OutPin.bIsBoilerplate)
					{
						SetReg(Inst.Args[0], OutPin);
						continue;
					}
				}
				else if (Inst.OpCode == TEXT("mov") && Inst.Args.Num() >= 2)
				{
					OutPin = ResolveOperand(Inst.Args[1]);
				}
				else if ((Inst.OpCode == TEXT("add") || Inst.OpCode == TEXT("iadd") ||
					Inst.OpCode == TEXT("mul") || Inst.OpCode == TEXT("div") ||
					Inst.OpCode == TEXT("min") || Inst.OpCode == TEXT("imin") || Inst.OpCode == TEXT("umin") ||
					Inst.OpCode == TEXT("max") || Inst.OpCode == TEXT("imax") || Inst.OpCode == TEXT("umax") ||
					Inst.OpCode == TEXT("dp2") || Inst.OpCode == TEXT("dp3") || Inst.OpCode == TEXT("dp4")) && Inst.Args.Num() >= 3)
				{
					FExprPin A = ResolveOperand(Inst.Args[1]);
					FExprPin B = ResolveOperand(Inst.Args[2]);
					const bool bIsDot = Inst.OpCode.StartsWith(TEXT("dp"));
					if (A.bIsBoilerplate || B.bIsBoilerplate)
					{
						OutPin.bIsBoilerplate = true;
					}
					else if (A.IsValid() && B.IsValid())
					{
						MatchBinaryChannels(A, B);
						const int32 D = FMath::Max(0, FMath::Min(A.Depth, B.Depth) - 1);
						const int32 OutCh = bIsDot ? 1 : FMath::Max(A.NumChannels, B.NumChannels);
						UMaterialExpression* Node = nullptr;
						if (Inst.OpCode == TEXT("add") || Inst.OpCode == TEXT("iadd")) Node = Spawn<UMaterialExpressionAdd>(D);
						else if (Inst.OpCode == TEXT("mul")) Node = Spawn<UMaterialExpressionMultiply>(D);
						else if (Inst.OpCode == TEXT("div")) Node = Spawn<UMaterialExpressionDivide>(D);
						else if (Inst.OpCode == TEXT("min") || Inst.OpCode == TEXT("imin") || Inst.OpCode == TEXT("umin")) Node = Spawn<UMaterialExpressionMin>(D);
						else if (Inst.OpCode == TEXT("max") || Inst.OpCode == TEXT("imax") || Inst.OpCode == TEXT("umax")) Node = Spawn<UMaterialExpressionMax>(D);
						else Node = Spawn<UMaterialExpressionDotProduct>(D);
						if (Node)
						{
							ConnectSmart(A.Expr, A.OutputPin, Node, TEXT("A"));
							ConnectSmart(B.Expr, B.OutputPin, Node, TEXT("B"));
							OutPin = { Node, TEXT(""), OutCh, D, false };
						}
					}
				}
				else if (Inst.OpCode == TEXT("imul") && Inst.Args.Num() >= 4)
				{
					FExprPin A = ResolveOperand(Inst.Args[2]);
					FExprPin B = ResolveOperand(Inst.Args[3]);
					if (A.IsValid() && B.IsValid() && !A.bIsBoilerplate && !B.bIsBoilerplate)
					{
						MatchBinaryChannels(A, B);
						const int32 D = FMath::Max(0, FMath::Min(A.Depth, B.Depth) - 1);
						UMaterialExpressionMultiply* MulNode = Spawn<UMaterialExpressionMultiply>(D);
						ConnectSmart(A.Expr, A.OutputPin, MulNode, TEXT("A"));
						ConnectSmart(B.Expr, B.OutputPin, MulNode, TEXT("B"));
						FExprPin Prod = { MulNode, TEXT(""), FMath::Max(A.NumChannels, B.NumChannels), D, false };
						if (!Inst.Args[1].Equals(TEXT("null"), ESearchCase::IgnoreCase))
							SetReg(Inst.Args[1], Prod);
						if (!Inst.Args[0].Equals(TEXT("null"), ESearchCase::IgnoreCase))
							SetReg(Inst.Args[0], MakeConst(0.0f, D));
						continue;
					}
					if (A.bIsBoilerplate || B.bIsBoilerplate)
					{
						FExprPin Bp; Bp.bIsBoilerplate = true;
						if (!Inst.Args[1].Equals(TEXT("null"), ESearchCase::IgnoreCase)) SetReg(Inst.Args[1], Bp);
						continue;
					}
				}
				else if ((Inst.OpCode == TEXT("mad") || Inst.OpCode == TEXT("imad")) && Inst.Args.Num() >= 4)
				{
					// MD_DeferredDecal: `mad r0.xyz, r0.xyzx, l(0.5, 0.5, 0.5, 0), l(0.5, 0.5, 0.5, 0)` maps
					// decal projection space [-1..1] to Decal UV [0..1] where .yz is TexCoord0!
					if (Material && Material->MaterialDomain == MD_DeferredDecal && CurrentDstMask.Equals(TEXT("xyz")))
					{
						float LitB = 0.0f, LitC = 0.0f;
						if (TryParseSingleLiteral(Inst.Args[2], LitB) && TryParseSingleLiteral(Inst.Args[3], LitC) &&
						    FMath::IsNearlyEqual(LitB, 0.5f, 0.01f) && FMath::IsNearlyEqual(LitC, 0.5f, 0.01f))
						{
							// DeferredDecal.usf swaps .zyx -> .xy for UV, so DecalPos.y=UV.v and DecalPos.z=UV.u
							FExprPin TC0 = GetOrSpawnTexCoord(0);
							FExprPin TC0U = ApplyMask(TC0, TEXT("x"), false);
							FExprPin TC0V = ApplyMask(TC0, TEXT("y"), false);
							FExprPin DecalPos = CombinePins(CombinePins(MakeConst(0.5f, 7), TC0V), TC0U);
							SetReg(Inst.Args[0], DecalPos);
							continue;
						}
					}

					FExprPin A = ResolveOperand(Inst.Args[1]);
					FExprPin B = ResolveOperand(Inst.Args[2]);
					FExprPin C = ResolveOperand(Inst.Args[3]);
					if (A.bIsBoilerplate || B.bIsBoilerplate)
					{
						if (C.IsValid() && !C.bIsBoilerplate) OutPin = C;
						else OutPin.bIsBoilerplate = true;
					}
					else if (A.IsValid() && B.IsValid())
					{
						MatchBinaryChannels(A, B);
						const int32 D = FMath::Max(0, FMath::Min(A.Depth, B.Depth) - 1);
						UMaterialExpressionMultiply* MulNode = Spawn<UMaterialExpressionMultiply>(D);
						ConnectSmart(A.Expr, A.OutputPin, MulNode, TEXT("A"));
						ConnectSmart(B.Expr, B.OutputPin, MulNode, TEXT("B"));
						FExprPin Prod = { MulNode, TEXT(""), FMath::Max(A.NumChannels, B.NumChannels), D, false };
						if (C.IsValid() && !C.bIsBoilerplate)
						{
							MatchBinaryChannels(Prod, C);
							const int32 D2 = FMath::Max(0, FMath::Min(Prod.Depth, C.Depth) - 1);
							UMaterialExpressionAdd* AddNode = Spawn<UMaterialExpressionAdd>(D2);
							ConnectSmart(Prod.Expr, Prod.OutputPin, AddNode, TEXT("A"));
							ConnectSmart(C.Expr, C.OutputPin, AddNode, TEXT("B"));
							OutPin = { AddNode, TEXT(""), FMath::Max(Prod.NumChannels, C.NumChannels), D2, false };
						}
						else OutPin = Prod;
					}
				}
				else if (TryHandleUnaryOp(Inst, OutPin))
				{
				}
				else if (Inst.OpCode.StartsWith(TEXT("sample")) && Inst.Args.Num() >= 3)
				{
					if (Inst.bIsTex3D)
					{
						// Volumetric/wind 3D textures default to 0 so downstream additive terms stay clean
						SetReg(Inst.Args[0], MakeConst(0.0f, 8));
						continue;
					}
					FExprPin UV = ResolveOperand(Inst.Args[1]);
					if (!UV.bIsBoilerplate)
					{
						FString TexReg = Inst.Args[2];
						FString TexBase, TexSwiz;
						SplitRegSwizzle(TexReg, TexBase, TexSwiz);

						UTexture2D* ResolvedTex = nullptr;
						FString ResolvedTexName;
						FString ResolvedParamName;
						if (VsTextureSlots.Num() > 0)
						{
							if (const FString* ExactName = VsTextureSlots.Find(TexBase))
							{
								ResolvedTexName = *ExactName;
								if (UTexture2D** Found = TextureByName.Find(*ExactName))
								{
									ResolvedTex = *Found;
								}
								else
								{
									const FString SanitizedExact = FUExplorerAssetImporter::SanitizeAssetName(*ExactName);
									for (const auto& Pair : TextureByName)
									{
										if (Pair.Key.Equals(*ExactName, ESearchCase::IgnoreCase) ||
										    FUExplorerAssetImporter::SanitizeAssetName(Pair.Key).Equals(SanitizedExact, ESearchCase::IgnoreCase))
										{
											ResolvedTex = Pair.Value;
											break;
										}
									}
								}
								if (const FString* ParamName = VsTextureParamNames.Find(TexBase); ParamName && !ParamName->IsEmpty())
									ResolvedParamName = *ParamName;
							}
							else
							{
								continue; // Engine texture, not a material texture
							}
						}
						else if (OrderedTextures.Num() > 0)
						{
							int32 RawTexIdx = TexBase.StartsWith(TEXT("t")) ? FCString::Atoi(*TexBase.Mid(1)) : 0;
							const auto& TP = OrderedTextures[FMath::Max(0, RawTexIdx) % OrderedTextures.Num()];
							ResolvedTexName = TP.Key;
							ResolvedTex = TP.Value;
						}

						const int32 D = FMath::Max(1, UV.IsValid() ? (UV.Depth - 1) : 6);
						UMaterialExpressionTextureSampleParameter2D* TexNode = Spawn<UMaterialExpressionTextureSampleParameter2D>(D);
						if (TexNode)
						{
							if (ResolvedTex)
							{
								const FString& FinalParamName = !ResolvedParamName.IsEmpty() ? ResolvedParamName : ResolvedTexName;
								TexNode->ParameterName = FName(*FinalParamName);
								TexNode->Texture = ResolvedTex;
								TexNode->AutoSetSampleType();
							}
							if (UV.IsValid())
							{
								FExprPin SafeUV = UV.NumChannels > 2 ? ApplyMask(UV, TEXT("xy"), true) : UV;
								ConnectSmart(SafeUV.Expr, SafeUV.OutputPin, TexNode, TEXT("UVs"));
							}
						}
						FString DstBase, DstMask;
						SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
						OutPin = ExtractTexSamplePin(TexNode, DstMask, TexSwiz, D);
						OutPin = WrapNormalMapToRaw01(TexNode, OutPin, D);
					}
				}

				if (Inst.bSaturate && OutPin.IsValid())
				{
					const int32 D = FMath::Max(0, OutPin.Depth - 1);
					UMaterialExpressionSaturate* Sat = Spawn<UMaterialExpressionSaturate>(D);
					ConnectSmart(OutPin.Expr, OutPin.OutputPin, Sat, TEXT(""));
					OutPin = { Sat, TEXT(""), OutPin.NumChannels, D, false };
				}

				if (OutPin.IsValid() || OutPin.bIsBoilerplate)
				{
					SetReg(Inst.Args[0], OutPin);
				}
			}

			FExprPin WpoOut = CapturedWpoPin;
			const int32 WpoNodesSpawned = NodeCounter - StartNodeCount;
			const bool bUsedFallback = !CapturedWpoPin.IsValid() && WpoOut.IsValid();
			UE_LOG(LogUExplorerShaderTranslator, Log,
				TEXT("Translated VS WPO for '%s': %d nodes (InWpoRegion=%d, TWP=%s.%s, Captured=%d, Fallback=%d, View=%s, Mat=%s, MPC=%s, Struct=%s, Pos=%s)"),
				*Material->GetName(), WpoNodesSpawned, bInWpoRegion ? 1 : 0,
				*VsTranslatedWorldPosReg, *VsTranslatedWorldPosMask,
				CapturedWpoPin.IsValid() ? 1 : 0, bUsedFallback ? 1 : 0,
				*ViewCbPrefix, *MaterialCbPrefix, *MpcCbPrefix, *StructuredTexReg, *PosOutputReg);

			// Wire non-trivial VS CustomUVs (TEXCOORD0..3 -> o2/o3/o4 .xy/.zw) to MP_CustomizedUVs0..7
			if (Material && Material->MaterialDomain == MD_Surface)
			{
				auto TryWireCustomUv = [&](const FString& OutReg, const FString& Swiz, int32 UvIdx)
				{
					if (UvIdx < 0 || UvIdx > 7) return;
					FExprPin UvPin;
					if (!ResolveReg(OutReg, Swiz, UvPin) || !UvPin.IsValid() || UvPin.bIsBoilerplate) return;
					if (Cast<UMaterialExpressionTextureCoordinate>(UvPin.Expr) != nullptr) return;
					if (UvPin.NumChannels > 2) UvPin = ApplyMask(UvPin, TEXT("xy"), true);
					if (Material->NumCustomizedUVs <= UvIdx) Material->NumCustomizedUVs = UvIdx + 1;
					ConnectToRootSmart(UvPin.Expr, UvPin.OutputPin, static_cast<EMaterialProperty>(MP_CustomizedUVs0 + UvIdx));
				};
				bool bInOutSig = false;
				for (const FString& L : Lines)
				{
					if (L.Contains(TEXT("Output signature:"))) { bInOutSig = true; continue; }
					if (bInOutSig && L.StartsWith(TEXT("vs_"))) break;
					if (bInOutSig && L.Contains(TEXT("TEXCOORD")))
					{
						TArray<FString> Toks;
						L.Replace(TEXT("//"), TEXT("")).ParseIntoArrayWS(Toks);
						if (Toks.Num() >= 4 && Toks[0].Equals(TEXT("TEXCOORD")))
						{
							const int32 SemIdx = FCString::Atoi(*Toks[1]);
							const int32 RegNum = FCString::Atoi(*Toks[3]);
							if (SemIdx >= 0 && SemIdx <= 3 && RegNum >= 0 && RegNum <= 7)
							{
								const FString RegName = FString::Printf(TEXT("o%d"), RegNum);
								TryWireCustomUv(RegName, TEXT("xy"), SemIdx * 2);
								TryWireCustomUv(RegName, TEXT("zw"), SemIdx * 2 + 1);
							}
						}
					}
				}
			}

			if (WpoOut.IsValid())
			{
				if (WpoOut.NumChannels > 3) WpoOut = ApplyMask(WpoOut, TEXT("xyz"), true);
				ConnectToRootSmart(WpoOut.Expr, WpoOut.OutputPin, MP_WorldPositionOffset);
				RestoreState();
				return true;
			}
			RestoreState();
			return false;
		}

		// Translate Distortion pass PS (FDistortionMeshPS) -> MP_Refraction
		bool TranslateDistortionRefraction(const FString& DistortionShaderAsm, const TSharedPtr<FJsonObject>& MatObjJson)
		{
			if (DistortionShaderAsm.IsEmpty() || !Material) return false;
			// Skip stub NoRefract distortion shaders that unconditionally discard all pixels
			if (DistortionShaderAsm.Contains(TEXT("discard_nz l(-1)")))
				return false;

			const int32 SavedMatCb = PsMaterialCbSlot;
			const int32 SavedViewCb = PsViewCbSlot;
			const TMap<FString, FString> SavedTexMap = PsTextureSlots;
			const TMap<FString, FString> SavedTexParamMap = PsTextureParamNames;
			const TMap<FString, FExprPin> SavedRegs = RegValues;
			const FExprPin SavedNormal = CapturedNormalPin;
			const FExprPin SavedOpacity = CapturedOpacityPin;
			const FExprPin SavedOpacityMask = CapturedOpacityMaskPin;

			auto RestoreDistState = [&]()
			{
				PsMaterialCbSlot = SavedMatCb;
				PsViewCbSlot = SavedViewCb;
				PsTextureSlots = SavedTexMap;
				PsTextureParamNames = SavedTexParamMap;
				RegValues = SavedRegs;
				CapturedNormalPin = SavedNormal;
				CapturedOpacityPin = SavedOpacity;
				CapturedOpacityMaskPin = SavedOpacityMask;
			};

			if (MatObjJson.IsValid())
			{
				double Tmp = -1.0;
				if (MatObjJson->TryGetNumberField(TEXT("DistMaterialCbSlot"), Tmp) && Tmp >= 0.0)
					PsMaterialCbSlot = static_cast<int32>(Tmp);
				if (MatObjJson->TryGetNumberField(TEXT("DistViewCbSlot"), Tmp) && Tmp >= 0.0)
					PsViewCbSlot = static_cast<int32>(Tmp);
				const TSharedPtr<FJsonObject>* DistTexObj = nullptr;
				if (MatObjJson->TryGetObjectField(TEXT("DistTextureSlots"), DistTexObj) && DistTexObj && DistTexObj->IsValid())
				{
					PsTextureSlots.Empty();
					for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*DistTexObj)->Values)
					{
						FString TexName;
						if (Pair.Value.IsValid() && Pair.Value->TryGetString(TexName))
							PsTextureSlots.Emplace(Pair.Key, TexName);
					}
				}
				const TSharedPtr<FJsonObject>* DistParamObj = nullptr;
				if (MatObjJson->TryGetObjectField(TEXT("DistTextureParamNames"), DistParamObj) && DistParamObj && DistParamObj->IsValid())
				{
					PsTextureParamNames.Empty();
					for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*DistParamObj)->Values)
					{
						FString PName;
						if (Pair.Value.IsValid() && Pair.Value->TryGetString(PName))
							PsTextureParamNames.Emplace(Pair.Key, PName);
					}
				}
			}

			RegValues.Empty();
			CapturedNormalPin = FExprPin();
			CapturedOpacityPin = FExprPin();
			CapturedOpacityMaskPin = FExprPin();

			const bool bSavedSuppress = bSuppressRootConnections;
			bSuppressRootConnections = true;
			ParseAndBuild(DistortionShaderAsm);
			bSuppressRootConnections = bSavedSuppress;

			FExprPin RefractPin;
			// Prefer explicit refraction/IOR scalar parameter if the material defines one
			for (const auto& Pair : ParamCache)
			{
				if (Pair.Key.Contains(TEXT("Refract"), ESearchCase::IgnoreCase) && !Pair.Key.Contains(TEXT("DepthBias"), ESearchCase::IgnoreCase))
				{
					RefractPin = Pair.Value;
					break;
				}
				if (Pair.Key.Equals(TEXT("IOR"), ESearchCase::IgnoreCase) || Pair.Key.Contains(TEXT("IndexOfRefraction"), ESearchCase::IgnoreCase))
				{
					RefractPin = Pair.Value;
					break;
				}
			}
			if (!RefractPin.IsValid())
			{
				RefractPin = MakeConst(1.03f, 1);
			}

			Material->RefractionMethod = ERefractionMode::RM_IndexOfRefraction;
			ConnectToRootSmart(RefractPin.Expr, RefractPin.OutputPin, MP_Refraction);
			RestoreDistState();
			return true;
		}
	};

	struct FRootOutputSlot
	{
		FString Name;
		FExpressionInput* Input;
		FLinearColor Color;
	};

	static void CollectRootOutputSlots(UMaterial* Mat, TArray<FRootOutputSlot>& OutSlots)
	{
		if (!Mat || !Mat->GetEditorOnlyData()) return;
		UMaterialEditorOnlyData* Ed = Mat->GetEditorOnlyData();
		auto AddIfValid = [&](const TCHAR* SlotName, FExpressionInput& In, const FLinearColor& Color)
		{
			if (In.Expression) OutSlots.Add({ SlotName, &In, Color });
		};
		AddIfValid(TEXT("BaseColor"),           Ed->BaseColor,                          FLinearColor(0.18f, 0.45f, 0.85f, 1.f));
		AddIfValid(TEXT("EmissiveColor"),       Ed->EmissiveColor,                      FLinearColor(0.90f, 0.55f, 0.12f, 1.f));
		AddIfValid(TEXT("Opacity"),             Ed->Opacity,                            FLinearColor(0.55f, 0.80f, 0.90f, 1.f));
		AddIfValid(TEXT("OpacityMask"),         Ed->OpacityMask,                        FLinearColor(0.45f, 0.70f, 0.80f, 1.f));
		AddIfValid(TEXT("Metallic"),            Ed->Metallic,                           FLinearColor(0.65f, 0.65f, 0.75f, 1.f));
		AddIfValid(TEXT("Specular"),            Ed->Specular,                           FLinearColor(0.75f, 0.75f, 0.65f, 1.f));
		AddIfValid(TEXT("Roughness"),           Ed->Roughness,                          FLinearColor(0.55f, 0.45f, 0.75f, 1.f));
		AddIfValid(TEXT("Anisotropy"),          Ed->Anisotropy,                         FLinearColor(0.60f, 0.50f, 0.70f, 1.f));
		AddIfValid(TEXT("Normal"),              Ed->Normal,                             FLinearColor(0.35f, 0.35f, 0.95f, 1.f));
		AddIfValid(TEXT("Tangent"),             Ed->Tangent,                            FLinearColor(0.45f, 0.45f, 0.85f, 1.f));
		AddIfValid(TEXT("WPO"),                 Ed->WorldPositionOffset,                FLinearColor(0.20f, 0.75f, 0.35f, 1.f));
		AddIfValid(TEXT("SubsurfaceColor"),     Ed->SubsurfaceColor,                    FLinearColor(0.85f, 0.30f, 0.45f, 1.f));
		AddIfValid(TEXT("AmbientOcclusion"),    Ed->AmbientOcclusion,                   FLinearColor(0.50f, 0.50f, 0.50f, 1.f));
		AddIfValid(TEXT("Refraction"),          Ed->Refraction,                         FLinearColor(0.25f, 0.80f, 0.75f, 1.f));
		AddIfValid(TEXT("PixelDepthOffset"),    Ed->PixelDepthOffset,                   FLinearColor(0.70f, 0.40f, 0.80f, 1.f));
		AddIfValid(TEXT("ShadingModel"),        Ed->ShadingModelFromMaterialExpression, FLinearColor(0.80f, 0.80f, 0.30f, 1.f));
	}

	/** Replace raw math subgraphs with native UE Engine Material Functions / high-level expressions
	 *  (FlattenNormal, Desaturation, Panner, CheapContrast) so translated graphs are cleaner and more 1:1. */
	static int32 CollapseEngineMaterialFunctions(UMaterial* Mat)
	{
		if (!Mat || !Mat->GetEditorOnlyData()) return 0;

		auto ReplaceAllUsesOf = [&](UMaterialExpression* OldExpr, UMaterialExpression* NewExpr)
		{
			if (!OldExpr || !NewExpr || OldExpr == NewExpr) return;
			for (UMaterialExpression* E : Mat->GetExpressions())
			{
				if (!E || E == NewExpr) continue;
				for (FExpressionInputIterator It(E); It; ++It)
				{
					if (It.Input && It.Input->Expression == OldExpr)
					{
						It.Input->Expression = NewExpr;
						It.Input->OutputIndex = 0;
					}
				}
			}
			TArray<FRootOutputSlot> Slots;
			CollectRootOutputSlots(Mat, Slots);
			for (const FRootOutputSlot& S : Slots)
			{
				if (S.Input && S.Input->Expression == OldExpr)
				{
					S.Input->Expression = NewExpr;
					S.Input->OutputIndex = 0;
				}
			}
		};

		auto CopyInput = [](const FExpressionInput& Src, FExpressionInput& Dst)
		{
			Dst.Expression  = Src.Expression;
			Dst.OutputIndex = Src.OutputIndex;
			Dst.Mask        = Src.Mask;
			Dst.MaskR       = Src.MaskR;
			Dst.MaskG       = Src.MaskG;
			Dst.MaskB       = Src.MaskB;
			Dst.MaskA       = Src.MaskA;
		};

		auto IsConst3Near = [](const UMaterialExpression* E, float X, float Y, float Z, float Eps = 0.02f) -> bool
		{
			if (const UMaterialExpressionConstant3Vector* C3 = Cast<UMaterialExpressionConstant3Vector>(E))
			{
				return FMath::Abs(C3->Constant.R - X) <= Eps &&
				       FMath::Abs(C3->Constant.G - Y) <= Eps &&
				       FMath::Abs(C3->Constant.B - Z) <= Eps;
			}
			if (const UMaterialExpressionConstant4Vector* C4 = Cast<UMaterialExpressionConstant4Vector>(E))
			{
				return FMath::Abs(C4->Constant.R - X) <= Eps &&
				       FMath::Abs(C4->Constant.G - Y) <= Eps &&
				       FMath::Abs(C4->Constant.B - Z) <= Eps;
			}
			return false;
		};

		auto GetConstScalar = [](const UMaterialExpression* E, float& OutVal) -> bool
		{
			if (const UMaterialExpressionConstant* C = Cast<UMaterialExpressionConstant>(E))
			{
				OutVal = C->R;
				return true;
			}
			return false;
		};

		auto UnwrapMaskToTexCoord = [](UMaterialExpression* E) -> UMaterialExpressionTextureCoordinate*
		{
			if (UMaterialExpressionTextureCoordinate* TC = Cast<UMaterialExpressionTextureCoordinate>(E)) return TC;
			if (UMaterialExpressionComponentMask* Mask = Cast<UMaterialExpressionComponentMask>(E))
			{
				// Only unwrap 2-channel RG masks! A 1-channel mask (e.g. UV.x for a scalar angle) must NEVER become a float2 Panner!
				if ((Mask->R + Mask->G + Mask->B + Mask->A) == 2)
					return Cast<UMaterialExpressionTextureCoordinate>(Mask->Input.Expression);
			}
			return nullptr;
		};

		int32 CollapsedCount = 0;
		TArray<UMaterialExpression*> Snapshot;
		for (UMaterialExpression* E : Mat->GetExpressions())
		{
			if (E) Snapshot.Add(E);
		}

		// Pass 0a: Collapse Add(Mul(X, -1), 1.0) -> OneMinus(X) and Add(A, Mul(B, -1)) -> Subtract(A, B)
		auto ExtractNegatedOperand = [](UMaterialExpression* Cand, FExpressionInput& OutInner) -> bool
		{
			UMaterialExpressionMultiply* Mul = Cast<UMaterialExpressionMultiply>(Cand);
			if (!Mul) return false;
			auto IsNegOne = [](const UMaterialExpression* C) -> bool
			{
				if (const UMaterialExpressionConstant* C1 = Cast<UMaterialExpressionConstant>(C))
					return FMath::IsNearlyEqual(C1->R, -1.0f, 0.001f);
				if (const UMaterialExpressionConstant2Vector* C2 = Cast<UMaterialExpressionConstant2Vector>(C))
					return FMath::IsNearlyEqual(C2->R, -1.0f, 0.001f) && FMath::IsNearlyEqual(C2->G, -1.0f, 0.001f);
				if (const UMaterialExpressionConstant3Vector* C3 = Cast<UMaterialExpressionConstant3Vector>(C))
					return FMath::IsNearlyEqual(C3->Constant.R, -1.0f, 0.001f) && FMath::IsNearlyEqual(C3->Constant.G, -1.0f, 0.001f) && FMath::IsNearlyEqual(C3->Constant.B, -1.0f, 0.001f);
				return false;
			};
			if (Mul->A.Expression && !Mul->B.Expression && FMath::IsNearlyEqual(Mul->ConstB, -1.0f, 0.001f))
			{
				OutInner = Mul->A;
				return true;
			}
			if (Mul->A.Expression && Mul->B.Expression && IsNegOne(Mul->B.Expression))
			{
				OutInner = Mul->A;
				return true;
			}
			if (Mul->A.Expression && Mul->B.Expression && IsNegOne(Mul->A.Expression))
			{
				OutInner = Mul->B;
				return true;
			}
			return false;
		};

		auto IsPosOneConst = [](const UMaterialExpression* C) -> bool
		{
			if (const UMaterialExpressionConstant* C1 = Cast<UMaterialExpressionConstant>(C))
				return FMath::IsNearlyEqual(C1->R, 1.0f, 0.001f);
			if (const UMaterialExpressionConstant2Vector* C2 = Cast<UMaterialExpressionConstant2Vector>(C))
				return FMath::IsNearlyEqual(C2->R, 1.0f, 0.001f) && FMath::IsNearlyEqual(C2->G, 1.0f, 0.001f);
			if (const UMaterialExpressionConstant3Vector* C3 = Cast<UMaterialExpressionConstant3Vector>(C))
				return FMath::IsNearlyEqual(C3->Constant.R, 1.0f, 0.001f) && FMath::IsNearlyEqual(C3->Constant.G, 1.0f, 0.001f) && FMath::IsNearlyEqual(C3->Constant.B, 1.0f, 0.001f);
			return false;
		};

		for (UMaterialExpression* E : Snapshot)
		{
			UMaterialExpressionAdd* AddNode = Cast<UMaterialExpressionAdd>(E);
			if (!AddNode || !AddNode->A.Expression || !AddNode->B.Expression) continue;

			FExpressionInput NegInner;
			const FExpressionInput* PosIn = nullptr;
			if (ExtractNegatedOperand(AddNode->B.Expression, NegInner))
				PosIn = &AddNode->A;
			else if (ExtractNegatedOperand(AddNode->A.Expression, NegInner))
				PosIn = &AddNode->B;

			if (PosIn && PosIn->Expression)
			{
				if (IsPosOneConst(PosIn->Expression))
				{
					if (UMaterialExpressionOneMinus* OM = NewObject<UMaterialExpressionOneMinus>(Mat))
					{
						Mat->GetExpressionCollection().AddExpression(OM);
						CopyInput(NegInner, OM->Input);
						ReplaceAllUsesOf(AddNode, OM);
						++CollapsedCount;
					}
				}
				else
				{
					if (UMaterialExpressionSubtract* Sub = NewObject<UMaterialExpressionSubtract>(Mat))
					{
						Mat->GetExpressionCollection().AddExpression(Sub);
						CopyInput(*PosIn, Sub->A);
						CopyInput(NegInner, Sub->B);
						ReplaceAllUsesOf(AddNode, Sub);
						++CollapsedCount;
					}
				}
			}
		}

		// Refresh snapshot after OneMinus/Subtract cleanup
		Snapshot.Reset();
		for (UMaterialExpression* E : Mat->GetExpressions())
		{
			if (E) Snapshot.Add(E);
		}

		// Pass 0b: Collapse Normalize (Divide(V, Sqrt(Dot(V,V))) or Multiply(V, Power(Dot(V,V), -0.5))) -> UMaterialExpressionNormalize
		//          and Distance (Sqrt(Dot(Sub(A,B), Sub(A,B)))) -> UMaterialExpressionDistance
		//          and Clamp (Min(Max(X, MinV), MaxV)) -> UMaterialExpressionClamp
		for (UMaterialExpression* E : Snapshot)
		{
			if (!E) continue;
			if (UMaterialExpressionDivide* Div = Cast<UMaterialExpressionDivide>(E))
			{
				if (Div->A.Expression && Div->B.Expression)
				{
					if (UMaterialExpressionSquareRoot* Sqrt = Cast<UMaterialExpressionSquareRoot>(Div->B.Expression))
					{
						if (UMaterialExpressionDotProduct* Dot = Cast<UMaterialExpressionDotProduct>(Sqrt->Input.Expression))
						{
							if (Dot->A.Expression == Div->A.Expression && Dot->B.Expression == Div->A.Expression &&
								Dot->A.OutputIndex == Div->A.OutputIndex && Dot->B.OutputIndex == Div->A.OutputIndex)
							{
								if (UMaterialExpressionNormalize* Norm = NewObject<UMaterialExpressionNormalize>(Mat))
								{
									Mat->GetExpressionCollection().AddExpression(Norm);
									CopyInput(Div->A, Norm->VectorInput);
									ReplaceAllUsesOf(Div, Norm);
									++CollapsedCount;
									continue;
								}
							}
						}
					}
				}
			}
			if (UMaterialExpressionSquareRoot* Sqrt = Cast<UMaterialExpressionSquareRoot>(E))
			{
				if (UMaterialExpressionDotProduct* Dot = Cast<UMaterialExpressionDotProduct>(Sqrt->Input.Expression))
				{
					if (Dot->A.Expression && Dot->A.Expression == Dot->B.Expression && Dot->A.OutputIndex == Dot->B.OutputIndex)
					{
						if (UMaterialExpressionSubtract* Sub = Cast<UMaterialExpressionSubtract>(Dot->A.Expression))
						{
							if (Sub->A.Expression && Sub->B.Expression)
							{
								if (UMaterialExpressionDistance* Dist = NewObject<UMaterialExpressionDistance>(Mat))
								{
									Mat->GetExpressionCollection().AddExpression(Dist);
									CopyInput(Sub->A, Dist->A);
									CopyInput(Sub->B, Dist->B);
									ReplaceAllUsesOf(Sqrt, Dist);
									++CollapsedCount;
									continue;
								}
							}
						}
					}
				}
			}
			if (UMaterialExpressionMin* MinN = Cast<UMaterialExpressionMin>(E))
			{
				if (MinN->A.Expression && MinN->B.Expression)
				{
					UMaterialExpressionMax* MaxN = Cast<UMaterialExpressionMax>(MinN->A.Expression);
					const FExpressionInput* MaxBound = &MinN->B;
					if (!MaxN)
					{
						MaxN = Cast<UMaterialExpressionMax>(MinN->B.Expression);
						MaxBound = &MinN->A;
					}
					if (MaxN && MaxN->A.Expression && MaxN->B.Expression && MaxBound->Expression)
					{
						const bool bBIsMinBound = Cast<UMaterialExpressionConstant>(MaxN->B.Expression) != nullptr ||
						                          Cast<UMaterialExpressionScalarParameter>(MaxN->B.Expression) != nullptr;
						const FExpressionInput& InX = bBIsMinBound ? MaxN->A : MaxN->B;
						const FExpressionInput& MinBound = bBIsMinBound ? MaxN->B : MaxN->A;
						if (UMaterialExpressionClamp* Clamp = NewObject<UMaterialExpressionClamp>(Mat))
						{
							Mat->GetExpressionCollection().AddExpression(Clamp);
							CopyInput(InX, Clamp->Input);
							CopyInput(MinBound, Clamp->Min);
							CopyInput(*MaxBound, Clamp->Max);
							ReplaceAllUsesOf(MinN, Clamp);
							++CollapsedCount;
							continue;
						}
					}
				}
			}
		}

		// Refresh snapshot before Lerp collapse
		Snapshot.Reset();
		for (UMaterialExpression* E : Mat->GetExpressions())
		{
			if (E) Snapshot.Add(E);
		}

		// Pass 0: Collapse DXBC's expanded lerp `Add(A, Mul(Sub(B, A), Alpha))` into native UMaterialExpressionLinearInterpolate
		//         so graphs are cleaner AND downstream Engine MF recognizers (FlattenNormal, CheapContrast) match!
		for (UMaterialExpression* E : Snapshot)
		{
			UMaterialExpressionAdd* AddNode = Cast<UMaterialExpressionAdd>(E);
			if (!AddNode || !AddNode->A.Expression || !AddNode->B.Expression) continue;
			UMaterialExpressionMultiply* Mul = Cast<UMaterialExpressionMultiply>(AddNode->B.Expression);
			const FExpressionInput* BaseIn = &AddNode->A;
			if (!Mul)
			{
				Mul = Cast<UMaterialExpressionMultiply>(AddNode->A.Expression);
				BaseIn = &AddNode->B;
			}
			if (!Mul || !Mul->A.Expression || !Mul->B.Expression) continue;
			UMaterialExpressionSubtract* Sub = Cast<UMaterialExpressionSubtract>(Mul->A.Expression);
			const FExpressionInput* AlphaIn = &Mul->B;
			if (!Sub)
			{
				Sub = Cast<UMaterialExpressionSubtract>(Mul->B.Expression);
				AlphaIn = &Mul->A;
			}
			if (!Sub || !Sub->A.Expression || !Sub->B.Expression) continue;
			if (Sub->B.Expression == BaseIn->Expression && Sub->B.OutputIndex == BaseIn->OutputIndex)
			{
				if (UMaterialExpressionLinearInterpolate* Lerp = NewObject<UMaterialExpressionLinearInterpolate>(Mat))
				{
					Mat->GetExpressionCollection().AddExpression(Lerp);
					CopyInput(*BaseIn, Lerp->A);
					CopyInput(Sub->A, Lerp->B);
					CopyInput(*AlphaIn, Lerp->Alpha);
					ReplaceAllUsesOf(AddNode, Lerp);
					++CollapsedCount;
				}
			}
		}

		// Refresh snapshot after Lerp collapse
		Snapshot.Reset();
		for (UMaterialExpression* E : Mat->GetExpressions())
		{
			if (E) Snapshot.Add(E);
		}

		UMaterialFunction* FlattenNormalMF = nullptr;
		UMaterialFunction* CheapContrastMF = nullptr;

		for (UMaterialExpression* E : Snapshot)
		{
			if (!E) continue;

			// 1. Panner: Add(UV, Multiply(Time, Speed)) OR Add(UV, Frac(Multiply(Time, Speed))) -> UMaterialExpressionPanner
			if (UMaterialExpressionAdd* AddNode = Cast<UMaterialExpressionAdd>(E))
			{
				if (AddNode->A.Expression && AddNode->B.Expression)
				{
					// Unwrap optional Frac / ComponentMask around Time * Speed
					auto ExtractTimeMul = [](UMaterialExpression* Cand) -> UMaterialExpressionMultiply*
					{
						if (UMaterialExpressionComponentMask* M = Cast<UMaterialExpressionComponentMask>(Cand))
							Cand = M->Input.Expression;
						if (UMaterialExpressionFrac* F = Cast<UMaterialExpressionFrac>(Cand))
							Cand = F->Input.Expression;
						return Cast<UMaterialExpressionMultiply>(Cand);
					};
					const FExpressionInput* CoordIn = &AddNode->A;
					UMaterialExpressionMultiply* Mul = ExtractTimeMul(AddNode->B.Expression);
					if (!Mul)
					{
						CoordIn = &AddNode->B;
						Mul = ExtractTimeMul(AddNode->A.Expression);
					}
					UMaterialExpressionTextureCoordinate* TC = UnwrapMaskToTexCoord(CoordIn->Expression);
					// Also allow WorldPosition-based / scaled UV panners (e.g. M_OceanTop) when Frac(Time*Speed) is present
					const bool bHasFrac = Cast<UMaterialExpressionFrac>(CoordIn == &AddNode->A ? AddNode->B.Expression : AddNode->A.Expression) != nullptr ||
					                      (Cast<UMaterialExpressionComponentMask>(CoordIn == &AddNode->A ? AddNode->B.Expression : AddNode->A.Expression) != nullptr &&
					                       Cast<UMaterialExpressionFrac>(Cast<UMaterialExpressionComponentMask>(CoordIn == &AddNode->A ? AddNode->B.Expression : AddNode->A.Expression)->Input.Expression) != nullptr);
					if ((TC || bHasFrac) && Mul && Mul->A.Expression && Mul->B.Expression)
					{
						UMaterialExpressionTime* TimeNode = Cast<UMaterialExpressionTime>(Mul->A.Expression);
						const FExpressionInput* SpeedIn = &Mul->B;
						if (!TimeNode)
						{
							TimeNode = Cast<UMaterialExpressionTime>(Mul->B.Expression);
							SpeedIn = &Mul->A;
						}
						if (TimeNode && SpeedIn->Expression)
						{
							const bool bIs2DSpeed = Cast<UMaterialExpressionConstant2Vector>(SpeedIn->Expression) != nullptr ||
							                        Cast<UMaterialExpressionConstant4Vector>(SpeedIn->Expression) != nullptr;
							if (!TC && !bIs2DSpeed) continue;
							if (UMaterialExpressionPanner* Panner = NewObject<UMaterialExpressionPanner>(Mat))
							{
								Mat->GetExpressionCollection().AddExpression(Panner);
								if (TC) Panner->Coordinate.Connect(0, TC);
								else CopyInput(*CoordIn, Panner->Coordinate);
								Panner->Time.Connect(0, TimeNode);
								if (const UMaterialExpressionConstant2Vector* C2 = Cast<UMaterialExpressionConstant2Vector>(SpeedIn->Expression))
								{
									Panner->SpeedX = C2->R;
									Panner->SpeedY = C2->G;
								}
								else if (const UMaterialExpressionConstant4Vector* C4 = Cast<UMaterialExpressionConstant4Vector>(SpeedIn->Expression))
								{
									const UMaterialExpressionComponentMask* OuterMask = Cast<UMaterialExpressionComponentMask>(
										CoordIn == &AddNode->A ? AddNode->B.Expression : AddNode->A.Expression);
									if (OuterMask && OuterMask->B && OuterMask->A && !OuterMask->R && !OuterMask->G)
									{
										Panner->SpeedX = C4->Constant.B;
										Panner->SpeedY = C4->Constant.A;
									}
									else
									{
										Panner->SpeedX = C4->Constant.R;
										Panner->SpeedY = C4->Constant.G;
									}
								}
								else
								{
									CopyInput(*SpeedIn, Panner->Speed);
								}
								ReplaceAllUsesOf(AddNode, Panner);
								++CollapsedCount;
								continue;
							}
						}
					}
				}
			}

			// 2. Desaturation: DotProduct(Color, (0.3, 0.59, 0.11)) or (0.2126, 0.7152, 0.0722) -> UMaterialExpressionDesaturation
			if (UMaterialExpressionDotProduct* DotNode = Cast<UMaterialExpressionDotProduct>(E))
			{
				if (DotNode->A.Expression && DotNode->B.Expression)
				{
					const bool bBIsLuma = IsConst3Near(DotNode->B.Expression, 0.30f, 0.59f, 0.11f, 0.03f) ||
					                      IsConst3Near(DotNode->B.Expression, 0.2126f, 0.7152f, 0.0722f, 0.02f);
					const bool bAIsLuma = !bBIsLuma && (IsConst3Near(DotNode->A.Expression, 0.30f, 0.59f, 0.11f, 0.03f) ||
					                                    IsConst3Near(DotNode->A.Expression, 0.2126f, 0.7152f, 0.0722f, 0.02f));
					if (bBIsLuma || bAIsLuma)
					{
						UMaterialExpression* LumaExpr = bBIsLuma ? DotNode->B.Expression : DotNode->A.Expression;
						FLinearColor LumaVec(0.30f, 0.59f, 0.11f, 0.0f);
						if (const UMaterialExpressionConstant3Vector* LC3 = Cast<UMaterialExpressionConstant3Vector>(LumaExpr))
						{
							LumaVec = FLinearColor(LC3->Constant.R, LC3->Constant.G, LC3->Constant.B, 0.0f);
						}
						else if (const UMaterialExpressionConstant4Vector* LC4 = Cast<UMaterialExpressionConstant4Vector>(LumaExpr))
						{
							LumaVec = FLinearColor(LC4->Constant.R, LC4->Constant.G, LC4->Constant.B, 0.0f);
						}
						if (UMaterialExpressionDesaturation* Desat = NewObject<UMaterialExpressionDesaturation>(Mat))
						{
							Desat->LuminanceFactors = LumaVec;
							Mat->GetExpressionCollection().AddExpression(Desat);
							CopyInput(bBIsLuma ? DotNode->A : DotNode->B, Desat->Input);
							UMaterialExpressionConstant* One = NewObject<UMaterialExpressionConstant>(Mat);
							One->R = 1.0f;
							Mat->GetExpressionCollection().AddExpression(One);
							Desat->Fraction.Connect(0, One);
							ReplaceAllUsesOf(DotNode, Desat);
							++CollapsedCount;
							continue;
						}
					}
				}
			}

			// 3. Fresnel: Power(OneMinus(Saturate|Max(Dot(N, V), 0)), Exp) -> UMaterialExpressionFresnel
			if (UMaterialExpressionPower* PowNode = Cast<UMaterialExpressionPower>(E))
			{
				UMaterialExpression* Base = PowNode->Base.Expression;
				if (UMaterialExpressionSaturate* OuterSat = Cast<UMaterialExpressionSaturate>(Base))
					Base = OuterSat->Input.Expression;
				if (UMaterialExpressionAbs* OuterAbs = Cast<UMaterialExpressionAbs>(Base))
					Base = OuterAbs->Input.Expression;
				if (UMaterialExpressionOneMinus* OneMin = Cast<UMaterialExpressionOneMinus>(Base))
				{
					UMaterialExpression* Inner = OneMin->Input.Expression;
					if (UMaterialExpressionSaturate* InnerSat = Cast<UMaterialExpressionSaturate>(Inner))
						Inner = InnerSat->Input.Expression;
					else if (UMaterialExpressionMax* InnerMax = Cast<UMaterialExpressionMax>(Inner))
					{
						if (const UMaterialExpressionConstant* C = Cast<UMaterialExpressionConstant>(InnerMax->B.Expression); C && FMath::IsNearlyZero(C->R))
							Inner = InnerMax->A.Expression;
						else if (const UMaterialExpressionConstant* C2 = Cast<UMaterialExpressionConstant>(InnerMax->A.Expression); C2 && FMath::IsNearlyZero(C2->R))
							Inner = InnerMax->B.Expression;
					}
					if (UMaterialExpressionDotProduct* Dot = Cast<UMaterialExpressionDotProduct>(Inner))
					{
						const bool bHasCam = Cast<UMaterialExpressionCameraVectorWS>(Dot->A.Expression) || Cast<UMaterialExpressionCameraVectorWS>(Dot->B.Expression);
						const bool bHasNorm = Cast<UMaterialExpressionVertexNormalWS>(Dot->A.Expression) || Cast<UMaterialExpressionVertexNormalWS>(Dot->B.Expression) ||
						                      Cast<UMaterialExpressionPixelNormalWS>(Dot->A.Expression) || Cast<UMaterialExpressionPixelNormalWS>(Dot->B.Expression);
						if (bHasCam && bHasNorm)
						{
							if (UMaterialExpressionFresnel* Fresnel = NewObject<UMaterialExpressionFresnel>(Mat))
							{
								Mat->GetExpressionCollection().AddExpression(Fresnel);
								Fresnel->BaseReflectFraction = 0.0f;
								if (PowNode->Exponent.Expression)
									CopyInput(PowNode->Exponent, Fresnel->ExponentIn);
								else
									Fresnel->Exponent = PowNode->ConstExponent;
								ReplaceAllUsesOf(PowNode, Fresnel);
								++CollapsedCount;
								continue;
							}
						}
					}
				}
			}

			// 3b. Fold Fresnel BaseReflectFraction MAD: Add(Mul(Fresnel, 1 - F0), F0) -> Fresnel(BaseReflectFraction = F0)
			if (UMaterialExpressionAdd* AddN = Cast<UMaterialExpressionAdd>(E))
			{
				if (AddN->A.Expression && AddN->B.Expression)
				{
					UMaterialExpressionMultiply* MulN = Cast<UMaterialExpressionMultiply>(AddN->A.Expression);
					const UMaterialExpressionConstant* F0Const = Cast<UMaterialExpressionConstant>(AddN->B.Expression);
					if (!MulN || !F0Const)
					{
						MulN = Cast<UMaterialExpressionMultiply>(AddN->B.Expression);
						F0Const = Cast<UMaterialExpressionConstant>(AddN->A.Expression);
					}
					if (MulN && F0Const && F0Const->R > 0.001f && F0Const->R < 0.999f)
					{
						UMaterialExpressionFresnel* Fres = Cast<UMaterialExpressionFresnel>(MulN->A.Expression);
						const UMaterialExpressionConstant* ScaleConst = Cast<UMaterialExpressionConstant>(MulN->B.Expression);
						if (!Fres || !ScaleConst)
						{
							Fres = Cast<UMaterialExpressionFresnel>(MulN->B.Expression);
							ScaleConst = Cast<UMaterialExpressionConstant>(MulN->A.Expression);
						}
						if (Fres && ScaleConst && FMath::IsNearlyEqual(ScaleConst->R + F0Const->R, 1.0f, 0.01f))
						{
							Fres->BaseReflectFraction = F0Const->R;
							ReplaceAllUsesOf(AddN, Fres);
							++CollapsedCount;
							continue;
						}
					}
				}
			}

#if !defined(UEXPLORER_HEADLESS)
			// 4. FlattenNormal: Lerp(Normal, (0, 0, 1), Flatness) -> Engine MF FlattenNormal
			if (UMaterialExpressionLinearInterpolate* Lerp = Cast<UMaterialExpressionLinearInterpolate>(E))
			{
				if (Lerp->A.Expression && Lerp->B.Expression && IsConst3Near(Lerp->B.Expression, 0.0f, 0.0f, 1.0f, 0.01f))
				{
					if (!FlattenNormalMF)
					{
						FlattenNormalMF = LoadObject<UMaterialFunction>(nullptr,
							TEXT("/Engine/Functions/Engine_MaterialFunctions01/Texturing/FlattenNormal.FlattenNormal"));
					}
					if (FlattenNormalMF)
					{
						if (UMaterialExpressionMaterialFunctionCall* MFCall = NewObject<UMaterialExpressionMaterialFunctionCall>(Mat))
						{
							Mat->GetExpressionCollection().AddExpression(MFCall);
							if (MFCall->SetMaterialFunction(FlattenNormalMF))
							{
								for (FFunctionExpressionInput& Fi : MFCall->FunctionInputs)
								{
									const FString Pin = Fi.ExpressionInput ? Fi.ExpressionInput->InputName.ToString() : FString();
									if (Pin.Contains(TEXT("Normal"), ESearchCase::IgnoreCase))
										CopyInput(Lerp->A, Fi.Input);
									else if (Pin.Contains(TEXT("Flatness"), ESearchCase::IgnoreCase) && Lerp->Alpha.Expression)
										CopyInput(Lerp->Alpha, Fi.Input);
								}
								ReplaceAllUsesOf(Lerp, MFCall);
								++CollapsedCount;
								continue;
							}
						}
					}
				}
			}

			// 5. CheapContrast: Saturate(Lerp(-C, 1+C, In)) OR DXBC MAD form Saturate(Add(Mul(In, 1+2*C), -C)) -> Engine MF CheapContrast
			if (UMaterialExpressionSaturate* Sat = Cast<UMaterialExpressionSaturate>(E))
			{
				FExpressionInput InPin;
				float ContrastVal = 0.0f;
				bool bMatchedCheapContrast = false;

				if (UMaterialExpressionLinearInterpolate* Lerp = Cast<UMaterialExpressionLinearInterpolate>(Sat->Input.Expression))
				{
					if (Lerp->Alpha.Expression && !Lerp->A.Expression && !Lerp->B.Expression &&
					    Lerp->ConstA < -0.001f && FMath::Abs(Lerp->ConstB - (1.0f - Lerp->ConstA)) <= 0.02f)
					{
						InPin = Lerp->Alpha;
						ContrastVal = -Lerp->ConstA;
						bMatchedCheapContrast = true;
					}
				}
				else if (UMaterialExpressionAdd* AddN = Cast<UMaterialExpressionAdd>(Sat->Input.Expression))
				{
					float Bias = 0.0f;
					UMaterialExpressionMultiply* MulN = nullptr;
					if (AddN->A.Expression && !AddN->B.Expression && AddN->ConstB < -0.001f)
					{
						Bias = AddN->ConstB;
						MulN = Cast<UMaterialExpressionMultiply>(AddN->A.Expression);
					}
					else if (AddN->A.Expression && AddN->B.Expression && GetConstScalar(AddN->B.Expression, Bias) && Bias < -0.001f)
					{
						MulN = Cast<UMaterialExpressionMultiply>(AddN->A.Expression);
					}
					if (MulN && MulN->A.Expression)
					{
						float Scale = 0.0f;
						const bool bHasScale = (!MulN->B.Expression ? (Scale = MulN->ConstB, true) : GetConstScalar(MulN->B.Expression, Scale));
						const float ExpectedScale = 1.0f - 2.0f * Bias; // since Bias = -C, 1 + 2C = 1 - 2*Bias
						if (bHasScale && FMath::Abs(Scale - ExpectedScale) <= 0.03f)
						{
							InPin = MulN->A;
							ContrastVal = -Bias;
							bMatchedCheapContrast = true;
						}
					}
				}

				if (bMatchedCheapContrast && InPin.Expression)
				{
					if (!CheapContrastMF)
					{
						CheapContrastMF = LoadObject<UMaterialFunction>(nullptr,
							TEXT("/Engine/Functions/Engine_MaterialFunctions01/ImageAdjustment/CheapContrast.CheapContrast"));
					}
					if (CheapContrastMF)
					{
						if (UMaterialExpressionMaterialFunctionCall* MFCall = NewObject<UMaterialExpressionMaterialFunctionCall>(Mat))
						{
							Mat->GetExpressionCollection().AddExpression(MFCall);
							if (MFCall->SetMaterialFunction(CheapContrastMF))
							{
								UMaterialExpressionConstant* CVal = NewObject<UMaterialExpressionConstant>(Mat);
								CVal->R = ContrastVal;
								Mat->GetExpressionCollection().AddExpression(CVal);
								for (FFunctionExpressionInput& Fi : MFCall->FunctionInputs)
								{
									const FString Pin = Fi.ExpressionInput ? Fi.ExpressionInput->InputName.ToString() : FString();
									if (Pin.Equals(TEXT("In"), ESearchCase::IgnoreCase))
										CopyInput(InPin, Fi.Input);
									else if (Pin.Contains(TEXT("Contrast"), ESearchCase::IgnoreCase))
										Fi.Input.Connect(0, CVal);
								}
								ReplaceAllUsesOf(Sat, MFCall);
								++CollapsedCount;
								continue;
							}
						}
					}
				}
			}
#endif
		}

		return CollapsedCount;
	}

	/** Rule 4: Input Data Nodes (red nodes like AWP, CameraPosition, VertexNormal, TexCoord, Time, etc.)
	 *  always get a Named Reroute even if they only have one wire. */
	static bool IsInputDataNode(const UMaterialExpression* E)
	{
		if (!E) return false;
		return Cast<UMaterialExpressionWorldPosition>(E) != nullptr ||
		       Cast<UMaterialExpressionCameraPositionWS>(E) != nullptr ||
		       Cast<UMaterialExpressionCameraVectorWS>(E) != nullptr ||
		       Cast<UMaterialExpressionVertexNormalWS>(E) != nullptr ||
		       Cast<UMaterialExpressionVertexTangentWS>(E) != nullptr ||
		       Cast<UMaterialExpressionPixelNormalWS>(E) != nullptr ||
		       Cast<UMaterialExpressionTextureCoordinate>(E) != nullptr ||
		       Cast<UMaterialExpressionTime>(E) != nullptr ||
		       Cast<UMaterialExpressionObjectPositionWS>(E) != nullptr ||
		       Cast<UMaterialExpressionActorPositionWS>(E) != nullptr ||
		       Cast<UMaterialExpressionScreenPosition>(E) != nullptr ||
	       Cast<UMaterialExpressionParticleMacroUV>(E) != nullptr ||
		       Cast<UMaterialExpressionVertexColor>(E) != nullptr ||
		       Cast<UMaterialExpressionParticleColor>(E) != nullptr ||
		       Cast<UMaterialExpressionDynamicParameter>(E) != nullptr ||
		       Cast<UMaterialExpressionTwoSidedSign>(E) != nullptr;
	}

	static FString MakeFriendlyRerouteBaseName(UMaterialExpression* E, int32 OutputIdx)
	{
		if (!E) return TEXT("Node");
		FString Base;
		if (const UMaterialExpressionTextureCoordinate* TC = Cast<UMaterialExpressionTextureCoordinate>(E))
			Base = FString::Printf(TEXT("TexCoord_%d"), TC->CoordinateIndex);
		else if (Cast<UMaterialExpressionWorldPosition>(E))      Base = TEXT("AbsoluteWorldPosition");
		else if (Cast<UMaterialExpressionCameraPositionWS>(E))   Base = TEXT("CameraPosition");
		else if (Cast<UMaterialExpressionCameraVectorWS>(E))     Base = TEXT("CameraVector");
		else if (Cast<UMaterialExpressionVertexNormalWS>(E))     Base = TEXT("VertexNormalWS");
		else if (Cast<UMaterialExpressionVertexTangentWS>(E))    Base = TEXT("VertexTangentWS");
		else if (Cast<UMaterialExpressionPixelNormalWS>(E))      Base = TEXT("PixelNormalWS");
		else if (Cast<UMaterialExpressionTime>(E))               Base = TEXT("Time");
		else if (Cast<UMaterialExpressionObjectPositionWS>(E))   Base = TEXT("ObjectPosition");
		else if (Cast<UMaterialExpressionActorPositionWS>(E))    Base = TEXT("ActorPosition");
		else if (Cast<UMaterialExpressionScreenPosition>(E))     Base = TEXT("ScreenPosition");
	else if (Cast<UMaterialExpressionParticleMacroUV>(E))  Base = TEXT("ParticleMacroUV");
		else if (Cast<UMaterialExpressionVertexColor>(E))        Base = TEXT("VertexColor");
		else if (Cast<UMaterialExpressionParticleColor>(E))      Base = TEXT("ParticleColor");
		else if (const UMaterialExpressionDynamicParameter* DP = Cast<UMaterialExpressionDynamicParameter>(E))
			Base = FString::Printf(TEXT("DynamicParam_%d"), DP->ParameterIndex);
		else if (Cast<UMaterialExpressionTwoSidedSign>(E))       Base = TEXT("TwoSidedSign");
		else if (const UMaterialExpressionTextureSampleParameter2D* TP = Cast<UMaterialExpressionTextureSampleParameter2D>(E))
			Base = TP->ParameterName.IsNone() ? TEXT("Texture") : TP->ParameterName.ToString();
		else if (const UMaterialExpressionScalarParameter* SP = Cast<UMaterialExpressionScalarParameter>(E))
			Base = SP->ParameterName.IsNone() ? TEXT("Scalar") : SP->ParameterName.ToString();
		else if (const UMaterialExpressionVectorParameter* VP = Cast<UMaterialExpressionVectorParameter>(E))
			Base = VP->ParameterName.IsNone() ? TEXT("Vector") : VP->ParameterName.ToString();
		else if (const UMaterialExpressionMaterialFunctionCall* MF = Cast<UMaterialExpressionMaterialFunctionCall>(E))
			Base = MF->MaterialFunction ? MF->MaterialFunction->GetName() : TEXT("Function");
		else
		{
			Base = E->GetClass()->GetName();
			Base.RemoveFromStart(TEXT("MaterialExpression"));
		}

		if (OutputIdx > 0)
		{
			const TArray<FExpressionOutput>& Outs = E->GetOutputs();
			if (Outs.IsValidIndex(OutputIdx) && !Outs[OutputIdx].OutputName.IsNone())
				Base += TEXT("_") + Outs[OutputIdx].OutputName.ToString();
			else
				Base += FString::Printf(TEXT("_Out%d"), OutputIdx);
		}
		return Base;
	}

	static int32 InferInputChannels(const FExpressionInput& In, int32 Depth = 0)
	{
		if (!In.Expression || Depth > 24) return 1;
		if (In.Mask)
		{
			const int32 MC = static_cast<int32>(In.MaskR + In.MaskG + In.MaskB + In.MaskA);
			if (MC > 0) return MC;
		}
		const UMaterialExpression* E = In.Expression;

		// Multi-output expressions (RGB=0, R=1, G=2, B=3, A=4, RGBA=5)
		if (Cast<UMaterialExpressionVectorParameter>(E) ||
		    Cast<UMaterialExpressionTextureBase>(E) ||
		    Cast<UMaterialExpressionVertexColor>(E) ||
		    Cast<UMaterialExpressionParticleColor>(E) ||
		    Cast<UMaterialExpressionSceneColor>(E))
		{
			if (In.OutputIndex >= 1 && In.OutputIndex <= 4) return 1;
			if (In.OutputIndex == 5) return 4;
			return 3;
		}
		if (Cast<UMaterialExpressionDynamicParameter>(E))
		{
			return (In.OutputIndex <= 3) ? 1 : 4;
		}
		if (Cast<UMaterialExpressionRuntimeVirtualTextureSample>(E))
		{
			if (In.OutputIndex == 0 || In.OutputIndex == 3) return 3;
			if (In.OutputIndex == 7) return 4;
			return 1;
		}

		// Fixed-width sources
		if (Cast<UMaterialExpressionConstant>(E) || Cast<UMaterialExpressionScalarParameter>(E) ||
		    Cast<UMaterialExpressionTime>(E) || Cast<UMaterialExpressionPixelDepth>(E) ||
		    Cast<UMaterialExpressionDepthFade>(E) || Cast<UMaterialExpressionDotProduct>(E) ||
		    Cast<UMaterialExpressionFresnel>(E) || Cast<UMaterialExpressionDistance>(E) ||
		    Cast<UMaterialExpressionObjectRadius>(E) || Cast<UMaterialExpressionTwoSidedSign>(E) ||
		    Cast<UMaterialExpressionParticleRandom>(E) || Cast<UMaterialExpressionParticleRadius>(E) ||
		    Cast<UMaterialExpressionParticleRelativeTime>(E) || Cast<UMaterialExpressionParticleSpeed>(E) ||
		    Cast<UMaterialExpressionShadingModel>(E) || Cast<UMaterialExpressionPerInstanceRandom>(E))
			return 1;
		if (Cast<UMaterialExpressionConstant2Vector>(E) || Cast<UMaterialExpressionTextureCoordinate>(E) ||
		    Cast<UMaterialExpressionPanner>(E) || Cast<UMaterialExpressionScreenPosition>(E) ||
		    Cast<UMaterialExpressionParticleMacroUV>(E) || Cast<UMaterialExpressionParticleSize>(E) ||
		    Cast<UMaterialExpressionViewProperty>(E))
			return 2;
		if (Cast<UMaterialExpressionConstant3Vector>(E) || Cast<UMaterialExpressionWorldPosition>(E) ||
		    Cast<UMaterialExpressionObjectPositionWS>(E) || Cast<UMaterialExpressionActorPositionWS>(E) ||
		    Cast<UMaterialExpressionCameraPositionWS>(E) || Cast<UMaterialExpressionCameraVectorWS>(E) ||
		    Cast<UMaterialExpressionVertexNormalWS>(E) || Cast<UMaterialExpressionPixelNormalWS>(E) ||
		    Cast<UMaterialExpressionVertexTangentWS>(E) || Cast<UMaterialExpressionParticlePositionWS>(E) ||
		    Cast<UMaterialExpressionParticleDirection>(E) || Cast<UMaterialExpressionCrossProduct>(E) ||
		    Cast<UMaterialExpressionTransform>(E) || Cast<UMaterialExpressionDesaturation>(E) ||
		    Cast<UMaterialExpressionPreSkinnedPosition>(E) || Cast<UMaterialExpressionPreSkinnedNormal>(E) ||
		    Cast<UMaterialExpressionPreSkinnedLocalBounds>(E) || Cast<UMaterialExpressionObjectOrientation>(E) ||
		    Cast<UMaterialExpressionSkyAtmosphereLightDirection>(E) ||
		    Cast<UMaterialExpressionSkyAtmosphereLightIlluminanceOnGround>(E) ||
		    Cast<UMaterialExpressionSkyAtmosphereLightDiskLuminance>(E) ||
		    Cast<UMaterialExpressionSkyAtmosphereViewLuminance>(E))
			return 3;
		if (const UMaterialExpressionCustom* Cust = Cast<UMaterialExpressionCustom>(E))
		{
			if (Cust->OutputType == CMOT_Float2) return 2;
			if (Cust->OutputType == CMOT_Float3) return 3;
			if (Cust->OutputType == CMOT_Float4) return 4;
			return 1;
		}
		if (Cast<UMaterialExpressionConstant4Vector>(E))
			return 4;
		if (const UMaterialExpressionCollectionParameter* CP = Cast<UMaterialExpressionCollectionParameter>(E))
			return IsScalarCollectionParam(CP) ? 1 : 4;
		if (Cast<UMaterialExpressionSceneTexture>(E))
			return (In.OutputIndex == 0) ? 4 : 2;

		if (const UMaterialExpressionComponentMask* Mask = Cast<UMaterialExpressionComponentMask>(E))
		{
			const int32 C = static_cast<int32>(Mask->R + Mask->G + Mask->B + Mask->A);
			return C > 0 ? C : 1;
		}
		if (const UMaterialExpressionAppendVector* App = Cast<UMaterialExpressionAppendVector>(E))
		{
			if (App->A.Expression && App->B.Expression)
				return InferInputChannels(App->A, Depth + 1) + InferInputChannels(App->B, Depth + 1);
		}
		if (const UMaterialExpressionAdd* N = Cast<UMaterialExpressionAdd>(E))
			return FMath::Max(InferInputChannels(N->A, Depth + 1), InferInputChannels(N->B, Depth + 1));
		if (const UMaterialExpressionSubtract* N = Cast<UMaterialExpressionSubtract>(E))
			return FMath::Max(InferInputChannels(N->A, Depth + 1), InferInputChannels(N->B, Depth + 1));
		if (const UMaterialExpressionMultiply* N = Cast<UMaterialExpressionMultiply>(E))
			return FMath::Max(InferInputChannels(N->A, Depth + 1), InferInputChannels(N->B, Depth + 1));
		if (const UMaterialExpressionDivide* N = Cast<UMaterialExpressionDivide>(E))
			return FMath::Max(InferInputChannels(N->A, Depth + 1), InferInputChannels(N->B, Depth + 1));
		if (const UMaterialExpressionMin* N = Cast<UMaterialExpressionMin>(E))
			return FMath::Max(InferInputChannels(N->A, Depth + 1), InferInputChannels(N->B, Depth + 1));
		if (const UMaterialExpressionMax* N = Cast<UMaterialExpressionMax>(E))
			return FMath::Max(InferInputChannels(N->A, Depth + 1), InferInputChannels(N->B, Depth + 1));
		if (const UMaterialExpressionLinearInterpolate* N = Cast<UMaterialExpressionLinearInterpolate>(E))
			return FMath::Max(InferInputChannels(N->A, Depth + 1), InferInputChannels(N->B, Depth + 1));
		if (const UMaterialExpressionIf* N = Cast<UMaterialExpressionIf>(E))
			return FMath::Max(InferInputChannels(N->AGreaterThanB, Depth + 1), InferInputChannels(N->ALessThanB, Depth + 1));
		if (const UMaterialExpressionDDX* N = Cast<UMaterialExpressionDDX>(E))
			return InferInputChannels(N->Value, Depth + 1);
		if (const UMaterialExpressionDDY* N = Cast<UMaterialExpressionDDY>(E))
			return InferInputChannels(N->Value, Depth + 1);
		if (const UMaterialExpressionNormalize* N = Cast<UMaterialExpressionNormalize>(E))
			return InferInputChannels(N->VectorInput, Depth + 1);
		if (const UMaterialExpressionPower* N = Cast<UMaterialExpressionPower>(E))
			return FMath::Max(InferInputChannels(N->Base, Depth + 1), InferInputChannels(N->Exponent, Depth + 1));
		if (const UMaterialExpressionClamp* N = Cast<UMaterialExpressionClamp>(E))
			return InferInputChannels(N->Input, Depth + 1);
		if (const UMaterialExpressionOneMinus* N = Cast<UMaterialExpressionOneMinus>(E))
			return InferInputChannels(N->Input, Depth + 1);
		if (const UMaterialExpressionSaturate* N = Cast<UMaterialExpressionSaturate>(E))
			return InferInputChannels(N->Input, Depth + 1);
		if (const UMaterialExpressionAbs* N = Cast<UMaterialExpressionAbs>(E))
			return InferInputChannels(N->Input, Depth + 1);
		if (const UMaterialExpressionFloor* N = Cast<UMaterialExpressionFloor>(E))
			return InferInputChannels(N->Input, Depth + 1);
		if (const UMaterialExpressionCeil* N = Cast<UMaterialExpressionCeil>(E))
			return InferInputChannels(N->Input, Depth + 1);
		if (const UMaterialExpressionRound* N = Cast<UMaterialExpressionRound>(E))
			return InferInputChannels(N->Input, Depth + 1);
		if (const UMaterialExpressionFrac* N = Cast<UMaterialExpressionFrac>(E))
			return InferInputChannels(N->Input, Depth + 1);
		if (const UMaterialExpressionSine* N = Cast<UMaterialExpressionSine>(E))
			return InferInputChannels(N->Input, Depth + 1);
		if (const UMaterialExpressionCosine* N = Cast<UMaterialExpressionCosine>(E))
			return InferInputChannels(N->Input, Depth + 1);
		if (const UMaterialExpressionSquareRoot* N = Cast<UMaterialExpressionSquareRoot>(E))
			return InferInputChannels(N->Input, Depth + 1);
		if (const UMaterialExpressionLogarithm2* N = Cast<UMaterialExpressionLogarithm2>(E))
			return InferInputChannels(N->X, Depth + 1);
		if (const UMaterialExpressionNamedRerouteDeclaration* N = Cast<UMaterialExpressionNamedRerouteDeclaration>(E))
			return InferInputChannels(N->Input, Depth + 1);
		if (const UMaterialExpressionNamedRerouteUsage* N = Cast<UMaterialExpressionNamedRerouteUsage>(E))
			return N->Declaration ? InferInputChannels(N->Declaration->Input, Depth + 1) : 1;

		return 1;
	}

	static int32 SanitizeBinaryChannelMismatches(UMaterial* Mat)
	{
		if (!Mat) return 0;
		int32 Fixes = 0;

		auto FixPair = [&](FExpressionInput& InA, FExpressionInput& InB)
		{
			if (!InA.Expression || !InB.Expression) return;
			const int32 ChA = InferInputChannels(InA);
			const int32 ChB = InferInputChannels(InB);
			if (ChA >= 2 && ChB >= 2 && ChA != ChB)
			{
				const int32 TargetCh = FMath::Min(ChA, ChB);
				FExpressionInput* Wider = (ChA > ChB) ? &InA : &InB;
				UMaterialExpressionComponentMask* Mask = NewObject<UMaterialExpressionComponentMask>(Mat);
				if (!Mask) return;
				Mat->GetExpressionCollection().AddExpression(Mask);
				Mask->R = 1;
				Mask->G = 1;
				Mask->B = (TargetCh >= 3) ? 1 : 0;
				Mask->A = 0;
				Mask->Input.Expression = Wider->Expression;
				Mask->Input.OutputIndex = Wider->OutputIndex;
				Mask->Input.Mask = Wider->Mask;
				Mask->Input.MaskR = Wider->MaskR;
				Mask->Input.MaskG = Wider->MaskG;
				Mask->Input.MaskB = Wider->MaskB;
				Mask->Input.MaskA = Wider->MaskA;
				Wider->Connect(0, Mask);
				Wider->Mask = 0;
				++Fixes;
			}
		};

		for (int32 Pass = 0; Pass < 4; ++Pass)
		{
			const int32 PrevFixes = Fixes;
			TArray<UMaterialExpression*> Snapshot;
			for (UMaterialExpression* E : Mat->GetExpressions())
			{
				if (E) Snapshot.Add(E);
			}
			for (UMaterialExpression* E : Snapshot)
			{
				if (UMaterialExpressionAdd* AddN = Cast<UMaterialExpressionAdd>(E)) FixPair(AddN->A, AddN->B);
				else if (UMaterialExpressionSubtract* SubN = Cast<UMaterialExpressionSubtract>(E)) FixPair(SubN->A, SubN->B);
				else if (UMaterialExpressionMultiply* MulN = Cast<UMaterialExpressionMultiply>(E)) FixPair(MulN->A, MulN->B);
				else if (UMaterialExpressionDivide* DivN = Cast<UMaterialExpressionDivide>(E)) FixPair(DivN->A, DivN->B);
				else if (UMaterialExpressionMin* MinN = Cast<UMaterialExpressionMin>(E)) FixPair(MinN->A, MinN->B);
				else if (UMaterialExpressionMax* MaxN = Cast<UMaterialExpressionMax>(E)) FixPair(MaxN->A, MaxN->B);
				else if (UMaterialExpressionLinearInterpolate* LerpN = Cast<UMaterialExpressionLinearInterpolate>(E)) FixPair(LerpN->A, LerpN->B);
				else if (UMaterialExpressionIf* IfN = Cast<UMaterialExpressionIf>(E))
				{
					FixPair(IfN->AGreaterThanB, IfN->ALessThanB);
					if (IfN->AEqualsB.Expression) FixPair(IfN->AGreaterThanB, IfN->AEqualsB);
				}
				else if (UMaterialExpressionComponentMask* MaskN = Cast<UMaterialExpressionComponentMask>(E))
				{
					if (MaskN->Input.Expression)
					{
						const int32 InCh = InferInputChannels(MaskN->Input);
						if (InCh >= 2)
						{
							bool bChanged = false;
							if (MaskN->A && InCh < 4) { MaskN->A = 0; bChanged = true; }
							if (MaskN->B && InCh < 3) { MaskN->B = 0; bChanged = true; }
							if (bChanged)
							{
								if (!MaskN->R && !MaskN->G && !MaskN->B && !MaskN->A) MaskN->R = 1;
								++Fixes;
							}
						}
					}
				}
				else if (UMaterialExpressionSceneTexture* StN = Cast<UMaterialExpressionSceneTexture>(E))
				{
					if (StN->Coordinates.Expression && InferInputChannels(StN->Coordinates) > 2)
					{
						UMaterialExpressionComponentMask* MaskUV = NewObject<UMaterialExpressionComponentMask>(Mat);
						if (MaskUV)
						{
							Mat->GetExpressionCollection().AddExpression(MaskUV);
							MaskUV->R = 1; MaskUV->G = 1; MaskUV->B = 0; MaskUV->A = 0;
							MaskUV->Input = StN->Coordinates;
							StN->Coordinates.Connect(0, MaskUV);
							StN->Coordinates.Mask = 0;
							++Fixes;
						}
					}
				}
				else if (UMaterialExpressionTextureSample* TexN = Cast<UMaterialExpressionTextureSample>(E))
				{
					if (TexN->Coordinates.Expression && InferInputChannels(TexN->Coordinates) > 2)
					{
						UMaterialExpressionComponentMask* MaskUV = NewObject<UMaterialExpressionComponentMask>(Mat);
						if (MaskUV)
						{
							Mat->GetExpressionCollection().AddExpression(MaskUV);
							MaskUV->R = 1; MaskUV->G = 1; MaskUV->B = 0; MaskUV->A = 0;
							MaskUV->Input = TexN->Coordinates;
							TexN->Coordinates.Connect(0, MaskUV);
							TexN->Coordinates.Mask = 0;
							++Fixes;
						}
					}
				}
				else if (UMaterialExpressionAppendVector* AppN = Cast<UMaterialExpressionAppendVector>(E))
				{
					if (AppN->A.Expression && AppN->B.Expression)
					{
						const int32 ChA = InferInputChannels(AppN->A);
						const int32 ChB = InferInputChannels(AppN->B);
						if (ChA + ChB > 4)
						{
							const int32 MaxB = FMath::Max(1, 4 - FMath::Min(ChA, 3));
							if (ChA >= 4)
							{
								UMaterialExpressionComponentMask* MaskA = NewObject<UMaterialExpressionComponentMask>(Mat);
								if (MaskA)
								{
									Mat->GetExpressionCollection().AddExpression(MaskA);
									MaskA->R = 1; MaskA->G = 1; MaskA->B = 1; MaskA->A = 0;
									MaskA->Input = AppN->A;
									AppN->A.Connect(0, MaskA);
									AppN->A.Mask = 0;
									++Fixes;
								}
							}
							if (ChB > MaxB)
							{
								UMaterialExpressionComponentMask* MaskB = NewObject<UMaterialExpressionComponentMask>(Mat);
								if (MaskB)
								{
									Mat->GetExpressionCollection().AddExpression(MaskB);
									MaskB->R = 1; MaskB->G = (MaxB >= 2) ? 1 : 0; MaskB->B = (MaxB >= 3) ? 1 : 0; MaskB->A = 0;
									MaskB->Input = AppN->B;
									AppN->B.Connect(0, MaskB);
									AppN->B.Mask = 0;
									++Fixes;
								}
							}
						}
					}
				}
			}
			if (Fixes == PrevFixes) break;
		}
		return Fixes;
	}

	static int32 PruneUnusedAndLayoutMaterial(UMaterial* Mat)
	{
		if (!Mat || !Mat->GetEditorOnlyData()) return 0;

		// 0. Collapse recognized raw math patterns into real UE Engine Material Functions first
		CollapseEngineMaterialFunctions(Mat);
		SanitizeBinaryChannelMismatches(Mat);

		TArray<FRootOutputSlot> RootSlots;
		CollectRootOutputSlots(Mat, RootSlots);
		if (RootSlots.Num() == 0) return 0;

		// 1. BFS backwards from connected material root outputs to find all reachable expressions
		//    and compute each node's OutputMask (which final material outputs it contributes to).
		TSet<UMaterialExpression*> Reachable;
		TMap<UMaterialExpression*, uint32> OutputMask;
		for (int32 SlotIdx = 0; SlotIdx < RootSlots.Num(); ++SlotIdx)
		{
			const uint32 Bit = (SlotIdx < 32) ? (1u << SlotIdx) : 0u;
			UMaterialExpression* Start = RootSlots[SlotIdx].Input->Expression;
			if (!Start) continue;

			TSet<UMaterialExpression*> VisitedForSlot;
			TArray<UMaterialExpression*> Q;
			Q.Add(Start);
			VisitedForSlot.Add(Start);
			for (int32 qi = 0; qi < Q.Num(); ++qi)
			{
				UMaterialExpression* Cur = Q[qi];
				Reachable.Add(Cur);
				OutputMask.FindOrAdd(Cur) |= Bit;
				for (FExpressionInputIterator It(Cur); It; ++It)
				{
					if (It.Input && It.Input->Expression && !VisitedForSlot.Contains(It.Input->Expression))
					{
						VisitedForSlot.Add(It.Input->Expression);
						Q.Add(It.Input->Expression);
					}
				}
			}
		}

		// Seed BFS from any CustomOutput expressions (e.g. UMaterialExpressionSingleLayerWaterMaterialOutput)
		for (UMaterialExpression* E : Mat->GetExpressions())
		{
			if (E && Cast<UMaterialExpressionSingleLayerWaterMaterialOutput>(E))
			{
				const uint32 CustomBit = (RootSlots.Num() < 31) ? (1u << RootSlots.Num()) : (1u << 30);
				TSet<UMaterialExpression*> VisitedCustom;
				TArray<UMaterialExpression*> Q;
				Q.Add(E);
				VisitedCustom.Add(E);
				for (int32 qi = 0; qi < Q.Num(); ++qi)
				{
					UMaterialExpression* Cur = Q[qi];
					Reachable.Add(Cur);
					OutputMask.FindOrAdd(Cur) |= CustomBit;
					for (FExpressionInputIterator It(Cur); It; ++It)
					{
						if (It.Input && It.Input->Expression && !VisitedCustom.Contains(It.Input->Expression))
						{
							VisitedCustom.Add(It.Input->Expression);
							Q.Add(It.Input->Expression);
						}
					}
				}
			}
		}

		// 2. Remove unreachable dead expressions
		TArray<UMaterialExpression*> DeadExprs;
		for (UMaterialExpression* E : Mat->GetExpressions())
		{
			if (E && !Reachable.Contains(E))
				DeadExprs.Add(E);
		}
		for (UMaterialExpression* Dead : DeadExprs)
		{
			Mat->GetExpressionCollection().RemoveExpression(Dead);
		}

		// Clear any prior generated comments before rebuilding clean groups/layers
		Mat->GetExpressionCollection().EditorComments.Empty();

		// 3. Output-only Named Reroutes:
		//    Create a Named Reroute Declaration + Usage ONLY for each connected final Material Root
		//    output pin (BaseColor, EmissiveColor, Opacity, Normal, WPO, etc.) — no reroute clutter
		//    on intermediate or ungrouped nodes.
		TSet<FString> UsedRerouteNames;
		auto MakeUniqueRerouteName = [&](const FString& Desired) -> FName
		{
			FString Candidate = Desired;
			int32 Suffix = 2;
			while (UsedRerouteNames.Contains(Candidate))
			{
				Candidate = FString::Printf(TEXT("%s_%d"), *Desired, Suffix++);
			}
			UsedRerouteNames.Add(Candidate);
			return FName(*Candidate);
		};

		TArray<UMaterialExpressionNamedRerouteDeclaration*> RootDecls;
		TArray<UMaterialExpressionNamedRerouteUsage*> RootUsages;
		RootDecls.SetNumZeroed(RootSlots.Num());
		RootUsages.SetNumZeroed(RootSlots.Num());

		for (int32 SlotIdx = 0; SlotIdx < RootSlots.Num(); ++SlotIdx)
		{
			FRootOutputSlot& Slot = RootSlots[SlotIdx];
			if (!Slot.Input || !Slot.Input->Expression) continue;
			const uint32 Bit = (SlotIdx < 32) ? (1u << SlotIdx) : 0u;

			UMaterialExpressionNamedRerouteDeclaration* Decl = NewObject<UMaterialExpressionNamedRerouteDeclaration>(Mat);
			UMaterialExpressionNamedRerouteUsage* Usage = NewObject<UMaterialExpressionNamedRerouteUsage>(Mat);
			if (!Decl || !Usage) continue;

			Mat->GetExpressionCollection().AddExpression(Decl);
			Mat->GetExpressionCollection().AddExpression(Usage);

			Decl->Name = MakeUniqueRerouteName(Slot.Name);
			Decl->VariableGuid = FGuid::NewGuid();
			Decl->NodeColor = Slot.Color;
			Decl->Input.Expression  = Slot.Input->Expression;
			Decl->Input.OutputIndex = Slot.Input->OutputIndex;
			Decl->Input.Mask        = Slot.Input->Mask;
			Decl->Input.MaskR       = Slot.Input->MaskR;
			Decl->Input.MaskG       = Slot.Input->MaskG;
			Decl->Input.MaskB       = Slot.Input->MaskB;
			Decl->Input.MaskA       = Slot.Input->MaskA;

			Usage->Declaration = Decl;
			Usage->DeclarationGuid = Decl->VariableGuid;

			Slot.Input->Expression = Usage;
			Slot.Input->OutputIndex = 0;
			Slot.Input->SetMask(0, 0, 0, 0, 0);

			OutputMask.Add(Decl, Bit);
			Reachable.Add(Decl);
			RootDecls[SlotIdx] = Decl;
			RootUsages[SlotIdx] = Usage;
		}

		// Build global consumer map for barycenter Y alignment across layers and common/shared nodes
		TMap<UMaterialExpression*, TArray<UMaterialExpression*>> AllConsumers;
		for (UMaterialExpression* E : Reachable)
		{
			if (!E) continue;
			for (FExpressionInputIterator It(E); It; ++It)
			{
				if (It.Input && It.Input->Expression && Reachable.Contains(It.Input->Expression))
				{
					AllConsumers.FindOrAdd(It.Input->Expression).AddUnique(E);
				}
			}
		}

		// 4. Layered Output Layout + Barycenter-Aligned Common/Shared Nodes:
		//    - RootUsages sit cleanly right beside the Material Root (X = -280).
		//    - Exclusive Output Layers (nodes feeding exactly 1 output) are stacked vertically in ONE
		//      full unified Comment box per output (no "(Part N)" splitting).
		//    - Common / Shared nodes (feeding >= 2 outputs or shared inputs) are arranged to the left
		//      based on the average Y of the nodes they connect to, with anti-overlap spacing.
		auto CountBits = [](uint32 M) -> int32
		{
			int32 C = 0;
			while (M) { C += (M & 1u); M >>= 1; }
			return C;
		};

		auto EstimateNodeSize = [](UMaterialExpression* E, int32& OutW, int32& OutH)
		{
			if (!E) { OutW = 220; OutH = 140; return; }
			int32 NumInputs = 0;
			for (FExpressionInputIterator It(E); It; ++It) { ++NumInputs; }
			const int32 NumOutputs = E->GetOutputs().Num();
			const int32 MaxPins = FMath::Max(NumInputs, NumOutputs);

			if (Cast<UMaterialExpressionTextureBase>(E))
			{
				OutW = 280; OutH = 310;
			}
			else if (Cast<UMaterialExpressionVectorParameter>(E))
			{
				OutW = 260; OutH = 260;
			}
			else if (Cast<UMaterialExpressionMaterialFunctionCall>(E))
			{
				OutW = 300; OutH = FMath::Max(200, 95 + MaxPins * 34);
			}
			else if (Cast<UMaterialExpressionIf>(E))
			{
				OutW = 260; OutH = 225;
			}
			else if (Cast<UMaterialExpressionLinearInterpolate>(E) || Cast<UMaterialExpressionPanner>(E) ||
			         Cast<UMaterialExpressionFresnel>(E) || Cast<UMaterialExpressionDesaturation>(E))
			{
				OutW = 250; OutH = 195;
			}
			else if (Cast<UMaterialExpressionNamedRerouteBase>(E))
			{
				OutW = 210; OutH = 95;
			}
			else
			{
				OutW = 220; OutH = FMath::Max(140, 80 + MaxPins * 28);
			}
		};

		auto EstimateHeight = [&](UMaterialExpression* E) -> int32
		{
			int32 W = 0, H = 0;
			EstimateNodeSize(E, W, H);
			return H + 25;
		};

		TMap<UMaterialExpression*, float> NodeY;

		auto GetDesiredConsumerY = [&](const UMaterialExpression* E, float FallbackY) -> float
		{
			if (const TArray<UMaterialExpression*>* Cons = AllConsumers.Find(E))
			{
				float Sum = 0.0f;
				int32 Cnt = 0;
				for (UMaterialExpression* C : *Cons)
				{
					if (const float* CY = NodeY.Find(C)) { Sum += *CY; ++Cnt; }
				}
				if (Cnt > 0) return Sum / static_cast<float>(Cnt);
			}
			return FallbackY;
		};

		auto LayoutGroup = [&](const TArray<UMaterialExpression*>& GroupNodes, int32 RightX, int32 StartY,
		                       const FString& CommentTitle, const FLinearColor& CommentColor, bool bAddComment,
		                       bool bUseBarycenterY, int32& OutMinX, int32& OutMaxY)
		{
			OutMinX = RightX;
			OutMaxY = StartY;
			if (GroupNodes.Num() == 0) return;

			TSet<UMaterialExpression*> GroupSet;
			for (UMaterialExpression* N : GroupNodes) GroupSet.Add(N);

			TMap<UMaterialExpression*, TArray<UMaterialExpression*>> LocalConsumers;
			TMap<UMaterialExpression*, int32> LocalDepth;
			for (UMaterialExpression* N : GroupNodes) LocalDepth.Add(N, 0);

			for (UMaterialExpression* N : GroupNodes)
			{
				for (FExpressionInputIterator It(N); It; ++It)
				{
					if (It.Input && It.Input->Expression && GroupSet.Contains(It.Input->Expression))
					{
						LocalConsumers.FindOrAdd(It.Input->Expression).AddUnique(N);
					}
				}
			}

			const int32 Iters = FMath::Min(GroupNodes.Num(), 64);
			for (int32 It = 0; It < Iters; ++It)
			{
				bool bChanged = false;
				for (const auto& P : LocalConsumers)
				{
					int32 Best = LocalDepth[P.Key];
					for (UMaterialExpression* C : P.Value)
					{
						if (LocalDepth[C] + 1 > Best) { Best = LocalDepth[C] + 1; bChanged = true; }
					}
					LocalDepth[P.Key] = Best;
				}
				if (!bChanged) break;
			}

			int32 MaxD = 0;
			TMap<int32, TArray<UMaterialExpression*>> Cols;
			for (const auto& P : LocalDepth)
			{
				MaxD = FMath::Max(MaxD, P.Value);
				Cols.FindOrAdd(P.Value).Add(P.Key);
			}

			constexpr int32 ColSpacing = 380;
			int32 MinX = RightX, MaxX = RightX + 260;
			int32 MinY = INT32_MAX, MaxY = INT32_MIN;

			for (int32 d = 0; d <= MaxD; ++d)
			{
				TArray<UMaterialExpression*>* Col = Cols.Find(d);
				if (!Col || Col->Num() == 0) continue;

				// Sort each column by the average Y of its already-placed consumers (barycenter ordering)
				Col->Sort([&](const UMaterialExpression& A, const UMaterialExpression& B)
				{
					return GetDesiredConsumerY(&A, static_cast<float>(StartY)) < GetDesiredConsumerY(&B, static_cast<float>(StartY));
				});

				const int32 ColX = RightX - d * ColSpacing;
				MinX = FMath::Min(MinX, ColX);

				if (bUseBarycenterY)
				{
					// Place each ungrouped node as close as possible to the Y of what it connects to,
					// pushing down only to prevent overlap.
					int32 PrevBottom = INT32_MIN;
					for (UMaterialExpression* N : *Col)
					{
						const int32 H = EstimateHeight(N);
						int32 TargetY = FMath::RoundToInt(GetDesiredConsumerY(N, static_cast<float>(StartY)));
						if (PrevBottom != INT32_MIN && TargetY < PrevBottom)
						{
							TargetY = PrevBottom;
						}
						N->MaterialExpressionEditorX = ColX;
						N->MaterialExpressionEditorY = TargetY;
						NodeY.Add(N, static_cast<float>(TargetY));
						MinY = FMath::Min(MinY, TargetY);
						MaxY = FMath::Max(MaxY, TargetY + H);
						PrevBottom = TargetY + H + 20;
					}
				}
				else
				{
					int32 CurY = StartY;
					for (UMaterialExpression* N : *Col)
					{
						const int32 H = EstimateHeight(N);
						N->MaterialExpressionEditorX = ColX;
						N->MaterialExpressionEditorY = CurY;
						NodeY.Add(N, static_cast<float>(CurY));
						MinY = FMath::Min(MinY, CurY);
						CurY += H;
						MaxY = FMath::Max(MaxY, CurY);
					}
				}
			}

			if (MinY == INT32_MAX) { MinY = StartY; MaxY = StartY; }
			OutMinX = MinX;
			OutMaxY = MaxY;
		};

		// Place RootUsages right beside the Material Root node
		TSet<UMaterialExpression*> Placed;
		{
			int32 RootY = -RootSlots.Num() * 55;
			for (int32 i = 0; i < RootUsages.Num(); ++i)
			{
				if (UMaterialExpressionNamedRerouteUsage* U = RootUsages[i])
				{
					U->MaterialExpressionEditorX = -300;
					U->MaterialExpressionEditorY = RootY;
					NodeY.Add(U, static_cast<float>(RootY));
					Placed.Add(U);
					RootY += 110;
				}
			}
		}

		// Partition remaining nodes into Common/Shared vs per-output Exclusive Layers
		TArray<UMaterialExpression*> CommonNodes;
		TArray<TArray<UMaterialExpression*>> LayerNodes;
		LayerNodes.SetNum(RootSlots.Num());

		for (UMaterialExpression* E : Reachable)
		{
			if (!E || Placed.Contains(E)) continue;
			const uint32 Mask = OutputMask.FindRef(E);
			const int32 Bits = CountBits(Mask);

			if (Bits != 1)
			{
				CommonNodes.Add(E);
			}
			else
			{
				bool bMatchedSlot = false;
				for (int32 SlotIdx = 0; SlotIdx < RootSlots.Num(); ++SlotIdx)
				{
					if (Mask & (1u << SlotIdx))
					{
						LayerNodes[SlotIdx].Add(E);
						bMatchedSlot = true;
						break;
					}
				}
				if (!bMatchedSlot)
				{
					CommonNodes.Add(E);
				}
			}
		}

		// Stack Exclusive Output Layers vertically (BaseColor on top, EmissiveColor below, Opacity, Normal, WPO, etc.)
		int32 LayerCursorY = -400;
		int32 GlobalMinX = -760;
		constexpr int32 LayerRightX = -760;
		constexpr int32 LayerGapY = 220;

		for (int32 SlotIdx = 0; SlotIdx < RootSlots.Num(); ++SlotIdx)
		{
			if (LayerNodes[SlotIdx].Num() == 0) continue;
			int32 LayerMinX = LayerRightX, LayerMaxY = LayerCursorY;
			LayoutGroup(LayerNodes[SlotIdx], LayerRightX, LayerCursorY,
			            RootSlots[SlotIdx].Name, RootSlots[SlotIdx].Color, /*bAddComment=*/false,
			            /*bUseBarycenterY=*/false, LayerMinX, LayerMaxY);
			GlobalMinX = FMath::Min(GlobalMinX, LayerMinX);
			LayerCursorY = LayerMaxY + LayerGapY;
		}

		// Place ungrouped Common/Shared nodes to the left, vertically aligned to the nodes they connect to
		if (CommonNodes.Num() > 0)
		{
			int32 CommonMinX = 0, CommonMaxY = 0;
			LayoutGroup(CommonNodes, GlobalMinX - 460, -400, FString(), FLinearColor::White, /*bAddComment=*/false,
			            /*bUseBarycenterY=*/true, CommonMinX, CommonMaxY);
		}

		// 5. Strict 2D AABB Non-Overlapping Enforcement Pass across ALL expressions in the material.
		//    Guarantees no two nodes can ever sit on top of each other regardless of node height/pin count.
		{
			TArray<UMaterialExpression*> AllLive;
			for (UMaterialExpression* E : Mat->GetExpressions())
			{
				if (E) AllLive.Add(E);
			}

			constexpr int32 PadX = 30;
			constexpr int32 PadY = 30;
			for (int32 Pass = 0; Pass < 8; ++Pass)
			{
				AllLive.Sort([](const UMaterialExpression& A, const UMaterialExpression& B)
				{
					if (A.MaterialExpressionEditorX != B.MaterialExpressionEditorX)
						return A.MaterialExpressionEditorX < B.MaterialExpressionEditorX;
					return A.MaterialExpressionEditorY < B.MaterialExpressionEditorY;
				});

				bool bAnyMoved = false;
				for (int32 i = 0; i < AllLive.Num(); ++i)
				{
					UMaterialExpression* A = AllLive[i];
					int32 AW = 0, AH = 0;
					EstimateNodeSize(A, AW, AH);
					const int32 AX1 = A->MaterialExpressionEditorX;
					const int32 AX2 = AX1 + AW + PadX;
					const int32 AY1 = A->MaterialExpressionEditorY;
					const int32 AY2 = AY1 + AH + PadY;

					for (int32 j = i + 1; j < AllLive.Num(); ++j)
					{
						UMaterialExpression* B = AllLive[j];
						if (B->MaterialExpressionEditorX >= AX2) break; // sorted by X, no further overlap possible
						int32 BW = 0, BH = 0;
						EstimateNodeSize(B, BW, BH);
						const int32 BX1 = B->MaterialExpressionEditorX;
						const int32 BX2 = BX1 + BW + PadX;
						const int32 BY1 = B->MaterialExpressionEditorY;
						const int32 BY2 = BY1 + BH + PadY;

						if (AX1 < BX2 && AX2 > BX1 && AY1 < BY2 && AY2 > BY1)
						{
							B->MaterialExpressionEditorY = AY2;
							bAnyMoved = true;
						}
					}
				}
				if (!bAnyMoved) break;
			}
		}

		// 6. Create one full unified Comment box per output layer using the final non-overlapping bounds
		for (int32 SlotIdx = 0; SlotIdx < RootSlots.Num(); ++SlotIdx)
		{
			if (LayerNodes[SlotIdx].Num() == 0) continue;
			int32 MinX = INT32_MAX, MaxX = INT32_MIN, MinY = INT32_MAX, MaxY = INT32_MIN;
			for (UMaterialExpression* N : LayerNodes[SlotIdx])
			{
				if (!N) continue;
				int32 NW = 0, NH = 0;
				EstimateNodeSize(N, NW, NH);
				MinX = FMath::Min(MinX, N->MaterialExpressionEditorX);
				MaxX = FMath::Max(MaxX, N->MaterialExpressionEditorX + NW);
				MinY = FMath::Min(MinY, N->MaterialExpressionEditorY);
				MaxY = FMath::Max(MaxY, N->MaterialExpressionEditorY + NH);
			}
			if (MinX <= MaxX && MinY <= MaxY)
			{
				if (UMaterialExpressionComment* Cmt = NewObject<UMaterialExpressionComment>(Mat))
				{
					Cmt->Text = RootSlots[SlotIdx].Name;
					Cmt->CommentColor = RootSlots[SlotIdx].Color;
					Cmt->MaterialExpressionEditorX = MinX - 45;
					Cmt->MaterialExpressionEditorY = MinY - 60;
					Cmt->SizeX = (MaxX - MinX) + 90;
					Cmt->SizeY = FMath::Max(160, (MaxY - MinY) + 90);
					Mat->GetExpressionCollection().AddComment(Cmt);
				}
			}
		}

		return DeadExprs.Num();
	}
}

bool FUExplorerShaderTranslator::TranslateMaterialShader(
	UMaterial* TargetMaterial,
	const FString& PixelShaderAsm,
	const TSharedPtr<FJsonObject>& MatObj,
	const TMap<FString, UTexture2D*>& ImportedTextures)
{
	if (!TargetMaterial || PixelShaderAsm.IsEmpty())
	{
		return false;
	}

	FDxbcTranslatorContext Ctx(TargetMaterial, MatObj, ImportedTextures);
	Ctx.ParseAndBuild(PixelShaderAsm);
	const bool bHasO0 = Ctx.RegValues.Contains(TEXT("o0")) || Ctx.RegValues.Contains(TEXT("o0.xyz"));

	bool bConnectedWpo = false;
	FString VertexShaderAsm;
	if (MatObj.IsValid() && MatObj->TryGetStringField(TEXT("VertexShaderAsm"), VertexShaderAsm) && !VertexShaderAsm.IsEmpty())
	{
		bConnectedWpo = Ctx.TranslateVertexWpo(VertexShaderAsm);
	}
	else
	{
		UE_LOG(LogUExplorerShaderTranslator, Log, TEXT("TranslateMaterialShader '%s': VertexShaderAsm empty (no VS translated)"), *TargetMaterial->GetName());
	}

	bool bConnectedRefraction = false;
	FString DistortionShaderAsm;
	if (MatObj.IsValid() && MatObj->TryGetStringField(TEXT("DistortionShaderAsm"), DistortionShaderAsm) && !DistortionShaderAsm.IsEmpty())
	{
		bConnectedRefraction = Ctx.TranslateDistortionRefraction(DistortionShaderAsm, MatObj);
	}

	const int32 PrunedCount = PruneUnusedAndLayoutMaterial(TargetMaterial);

	UE_LOG(LogUExplorerShaderTranslator, Log,
		TEXT("Translated DXBC Shaders for '%s' -> %d UE5 nodes (%d pruned, %d remaining; o0=%d, Opacity=%d, WPO=%d, Refraction=%d)"),
		*TargetMaterial->GetName(), Ctx.NodeCounter, PrunedCount, TargetMaterial->GetExpressions().Num(),
		bHasO0 ? 1 : 0,
		Ctx.CapturedOpacityPin.IsValid() ? 1 : 0,
		bConnectedWpo ? 1 : 0,
		bConnectedRefraction ? 1 : 0);

	return Ctx.NodeCounter > 0;
}

bool FUExplorerShaderTranslator::TranslateMaterialFunctionShader(
	UMaterialFunction* TargetFunction,
	const FString& SnippetDxbcAsm,
	const TSharedPtr<FJsonObject>& MfObj,
	const TMap<FString, UTexture2D*>& ImportedTextures)
{
#if !defined(UEXPLORER_HEADLESS)
	if (!TargetFunction) return false;

	TargetFunction->GetExpressionCollection().Empty();

	FString Confidence = TEXT("SingleCallerStub");
	TArray<FString> Callers;
	TArray<FString> SharedTextures;
	TArray<FString> SharedParams;
	if (MfObj.IsValid())
	{
		MfObj->TryGetStringField(TEXT("Confidence"), Confidence);
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (MfObj->TryGetArrayField(TEXT("Callers"), Arr) && Arr)
		{
			for (const auto& V : *Arr)
				if (V.IsValid() && V->Type == EJson::String)
					Callers.Add(FPaths::GetBaseFilename(V->AsString()));
		}
		if (MfObj->TryGetArrayField(TEXT("SharedTextures"), Arr) && Arr)
		{
			for (const auto& V : *Arr)
				if (V.IsValid() && V->Type == EJson::String)
					SharedTextures.Add(V->AsString());
		}
		if (MfObj->TryGetArrayField(TEXT("SharedScalarParams"), Arr) && Arr)
		{
			for (const auto& V : *Arr)
				if (V.IsValid() && V->Type == EJson::String)
					SharedParams.Add(V->AsString());
		}
		if (MfObj->TryGetArrayField(TEXT("SharedVectorParams"), Arr) && Arr)
		{
			for (const auto& V : *Arr)
				if (V.IsValid() && V->Type == EJson::String)
					SharedParams.Add(V->AsString());
		}
	}

	bool bTranslatedNodes = false;
	UMaterialExpression* OutputExpr = nullptr;
	int32 OutputIdx = 0;

	if (!SnippetDxbcAsm.IsEmpty())
	{
		UMaterial* TempMat = NewObject<UMaterial>(GetTransientPackage(), NAME_None, RF_Transient);
		if (TempMat)
		{
			TempMat->SetShadingModel(MSM_Unlit);
			TempMat->BlendMode = BLEND_Opaque;
			if (TranslateMaterialShader(TempMat, SnippetDxbcAsm, MfObj, ImportedTextures))
			{
				UMaterialEditorOnlyData* EdData = TempMat->GetEditorOnlyData();
				if (EdData && EdData->EmissiveColor.Expression)
				{
					OutputExpr = EdData->EmissiveColor.Expression;
					OutputIdx = EdData->EmissiveColor.OutputIndex;
				}
				else if (EdData && EdData->BaseColor.Expression)
				{
					OutputExpr = EdData->BaseColor.Expression;
					OutputIdx = EdData->BaseColor.OutputIndex;
				}

				TArray<UMaterialExpression*> TempExprs;
				for (UMaterialExpression* E : TempMat->GetExpressions())
				{
					if (E) TempExprs.Add(E);
				}

				if (TempExprs.Num() > 0)
				{
					bTranslatedNodes = true;
					for (UMaterialExpression* E : TempExprs)
					{
						E->Rename(nullptr, TargetFunction, REN_DontCreateRedirectors | REN_NonTransactional | REN_ForceNoResetLoaders);
						E->Material = nullptr;
						E->Function = TargetFunction;
						TargetFunction->GetExpressionCollection().AddExpression(E);
					}
					if (!OutputExpr)
					{
						OutputExpr = TempExprs.Last();
						OutputIdx = 0;
					}
				}
			}
		}
	}

	UMaterialExpressionFunctionOutput* OutNode = NewObject<UMaterialExpressionFunctionOutput>(TargetFunction);
	if (OutNode)
	{
		OutNode->OutputName = TEXT("Result");
		OutNode->Function = TargetFunction;
		OutNode->MaterialExpressionEditorX = 280;
		OutNode->MaterialExpressionEditorY = 0;
		TargetFunction->GetExpressionCollection().AddExpression(OutNode);

		if (bTranslatedNodes && OutputExpr)
		{
			OutNode->A.Connect(OutputIdx, OutputExpr);
		}
		else
		{
			UMaterialExpressionFunctionInput* InNode = NewObject<UMaterialExpressionFunctionInput>(TargetFunction);
			if (InNode)
			{
				InNode->InputName = TEXT("Input");
				InNode->InputType = FunctionInput_Vector3;
				InNode->bUsePreviewValueAsDefault = true;
				InNode->PreviewValue = FVector4f(1.0f, 1.0f, 1.0f, 1.0f);
				InNode->Function = TargetFunction;
				InNode->MaterialExpressionEditorX = -260;
				InNode->MaterialExpressionEditorY = 0;
				TargetFunction->GetExpressionCollection().AddExpression(InNode);
				OutNode->A.Connect(0, InNode);
			}
		}
	}

	// Add a metadata comment box summarizing the pinpointing provenance for debugging
	if (UMaterialExpressionComment* Cmt = NewObject<UMaterialExpressionComment>(TargetFunction))
	{
		FString Header = FString::Printf(TEXT("UExplorer MaterialFunction [%s] | Callers: %s"),
			*Confidence, Callers.Num() > 0 ? *FString::Join(Callers, TEXT(", ")) : TEXT("(none)"));
		if (SharedParams.Num() > 0)
			Header += FString::Printf(TEXT(" | SharedParams: %s"), *FString::Join(SharedParams, TEXT(", ")));
		if (SharedTextures.Num() > 0)
			Header += FString::Printf(TEXT(" | SharedTex: %s"), *FString::Join(SharedTextures, TEXT(", ")));
		Cmt->Text = Header;
		Cmt->CommentColor = bTranslatedNodes ? FLinearColor(0.12f, 0.45f, 0.32f, 1.0f) : FLinearColor(0.45f, 0.32f, 0.12f, 1.0f);
		Cmt->MaterialExpressionEditorX = -400;
		Cmt->MaterialExpressionEditorY = -260;
		Cmt->SizeX = 760;
		Cmt->SizeY = 90;
		TargetFunction->GetExpressionCollection().AddComment(Cmt);
	}

	UE_LOG(LogUExplorerShaderTranslator, Log,
		TEXT("Translated MaterialFunction '%s' (%s) -> %d UE5 expressions"),
		*TargetFunction->GetName(), *Confidence, TargetFunction->GetExpressions().Num());
	return true;
#else
	return false;
#endif
}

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
	TArray<TSharedPtr<FJsonValue>> UeVsCompactionJson;
	TArray<TSharedPtr<FJsonValue>> PsSrvsJson, VsSrvsJson, DecalEmissiveSrvsJson;
	TArray<TSharedPtr<FJsonValue>> PsUbSlotsJson, VsUbSlotsJson, DecalEmissiveUbSlotsJson;
	int32 UePreshaderFloat4Count = 0;
	int32 PsMaterialCbIndex = -1, VsMaterialCbIndex = -1, DecalEmissiveMaterialCbIndex = -1;
	int32 BestDecalEmissiveScore = -1000000;
#endif

	auto IsDxbcDclOpcode = [](uint32 Op) -> bool
	{
		return (Op >= 0x58u && Op <= 0x6Au) || (Op >= 0x8Eu && Op <= 0x9Eu) ||
			(Op >= 0xA0u && Op <= 0xABu) ||
			Op == 0xB1u || Op == 0xB2u || Op == 0xB3u || Op == 0xB4u ||
			Op == 0xB5u || Op == 0xB8u || Op == 0xB9u || Op == 0xBAu;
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
			if (Op == 0x100u)
			{
				const uint32 CLen = (p + 1 < TotalDw) ? Dwords[p + 1] : 0u;
				if (CLen == 0u) break;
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
		bool bInIcb = false;
		for (int32 li = 0; li < Lines.Num(); ++li)
		{
			const FString S = Lines[li].TrimStartAndEnd();
			if (S.IsEmpty() || S.StartsWith(TEXT("//"))) continue;
			if (bInIcb)
			{
				if (S.StartsWith(TEXT("}"))) bInIcb = false;
				continue;
			}
			if (S.StartsWith(TEXT("dcl_immediateConstantBuffer")))
			{
				bInIcb = S.Contains(TEXT("{")) && !S.Contains(TEXT("}"));
				continue;
			}
			if (S.StartsWith(TEXT("vs_")) || S.StartsWith(TEXT("ps_")) || S.StartsWith(TEXT("cs_")) ||
				S.StartsWith(TEXT("gs_")) || S.StartsWith(TEXT("hs_")) || S.StartsWith(TEXT("ds_")) ||
				S.StartsWith(TEXT("dcl_")))
				continue;
			ExecIdxs.Add(li);
		}
		if (ExecIdxs.Num() != InstImms.Num()) return FcAsm;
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
						if (Tok.Contains(TEXT(".")) || Tok.Contains(TEXT("e"), ESearchCase::IgnoreCase))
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
			const int32 Len = static_cast<int32>(OutBlob->GetBufferSize());
			FString Result(Len, UTF8_TO_TCHAR(Txt));
			OutBlob->Release();
			return RestoreExactDxbcFloats(Data + DxbcOffset, DxbcSize, Result);
		}
#endif
		return FString();
	};

	{
		// Always target SP_PCD3D_SM5 so UE compiles real DXBC (matching Fortnite Pak SM5 DXBC 1:1)
		FMaterialResource TempRes;
		TempRes.SetMaterial(Material, nullptr, SP_PCD3D_SM5, EMaterialQualityLevel::High);
		TempRes.GetMaterialExpressionSource(UeCompiledHlsl);
		CompileErrors = TempRes.GetCompileErrors();

		if (CompileErrors.Num() == 0 && GShaderCompilingManager)
		{
			TempRes.CacheShaders(EMaterialShaderPrecompileMode::Default);
			TempRes.FinishCompilation();

			FMaterialShaderMap* ShaderMap = TempRes.GetGameThreadShaderMap();
			FShaderMapResourceCode* ResCode = ShaderMap ? ShaderMap->GetResourceCode() : nullptr;
			if (ShaderMap && ResCode)
			{
				TMap<FShaderId, TShaderRef<FShader>> ShaderList;
				ShaderMap->GetShaderList(ShaderList);
				UE_LOG(LogUExplorerShaderTranslator, Display, TEXT("DXBC Extract '%s': ShaderList=%d, ResCode=%d"),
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
					if (!PsVertexFactory.IsEmpty() && !VfName.IsEmpty() && VfName.Contains(PsVertexFactory)) Score += 160;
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
				const FRHIUniformBufferLayout* MatLayout = ShaderMap->GetUniformBufferLayout();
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
			}
		}
		if (TempRes.PrepareDestroy_GameThread())
		{
			FMaterialResource* ResPtr = &TempRes;
			ENQUEUE_RENDER_COMMAND(UExplorerDestroyTempMatRes)([ResPtr](FRHICommandListImmediate&)
			{
				ResPtr->PrepareDestroy_RenderThread();
			});
			FlushRenderingCommands();
		}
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
		UE_LOG(LogUExplorerShaderTranslator, Log, TEXT("Wrote HLSL diff report -> %s"), *ReportPath);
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

void FUExplorerShaderTranslator::RunElimDeviceTest()
{
	UE_LOG(LogUExplorerShaderTranslator, Log, TEXT("=== Running ElimDevice 1:1 Shader Translator Test ==="));

	// Prefer the FNiagaraMeshVertexFactory PS because FLocalVertexFactory constant-folds ParticleColor and DynamicParameter away!
	FString DumpAsmPath = TEXT("C:/Users/editza/Documents/FUnreal/FModel+UnrealRenderer/UExplorer/bin/Debug/net10.0-windows/dump/M_Mole_ElimDevice_Ring/PS_TBasePassPSFNoLightMapPolicy_FNiagaraMeshVertexFactory.asm");
	FString AsmToTranslate;
	if (!FFileHelper::LoadFileToString(AsmToTranslate, *DumpAsmPath) || AsmToTranslate.IsEmpty())
	{
		DumpAsmPath = TEXT("C:/Users/editza/Documents/FUnreal/FModel+UnrealRenderer/UExplorer/bin/Debug/net10.0-windows/dump/M_Mole_ElimDevice_Ring/PS_TBasePassPSFNoLightMapPolicy.asm");
		if (!FFileHelper::LoadFileToString(AsmToTranslate, *DumpAsmPath) || AsmToTranslate.IsEmpty())
		{
			UE_LOG(LogUExplorerShaderTranslator, Warning, TEXT("Could not read ElimDevice dump shader: %s"), *DumpAsmPath);
			return;
		}
	}

	const FString TestFolder = TEXT("/Game/UExplorer/Tests");
	const FString TestMatName = TEXT("M_Mole_ElimDevice_Ring_Test");
	const FString FullPath = FString::Printf(TEXT("%s/%s.%s"), *TestFolder, *TestMatName, *TestMatName);

	UMaterial* TestMat = LoadObject<UMaterial>(nullptr, *FullPath);
	if (!TestMat)
	{
		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
		UMaterialFactoryNew* MatFactory = NewObject<UMaterialFactoryNew>();
		TestMat = Cast<UMaterial>(AssetTools.CreateAsset(TestMatName, TestFolder, UMaterial::StaticClass(), MatFactory));
	}
	else
	{
		UMaterialEditingLibrary::DeleteAllMaterialExpressions(TestMat);
	}

	if (TestMat)
	{
		TestMat->BlendMode = BLEND_Additive;
		TestMat->SetShadingModel(MSM_Unlit);
		TestMat->TwoSided = true;

		TSharedPtr<FJsonObject> EmptyObj = MakeShared<FJsonObject>();
		TMap<FString, UTexture2D*> EmptyTextures;
		TranslateMaterialShader(TestMat, AsmToTranslate, EmptyObj, EmptyTextures);

		UMaterialEditingLibrary::RecompileMaterial(TestMat);
		TestMat->MarkPackageDirty();
		UE_LOG(LogUExplorerShaderTranslator, Log, TEXT("Built 1:1 test material from %s -> %s"), *DumpAsmPath, *FullPath);
	}
}

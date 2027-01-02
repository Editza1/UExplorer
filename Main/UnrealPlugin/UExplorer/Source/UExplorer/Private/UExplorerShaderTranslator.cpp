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
#include "Materials/MaterialExpressionLength.h"
#include "Materials/MaterialExpressionDistance.h"
#include "Materials/MaterialExpressionSmoothStep.h"
#include "Materials/MaterialExpressionInverseLinearInterpolate.h"
#include "Materials/MaterialExpressionSign.h"
#include "Materials/MaterialExpressionExponential2.h"
#include "Materials/MaterialExpressionExponential.h"
#include "Materials/MaterialExpressionLogarithm.h"
#include "Materials/MaterialExpressionLogarithm10.h"
#include "Materials/MaterialExpressionArccosine.h"
#include "Materials/MaterialExpressionArccosineFast.h"
#include "Materials/MaterialExpressionArctangent2Fast.h"
#include "Materials/MaterialExpressionSphereMask.h"
#include "Materials/MaterialExpressionReflectionVectorWS.h"
#include "Materials/MaterialExpressionClamp.h"
#include "Materials/MaterialExpressionMin.h"
#include "Materials/MaterialExpressionMax.h"
#include "Materials/MaterialExpressionIf.h"
#include "Materials/MaterialExpressionSaturate.h"
#include "Materials/MaterialExpressionPanner.h"
#include "Materials/MaterialExpressionAbs.h"
#include "Materials/MaterialExpressionOneMinus.h"
#include "Materials/MaterialExpressionConstantBiasScale.h"
#include "Materials/MaterialExpressionFrac.h"
#include "Materials/MaterialExpressionFloor.h"
#include "Materials/MaterialExpressionCeil.h"
#include "Materials/MaterialExpressionRound.h"
#include "Materials/MaterialExpressionTruncate.h"
#include "Materials/MaterialExpressionTruncateLWC.h"
#include "Materials/MaterialExpressionFmod.h"
#include "Materials/MaterialExpressionStep.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionSine.h"
#include "Materials/MaterialExpressionCosine.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant2Vector.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionConstant4Vector.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionTextureSample.h"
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
#include "Materials/MaterialExpressionRuntimeVirtualTextureOutput.h"
#include "Materials/MaterialExpressionStaticSwitchParameter.h"
#include "Materials/MaterialExpressionTextureSampleParameterVolume.h"
#endif
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionTwoSidedSign.h"
#include "Materials/MaterialExpressionNamedReroute.h"
#include "Materials/MaterialExpressionReroute.h"
#include "Materials/MaterialExpressionDeriveNormalZ.h"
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
#include "Materials/MaterialExpressionPerInstanceFadeAmount.h"
#include "Materials/MaterialExpressionSceneDepth.h"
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

#include "UExplorerShaderOutputs.h"

using UExplorer::Shader::FRootOutputSlot;
using UExplorer::Shader::CollectRootOutputSlots;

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
		InstancedPerInstanceData,
		IndirectIrradiance,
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
		if (S.Contains(TEXT("INF"), ESearchCase::IgnoreCase))
			return S.StartsWith(TEXT("-")) ? -3.4e38f : 3.4e38f;
		if (S.Contains(TEXT("IND"), ESearchCase::IgnoreCase) || S.Contains(TEXT("NAN"), ESearchCase::IgnoreCase))
			return 0.0f;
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
		bool bIsTexCube = false;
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
		OutInst.bIsTexCube = OutInst.OpCode.Contains(TEXT("(texturecube)"));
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
		TMap<FString, int32> ScalarSortPriorities;
		TMap<FString, int32> VectorSortPriorities;
		void ApplyScalarParamMeta(UMaterialExpressionScalarParameter* P, const FString& Name) const
		{
			if (!P) return;
			if (const int32* Pri = ScalarSortPriorities.Find(Name.ToLower()))
				P->SortPriority = *Pri;
		}
		void ApplyVectorParamMeta(UMaterialExpressionVectorParameter* P, const FString& Name) const
		{
			if (!P) return;
			if (const int32* Pri = VectorSortPriorities.Find(Name.ToLower()))
				P->SortPriority = *Pri;
		}
		TArray<TPair<FString, UTexture2D*>> OrderedTextures;
		TMap<FString, UTexture2D*> TextureByName;
		TMap<FString, UTexture*> AnyTextureByName;
		TMap<FString, FString> PsTextureSlots;
		// Texture registers bound as loose shader parameters (not in any uniform buffer): PostProcessInput_N in post process shaders
		TSet<FString> PsLooseTextureRegs;
		// Light function: the emissive color before the engine's greyscale dot(Color, 0.3) (UE5 does that greyscale itself)
		FExprPin CapturedLightFunctionColor;
		TMap<FString, FString> VsTextureSlots;
		TMap<FString, FString> PsTextureParamNames;
		TMap<FString, FString> PsSamplerSources;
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
		TMap<int32, TArray<FPreshaderSlotAst>> PreshaderVectorSlots;
		TMap<int32, FPreshaderSlotAst> PreshaderScalarLanes;
		TMap<int32, FExprPin> PreshaderVectorExprCache;
		TMap<int32, FExprPin> PreshaderScalarExprCache;
		TSet<FString> CollidingScalarParamNames;
		TSet<FString> CollidingVectorParamNames;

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
		int32 DistViewCbSlot = -1;
		TMap<int32, int32> ViewCbRemap;
		FString EngineVersionStr;
		FString PsVertexFactory;

		// Single-pass rewrite of version-specific View CB register indices (e.g. 14.60/20.40/22.40)
		// to the canonical UE 4.27 (16.50/17.50/18.40) register indices expected by the translator.
		// Leaves raw .asm dumps on disk untouched and is a zero-cost no-op when ViewCbRemap is empty.
		FString RemapViewCbInAsm(const FString& InAsm, int32 ViewCbSlot) const
		{
			if (ViewCbRemap.Num() == 0 || ViewCbSlot < 0 || InAsm.IsEmpty())
			{
				return InAsm;
			}
			const FString Prefix = FString::Printf(TEXT("cb%d["), ViewCbSlot);
			const int32 PrefixLen = Prefix.Len();
			const int32 Len = InAsm.Len();
			FString Out;
			Out.Reserve(Len + 32);
			int32 Pos = 0;
			bool bChanged = false;
			while (Pos < Len)
			{
				const int32 Found = InAsm.Find(Prefix, ESearchCase::IgnoreCase, ESearchDir::FromStart, Pos);
				if (Found == INDEX_NONE)
				{
					Out.Append(*InAsm + Pos, Len - Pos);
					break;
				}
				const bool bValidPrev = (Found == 0) || (!FChar::IsAlnum(InAsm[Found - 1]) && InAsm[Found - 1] != TEXT('_'));
				const int32 NumStart = Found + PrefixLen;
				int32 NumEnd = NumStart;
				while (NumEnd < Len && FChar::IsDigit(InAsm[NumEnd]))
				{
					++NumEnd;
				}
				if (bValidPrev && NumEnd > NumStart && NumEnd < Len && InAsm[NumEnd] == TEXT(']'))
				{
					const int32 OldIdx = FCString::Atoi(*InAsm.Mid(NumStart, NumEnd - NumStart));
					if (const int32* NewIdx = ViewCbRemap.Find(OldIdx); NewIdx && *NewIdx != OldIdx)
					{
						Out.Append(*InAsm + Pos, NumStart - Pos);
						Out.AppendInt(*NewIdx);
						Out.AppendChar(TEXT(']'));
						Pos = NumEnd + 1;
						// UE 5.0 (20.40/21.51): View.PreExposure (130->135) and View.GameTime (137->142) live in .y instead of UE 4.27's .z
						// UE 5.1 (22.40): View.GameTime (143->142) lives in .y instead of UE 4.27's .z
						const bool bIsUe50 = EngineVersionStr.Equals(TEXT("GAME_UE5_0"), ESearchCase::IgnoreCase);
						const bool bIsUe51 = EngineVersionStr.Equals(TEXT("GAME_UE5_1"), ESearchCase::IgnoreCase);
						const bool bRemapYToZ =
							(bIsUe50 && ((OldIdx == 130 && *NewIdx == 135) || (OldIdx == 137 && *NewIdx == 142))) ||
							(bIsUe51 && (OldIdx == 143 && *NewIdx == 142));
						if (bRemapYToZ && Pos + 1 < Len && InAsm[Pos] == TEXT('.') && InAsm[Pos + 1] != TEXT('.'))
						{
							Out.AppendChar(TEXT('.'));
							Pos++;
							while (Pos < Len && (InAsm[Pos] == TEXT('x') || InAsm[Pos] == TEXT('y') || InAsm[Pos] == TEXT('z') || InAsm[Pos] == TEXT('w')))
							{
								Out.AppendChar(InAsm[Pos] == TEXT('y') ? TEXT('z') : InAsm[Pos]);
								Pos++;
							}
						}
						bChanged = true;
						continue;
					}
				}
				Out.Append(*InAsm + Pos, NumStart - Pos);
				Pos = NumStart;
			}
			return bChanged ? Out : InAsm;
		}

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
		TMap<FString, FExprPin> PixelDepthOffsetPins;
		TMap<FString, FExprPin> SceneDepthDiffOffsetPins;
		TMap<FString, FString> SceneDepthDivFadeArgs;
		TMap<FString, FExprPin> SceneDepthDivFadeOffsets;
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
		bool bCaptureRootPinsOnly = false;
		TMap<EMaterialProperty, FExprPin> CapturedRoots;
		void EmitRoot(EMaterialProperty Prop, UMaterialExpression* From, const FString& FromPin)
		{
			if (bCaptureRootPinsOnly)
			{
				if (From) CapturedRoots.Add(Prop, { From, FromPin, 0, 0, false });
				return;
			}
			ConnectToRootSmart(From, FromPin, Prop);
		}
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
		UMaterialExpressionWorldPosition* CachedTwpWs = nullptr;
		UMaterialExpressionCameraPositionWS* CachedCamPos = nullptr;
		UMaterialExpressionViewProperty* CachedTanHalfFovProp = nullptr;
		FExprPin CachedWorldToViewVec[4];
		UMaterialExpressionObjectRadius* CachedObjRad = nullptr;
		UMaterialExpressionCameraVectorWS* CachedCameraVec = nullptr;
		UMaterialExpressionTime* CachedTime = nullptr;
		FString TranslatedWorldPosReg;
		FString TranslatedWorldPosMask;
		FString CameraVecRsqReg;
		FString CameraVecRsqBase;
		TCHAR CameraVecRsqLane = TEXT('w');
		FString CurrentDstMask;
		FString CurrentOpCode;
		bool CurrentIsTex3DOrCube = false;
		int32 GraphYOffset = 0;
		int32 FirstMaterialTexSlot = 0;
		bool bSawSceneDepthSample = false;
		bool bIsUe51SlateCb = false;
		bool bHasOriginalPositionSig = false;
		TMap<UMaterialExpression*, int32> SceneColorDecodeSqCount;
		bool bUsingInstancedMeshVf = false;
		FExprPin CapturedOpacityPin;
		FExprPin CapturedOpacityMaskPin;
		FExprPin CapturedNormalPin;
		FExprPin CapturedBaseColorPin;
		FExprPin CapturedRoughnessPin;
		FExprPin CapturedPixelDepthOffsetPin;
		bool bIsDeferredGBuffer = false;
		FString PsShaderType;
		bool bIsRvtOutputShader = false;

		void SetActiveInst(const FDxbcInstruction& ActiveInst)
		{
			CurrentOpCode = ActiveInst.OpCode;
			CurrentIsTex3DOrCube = ActiveInst.bIsTex3D || ActiveInst.bIsTexCube;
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
					// FXC may allocate a fresh register for the three final hash lanes.
					for (int32 Lane = 0; Lane < 3 && bMidImad; ++Lane)
					{
						const FString Expected = FString::Printf(TEXT("%s.%c"), *UshrSrcBase, TEXT("xyz")[Lane]);
						bMidImad = Insts[i + 4 + Lane].Args[0].Equals(Expected);
					}
					if (bMidImad && UshrSrcSwiz.StartsWith(TEXT("xyz")))
					{
						FExprPin PPin = ResolveOperand(Inst.Args[1]);
						if (PPin.IsValid() && !PPin.bIsBoilerplate)
						{
							PPin = PPin.NumChannels > 3 ? ApplyMask(PPin, TEXT("xyz"), true) : BroadcastPinChannels(PPin, 3);
							const int32 D = FMath::Max(0, PPin.Depth - 1);
							// Pure native 3-limb (11, 11, 10 bits) uint32 decomposition: bit-exact to Rand3DPCG16 in float32
							// with zero custom nodes (all intermediate sums < 8.4M < 2^24, all scales are powers of 2).
							auto MakeMulK = [&](UMaterialExpression* A, const FString& APin, float K) -> UMaterialExpression*
							{
								auto* M = Spawn<UMaterialExpressionMultiply>(D);
								if (M) { M->ConstB = K; ConnectSmart(A, APin, M, TEXT("A")); }
								return M;
							};
							auto MakeMul = [&](UMaterialExpression* A, UMaterialExpression* B) -> UMaterialExpression*
							{
								auto* M = Spawn<UMaterialExpressionMultiply>(D);
								if (M) { ConnectSmart(A, TEXT(""), M, TEXT("A")); ConnectSmart(B, TEXT(""), M, TEXT("B")); }
								return M;
							};
							auto MakeAddK = [&](UMaterialExpression* A, float K) -> UMaterialExpression*
							{
								auto* N = Spawn<UMaterialExpressionAdd>(D);
								if (N) { N->ConstB = K; ConnectSmart(A, TEXT(""), N, TEXT("A")); }
								return N;
							};
							auto MakeAdd = [&](UMaterialExpression* A, UMaterialExpression* B) -> UMaterialExpression*
							{
								auto* N = Spawn<UMaterialExpressionAdd>(D);
								if (N) { ConnectSmart(A, TEXT(""), N, TEXT("A")); ConnectSmart(B, TEXT(""), N, TEXT("B")); }
								return N;
							};
							auto MakeSub = [&](UMaterialExpression* A, UMaterialExpression* B) -> UMaterialExpression*
							{
								auto* N = Spawn<UMaterialExpressionSubtract>(D);
								if (N) { ConnectSmart(A, TEXT(""), N, TEXT("A")); ConnectSmart(B, TEXT(""), N, TEXT("B")); }
								return N;
							};
							auto MakeSubKFrom = [&](float K, UMaterialExpression* B) -> UMaterialExpression*
							{
								auto* N = Spawn<UMaterialExpressionSubtract>(D);
								if (N) { N->ConstA = K; ConnectSmart(B, TEXT(""), N, TEXT("B")); }
								return N;
							};
							auto MakeFloor = [&](UMaterialExpression* A) -> UMaterialExpression*
							{
								auto* N = Spawn<UMaterialExpressionFloor>(D);
								if (N) ConnectSmart(A, TEXT(""), N, TEXT(""));
								return N;
							};
							auto MakeAbs = [&](UMaterialExpression* A, const FString& APin) -> UMaterialExpression*
							{
								auto* N = Spawn<UMaterialExpressionAbs>(D);
								if (N) ConnectSmart(A, APin, N, TEXT(""));
								return N;
							};
							auto MakeStepK = [&](float Edge, UMaterialExpression* X, const FString& XPin) -> UMaterialExpression*
							{
								auto* N = Spawn<UMaterialExpressionStep>(D);
								if (N) { N->ConstY = Edge; ConnectSmart(X, XPin, N, TEXT("X")); }
								return N;
							};
							auto MakeLerp = [&](UMaterialExpression* A, UMaterialExpression* B, UMaterialExpression* Alpha) -> UMaterialExpression*
							{
								auto* N = Spawn<UMaterialExpressionLinearInterpolate>(D);
								if (N)
								{
									ConnectSmart(A, TEXT(""), N, TEXT("A"));
									ConnectSmart(B, TEXT(""), N, TEXT("B"));
									ConnectSmart(Alpha, TEXT(""), N, TEXT("Alpha"));
								}
								return N;
							};
							struct FLimbs3 { UMaterialExpression* L[3]; };
							auto ToLimbs3 = [&](const FExprPin& Lane) -> FLimbs3
							{
								UMaterialExpression* Mag = MakeFloor(MakeAbs(Lane.Expr, Lane.OutputPin));
								UMaterialExpression* IsNeg = MakeMul(MakeSubKFrom(1.0f, MakeStepK(0.0f, Lane.Expr, Lane.OutputPin)), MakeStepK(1.0f, Mag, TEXT("")));
								UMaterialExpression* U = MakeLerp(Mag, MakeAddK(Mag, -1.0f), IsNeg);
								UMaterialExpression* Q1 = MakeFloor(MakeMulK(U, TEXT(""), 1.0f / 2048.0f));
								UMaterialExpression* M0 = MakeSub(U, MakeMulK(Q1, TEXT(""), 2048.0f));
								UMaterialExpression* Q2 = MakeFloor(MakeMulK(Q1, TEXT(""), 1.0f / 2048.0f));
								UMaterialExpression* M1 = MakeSub(Q1, MakeMulK(Q2, TEXT(""), 2048.0f));
								UMaterialExpression* Q3 = MakeFloor(MakeMulK(Q2, TEXT(""), 1.0f / 1024.0f));
								UMaterialExpression* M2 = MakeSub(Q2, MakeMulK(Q3, TEXT(""), 1024.0f));
								return { {
									MakeLerp(M0, MakeSubKFrom(2047.0f, M0), IsNeg),
									MakeLerp(M1, MakeSubKFrom(2047.0f, M1), IsNeg),
									MakeLerp(M2, MakeSubKFrom(1023.0f, M2), IsNeg)
								} };
							};
							auto LcgLimbs3 = [&](const FLimbs3& A) -> FLimbs3
							{
								// 1664525 = 1549 + 812*2048, 1013904223 = 863 + 1502*2048 + 241*4194304
								UMaterialExpression* C0 = MakeAddK(MakeMulK(A.L[0], TEXT(""), 1549.0f), 863.0f);
								UMaterialExpression* K0 = MakeFloor(MakeMulK(C0, TEXT(""), 1.0f / 2048.0f));
								UMaterialExpression* R0 = MakeSub(C0, MakeMulK(K0, TEXT(""), 2048.0f));
								UMaterialExpression* C1 = MakeAdd(MakeAddK(MakeAdd(MakeMulK(A.L[0], TEXT(""), 812.0f), MakeMulK(A.L[1], TEXT(""), 1549.0f)), 1502.0f), K0);
								UMaterialExpression* K1 = MakeFloor(MakeMulK(C1, TEXT(""), 1.0f / 2048.0f));
								UMaterialExpression* R1 = MakeSub(C1, MakeMulK(K1, TEXT(""), 2048.0f));
								UMaterialExpression* C2 = MakeAdd(MakeAddK(MakeAdd(MakeMulK(A.L[1], TEXT(""), 812.0f), MakeMulK(A.L[2], TEXT(""), 1549.0f)), 241.0f), K1);
								UMaterialExpression* R2 = MakeSub(C2, MakeMulK(MakeFloor(MakeMulK(C2, TEXT(""), 1.0f / 1024.0f)), TEXT(""), 1024.0f));
								return { { R0, R1, R2 } };
							};
							auto MulAdd3 = [&](const FLimbs3& A, const FLimbs3& B, const FLimbs3& Acc) -> FLimbs3
							{
								UMaterialExpression* C0 = MakeAdd(MakeMul(A.L[0], B.L[0]), Acc.L[0]);
								UMaterialExpression* K0 = MakeFloor(MakeMulK(C0, TEXT(""), 1.0f / 2048.0f));
								UMaterialExpression* R0 = MakeSub(C0, MakeMulK(K0, TEXT(""), 2048.0f));
								UMaterialExpression* C1 = MakeAdd(MakeAdd(MakeAdd(MakeMul(A.L[0], B.L[1]), MakeMul(A.L[1], B.L[0])), Acc.L[1]), K0);
								UMaterialExpression* K1 = MakeFloor(MakeMulK(C1, TEXT(""), 1.0f / 2048.0f));
								UMaterialExpression* R1 = MakeSub(C1, MakeMulK(K1, TEXT(""), 2048.0f));
								UMaterialExpression* C2 = MakeAdd(MakeAdd(MakeAdd(MakeAdd(MakeMul(A.L[0], B.L[2]), MakeMul(A.L[1], B.L[1])), MakeMul(A.L[2], B.L[0])), Acc.L[2]), K1);
								UMaterialExpression* R2 = MakeSub(C2, MakeMulK(MakeFloor(MakeMulK(C2, TEXT(""), 1.0f / 1024.0f)), TEXT(""), 1024.0f));
								return { { R0, R1, R2 } };
							};
							auto FromHigh16 = [&](const FLimbs3& V) -> FExprPin
							{
								UMaterialExpression* Out = MakeAdd(MakeFloor(MakeMulK(V.L[1], TEXT(""), 1.0f / 32.0f)), MakeMulK(V.L[2], TEXT(""), 64.0f));
								return { Out, TEXT(""), 1, D, false };
							};
							FLimbs3 Vx = LcgLimbs3(ToLimbs3(ApplyMask(PPin, TEXT("x"), true)));
							FLimbs3 Vy = LcgLimbs3(ToLimbs3(ApplyMask(PPin, TEXT("y"), true)));
							FLimbs3 Vz = LcgLimbs3(ToLimbs3(ApplyMask(PPin, TEXT("z"), true)));
							for (int32 Pass = 0; Pass < 2; ++Pass)
							{
								Vx = MulAdd3(Vy, Vz, Vx);
								Vy = MulAdd3(Vz, Vx, Vy);
								Vz = MulAdd3(Vx, Vy, Vz);
							}
							FExprPin OutVec = CombinePins(CombinePins(FromHigh16(Vx), FromHigh16(Vy)), FromHigh16(Vz));
							SetActiveInst(UshrInst);
							SetReg(UshrInst.Args[0], OutVec);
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
							// Pure native bit extraction: bit k = floor(frac(A / 2^(k+1)) * 2) * 2^k.
							auto BuildMaskedLane = [&](const FExprPin& Lane, uint32 Mask) -> FExprPin
							{
								if (Mask == 0u) return MakeConst(0.0f, D);
								UMaterialExpression* Sum = nullptr;
								for (int32 Bit = 0; Bit < 16; ++Bit)
								{
									if ((Mask & (1u << Bit)) == 0u) continue;
									auto* ScaleDown = Spawn<UMaterialExpressionMultiply>(D);
									if (ScaleDown)
									{
										ScaleDown->ConstB = 1.0f / static_cast<float>(1u << (Bit + 1));
										ConnectSmart(Lane.Expr, Lane.OutputPin, ScaleDown, TEXT("A"));
									}
									auto* FracN = Spawn<UMaterialExpressionFrac>(D);
									if (FracN) ConnectSmart(ScaleDown, TEXT(""), FracN, TEXT(""));
									auto* Mul2 = Spawn<UMaterialExpressionMultiply>(D);
									if (Mul2) { Mul2->ConstB = 2.0f; ConnectSmart(FracN, TEXT(""), Mul2, TEXT("A")); }
									auto* FlrN = Spawn<UMaterialExpressionFloor>(D);
									if (FlrN) ConnectSmart(Mul2, TEXT(""), FlrN, TEXT(""));
									UMaterialExpression* Term = FlrN;
									if (Bit > 0)
									{
										auto* ScaleUp = Spawn<UMaterialExpressionMultiply>(D);
										if (ScaleUp)
										{
											ScaleUp->ConstB = static_cast<float>(1u << Bit);
											ConnectSmart(FlrN, TEXT(""), ScaleUp, TEXT("A"));
										}
										Term = ScaleUp;
									}
									if (!Sum) Sum = Term;
									else
									{
										auto* AddN = Spawn<UMaterialExpressionAdd>(D);
										if (AddN)
										{
											ConnectSmart(Sum, TEXT(""), AddN, TEXT("A"));
											ConnectSmart(Term, TEXT(""), AddN, TEXT("B"));
										}
										Sum = AddN;
									}
								}
								return { Sum, TEXT(""), 1, D, false };
							};
							static const TCHAR* LaneChars[] = { TEXT("x"), TEXT("y"), TEXT("z"), TEXT("w") };
							FExprPin OutPin;
							for (int32 li = 0; li < DstLen; ++li)
							{
								FExprPin LaneIn = (DstLen == 1) ? SrcPin : ApplyMask(SrcPin, LaneChars[li], true);
								FExprPin LaneOut = BuildMaskedLane(LaneIn, ActiveMasks[li]);
								OutPin = (li == 0) ? LaneOut : CombinePins(OutPin, LaneOut);
							}
							SetReg(Inst.Args[0], OutPin);
							return true;
						}
					}
				}
			}

			return false;
		}

		int32 NodeCounter = 0;
		TMap<int32, int32> DepthRowCounters;

		FDxbcTranslatorContext(UMaterial* InMat, const TSharedPtr<FJsonObject>& MatObj, const TMap<FString, UTexture2D*>& InTextures, const TMap<FString, UTexture*>* InAnyTextures = nullptr)
			: Material(InMat)
		{
			if (InAnyTextures)
			{
				AnyTextureByName = *InAnyTextures;
			}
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
				if (MatObj->TryGetNumberField(TEXT("DistViewCbSlot"), NumVal))
					DistViewCbSlot = static_cast<int32>(NumVal);
				MatObj->TryGetStringField(TEXT("EngineVersion"), EngineVersionStr);
				const TSharedPtr<FJsonObject>* ViewRemapObj = nullptr;
				if (MatObj->TryGetObjectField(TEXT("ViewCbRemap"), ViewRemapObj) && ViewRemapObj && ViewRemapObj->IsValid())
				{
					for (const auto& Pair : (*ViewRemapObj)->Values)
					{
						if (Pair.Value.IsValid() && Pair.Value->Type == EJson::Number)
						{
							ViewCbRemap.Add(FCString::Atoi(*Pair.Key), static_cast<int32>(Pair.Value->AsNumber()));
						}
					}
				}
				if (const int32* OldRough = ViewCbRemap.Find(129); ViewCbRemap.Num() == 0 || (OldRough && *OldRough == 134))
				{
					FString EngVer;
					if (MatObj->TryGetStringField(TEXT("EngineVersion"), EngVer) && EngVer.Equals(TEXT("GAME_UE4_23"), ESearchCase::IgnoreCase))
					{
						ViewCbRemap.Empty();
						ViewCbRemap.Add(40, 44); ViewCbRemap.Add(41, 45); ViewCbRemap.Add(42, 46); ViewCbRemap.Add(43, 47);
						ViewCbRemap.Add(59, 67); ViewCbRemap.Add(60, 67); ViewCbRemap.Add(62, 70);
						ViewCbRemap.Add(121, 129); ViewCbRemap.Add(122, 130);
						ViewCbRemap.Add(126, 136); ViewCbRemap.Add(127, 137); ViewCbRemap.Add(128, 138);
						ViewCbRemap.Add(129, 139); ViewCbRemap.Add(130, 140); ViewCbRemap.Add(131, 141);
						ViewCbRemap.Add(132, 142); ViewCbRemap.Add(133, 143); ViewCbRemap.Add(134, 144); ViewCbRemap.Add(135, 145);
					}
				}
				{
					FString EngVer;
					if (MatObj->TryGetStringField(TEXT("EngineVersion"), EngVer))
					{
						// View.bSubsurfacePostprocessEnabled = 0 in neutral rendering (matches BasePassPixelShader.usf:2376).
						if (EngVer.Equals(TEXT("GAME_UE5_0"), ESearchCase::IgnoreCase))
						{
							if (!ViewCbRemap.Contains(68)) ViewCbRemap.Add(68, 66);
							if (!ViewCbRemap.Contains(127)) ViewCbRemap.Add(127, 132);
							if (!ViewCbRemap.Contains(151)) ViewCbRemap.Add(151, 183);
						}
						else if (EngVer.Equals(TEXT("GAME_UE5_1"), ESearchCase::IgnoreCase) && !ViewCbRemap.Contains(246))
							ViewCbRemap.Add(246, 183);
						else if (EngVer.Equals(TEXT("GAME_UE5_7"), ESearchCase::IgnoreCase) || EngVer.Equals(TEXT("GAME_UE5_8"), ESearchCase::IgnoreCase))
						{
							if (!ViewCbRemap.Contains(77)) ViewCbRemap.Add(77, 62);
							if (!ViewCbRemap.Contains(82)) ViewCbRemap.Add(82, 65);
							if (!ViewCbRemap.Contains(89)) ViewCbRemap.Add(89, 70);
							if (!ViewCbRemap.Contains(126)) ViewCbRemap.Add(126, 67);
							if (!ViewCbRemap.Contains(156)) ViewCbRemap.Add(156, 132);
							if (!ViewCbRemap.Contains(157)) ViewCbRemap.Add(157, 133);
							if (!ViewCbRemap.Contains(178)) ViewCbRemap.Add(178, 152);
						}
					}
				}
				if (MatObj->TryGetNumberField(TEXT("VsMpcCbSlot"), NumVal))
					VsMpcCbSlot = static_cast<int32>(NumVal);
				MatObj->TryGetStringField(TEXT("PsVertexFactory"), PsVertexFactory);
				MatObj->TryGetStringField(TEXT("PsShaderType"), PsShaderType);
				bIsRvtOutputShader = PsShaderType.StartsWith(TEXT("TVirtualTexturePSBaseColorNormalSpecular"), ESearchCase::IgnoreCase);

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
				const TSharedPtr<FJsonObject>* Sources = nullptr;
				if (MatObj->TryGetObjectField(TEXT("PsTextureSamplerSources"), Sources) && Sources)
					for (const auto& Pair : (*Sources)->Values)
						PsSamplerSources.Add(FString(Pair.Key), Pair.Value->AsString());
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
					// Heal legacy UE 5.0 exports where PreshaderSlotAsts stored float index in ByteOffset (off by 4x),
					// shifting SlotIndex/ComponentOffset/EvaluatedValue/CbSlotParamNames.
					bool bPreshaderFloatIndexed = false;
					for (const TSharedPtr<FJsonValue>& SV : *AstSlots)
					{
						const TSharedPtr<FJsonObject> SObj = SV.IsValid() ? SV->AsObject() : nullptr;
						double RawOff = 0.0;
						if (SObj.IsValid() && SObj->TryGetNumberField(TEXT("ByteOffset"), RawOff) && (static_cast<int32>(RawOff) % 4) != 0)
						{
							bPreshaderFloatIndexed = true;
							break;
						}
					}
					if (bPreshaderFloatIndexed)
					{
						CbSlotParamNames.Empty();
					}
					auto ReadEvFloat = [&](int32 FlatIdx) -> float
					{
						const int32 S = FlatIdx / 4;
						const int32 C = FlatIdx % 4;
						if (!EvaluatedCbSlots.IsValidIndex(S)) return 0.0f;
						const FLinearColor& V = EvaluatedCbSlots[S];
						return (C == 0) ? V.R : (C == 1) ? V.G : (C == 2) ? V.B : V.A;
					};
					static const TCHAR CompChars[4] = { TEXT('x'), TEXT('y'), TEXT('z'), TEXT('w') };
					TArray<FPreshaderSlotAst> ParsedAsts;
					TMap<FString, FLinearColor> HealedParamVals;
					for (const TSharedPtr<FJsonValue>& SV : *AstSlots)
					{
						const TSharedPtr<FJsonObject> SObj = SV.IsValid() ? SV->AsObject() : nullptr;
						if (!SObj.IsValid()) continue;
						FPreshaderSlotAst SlotAst;
						double DVal = 0.0;
						int32 RawByteOff = -1;
						if (SObj->TryGetNumberField(TEXT("ByteOffset"), DVal)) RawByteOff = static_cast<int32>(DVal);
						if (SObj->TryGetNumberField(TEXT("SlotIndex"), DVal)) SlotAst.SlotIndex = static_cast<int32>(DVal);
						if (SObj->TryGetNumberField(TEXT("ComponentOffset"), DVal)) SlotAst.ComponentOffset = static_cast<int32>(DVal);
						if (SObj->TryGetNumberField(TEXT("ComponentCount"), DVal)) SlotAst.ComponentCount = static_cast<int32>(DVal);
						SObj->TryGetBoolField(TEXT("IsScalar"), SlotAst.bIsScalar);
						ReadVec4FromJson(SObj, TEXT("EvaluatedValue"), SlotAst.EvaluatedValue);
						const TSharedPtr<FJsonObject>* RootObj = nullptr;
						if (SObj->TryGetObjectField(TEXT("Root"), RootObj) && RootObj)
							SlotAst.Root = ParsePreshaderAstNode(*RootObj);
						if (bPreshaderFloatIndexed && RawByteOff >= 0)
						{
							SlotAst.SlotIndex = RawByteOff / 4;
							SlotAst.ComponentOffset = RawByteOff % 4;
							const int32 Cnt = FMath::Clamp(SlotAst.ComponentCount > 0 ? SlotAst.ComponentCount : (SlotAst.bIsScalar ? 1 : 4), 1, 4);
							const float V0 = ReadEvFloat(RawByteOff + 0);
							const float V1 = (Cnt >= 2) ? ReadEvFloat(RawByteOff + 1) : V0;
							const float V2 = (Cnt >= 3) ? ReadEvFloat(RawByteOff + 2) : V0;
							const float V3 = (Cnt >= 4) ? ReadEvFloat(RawByteOff + 3) : V0;
							SlotAst.EvaluatedValue = FLinearColor(V0, V1, V2, V3);
							if (SlotAst.Root.Op == TEXT("ScalarParam") || SlotAst.Root.Op == TEXT("VectorParam") || SlotAst.Root.Op == TEXT("Const"))
							{
								SlotAst.Root.ConstValue = SlotAst.EvaluatedValue;
								if (!SlotAst.Root.ParamName.IsEmpty())
									HealedParamVals.Add(SlotAst.Root.Op + TEXT("|") + SlotAst.Root.ParamName.ToLower(), SlotAst.EvaluatedValue);
							}
							if (SlotAst.Root.Op == TEXT("VectorParam") && !SlotAst.Root.ParamName.IsEmpty())
							{
								const FString Sk = FString::FromInt(SlotAst.SlotIndex);
								if (!CbSlotParamNames.Contains(Sk)) CbSlotParamNames.Add(Sk, SlotAst.Root.ParamName);
								for (int32 ci = 0; ci < 4; ++ci)
								{
									const FString Ck = FString::Printf(TEXT("%d.%c"), SlotAst.SlotIndex, CompChars[ci]);
									if (!CbSlotParamNames.Contains(Ck)) CbSlotParamNames.Add(Ck, SlotAst.Root.ParamName);
								}
							}
							else if (SlotAst.Root.Op == TEXT("ScalarParam") && !SlotAst.Root.ParamName.IsEmpty())
							{
								const FString Ck = FString::Printf(TEXT("%d.%c"), SlotAst.SlotIndex, CompChars[FMath::Clamp(SlotAst.ComponentOffset, 0, 3)]);
								if (!CbSlotParamNames.Contains(Ck)) CbSlotParamNames.Add(Ck, SlotAst.Root.ParamName);
							}
							else if (SlotAst.Root.Op == TEXT("Swizzle") && SlotAst.Root.SwizzleCount == 1 &&
							         SlotAst.Root.SwizzleIndices[0] == 3 &&
							         SlotAst.Root.Args.Num() >= 1 && SlotAst.Root.Args[0].ParamName.Equals(TEXT("SelectionColor"), ESearchCase::IgnoreCase))
							{
								const FString Ck = FString::Printf(TEXT("%d.%c"), SlotAst.SlotIndex, CompChars[FMath::Clamp(SlotAst.ComponentOffset, 0, 3)]);
								if (!CbSlotParamNames.Contains(Ck)) CbSlotParamNames.Add(Ck, TEXT("SelectionColor.a"));
							}
						}
						ParsedAsts.Add(MoveTemp(SlotAst));
					}
					if (bPreshaderFloatIndexed)
					{
						auto HealNodeRec = [&](auto& Self, FPreshaderAstNode& N) -> void
						{
							if ((N.Op == TEXT("ScalarParam") || N.Op == TEXT("VectorParam")) && !N.ParamName.IsEmpty())
							{
								if (const FLinearColor* HV = HealedParamVals.Find(N.Op + TEXT("|") + N.ParamName.ToLower()))
									N.ConstValue = *HV;
							}
							for (FPreshaderAstNode& Child : N.Args)
								Self(Self, Child);
						};
						for (FPreshaderSlotAst& S : ParsedAsts)
							for (FPreshaderAstNode& Child : S.Root.Args)
								HealNodeRec(HealNodeRec, Child);
					}
					for (FPreshaderSlotAst& SlotAst : ParsedAsts)
					{
						if (SlotAst.bIsScalar)
							PreshaderScalarLanes.Add(SlotAst.SlotIndex * 4 + FMath::Clamp(SlotAst.ComponentOffset, 0, 3), MoveTemp(SlotAst));
						else
						{
							TArray<FPreshaderSlotAst>& VecArr = PreshaderVectorSlots.FindOrAdd(SlotAst.SlotIndex);
							bool bDupOffset = false;
							for (const FPreshaderSlotAst& Existing : VecArr)
							{
								if (Existing.ComponentOffset == SlotAst.ComponentOffset) { bDupOffset = true; break; }
							}
							if (!bDupOffset)
								VecArr.Add(MoveTemp(SlotAst));
						}
					}
					for (const auto& Pair : PreshaderVectorSlots)
					{
						for (const FPreshaderSlotAst& S : Pair.Value)
						{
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
				}

				// Detect parameter names bound to multiple CB slots/AST nodes with differing values.
				// UE merges duplicate ParameterNames into one value, so colliding slots emit unnamed Constants.
				{
					TMap<FString, float> SeenScalarVals;
					TMap<FString, FLinearColor> SeenVectorVals;
					auto IsSelColorName = [](const FString& Name) -> bool
					{
						return Name.Equals(TEXT("SelectionColor"), ESearchCase::IgnoreCase) ||
							Name.Equals(TEXT("SelectionColor.a"), ESearchCase::IgnoreCase);
					};
					auto RecordScalarVal = [&](const FString& Name, float Val)
					{
						if (Name.IsEmpty() || IsSelColorName(Name)) return;
						const FString Key = Name.ToLower();
						if (const float* Prev = SeenScalarVals.Find(Key))
						{
							if (!FMath::IsNearlyEqual(*Prev, Val, 1e-5f))
								CollidingScalarParamNames.Add(Key);
						}
						else
						{
							SeenScalarVals.Add(Key, Val);
						}
					};
					auto RecordVectorVal = [&](const FString& Name, const FLinearColor& Val)
					{
						if (Name.IsEmpty() || IsSelColorName(Name)) return;
						const FString Key = Name.ToLower();
						if (const FLinearColor* Prev = SeenVectorVals.Find(Key))
						{
							if (!FMath::IsNearlyEqual(Prev->R, Val.R, 1e-5f) ||
								!FMath::IsNearlyEqual(Prev->G, Val.G, 1e-5f) ||
								!FMath::IsNearlyEqual(Prev->B, Val.B, 1e-5f) ||
								!FMath::IsNearlyEqual(Prev->A, Val.A, 1e-5f))
								CollidingVectorParamNames.Add(Key);
						}
						else
						{
							SeenVectorVals.Add(Key, Val);
						}
					};
					auto ScanAstImpl = [&](auto& Self, const FPreshaderAstNode& Node) -> void
					{
						if (Node.Op == TEXT("ScalarParam") && !Node.ParamName.IsEmpty())
							RecordScalarVal(Node.ParamName, Node.ConstValue.R);
						else if (Node.Op == TEXT("VectorParam") && !Node.ParamName.IsEmpty())
							RecordVectorVal(Node.ParamName, Node.ConstValue);
						for (const FPreshaderAstNode& Child : Node.Args)
							Self(Self, Child);
					};
					for (const auto& Pair : PreshaderScalarLanes)
					{
						if (Pair.Value.Root.Op == TEXT("ScalarParam") && !Pair.Value.Root.ParamName.IsEmpty())
							RecordScalarVal(Pair.Value.Root.ParamName, Pair.Value.EvaluatedValue.R);
						else
							ScanAstImpl(ScanAstImpl, Pair.Value.Root);
					}
					for (const auto& Pair : PreshaderVectorSlots)
					{
						for (const FPreshaderSlotAst& S : Pair.Value)
						{
							if (S.Root.Op == TEXT("VectorParam") && !S.Root.ParamName.IsEmpty())
								RecordVectorVal(S.Root.ParamName, S.EvaluatedValue);
							else
								ScanAstImpl(ScanAstImpl, S.Root);
						}
					}
					for (const auto& Pair : CbSlotParamNames)
					{
						const FString& Key = Pair.Key;
						const FString& Name = Pair.Value;
						int32 DotIdx = INDEX_NONE;
						if (Key.FindChar(TEXT('.'), DotIdx))
						{
							const int32 Slot = FCString::Atoi(*Key.Left(DotIdx));
							const TCHAR Ch = (DotIdx + 1 < Key.Len()) ? Key[DotIdx + 1] : TEXT('x');
							if (EvaluatedCbSlots.IsValidIndex(Slot))
							{
								const FString WholeKey = FString::Printf(TEXT("%d"), Slot);
								if (const FString* WholeName = CbSlotParamNames.Find(WholeKey); WholeName && WholeName->Equals(Name, ESearchCase::IgnoreCase))
									continue;
								const FLinearColor& C = EvaluatedCbSlots[Slot];
								const float V = (Ch == TEXT('y')) ? C.G : (Ch == TEXT('z')) ? C.B : (Ch == TEXT('w')) ? C.A : C.R;
								RecordScalarVal(Name, V);
							}
						}
						else
						{
							const int32 Slot = FCString::Atoi(*Key);
							if (EvaluatedCbSlots.IsValidIndex(Slot))
								RecordVectorVal(Name, EvaluatedCbSlots[Slot]);
						}
					}
				}

				const TArray<TSharedPtr<FJsonValue>>* OrderedScalars = nullptr;
				if (MatObj->TryGetArrayField(TEXT("OrderedScalarParams"), OrderedScalars) && OrderedScalars && OrderedScalars->Num() > 0)
				{
					int32 OrderIdx = 0;
					for (const TSharedPtr<FJsonValue>& V : *OrderedScalars)
					{
						if (const TSharedPtr<FJsonObject> Obj = V->AsObject(); Obj.IsValid())
						{
							const FString Key = Obj->GetStringField(TEXT("Name"));
							const float Val = static_cast<float>(Obj->GetNumberField(TEXT("Value")));
							ScalarParams.Add(TPair<FString, float>(Key, Val));
							ScalarSortPriorities.FindOrAdd(Key.ToLower()) = OrderIdx++;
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
					int32 OrderIdx = 0;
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
								VectorSortPriorities.FindOrAdd(Key.ToLower()) = OrderIdx++;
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
				if (CurrentOpCode == TEXT("dp2") || (CurrentOpCode.StartsWith(TEXT("sample")) && !CurrentIsTex3DOrCube))
				{
					Eff = Swizzle.Left(2);
				}
				else if (CurrentOpCode == TEXT("dp3") || (CurrentOpCode.StartsWith(TEXT("sample")) && CurrentIsTex3DOrCube))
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

				// VectorParameter / TextureSample / ParticleColor / VertexColor expose A on a separate pin,
				// so requesting .w alongside RGB channels (e.g. "yzw" from a packed cb slot) must append pin "A"
				// instead of silently truncating the vector width!
				if (bHasRgbaPins && A != 0 && Src.NumChannels == 3 && !Src.OutputPin.Equals(TEXT("A"), ESearchCase::IgnoreCase))
				{
					FExprPin RgbPart;
					const uint32 RgbCount = R + G + B;
					if (RgbCount > 0)
					{
						if (RgbCount == 3)
						{
							RgbPart = Src;
						}
						else
						{
							const int32 Dm = FMath::Max(0, Src.Depth - 1);
							UMaterialExpressionComponentMask* Mask = Spawn<UMaterialExpressionComponentMask>(Dm);
							if (Mask)
							{
								Mask->R = R; Mask->G = G; Mask->B = B; Mask->A = 0;
								ConnectSmart(Src.Expr, Src.OutputPin, Mask, TEXT(""));
								RgbPart = { Mask, TEXT(""), static_cast<int32>(RgbCount), Dm, false };
							}
						}
					}
					FExprPin AlphaPart = { Src.Expr, TEXT("A"), 1, Src.Depth, false };
					if (!RgbPart.IsValid()) return AlphaPart;
					const int32 Da = FMath::Max(0, FMath::Min(RgbPart.Depth, AlphaPart.Depth) - 1);
					UMaterialExpressionAppendVector* App = Spawn<UMaterialExpressionAppendVector>(Da);
					if (App)
					{
						ConnectSmart(RgbPart.Expr, RgbPart.OutputPin, App, TEXT("A"));
						ConnectSmart(AlphaPart.Expr, AlphaPart.OutputPin, App, TEXT("B"));
						return { App, TEXT(""), RgbPart.NumChannels + 1, Da, false };
					}
				}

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

		FExprPin WrapNormalMapToRaw01(const UMaterialExpressionTextureSample* TexNode, const FExprPin& Pin, int32 D)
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
			ClearTrackedRegMap(PixelDepthOffsetPins, Base, Mask);
			ClearTrackedRegMap(SceneDepthDiffOffsetPins, Base, Mask);
			ClearTrackedRegMap(SceneDepthDivFadeArgs, Base, Mask);
			ClearTrackedRegMap(SceneDepthDivFadeOffsets, Base, Mask);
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
						if (Extra.IsValid() && !Extra.bIsBoilerplate && Extra.NumChannels > 1) Extra = ApplyMask(Extra, TEXT("x"), true);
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
						if (Extra.IsValid() && !Extra.bIsBoilerplate && Extra.NumChannels > 1) Extra = ApplyMask(Extra, TEXT("x"), true);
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
				if (LanePin.IsValid() && !LanePin.bIsBoilerplate && LanePin.NumChannels > 1) LanePin = ApplyMask(LanePin, TEXT("x"), true);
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
					if (*Sem == EInputSemantic::Boilerplate || *Sem == EInputSemantic::IndirectIrradiance || *Sem == EInputSemantic::SvPosition)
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
						if (Eff.IsEmpty()) Eff = TEXT("xyzw");
						bool bAllW = true;
						for (int32 k = 0; k < Eff.Len(); ++k)
						{
							if (Eff[k] != TEXT('w')) { bAllW = false; break; }
						}
						if (bAllW)
							Result = { PC, TEXT("A"), 1, 3, false };
						else if (Eff.Equals(TEXT("xyz")))
							Result = { PC, TEXT("RGB"), 3, 3, false };
						else if (Eff.Equals(TEXT("xyzw")))
							Result = CombinePins({ PC, TEXT("RGB"), 3, 3, false }, { PC, TEXT("A"), 1, 3, false });
						else if (Eff.Contains(TEXT("w")))
						{
							FExprPin Acc;
							for (int32 k = 0; k < Eff.Len(); ++k)
							{
								const TCHAR Ch = Eff[k];
								FExprPin Lane = (Ch == TEXT('w'))
									? FExprPin{ PC, TEXT("A"), 1, 3, false }
									: ApplyMask({ PC, TEXT("RGB"), 3, 3, false }, FString::Chr(Ch), true);
								Acc = (k == 0) ? Lane : CombinePins(Acc, Lane);
							}
							Result = Acc;
						}
						else
							Result = ApplyMask({ PC, TEXT("RGB"), 3, 3, false }, Eff, true);
					}
					else if (*Sem == EInputSemantic::VertexColor)
					{
						if (!CachedVertexColor) CachedVertexColor = Spawn<UMaterialExpressionVertexColor>(7);
						FString Eff = ComputeEffectiveSwizzle(Swizzle.IsEmpty() ? TEXT("xyzw") : Swizzle, false);
						if (Eff.IsEmpty()) Eff = TEXT("xyzw");
						bool bAllW = true;
						for (int32 k = 0; k < Eff.Len(); ++k)
						{
							if (Eff[k] != TEXT('w')) { bAllW = false; break; }
						}
						if (bAllW)
							Result = { CachedVertexColor, TEXT("A"), 1, 7, false };
						else if (Eff.Equals(TEXT("xyz")))
							Result = { CachedVertexColor, TEXT(""), 3, 7, false };
						else if (Eff.Equals(TEXT("xyzw")))
							Result = CombinePins({ CachedVertexColor, TEXT(""), 3, 7, false }, { CachedVertexColor, TEXT("A"), 1, 7, false });
						else if (Eff.Contains(TEXT("w")))
						{
							FExprPin Acc;
							for (int32 k = 0; k < Eff.Len(); ++k)
							{
								const TCHAR Ch = Eff[k];
								FExprPin Lane = (Ch == TEXT('w'))
									? FExprPin{ CachedVertexColor, TEXT("A"), 1, 7, false }
									: ApplyMask({ CachedVertexColor, TEXT(""), 3, 7, false }, FString::Chr(Ch), true);
								Acc = (k == 0) ? Lane : CombinePins(Acc, Lane);
							}
							Result = Acc;
						}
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
					else if (*Sem == EInputSemantic::InstancedPerInstanceData)
					{
						FString Eff = ComputeEffectiveSwizzle(Swizzle.IsEmpty() ? TEXT("xy") : Swizzle, false);
						if (Eff.Equals(TEXT("x")))
							Result = { Spawn<UMaterialExpressionPerInstanceRandom>(7), TEXT(""), 1, 7, false };
						else if (Eff.Equals(TEXT("y")))
							Result = { Spawn<UMaterialExpressionPerInstanceFadeAmount>(7), TEXT(""), 1, 7, false };
						else
							Result = MakeConst(0.0f, 7);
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
					else if (Base.Equals(ViewCbPrefix + TEXT("[142]")) && Eff.Equals(TEXT("x")))
					{
						UMaterialExpressionViewProperty* NearProp = Spawn<UMaterialExpressionViewProperty>(7);
						if (NearProp) NearProp->Property = MEVP_NearPlane;
						Result = { NearProp, TEXT(""), 1, 7, false };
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
						if (bInVertexShader)
						{
							// View.PreViewTranslation == CameraRelativeWorldPosition - AbsoluteWorldPosition
							// (non-zero in camera-relative VS expressions such as RotateAboutAxis pivots in M_M_DevilRock_BackPack).
							UMaterialExpressionWorldPosition* WpRel = Spawn<UMaterialExpressionWorldPosition>(8);
							if (WpRel) WpRel->WorldPositionShaderOffset = WPT_CameraRelative;
							UMaterialExpressionWorldPosition* WpAbs = Spawn<UMaterialExpressionWorldPosition>(8);
							if (WpAbs) WpAbs->WorldPositionShaderOffset = WPT_Default;
							UMaterialExpressionSubtract* Pvt = Spawn<UMaterialExpressionSubtract>(7);
							ConnectSmart(WpRel, TEXT(""), Pvt, TEXT("A"));
							ConnectSmart(WpAbs, TEXT(""), Pvt, TEXT("B"));
							Result = ApplyMask({ Pvt, TEXT(""), 3, 7, false }, Eff, true);
						}
						else if (Eff.Len() == 1)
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
					else if (bIsRvtOutputShader && Base.Equals(ViewCbPrefix + TEXT("[223]")))
					{
						// Neutral virtual texture LOD / feedback scale during material evaluation
						Result = (Eff.Len() == 1) ? MakeConst(1.0f, 7) : MakeConstVec(1.0f, 1.0f, 1.0f, 1.0f, Eff.Len(), 7);
					}
					else if (bIsRvtOutputShader && Base.Equals(ViewCbPrefix + TEXT("[225]")))
					{
						// Neutral virtual texture debug overlay weight (0 = real terrain color)
						Result = (Eff.Len() == 1) ? MakeConst(0.0f, 7) : MakeConstVec(0.0f, 0.0f, 0.0f, 0.0f, Eff.Len(), 7);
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
						((!bIsUe51SlateCb && (Base.Equals(ViewCbPrefix + TEXT("[1]")) || Base.Equals(ViewCbPrefix + TEXT("[3]")) ||
						  (!ViewCbPrefix.Equals(TEXT("cb0")) && !MaterialCbPrefix.Equals(TEXT("cb0")) &&
						   (Base.Equals(TEXT("cb0[1]")) || Base.Equals(TEXT("cb0[3]")))))) ||
						 (bIsUe51SlateCb && (Base.Equals(ViewCbPrefix + TEXT("[2]")) || Base.Equals(ViewCbPrefix + TEXT("[5]")) ||
						  (!ViewCbPrefix.Equals(TEXT("cb0")) && !MaterialCbPrefix.Equals(TEXT("cb0")) &&
						   (Base.Equals(TEXT("cb0[2]")) || Base.Equals(TEXT("cb0[5]"))))))))
					{
						// SlateElementPixelShader View/Slate uniform block:
						//   UE4/5.0: cb[1]=(InvGamma=1,InvDispGamma=1,1,Contrast=1), cb[3].x=ShaderFlags(0)
						//   UE5.1+:  cb[2]=(InvGamma=1,InvDispGamma=1,1,Contrast=1), cb[5].x=ShaderFlags(0)
						const bool bIsFlags = Base.EndsWith(bIsUe51SlateCb ? TEXT("[5]") : TEXT("[3]"));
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
							else if ((PrimSlotIdx >= 0 && PrimSlotIdx <= 2 || PrimSlotIdx >= 6 && PrimSlotIdx <= 8) && Eff.Len() >= 1)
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
								const bool bSkipDecalXf = (Material && Material->MaterialDomain == MD_DeferredDecal);
								UMaterialExpressionTransform* Xf = bSkipDecalXf ? nullptr : Spawn<UMaterialExpressionTransform>(7);
								if (Xf)
								{
									Xf->TransformSourceType = bWorldToLocal ? TRANSFORMSOURCE_World : TRANSFORMSOURCE_Local;
									Xf->TransformType = bWorldToLocal ? TRANSFORM_Local : TRANSFORM_World;
									ConnectSmart(Basis, TEXT(""), Xf, TEXT(""));
								}
								FExprPin BasisPin = { Xf ? static_cast<UMaterialExpression*>(Xf) : static_cast<UMaterialExpression*>(Basis), TEXT(""), 3, 7, false };
								Result = ApplyMask(BasisPin, Eff, true);
							}
							else if (PrimSlotIdx == 9 && Eff == TEXT("w"))
							{
								Result = MakeConst(1.0f, 8);
							}
							else if (PrimSlotIdx == 9 && Eff.Len() >= 1)
							{
								if (!CachedObjectPos.IsValid())
								{
									UMaterialExpressionObjectPositionWS* ObjPos = Spawn<UMaterialExpressionObjectPositionWS>(8);
									CachedObjectPos = MakeDemotedWS(ObjPos, 7);
								}
								UMaterialExpressionMultiply* Neg = Spawn<UMaterialExpressionMultiply>(7);
								if (Neg)
								{
									Neg->ConstB = -1.0f;
									ConnectSmart(CachedObjectPos.Expr, CachedObjectPos.OutputPin, Neg, TEXT("A"));
								}
								const bool bSkipDecalXf = (Material && Material->MaterialDomain == MD_DeferredDecal);
								UMaterialExpressionTransform* Xf = bSkipDecalXf ? nullptr : Spawn<UMaterialExpressionTransform>(6);
								if (Xf)
								{
									Xf->TransformSourceType = TRANSFORMSOURCE_World;
									Xf->TransformType = TRANSFORM_Local;
									ConnectSmart(Neg, TEXT(""), Xf, TEXT(""));
								}
								FExprPin OrigPin = { Xf ? static_cast<UMaterialExpression*>(Xf) : static_cast<UMaterialExpression*>(Neg), TEXT(""), 3, 6, false };
								Result = ApplyMask(OrigPin, Eff, true);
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
							const TArray<FPreshaderSlotAst>* VecArrAtSlot = PreshaderVectorSlots.Find(SlotIdx);
							const bool bHasPreshaderVector = VecArrAtSlot && VecArrAtSlot->Num() > 0;
							const bool bHasMultiPreshaderVector = VecArrAtSlot && VecArrAtSlot->Num() > 1;
							const bool bIsPackedScalarSlot = bHasPreshaderScalar || bHasMultiPreshaderVector ||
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
									if (CollidingScalarParamNames.Contains(Ast.ParamName.ToLower()))
										return MakeConst(Ast.ConstValue.R, 6);
									const FString PKey = TEXT("AST_S|") + Ast.ParamName;
									if (FExprPin* CachedP = ParamCache.Find(PKey)) return *CachedP;
									UMaterialExpressionScalarParameter* P = Spawn<UMaterialExpressionScalarParameter>(6);
									if (P) { P->ParameterName = FName(*Ast.ParamName); P->DefaultValue = Ast.ConstValue.R; ApplyScalarParamMeta(P, Ast.ParamName); }
									FExprPin OutP = { P, TEXT(""), 1, 6, false, false };
									ParamCache.Add(PKey, OutP);
									return OutP;
								}
								if (Ast.Op == TEXT("VectorParam") && !Ast.ParamName.IsEmpty())
								{
									if (CollidingVectorParamNames.Contains(Ast.ParamName.ToLower()))
										return MakeVectorConstantPin(Ast.ConstValue, 4, 6);
									const FString PKey = TEXT("AST_V|") + Ast.ParamName;
									if (FExprPin* CachedP = ParamCache.Find(PKey)) return *CachedP;
									UMaterialExpressionVectorParameter* P = Spawn<UMaterialExpressionVectorParameter>(6);
									if (P) { P->ParameterName = FName(*Ast.ParamName); P->DefaultValue = Ast.ConstValue; ApplyVectorParamMeta(P, Ast.ParamName); }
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
									const bool bIsUe5Append = EngineVersionStr.Contains(TEXT("UE5_")) || Ast.AppendComponentsA <= 0;
									FExprPin A = Self(Self, Ast.Args[0]);
									FExprPin B = Self(Self, Ast.Args[1]);
									if (A.IsValid() && B.IsValid())
									{
										if (bIsUe5Append && Ast.Args[1].Op == TEXT("Const") &&
										    !FMath::IsNearlyZero(Ast.Args[1].ConstValue.R) &&
										    FMath::IsNearlyZero(Ast.Args[1].ConstValue.G) &&
										    FMath::IsNearlyZero(Ast.Args[1].ConstValue.B) &&
										    FMath::IsNearlyZero(Ast.Args[1].ConstValue.A))
										{
											B = MakeConst(Ast.Args[1].ConstValue.R, 6);
										}
										if (!bIsUe5Append && A.NumChannels > Ast.AppendComponentsA && Ast.AppendComponentsA >= 1 && Ast.AppendComponentsA <= 3)
										{
											static const TCHAR* Masks[] = { TEXT("x"), TEXT("xy"), TEXT("xyz") };
											A = ApplyMask(A, Masks[Ast.AppendComponentsA - 1], true);
										}
										else if (!bIsUe5Append && A.NumChannels < Ast.AppendComponentsA && Ast.AppendComponentsA >= 2 && Ast.AppendComponentsA <= 3)
										{
											if (Ast.Args[0].Op == TEXT("Const"))
											{
												A = MakeVectorConstantPin(Ast.Args[0].ConstValue, Ast.AppendComponentsA, 6);
											}
											else
											{
												FExprPin Pad = A;
												for (int32 pc = A.NumChannels; pc < Ast.AppendComponentsA; ++pc)
													Pad = CombinePins(Pad, A.NumChannels == 1 ? A : ApplyMask(A, TEXT("x"), true));
												A = Pad;
											}
										}
										return CombinePins(A, B);
									}
									return A.IsValid() ? A : B;
								}
								if ((Ast.Op == TEXT("Add") || Ast.Op == TEXT("Sub") || Ast.Op == TEXT("Mul") ||
									 Ast.Op == TEXT("Div") || Ast.Op == TEXT("Max") || Ast.Op == TEXT("Min") ||
									 Ast.Op == TEXT("Dot") || Ast.Op == TEXT("Cross") || Ast.Op == TEXT("Fmod") ||
									 Ast.Op == TEXT("Pow")) && Ast.Args.Num() >= 2)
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
									if (Ast.Op == TEXT("Cross"))
									{
										UMaterialExpressionCrossProduct* Node = Spawn<UMaterialExpressionCrossProduct>(D);
										ConnectSmart(A.Expr, A.OutputPin, Node, TEXT("A"));
										ConnectSmart(B.Expr, B.OutputPin, Node, TEXT("B"));
										return { Node, TEXT(""), 3, D, false };
									}
									if (Ast.Op == TEXT("Fmod"))
									{
										UMaterialExpressionFmod* Node = Spawn<UMaterialExpressionFmod>(D);
										ConnectSmart(A.Expr, A.OutputPin, Node, TEXT("A"));
										ConnectSmart(B.Expr, B.OutputPin, Node, TEXT("B"));
										return { Node, TEXT(""), FMath::Max(A.NumChannels, B.NumChannels), D, false };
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
									if (Ast.Op == TEXT("Rcp"))
									{
										UMaterialExpressionDivide* N = Spawn<UMaterialExpressionDivide>(D);
										FExprPin One = MakeConst(1.0f, D + 1);
										ConnectSmart(One.Expr, One.OutputPin, N, TEXT("A"));
										ConnectSmart(A.Expr, A.OutputPin, N, TEXT("B"));
										return { N, TEXT(""), A.NumChannels, D, false };
									}
									if (Ast.Op == TEXT("Rsqrt"))
									{
										UMaterialExpressionSquareRoot* Sq = Spawn<UMaterialExpressionSquareRoot>(D + 1);
										ConnectSmart(A.Expr, A.OutputPin, Sq, TEXT(""));
										UMaterialExpressionDivide* N = Spawn<UMaterialExpressionDivide>(D);
										FExprPin One = MakeConst(1.0f, D + 1);
										ConnectSmart(One.Expr, One.OutputPin, N, TEXT("A"));
										ConnectSmart(Sq, TEXT(""), N, TEXT("B"));
										return { N, TEXT(""), A.NumChannels, D, false };
									}
									if (Ast.Op == TEXT("Length"))
									{
										UMaterialExpressionDotProduct* Dp = Spawn<UMaterialExpressionDotProduct>(D + 1);
										ConnectSmart(A.Expr, A.OutputPin, Dp, TEXT("A"));
										ConnectSmart(A.Expr, A.OutputPin, Dp, TEXT("B"));
										UMaterialExpressionSquareRoot* Sq = Spawn<UMaterialExpressionSquareRoot>(D);
										ConnectSmart(Dp, TEXT(""), Sq, TEXT(""));
										return { Sq, TEXT(""), 1, D, false };
									}
									if (Ast.Op == TEXT("Exp2"))
									{
										UMaterialExpressionPower* N = Spawn<UMaterialExpressionPower>(D);
										FExprPin Two = MakeConst(2.0f, D + 1);
										ConnectSmart(Two.Expr, Two.OutputPin, N, TEXT("Base"));
										ConnectSmart(A.Expr, A.OutputPin, N, TEXT("Exp"));
										return { N, TEXT(""), A.NumChannels, D, false };
									}
									if (Ast.Op == TEXT("Log2"))
									{
										UMaterialExpressionLogarithm2* N = Spawn<UMaterialExpressionLogarithm2>(D);
										ConnectSmart(A.Expr, A.OutputPin, N, TEXT("X"));
										return { N, TEXT(""), A.NumChannels, D, false };
									}
									UMaterialExpression* Node = nullptr;
									if (Ast.Op == TEXT("Saturate")) Node = Spawn<UMaterialExpressionSaturate>(D);
									else if (Ast.Op == TEXT("Abs")) Node = Spawn<UMaterialExpressionAbs>(D);
									else if (Ast.Op == TEXT("Ceil")) Node = Spawn<UMaterialExpressionCeil>(D);
									else if (Ast.Op == TEXT("Floor")) Node = Spawn<UMaterialExpressionFloor>(D);
									else if (Ast.Op == TEXT("Frac") || Ast.Op == TEXT("Fractional")) Node = Spawn<UMaterialExpressionFrac>(D);
									else if (Ast.Op == TEXT("Round")) Node = Spawn<UMaterialExpressionRound>(D);
									else if (Ast.Op == TEXT("Trunc") || Ast.Op == TEXT("Truncate")) Node = Spawn<UMaterialExpressionTruncate>(D);
									else if (Ast.Op == TEXT("Sqrt") || Ast.Op == TEXT("SquareRoot")) Node = Spawn<UMaterialExpressionSquareRoot>(D);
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
									else if (SlotAst->Root.Op == TEXT("ScalarParam") && !SlotAst->Root.ParamName.IsEmpty() &&
										CollidingScalarParamNames.Contains(SlotAst->Root.ParamName.ToLower()))
									{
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
								if (const TArray<FPreshaderSlotAst>* VecArr = PreshaderVectorSlots.Find(InSlot))
								{
									const FPreshaderSlotAst* VecAst = nullptr;
									for (const FPreshaderSlotAst& Cand : *VecArr)
									{
										if (CompOff >= Cand.ComponentOffset && CompOff < Cand.ComponentOffset + FMath::Max(1, Cand.ComponentCount))
										{
											VecAst = &Cand;
											break;
										}
									}
									if (!VecAst && VecArr->Num() == 1)
										VecAst = &(*VecArr)[0];
									if (VecAst)
									{
										const int32 VecCacheKey = InSlot * 4 + FMath::Clamp(VecAst->ComponentOffset, 0, 3);
										FExprPin VPin;
										if (FExprPin* CachedV = PreshaderVectorExprCache.Find(VecCacheKey)) VPin = *CachedV;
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
												if (CollidingVectorParamNames.Contains(VecAst->Root.ParamName.ToLower()))
												{
													VPin = MakeVectorConstantPin(VecAst->EvaluatedValue, 4, 6);
												}
												else
												{
													const FString PKey = TEXT("AST_V_RAW|") + VecAst->Root.ParamName;
													if (FExprPin* C = ParamCache.Find(PKey)) VPin = *C;
													else
													{
														UMaterialExpressionVectorParameter* P = Spawn<UMaterialExpressionVectorParameter>(6);
														if (P) { P->ParameterName = FName(*VecAst->Root.ParamName); P->DefaultValue = VecAst->Root.ConstValue; ApplyVectorParamMeta(P, VecAst->Root.ParamName); }
														VPin = { P, TEXT("RGB"), 3, 6, false, false };
														ParamCache.Add(PKey, VPin);
													}
												}
											}
											else
											{
												VPin = BuildPreshaderNode(VecAst->Root);
											}
											PreshaderVectorExprCache.Add(VecCacheKey, VPin);
										}
										static const TCHAR* LaneChars[] = { TEXT("x"), TEXT("y"), TEXT("z"), TEXT("w") };
										FExprPin OutLane;
										const int32 AdjComp = CompOff - VecAst->ComponentOffset;
										if (VPin.bIsSelectionColor || VPin.bIsBoilerplate) OutLane = VPin;
										else if (AdjComp < 0) OutLane = MakeConst(0.0f, 6);
										else if (Cast<UMaterialExpressionVectorParameter>(VPin.Expr) && AdjComp == 3) OutLane = { VPin.Expr, TEXT("A"), 1, VPin.Depth, false };
										else OutLane = ApplyMask(VPin, LaneChars[FMath::Clamp(AdjComp, 0, 3)], true);
										PreshaderScalarExprCache.Add(Key, OutLane);
										return OutLane;
									}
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
								bool bFromWholeName = false;
								if (const FString* FoundComp = CbSlotParamNames.Find(FString::Printf(TEXT("%d.%c"), InSlot, CompChar)))
									ExactName = *FoundComp;
								else if (const FString* FoundWhole = CbSlotParamNames.Find(FString::Printf(TEXT("%d"), InSlot)))
								{
									ExactName = *FoundWhole;
									bFromWholeName = true;
								}

								if (ExactName.Equals(TEXT("SelectionColor"), ESearchCase::IgnoreCase) ||
									ExactName.Equals(TEXT("SelectionColor.a"), ESearchCase::IgnoreCase))
								{
									FExprPin SelPin = { MakeConst(0.0f, 6).Expr, TEXT(""), 1, 6, false, true };
									ParamCache.Add(LaneKey, SelPin);
									return SelPin;
								}

								FExprPin OutScalar;
								if (!ExactName.IsEmpty())
								{
									float DefaultVal = 0.0f;
									if (EvaluatedCbSlots.IsValidIndex(InSlot))
									{
										const FLinearColor& SlotVal = EvaluatedCbSlots[InSlot];
										DefaultVal = (CompOff == 1) ? SlotVal.G : (CompOff == 2) ? SlotVal.B : (CompOff == 3) ? SlotVal.A : SlotVal.R;
									}
									else
									{
										for (const auto& SP : ScalarParams)
										{
											if (SP.Key.Equals(ExactName, ESearchCase::IgnoreCase))
											{
												DefaultVal = SP.Value;
												break;
											}
										}
									}
									const bool bCollides = bFromWholeName
										? CollidingVectorParamNames.Contains(ExactName.ToLower())
										: CollidingScalarParamNames.Contains(ExactName.ToLower());
									if (bCollides)
									{
										OutScalar = MakeConst(DefaultVal, 6);
									}
									else
									{
										UMaterialExpressionScalarParameter* Param = Spawn<UMaterialExpressionScalarParameter>(6);
										if (Param) { Param->ParameterName = FName(*ExactName); Param->DefaultValue = DefaultVal; ApplyScalarParamMeta(Param, ExactName); }
										OutScalar = { Param, TEXT(""), 1, 6, false, false };
									}
								}
								else if (EvaluatedCbSlots.IsValidIndex(InSlot))
								{
									// Unnamed CB slot (not an MI-changeable parameter in material.json): emit a plain unnamed Constant.
									const FLinearColor& SlotVal = EvaluatedCbSlots[InSlot];
									const float ExactFloat = (CompOff == 1) ? SlotVal.G : (CompOff == 2) ? SlotVal.B : (CompOff == 3) ? SlotVal.A : SlotVal.R;
									OutScalar = MakeConst(ExactFloat, 6);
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

								if (const TArray<FPreshaderSlotAst>* VecArr = PreshaderVectorSlots.Find(InSlot))
								{
									if (VecArr->Num() > 1)
									{
										FExprPin Acc = ResolvePreshaderScalarLane(InSlot, 0);
										if (!Acc.IsValid() && !Acc.bIsSelectionColor) Acc = MakeConst(0.0f, 6);
										for (int32 lane = 1; lane < 4; ++lane)
										{
											FExprPin Next = ResolvePreshaderScalarLane(InSlot, lane);
											if (!Next.IsValid() && !Next.bIsSelectionColor) Next = MakeConst(0.0f, 6);
											const bool bAnySel = Acc.bIsSelectionColor || Next.bIsSelectionColor;
											Acc = CombinePins(Acc, Next);
											Acc.bIsSelectionColor = bAnySel;
										}
										ParamCache.Add(VecKey, Acc);
										return Acc;
									}
									if (VecArr->Num() == 1)
									{
										const FPreshaderSlotAst* VecAst = &(*VecArr)[0];
										const int32 VecCacheKey = InSlot * 4 + FMath::Clamp(VecAst->ComponentOffset, 0, 3);
										FExprPin PreVec;
										if (FExprPin* CachedPre = PreshaderVectorExprCache.Find(VecCacheKey))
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
												if (CollidingVectorParamNames.Contains(VecAst->Root.ParamName.ToLower()))
												{
													PreVec = MakeVectorConstantPin(VecAst->EvaluatedValue, 4, 6);
												}
												else
												{
													const FString PKey = TEXT("AST_V_RAW|") + VecAst->Root.ParamName;
													if (FExprPin* C = ParamCache.Find(PKey)) PreVec = *C;
													else
													{
														UMaterialExpressionVectorParameter* P = Spawn<UMaterialExpressionVectorParameter>(6);
														if (P) { P->ParameterName = FName(*VecAst->Root.ParamName); P->DefaultValue = VecAst->Root.ConstValue; ApplyVectorParamMeta(P, VecAst->Root.ParamName); }
														PreVec = { P, TEXT("RGB"), 3, 6, false, false };
														ParamCache.Add(PKey, PreVec);
													}
												}
											}
											else
											{
												PreVec = BuildPreshaderNode(VecAst->Root);
											}
											if (VecAst->ComponentOffset > 0 && PreVec.IsValid() && !PreVec.bIsSelectionColor && !PreVec.bIsBoilerplate)
											{
												FExprPin Padded = MakeConst(0.0f, 6);
												for (int32 pad = 1; pad < VecAst->ComponentOffset; ++pad)
													Padded = CombinePins(Padded, MakeConst(0.0f, 6));
												PreVec = CombinePins(Padded, PreVec);
											}
											PreshaderVectorExprCache.Add(VecCacheKey, PreVec);
										}
										if (PreVec.IsValid() || PreVec.bIsSelectionColor)
										{
											ParamCache.Add(VecKey, PreVec);
											return PreVec;
										}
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
								if (!ExactName.IsEmpty())
								{
									FLinearColor DefaultVal = FLinearColor::White;
									if (EvaluatedCbSlots.IsValidIndex(InSlot))
									{
										DefaultVal = EvaluatedCbSlots[InSlot];
									}
									else
									{
										for (const auto& VP : VectorParams)
										{
											if (VP.Key.Equals(ExactName, ESearchCase::IgnoreCase))
											{
												DefaultVal = VP.Value;
												break;
											}
										}
									}
									if (CollidingVectorParamNames.Contains(ExactName.ToLower()))
									{
										OutVec = MakeVectorConstantPin(DefaultVal, 4, 6);
									}
									else
									{
										UMaterialExpressionVectorParameter* Param = Spawn<UMaterialExpressionVectorParameter>(6);
										if (Param) { Param->ParameterName = FName(*ExactName); Param->DefaultValue = DefaultVal; ApplyVectorParamMeta(Param, ExactName); }
										OutVec = { Param, TEXT("RGB"), 3, 6, false, false };
									}
								}
								else if (EvaluatedCbSlots.IsValidIndex(InSlot))
								{
									// Unnamed CB vector (not an MI-changeable parameter in material.json): emit a plain unnamed Constant4Vector.
									OutVec = MakeVectorConstantPin(EvaluatedCbSlots[InSlot], 4, 6);
								}
								else
								{
									OutVec.bIsBoilerplate = true;
									return OutVec;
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
										if (Cast<UMaterialExpressionVectorParameter>(VecPin.Expr))
											Result = { VecPin.Expr, TEXT("A"), 1, VecPin.Depth, false, false };
										else
											Result = ApplyMask(VecPin, Eff, true);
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
									if (Cast<UMaterialExpressionVectorParameter>(VecPin.Expr) || VecPin.NumChannels == 3)
										Result = VecPin;
									else
										Result = ApplyMask(VecPin, Eff, true);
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

		FExprPin ExtractTexSamplePin(UMaterialExpression* TexNode, const FString& DstMask, const FString& TexSwiz, int32 Depth)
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
			// Pass through safe-pow guards (ge r, 0, base; log/mul/exp; movc dst, r, 0, powVal) in both PS and VS
			if (PowCondRegs.Num() > 0 && Inst.Args.Num() >= 4)
			{
				bool bAllPowLanes = !CondEff.IsEmpty();
				for (int32 k = 0; k < CondEff.Len() && bAllPowLanes; ++k)
					bAllPowLanes &= PowCondRegs.Contains(FString::Printf(TEXT("%s.%c"), *CondBase, CondEff[k]));
				if (bAllPowLanes || PowCondRegs.Contains(Inst.Args[1]) || PowCondRegs.Contains(CondEffKey) || PowCondRegs.Contains(CondBase))
				{
					FExprPin FalseVal = ResolveOperand(Inst.Args[3]);
					if (FalseVal.IsValid())
					{
						OutPin = FalseVal;
						return true;
					}
				}
			}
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
				 Inst.OpCode != TEXT("ftou") && Inst.OpCode != TEXT("ineg") && Inst.OpCode != TEXT("round_z") &&
				 !Inst.OpCode.StartsWith(TEXT("deriv_rtx")) && !Inst.OpCode.StartsWith(TEXT("deriv_rty"))) || Inst.Args.Num() < 2)
			{
				return false;
			}

			if (Inst.OpCode == TEXT("itof"))
			{
				const bool bNegCmp = Inst.Args[1].StartsWith(TEXT("-"));
				const FString RawCmpArg = bNegCmp ? Inst.Args[1].Mid(1) : Inst.Args[1];
				FString CmpB, CmpSw;
				SplitRegSwizzle(RawCmpArg, CmpB, CmpSw);
				const FString CmpEff = ComputeEffectiveSwizzle(CmpSw, false);
				const FString CmpKey = CmpEff.IsEmpty() ? CmpB : FString::Printf(TEXT("%s.%s"), *CmpB, *CmpEff);
				FCompareCond* Cmp = CompareConds.Find(RawCmpArg);
				if (!Cmp) Cmp = CompareConds.Find(CmpKey);
				if (!Cmp && CmpEff.Len() >= 1) Cmp = CompareConds.Find(FString::Printf(TEXT("%s.%c"), *CmpB, CmpEff[0]));
				if (!Cmp) Cmp = CompareConds.Find(CmpB);
				if (Cmp)
				{
					// DXBC comparisons yield 0xFFFFFFFF (-1) for true and 0 for false.
					OutPin = EmitCompareIf(*Cmp, MakeConst(bNegCmp ? 1.0f : -1.0f, 7), MakeConst(0.0f, 7));
					return true;
				}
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
			else if (Inst.OpCode == TEXT("round_z"))
			{
				UMaterialExpressionTruncate* Trunc = Spawn<UMaterialExpressionTruncate>(D);
				if (!Trunc) return false;
				ConnectSmart(A.Expr, A.OutputPin, Trunc, TEXT(""));
				OutPin = { Trunc, TEXT(""), A.NumChannels, D, false };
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
				return false;
			}
			if (const TVal* Found = Map.Find(Base))
			{
				OutVal = *Found;
				return true;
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
					// Non-RVT shaders (e.g. TLM_SurfacePerPixelLighting forward light-grid buffer t3) also execute uint ld_indexable.
					if (RvtUniformDescs.Num() == 0)
						return false;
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
			if (bIsPropOp && !DstBase.StartsWith(TEXT("o"), ESearchCase::IgnoreCase))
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
					if (Idx == 0 && Material && Material->MaterialDomain == MD_UI)
					{
						int32 BrOpen = INDEX_NONE;
						if (Line.FindChar(TEXT('['), BrOpen))
						{
							const int32 Cb0Size = FCString::Atoi(*Line.Mid(BrOpen + 1));
							if (Cb0Size >= 6) bIsUe51SlateCb = true;
						}
					}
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
						else if (SemName.Equals(TEXT("ORIGINAL_POSITION"), ESearchCase::IgnoreCase))
						{
							bHasOriginalPositionSig = true;
							InputSemantics.Add(RegName, EInputSemantic::Boilerplate);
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
						else if (SemName.Equals(TEXT("TEXCOORD")) && (SemIdx == 8 || SemIdx == 9))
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
						else if (SemName.Equals(TEXT("TEXCOORD")) && SemIdx == 12)
						{
							InputSemantics.Add(RegName, EInputSemantic::IndirectIrradiance);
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
			PixelDepthOffsetPins.Empty();
			SceneDepthDiffOffsetPins.Empty();
			SceneDepthDivFadeArgs.Empty();
			SceneDepthDivFadeOffsets.Empty();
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
			CachedTwpWs = nullptr;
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
			bIsUe51SlateCb = false;
			SceneColorDecodeSqCount.Empty();
			bUsingInstancedMeshVf = false;
			CapturedPixelDepthOffsetPin = FExprPin();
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
			FString WaterWaveResource;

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
				// Also handles 2D XY-packed variant (e.g. M_Apollo_Roads_Master_1):
				//   add r0.xyz, r0.xyzx, cb0[47].xywx
				//   div r0.xy, r0.yxyy, r0.zzzz
				//   add r1.xyzw, r0.yxyx, -cb0[70].xyxy
				const bool bDivSvToTw = Inst.OpCode == TEXT("div") && Inst.Args.Num() >= 3 &&
					i > 0 && Insts[i - 1].OpCode == TEXT("add") && Insts[i - 1].Args.Num() >= 3 &&
					(Insts[i - 1].Args[1].Contains(ViewCbPrefix + TEXT("[47]")) || Insts[i - 1].Args[2].Contains(ViewCbPrefix + TEXT("[47]")));
				const bool bDivByPackedW = bDivSvToTw && Inst.Args[2].EndsWith(TEXT(".zzzz")) &&
					(Insts[i - 1].Args[1].EndsWith(TEXT(".xywx")) || Insts[i - 1].Args[2].EndsWith(TEXT(".xywx")));
				if (bDivSvToTw && (Inst.Args[2].EndsWith(TEXT(".wwww")) || bDivByPackedW))
				{
					FString Base, Swiz, S1Base, S1Swiz;
					SplitRegSwizzle(Inst.Args[0], Base, Swiz);
					SplitRegSwizzle(Inst.Args[1], S1Base, S1Swiz);
					const int32 OutLen = Swiz.IsEmpty() ? 3 : Swiz.Len();
					const FString NewTwpMask = (bDivByPackedW && S1Swiz.Len() >= OutLen) ? S1Swiz.Left(OutLen) : (Swiz.IsEmpty() ? TEXT("xyz") : Swiz);
					if (bDivByPackedW)
					{
						if (!CachedWorldPos) CachedWorldPos = Spawn<UMaterialExpressionWorldPosition>(8);
						FExprPin TwPin = MakeDemotedWS(CachedWorldPos, 7);
						TwPin = ApplyMask(TwPin, NewTwpMask, true);
						SetReg(Inst.Args[0], TwPin);
					}
					else
					{
						FExprPin Bp; Bp.bIsBoilerplate = true;
						SetReg(Inst.Args[0], Bp);
					}
					// Must assign AFTER SetReg, because SetReg clears TranslatedWorldPosReg when overwriting Base!
					TranslatedWorldPosReg = Base;
					TranslatedWorldPosMask = NewTwpMask;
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
						FString Eff70 = (TranslatedWorldPosMask.Len() < 3 && !Src1Swiz.IsEmpty())
							? RemapSwizzleThroughMask(ComputeEffectiveSwizzle(Src1Swiz, false), TranslatedWorldPosMask)
							: RemapSwizzleThroughMask(ComputeEffectiveSwizzle(S70, false), TranslatedWorldPosMask);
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
					// UE4 water indirection.xyz = first float4, count, mask depth.
					// UE5 packs two records per body and stores the start in waves.
					FString Resource, ResourceMask;
					SplitRegSwizzle(Inst.Args[3], Resource, ResourceMask);
					const bool bBody = Material && Material->MaterialDomain == MD_PostProcess &&
						i + 3 < Insts.Num() && Insts[i+1].OpCode == TEXT("ftoi") &&
						Insts[i+2].OpCode == TEXT("iadd") && Insts[i+2].Args.Num() >= 3 &&
						Insts[i+2].Args[2].Contains(TEXT("2, 4, 6")) &&
						Insts[i+3].OpCode == TEXT("ld_structured_indexable") && Insts[i+3].Args.Num() >= 4;
					if (bBody) SplitRegSwizzle(Insts[i+3].Args[3], WaterWaveResource, ResourceMask);
					if (bBody || (!WaterWaveResource.IsEmpty() && Resource == WaterWaveResource))
					{
						// View.WaterIndirection / View.WaterData structured buffers have no native non-custom UE5/UEFN node.
						// Emit safe zero-wave native constants (wavelength=1, amplitude=0 avoids div-by-zero NaNs).
						FExprPin CalmWater = MakeConstVec(0.0f, 0.0f, bBody ? 0.0f : 1.0f, 0.0f, bBody ? 3 : 4, 7);
						SetReg(Inst.Args[0], CalmWater);
						continue;
					}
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

					// A structured load selects source lanes by resource swizzle and
					// byte offset, independently of the destination register lanes.
					auto StoreMatrixRow = [&](FExprPin Row)
					{
						FString Resource, Swizzle;
						SplitRegSwizzle(Inst.Args[3], Resource, Swizzle);
						if (Swizzle.IsEmpty()) Swizzle = TEXT("xyzw");
						FString Channels;
						const FString Mask = CurrentDstMask.IsEmpty() ? FString(TEXT("xyzw")) : CurrentDstMask;
						for (int32 k = 0; k < Mask.Len(); ++k)
						{
							const int32 Lane = FMath::Clamp(SwizzleCharToIndex(Mask[k]), 0, Swizzle.Len() - 1);
							const int32 Component = ByteOffComp + SwizzleCharToIndex(Swizzle[Lane]);
							Channels += FString::Chr(TEXT("xyzw")[FMath::Clamp(Component, 0, 3)]);
						}
						if (Channels.Contains(TEXT("w"))) Row = CombinePins(Row, MakeConst(RowOff == 9 ? 1.0f : 0.0f, 7));
						SetReg(Inst.Args[0], ApplyMask(Row, Channels, true));
					};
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
						StoreMatrixRow(BasisPin);
					}
					else if (RowOff == 9)
					{
						// Inverse affine translation is -origin * inverse linear transform.
						auto* Origin = Spawn<UMaterialExpressionObjectPositionWS>(9);
						FExprPin Pos = MakeDemotedWS(Origin, 8);
						auto* Neg = Spawn<UMaterialExpressionMultiply>(7);
						Neg->ConstB = -1.0f;
						ConnectSmart(Pos.Expr, Pos.OutputPin, Neg, TEXT("A"));
						auto* Inverse = Spawn<UMaterialExpressionTransform>(6);
						Inverse->TransformSourceType = TRANSFORMSOURCE_World;
						Inverse->TransformType = TRANSFORM_Local;
						ConnectSmart(Neg, TEXT(""), Inverse, TEXT(""));
						StoreMatrixRow({ Inverse, TEXT(""), 3, 6, false });
					}
					else if (RowOff == 3 || RowOff == 5 || RowOff == 18)
					{
						if (ByteOffComp == 3 && RowOff == 5)
						{
							UMaterialExpressionObjectRadius* ObjRad = Spawn<UMaterialExpressionObjectRadius>(7);
							SetReg(Inst.Args[0], { ObjRad, TEXT(""), 1, 7, false });
						}
						else if (RowOff == 5 && ByteOffComp == 0 && CurrentDstMask.Len() >= 4)
						{
							if (!CachedObjectPos.IsValid())
							{
								UMaterialExpressionObjectPositionWS* ObjPos = Spawn<UMaterialExpressionObjectPositionWS>(8);
								CachedObjectPos = MakeDemotedWS(ObjPos, 7);
							}
							UMaterialExpressionObjectRadius* ObjRad = Spawn<UMaterialExpressionObjectRadius>(7);
							SetReg(Inst.Args[0], CombinePins(CachedObjectPos, { ObjRad, TEXT(""), 1, 7, false }));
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
					else if (RowOff >= 27 && RowOff <= 35 && !(RowOff == 27 && ByteOffComp == 3) && (!Material || Material->MaterialDomain != MD_UI))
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
							// UE4 packs 36 custom floats at the end of each 36-row primitive.
							const int32 FloatIdx = (RowOff - 27) * 4 + ByteOffComp + SrcChan;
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
						FString BndSrcBase, SrcSwiz;
						if (Inst.Args.Num() >= 4) SplitRegSwizzle(Inst.Args[3], BndSrcBase, SrcSwiz);
						if (!CurrentDstMask.IsEmpty() && !SrcSwiz.IsEmpty() && (ByteOffComp != 0 || CurrentDstMask.Len() < 3 || !SrcSwiz.StartsWith(TEXT("xyz"))))
						{
							FString Mapped;
							for (int32 mk = 0; mk < CurrentDstMask.Len(); ++mk)
							{
								const int32 DstLane = FMath::Clamp(SwizzleCharToIndex(CurrentDstMask[mk]), 0, 3);
								const TCHAR SwCh = SrcSwiz.IsValidIndex(DstLane) ? NormalizeSwizzleChar(SrcSwiz[DstLane]) : TEXT("xyzw")[DstLane];
								const int32 SrcChan = FMath::Clamp(ByteOffComp + SwizzleCharToIndex(SwCh), 0, 2);
								Mapped.AppendChar(TEXT("xyz")[SrcChan]);
							}
							if (!Mapped.Equals(TEXT("xyz")))
								BoundsPin = ApplyMask(BoundsPin, Mapped, true);
						}
						else if (!CurrentDstMask.IsEmpty() && CurrentDstMask.Len() < 3)
						{
							BoundsPin = ApplyMask(BoundsPin, CurrentDstMask, true);
						}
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

				// Handle both FXC schedules: (ge; log; mul; exp) and (log; ge; mul; exp)
				if (i + 3 < Insts.Num() &&
					((Inst.OpCode == TEXT("ge") && Insts[i + 1].OpCode == TEXT("log")) ||
					 (Inst.OpCode == TEXT("log") && Insts[i + 1].OpCode == TEXT("ge"))) &&
					Insts[i + 2].OpCode == TEXT("mul") &&
					Insts[i + 3].OpCode == TEXT("exp") &&
					Insts[i + 2].Args[0] == Insts[i + 3].Args[0])
				{
					const FDxbcInstruction& GeInst = (Inst.OpCode == TEXT("ge")) ? Inst : Insts[i + 1];
					const FDxbcInstruction& LogInst = (Inst.OpCode == TEXT("log")) ? Inst : Insts[i + 1];
					SetActiveInst(LogInst);
					FExprPin BasePin = ResolveOperand(LogInst.Args[1]);

					SetActiveInst(Insts[i + 2]);
					FString LogDstBase, LogDstMask, Mul1Base, Mul1Swiz, Mul2Base, Mul2Swiz;
					SplitRegSwizzle(LogInst.Args[0], LogDstBase, LogDstMask);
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
							SetActiveInst(LogInst);
							auto* Log = Spawn<UMaterialExpressionLogarithm2>(BasePin.Depth);
							ConnectSmart(BasePin.Expr, BasePin.OutputPin, Log, TEXT(""));
							SetReg(LogInst.Args[0], { Log, TEXT(""), BasePin.NumChannels, BasePin.Depth, false });
							PowLogBases.Add(LogInst.Args[0], BasePin);
						}
						FString CondBase, CondMask;
						SplitRegSwizzle(GeInst.Args[0], CondBase, CondMask);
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
					auto FindSharedLog = [&](const FString& Arg) -> const FExprPin*
					{
						if (const FExprPin* Exact = PowLogBases.Find(Arg)) return Exact;
						FString Reg, Swizzle;
						SplitRegSwizzle(Arg, Reg, Swizzle);
						// A packed source such as r6.yzyy read by mul r6.xy
						// consumes the saved r6.yz, not all four lanes.
						return PowLogBases.Find(Reg + TEXT(".") + ComputeEffectiveSwizzle(Swizzle));
					};
					const FExprPin* LogBase1 = FindSharedLog(Inst.Args[1]);
					const FExprPin* LogBase2 = LogBase1 ? nullptr : FindSharedLog(Inst.Args[2]);
					if (LogBase1 || LogBase2)
					{
						FString MulDstBase, MulDstMask, ExpSrcBase, ExpSrcSwiz;
						SplitRegSwizzle(Inst.Args[0], MulDstBase, MulDstMask);
						SplitRegSwizzle(Insts[i + 1].Args[1], ExpSrcBase, ExpSrcSwiz);
						if (MulDstBase.Equals(ExpSrcBase) && Inst.Args[0] == Insts[i + 1].Args[0])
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
							if (!MadSrc2Mask.IsEmpty() && !MadSrc2Mask.Equals(DiffDstMask))
							{
								const FString EffDiffSwiz = ComputeEffectiveSwizzle(MadSrc2Mask, false);
								if (PinB.IsValid() && EffDiffSwiz.Len() == 4)
								{
									const bool bNeedSwiz = !EffDiffSwiz.Equals(TEXT("xyzw"), ESearchCase::IgnoreCase);
									if (bNeedSwiz)
									{
										PinB = ApplyMask(PinB, EffDiffSwiz, true);
									}
								}
							}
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
							// UE infers lerp width from A and B, not from a packed alpha.
							if (PinAlpha.NumChannels > 1 && PinA.NumChannels == 1 && PinB.NumChannels == 1)
							{
								PinA = BroadcastPinChannels(PinA, PinAlpha.NumChannels);
								PinB = BroadcastPinChannels(PinB, PinAlpha.NumChannels);
							}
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

				// DepthFade difference: add dst, SceneDepth, -PixelDepth (or propagate PixelDepth + Bias)
				if (Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3)
				{
					const bool bSD1 = IsTrackedReg(SceneDepthRegs, Inst.Args[1]);
					const bool bPD1 = IsTrackedReg(PixelDepthRegs, Inst.Args[1]);
					const bool bSD2 = IsTrackedReg(SceneDepthRegs, Inst.Args[2]);
					const bool bPD2 = IsTrackedReg(PixelDepthRegs, Inst.Args[2]);
					auto FindPinInMap = [&](const TMap<FString, FExprPin>& Map, const FString& RawOp, FExprPin& OutFound) -> bool
					{
						FString Op = RawOp.TrimStartAndEnd();
						if (Op.StartsWith(TEXT("-"))) Op.RightChopInline(1);
						if (Op.StartsWith(TEXT("|")) && Op.EndsWith(TEXT("|"))) Op = Op.Mid(1, Op.Len() - 2);
						if (const FExprPin* Exact = Map.Find(Op)) { OutFound = *Exact; return OutFound.IsValid(); }
						FString Base, Swiz;
						SplitRegSwizzle(Op, Base, Swiz);
						if (const FExprPin* FoundB = Map.Find(Base)) { OutFound = *FoundB; return OutFound.IsValid(); }
						const FString Eff = ComputeEffectiveSwizzle(Swiz, false);
						if (!Eff.IsEmpty())
						{
							if (const FExprPin* FoundE = Map.Find(FString::Printf(TEXT("%s.%c"), *Base, Eff[0]))) { OutFound = *FoundE; return OutFound.IsValid(); }
						}
						return false;
					};
					auto SetPinInMap = [&](TMap<FString, FExprPin>& Map, const FString& RawDst, const FExprPin& Pin)
					{
						FString DstB, DstM;
						SplitRegSwizzle(RawDst, DstB, DstM);
						if (DstM.IsEmpty()) Map.Add(DstB, Pin);
						else
							for (int32 k = 0; k < DstM.Len(); ++k)
								Map.Add(FString::Printf(TEXT("%s.%c"), *DstB, NormalizeSwizzleChar(DstM[k])), Pin);
					};
					if ((bSD1 && bPD2) || (bPD1 && bSD2))
					{
						FExprPin PdOff;
						const FString& PdArg = bPD1 ? Inst.Args[1] : Inst.Args[2];
						const bool bHasPdOff = FindPinInMap(PixelDepthOffsetPins, PdArg, PdOff);
						FExprPin Bp; Bp.bIsBoilerplate = true;
						SetReg(Inst.Args[0], Bp);
						AddTrackedReg(SceneDepthDiffRegs, Inst.Args[0]);
						if (bHasPdOff)
						{
							SetPinInMap(SceneDepthDiffOffsetPins, Inst.Args[0], PdOff);
						}
						continue;
					}
					if ((bPD1 && !bSD2) || (bPD2 && !bSD1))
					{
						const FString& PdArg = bPD1 ? Inst.Args[1] : Inst.Args[2];
						const FString& Other = bPD1 ? Inst.Args[2] : Inst.Args[1];
						const FExprPin OtherPin = ResolveOperand(Other);
						FExprPin PrevOff;
						const bool bHasPrevOff = FindPinInMap(PixelDepthOffsetPins, PdArg, PrevOff);
						if (OtherPin.bIsBoilerplate)
						{
							FExprPin Bp; Bp.bIsBoilerplate = true;
							SetReg(Inst.Args[0], Bp);
							AddTrackedReg(PixelDepthRegs, Inst.Args[0]);
							if (bHasPrevOff)
								SetPinInMap(PixelDepthOffsetPins, Inst.Args[0], PrevOff);
							continue;
						}
						if (OtherPin.IsValid())
						{
							FExprPin A = ResolveOperand(Inst.Args[1]);
							FExprPin B = ResolveOperand(Inst.Args[2]);
							if (A.IsValid() && B.IsValid() && !A.bIsBoilerplate && !B.bIsBoilerplate)
							{
								MatchBinaryChannels(A, B);
								const int32 D = FMath::Max(0, FMath::Min(A.Depth, B.Depth) - 1);
								UMaterialExpressionAdd* AddN = Spawn<UMaterialExpressionAdd>(D);
								ConnectSmart(A.Expr, A.OutputPin, AddN, TEXT("A"));
								ConnectSmart(B.Expr, B.OutputPin, AddN, TEXT("B"));
								SetReg(Inst.Args[0], { AddN, TEXT(""), FMath::Max(A.NumChannels, B.NumChannels), D, false });
								AddTrackedReg(PixelDepthRegs, Inst.Args[0]);
								FExprPin EffOff = OtherPin;
								if (bHasPrevOff)
								{
									UMaterialExpressionAdd* OffSum = Spawn<UMaterialExpressionAdd>(FMath::Max(1, FMath::Min(PrevOff.Depth, OtherPin.Depth) - 1));
									ConnectSmart(PrevOff.Expr, PrevOff.OutputPin, OffSum, TEXT("A"));
									ConnectSmart(OtherPin.Expr, OtherPin.OutputPin, OffSum, TEXT("B"));
									EffOff = { OffSum, TEXT(""), 1, FMath::Max(1, FMath::Min(PrevOff.Depth, OtherPin.Depth) - 1), false };
								}
								SetPinInMap(PixelDepthOffsetPins, Inst.Args[0], EffOff);
								continue;
							}
						}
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
								FExprPin OutSub = { Sub, TEXT(""), A.NumChannels, D, false };
								if (Inst.bSaturate)
								{
									const int32 Ds = FMath::Max(0, D - 1);
									UMaterialExpressionSaturate* Sat = Spawn<UMaterialExpressionSaturate>(Ds);
									ConnectSmart(OutSub.Expr, OutSub.OutputPin, Sat, TEXT(""));
									OutSub = { Sat, TEXT(""), OutSub.NumChannels, Ds, false };
								}
								SetReg(Inst.Args[0], OutSub);
							}
							continue;
						}
					}
				}

				// Idiom 7: DepthFade reconstruction (div_sat or reciprocal mul_sat, or unsaturated div followed by mul_sat with Opacity)
				if ((!Material || Material->MaterialDomain != MD_PostProcess) && Inst.OpCode == TEXT("div") && !Inst.bSaturate && Inst.Args.Num() >= 3)
				{
					const bool bArg1Diff = IsTrackedReg(SceneDepthDiffRegs, Inst.Args[1]) ||
						(SceneDepthDiffRegs.Num() == 0 && bSawSceneDepthSample && IsTrackedReg(SceneDepthRegs, Inst.Args[1]));
					if (bArg1Diff)
					{
						FString DivDstB, DivDstM;
						SplitRegSwizzle(Inst.Args[0], DivDstB, DivDstM);
						FExprPin DiffOff;
						FString CleanArg1 = Inst.Args[1].TrimStartAndEnd();
						if (CleanArg1.StartsWith(TEXT("-"))) CleanArg1.RightChopInline(1);
						const bool bHasDiffOff = SceneDepthDiffOffsetPins.Contains(CleanArg1);
						if (!bHasDiffOff)
						{
							FString A1B, A1S;
							SplitRegSwizzle(CleanArg1, A1B, A1S);
							const FString A1E = ComputeEffectiveSwizzle(A1S, false);
							if (const FExprPin* FoundB = SceneDepthDiffOffsetPins.Find(A1B)) { DiffOff = *FoundB; }
							else if (!A1E.IsEmpty())
							{
								if (const FExprPin* FoundE = SceneDepthDiffOffsetPins.Find(FString::Printf(TEXT("%s.%c"), *A1B, A1E[0])))
									DiffOff = *FoundE;
							}
						}
						else
						{
							DiffOff = SceneDepthDiffOffsetPins[CleanArg1];
						}

						FExprPin Bp; Bp.bIsBoilerplate = true;
						SetReg(Inst.Args[0], Bp);

						if (DivDstM.IsEmpty())
						{
							SceneDepthDivFadeArgs.Add(DivDstB, Inst.Args[2]);
							if (DiffOff.IsValid()) SceneDepthDivFadeOffsets.Add(DivDstB, DiffOff);
						}
						else
						{
							for (int32 k = 0; k < DivDstM.Len(); ++k)
							{
								const FString Key = FString::Printf(TEXT("%s.%c"), *DivDstB, NormalizeSwizzleChar(DivDstM[k]));
								SceneDepthDivFadeArgs.Add(Key, Inst.Args[2]);
								if (DiffOff.IsValid()) SceneDepthDivFadeOffsets.Add(Key, DiffOff);
							}
						}
						continue;
					}
				}
				if ((!Material || Material->MaterialDomain != MD_PostProcess) && Inst.OpCode == TEXT("mul") && Inst.bSaturate && Inst.Args.Num() >= 3)
				{
					auto LookupDivFade = [&](const FString& RawOp, FString& OutFadeArg, FExprPin& OutOffsetPin) -> bool
					{
						FString Op = RawOp.TrimStartAndEnd();
						if (Op.StartsWith(TEXT("-"))) Op.RightChopInline(1);
						if (Op.StartsWith(TEXT("|")) && Op.EndsWith(TEXT("|"))) Op = Op.Mid(1, Op.Len() - 2);
						if (const FString* Found = SceneDepthDivFadeArgs.Find(Op))
						{
							OutFadeArg = *Found;
							if (const FExprPin* Off = SceneDepthDivFadeOffsets.Find(Op)) OutOffsetPin = *Off;
							return true;
						}
						FString Base, Swiz;
						SplitRegSwizzle(Op, Base, Swiz);
						if (const FString* FoundB = SceneDepthDivFadeArgs.Find(Base))
						{
							OutFadeArg = *FoundB;
							if (const FExprPin* Off = SceneDepthDivFadeOffsets.Find(Base)) OutOffsetPin = *Off;
							return true;
						}
						const FString Eff = ComputeEffectiveSwizzle(Swiz, false);
						if (!Eff.IsEmpty())
						{
							const FString LaneKey = FString::Printf(TEXT("%s.%c"), *Base, Eff[0]);
							if (const FString* FoundE = SceneDepthDivFadeArgs.Find(LaneKey))
							{
								OutFadeArg = *FoundE;
								if (const FExprPin* Off = SceneDepthDivFadeOffsets.Find(LaneKey)) OutOffsetPin = *Off;
								return true;
							}
						}
						return false;
					};
					FString FadeArg;
					FExprPin FadeOffsetPin;
					const bool bA1Div = LookupDivFade(Inst.Args[1], FadeArg, FadeOffsetPin);
					const bool bA2Div = !bA1Div && LookupDivFade(Inst.Args[2], FadeArg, FadeOffsetPin);
					if (bA1Div || bA2Div)
					{
						const FString& OpacArg = bA1Div ? Inst.Args[2] : Inst.Args[1];
						FExprPin OpacPin = ResolveOperand(OpacArg);
						FExprPin FadeDist = ResolveOperand(FadeArg);
						if (FadeOffsetPin.IsValid() && FadeDist.IsValid())
						{
							UMaterialExpression* SDNode = SpawnByClassPath(TEXT("/Script/Engine.MaterialExpressionSceneDepth"), 8);
							UMaterialExpressionPixelDepth* PDNode = Spawn<UMaterialExpressionPixelDepth>(8);
							UMaterialExpressionAdd* PdPlusOff = Spawn<UMaterialExpressionAdd>(7);
							ConnectSmart(PDNode, TEXT(""), PdPlusOff, TEXT("A"));
							ConnectSmart(FadeOffsetPin.Expr, FadeOffsetPin.OutputPin, PdPlusOff, TEXT("B"));
							UMaterialExpressionSubtract* DepthDiff = Spawn<UMaterialExpressionSubtract>(6);
							ConnectSmart(SDNode, TEXT(""), DepthDiff, TEXT("A"));
							ConnectSmart(PdPlusOff, TEXT(""), DepthDiff, TEXT("B"));
							UMaterialExpressionDivide* DivFade = Spawn<UMaterialExpressionDivide>(5);
							ConnectSmart(DepthDiff, TEXT(""), DivFade, TEXT("A"));
							ConnectSmart(FadeDist.Expr, FadeDist.OutputPin, DivFade, TEXT("B"));
							UMaterialExpression* Scaled = DivFade;
							if (OpacPin.IsValid())
							{
								UMaterialExpressionMultiply* MulOpac = Spawn<UMaterialExpressionMultiply>(4);
								ConnectSmart(OpacPin.Expr, OpacPin.OutputPin, MulOpac, TEXT("A"));
								ConnectSmart(DivFade, TEXT(""), MulOpac, TEXT("B"));
								Scaled = MulOpac;
							}
							UMaterialExpressionSaturate* Sat = Spawn<UMaterialExpressionSaturate>(3);
							ConnectSmart(Scaled, TEXT(""), Sat, TEXT(""));
							SetReg(Inst.Args[0], { Sat, TEXT(""), 1, 3, false });
							continue;
						}
						UMaterialExpressionDepthFade* DF = Spawn<UMaterialExpressionDepthFade>(5);
						if (DF)
						{
							DF->OpacityDefault = 1.0f;
							if (OpacPin.IsValid())
								ConnectSmart(OpacPin.Expr, OpacPin.OutputPin, DF, TEXT("InOpacity"));
							if (FadeDist.IsValid())
								ConnectSmart(FadeDist.Expr, FadeDist.OutputPin, DF, TEXT("FadeDistance"));
							SetReg(Inst.Args[0], { DF, TEXT(""), 1, 5, false });
							continue;
						}
					}
				}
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
						if (DstM.Len() > 1 && (OpEff.Len() >= 1) && Val.IsValid())
						{
							// Resolve all lanes before overwriting an aliased source. Both
							// OpEff and Val are already packed by the destination mask.
							FExprPin Lanes[4];
							for (int32 li = 0; li < DstM.Len(); ++li)
							{
								const TCHAR CmpCh = OpEff[FMath::Min(li, OpEff.Len() - 1)];
								const FString LaneOp = FString::Printf(TEXT("%s.%c"), *OpB, CmpCh);
								FExprPin ValLane = Val;
								if (Val.NumChannels > 1)
								{
									const TCHAR LaneSw[2] = { TEXT("xyzw")[FMath::Min(li, 3)], 0 };
									ValLane = ApplyMask(Val, LaneSw, true);
								}
								const FCompareCond* LCmp = FindCompare(LaneOp);
								Lanes[li] = EmitCompareIf(LCmp ? *LCmp : CmpCopy, ValLane, MakeConst(0.0f, ValLane.Depth));
							}
							for (int32 li = 0; li < DstM.Len(); ++li)
								SetReg(FString::Printf(TEXT("%s.%c"), *DstB, DstM[li]), Lanes[li]);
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

					// Unreal BasePassPixelShader checkerboard-SSS emissive epilogue:
					//   and cond, a, b; and cond, c, cond; mul tmp, mask, em; movc em/o0, cond, tmp, em
					// Both View.bSubsurfacePostprocessEnabled and bCheckerboardSubsurfaceProfileRendering are 0 in neutral rendering,
					// so take FalseVal (the unmodified emissive color) instead of letting TryHandleStandardMovc zero it out.
					if (bIsDeferredGBuffer && i >= 3 &&
						Insts[i - 1].OpCode == TEXT("mul") && Insts[i - 1].Args.Num() >= 3 &&
						Insts[i - 2].OpCode == TEXT("and") && Insts[i - 2].Args.Num() >= 3 &&
						Insts[i - 3].OpCode == TEXT("and") && Insts[i - 3].Args.Num() >= 3)
					{
						FString And2B, And2S, And1B, And1S, MulDstB, MulDstS, MulA, MulAS, MulB, MulBS, TgtB, TgtS, FlsB, FlsS;
						SplitRegSwizzle(Insts[i - 2].Args[0], And2B, And2S);
						SplitRegSwizzle(Insts[i - 3].Args[0], And1B, And1S);
						SplitRegSwizzle(Insts[i - 1].Args[0], MulDstB, MulDstS);
						SplitRegSwizzle(Insts[i - 1].Args[1], MulA, MulAS);
						SplitRegSwizzle(Insts[i - 1].Args[2], MulB, MulBS);
						SplitRegSwizzle(Inst.Args[2], TgtB, TgtS);
						SplitRegSwizzle(Inst.Args[3], FlsB, FlsS);
						const FString CondKey1 = CondEff.IsEmpty() ? CondBase : (CondBase + TEXT(".") + CondEff.Left(1));
						const FString And2Key = And2S.IsEmpty() ? And2B : (And2B + TEXT(".") + And2S.Left(1));
						const FString And1Key = And1S.IsEmpty() ? And1B : (And1B + TEXT(".") + And1S.Left(1));
						const bool bCondMatchesAnd = CondKey1.Equals(And2Key, ESearchCase::IgnoreCase) && And1Key.Equals(And2Key, ESearchCase::IgnoreCase);
						const bool bTrueMatchesMul = TgtB.Equals(MulDstB, ESearchCase::IgnoreCase) && (FlsB.Equals(MulA, ESearchCase::IgnoreCase) || FlsB.Equals(MulB, ESearchCase::IgnoreCase));
						if (bCondMatchesAnd && bTrueMatchesMul)
						{
							FExprPin FalseVal = ResolveOperand(Inst.Args[3]);
							if (FalseVal.IsValid())
							{
								SetReg(Inst.Args[0], FalseVal);
								continue;
							}
						}
					}

					// Unreal BasePassPixelShader subsurface-postprocess override:
					//   ne/lt rFlag, 0, View[>=145]; movc rDst, rFlag, l(1,1,1,0), rBaseColor
					// In neutral rendering View.bSubsurfacePostprocessEnabled is 0, so keep FalseVal (real BaseColor).
					if (bIsDeferredGBuffer && i >= 1 && !CompareConds.Contains(Inst.Args[1]) && !CompareConds.Contains(CondEffKey) &&
						Inst.Args[2].Contains(TEXT("l(1.000000,1.000000,1.000000")) &&
						(Insts[i - 1].OpCode == TEXT("ne") || Insts[i - 1].OpCode == TEXT("lt")) && Insts[i - 1].Args.Num() >= 3 &&
						(Insts[i - 1].Args[1].Contains(ViewCbPrefix + TEXT("[")) || Insts[i - 1].Args[2].Contains(ViewCbPrefix + TEXT("["))))
					{
						FString CmpDstB, CmpDstS;
						SplitRegSwizzle(Insts[i - 1].Args[0], CmpDstB, CmpDstS);
						const FString CondKey1 = CondEff.IsEmpty() ? CondBase : (CondBase + TEXT(".") + CondEff.Left(1));
						const FString CmpKey1 = CmpDstS.IsEmpty() ? CmpDstB : (CmpDstB + TEXT(".") + CmpDstS.Left(1));
						if (CondKey1.Equals(CmpKey1, ESearchCase::IgnoreCase))
						{
							FExprPin FalseVal = ResolveOperand(Inst.Args[3]);
							if (FalseVal.IsValid())
							{
								SetReg(Inst.Args[0], FalseVal);
								continue;
							}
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
						bool bAllPowLanes = !CondEff.IsEmpty();
						for (int32 k = 0; k < CondEff.Len(); ++k)
							bAllPowLanes &= PowCondRegs.Contains(FString::Printf(TEXT("%s.%c"), *CondBase, CondEff[k]));
						if (bAllPowLanes || PowCondRegs.Contains(Inst.Args[1]) || PowCondRegs.Contains(CondEffKey) || PowCondRegs.Contains(CondBase))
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
					if (Inst.Args[0].Equals(TEXT("o0.w"), ESearchCase::IgnoreCase) && IsAllZeroLit(Inst.Args[1]) &&
						(!Material || (Material->BlendMode != BLEND_Translucent && Material->BlendMode != BLEND_AlphaComposite && Material->BlendMode != BLEND_AlphaHoldout)))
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

					if (!SvPosReg.IsEmpty() && Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3 &&
						i + 2 < Insts.Num() && Insts[i + 1].OpCode == TEXT("div") && Insts[i + 2].OpCode == TEXT("min") &&
						Insts[i + 2].Args.Num() >= 3 && Insts[i + 2].Args[2].StartsWith(SvPosReg + TEXT(".z"), ESearchCase::IgnoreCase))
					{
						const bool b1W = IsTrackedReg(ClipScreenPosWRegs, Inst.Args[1]) || Inst.Args[1].EndsWith(TEXT(".wwww"));
						const bool b2W = IsTrackedReg(ClipScreenPosWRegs, Inst.Args[2]) || Inst.Args[2].EndsWith(TEXT(".wwww"));
						if (b1W ^ b2W)
						{
							const FExprPin PdoCand = b2W ? A : B;
							if (PdoCand.IsValid() && !PdoCand.bIsBoilerplate)
								CapturedPixelDepthOffsetPin = PdoCand;
						}
					}
					if (Inst.OpCode == TEXT("mul") && Inst.Args.Num() >= 3 &&
						(Inst.Args[2].Contains(ViewCbPrefix + TEXT("[132]")) || Inst.Args[1].Contains(ViewCbPrefix + TEXT("[132]"))))
					{
						FString Db, Dm; SplitRegSwizzle(Inst.Args[0], Db, Dm);
						SceneColorUvRegs.Add(Db);
					}
					if ((Inst.OpCode == TEXT("max") || Inst.OpCode == TEXT("min")) && Inst.Args.Num() >= 3 &&
						(Inst.Args[2].Contains(ViewCbPrefix + TEXT("[133]")) || Inst.Args[1].Contains(ViewCbPrefix + TEXT("[133]"))))
					{
						FString Db, Dm; SplitRegSwizzle(Inst.Args[0], Db, Dm);
						SceneColorUvRegs.Add(Db);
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

					// Constant-white BaseColor folded into add dst, View[136].xyz, View[136].www on lit translucent materials
					if (Inst.OpCode == TEXT("add") && Material && Material->BlendMode == BLEND_Translucent &&
						!Material->GetShadingModels().HasShadingModel(MSM_Unlit) && !CapturedBaseColorPin.IsValid() &&
						Inst.Args[1].StartsWith(ViewCbPrefix + TEXT("[136].xyz")) &&
						Inst.Args[2].StartsWith(ViewCbPrefix + TEXT("[136].www")))
					{
						UMaterialExpressionConstant3Vector* WhiteBC = Spawn<UMaterialExpressionConstant3Vector>(6);
						if (WhiteBC) WhiteBC->Constant = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
						CapturedBaseColorPin = { WhiteBC, TEXT(""), 3, 6, false };
					}
					// Reconstructed world depth ratio: div r, SceneDepth, PixelDepth (e.g. M_ParticleDecal_Base)
					if (Inst.OpCode == TEXT("div") && (!Material || Material->MaterialDomain != MD_PostProcess) &&
						IsTrackedReg(SceneDepthRegs, Inst.Args[1]) && IsTrackedReg(PixelDepthRegs, Inst.Args[2]))
					{
						const int32 D = 6;
						UMaterialExpressionSceneDepth* SdN = Spawn<UMaterialExpressionSceneDepth>(D + 1);
						UMaterialExpressionPixelDepth* PdN = Spawn<UMaterialExpressionPixelDepth>(D + 1);
						UMaterialExpressionDivide* DivN = Spawn<UMaterialExpressionDivide>(D);
						if (SdN && PdN && DivN)
						{
							ConnectSmart(SdN, TEXT(""), DivN, TEXT("A"));
							ConnectSmart(PdN, TEXT(""), DivN, TEXT("B"));
							SetReg(Inst.Args[0], { DivN, TEXT(""), 1, D, false });
							continue;
						}
					}
					// Preserve real SceneDepth comparison in SphericalParticleOpacity:
					// min(PixelDepth + halfChord, SceneDepth) -> Min(A, SceneDepth())
					if (Inst.OpCode == TEXT("min") && bInSceneDepth && (!Material || Material->MaterialDomain != MD_PostProcess) &&
						(IsTrackedReg(SceneDepthRegs, Inst.Args[1]) ^ IsTrackedReg(SceneDepthRegs, Inst.Args[2])))
					{
						const bool bSd1 = IsTrackedReg(SceneDepthRegs, Inst.Args[1]);
						FExprPin Live = bSd1 ? B : A;
						if (Live.IsValid() && !Live.bIsBoilerplate)
						{
							UMaterialExpressionSceneDepth* SdN = Spawn<UMaterialExpressionSceneDepth>(7);
							FExprPin SdPin = { SdN, TEXT(""), 1, 7, false };
							MatchBinaryChannels(Live, SdPin);
							const int32 D = FMath::Max(0, FMath::Min(Live.Depth, SdPin.Depth) - 1);
							UMaterialExpressionMin* MinN = Spawn<UMaterialExpressionMin>(D);
							ConnectSmart(bSd1 ? SdPin.Expr : Live.Expr, bSd1 ? SdPin.OutputPin : Live.OutputPin, MinN, TEXT("A"));
							ConnectSmart(bSd1 ? Live.Expr : SdPin.Expr, bSd1 ? Live.OutputPin : SdPin.OutputPin, MinN, TEXT("B"));
							FExprPin OutMin = { MinN, TEXT(""), FMath::Max(Live.NumChannels, SdPin.NumChannels), D, false };
							if (Inst.bSaturate)
							{
								const int32 Ds = FMath::Max(0, D - 1);
								UMaterialExpressionSaturate* SatN = Spawn<UMaterialExpressionSaturate>(Ds);
								ConnectSmart(OutMin.Expr, OutMin.OutputPin, SatN, TEXT(""));
								OutMin = { SatN, TEXT(""), OutMin.NumChannels, Ds, false };
							}
							SetReg(Inst.Args[0], OutMin);
							continue;
						}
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
						auto IsTenVec = [&](const FExprPin& P, const FString& Arg) -> bool
						{
							float Lit = 0.0f;
							if (TryParseSingleLiteral(Arg, Lit) && FMath::IsNearlyEqual(FMath::Abs(Lit), 10.0f, 0.01f)) return true;
							float Arr[4] = {};
							if (TryParseLiteralArray4(Arg, Arr) && FMath::IsNearlyEqual(FMath::Abs(Arr[0]), 10.0f, 0.01f) && FMath::IsNearlyEqual(FMath::Abs(Arr[1]), 10.0f, 0.01f) && FMath::IsNearlyEqual(FMath::Abs(Arr[2]), 10.0f, 0.01f)) return true;
							if (UMaterialExpressionConstant* C = Cast<UMaterialExpressionConstant>(P.Expr))
								return FMath::IsNearlyEqual(FMath::Abs(C->R), 10.0f, 0.01f);
							if (UMaterialExpressionConstant3Vector* C3 = Cast<UMaterialExpressionConstant3Vector>(P.Expr))
								return FMath::IsNearlyEqual(FMath::Abs(C3->Constant.R), 10.0f, 0.01f) && FMath::IsNearlyEqual(FMath::Abs(C3->Constant.G), 10.0f, 0.01f) && FMath::IsNearlyEqual(FMath::Abs(C3->Constant.B), 10.0f, 0.01f);
							if (UMaterialExpressionConstant4Vector* C4 = Cast<UMaterialExpressionConstant4Vector>(P.Expr))
								return FMath::IsNearlyEqual(FMath::Abs(C4->Constant.R), 10.0f, 0.01f) && FMath::IsNearlyEqual(FMath::Abs(C4->Constant.G), 10.0f, 0.01f) && FMath::IsNearlyEqual(FMath::Abs(C4->Constant.B), 10.0f, 0.01f);
							return false;
						};
						auto UnwrapMask = [](UMaterialExpression* E) -> UMaterialExpression*
						{
							for (int32 step = 0; step < 8 && E; ++step)
							{
								if (UMaterialExpressionComponentMask* M = Cast<UMaterialExpressionComponentMask>(E))
								{
									if (!M->Input.Expression) break;
									E = M->Input.Expression;
								}
								else if (UMaterialExpressionMultiply* Mm = Cast<UMaterialExpressionMultiply>(E))
								{
									UMaterialExpressionConstant* Bc = Cast<UMaterialExpressionConstant>(Mm->B.Expression);
									UMaterialExpressionConstant* Ac = Cast<UMaterialExpressionConstant>(Mm->A.Expression);
									if (Mm->A.Expression && ((Bc && FMath::IsNearlyEqual(FMath::Abs(Bc->R), 1.0f, 1e-4f)) || (!Mm->B.Expression && FMath::IsNearlyEqual(FMath::Abs(Mm->ConstB), 1.0f, 1e-4f))))
										E = Mm->A.Expression;
									else if (Mm->B.Expression && ((Ac && FMath::IsNearlyEqual(FMath::Abs(Ac->R), 1.0f, 1e-4f)) || (!Mm->A.Expression && FMath::IsNearlyEqual(FMath::Abs(Mm->ConstA), 1.0f, 1e-4f))))
										E = Mm->B.Expression;
									else break;
								}
								else break;
							}
							return E;
						};
						const bool bPreExpB = Inst.Args[2].Contains(ViewCbPrefix + TEXT("[135].z"));
						const bool bPreExpA = Inst.Args[1].Contains(ViewCbPrefix + TEXT("[135].z"));
						auto EmitScPass = [&](const FExprPin& ScPin)
						{
							FExprPin OutSc = ScPin;
							if (Inst.bSaturate && OutSc.IsValid())
							{
								const int32 Ds = FMath::Max(0, OutSc.Depth - 1);
								UMaterialExpressionSaturate* SatN = Spawn<UMaterialExpressionSaturate>(Ds);
								ConnectSmart(OutSc.Expr, OutSc.OutputPin, SatN, TEXT(""));
								OutSc = { SatN, TEXT(""), OutSc.NumChannels, Ds, false };
							}
							SetReg(Inst.Args[0], OutSc);
						};
						if (A.Expr && UnwrapMask(A.Expr)->IsA<UMaterialExpressionSceneColor>() && (bPreExpB || IsTenVec(B, Inst.Args[2]))) { EmitScPass(A); continue; }
						if (B.Expr && UnwrapMask(B.Expr)->IsA<UMaterialExpressionSceneColor>() && (bPreExpA || IsTenVec(A, Inst.Args[1]))) { EmitScPass(B); continue; }
					}

					// Strip UE4 engine DecodeSceneColor self-squaring (first 2 mul r, r, r -> pow4 before OneOverPreExposure)
					if (Inst.OpCode == TEXT("mul") && A.IsValid() && A.Expr && B.Expr == A.Expr)
					{
						UMaterialExpression* RawA = A.Expr;
						while (UMaterialExpressionComponentMask* MaskA = Cast<UMaterialExpressionComponentMask>(RawA))
						{
							if (!MaskA->Input.Expression) break;
							RawA = MaskA->Input.Expression;
						}
						if (RawA && RawA->IsA<UMaterialExpressionSceneColor>())
						{
							int32& SqCnt = SceneColorDecodeSqCount.FindOrAdd(RawA);
							if (SqCnt < 2)
							{
								SqCnt++;
								SetReg(Inst.Args[0], A);
								continue;
							}
						}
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

					// Strip TSlateMaterialShaderPS built-in `OutColor *= InVertex.Color` (both .xyzw and .xyz before Slate's epilogue)
					// so MD_UI materials don't double-multiply Slate's VertexColor!
					auto IsFollowedBySlateEpilogue = [&](int32 FromIdx) -> bool
					{
						for (int32 k = FromIdx + 1; k < FMath::Min(Insts.Num(), FromIdx + 7); ++k)
						{
							if (Insts[k].OpCode == TEXT("dp3") && Insts[k].Args.Num() >= 3 &&
								(Insts[k].Args[1].Contains(TEXT("0.300000")) || Insts[k].Args[2].Contains(TEXT("0.300000"))))
								return true;
							if (Insts[k].Args.Num() >= 1 && Insts[k].Args[0].StartsWith(TEXT("o0")))
								return true;
						}
						return false;
					};
					if (Inst.OpCode == TEXT("mul") && Material && Material->MaterialDomain == MD_UI &&
						(CurrentDstMask.IsEmpty() || CurrentDstMask.Equals(TEXT("xyzw")) ||
						 (CurrentDstMask.Equals(TEXT("xyz")) && IsFollowedBySlateEpilogue(i))))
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

					// In UE4 TSlateMaterialShaderPS BLEND_Additive, Slate premultiplies OutColor.rgb *= InVertex.Color.a (v1.w) right before
					// its desaturation/contrast/gamma epilogue; UE5 Slate does this itself, so strip ONLY VertexColor.a (never the material's own mask/opacity!).
					auto IsVertexColorScalar = [&](const FExprPin& Pin) -> bool
					{
						if (!Pin.Expr) return false;
						if (Pin.Expr->IsA<UMaterialExpressionVertexColor>()) return true;
						if (UMaterialExpressionComponentMask* Mask = Cast<UMaterialExpressionComponentMask>(Pin.Expr))
							return Mask->Input.Expression && Mask->Input.Expression->IsA<UMaterialExpressionVertexColor>();
						return false;
					};
					if (Inst.OpCode == TEXT("mul") && CurrentDstMask.Equals(TEXT("xyz")) &&
						Material && Material->MaterialDomain == MD_UI && Material->BlendMode == BLEND_Additive &&
						IsFollowedBySlateEpilogue(i))
					{
						if (A.NumChannels == 1 && B.NumChannels >= 3 && IsVertexColorScalar(A))
						{
							SetReg(Inst.Args[0], B);
							continue;
						}
						if (B.NumChannels == 1 && A.NumChannels >= 3 && IsVertexColorScalar(B))
						{
							SetReg(Inst.Args[0], A);
							continue;
						}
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
				else if (Inst.OpCode == TEXT("udiv") && Inst.Args.Num() >= 4)
				{
					FExprPin A = ResolveOperand(Inst.Args[2]);
					FExprPin B = ResolveOperand(Inst.Args[3]);
					if (A.IsValid() && B.IsValid() && !A.bIsBoilerplate && !B.bIsBoilerplate)
					{
						const int32 D = FMath::Max(0, FMath::Min(A.Depth, B.Depth) - 1);
						if (!Inst.Args[0].Equals(TEXT("null"), ESearchCase::IgnoreCase))
						{
							UMaterialExpressionDivide* DivN = Spawn<UMaterialExpressionDivide>(D);
							ConnectSmart(A.Expr, A.OutputPin, DivN, TEXT("A"));
							ConnectSmart(B.Expr, B.OutputPin, DivN, TEXT("B"));
							UMaterialExpressionFloor* FlrN = Spawn<UMaterialExpressionFloor>(D);
							ConnectSmart(DivN, TEXT(""), FlrN, TEXT(""));
							SetReg(Inst.Args[0], { FlrN, TEXT(""), A.NumChannels, D, false });
						}
						if (!Inst.Args[1].Equals(TEXT("null"), ESearchCase::IgnoreCase))
						{
							UMaterialExpressionFmod* ModN = Spawn<UMaterialExpressionFmod>(D);
							if (ModN)
							{
								ConnectSmart(A.Expr, A.OutputPin, ModN, TEXT("A"));
								ConnectSmart(B.Expr, B.OutputPin, ModN, TEXT("B"));
							}
							float LitB = 0.0f;
							if (TryParseSingleLiteral(Inst.Args[3], LitB) && FMath::Abs(LitB) > 1e-6f)
							{
								SetReg(Inst.Args[1], { ModN, TEXT(""), A.NumChannels, D, false });
							}
							else
							{
								FExprPin ZeroPin = MakeConst(0.0f, D);
								UMaterialExpressionIf* Guard = Spawn<UMaterialExpressionIf>(D);
								if (Guard)
								{
									Guard->ConstB = 0.0f;
									Guard->EqualsThreshold = 0.5f;
									ConnectSmart(B.Expr, B.OutputPin, Guard, TEXT("A"));
									ConnectSmart(ModN, TEXT(""), Guard, TEXT("AGreaterThanB"));
									ConnectSmart(ZeroPin.Expr, ZeroPin.OutputPin, Guard, TEXT("AEqualsB"));
									ConnectSmart(ModN, TEXT(""), Guard, TEXT("ALessThanB"));
								}
								SetReg(Inst.Args[1], { Guard, TEXT(""), A.NumChannels, D, false });
							}
						}
					}
					else if (A.bIsBoilerplate || B.bIsBoilerplate)
					{
						FExprPin Bp; Bp.bIsBoilerplate = true;
						if (!Inst.Args[0].Equals(TEXT("null"), ESearchCase::IgnoreCase)) SetReg(Inst.Args[0], Bp);
						if (!Inst.Args[1].Equals(TEXT("null"), ESearchCase::IgnoreCase)) SetReg(Inst.Args[1], Bp);
					}
					continue;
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
							if (!CapturedBaseColorPin.IsValid() && Material &&
								(Material->BlendMode == BLEND_Translucent || (Material->BlendMode == BLEND_Additive && !Material->GetShadingModels().HasShadingModel(MSM_Unlit))))
								CapturedBaseColorPin = A;
							SetReg(Inst.Args[0], A);
							continue;
						}
						if (B.IsValid() && !B.bIsBoilerplate && A.bIsBoilerplate && (C.bIsBoilerplate || !C.IsValid()))
						{
							if (!CapturedBaseColorPin.IsValid() && Material &&
								(Material->BlendMode == BLEND_Translucent || (Material->BlendMode == BLEND_Additive && !Material->GetShadingModels().HasShadingModel(MSM_Unlit))))
								CapturedBaseColorPin = B;
							SetReg(Inst.Args[0], B);
							continue;
						}
					}
					const bool bIsView145 = Inst.Args[1].Contains(ViewCbPrefix + TEXT("[145]")) || Inst.Args[2].Contains(ViewCbPrefix + TEXT("[145]"));
					if (!SvPosReg.IsEmpty() && i + 2 < Insts.Num() && Insts[i + 1].OpCode == TEXT("div") && Insts[i + 2].OpCode == TEXT("min") &&
						Insts[i + 2].Args.Num() >= 3 && Insts[i + 2].Args[2].StartsWith(SvPosReg + TEXT(".z"), ESearchCase::IgnoreCase) &&
						A.IsValid() && !A.bIsBoilerplate && B.IsValid() && !B.bIsBoilerplate)
					{
						FString PdoArg3B, PdoArg3S; SplitRegSwizzle(Inst.Args[3], PdoArg3B, PdoArg3S);
						const bool bCIsDepth = IsTrackedReg(ClipScreenPosWRegs, Inst.Args[3]) || PdoArg3S.StartsWith(TEXT("w"));
						if (bCIsDepth)
						{
							MatchBinaryChannels(A, B);
							const int32 DPdo = FMath::Max(0, FMath::Min(A.Depth, B.Depth) - 1);
							UMaterialExpressionMultiply* PdoMul = Spawn<UMaterialExpressionMultiply>(DPdo);
							ConnectSmart(A.Expr, A.OutputPin, PdoMul, TEXT("A"));
							ConnectSmart(B.Expr, B.OutputPin, PdoMul, TEXT("B"));
							CapturedPixelDepthOffsetPin = { PdoMul, TEXT(""), 1, DPdo, false };
						}
					}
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
					if (!bInSceneDepth && IsTrackedReg(PixelDepthRegs, Inst.Args[3]) && !IsTrackedReg(SceneDepthRegs, Inst.Args[1]) && !IsTrackedReg(SceneDepthRegs, Inst.Args[2]) && A.IsValid() && B.IsValid())
					{
						MatchBinaryChannels(A, B);
						const int32 DOff = FMath::Max(0, FMath::Min(A.Depth, B.Depth) - 1);
						UMaterialExpressionMultiply* OffMul = Spawn<UMaterialExpressionMultiply>(DOff);
						ConnectSmart(A.Expr, A.OutputPin, OffMul, TEXT("A"));
						ConnectSmart(B.Expr, B.OutputPin, OffMul, TEXT("B"));
						FExprPin OffPin = { OffMul, TEXT(""), FMath::Max(A.NumChannels, B.NumChannels), DOff, false };
						FExprPin PrevOff;
						FString PdB, PdS; SplitRegSwizzle(Inst.Args[3], PdB, PdS);
						const FString PdEff = ComputeEffectiveSwizzle(PdS, false);
						bool bHasPrev = false;
						if (const FExprPin* Found = PixelDepthOffsetPins.Find(PdB)) { PrevOff = *Found; bHasPrev = PrevOff.IsValid(); }
						else if (!PdEff.IsEmpty()) { if (const FExprPin* FoundE = PixelDepthOffsetPins.Find(FString::Printf(TEXT("%s.%c"), *PdB, PdEff[0]))) { PrevOff = *FoundE; bHasPrev = PrevOff.IsValid(); } }
						if (bHasPrev)
						{
							const int32 DSum = FMath::Max(0, FMath::Min(PrevOff.Depth, OffPin.Depth) - 1);
							UMaterialExpressionAdd* SumN = Spawn<UMaterialExpressionAdd>(DSum);
							ConnectSmart(PrevOff.Expr, PrevOff.OutputPin, SumN, TEXT("A"));
							ConnectSmart(OffPin.Expr, OffPin.OutputPin, SumN, TEXT("B"));
							OffPin = { SumN, TEXT(""), 1, DSum, false };
						}
						FExprPin Bp; Bp.bIsBoilerplate = true;
						SetReg(Inst.Args[0], Bp);
						AddTrackedReg(PixelDepthRegs, Inst.Args[0]);
						FString DstB, DstM; SplitRegSwizzle(Inst.Args[0], DstB, DstM);
						if (DstM.IsEmpty()) PixelDepthOffsetPins.Add(DstB, OffPin);
						else for (int32 k = 0; k < DstM.Len(); ++k) PixelDepthOffsetPins.Add(FString::Printf(TEXT("%s.%c"), *DstB, NormalizeSwizzleChar(DstM[k])), OffPin);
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
					// SphericalParticleOpacity & inline linear depth arithmetic:
					// `mad dst, 1.0, SvPos.w, nonBoilerplate` -> PixelDepth + nonBoilerplate
					if ((!Material || Material->MaterialDomain != MD_PostProcess) && !SvPosReg.IsEmpty() &&
						C.IsValid() && !C.bIsBoilerplate)
					{
						auto IsSvPosW = [&](const FString& Arg) -> bool
						{
							FString S = Arg.TrimStartAndEnd();
							const bool bNeg = S.StartsWith(TEXT("-"));
							if (bNeg) S.RightChopInline(1);
							FString BaseS, Sw;
							SplitRegSwizzle(S, BaseS, Sw);
							return !bNeg && BaseS.Equals(SvPosReg, ESearchCase::IgnoreCase) && !Sw.IsEmpty() &&
								(Sw.Equals(TEXT("w")) || Sw.Equals(TEXT("ww")) || Sw.Equals(TEXT("www")) || Sw.Equals(TEXT("wwww")));
						};
						auto IsUnitConst = [&](const FExprPin& P, const FString& Arg) -> bool
						{
							float Lit = 0.0f;
							if (TryParseSingleLiteral(Arg, Lit) && FMath::IsNearlyEqual(Lit, 1.0f, 1e-4f)) return true;
							if (!P.IsValid() || P.bIsBoilerplate || !P.Expr) return false;
							if (const UMaterialExpressionConstant* K = Cast<UMaterialExpressionConstant>(P.Expr))
								return FMath::IsNearlyEqual(K->R, 1.0f, 1e-4f);
							return false;
						};
						const bool bBSvW = IsSvPosW(Inst.Args[2]) && IsUnitConst(A, Inst.Args[1]);
						const bool bASvW = !bBSvW && IsSvPosW(Inst.Args[1]) && IsUnitConst(B, Inst.Args[2]);
						if (bASvW || bBSvW)
						{
							UMaterialExpressionPixelDepth* PdN = Spawn<UMaterialExpressionPixelDepth>(7);
							FExprPin PdPin = { PdN, TEXT(""), 1, 7, false };
							MatchBinaryChannels(PdPin, C);
							const int32 D = FMath::Max(0, FMath::Min(PdPin.Depth, C.Depth) - 1);
							UMaterialExpressionAdd* AddN = Spawn<UMaterialExpressionAdd>(D);
							ConnectSmart(PdPin.Expr, PdPin.OutputPin, AddN, TEXT("A"));
							ConnectSmart(C.Expr, C.OutputPin, AddN, TEXT("B"));
							FExprPin SumPin = { AddN, TEXT(""), FMath::Max(PdPin.NumChannels, C.NumChannels), D, false };
							if (Inst.bSaturate)
							{
								const int32 Ds = FMath::Max(0, D - 1);
								UMaterialExpressionSaturate* SatN = Spawn<UMaterialExpressionSaturate>(Ds);
								ConnectSmart(SumPin.Expr, SumPin.OutputPin, SatN, TEXT(""));
								SumPin = { SatN, TEXT(""), SumPin.NumChannels, Ds, false };
							}
							SetReg(Inst.Args[0], SumPin);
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
						auto UnwrapScMask = [](UMaterialExpression* E) -> UMaterialExpression*
						{
							for (int32 step = 0; step < 6 && E; ++step)
							{
								if (UMaterialExpressionComponentMask* M = Cast<UMaterialExpressionComponentMask>(E))
								{
									if (!M->Input.Expression) break;
									E = M->Input.Expression;
								}
								else if (UMaterialExpressionMultiply* NegM = Cast<UMaterialExpressionMultiply>(E))
								{
									UMaterialExpressionConstant* Bc = Cast<UMaterialExpressionConstant>(NegM->B.Expression);
									UMaterialExpressionConstant* Ac = Cast<UMaterialExpressionConstant>(NegM->A.Expression);
									if (NegM->A.Expression && ((Bc && FMath::IsNearlyEqual(FMath::Abs(Bc->R), 1.0f, 1e-4f)) || (!NegM->B.Expression && FMath::IsNearlyEqual(FMath::Abs(NegM->ConstB), 1.0f, 1e-4f))))
										E = NegM->A.Expression;
									else if (NegM->B.Expression && ((Ac && FMath::IsNearlyEqual(FMath::Abs(Ac->R), 1.0f, 1e-4f)) || (!NegM->A.Expression && FMath::IsNearlyEqual(FMath::Abs(NegM->ConstA), 1.0f, 1e-4f))))
										E = NegM->B.Expression;
									else break;
								}
								else break;
							}
							return E;
						};
						auto IsTenMadArg = [&](const FExprPin& P, const FString& Arg) -> bool
						{
							float Arr[4] = {};
							if (TryParseLiteralArray4(Arg, Arr) && FMath::IsNearlyEqual(FMath::Abs(Arr[0]), 10.0f, 0.01f) && FMath::IsNearlyEqual(FMath::Abs(Arr[1]), 10.0f, 0.01f) && FMath::IsNearlyEqual(FMath::Abs(Arr[2]), 10.0f, 0.01f)) return true;
							if (UMaterialExpressionConstant* Cc = Cast<UMaterialExpressionConstant>(P.Expr))
								return FMath::IsNearlyEqual(FMath::Abs(Cc->R), 10.0f, 0.01f);
							if (UMaterialExpressionConstant3Vector* C3c = Cast<UMaterialExpressionConstant3Vector>(P.Expr))
								return FMath::IsNearlyEqual(FMath::Abs(C3c->Constant.R), 10.0f, 0.01f) && FMath::IsNearlyEqual(FMath::Abs(C3c->Constant.G), 10.0f, 0.01f) && FMath::IsNearlyEqual(FMath::Abs(C3c->Constant.B), 10.0f, 0.01f);
							return false;
						};
						const bool bScAMulTen = A.Expr && UnwrapScMask(A.Expr)->IsA<UMaterialExpressionSceneColor>() && IsTenMadArg(B, Inst.Args[2]);
						const bool bScBMulTen = !bScAMulTen && B.Expr && UnwrapScMask(B.Expr)->IsA<UMaterialExpressionSceneColor>() && IsTenMadArg(A, Inst.Args[1]);
						FExprPin Prod;
						if (bScAMulTen)
						{
							if (Inst.Args[2].StartsWith(TEXT("-")))
							{
								UMaterialExpressionMultiply* NegN = Spawn<UMaterialExpressionMultiply>(FMath::Max(0, A.Depth - 1));
								if (NegN) NegN->ConstB = -1.0f;
								ConnectSmart(A.Expr, A.OutputPin, NegN, TEXT("A"));
								Prod = { NegN, TEXT(""), A.NumChannels, FMath::Max(0, A.Depth - 1), false };
							}
							else Prod = A;
						}
						else if (bScBMulTen)
						{
							if (Inst.Args[1].StartsWith(TEXT("-")))
							{
								UMaterialExpressionMultiply* NegN = Spawn<UMaterialExpressionMultiply>(FMath::Max(0, B.Depth - 1));
								if (NegN) NegN->ConstB = -1.0f;
								ConnectSmart(B.Expr, B.OutputPin, NegN, TEXT("A"));
								Prod = { NegN, TEXT(""), B.NumChannels, FMath::Max(0, B.Depth - 1), false };
							}
							else Prod = B;
						}
						else if (!TrySimplifyUiDefaultUvMul(A, B, Prod))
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
						// Both operands may have collapsed repeated swizzles to scalars.
						// The instruction still sums all N products.
						const int32 Width = Inst.OpCode == TEXT("dp2") ? 2 : Inst.OpCode == TEXT("dp3") ? 3 : 4;
						if (A.NumChannels == 1) A = BroadcastPinChannels(A, Width);
						if (B.NumChannels == 1) B = BroadcastPinChannels(B, Width);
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
						// DXBC sincos consumes float radians. Truncate scalar angles out of
						// LWC using the native TruncateLWC node before Sine/Cosine.
						if (Angle.NumChannels == 1 && CachedWorldPos)
						{
							UMaterialExpressionTruncateLWC* TruncLwc = Spawn<UMaterialExpressionTruncateLWC>(Angle.Depth);
							if (TruncLwc)
							{
								ConnectSmart(Angle.Expr, Angle.OutputPin, TruncLwc, TEXT(""));
								Angle = { TruncLwc, TEXT(""), 1, Angle.Depth, false };
							}
						}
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
							{
								FString DstBaseL, DstMaskL;
								SplitRegSwizzle(Inst.Args[0], DstBaseL, DstMaskL);
								const FString ActiveL = DstMaskL.IsEmpty() ? FString(TEXT("xyzw")) : DstMaskL;
								const FString EffTexL = (LTexSwiz.Len() >= 4) ? LTexSwiz : FString(TEXT("xyzw"));
								FString MappedL;
								for (int32 k = 0; k < ActiveL.Len(); ++k)
								{
									const int32 Lane = SwizzleCharToIndex(ActiveL[k]);
									MappedL.AppendChar(NormalizeSwizzleChar(EffTexL.IsValidIndex(Lane) ? EffTexL[Lane] : TEXT("xyzw")[Lane]));
								}
								if (!MappedL.Equals(TEXT("xyzw")))
									StPin = ApplyMask(StPin, MappedL, true);
							}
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

					// The native node includes the distance fade, transmittance
					// interpolation and inverse pre-exposure after the LUT read.
					if (Inst.bIsTex3D && !PsTextureSlots.Contains(TexBase) && i + 5 < Insts.Num() &&
						Insts[i+1].OpCode == TEXT("mul") && Insts[i+2].OpCode == TEXT("add") &&
						Insts[i+3].OpCode == TEXT("mad") && Insts[i+4].OpCode == TEXT("mul") &&
						Insts[i+4].Args.Last().Contains(ViewCbPrefix + TEXT("[135].z")) && Insts[i+5].Args.Num() >= 2)
					{
						auto* Aerial = Spawn<UMaterialExpressionSkyAtmosphereAerialPerspective>(7);
						FString Src, Swiz;
						SplitRegSwizzle(Insts[i+5].Args[1], Src, Swiz);
						SetReg(Src + TEXT(".xyzw"), { Aerial, TEXT(""), 4, 7, false });
						i += 4;
						continue;
					}
					if (!PsTextureSlots.Contains(TexBase) && !Inst.bIsTex3D &&
						(Inst.OpCode == TEXT("sample_l") || Inst.OpCode == TEXT("sample_l_indexable")))
					{
						FString DstB, DstM;
						SplitRegSwizzle(Inst.Args[0], DstB, DstM);
						const FExprPin CleanUv = (UV.IsValid() && !UV.bIsBoilerplate) ? UV : FExprPin();
						const int32 SampleD = FMath::Max(1, CleanUv.IsValid() ? CleanUv.Depth - 1 : 6);
						// UE4 samples the distant sky LUT at its single texel. UE5
						// exposes that same value through a view buffer instead.
						float Center[4] = {};
						if (Inst.Args.Num() >= 4 && IsAllZeroLit(Inst.Args.Last()) && DstM == TEXT("xyz") &&
							i + 1 < Insts.Num() && Insts[i + 1].OpCode == TEXT("dp3") &&
							TryParseLiteralArray4(Inst.Args[1], Center) && Center[0] == 0.5f && Center[1] == 0.5f)
						{
							auto* Sky = Spawn<UMaterialExpressionSkyAtmosphereDistantLightScatteredLuminance>(SampleD);
							SetReg(Inst.Args[0], { Sky, TEXT(""), 3, SampleD, false });
							continue;
						}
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
							bSawSceneDepthSample = true;
							FExprPin Bp; Bp.bIsBoilerplate = true;
							SetReg(Inst.Args[0], Bp);
							// SetReg invalidates the previous value's depth metadata.
							if (!DstLane.IsEmpty())
								PpDeviceZSamples.Add(DstLane, { DepthId, CleanUv, SampleD });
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
					if (UV.bIsBoilerplate || (Inst.bIsTex3D && !PsTextureSlots.Contains(TexBase)))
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
					FString DstBase, DstMask;
					SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
					auto ResolveAnyTexture = [&]() -> UTexture*
					{
						if (UTexture** FoundAny = AnyTextureByName.Find(ResolvedTexName))
							return *FoundAny;
						if (!ResolvedTexName.IsEmpty())
						{
							const FString SanitizedExact = FUExplorerAssetImporter::SanitizeAssetName(ResolvedTexName);
							for (const auto& Pair : AnyTextureByName)
							{
								if (Pair.Key.Equals(ResolvedTexName, ESearchCase::IgnoreCase) ||
								    FUExplorerAssetImporter::SanitizeAssetName(Pair.Key).Equals(SanitizedExact, ESearchCase::IgnoreCase))
								{
									return Pair.Value;
								}
							}
						}
#if !defined(UEXPLORER_HEADLESS)
						return ResolvedTex;
#else
						return nullptr;
#endif
					};
					if (Inst.bIsTexCube)
					{
						UMaterialExpression* CubeNode = !ResolvedParamName.IsEmpty()
							? SpawnByClassPath(TEXT("/Script/Engine.MaterialExpressionTextureSampleParameterCube"), D)
							: static_cast<UMaterialExpression*>(Spawn<UMaterialExpressionTextureSample>(D));
						if (CubeNode)
						{
#if !defined(UEXPLORER_HEADLESS)
							if (!ResolvedParamName.IsEmpty())
							{
								if (FProperty* ParamProp = CubeNode->GetClass()->FindPropertyByName(TEXT("ParameterName")))
								{
									*ParamProp->ContainerPtrToValuePtr<FName>(CubeNode) = FName(*ResolvedParamName);
								}
							}
							if (UTexture* AnyCube = ResolveAnyTexture())
							{
								if (FObjectPropertyBase* TexProp = FindFProperty<FObjectPropertyBase>(CubeNode->GetClass(), TEXT("Texture")))
								{
									TexProp->SetObjectPropertyValue_InContainer(CubeNode, AnyCube);
								}
								if (UMaterialExpressionTextureBase* TB = Cast<UMaterialExpressionTextureBase>(CubeNode))
									TB->AutoSetSampleType();
							}
#else
							if (UMaterialExpressionTextureSample* TS = Cast<UMaterialExpressionTextureSample>(CubeNode))
							{
								TS->bIsCube = true;
								TS->FallbackTexName = ResolvedTexName;
								if (ResolvedTex) { TS->Texture = ResolvedTex; TS->AutoSetSampleType(); }
							}
#endif
							if (UV.IsValid())
								ConnectSmart(UV.Expr, UV.OutputPin, CubeNode, TEXT("UVs"));
							OutPin = ExtractTexSamplePin(CubeNode, DstMask, TexSwiz, D);
						}
					}
					else if (Inst.bIsTex3D)
					{
						UMaterialExpression* VolNode = !ResolvedParamName.IsEmpty()
							? SpawnByClassPath(TEXT("/Script/Engine.MaterialExpressionTextureSampleParameterVolume"), D)
							: static_cast<UMaterialExpression*>(Spawn<UMaterialExpressionTextureSample>(D));
						if (VolNode)
						{
#if !defined(UEXPLORER_HEADLESS)
							if (UMaterialExpressionTextureSample* TS = Cast<UMaterialExpressionTextureSample>(VolNode))
							{
								if (UMaterialExpressionTextureSampleParameterVolume* VP = Cast<UMaterialExpressionTextureSampleParameterVolume>(VolNode))
								{
									if (!ResolvedParamName.IsEmpty())
										VP->ParameterName = FName(*ResolvedParamName);
								}
								if (UTexture* AnyVol = ResolveAnyTexture())
								{
									TS->Texture = AnyVol;
									TS->AutoSetSampleType();
								}
								if (const FString* Source = PsSamplerSources.Find(TexBase))
								{
									if (*Source == TEXT("SSM_Clamp_WorldGroupSettings")) TS->SamplerSource = SSM_Clamp_WorldGroupSettings;
									else if (*Source == TEXT("SSM_Wrap_WorldGroupSettings")) TS->SamplerSource = SSM_Wrap_WorldGroupSettings;
								}
							}
#else
							if (UMaterialExpressionTextureSample* TS = Cast<UMaterialExpressionTextureSample>(VolNode))
							{
								TS->bIsVolume = true;
								if (UMaterialExpressionTextureSampleParameterVolume* VP = Cast<UMaterialExpressionTextureSampleParameterVolume>(VolNode))
								{
									if (!ResolvedParamName.IsEmpty())
										VP->ParameterName = FName(*ResolvedParamName);
								}
								if (UTexture2D* As2D = ResolvedTex)
								{
									TS->Texture = As2D;
									TS->AutoSetSampleType();
								}
								else if (!ResolvedTexName.IsEmpty())
								{
									TS->FallbackTexName = ResolvedTexName;
								}
							}
#endif
							if (UV.IsValid())
							{
								FExprPin SafeUV = UV.NumChannels > 3 ? ApplyMask(UV, TEXT("xyz"), true) : UV;
								ConnectSmart(SafeUV.Expr, SafeUV.OutputPin, VolNode, TEXT("UVs"));
							}
							OutPin = ExtractTexSamplePin(VolNode, DstMask, TexSwiz, D);
						}
					}
					else
					{
						UMaterialExpressionTextureSample* TexNode = nullptr;
						if (!ResolvedParamName.IsEmpty())
						{
							UMaterialExpressionTextureSampleParameter2D* ParamNode = Spawn<UMaterialExpressionTextureSampleParameter2D>(D);
							if (ParamNode) ParamNode->ParameterName = FName(*ResolvedParamName);
							TexNode = ParamNode;
						}
						else
						{
							TexNode = Spawn<UMaterialExpressionTextureSample>(D);
						}
						if (TexNode)
						{
#if !defined(UEXPLORER_HEADLESS)
							if (const FString* Source = PsSamplerSources.Find(TexBase))
							{
								if (*Source == TEXT("SSM_Clamp_WorldGroupSettings")) TexNode->SamplerSource = SSM_Clamp_WorldGroupSettings;
								else if (*Source == TEXT("SSM_Wrap_WorldGroupSettings")) TexNode->SamplerSource = SSM_Wrap_WorldGroupSettings;
							}
							if (TexNode->SamplerSource == SSM_FromTextureAsset && ResolvedTex &&
								PsTextureSlots.Num() > 12)
							{
								if (ResolvedTex->AddressX == TA_Wrap && ResolvedTex->AddressY == TA_Wrap)
									TexNode->SamplerSource = SSM_Wrap_WorldGroupSettings;
								else if (ResolvedTex->AddressX == TA_Clamp && ResolvedTex->AddressY == TA_Clamp)
									TexNode->SamplerSource = SSM_Clamp_WorldGroupSettings;
							}
#else
							TexNode->FallbackTexName = ResolvedTexName;
#endif
							if (ResolvedTex)
							{
								TexNode->Texture = ResolvedTex;
								TexNode->AutoSetSampleType();
							}
#if !defined(UEXPLORER_HEADLESS)
							else
							{
								// Runtime RenderTargets (e.g. RT_CorruptionProcessed, LandscapeGrassRenderTarget) and missing
								// textures otherwise leave TextureSample unbound and break compilation for the parent + all MIs.
								const bool bIsRt = ResolvedTexName.Contains(TEXT("RenderTarget"), ESearchCase::IgnoreCase) ||
									ResolvedTexName.StartsWith(TEXT("RT_"), ESearchCase::IgnoreCase);
								const bool bIsNrm = ResolvedTexName.EndsWith(TEXT("_N"), ESearchCase::IgnoreCase) ||
									ResolvedTexName.EndsWith(TEXT("_Normal"), ESearchCase::IgnoreCase);
								const TCHAR* FallbackPath = bIsRt
									? TEXT("/Engine/EngineResources/Black.Black")
									: (bIsNrm ? TEXT("/Engine/EngineMaterials/DefaultNormal.DefaultNormal")
									          : TEXT("/Engine/EngineResources/DefaultTexture.DefaultTexture"));
								if (UTexture2D* FallbackTex = LoadObject<UTexture2D>(nullptr, FallbackPath))
								{
									TexNode->Texture = FallbackTex;
									TexNode->AutoSetSampleType();
								}
							}
#endif
							if (UV.IsValid())
							{
								FExprPin SafeUV = UV.NumChannels > 2 ? ApplyMask(UV, TEXT("xy"), true) : UV;
								ConnectSmart(SafeUV.Expr, SafeUV.OutputPin, TexNode, TEXT("UVs"));
							}
						}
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

			// Connect final outputs to UE5 Material Root
			CurrentOpCode.Empty();
			CurrentIsTex3DOrCube = false;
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
				{
					if (FString(Mask).Equals(TEXT("w")) && Whole->NumChannels < 4) return FExprPin();
					return Whole->NumChannels > FString(Mask).Len() ? ApplyMask(*Whole, Mask, true) : *Whole;
				}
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
				if (Domain == MD_PostProcess)
				{
					// UE4 can explicitly write opaque alpha even with BlendableOutputAlpha off.
					// UE5 otherwise zeros that channel at some blendable locations.
					const FExprPin Alpha = FindOut(TEXT("o0"), TEXT("w"));
					if (const auto* Literal = Cast<UMaterialExpressionConstant>(Alpha.Expr); Literal && Literal->R == 1.0f)
					{
						CapturedOpacityPin = Alpha;
#if !defined(UEXPLORER_HEADLESS)
						Material->BlendableOutputAlpha = true;
#endif
					}
				}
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
			else if (bIsRvtOutputShader)
			{
				FExprPin RvtBaseColor = FindOut(TEXT("o0"), TEXT("xyz"));
				FExprPin RvtAlpha;
				ResolveReg(TEXT("o0"), TEXT("w"), RvtAlpha);
				FExprPin RvtSpec, RvtRough, RvtNormXY, RvtNormZ, RvtWorldNormal;
				ResolveReg(TEXT("o2"), TEXT("x"), RvtSpec);
				ResolveReg(TEXT("o2"), TEXT("y"), RvtRough);
				ResolveReg(TEXT("o1"), TEXT("xy"), RvtNormXY);
				ResolveReg(TEXT("o2"), TEXT("z"), RvtNormZ);

				bool bHasVarAlpha = false;
				if (RvtAlpha.IsValid() && !RvtAlpha.bIsBoilerplate)
				{
					if (const UMaterialExpressionConstant* AC = Cast<UMaterialExpressionConstant>(RvtAlpha.Expr))
						bHasVarAlpha = !FMath::IsNearlyEqual(AC->R, 1.0f, 1e-4f);
					else
						bHasVarAlpha = true;
				}
				FExprPin SafeAlpha;
				if (bHasVarAlpha)
				{
					const int32 DA = FMath::Max(0, RvtAlpha.Depth - 1);
					UMaterialExpressionMax* MaxA = Spawn<UMaterialExpressionMax>(DA);
					ConnectSmart(RvtAlpha.Expr, RvtAlpha.OutputPin, MaxA, TEXT("A"));
					FExprPin Eps = MakeConst(1e-4f, DA);
					ConnectSmart(Eps.Expr, Eps.OutputPin, MaxA, TEXT("B"));
					SafeAlpha = { MaxA, TEXT(""), 1, DA, false };

					auto Unpremul = [&](FExprPin& P)
					{
						if (!P.IsValid() || P.bIsBoilerplate) return;
						const int32 DP = FMath::Max(0, FMath::Min(P.Depth, SafeAlpha.Depth) - 1);
						UMaterialExpressionDivide* Div = Spawn<UMaterialExpressionDivide>(DP);
						ConnectSmart(P.Expr, P.OutputPin, Div, TEXT("A"));
						ConnectSmart(SafeAlpha.Expr, SafeAlpha.OutputPin, Div, TEXT("B"));
						P = { Div, TEXT(""), P.NumChannels, DP, false };
					};
					Unpremul(RvtBaseColor);
					Unpremul(RvtSpec);
					Unpremul(RvtRough);
					Unpremul(RvtNormXY);
					Unpremul(RvtNormZ);
				}

				if (RvtNormXY.IsValid() && !RvtNormXY.bIsBoilerplate && RvtNormZ.IsValid() && !RvtNormZ.bIsBoilerplate)
				{
					const int32 DN = FMath::Max(0, FMath::Min(RvtNormXY.Depth, RvtNormZ.Depth) - 1);
					UMaterialExpressionAppendVector* PackN = Spawn<UMaterialExpressionAppendVector>(DN + 2);
					ConnectSmart(RvtNormXY.Expr, RvtNormXY.OutputPin, PackN, TEXT("A"));
					ConnectSmart(RvtNormZ.Expr, RvtNormZ.OutputPin, PackN, TEXT("B"));
					UMaterialExpressionMultiply* MulN = Spawn<UMaterialExpressionMultiply>(DN + 1);
					ConnectSmart(PackN, TEXT(""), MulN, TEXT("A"));
					FExprPin ScaleN = MakeConst(255.0f / 127.0f, DN + 1);
					ConnectSmart(ScaleN.Expr, ScaleN.OutputPin, MulN, TEXT("B"));
					UMaterialExpressionAdd* BiasN = Spawn<UMaterialExpressionAdd>(DN);
					ConnectSmart(MulN, TEXT(""), BiasN, TEXT("A"));
					FExprPin OffN = MakeConst(-1.0f, DN);
					ConnectSmart(OffN.Expr, OffN.OutputPin, BiasN, TEXT("B"));
					RvtWorldNormal = { BiasN, TEXT(""), 3, DN, false };
				}
				if (RvtBaseColor.IsValid() && !RvtBaseColor.bIsBoilerplate)
					ConnectToRootSmart(RvtBaseColor.Expr, RvtBaseColor.OutputPin, MP_BaseColor);
				if (RvtSpec.IsValid() && !RvtSpec.bIsBoilerplate)
					ConnectToRootSmart(RvtSpec.Expr, RvtSpec.OutputPin, MP_Specular);
				if (RvtRough.IsValid() && !RvtRough.bIsBoilerplate)
					ConnectToRootSmart(RvtRough.Expr, RvtRough.OutputPin, MP_Roughness);
				if (RvtWorldNormal.IsValid())
				{
					if (Material) Material->bTangentSpaceNormal = false;
					ConnectToRootSmart(RvtWorldNormal.Expr, RvtWorldNormal.OutputPin, MP_Normal);
				}
#if !defined(UEXPLORER_HEADLESS)
				// Also emit RuntimeVirtualTextureOutput so the landscape populates its shared RVT assets directly
				// (eliminating the empty (0,0,0,0) YCoCg -> cobalt blue feedback loop!).
				if (UMaterialExpressionRuntimeVirtualTextureOutput* RvtOut = Spawn<UMaterialExpressionRuntimeVirtualTextureOutput>(0))
				{
					if (RvtBaseColor.IsValid() && !RvtBaseColor.bIsBoilerplate)
						ConnectSmart(RvtBaseColor.Expr, RvtBaseColor.OutputPin, RvtOut, TEXT("BaseColor"));
					if (RvtSpec.IsValid() && !RvtSpec.bIsBoilerplate)
						ConnectSmart(RvtSpec.Expr, RvtSpec.OutputPin, RvtOut, TEXT("Specular"));
					if (RvtRough.IsValid() && !RvtRough.bIsBoilerplate)
						ConnectSmart(RvtRough.Expr, RvtRough.OutputPin, RvtOut, TEXT("Roughness"));
					if (RvtWorldNormal.IsValid())
						ConnectSmart(RvtWorldNormal.Expr, RvtWorldNormal.OutputPin, RvtOut, TEXT("Normal"));
					if (bHasVarAlpha)
						ConnectSmart(RvtAlpha.Expr, RvtAlpha.OutputPin, RvtOut, TEXT("Opacity"));
					if (UMaterialExpressionWorldPosition* Wp = Spawn<UMaterialExpressionWorldPosition>(1))
					{
						UMaterialExpressionComponentMask* WpZ = Spawn<UMaterialExpressionComponentMask>(1);
						if (WpZ)
						{
							WpZ->R = 0; WpZ->G = 0; WpZ->B = 1; WpZ->A = 0;
							ConnectSmart(Wp, TEXT(""), WpZ, TEXT("Input"));
							ConnectSmart(WpZ, TEXT(""), RvtOut, TEXT("WorldHeight"));
						}
					}
				}
#endif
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
						if (const UMaterialExpressionNamedRerouteUsage* Usage = Cast<UMaterialExpressionNamedRerouteUsage>(Expr))
							return Usage->Declaration ? ExtractSelf(ExtractSelf, Usage->Declaration->Input.Expression, LaneIdx, Depth + 1) : nullptr;
						if (const UMaterialExpressionNamedRerouteDeclaration* Decl = Cast<UMaterialExpressionNamedRerouteDeclaration>(Expr))
							return ExtractSelf(ExtractSelf, Decl->Input.Expression, LaneIdx, Depth + 1);
						if (const UMaterialExpressionAppendVector* App = Cast<UMaterialExpressionAppendVector>(Expr))
						{
							if (App->A.Expression && App->B.Expression)
							{
								const int32 ChA = InferExprChannels(App->A.Expression, TEXT(""), 1, Depth + 1);
								if (LaneIdx < ChA) return ExtractSelf(ExtractSelf, App->A.Expression, LaneIdx, Depth + 1);
								return ExtractSelf(ExtractSelf, App->B.Expression, LaneIdx - ChA, Depth + 1);
							}
						}
						if (const UMaterialExpressionConstant3Vector* C3 = Cast<UMaterialExpressionConstant3Vector>(Expr))
						{
							const float V = (LaneIdx == 0) ? C3->Constant.R : ((LaneIdx == 1) ? C3->Constant.G : ((LaneIdx == 2) ? C3->Constant.B : 0.0f));
							return MakeConst(V, 1).Expr;
						}
						if (const UMaterialExpressionConstant4Vector* C4 = Cast<UMaterialExpressionConstant4Vector>(Expr))
						{
							const float V = (LaneIdx == 0) ? C4->Constant.R : ((LaneIdx == 1) ? C4->Constant.G : ((LaneIdx == 2) ? C4->Constant.B : C4->Constant.A));
							return MakeConst(V, 1).Expr;
						}
						if (const UMaterialExpressionComponentMask* SubMask = Cast<UMaterialExpressionComponentMask>(Expr))
						{
							if (SubMask->Input.Expression)
							{
								int32 Picked = -1, Seen = 0;
								const uint32 Bits[4] = { SubMask->R, SubMask->G, SubMask->B, SubMask->A };
								for (int32 b = 0; b < 4; ++b)
									if (Bits[b]) { if (Seen == LaneIdx) { Picked = b; break; } ++Seen; }
								if (Picked >= 0)
									return ExtractSelf(ExtractSelf, SubMask->Input.Expression, Picked, Depth + 1);
							}
						}
						return (LaneIdx == 0) ? Expr : nullptr;
					};
					auto ConvertO2WToSm = [&](auto& Self, const FExprPin& InPin, int32& OutStaticId, bool& bOutIsDynamic, bool bUnpackedInt) -> FExprPin
					{
						if (!InPin.IsValid()) return FExprPin();
						if (const UMaterialExpressionNamedRerouteUsage* Usage = Cast<UMaterialExpressionNamedRerouteUsage>(InPin.Expr))
						{
							if (Usage->Declaration && Usage->Declaration->Input.Expression)
								return Self(Self, { Usage->Declaration->Input.Expression, TEXT(""), 1, InPin.Depth + 1, false }, OutStaticId, bOutIsDynamic, bUnpackedInt);
						}
						if (const UMaterialExpressionNamedRerouteDeclaration* Decl = Cast<UMaterialExpressionNamedRerouteDeclaration>(InPin.Expr))
						{
							if (Decl->Input.Expression)
								return Self(Self, { Decl->Input.Expression, TEXT(""), 1, InPin.Depth + 1, false }, OutStaticId, bOutIsDynamic, bUnpackedInt);
						}
						if (const UMaterialExpressionComponentMask* Mask = Cast<UMaterialExpressionComponentMask>(InPin.Expr))
						{
							if (Mask->Input.Expression && (Mask->R + Mask->G + Mask->B + Mask->A) == 1)
							{
								const int32 LaneIdx = Mask->R ? 0 : (Mask->G ? 1 : (Mask->B ? 2 : 3));
								if (const UMaterialExpressionIf* MaskIf = Cast<UMaterialExpressionIf>(Mask->Input.Expression))
								{
									UMaterialExpression* GtE = ExtractScalarLane(ExtractScalarLane, MaskIf->AGreaterThanB.Expression, LaneIdx, 0);
									UMaterialExpression* EqE = ExtractScalarLane(ExtractScalarLane, MaskIf->AEqualsB.Expression, LaneIdx, 0);
									UMaterialExpression* LtE = ExtractScalarLane(ExtractScalarLane, MaskIf->ALessThanB.Expression, LaneIdx, 0);
									int32 S1 = 1, S2 = 1, S3 = 1;
									bool D1 = false, D2 = false, D3 = false;
									FExprPin Gt = GtE ? Self(Self, { GtE, TEXT(""), 1, InPin.Depth + 1, false }, S1, D1, bUnpackedInt) : FExprPin();
									FExprPin Eq = EqE ? Self(Self, { EqE, TEXT(""), 1, InPin.Depth + 1, false }, S2, D2, bUnpackedInt) : FExprPin();
									FExprPin Lt = LtE ? Self(Self, { LtE, TEXT(""), 1, InPin.Depth + 1, false }, S3, D3, bUnpackedInt) : FExprPin();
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
											OutIf->ConstB = MaskIf->ConstB;
											if (MaskIf->A.Expression) OutIf->A.Connect(MaskIf->A.OutputIndex, MaskIf->A.Expression);
											if (MaskIf->B.Expression) OutIf->B.Connect(MaskIf->B.OutputIndex, MaskIf->B.Expression);
											ConnectSmart(Gt.Expr, Gt.OutputPin, OutIf, TEXT("AGreaterThanB"));
											if (Eq.IsValid()) ConnectSmart(Eq.Expr, Eq.OutputPin, OutIf, TEXT("AEqualsB"));
											ConnectSmart(Lt.Expr, Lt.OutputPin, OutIf, TEXT("ALessThanB"));
										}
										return { OutIf, TEXT(""), 1, FMath::Max(0, InPin.Depth), false };
									}
								}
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
							// UE 5.1+ encodes (ID | SelectiveOutputMask + 0.5) / 255 (e.g. 33.5 -> 1, 37.5 -> 5, 40.5 -> 8).
							// Floor(V + 0.05) handles both UE 4/5.0 exact integers (32.9999 -> 33) and UE 5.1+ +.5 offsets.
							OutStaticId = FMath::Clamp(FMath::FloorToInt(V + 0.05f) & 0xF, 0, 11);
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
								if (K >= 15.0f || (bUnpackedInt && FMath::IsNearlyEqual(K, 0.5f, 1e-3f))) OtherExpr = AddN->A.Expression;
							}
							if (!OtherExpr && AddN->B.Expression)
							{
								float KA = AddN->ConstA;
								if (const UMaterialExpressionConstant* CA = Cast<UMaterialExpressionConstant>(AddN->A.Expression)) KA = CA->R;
								if (KA >= 15.0f || (bUnpackedInt && FMath::IsNearlyEqual(KA, 0.5f, 1e-3f))) OtherExpr = AddN->B.Expression;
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
#if !defined(UEXPLORER_HEADLESS)
							if (FProperty* SmProp = Material->GetClass()->FindPropertyByName(TEXT("ShadingModel")))
								SmProp->ImportText_Direct(TEXT("MSM_FromMaterialExpression"), SmProp->ContainerPtrToValuePtr<void>(Material), Material, PPF_None);
#else
							Material->SetShadingModel(MSM_FromMaterialExpression);
#endif
							ConnectToRootSmart(SmPin.Expr, SmPin.OutputPin, MP_ShadingModel);
							Material->RebuildShadingModelField();
						}
						else
						{
							if (Material->IsShadingModelFromMaterialExpression())
							{
#if !defined(UEXPLORER_HEADLESS)
								if (FProperty* SmProp = Material->GetClass()->FindPropertyByName(TEXT("ShadingModel")))
									SmProp->ImportText_Direct(TEXT("MSM_DefaultLit"), SmProp->ContainerPtrToValuePtr<void>(Material), Material, PPF_None);
#endif
							}
							Material->SetShadingModel(static_cast<EMaterialShadingModel>(StaticSmId));
							if (Material->IsShadingModelFromMaterialExpression())
								ConnectToRootSmart(SmPin.Expr, SmPin.OutputPin, MP_ShadingModel);
							Material->RebuildShadingModelField();
						}
					}
				}
				if (CapturedNormalPin.IsValid())
					ConnectToRootSmart(CapturedNormalPin.Expr, CapturedNormalPin.OutputPin, MP_Normal);
				if (CapturedPixelDepthOffsetPin.IsValid() && !CapturedPixelDepthOffsetPin.bIsBoilerplate)
					ConnectToRootSmart(CapturedPixelDepthOffsetPin.Expr, CapturedPixelDepthOffsetPin.OutputPin, MP_PixelDepthOffset);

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
				else if (Material->GetShadingModels().HasShadingModel(MSM_Hair))
				{
					// ShadingModelsMaterial.ush: o5.xy = Oct(WorldNormal), o5.z = Backlit (CustomData0)
					FExprPin O5Z = FindOut(TEXT("o5"), TEXT("z"));
					if (O5Z.IsValid() && !O5Z.bIsBoilerplate)
						ConnectToRootSmart(O5Z.Expr, O5Z.OutputPin, MP_CustomData0);
				}
				else if (Material->GetShadingModels().HasShadingModel(MSM_Cloth))
				{
					// ShadingModelsMaterial.ush: o5.rgb = sqrt(FuzzColor), o5.w = Cloth amount (CustomData0)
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
						ConnectToRootSmart(O5W.Expr, O5W.OutputPin, MP_CustomData0);
				}
				else if (Material->GetShadingModels().HasShadingModel(MSM_Eye))
				{
					// ShadingModelsMaterial.ush: o5.x = SubsurfaceProfile, o5.w = 1 - IrisMask (CustomData0)
					FExprPin O5W = FindOut(TEXT("o5"), TEXT("w"));
					if (O5W.IsValid() && !O5W.bIsBoilerplate)
					{
						UMaterialExpressionOneMinus* Om = Spawn<UMaterialExpressionOneMinus>(FMath::Max(0, O5W.Depth - 1));
						ConnectSmart(O5W.Expr, O5W.OutputPin, Om, TEXT(""));
						ConnectToRootSmart(Om, TEXT(""), MP_CustomData0);
					}
				}
				else if (Material->GetShadingModels().HasShadingModel(MSM_SubsurfaceProfile))
				{
					// ShadingModelsMaterial.ush: o5.x = encoded SubsurfaceProfile ID (do not square as SubsurfaceColor)
					FExprPin O5W = FindOut(TEXT("o5"), TEXT("w"));
					if (O5W.IsValid() && !O5W.bIsBoilerplate)
					{
						const UMaterialExpressionConstant* Cw = Cast<UMaterialExpressionConstant>(O5W.Expr);
						if (!Cw || !FMath::IsNearlyEqual(Cw->R, 1.0f, 1e-4f))
							ConnectToRootSmart(O5W.Expr, O5W.OutputPin, MP_Opacity);
					}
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
					if (Material->BlendMode == BLEND_Translucent && !bIsUnlit && Material->MaterialDomain == MD_Surface &&
						CapturedBaseColorPin.IsValid() && O0Pin.Expr != CapturedBaseColorPin.Expr)
					{
						// Preserve inner emissive/energy output when O0 differs from BaseColor (e.g. M_Nex_Core_Shattered, M_Skyfire_energygrid_master)
						ConnectToRootSmart(O0Pin.Expr, O0Pin.OutputPin, MP_EmissiveColor);
					}
				}
				if ((Material->BlendMode == BLEND_Translucent || Material->BlendMode == BLEND_Additive) && !bIsUnlit && Material->MaterialDomain == MD_Surface)
				{
					if (CapturedBaseColorPin.IsValid())
					{
						ConnectToRootSmart(CapturedBaseColorPin.Expr, CapturedBaseColorPin.OutputPin, MP_BaseColor);
						if (Material->BlendMode == BLEND_Translucent && Material->TranslucencyLightingMode == TLM_VolumetricNonDirectional)
							Material->TranslucencyLightingMode = TLM_SurfacePerPixelLighting;
					}
					if (Material->BlendMode == BLEND_Translucent)
					{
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

			if ((Material->BlendMode == BLEND_Translucent || Material->BlendMode == BLEND_AlphaComposite || Material->BlendMode == BLEND_AlphaHoldout) && !CapturedOpacityPin.IsValid())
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
			// Cooked shader maps may pair a sprite PS with a local mesh VS. Its
			// manual-fetch UV buffer is material input, not sprite setup data.
			const bool bLocalMeshInputs = VertexShaderAsm.Contains(TEXT("dcl_input v0.xyz")) &&
				VertexShaderAsm.Contains(TEXT("vertex_id")) && VertexShaderAsm.Contains(TEXT("dcl_resource_buffer"));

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

			// Bail out immediately if VS doesn't touch Material CB, MPC CB, Time, CameraPositionWS (SplineThicken), Trig, Texture, or UV-driven vector math
			if (!VertexShaderAsm.Contains(MaterialCbPrefix + TEXT("[")) &&
				(MpcCbPrefix.IsEmpty() || !VertexShaderAsm.Contains(MpcCbPrefix + TEXT("["))) &&
				!VertexShaderAsm.Contains(ViewCbPrefix + TEXT("[142]")) &&
				!VertexShaderAsm.Contains(ViewCbPrefix + TEXT("[67]")) &&
				!VertexShaderAsm.Contains(TEXT("-") + ViewCbPrefix + TEXT("[70]")) &&
				!VertexShaderAsm.Contains(TEXT("sincos")) &&
				!VertexShaderAsm.Contains(TEXT("sample_l")) &&
				!(VertexShaderAsm.Contains(TEXT("dp2")) && VertexShaderAsm.Contains(TEXT("sqrt"))))
			{
				UE_LOG(LogUExplorerShaderTranslator, Log,
					TEXT("TranslateVertexWpo bailed out for '%s' (no %s[, %s[142], sincos, sample_l, or dp2+sqrt in VS)"),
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
			const bool bHasIsmTransformSig = VertexShaderAsm.Contains(TEXT("v5.xyzw")) && VertexShaderAsm.Contains(TEXT("v6.xyzw")) && VertexShaderAsm.Contains(TEXT("v7.xyzw"));
			for (const FString& Line : Lines)
			{
				if (Line.Contains(TEXT("Output signature:"))) break;
				if (!Line.Contains(TEXT("ATTRIBUTE"))) continue;
				TArray<FString> Fields;
				Line.Replace(TEXT("//"), TEXT("")).ParseIntoArrayWS(Fields);
				if (Fields.Num() >= 4 && Fields[0] == TEXT("ATTRIBUTE"))
				{
					if (Fields[1] == TEXT("0"))
						InputSemantics.Add(FString(TEXT("v")) + Fields[3], EInputSemantic::LocalPosition);
					else if (bHasIsmTransformSig && Fields[1] == TEXT("3"))
						InputSemantics.Add(FString(TEXT("v")) + Fields[3], EInputSemantic::VertexColor);
					else if (bHasIsmTransformSig && Fields[1] == TEXT("13"))
						InputSemantics.Add(FString(TEXT("v")) + Fields[3], EInputSemantic::InstancedPerInstanceData);
				}
			}

			const int32 StartNodeCount = NodeCounter;
			FString PreViewAddDst;
			FString VsTranslatedWorldPosReg;
			FString VsTranslatedWorldPosMask;
			TSet<FString> ObjPosRegs;
			TSet<FString> PrimBasisRegs;
			TSet<FString> InterleavedPhase1Lanes;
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
						FString EffTexSwiz = ComputeEffectiveSwizzle(TexSwiz, false);
						if (CurrentDstMask.Len() > 1 && EffTexSwiz.Len() >= CurrentDstMask.Len())
						{
							FString Mapped = EffTexSwiz.Left(CurrentDstMask.Len());
							if (!Mapped.Equals(TEXT("xyz")))
								BasisPin = ApplyMask(BasisPin, Mapped, true);
						}
						else if (!CurrentDstMask.IsEmpty() && CurrentDstMask.Len() < 3)
						{
							BasisPin = ApplyMask(BasisPin, CurrentDstMask, true);
						}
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
						FExprPin ObjPin = MakeDemotedWS(ObjPos, 7);
						FString EffTexSwiz = ComputeEffectiveSwizzle(TexSwiz, false);
						if (CurrentDstMask.Len() == 1)
						{
							static const TCHAR CompChars[4] = { TEXT('x'), TEXT('y'), TEXT('z'), TEXT('w') };
							ObjPin = ApplyMask(ObjPin, FString::Chr(CompChars[FMath::Clamp(CompIdx, 0, 2)]), true);
						}
						else if (CurrentDstMask.Len() > 1 && !TexSwiz.IsEmpty())
						{
							FString Mapped;
							for (int32 mk = 0; mk < CurrentDstMask.Len(); ++mk)
							{
								const int32 LaneIdx = FMath::Clamp(SwizzleCharToIndex(CurrentDstMask[mk]), 0, 3);
								const TCHAR SrcCh = TexSwiz.IsValidIndex(LaneIdx) ? NormalizeSwizzleChar(TexSwiz[LaneIdx]) : TEXT("xyzw")[LaneIdx];
								Mapped.AppendChar(SrcCh == TEXT('w') ? TEXT('z') : SrcCh);
							}
							if (!Mapped.Equals(TEXT("xyz")))
								ObjPin = ApplyMask(ObjPin, Mapped, true);
						}
						SetReg(InInst.Args[0], ObjPin);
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
					if (RowOff >= 28 || (RowOff == 27 && CompIdx != 3))
					{
						// CustomPrimitiveData / trailing per-instance rows default to 0.0 when unbound
						// (avoid tainting additive WPO terms like M_Curie_PropagationArc as boilerplate).
						SetReg(InInst.Args[0], MakeConst(0.0f, 8));
					}
					else
					{
						// Unmapped structured primitive rows (e.g. lightmap/instancing metadata) -> boilerplate
						FExprPin Bp; Bp.bIsBoilerplate = true;
						SetReg(InInst.Args[0], Bp);
					}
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
						(CurrentDstMask.IsEmpty() || CurrentDstMask.Equals(TEXT("xyzw"))) &&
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
						if (const int32* TrackedUv1 = UvIdxRegs.Find(IdxK))
						{
							UMaterialExpressionTextureCoordinate* UV1 = Spawn<UMaterialExpressionTextureCoordinate>(8);
							if (UV1) UV1->CoordinateIndex = *TrackedUv1;
							FExprPin UvPin1 = { UV1, TEXT(""), 2, 8, false };
							if (CurrentDstMask.Len() == 1)
							{
								const int32 LaneIdx = SwizzleCharToIndex(CurrentDstMask[0]);
								const TCHAR Ch = SrcSw.IsValidIndex(LaneIdx) ? NormalizeSwizzleChar(SrcSw[LaneIdx]) : CurrentDstMask[0];
								UvPin1 = ApplyMask(UvPin1, (Ch == TEXT('y') || Ch == TEXT('w')) ? TEXT("y") : TEXT("x"), true);
								SetReg(Inst.Args[0], UvPin1);
							}
							else
							{
								FString Mapped1;
								for (int32 k = 0; k < CurrentDstMask.Len(); ++k)
								{
									const int32 LaneIdx = FMath::Clamp(SwizzleCharToIndex(CurrentDstMask[k]), 0, 3);
									const TCHAR Ch = SrcSw.IsValidIndex(LaneIdx) ? NormalizeSwizzleChar(SrcSw[LaneIdx]) : TEXT("xyzw")[LaneIdx];
									Mapped1.AppendChar((Ch == TEXT('y') || Ch == TEXT('w')) ? TEXT('y') : TEXT('x'));
								}
								SetReg(Inst.Args[0], Mapped1.Equals(TEXT("xy")) ? UvPin1 : ApplyMask(UvPin1, Mapped1, true));
							}
							FString UvDstBase, UvDstMask;
							SplitRegSwizzle(Inst.Args[0], UvDstBase, UvDstMask);
							if (CurrentDstMask.IsEmpty())
							{
								for (TCHAR Ch : TEXT("xyzw"))
									if (Ch) InterleavedPhase1Lanes.Add(FString::Printf(TEXT("%s.%c"), *UvDstBase, Ch));
							}
							else
							{
								for (int32 ci = 0; ci < CurrentDstMask.Len(); ++ci)
									InterleavedPhase1Lanes.Add(FString::Printf(TEXT("%s.%c"), *UvDstBase, CurrentDstMask[ci]));
							}
							ClearVfIdxForDst(Inst.Args[0]);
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
					// Allow interleaved instructions (e.g. tangent/normal interleaved or `mul o1.w`) by tracing Args[3] back through mad <- mul.
					auto HasInterleavedBasisChain = [&]() -> bool
					{
						if (Inst.OpCode != TEXT("mad") || Inst.Args.Num() < 4 || CurrentDstMask.Len() != 3 || vi < 2)
							return false;
						if (VsInsts[vi - 1].OpCode == TEXT("mad") && VsInsts[vi - 2].OpCode == TEXT("mul"))
							return true;
						FString PrevBase, PrevSwiz;
						SplitRegSwizzle(Inst.Args[3], PrevBase, PrevSwiz);
						for (int32 pj = vi - 1; pj >= FMath::Max(0, vi - 10); --pj)
						{
							const auto& PrevInst = VsInsts[pj];
							if (PrevInst.Args.Num() < 1) continue;
							FString PDstB, PDstM;
							SplitRegSwizzle(PrevInst.Args[0], PDstB, PDstM);
							if (!PDstB.Equals(PrevBase, ESearchCase::IgnoreCase)) continue;
							if (PrevInst.OpCode != TEXT("mad") || PrevInst.Args.Num() < 4) return false;
							FString MulBase, MulSwiz;
							SplitRegSwizzle(PrevInst.Args[3], MulBase, MulSwiz);
							for (int32 mj = pj - 1; mj >= FMath::Max(0, pj - 8); --mj)
							{
								const auto& MulInst = VsInsts[mj];
								if (MulInst.Args.Num() < 1) continue;
								FString MDstB, MDstM;
								SplitRegSwizzle(MulInst.Args[0], MDstB, MDstM);
								if (!MDstB.Equals(MulBase, ESearchCase::IgnoreCase)) continue;
								return MulInst.OpCode == TEXT("mul");
							}
							return false;
						}
						return false;
					};
					if (HasInterleavedBasisChain())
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
						// Match PreViewTranslation in either operand (UE 4.17-4.23 emits add r, cbView[70], cbPrim[3]!).
						const bool bPvIn2 = Inst.Args[2].Contains(ViewCbPrefix + TEXT("[70]")) && !Inst.Args[2].StartsWith(TEXT("-"));
						const bool bPvIn1 = !bPvIn2 && Inst.Args[1].Contains(ViewCbPrefix + TEXT("[70]")) && !Inst.Args[1].StartsWith(TEXT("-"));
						if (bPvIn1 || bPvIn2)
						{
							FString DstBase, DstMask;
							SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
							const FString& OtherArg = bPvIn2 ? Inst.Args[1] : Inst.Args[2];
							FString ObjBase, ObjSwiz;
							SplitRegSwizzle(OtherArg, ObjBase, ObjSwiz);

							// Ordering A: ObjPos + PreViewTranslation (before Local*M + ...) — supports both GPUScene ObjPosRegs and UE4.17-4.23 cbPrim[3].
							const bool bIsPrimCbObjPos = ObjBase.StartsWith(TEXT("cb"), ESearchCase::IgnoreCase) &&
								ObjBase.EndsWith(TEXT("[3]")) && !ObjBase.StartsWith(ViewCbPrefix + TEXT("["), ESearchCase::IgnoreCase) &&
								!ObjBase.StartsWith(MaterialCbPrefix + TEXT("["), ESearchCase::IgnoreCase);
							if (ObjPosRegs.Contains(ObjBase) || bIsPrimCbObjPos)
							{
								PreViewAddDst = DstBase;
								FString ObjEff = ComputeEffectiveSwizzle(ObjSwiz, false);
								UMaterialExpressionObjectPositionWS* ObjPos = Spawn<UMaterialExpressionObjectPositionWS>(8);
								FExprPin ObjPin = MakeDemotedWS(ObjPos, 7);
								if (ObjPosRegs.Contains(ObjBase))
								{
									if (ObjEff.Len() == 3)
										SetReg(ObjBase + TEXT(".") + ObjEff, ObjPin);
									else
										SetReg(ObjBase + TEXT(".xyz"), ObjPin);
								}
								continue;
							}
							// Ordering B: (Local*M + ObjPos) + PreViewTranslation (e.g. precise LocalVF)
							VsTranslatedWorldPosReg = DstBase;
							VsTranslatedWorldPosMask = DstMask.IsEmpty() ? TEXT("xyz") : DstMask;
							bInWpoRegion = true;
							UMaterialExpressionWorldPosition* Twp = Spawn<UMaterialExpressionWorldPosition>(8);
							if (Twp) Twp->WorldPositionShaderOffset = WPT_CameraRelative;
							SetReg(Inst.Args[0], MakeDemotedWS(Twp, 7));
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
								UMaterialExpressionWorldPosition* Twp = Spawn<UMaterialExpressionWorldPosition>(8);
								if (Twp) Twp->WorldPositionShaderOffset = WPT_CameraRelative;
								SetReg(Inst.Args[0], MakeDemotedWS(Twp, 7));
								continue;
							}
						}
					}
					// FInstancedStaticMeshVertexFactory: dp4 r.x, v0, v5; dp4 r.y, v0, v6; dp4 r.z, v0, v7; add r.xyz, r.xyz, PreViewTranslation
					if (Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3 &&
						Inst.Args[2].Contains(ViewCbPrefix + TEXT("[70]")) && !Inst.Args[2].StartsWith(TEXT("-")) &&
						vi >= 3 && VsInsts[vi - 3].OpCode == TEXT("dp4") && VsInsts[vi - 2].OpCode == TEXT("dp4") && VsInsts[vi - 1].OpCode == TEXT("dp4") &&
						VsInsts[vi - 3].Args.Num() >= 3 && VsInsts[vi - 3].Args[2].StartsWith(TEXT("v5")))
					{
						FString DstBase, DstMask;
						SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
						VsTranslatedWorldPosReg = DstBase;
						VsTranslatedWorldPosMask = DstMask.IsEmpty() ? TEXT("xyz") : DstMask;
						bInWpoRegion = true;
						bUsingInstancedMeshVf = true;
						UMaterialExpressionWorldPosition* Twp = Spawn<UMaterialExpressionWorldPosition>(8);
						if (Twp) Twp->WorldPositionShaderOffset = WPT_CameraRelative;
						SetReg(Inst.Args[0], MakeDemotedWS(Twp, 7));
						continue;
					}
					// If Phase 1 arithmetic overwrote an ObjPos register (e.g. ObjPos + Local*M -> AWP), it is no longer raw ObjPos
					auto IsInterleavedPhase1MaterialMath = [&]() -> bool
					{
						if (Inst.Args.Num() < 2) return false;
						const bool bAllowedOp =
							Inst.OpCode == TEXT("dp2") || Inst.OpCode == TEXT("dp3") || Inst.OpCode == TEXT("sqrt") || Inst.OpCode == TEXT("rsq") ||
							Inst.OpCode == TEXT("round_ne") || Inst.OpCode == TEXT("round_ni") || Inst.OpCode == TEXT("round_pi") ||
							Inst.OpCode == TEXT("frc") || Inst.OpCode == TEXT("div") || Inst.OpCode == TEXT("mul") ||
							Inst.OpCode == TEXT("add") || Inst.OpCode == TEXT("mad") || Inst.OpCode == TEXT("min") || Inst.OpCode == TEXT("max") ||
							Inst.OpCode == TEXT("sincos") || Inst.OpCode == TEXT("mov");
						if (!bAllowedOp) return false;
						FString DstB, DstM;
						SplitRegSwizzle(Inst.Args[0], DstB, DstM);
						if (DstB.IsEmpty() || DstB.StartsWith(TEXT("o")) || DstB.Equals(TEXT("null"), ESearchCase::IgnoreCase)) return false;
						if ((PrimBasisRegs.Contains(DstB) && !DstM.Equals(TEXT("w"))) || ObjPosRegs.Contains(DstB) || (!PreViewAddDst.IsEmpty() && DstB.Equals(PreViewAddDst))) return false;
						bool bReadsTrigger = false;
						for (int32 ai = 1; ai < Inst.Args.Num(); ++ai)
						{
							FString Arg = Inst.Args[ai].TrimStartAndEnd();
							if (Arg.StartsWith(TEXT("-"))) Arg.RightChopInline(1);
							if (Arg.StartsWith(TEXT("|")) && Arg.EndsWith(TEXT("|"))) Arg = Arg.Mid(1, Arg.Len() - 2);
							if (Arg.StartsWith(TEXT("v0")) || Arg.StartsWith(TEXT("v1")) || Arg.StartsWith(TEXT("v2")))
								return false;
							FString AB, ASw;
							SplitRegSwizzle(Arg, AB, ASw);
							if (AB.StartsWith(TEXT("t")) && AB.Len() >= 2 && FChar::IsDigit(AB[1])) return false;
							if (!MaterialCbPrefix.IsEmpty() && Arg.Contains(MaterialCbPrefix + TEXT("["))) bReadsTrigger = true;
							else if (!ViewCbPrefix.IsEmpty() && Arg.Contains(ViewCbPrefix + TEXT("[142]"))) bReadsTrigger = true;
							else if ((Inst.OpCode == TEXT("dp3") || Inst.OpCode == TEXT("mov")) && PrimBasisRegs.Contains(AB)) bReadsTrigger = true;
							else if (Inst.OpCode == TEXT("mov") && Arg.StartsWith(TEXT("l(")))
							{
								for (TCHAR Ch : TEXT("xyzw"))
									if (Ch && InterleavedPhase1Lanes.Contains(FString::Printf(TEXT("%s.%c"), *DstB, Ch)))
										bReadsTrigger = true;
							}
							else
							{
								const FString EffSw = ComputeEffectiveSwizzle(ASw, false);
								for (int32 ci = 0; ci < EffSw.Len(); ++ci)
								{
									if (InterleavedPhase1Lanes.Contains(FString::Printf(TEXT("%s.%c"), *AB, EffSw[ci])))
										bReadsTrigger = true;
								}
							}
						}
						if (!bReadsTrigger) return false;
						if (DstM.IsEmpty())
						{
							for (TCHAR Ch : TEXT("xyzw"))
								if (Ch) InterleavedPhase1Lanes.Add(FString::Printf(TEXT("%s.%c"), *DstB, Ch));
						}
						else
						{
							for (int32 ci = 0; ci < DstM.Len(); ++ci)
								InterleavedPhase1Lanes.Add(FString::Printf(TEXT("%s.%c"), *DstB, DstM[ci]));
						}
						return true;
					};
					if (IsInterleavedPhase1MaterialMath())
					{
						// Fall through to Phase 2 so FXC-interleaved UV/ObjectScale/parameter math before AWP is preserved.
					}
					else
					{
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
				}

				// Phase 2: Translate WPO math between TranslatedWorldPosition and clip-space projection
				// Allow late TangentToWorld 3x3 basis transform emitted after TWP add (e.g. M_HarvestingHelperTrees)
				auto HasPrecedingBasisMulMad = [&]() -> bool
				{
					bool bSawMad = false;
					for (int32 back = vi - 1; back >= FMath::Max(0, vi - 12); --back)
					{
						if (!bSawMad && VsInsts[back].OpCode == TEXT("mad") && VsInsts[back].Args.Num() >= 4)
							bSawMad = true;
						else if (bSawMad && VsInsts[back].OpCode == TEXT("mul") && VsInsts[back].Args.Num() >= 3)
							return true;
					}
					return false;
				};
				if (Inst.OpCode == TEXT("mad") && Inst.Args.Num() >= 4 && CurrentDstMask.Len() == 3 && HasPrecedingBasisMulMad())
				{
					FString FacB, FacSw, MatRowB, MatRowSwiz, DstB, DstM, AddB, AddSw;
					SplitRegSwizzle(Inst.Args[1], FacB, FacSw);
					SplitRegSwizzle(Inst.Args[2], MatRowB, MatRowSwiz);
					SplitRegSwizzle(Inst.Args[0], DstB, DstM);
					SplitRegSwizzle(Inst.Args[3], AddB, AddSw);
					if (!VsTranslatedWorldPosReg.IsEmpty() && AddB.Equals(VsTranslatedWorldPosReg, ESearchCase::IgnoreCase))
					{
						// Final WPO accumulation (mad rTWP, a, b, rTWP), not a late TangentToWorld basis row
					}
					else
					{
					const bool bIsMatBasisRow = PrimBasisRegs.Contains(MatRowB);
					const bool bIsTangentBasis = VsTangentLocalRegs.Contains(FacB);
					const bool bIsNormalBasis = !bIsTangentBasis && VsNormalLocalRegs.Contains(FacB);
					const bool bIsBinormalBasis = !bIsTangentBasis && !bIsNormalBasis && VsBinormalLocalRegs.Contains(FacB);
					if (bIsMatBasisRow && (bIsTangentBasis || bIsNormalBasis || bIsBinormalBasis))
					{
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
						UMaterialExpressionCrossProduct* CrossNode = Spawn<UMaterialExpressionCrossProduct>(7);
						ConnectSmart(CachedVertexNormalWS, TEXT(""), CrossNode, TEXT("A"));
						ConnectSmart(CachedVertexTangentWS, TEXT(""), CrossNode, TEXT("B"));
						FExprPin CrossPin = { CrossNode, TEXT(""), 3, 7, false };
						if (!OutSwiz.Equals(TEXT("xyz"))) CrossPin = ApplyMask(CrossPin, OutSwiz, true);
						SetReg(Inst.Args[0], CrossPin);
						continue;
					}
					}
				}
				// FInstancedStaticMeshVertexFactory: dp3 r.x, v, v5; dp3 r.y, v, v6; dp3 r.z, v, v7 -> TransformLocalVectorToWorld(v)
				if (bUsingInstancedMeshVf && Inst.OpCode == TEXT("dp3") && Inst.Args.Num() >= 3 &&
					Inst.Args[2].StartsWith(TEXT("v5")) &&
					vi + 2 < VsInsts.Num() && VsInsts[vi + 1].OpCode == TEXT("dp3") && VsInsts[vi + 2].OpCode == TEXT("dp3") &&
					VsInsts[vi + 1].Args.Num() >= 3 && VsInsts[vi + 1].Args[2].StartsWith(TEXT("v6")) &&
					VsInsts[vi + 2].Args.Num() >= 3 && VsInsts[vi + 2].Args[2].StartsWith(TEXT("v7")))
				{
					FExprPin VecIn = ResolveOperand(Inst.Args[1]);
					if (VecIn.IsValid())
					{
						UMaterialExpressionTransform* Xf = Spawn<UMaterialExpressionTransform>(FMath::Max(0, VecIn.Depth - 1));
						if (Xf)
						{
							Xf->TransformSourceType = TRANSFORMSOURCE_Local;
							Xf->TransformType = TRANSFORM_World;
							ConnectSmart(VecIn.Expr, VecIn.OutputPin, Xf, TEXT(""));
						}
						FString D0, M0;
						SplitRegSwizzle(Inst.Args[0], D0, M0);
						SetReg(D0 + TEXT(".xyz"), { Xf, TEXT(""), 3, FMath::Max(0, VecIn.Depth - 1), false });
						vi += 2;
						continue;
					}
				}
				// Recognize the hash before the primitive row tracker consumes its literal imad.
				if (Inst.OpCode == TEXT("imad") && TryHandleRand3DPCG16AndBitAnd(VsInsts, vi))
					continue;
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
					if (!bLocalMeshInputs && (PsVertexFactory.Contains(TEXT("NiagaraSprite")) || PsVertexFactory.Contains(TEXT("ParticleSprite"))))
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
				{
					ClearVfIdxForDst(Inst.Args[0]);
					// Clear Phase 1 basis/tangent tags once material math overwrites a register's xyz lanes
					// (prevents late TangentToWorld from hijacking WPO math like M_StormEye vi=120).
					FString OverB, OverM;
					SplitRegSwizzle(Inst.Args[0], OverB, OverM);
					if (!OverB.IsEmpty() && !OverB.Equals(TEXT("null"), ESearchCase::IgnoreCase) &&
						(OverM.IsEmpty() || OverM.Contains(TEXT("x")) || OverM.Contains(TEXT("y")) || OverM.Contains(TEXT("z"))))
					{
						PrimBasisRegs.Remove(OverB);
						VsTangentLocalRegs.Remove(OverB);
						VsNormalLocalRegs.Remove(OverB);
						VsBinormalLocalRegs.Remove(OverB);
					}
				}

				if (Inst.OpCode == TEXT("and") && TryHandleRand3DPCG16AndBitAnd(VsInsts, vi))
					continue;

				// Phase 2 screen-space ViewportUV projection: TWP -> View[0..3] -> div xy/z -> View[66] -> View[132]/View[129] -> View[130].zw
				if (Inst.OpCode == TEXT("mul") && Inst.Args.Num() >= 3 && !VsTranslatedWorldPosReg.IsEmpty() &&
					Inst.Args[2].Contains(ViewCbPrefix + TEXT("[1]")) && vi + 7 < VsInsts.Num() &&
					VsInsts[vi + 1].OpCode == TEXT("mad") && VsInsts[vi + 1].Args.Num() >= 4 && VsInsts[vi + 1].Args[2].Contains(ViewCbPrefix + TEXT("[0]")) &&
					VsInsts[vi + 2].OpCode == TEXT("mad") && VsInsts[vi + 2].Args.Num() >= 4 && VsInsts[vi + 2].Args[2].Contains(ViewCbPrefix + TEXT("[2]")) &&
					VsInsts[vi + 3].OpCode == TEXT("add") && VsInsts[vi + 3].Args.Num() >= 3 && VsInsts[vi + 3].Args[2].Contains(ViewCbPrefix + TEXT("[3]")) &&
					VsInsts[vi + 4].OpCode == TEXT("div") &&
					VsInsts[vi + 5].OpCode == TEXT("mad") && VsInsts[vi + 5].Args.Num() >= 4 && VsInsts[vi + 5].Args[2].Contains(ViewCbPrefix + TEXT("[66]")) &&
					VsInsts[vi + 6].OpCode == TEXT("mad") && VsInsts[vi + 6].Args.Num() >= 4 && VsInsts[vi + 6].Args[2].Contains(ViewCbPrefix + TEXT("[132]")) &&
					VsInsts[vi + 7].OpCode == TEXT("mul") && VsInsts[vi + 7].Args.Num() >= 3 && VsInsts[vi + 7].Args[2].Contains(ViewCbPrefix + TEXT("[130]")))
				{
					UMaterialExpression* SpNode = SpawnByClassPath(TEXT("/Script/Engine.MaterialExpressionScreenPosition"), 8);
					if (SpNode)
					{
						SetReg(VsInsts[vi + 7].Args[0], { SpNode, TEXT("ViewportUV"), 2, 8, false });
						vi += 7;
						continue;
					}
				}

				// AbsoluteWorldPosition = TranslatedWorldPosition - PreViewTranslation (<ViewCb>[70])
				if (Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3 &&
					Inst.Args[2].Contains(TEXT("-") + ViewCbPrefix + TEXT("[70]")))
				{
					FString Base1, Sw1, Base2, Sw2;
					SplitRegSwizzle(Inst.Args[1], Base1, Sw1);
					SplitRegSwizzle(Inst.Args[2], Base2, Sw2);
					const bool bNeg1 = Base1.StartsWith(TEXT("-"));
					const FString Clean1 = bNeg1 ? Base1.Mid(1) : Base1;
					if (!bNeg1 && !VsTranslatedWorldPosReg.IsEmpty() && Clean1.Equals(VsTranslatedWorldPosReg, ESearchCase::IgnoreCase))
					{
						FString Eff2 = ComputeEffectiveSwizzle(Sw2, false);
						UMaterialExpressionWorldPosition* WP = Spawn<UMaterialExpressionWorldPosition>(8);
						FExprPin WpPin = MakeDemotedWS(WP, 7);
						if (!Eff2.IsEmpty() && !Eff2.Equals(TEXT("xyz"))) WpPin = ApplyMask(WpPin, Eff2, true);
						SetReg(Inst.Args[0], WpPin);
						continue;
					}
					if (bNeg1 && (VsTranslatedWorldPosReg.IsEmpty() || !Clean1.Equals(VsTranslatedWorldPosReg, ESearchCase::IgnoreCase)))
					{
						// -X - PreViewTranslation == CameraPositionWS - X (since PreViewTranslation == -WorldCameraOrigin in UE4)
						const FString CamKey = ViewCbPrefix + TEXT("[67]");
						FExprPin CamPin;
						if (FExprPin* Cached = ParamCache.Find(CamKey))
						{
							CamPin = *Cached;
						}
						else
						{
							CamPin = MakeDemotedWS(Spawn<UMaterialExpressionCameraPositionWS>(8), 7);
							ParamCache.Add(CamKey, CamPin);
						}
						FString Eff2 = ComputeEffectiveSwizzle(Sw2, false);
						if (!Eff2.IsEmpty() && !Eff2.Equals(TEXT("xyz"))) CamPin = ApplyMask(CamPin, Eff2, true);
						const FString PosArg = Sw1.IsEmpty() ? Clean1 : (Clean1 + TEXT(".") + Sw1);
						FExprPin PosPin = ResolveOperand(PosArg);
						if (PosPin.IsValid() && CamPin.IsValid())
						{
							UMaterialExpressionSubtract* SubNode = Spawn<UMaterialExpressionSubtract>(7);
							ConnectSmart(CamPin.Expr, CamPin.OutputPin, SubNode, TEXT("A"));
							ConnectSmart(PosPin.Expr, PosPin.OutputPin, SubNode, TEXT("B"));
							SetReg(Inst.Args[0], { SubNode, TEXT(""), FMath::Max(CamPin.NumChannels, PosPin.NumChannels), 7, false });
							continue;
						}
					}
					FExprPin Kept = ResolveOperand(Inst.Args[1]);
					if (Kept.IsValid() || Kept.bIsBoilerplate)
					{
						SetReg(Inst.Args[0], Kept);
						continue;
					}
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

				// Simplex corner ranking uses a vector compare twice: the rotated mask
				// AND float-one, and its unrotated complement. A scalar If loses lanes.
				if (Inst.OpCode == TEXT("ge") && Inst.Args.Num() == 3 && vi + 2 < VsInsts.Num() &&
					Inst.Args[0].EndsWith(TEXT(".xyz")))
				{
					const auto& Mask = VsInsts[vi + 1];
					const auto& Select = VsInsts[vi + 2];
					const FString Base = Inst.Args[0].LeftChop(4);
					uint32 Bits[4] = {};
					float Zero[4] = {}, One[4] = {};
					if (Mask.OpCode == TEXT("and") && Mask.Args.Num() == 3 && Mask.Args[0].EndsWith(TEXT(".xyz")) &&
						Mask.Args[1] == Base + TEXT(".yzxy") && TryParseUInt32Array4(Mask.Args[2], Bits) &&
						Bits[0] == 0x3f800000 && Bits[1] == Bits[0] && Bits[2] == Bits[0] &&
						Select.OpCode == TEXT("movc") && Select.Args.Num() == 4 && Select.Args[0] == Inst.Args[0] &&
						Select.Args[1] == Base + TEXT(".xyzx") && TryParseLiteralArray4(Select.Args[2], Zero) &&
						TryParseLiteralArray4(Select.Args[3], One) && Zero[0] == 0 && Zero[1] == 0 && Zero[2] == 0 &&
						One[0] == 1 && One[1] == 1 && One[2] == 1)
					{
						const FExprPin A = ResolveOperand(Inst.Args[1]);
						const FExprPin B = ResolveOperand(Inst.Args[2]);
						if (A.IsValid() && B.IsValid() && A.NumChannels == 3 && B.NumChannels == 3)
						{
							const int32 D = FMath::Max(1, FMath::Min(A.Depth, B.Depth) - 1);
							// Native UE Step(Y, X) returns (X >= Y) ? 1 : 0, matching HLSL step(rhs, lhs).
							UMaterialExpressionStep* Rank = Spawn<UMaterialExpressionStep>(D);
							ConnectSmart(B.Expr, B.OutputPin, Rank, TEXT("Y"));
							ConnectSmart(A.Expr, A.OutputPin, Rank, TEXT("X"));
							auto* Inverse = Spawn<UMaterialExpressionSubtract>(D - 1);
							Inverse->ConstA = 1.0f;
							ConnectSmart(Rank, TEXT(""), Inverse, TEXT("B"));
							SetReg(Mask.Args[0], ApplyMask({ Rank, TEXT(""), 3, D, false }, TEXT("yzx"), true));
							SetReg(Select.Args[0], { Inverse, TEXT(""), 3, D - 1, false });
							vi += 2;
							continue;
						}
					}
				}
				// Fuse VS Pow: both (ge; log; mul; exp) and (log; ge; mul; exp)
				if (vi + 3 < VsInsts.Num() &&
					((Inst.OpCode == TEXT("ge") && VsInsts[vi + 1].OpCode == TEXT("log")) ||
					 (Inst.OpCode == TEXT("log") && VsInsts[vi + 1].OpCode == TEXT("ge"))) &&
					VsInsts[vi + 2].OpCode == TEXT("mul") &&
					VsInsts[vi + 3].OpCode == TEXT("exp") &&
					VsInsts[vi + 2].Args.Num() >= 3 && VsInsts[vi + 3].Args.Num() >= 2 &&
					VsInsts[vi + 2].Args[0] == VsInsts[vi + 3].Args[0])
				{
					const FDxbcInstruction& GeInst = (Inst.OpCode == TEXT("ge")) ? Inst : VsInsts[vi + 1];
					const FDxbcInstruction& LogInst = (Inst.OpCode == TEXT("log")) ? Inst : VsInsts[vi + 1];
					SetActiveInst(LogInst);
					FExprPin BasePin = ResolveOperand(LogInst.Args[1]);
					if (BasePin.IsValid() && !BasePin.bIsBoilerplate)
					{
						SetActiveInst(VsInsts[vi + 2]);
						FString LogDstB, LogDstM, M1B, M1S;
						SplitRegSwizzle(LogInst.Args[0], LogDstB, LogDstM);
						SplitRegSwizzle(VsInsts[vi + 2].Args[1], M1B, M1S);
						const bool bArg1Log = !LogDstB.IsEmpty() && M1B.Equals(LogDstB);
						const FString& ExpArg = bArg1Log ? VsInsts[vi + 2].Args[2] : VsInsts[vi + 2].Args[1];
						float ExpLit = 0.0f;
						const bool bLitExp = TryParseSingleLiteral(ExpArg, ExpLit);
						FExprPin ExpPin = bLitExp ? FExprPin() : ResolveOperand(ExpArg);
						const int32 Dp = FMath::Max(1, BasePin.Depth - 1);
						UMaterialExpressionPower* PowN = Spawn<UMaterialExpressionPower>(Dp);
						if (PowN)
						{
							ConnectSmart(BasePin.Expr, BasePin.OutputPin, PowN, TEXT("Base"));
							if (bLitExp) PowN->ConstExponent = ExpLit;
							else if (ExpPin.IsValid()) ConnectSmart(ExpPin.Expr, ExpPin.OutputPin, PowN, TEXT("Exp"));
						}
						SetActiveInst(VsInsts[vi + 3]);
						FExprPin PowPin = { PowN, TEXT(""), BasePin.NumChannels, Dp, false };
						if (VsInsts[vi + 3].bSaturate)
						{
							UMaterialExpressionSaturate* SatN = Spawn<UMaterialExpressionSaturate>(FMath::Max(0, Dp - 1));
							ConnectSmart(PowPin.Expr, PowPin.OutputPin, SatN, TEXT(""));
							PowPin = { SatN, TEXT(""), PowPin.NumChannels, FMath::Max(0, Dp - 1), false };
						}
						SetReg(VsInsts[vi + 3].Args[0], PowPin);
						FString CondB, CondM;
						SplitRegSwizzle(GeInst.Args[0], CondB, CondM);
						if (CondM.IsEmpty()) PowCondRegs.Add(CondB);
						else for (int32 ci = 0; ci < CondM.Len(); ++ci) PowCondRegs.Add(FString::Printf(TEXT("%s.%c"), *CondB, CondM[ci]));
						vi += 3;
						continue;
					}
				}
				// Compare instructions saved for movc / if_nz
				if (TryHandleCompareInstruction(Inst))
				{
					continue;
				}

				// FXC uses all-bits-set comparison masks for conditional float terms
				// and combines masks before selecting the sign of atan2.
				if (Inst.OpCode == TEXT("and") && Inst.Args.Num() == 3 && CurrentDstMask.Len() == 1)
				{
					const FCompareCond* Left = CompareConds.Find(Inst.Args[1]);
					const FCompareCond* Right = CompareConds.Find(Inst.Args[2]);
					if (Left || Right)
					{
						const FExprPin Zero = MakeConst(0.0f, 7);
						const bool bBoth = Left && Right;
						const FString& Operand = Inst.Args[Left ? 2 : 1];
						FExprPin Value = bBoth ? EmitCompareIf(*Right, MakeConst(1.0f, 7), Zero)
							: Operand.StartsWith(TEXT("l(0x")) && !Operand.Contains(TEXT(","))
								? MakeConst(ParseDxbcHexOrFloat(Operand.Mid(2, Operand.Len() - 3)), 7)
								: ResolveOperand(Operand);
						if (Value.IsValid())
						{
							FExprPin Selected = EmitCompareIf(Left ? *Left : *Right, Value, Zero);
							SetReg(Inst.Args[0], Selected);
							if (bBoth) CompareConds.Add(Inst.Args[0], FCompareCond{ Selected, Zero, ECompareOp::Ne });
							continue;
						}
					}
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
						UMaterialExpressionTextureSample* TexNode = nullptr;
						if (!ResolvedParamName.IsEmpty())
						{
							UMaterialExpressionTextureSampleParameter2D* ParamNode = Spawn<UMaterialExpressionTextureSampleParameter2D>(D);
							if (ParamNode) ParamNode->ParameterName = FName(*ResolvedParamName);
							TexNode = ParamNode;
						}
						else
						{
							TexNode = Spawn<UMaterialExpressionTextureSample>(D);
						}
						if (TexNode)
						{
#if defined(UEXPLORER_HEADLESS)
							TexNode->FallbackTexName = ResolvedTexName;
#endif
							if (ResolvedTex)
							{
								TexNode->Texture = ResolvedTex;
								TexNode->AutoSetSampleType();
							}
#if !defined(UEXPLORER_HEADLESS)
							else
							{
								// Runtime RenderTargets (e.g. RT_CorruptionProcessed, LandscapeGrassRenderTarget) and missing
								// textures otherwise leave TextureSample unbound and break compilation for the parent + all MIs.
								const bool bIsRt = ResolvedTexName.Contains(TEXT("RenderTarget"), ESearchCase::IgnoreCase) ||
									ResolvedTexName.StartsWith(TEXT("RT_"), ESearchCase::IgnoreCase);
								const bool bIsNrm = ResolvedTexName.EndsWith(TEXT("_N"), ESearchCase::IgnoreCase) ||
									ResolvedTexName.EndsWith(TEXT("_Normal"), ESearchCase::IgnoreCase);
								const TCHAR* FallbackPath = bIsRt
									? TEXT("/Engine/EngineResources/Black.Black")
									: (bIsNrm ? TEXT("/Engine/EngineMaterials/DefaultNormal.DefaultNormal")
									          : TEXT("/Engine/EngineResources/DefaultTexture.DefaultTexture"));
								if (UTexture2D* FallbackTex = LoadObject<UTexture2D>(nullptr, FallbackPath))
								{
									TexNode->Texture = FallbackTex;
									TexNode->AutoSetSampleType();
								}
							}
#endif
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
				EmitRoot(MP_WorldPositionOffset, WpoOut.Expr, WpoOut.OutputPin);
				RestoreState();
				return true;
			}
			RestoreState();
			return false;
		}

		bool TranslateVertexWpoSsa(const FString& VertexShaderAsm, bool* OutWasExactZero = nullptr)
		{
			return TranslatePixelShaderSsa(VertexShaderAsm, true, OutWasExactZero);
		}

		// Pure lane-exact scalar SSA DXBC -> Native UE5 Material Expression lowering pass.
		// When bVertexWpoMode=true, evaluates the vertex shader in pure scalar SSA and connects MP_WorldPositionOffset.
		// Emits strictly native UE5 nodes (ZERO Custom nodes, ZERO Substrate, NO invented param names).
		bool TranslatePixelShaderSsa(const FString& Asm, bool bVertexWpoMode = false, bool* OutWasExactZero = nullptr)
		{
			if (Asm.IsEmpty() || !Material) return false;

			// VS WPO state save/restore wrapper (keeps PS mode untouched)
			const FString SavedMatCb = MaterialCbPrefix;
			const FString SavedViewCb = ViewCbPrefix;
			const FString SavedMpcCb = MpcCbPrefix;
			const bool SavedInVs = bInVertexShader;
			const int32 SavedGraphY = GraphYOffset;
			const TMap<FString, EInputSemantic> SavedInSems = InputSemantics;
			const TMap<FString, FExprPin> SavedParamCache = ParamCache;
			const TMap<FString, FString> SavedPsTexSlots = PsTextureSlots;
			const TMap<FString, FString> SavedPsTexParamNames = PsTextureParamNames;
			const FExprPin SavedOpacity = CapturedOpacityPin;
			const FExprPin SavedOpacityMask = CapturedOpacityMaskPin;
			UMaterialExpressionWorldPosition* SavedWp = CachedWorldPos;
			UMaterialExpressionTime* SavedTime = CachedTime;
			auto RestoreVsState = [&]()
			{
				if (!bVertexWpoMode) return;
				MaterialCbPrefix = SavedMatCb;
				ViewCbPrefix = SavedViewCb;
				MpcCbPrefix = SavedMpcCb;
				bInVertexShader = SavedInVs;
				GraphYOffset = SavedGraphY;
				InputSemantics = SavedInSems;
				ParamCache = SavedParamCache;
				PsTextureSlots = SavedPsTexSlots;
				PsTextureParamNames = SavedPsTexParamNames;
				CapturedOpacityPin = SavedOpacity;
				CapturedOpacityMaskPin = SavedOpacityMask;
				CachedWorldPos = SavedWp;
				CachedTime = SavedTime;
			};

			FString VsPrimCbPrefix;
			FString VsLocalVfCbPrefix;
			FString VsPrimSceneReg;
			FString VsInstSceneReg;
			FString VsIdSceneReg;
			FString VsPosOutputReg = TEXT("o5");
			TSet<int32> VsSoaSlots;
			TMap<FString, int32> VsAttrIdxByReg;
			TMap<FString, FString> VsAttrSemByReg;
			bool bVsHasIsmXform = false;
			bool bVsHasCompressedInstScene = false;
			bool bVsIsUe57PlusGpuScene = false;
			bool bVsUsesPreView = false;
			int32 VsTxBufSlot = 1, VsTbBufSlot = 1, VsColBufSlot = -1;
			TMap<int32, int32> VsLdKindByInst; // 1=tx, 2=tz, 3=col, 4=uv0, 5=uv1+
			TMap<FString, int32> VsPre418ClipCb; // base slot K if pre-4.18 cb0[K..K+3] projection found
			int32 VsPre418ClipSlot = -1;
			int32 VsPgCbSlot = -1;
			FString VsPgCbName;

			if (bVertexWpoMode)
			{
				// Skip non-mesh particle GPU-sprite VS lacking ATTRIBUTE0 or GPUSkinVertexFactory bone palette
				if (!Asm.Contains(TEXT("ATTRIBUTE"))) return false;
				bInVertexShader = true;
				GraphYOffset = 900;
				InputSemantics.Empty();
				ParamCache.Empty();
				PsTextureSlots = VsTextureSlots;
				PsTextureParamNames.Empty();
				CachedWorldPos = nullptr;
				CachedTime = nullptr;

				// Setup View/Mat/MPC prefixes matching TranslateVertexWpo
				int32 ParsedVsViewCb = -1, ScannedViewCb = -1;
				TArray<FString> HdrLines;
				Asm.ParseIntoArrayLines(HdrLines, false);
				for (const FString& RawH : HdrLines)
				{
					FString H = RawH.TrimStartAndEnd();
					if (H.StartsWith(TEXT("ue uniformBuffer View cb="))) ParsedVsViewCb = FCString::Atoi(*H.Mid(25));
					else if (H.StartsWith(TEXT("dcl_output_siv ")) && H.Contains(TEXT("position")))
					{
						FString Rest = H.Mid(15).TrimStartAndEnd();
						int32 DotIdx = INDEX_NONE, CommaIdx = INDEX_NONE;
						if (Rest.FindChar(TEXT('.'), DotIdx)) VsPosOutputReg = Rest.Left(DotIdx).TrimStartAndEnd();
						else if (Rest.FindChar(TEXT(','), CommaIdx)) VsPosOutputReg = Rest.Left(CommaIdx).TrimStartAndEnd();
					}
					else if (ScannedViewCb < 0)
					{
						int32 CbPos = H.Find(TEXT("cb"), ESearchCase::IgnoreCase);
						while (CbPos != INDEX_NONE)
						{
							int32 LBr = H.Find(TEXT("["), ESearchCase::CaseSensitive, ESearchDir::FromStart, CbPos);
							int32 RBr = (LBr != INDEX_NONE) ? H.Find(TEXT("]"), ESearchCase::CaseSensitive, ESearchDir::FromStart, LBr) : INDEX_NONE;
							if ((LBr == CbPos + 3 || LBr == CbPos + 4) && RBr > LBr)
							{
								FString CbIdxStr = H.Mid(CbPos + 2, LBr - (CbPos + 2));
								FString SlotStr = H.Mid(LBr + 1, RBr - LBr - 1);
								if (CbIdxStr.IsNumeric() && (SlotStr.Equals(TEXT("70")) || SlotStr.Equals(TEXT("142")) || SlotStr.Equals(TEXT("72")) || SlotStr.Equals(TEXT("76"))))
								{
									ScannedViewCb = FCString::Atoi(*CbIdxStr);
									break;
								}
							}
							CbPos = H.Find(TEXT("cb"), ESearchCase::IgnoreCase, ESearchDir::FromStart, CbPos + 2);
						}
					}
				}
				ViewCbPrefix = (VsViewCbSlot >= 0) ? FString::Printf(TEXT("cb%d"), VsViewCbSlot)
					: (ParsedVsViewCb >= 0) ? FString::Printf(TEXT("cb%d"), ParsedVsViewCb)
					: (ScannedViewCb >= 0) ? FString::Printf(TEXT("cb%d"), ScannedViewCb) : TEXT("cb0");
				MaterialCbPrefix = (VsMaterialCbSlot >= 0) ? FString::Printf(TEXT("cb%d"), VsMaterialCbSlot) : TEXT("cb999");
				MpcCbPrefix = (VsMpcCbSlot >= 0) ? FString::Printf(TEXT("cb%d"), VsMpcCbSlot) : TEXT("");

				if (!Asm.Contains(MaterialCbPrefix + TEXT("[")) &&
					(MpcCbPrefix.IsEmpty() || !Asm.Contains(MpcCbPrefix + TEXT("["))) &&
					!Asm.Contains(ViewCbPrefix + TEXT("[142]")) &&
					!Asm.Contains(ViewCbPrefix + TEXT("[67]")) &&
					!Asm.Contains(TEXT("-") + ViewCbPrefix + TEXT("[70]")) &&
					!Asm.Contains(TEXT("sincos")) &&
					!Asm.Contains(TEXT("sample_l")) &&
					!(Asm.Contains(TEXT("dp2")) && Asm.Contains(TEXT("sqrt"))))
				{
					RestoreVsState();
					return false;
				}
				bVsHasCompressedInstScene = Asm.Contains(TEXT("0xf8800000"));
				bVsIsUe57PlusGpuScene = bVsHasCompressedInstScene && (Asm.Contains(TEXT("l(44)")) || Asm.Contains(TEXT("UE5_7")) || Asm.Contains(TEXT("UE5_8")));
			}

			enum class ESsaCmpOp : uint8 { Lt, Ge, Eq, Ne };
			struct FSsaLane
			{
				FExprPin Pin;
				bool bIsConst = false;
				float ConstF = 0.0f;
				uint32 ConstU = 0;
				bool bIsBool = false;
				bool bIsUint = false;
				bool bIsBp = false;
				int32 LimbId = -1;
				int32 VsBasisWorldAxis = -1;
				uint8 VsBasisMask = 0;
				int32 VsTermAxis = -1;
				uint8 VsTermMask = 0;
				bool IsUsable() const { return !bIsBp && (bIsConst || Pin.IsValid()); }
			};
			struct FSsaCmpInfo
			{
				FSsaLane A;
				FSsaLane B;
				ESsaCmpOp Op = ESsaCmpOp::Ge;
			};

			auto F2U = [](float F) -> uint32 { uint32 U = 0; FMemory::Memcpy(&U, &F, sizeof(float)); return U; };
			auto U2F = [](uint32 U) -> float { float F = 0.0f; FMemory::Memcpy(&F, &U, sizeof(float)); return F; };
			auto IsTruth = [](const FSsaLane& L) -> bool
			{
				if (!L.bIsConst) return false;
				return L.bIsUint ? (L.ConstU != 0u) : (L.ConstU != 0u && L.ConstU != 0x80000000u && L.ConstF != 0.0f);
			};

			TArray<FString> Lines;
			Asm.ParseIntoArrayLines(Lines, true);
			if (!bVertexWpoMode)
				ParseHeaderAndSignature(Lines);

			TArray<FDxbcInstruction> Insts;
			TSet<FString> DeclaredOutputs;
			struct FIcbRow { float V[4] = { 0.0f, 0.0f, 0.0f, 0.0f }; };
			TArray<FIcbRow> IcbRows;
			bool bInIcb = false;
			for (const FString& RawLine : Lines)
			{
				FString Line = RawLine.TrimStartAndEnd();
				if (Line.IsEmpty() || Line.StartsWith(TEXT("//")) || Line.StartsWith(TEXT("ps_")) || Line.StartsWith(TEXT("vs_")))
					continue;
				if (Line.StartsWith(TEXT("dcl_immediateConstantBuffer"), ESearchCase::IgnoreCase) || bInIcb)
				{
					bInIcb = true;
					int32 Pos = 0;
					while (Pos < Line.Len())
					{
						const int32 OpenB = Line.Find(TEXT("{"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Pos);
						if (OpenB == INDEX_NONE) break;
						const int32 CloseB = Line.Find(TEXT("}"), ESearchCase::CaseSensitive, ESearchDir::FromStart, OpenB + 1);
						if (CloseB == INDEX_NONE) { Pos = OpenB + 1; continue; }
						const FString Inner = Line.Mid(OpenB + 1, CloseB - OpenB - 1);
						if (Inner.Contains(TEXT("{"))) { Pos = OpenB + 1; continue; }
						{
							TArray<FString> Parts;
							Inner.ParseIntoArray(Parts, TEXT(","), true);
							if (Parts.Num() >= 4)
							{
								FIcbRow Row;
								for (int32 ri = 0; ri < 4; ++ri)
								{
									const FString T = Parts[ri].TrimStartAndEnd();
									if (T.StartsWith(TEXT("0x"), ESearchCase::IgnoreCase))
									{
										uint32 U = static_cast<uint32>(FCString::Strtoui64(*T, nullptr, 16));
										FMemory::Memcpy(&Row.V[ri], &U, sizeof(float));
									}
									else Row.V[ri] = FCString::Atof(*T);
								}
								IcbRows.Add(Row);
							}
						}
						Pos = CloseB + 1;
					}
					if (Line.EndsWith(TEXT("}")) && !Line.EndsWith(TEXT("},")))
						bInIcb = false;
					continue;
				}
				if (Line.StartsWith(TEXT("dcl_output")))
				{
					TArray<FString> Toks;
					Line.ParseIntoArrayWS(Toks);
					if (Toks.Num() >= 2)
					{
						FString OB, OM;
						SplitRegSwizzle(Toks[1], OB, OM);
						if (OM.IsEmpty()) OM = TEXT("xyzw");
						for (int32 k = 0; k < OM.Len(); ++k)
							DeclaredOutputs.Add(OB + TEXT(".") + FString::Chr(OM[k]));
					}
					continue;
				}
				if (Line.StartsWith(TEXT("dcl_"))) continue;
				FDxbcInstruction Inst;
				if (ParseInstruction(Line, Inst))
					Insts.Add(MoveTemp(Inst));
			}
			if (Insts.Num() == 0) { RestoreVsState(); return false; }

			// VS-mode structural pre-scan: input semantics, PrimCb, GPUScene regs, SOA slots, LocalVF buffers, pre-4.18 clip CB
			if (bVertexWpoMode)
			{
				TSet<FString> DeclaredInputRegs;
				for (const FString& RawL : Lines)
				{
					FString L = RawL.TrimStartAndEnd();
					if (L.StartsWith(TEXT("dcl_input")))
					{
						TArray<FString> Toks;
						L.ParseIntoArrayWS(Toks);
						if (Toks.Num() >= 2)
						{
							FString IB, IM;
							SplitRegSwizzle(Toks[1], IB, IM);
							DeclaredInputRegs.Add(IB.ToLower());
						}
					}
				}
				bool bInInSig = true;
				bool bHasAttr0 = false, bHasAttr8 = false, bHasAttr9 = false, bHasAttr10 = false, bHasAttr14 = false;
				FString V0Sem, V1Sem;
				for (const FString& RawL : Lines)
				{
					FString L = RawL.TrimStartAndEnd();
					if (L.Contains(TEXT("Output signature:"))) { bInInSig = false; continue; }
					if (!bInInSig) continue;
					if (L.StartsWith(TEXT("//")))
					{
						TArray<FString> Toks;
						L.Replace(TEXT("//"), TEXT("")).ParseIntoArrayWS(Toks);
						if (Toks.Num() >= 4 && Toks[3].IsNumeric())
						{
							const FString Sem = Toks[0];
							const int32 SemIdx = FCString::Atoi(*Toks[1]);
							const FString Reg = FString(TEXT("v")) + Toks[3];
							VsAttrSemByReg.Add(Reg, Sem);
							VsAttrIdxByReg.Add(Reg, SemIdx);
							if (Reg == TEXT("v0")) V0Sem = Sem;
							if (Reg == TEXT("v1")) V1Sem = Sem;
							if (Sem == TEXT("ATTRIBUTE"))
							{
								if (SemIdx == 0) bHasAttr0 = true;
								else if (SemIdx == 8) bHasAttr8 = true;
								else if (SemIdx == 9) bHasAttr9 = true;
								else if (SemIdx == 10) bHasAttr10 = true;
								else if (SemIdx == 14 && DeclaredInputRegs.Contains(Reg.ToLower())) bHasAttr14 = true;
							}
						}
					}
				}
				if (!bHasAttr0 || (V0Sem == TEXT("SV_VertexID") && V1Sem == TEXT("SV_InstanceID")) || (Asm.Contains(TEXT("dcl_resource_buffer")) && bHasAttr14))
				{
					RestoreVsState();
					return false;
				}
				bVsHasIsmXform = bHasAttr8 && bHasAttr9 && bHasAttr10;

				// Detect structured buffers (t* stride 4 = InstanceIds, stride 16 = Prim/Inst)
				TArray<FString> S4Regs, S16Regs;
				for (const FString& RawL : Lines)
				{
					FString L = RawL.TrimStartAndEnd();
					if (L.StartsWith(TEXT("dcl_resource_structured ")))
					{
						TArray<FString> Toks;
						L.Replace(TEXT(","), TEXT(" ")).ParseIntoArrayWS(Toks);
						if (Toks.Num() >= 3)
						{
							if (Toks[2] == TEXT("4")) S4Regs.Add(Toks[1]);
							else if (Toks[2] == TEXT("16")) S16Regs.Add(Toks[1]);
						}
					}
				}
				if (S16Regs.Num() > 0)
				{
					if (S4Regs.Num() > 0) VsIdSceneReg = S4Regs[0];
					TMap<FString, int32> PrimHits;
					for (int32 ii = 0; ii < Insts.Num(); ++ii)
					{
						const FDxbcInstruction& I = Insts[ii];
						if ((I.OpCode == TEXT("imul") || I.OpCode == TEXT("imad")) && I.Args.Num() >= 4)
						{
							const FString StrideTok = (I.OpCode == TEXT("imul")) ? I.Args[3] : I.Args[2];
							if (StrideTok.Contains(TEXT("27")) || StrideTok.Contains(TEXT("35")) || StrideTok.Contains(TEXT("36")) ||
							    StrideTok.Contains(TEXT("37")) || StrideTok.Contains(TEXT("41")) || StrideTok.Contains(TEXT("44")))
							{
								FString DstB, DstM;
								SplitRegSwizzle((I.OpCode == TEXT("imul")) ? I.Args[1] : I.Args[0], DstB, DstM);
								for (int32 jj = ii + 1; jj < FMath::Min(Insts.Num(), ii + 8); ++jj)
								{
									if (Insts[jj].OpCode.StartsWith(TEXT("ld_structured")) && Insts[jj].Args.Num() >= 4)
									{
										FString IdxB, IdxS, ResB, ResS;
										SplitRegSwizzle(Insts[jj].Args[1], IdxB, IdxS);
										SplitRegSwizzle(Insts[jj].Args[3], ResB, ResS);
										if (IdxB.Equals(DstB, ESearchCase::IgnoreCase) && S16Regs.Contains(ResB))
										{
											PrimHits.FindOrAdd(ResB)++;
											break;
										}
									}
								}
							}
						}
					}
					int32 BestHits = -1;
					for (const auto& KV : PrimHits)
						if (KV.Value > BestHits) { BestHits = KV.Value; VsPrimSceneReg = KV.Key; }
					if (VsPrimSceneReg.IsEmpty()) VsPrimSceneReg = S16Regs[0];
					for (const FString& R : S16Regs)
						if (!R.Equals(VsPrimSceneReg, ESearchCase::IgnoreCase)) { VsInstSceneReg = R; break; }
					if (VsInstSceneReg.IsEmpty() && S4Regs.Num() > 0) VsInstSceneReg = VsPrimSceneReg;
				}

				// Detect PrimCb (cbN where cbN[3] is added to ViewCb[70], or cbN[0..2] multiplies v0.xyz) and SOA cb slots (>=250)
				auto IsNonAuxCb = [&](const FString& Cb) -> bool
				{
					return Cb.StartsWith(TEXT("cb")) &&
						!Cb.Equals(ViewCbPrefix, ESearchCase::IgnoreCase) &&
						!Cb.Equals(MaterialCbPrefix, ESearchCase::IgnoreCase) &&
						(MpcCbPrefix.IsEmpty() || !Cb.Equals(MpcCbPrefix, ESearchCase::IgnoreCase)) &&
						!VsMpcCbSlots.Contains(Cb.ToLower());
				};
				for (int32 ii = 0; ii < Insts.Num(); ++ii)
				{
					const FDxbcInstruction& I = Insts[ii];
					if (VsPrimCbPrefix.IsEmpty() && I.OpCode == TEXT("add") && I.Args.Num() >= 3)
					{
						const bool b1Pv = I.Args[1].Contains(ViewCbPrefix + TEXT("[70]")) || I.Args[1].Contains(ViewCbPrefix + TEXT("[72]")) || I.Args[1].Contains(ViewCbPrefix + TEXT("[76]"));
						const bool b2Pv = I.Args[2].Contains(ViewCbPrefix + TEXT("[70]")) || I.Args[2].Contains(ViewCbPrefix + TEXT("[72]")) || I.Args[2].Contains(ViewCbPrefix + TEXT("[76]"));
						if (b1Pv || b2Pv)
						{
							FString OB, OS;
							SplitRegSwizzle(b1Pv ? I.Args[2] : I.Args[1], OB, OS);
							int32 LBr = INDEX_NONE;
							if (OB.FindChar(TEXT('['), LBr) && OB.EndsWith(TEXT("[3]")))
							{
								FString Cand = OB.Left(LBr).ToLower();
								if (IsNonAuxCb(Cand)) VsPrimCbPrefix = Cand;
							}
						}
					}
					if (VsPrimCbPrefix.IsEmpty() && I.OpCode == TEXT("mul") && I.Args.Num() >= 3)
					{
						FString B1, S1, B2, S2;
						SplitRegSwizzle(I.Args[1], B1, S1);
						SplitRegSwizzle(I.Args[2], B2, S2);
						int32 LBr = INDEX_NONE;
						if (B1 == TEXT("v0") && S1.StartsWith(TEXT("y")) && B2.FindChar(TEXT('['), LBr) && B2.EndsWith(TEXT("[1]")))
						{
							FString Cand = B2.Left(LBr).ToLower();
							if (IsNonAuxCb(Cand)) VsPrimCbPrefix = Cand;
						}
					}
					if ((I.OpCode == TEXT("iadd") || I.OpCode == TEXT("ishl") || I.OpCode == TEXT("imad")) && I.Args.Num() >= 3)
					{
						for (int32 ai = 1; ai < I.Args.Num(); ++ai)
						{
							const FString& A = I.Args[ai];
							int32 Pos = A.Find(ViewCbPrefix + TEXT("["), ESearchCase::IgnoreCase);
							if (Pos != INDEX_NONE)
							{
								int32 LBr = Pos + ViewCbPrefix.Len();
								int32 RBr = A.Find(TEXT("]"), ESearchCase::CaseSensitive, ESearchDir::FromStart, LBr);
								if (RBr > LBr && A.Mid(RBr + 1).StartsWith(TEXT(".x")))
								{
									const int32 S = FCString::Atoi(*A.Mid(LBr + 1, RBr - LBr - 1));
									if (S >= 250) VsSoaSlots.Add(S);
								}
							}
						}
					}
					// Detect pre-UE4.18 PassCB clip projection (cb0[k..k+3])
					if (VsPre418ClipSlot < 0 && !ViewCbPrefix.Equals(TEXT("cb0")) && !MaterialCbPrefix.Equals(TEXT("cb0")) &&
					    I.OpCode == TEXT("mul") && I.Args.Num() >= 3 && I.Args[2].StartsWith(TEXT("cb0[")) && ii + 3 < Insts.Num())
					{
						int32 RBr = I.Args[2].Find(TEXT("]"));
						if (RBr > 4)
						{
							const int32 K1 = FCString::Atoi(*I.Args[2].Mid(4, RBr - 4));
							if (K1 >= 1 && Insts[ii + 1].OpCode == TEXT("mad") && Insts[ii + 2].OpCode == TEXT("mad") &&
							    Insts[ii + 1].Args.Num() >= 4 && Insts[ii + 1].Args[2].StartsWith(FString::Printf(TEXT("cb0[%d]"), K1 - 1)) &&
							    Insts[ii + 2].Args.Num() >= 4 && Insts[ii + 2].Args[2].StartsWith(FString::Printf(TEXT("cb0[%d]"), K1 + 1)))
							{
								VsPre418ClipSlot = K1 - 1;
							}
						}
					}
					// Detect LocalVF page table / buffer hints (tx/tz/col/uv matching verify_material.py:345-375)
					if (I.OpCode == TEXT("ushr") && I.Args.Num() >= 3 && I.Args[2].Contains(TEXT(".x")))
					{
						int32 LBr = INDEX_NONE, RBr = INDEX_NONE;
						if (I.Args[2].FindChar(TEXT('['), LBr) && I.Args[2].FindChar(TEXT(']'), RBr) && RBr > LBr)
						{
							FString CbN = I.Args[2].Left(LBr).ToLower();
							if (IsNonAuxCb(CbN) && !CbN.Equals(VsPrimCbPrefix))
							{
								VsPgCbName = CbN;
								VsPgCbSlot = FCString::Atoi(*I.Args[2].Mid(LBr + 1, RBr - LBr - 1));
							}
						}
					}
				}
				if (VsSoaSlots.Num() == 0 && !VsInstSceneReg.IsEmpty()) VsSoaSlots.Add(272);

				// LocalVF ld_indexable tag scan (tx=1, tz=2, col=3, uv0=4, uv1+=5)
				TMap<FString, int32> RegTag;
				TMap<FString, int32> UvOff;
				auto TagKey = [](const FString& Arg) { FString B, S; SplitRegSwizzle(Arg, B, S); return B + TEXT(".") + (S.IsEmpty() ? FString(TEXT("x")) : S.Left(1)); };
				auto SetTag = [&](const FString& DstA, int32 Tag)
				{
					FString B, M; SplitRegSwizzle(DstA, B, M); if (M.IsEmpty()) M = TEXT("xyzw");
					for (int32 m = 0; m < M.Len(); ++m) RegTag.Add(B + TEXT(".") + FString::Chr(M[m]), Tag);
				};
				auto ClrTag = [&](const FString& DstA)
				{
					FString B, M; SplitRegSwizzle(DstA, B, M); if (M.IsEmpty()) M = TEXT("xyzw");
					for (int32 m = 0; m < M.Len(); ++m) { RegTag.Remove(B + TEXT(".") + FString::Chr(M[m])); UvOff.Remove(B + TEXT(".") + FString::Chr(M[m])); }
				};
				for (int32 ii = 0; ii < Insts.Num(); ++ii)
				{
					const FDxbcInstruction& I = Insts[ii];
					if (I.OpCode == TEXT("ishl") && I.Args.Num() >= 3 && I.Args[2].TrimStartAndEnd() == TEXT("l(1)"))
					{ ClrTag(I.Args[0]); SetTag(I.Args[0], 1); }
					else if (I.OpCode == TEXT("bfi") && I.Args.Num() >= 5 && I.Args[4].TrimStartAndEnd() == TEXT("l(1)"))
					{ ClrTag(I.Args[0]); SetTag(I.Args[0], 2); }
					else if (I.OpCode == TEXT("and") && I.Args.Num() >= 3 && I.Args[2].Contains(TEXT("[0].x")))
					{ ClrTag(I.Args[0]); SetTag(I.Args[0], 3); }
					else if (I.OpCode == TEXT("imul") && I.Args.Num() >= 4 && I.Args[3].Contains(TEXT("[0].y")))
					{ ClrTag(I.Args[1]); SetTag(I.Args[1], 4); }
					else if (I.OpCode == TEXT("umin") && I.Args.Num() >= 3 && I.Args[2].StartsWith(TEXT("l(")))
					{
						auto LocalSwizIdx = [](TCHAR C) -> int32 { return (C == 'y' || C == 'g') ? 1 : ((C == 'z' || C == 'b') ? 2 : ((C == 'w' || C == 'a') ? 3 : 0)); };
						FString Lit = I.Args[2].TrimStartAndEnd();
						FString Inner = Lit.Mid(2, Lit.Len() - 3);
						TArray<FString> Parts;
						Inner.ParseIntoArray(Parts, TEXT(","), true);
						int32 Vals[4] = { 0, 0, 0, 0 };
						if (Parts.Num() > 0)
						{
							for (int32 c = 0; c < 4; ++c)
								Vals[c] = FCString::Atoi(*Parts[FMath::Min(c, Parts.Num() - 1)].TrimStartAndEnd());
						}
						ClrTag(I.Args[0]);
						FString B, M; SplitRegSwizzle(I.Args[0], B, M); if (M.IsEmpty()) M = (Parts.Num() >= 4) ? TEXT("xyzw") : TEXT("x");
						for (int32 m = 0; m < M.Len(); ++m)
							UvOff.Add(B + TEXT(".") + FString::Chr(M[m]), Vals[LocalSwizIdx(M[m])]);
					}
					else if (I.OpCode == TEXT("imad") && I.Args.Num() >= 4 && I.Args[1].Contains(TEXT("[0].y")))
					{
						auto LocalSwizIdx = [](TCHAR C) -> int32 { return (C == 'y' || C == 'g') ? 1 : ((C == 'z' || C == 'b') ? 2 : ((C == 'w' || C == 'a') ? 3 : 0)); };
						FString DB, DM; SplitRegSwizzle(I.Args[0], DB, DM); if (DM.IsEmpty()) DM = TEXT("xyzw");
						FString SB, SM; SplitRegSwizzle(I.Args[3], SB, SM);
						if (SM.IsEmpty()) SM = TEXT("xyzw");
						while (SM.Len() < 4) SM.AppendChar(SM[SM.Len() - 1]);
						int32 LaneTags[4] = { 4, 4, 4, 4 };
						for (int32 m = 0; m < DM.Len() && m < 4; ++m)
						{
							const int32 Di = LocalSwizIdx(DM[m]);
							const FString SrcKey = SB + TEXT(".") + FString::Chr(SM[Di]);
							const int32* Hit = UvOff.Find(SrcKey);
							LaneTags[m] = (Hit && *Hit >= 1) ? 5 : 4;
						}
						ClrTag(I.Args[0]);
						for (int32 m = 0; m < DM.Len() && m < 4; ++m)
							RegTag.Add(DB + TEXT(".") + FString::Chr(DM[m]), LaneTags[m]);
					}
					else if (I.OpCode == TEXT("ld_indexable") && I.Args.Num() >= 3)
					{
						FString TB, TS; SplitRegSwizzle(I.Args[2], TB, TS);
						const int32 Tn = (TB.StartsWith(TEXT("t")) && TB.Mid(1).IsNumeric()) ? FCString::Atoi(*TB.Mid(1)) : 1;
						if (const int32* Hit = RegTag.Find(TagKey(I.Args[1])))
						{
							VsLdKindByInst.Add(ii, *Hit);
							if (*Hit == 1) { VsTxBufSlot = Tn; VsTbBufSlot = Tn; }
							else if (*Hit == 2) { VsTbBufSlot = Tn; }
							else if (*Hit == 3) { VsColBufSlot = Tn; }
						}
						ClrTag(I.Args[0]);
					}
					else if (I.Args.Num() >= 1 && I.OpCode != TEXT("if_nz") && I.OpCode != TEXT("if_z") && I.OpCode != TEXT("else") && I.OpCode != TEXT("endif") && I.OpCode != TEXT("ret"))
					{
						ClrTag(I.Args[0]);
					}
				}
			}

			// Node caches / CSE
			TMap<uint32, FSsaLane> ConstCache;
			TMap<FString, FSsaLane> CseCache;
			TMap<UMaterialExpression*, FSsaCmpInfo> CmpInfoMap;
			TMap<UMaterialExpression*, FSsaLane> NegOfMap;
			TMap<FString, FSsaLane> InputLaneCache;
			TMap<FString, FSsaLane> CbLaneCache;
			TSet<FString> WrittenOutLanes;

			// Lazily-built VS world/object/basis/local nodes matching full 3x3 rotation+scale transforms
			FSsaLane VsObjPos[3], VsWorldPos[3], VsTwp[3], VsRelWorldPos[3], VsPreView[3];
			FSsaLane VsL2W[3][3], VsW2L[3][3], VsScale[3], VsInvScale[3], VsLocalPos[3], VsCamPos[3], VsTimeLane;
			bool bVsBuiltBasics = false;
			bool bVsBuiltScale = false;

			auto MakeConstF = [&](float F, bool bAsBool = false) -> FSsaLane
			{
				if (!FMath::IsFinite(F)) F = 0.0f;
				if (FMath::IsNearlyZero(F, 0.0f)) F = 0.0f; // normalize -0.0f
				const uint32 U = F2U(F);
				if (const FSsaLane* Hit = ConstCache.Find(U))
				{
					FSsaLane Out = *Hit;
					Out.bIsBool = Out.bIsBool || bAsBool;
					return Out;
				}
				FSsaLane L;
				L.bIsConst = true;
				L.ConstF = F;
				L.ConstU = U;
				L.bIsBool = bAsBool;
				L.Pin = MakeConst(F, 1);
				ConstCache.Add(U, L);
				return L;
			};
			auto MakeConstU = [&](uint32 U, bool bAsBool = false) -> FSsaLane
			{
				FSsaLane L;
				L.bIsConst = true;
				L.bIsUint = true;
				L.ConstU = U;
				L.ConstF = (U == 0u) ? 0.0f : (U == 0xFFFFFFFFu ? 1.0f : static_cast<float>(U));
				L.bIsBool = bAsBool;
				L.Pin = MakeConst(L.ConstF, 1);
				return L;
			};
			auto MakeBpLane = [&]() -> FSsaLane
			{
				FSsaLane L;
				L.bIsBp = true;
				return L;
			};
			auto EnsurePin = [&](const FSsaLane& L) -> FExprPin
			{
				if (L.Pin.IsValid()) return L.Pin;
				if (L.bIsConst) return MakeConst(L.ConstF, 1);
				return MakeConst(0.0f, 1);
			};
			auto LaneKey = [&](const FSsaLane& L) -> FString
			{
				if (L.bIsConst) return L.bIsUint ? FString::Printf(TEXT("U%u"), L.ConstU) : FString::Printf(TEXT("F%u"), L.ConstU);
				if (L.bIsBp) return TEXT("BP");
				return FString::Printf(TEXT("E%p:%s"), L.Pin.Expr, *L.Pin.OutputPin);
			};
			auto SameLane = [&](const FSsaLane& A, const FSsaLane& B) -> bool
			{
				if (A.bIsBp && B.bIsBp) return true;
				if (A.bIsConst && B.bIsConst) return A.ConstU == B.ConstU && A.bIsUint == B.bIsUint;
				return A.Pin.Expr != nullptr && A.Pin.Expr == B.Pin.Expr && A.Pin.OutputPin == B.Pin.OutputPin;
			};
			auto ExtractScalarConst = [&](const FExprPin& P, float& OutVal) -> bool
			{
				if (!P.IsValid()) return false;
				if (const UMaterialExpressionConstant* C = Cast<UMaterialExpressionConstant>(P.Expr))
				{
					OutVal = C->R; return true;
				}
				if (const UMaterialExpressionComponentMask* CM = Cast<UMaterialExpressionComponentMask>(P.Expr))
				{
					if ((CM->R + CM->G + CM->B + CM->A) != 1 || !CM->Input.Expression) return false;
					const int32 Idx = CM->R ? 0 : (CM->G ? 1 : (CM->B ? 2 : 3));
					if (const UMaterialExpressionConstant2Vector* C2 = Cast<UMaterialExpressionConstant2Vector>(CM->Input.Expression))
					{
						OutVal = (Idx == 0) ? C2->R : (Idx == 1 ? C2->G : 0.0f); return true;
					}
					if (const UMaterialExpressionConstant3Vector* C3 = Cast<UMaterialExpressionConstant3Vector>(CM->Input.Expression))
					{
						OutVal = (Idx == 0) ? C3->Constant.R : (Idx == 1 ? C3->Constant.G : (Idx == 2 ? C3->Constant.B : 0.0f)); return true;
					}
					if (const UMaterialExpressionConstant4Vector* C4 = Cast<UMaterialExpressionConstant4Vector>(CM->Input.Expression))
					{
						OutVal = (Idx == 0) ? C4->Constant.R : (Idx == 1 ? C4->Constant.G : (Idx == 2 ? C4->Constant.B : C4->Constant.A)); return true;
					}
				}
				return false;
			};
			auto PinToLane = [&](const FExprPin& P) -> FSsaLane
			{
				if (P.bIsBoilerplate) return MakeBpLane();
				if (!P.IsValid()) return MakeConstF(0.0f);
				float Cv = 0.0f;
				if (ExtractScalarConst(P, Cv))
					return MakeConstF(Cv);
				FSsaLane L;
				L.Pin = (P.NumChannels > 1) ? ApplyMask(P, TEXT("x"), true) : P;
				L.Pin.NumChannels = 1;
				return L;
			};

			auto EnsureVsBasics = [&]()
			{
				if (bVsBuiltBasics) return;
				bVsBuiltBasics = true;
				UMaterialExpressionObjectPositionWS* ObjN = Spawn<UMaterialExpressionObjectPositionWS>(8);
				FExprPin ObjP = MakeDemotedWS(ObjN, 7);
				UMaterialExpressionWorldPosition* WpDef = Spawn<UMaterialExpressionWorldPosition>(8);
				if (WpDef) WpDef->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;
				FExprPin WpP = MakeDemotedWS(WpDef, 7);
				UMaterialExpressionWorldPosition* WpCr = Spawn<UMaterialExpressionWorldPosition>(8);
				if (WpCr) WpCr->WorldPositionShaderOffset = WPT_CameraRelativeNoOffsets;
				FExprPin TwpP = MakeDemotedWS(WpCr, 7);
				UMaterialExpressionCameraPositionWS* CamN = Spawn<UMaterialExpressionCameraPositionWS>(8);
				FExprPin CamP = MakeDemotedWS(CamN, 7);
				UMaterialExpressionTime* TimeN = Spawn<UMaterialExpressionTime>(8);
				CachedTime = TimeN;
				VsTimeLane = PinToLane({ TimeN, TEXT(""), 1, 8, false });

				static const TCHAR* XYZ[3] = { TEXT("x"), TEXT("y"), TEXT("z") };
				for (int32 r = 0; r < 3; ++r)
				{
					UMaterialExpressionTransform* L2wXf = Spawn<UMaterialExpressionTransform>(7);
					if (L2wXf)
					{
						L2wXf->TransformSourceType = TRANSFORMSOURCE_Local;
						L2wXf->TransformType = TRANSFORM_World;
						UMaterialExpressionConstant3Vector* Unit = Spawn<UMaterialExpressionConstant3Vector>(8);
						if (Unit) Unit->Constant = FLinearColor(r == 0 ? 1.0f : 0.0f, r == 1 ? 1.0f : 0.0f, r == 2 ? 1.0f : 0.0f, 0.0f);
						ConnectSmart(Unit, TEXT(""), L2wXf, TEXT(""));
					}
					const FExprPin L2wP = { L2wXf, TEXT(""), 3, 7, false };

					UMaterialExpressionTransform* W2lXf = Spawn<UMaterialExpressionTransform>(7);
					if (W2lXf)
					{
						W2lXf->TransformSourceType = TRANSFORMSOURCE_World;
						W2lXf->TransformType = TRANSFORM_Local;
						UMaterialExpressionConstant3Vector* Unit = Spawn<UMaterialExpressionConstant3Vector>(8);
						if (Unit) Unit->Constant = FLinearColor(r == 0 ? 1.0f : 0.0f, r == 1 ? 1.0f : 0.0f, r == 2 ? 1.0f : 0.0f, 0.0f);
						ConnectSmart(Unit, TEXT(""), W2lXf, TEXT(""));
					}
					const FExprPin W2lP = { W2lXf, TEXT(""), 3, 7, false };

					for (int32 c = 0; c < 3; ++c)
					{
						VsL2W[r][c] = PinToLane(ApplyMask(L2wP, XYZ[c], true));
						VsW2L[r][c] = PinToLane(ApplyMask(W2lP, XYZ[c], true));
					}
				}

				UMaterialExpressionSubtract* RelW = Spawn<UMaterialExpressionSubtract>(7);
				ConnectSmart(WpP.Expr, WpP.OutputPin, RelW, TEXT("A"));
				ConnectSmart(ObjP.Expr, ObjP.OutputPin, RelW, TEXT("B"));
				const FExprPin RelWP = { RelW, TEXT(""), 3, 7, false };
				UMaterialExpressionTransform* LocalXf = Spawn<UMaterialExpressionTransform>(6);
				if (LocalXf)
				{
					LocalXf->TransformSourceType = TRANSFORMSOURCE_World;
					LocalXf->TransformType = TRANSFORM_Local;
					ConnectSmart(RelW, TEXT(""), LocalXf, TEXT(""));
				}
				FExprPin LocalP = { LocalXf, TEXT(""), 3, 6, false };

				for (int32 c = 0; c < 3; ++c)
				{
					VsObjPos[c] = PinToLane(ApplyMask(ObjP, XYZ[c], true));
					VsObjPos[c].VsTermAxis = c;
					VsObjPos[c].VsTermMask = 1;
					VsRelWorldPos[c] = PinToLane(ApplyMask(RelWP, XYZ[c], true));
					VsRelWorldPos[c].VsTermAxis = c;
					VsRelWorldPos[c].VsTermMask = 2;
					VsWorldPos[c] = PinToLane(ApplyMask(WpP, XYZ[c], true));
					VsWorldPos[c].VsTermAxis = c;
					VsWorldPos[c].VsTermMask = 3;
					VsTwp[c] = PinToLane(ApplyMask(TwpP, XYZ[c], true));
					VsTwp[c].VsTermAxis = c;
					VsTwp[c].VsTermMask = 7;
					VsCamPos[c] = PinToLane(ApplyMask(CamP, XYZ[c], true));
					VsLocalPos[c] = PinToLane(ApplyMask(LocalP, XYZ[c], true));
				}
			};

			auto SwizIdx = [](TCHAR C) -> int32
			{
				if (C == TEXT('y') || C == TEXT('g')) return 1;
				if (C == TEXT('z') || C == TEXT('b')) return 2;
				if (C == TEXT('w') || C == TEXT('a')) return 3;
				return 0;
			};
			auto PadSwiz4 = [](const FString& Sw) -> FString
			{
				if (Sw.IsEmpty()) return TEXT("xyzw");
				FString Out = Sw.Left(4);
				const TCHAR Last = Out[Out.Len() - 1];
				while (Out.Len() < 4) Out.AppendChar(Last);
				return Out;
			};
			auto ParseLitToken = [&](const FString& Raw, bool bPreferUint) -> FSsaLane
			{
				FString S = Raw.TrimStartAndEnd();
				if (S.StartsWith(TEXT("-0x"), ESearchCase::IgnoreCase) || S.StartsWith(TEXT("0x"), ESearchCase::IgnoreCase))
				{
					const bool bNeg = S.StartsWith(TEXT("-"));
					FString Hex = bNeg ? S.Mid(3) : S.Mid(2);
					uint64 Acc = 0;
					for (int32 k = 0; k < Hex.Len(); ++k)
					{
						const TCHAR C = Hex[k];
						if (C >= TEXT('0') && C <= TEXT('9')) Acc = (Acc << 4) | static_cast<uint64>(C - TEXT('0'));
						else if (C >= TEXT('a') && C <= TEXT('f')) Acc = (Acc << 4) | static_cast<uint64>(10 + (C - TEXT('a')));
						else if (C >= TEXT('A') && C <= TEXT('F')) Acc = (Acc << 4) | static_cast<uint64>(10 + (C - TEXT('A')));
						else break;
					}
					uint32 U = static_cast<uint32>(Acc & 0xFFFFFFFFull);
					if (bNeg) U = static_cast<uint32>(-static_cast<int32>(U));
					FSsaLane L;
					L.bIsConst = true;
					L.bIsUint = bPreferUint;
					L.ConstU = U;
					L.ConstF = U2F(U);
					if (!FMath::IsFinite(L.ConstF)) L.ConstF = 0.0f;
					L.Pin = MakeConst(L.ConstF, 1);
					return L;
				}
				if (S.Contains(TEXT("INF"), ESearchCase::IgnoreCase))
					return MakeConstF(S.StartsWith(TEXT("-")) ? -3.4e38f : 3.4e38f);
				if (S.Contains(TEXT("NAN"), ESearchCase::IgnoreCase) || S.Contains(TEXT("IND"), ESearchCase::IgnoreCase))
					return MakeConstF(0.0f);
				const bool bLooksFloat = S.Contains(TEXT(".")) || S.Contains(TEXT("e"), ESearchCase::IgnoreCase);
				if (!bLooksFloat)
				{
					const int64 Iv = FCString::Atoi64(*S);
					const uint32 U = static_cast<uint32>(static_cast<int32>(Iv));
					if (bPreferUint || Iv != 0)
					{
						FSsaLane L;
						L.bIsConst = true;
						L.bIsUint = true;
						L.ConstU = U;
						// Always keep exact integer value as float in Pin/ConstF when non-hex integer literal (e.g. l(1), l(5), l(8), l(32), l(33))
						// so mov/movc/iadd/ieq/ShadingModel IDs never collapse to denormal 7e-45f!
						const float AsIntF = static_cast<float>(static_cast<int32>(U));
						L.ConstF = AsIntF;
						L.Pin = MakeConst(AsIntF, 1);
						return L;
					}
					return MakeConstF(0.0f);
				}
				return MakeConstF(FCString::Atof(*S));
			};
			auto ParseLitVec4 = [&](const FString& Arg, bool bPreferUint, FSsaLane Out[4])
			{
				const int32 L = Arg.Find(TEXT("("));
				const int32 R = Arg.Find(TEXT(")"), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
				FString Inner = (L != INDEX_NONE && R > L) ? Arg.Mid(L + 1, R - L - 1) : TEXT("0");
				TArray<FString> Parts;
				Inner.ParseIntoArray(Parts, TEXT(","), true);
				if (Parts.Num() == 0) Parts.Add(TEXT("0"));
				for (int32 k = 0; k < 4; ++k)
					Out[k] = ParseLitToken(Parts[FMath::Min(k, Parts.Num() - 1)], bPreferUint);
			};

			// SSA math builders with CSE + constant folding
			auto EmitUnary = [&](const FString& Op, const FSsaLane& A) -> FSsaLane
			{
				if (A.bIsBp) return MakeBpLane();
				if (A.bIsConst)
				{
					const float X = A.ConstF;
					if (Op == TEXT("Neg")) return MakeConstF(-X);
					if (Op == TEXT("Abs")) return MakeConstF(FMath::Abs(X));
					if (Op == TEXT("Saturate")) return MakeConstF(FMath::Clamp(X, 0.0f, 1.0f));
					if (Op == TEXT("Frac")) return MakeConstF(X - FMath::FloorToFloat(X));
					if (Op == TEXT("Floor")) return MakeConstF(FMath::FloorToFloat(X));
					if (Op == TEXT("Ceil")) return MakeConstF(FMath::CeilToFloat(X));
					if (Op == TEXT("Round")) return MakeConstF(FMath::RoundHalfToEven(X));
					if (Op == TEXT("Truncate")) return MakeConstF(static_cast<float>(static_cast<int32>(X)));
					if (Op == TEXT("Sqrt")) return MakeConstF(FMath::Sqrt(FMath::Max(X, 0.0f)));
					if (Op == TEXT("Rsq")) return MakeConstF(1.0f / FMath::Sqrt(FMath::Max(X, 1e-12f)));
					if (Op == TEXT("Rcp")) return MakeConstF(FMath::Abs(X) > 1e-12f ? (1.0f / X) : 0.0f);
					if (Op == TEXT("Log2")) return MakeConstF(FMath::Log2(FMath::Max(X, 1e-12f)));
					if (Op == TEXT("Exp2")) return MakeConstF(FMath::Exp2(FMath::Clamp(X, -80.0f, 80.0f)));
					if (Op == TEXT("Sin")) return MakeConstF(FMath::Sin(X));
					if (Op == TEXT("Cos")) return MakeConstF(FMath::Cos(X));
					if (Op == TEXT("Not")) return MakeConstF(IsTruth(A) ? 0.0f : 1.0f, true);
					if (Op == TEXT("DDX") || Op == TEXT("DDY")) return MakeConstF(0.0f);
				}
				const FString Key = Op + TEXT("(") + LaneKey(A) + TEXT(")");
				if (const FSsaLane* Hit = CseCache.Find(Key)) return *Hit;

				FExprPin AP = EnsurePin(A);
				const int32 D = FMath::Max(0, AP.Depth - 1);
				FSsaLane Out;
				if (Op == TEXT("Neg"))
				{
					UMaterialExpressionMultiply* N = Spawn<UMaterialExpressionMultiply>(D);
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT("A"));
					N->ConstB = -1.0f;
					Out.Pin = { N, TEXT(""), 1, D, false };
					if (N) NegOfMap.Add(N, A);
				}
				else if (Op == TEXT("Abs"))
				{
					UMaterialExpressionAbs* N = Spawn<UMaterialExpressionAbs>(D);
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT(""));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("Saturate"))
				{
					UMaterialExpressionSaturate* N = Spawn<UMaterialExpressionSaturate>(D);
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT(""));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("Frac"))
				{
					UMaterialExpressionFrac* N = Spawn<UMaterialExpressionFrac>(D);
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT(""));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("Floor"))
				{
					UMaterialExpressionFloor* N = Spawn<UMaterialExpressionFloor>(D);
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT(""));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("Ceil"))
				{
					UMaterialExpressionCeil* N = Spawn<UMaterialExpressionCeil>(D);
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT(""));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("Round"))
				{
					UMaterialExpressionRound* N = Spawn<UMaterialExpressionRound>(D);
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT(""));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("Truncate"))
				{
					UMaterialExpressionTruncate* N = Spawn<UMaterialExpressionTruncate>(D);
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT(""));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("Sqrt"))
				{
					UMaterialExpressionMax* Mx = Spawn<UMaterialExpressionMax>(D + 1);
					ConnectSmart(AP.Expr, AP.OutputPin, Mx, TEXT("A"));
					Mx->ConstB = 0.0f;
					UMaterialExpressionSquareRoot* N = Spawn<UMaterialExpressionSquareRoot>(D);
					ConnectSmart(Mx, TEXT(""), N, TEXT(""));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("Rsq"))
				{
					UMaterialExpressionMax* Mx = Spawn<UMaterialExpressionMax>(D + 2);
					ConnectSmart(AP.Expr, AP.OutputPin, Mx, TEXT("A"));
					Mx->ConstB = 1e-12f;
					UMaterialExpressionSquareRoot* Sq = Spawn<UMaterialExpressionSquareRoot>(D + 1);
					ConnectSmart(Mx, TEXT(""), Sq, TEXT(""));
					UMaterialExpressionDivide* Dv = Spawn<UMaterialExpressionDivide>(D);
					Dv->ConstA = 1.0f;
					ConnectSmart(Sq, TEXT(""), Dv, TEXT("B"));
					Out.Pin = { Dv, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("Rcp"))
				{
					UMaterialExpressionDivide* Dv = Spawn<UMaterialExpressionDivide>(D);
					Dv->ConstA = 1.0f;
					ConnectSmart(AP.Expr, AP.OutputPin, Dv, TEXT("B"));
					Out.Pin = { Dv, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("Log2"))
				{
					UMaterialExpressionLogarithm2* N = Spawn<UMaterialExpressionLogarithm2>(D);
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT("X"));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("Exp2"))
				{
					UMaterialExpressionPower* N = Spawn<UMaterialExpressionPower>(D);
					FExprPin Two = MakeConst(2.0f, D + 1);
					ConnectSmart(Two.Expr, Two.OutputPin, N, TEXT("Base"));
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT("Exp"));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("Sin"))
				{
					UMaterialExpressionSine* N = Spawn<UMaterialExpressionSine>(D);
					if (N) N->Period = UE_TWO_PI;
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT(""));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("Cos"))
				{
					UMaterialExpressionCosine* N = Spawn<UMaterialExpressionCosine>(D);
					if (N) N->Period = UE_TWO_PI;
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT(""));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("DDX"))
				{
					UMaterialExpressionDDX* N = Spawn<UMaterialExpressionDDX>(D);
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT("Value"));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("DDY"))
				{
					UMaterialExpressionDDY* N = Spawn<UMaterialExpressionDDY>(D);
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT("Value"));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("Not"))
				{
					if (A.bIsBool)
					{
						UMaterialExpressionOneMinus* N = Spawn<UMaterialExpressionOneMinus>(D);
						ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT(""));
						Out.Pin = { N, TEXT(""), 1, D, false };
						Out.bIsBool = true;
					}
					else
					{
						UMaterialExpressionIf* N = Spawn<UMaterialExpressionIf>(D);
						FExprPin Zero = MakeConst(0.0f, D + 1);
						FExprPin One = MakeConst(1.0f, D + 1);
						ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT("A"));
						N->ConstB = 0.0f;
						ConnectSmart(Zero.Expr, Zero.OutputPin, N, TEXT("AGreaterThanB"));
						ConnectSmart(One.Expr, One.OutputPin, N, TEXT("AEqualsB"));
						ConnectSmart(Zero.Expr, Zero.OutputPin, N, TEXT("ALessThanB"));
						Out.Pin = { N, TEXT(""), 1, D, false };
						Out.bIsBool = true;
						CmpInfoMap.Add(N, { A, MakeConstF(0.0f), ESsaCmpOp::Eq });
					}
				}
				CseCache.Add(Key, Out);
				return Out;
			};

			auto EmitBin = [&](const FString& Op, const FSsaLane& A, const FSsaLane& B) -> FSsaLane
			{
				if (A.bIsBp && B.bIsBp) return MakeBpLane();
				if (B.bIsBp) return A;
				if (A.bIsBp) return (Op == TEXT("Neg") || Op == TEXT("Sub")) ? EmitUnary(TEXT("Neg"), B) : B;
				if (A.bIsConst && B.bIsConst)
				{
					const float X = A.ConstF, Y = B.ConstF;
					if (Op == TEXT("Add")) return MakeConstF(X + Y);
					if (Op == TEXT("Mul")) return MakeConstF(X * Y);
					if (Op == TEXT("Div")) return MakeConstF(FMath::Abs(Y) > 1e-12f ? (X / Y) : 0.0f);
					if (Op == TEXT("Min")) return MakeConstF(FMath::Min(X, Y));
					if (Op == TEXT("Max")) return MakeConstF(FMath::Max(X, Y));
					if (Op == TEXT("Fmod")) return MakeConstF(FMath::Abs(Y) > 1e-12f ? FMath::Fmod(X, Y) : 0.0f);
					if (Op == TEXT("Pow")) return MakeConstF(X <= 0.0f ? 0.0f : FMath::Pow(FMath::Max(X, 1e-12f), Y));
				}
				// Algebraic identities (never fold away dynamic expressions or parameters)
				if (Op == TEXT("Add"))
				{
					if (A.bIsConst && A.ConstF == 0.0f) return B;
					if (B.bIsConst && B.ConstF == 0.0f) return A;
					if (bVertexWpoMode)
					{
						if (B.Pin.Expr)
							if (const FSsaLane* NegB = NegOfMap.Find(B.Pin.Expr); NegB && SameLane(A, *NegB))
								return MakeConstF(0.0f);
						if (A.Pin.Expr)
							if (const FSsaLane* NegA = NegOfMap.Find(A.Pin.Expr); NegA && SameLane(B, *NegA))
								return MakeConstF(0.0f);
						if (A.VsBasisMask != 0 && B.VsBasisMask != 0 && A.VsBasisWorldAxis == B.VsBasisWorldAxis && (A.VsBasisMask & B.VsBasisMask) == 0)
						{
							const uint8 Comb = static_cast<uint8>(A.VsBasisMask | B.VsBasisMask);
							if (Comb == 0x7) return VsRelWorldPos[A.VsBasisWorldAxis];
						}
						if (A.VsTermMask != 0 && B.VsTermMask != 0 && A.VsTermAxis == B.VsTermAxis && (A.VsTermMask & B.VsTermMask) == 0)
						{
							const uint8 Comb = static_cast<uint8>(A.VsTermMask | B.VsTermMask);
							if (Comb == 0x3) return VsWorldPos[A.VsTermAxis];
							if (Comb == 0x7) return VsTwp[A.VsTermAxis];
						}
					}
				}
				else if (Op == TEXT("Mul"))
				{
					if (A.bIsConst && A.ConstF == 0.0f) return MakeConstF(0.0f);
					if (B.bIsConst && B.ConstF == 0.0f) return MakeConstF(0.0f);
					if (A.bIsConst && A.ConstF == 1.0f) return B;
					if (B.bIsConst && B.ConstF == 1.0f) return A;
				}
				else if (Op == TEXT("Div"))
				{
					if (B.bIsConst && B.ConstF == 1.0f) return A;
					if (A.bIsConst && A.ConstF == 0.0f) return MakeConstF(0.0f);
				}
				else if (Op == TEXT("Min") || Op == TEXT("Max"))
				{
					if (SameLane(A, B)) return A;
				}

				const FString Key = Op + TEXT("(") + LaneKey(A) + TEXT(",") + LaneKey(B) + TEXT(")");
				if (const FSsaLane* Hit = CseCache.Find(Key)) return *Hit;

				FExprPin AP = EnsurePin(A);
				FExprPin BP = EnsurePin(B);
				const int32 D = FMath::Max(0, FMath::Min(AP.Depth, BP.Depth) - 1);
				FSsaLane Out;
				if (Op == TEXT("Add"))
				{
					UMaterialExpressionAdd* N = Spawn<UMaterialExpressionAdd>(D);
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT("A"));
					ConnectSmart(BP.Expr, BP.OutputPin, N, TEXT("B"));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("Mul"))
				{
					UMaterialExpressionMultiply* N = Spawn<UMaterialExpressionMultiply>(D);
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT("A"));
					ConnectSmart(BP.Expr, BP.OutputPin, N, TEXT("B"));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("Div"))
				{
					UMaterialExpressionDivide* N = Spawn<UMaterialExpressionDivide>(D);
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT("A"));
					ConnectSmart(BP.Expr, BP.OutputPin, N, TEXT("B"));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("Min"))
				{
					UMaterialExpressionMin* N = Spawn<UMaterialExpressionMin>(D);
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT("A"));
					ConnectSmart(BP.Expr, BP.OutputPin, N, TEXT("B"));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("Max"))
				{
					UMaterialExpressionMax* N = Spawn<UMaterialExpressionMax>(D);
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT("A"));
					ConnectSmart(BP.Expr, BP.OutputPin, N, TEXT("B"));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("Fmod"))
				{
					UMaterialExpressionFmod* N = Spawn<UMaterialExpressionFmod>(D);
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT("A"));
					ConnectSmart(BP.Expr, BP.OutputPin, N, TEXT("B"));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				else if (Op == TEXT("Pow"))
				{
					UMaterialExpressionPower* N = Spawn<UMaterialExpressionPower>(D);
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT("Base"));
					ConnectSmart(BP.Expr, BP.OutputPin, N, TEXT("Exp"));
					Out.Pin = { N, TEXT(""), 1, D, false };
				}
				if (bVertexWpoMode)
				{
					if (Op == TEXT("Mul") && bVsBuiltBasics)
					{
						for (int32 r = 0; r < 3; ++r)
						{
							for (int32 c = 0; c < 3; ++c)
							{
								if ((SameLane(A, VsL2W[r][c]) && SameLane(B, VsLocalPos[r])) ||
								    (SameLane(B, VsL2W[r][c]) && SameLane(A, VsLocalPos[r])))
								{
									Out.VsBasisWorldAxis = c;
									Out.VsBasisMask = static_cast<uint8>(1u << r);
								}
							}
						}
					}
					else if (Op == TEXT("Add"))
					{
						if (A.VsBasisMask != 0 && B.VsBasisMask != 0 && A.VsBasisWorldAxis == B.VsBasisWorldAxis && (A.VsBasisMask & B.VsBasisMask) == 0)
						{
							Out.VsBasisWorldAxis = A.VsBasisWorldAxis;
							Out.VsBasisMask = static_cast<uint8>(A.VsBasisMask | B.VsBasisMask);
						}
						if (A.VsTermMask != 0 && B.VsTermMask != 0 && A.VsTermAxis == B.VsTermAxis && (A.VsTermMask & B.VsTermMask) == 0)
						{
							Out.VsTermAxis = A.VsTermAxis;
							Out.VsTermMask = static_cast<uint8>(A.VsTermMask | B.VsTermMask);
						}
					}
				}
				CseCache.Add(Key, Out);
				return Out;
			};

			auto EnsureVsScale = [&]()
			{
				EnsureVsBasics();
				if (bVsBuiltScale) return;
				bVsBuiltScale = true;
				for (int32 r = 0; r < 3; ++r)
				{
					FSsaLane L2 = EmitBin(TEXT("Add"),
						EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), VsL2W[r][0], VsL2W[r][0]), EmitBin(TEXT("Mul"), VsL2W[r][1], VsL2W[r][1])),
						EmitBin(TEXT("Mul"), VsL2W[r][2], VsL2W[r][2]));
					VsScale[r] = EmitUnary(TEXT("Sqrt"), L2);
				}
			};

			auto EmitCmp = [&](ESsaCmpOp CmpOp, const FSsaLane& A, const FSsaLane& B, bool bIsInt, bool bIsUnsigned) -> FSsaLane
			{
				if (A.bIsBp || B.bIsBp) return MakeConstU(0u, true);
				if (A.bIsConst && B.bIsConst)
				{
					bool R = false;
					if (bIsInt)
					{
						if (bIsUnsigned)
						{
							const uint32 X = A.ConstU, Y = B.ConstU;
							R = (CmpOp == ESsaCmpOp::Lt) ? (X < Y) : (CmpOp == ESsaCmpOp::Ge) ? (X >= Y) : (CmpOp == ESsaCmpOp::Eq) ? (X == Y) : (X != Y);
						}
						else
						{
							const int32 X = static_cast<int32>(A.ConstU), Y = static_cast<int32>(B.ConstU);
							R = (CmpOp == ESsaCmpOp::Lt) ? (X < Y) : (CmpOp == ESsaCmpOp::Ge) ? (X >= Y) : (CmpOp == ESsaCmpOp::Eq) ? (X == Y) : (X != Y);
						}
					}
					else
					{
						const float X = A.ConstF, Y = B.ConstF;
						R = (CmpOp == ESsaCmpOp::Lt) ? (X < Y) : (CmpOp == ESsaCmpOp::Ge) ? (X >= Y) : (CmpOp == ESsaCmpOp::Eq) ? (X == Y) : (X != Y);
					}
					return MakeConstU(R ? 0xFFFFFFFFu : 0u, true);
				}
				const FString Key = FString::Printf(TEXT("CMP%d(%s,%s)"), static_cast<int32>(CmpOp), *LaneKey(A), *LaneKey(B));
				if (const FSsaLane* Hit = CseCache.Find(Key)) return *Hit;
				FExprPin AP = EnsurePin(A);
				FExprPin BP = EnsurePin(B);
				const int32 D = FMath::Max(0, FMath::Min(AP.Depth, BP.Depth) - 1);
				UMaterialExpressionIf* N = Spawn<UMaterialExpressionIf>(D);
				ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT("A"));
				ConnectSmart(BP.Expr, BP.OutputPin, N, TEXT("B"));
				FExprPin One = MakeConst(1.0f, D + 1);
				FExprPin Zero = MakeConst(0.0f, D + 1);
				const bool Gt = (CmpOp == ESsaCmpOp::Ge || CmpOp == ESsaCmpOp::Ne);
				const bool Eq = (CmpOp == ESsaCmpOp::Ge || CmpOp == ESsaCmpOp::Eq);
				const bool Lt = (CmpOp == ESsaCmpOp::Lt || CmpOp == ESsaCmpOp::Ne);
				ConnectSmart((Gt ? One : Zero).Expr, TEXT(""), N, TEXT("AGreaterThanB"));
				ConnectSmart((Eq ? One : Zero).Expr, TEXT(""), N, TEXT("AEqualsB"));
				ConnectSmart((Lt ? One : Zero).Expr, TEXT(""), N, TEXT("ALessThanB"));
				FSsaLane Out;
				Out.Pin = { N, TEXT(""), 1, D, false };
				Out.bIsBool = true;
				CmpInfoMap.Add(N, { A, B, CmpOp });
				CseCache.Add(Key, Out);
				return Out;
			};

			auto EmitSelect = [&](const FSsaLane& Cond, const FSsaLane& TrueL, const FSsaLane& FalseL) -> FSsaLane
			{
				if (Cond.bIsConst) return IsTruth(Cond) ? TrueL : FalseL;
				if (Cond.bIsBp) return FalseL.IsUsable() ? FalseL : TrueL;
				if (TrueL.bIsBp && !FalseL.bIsBp) return FalseL;
				if (FalseL.bIsBp && !TrueL.bIsBp) return TrueL;
				if (SameLane(TrueL, FalseL)) return TrueL;

				const FString Key = FString::Printf(TEXT("SEL(%s,%s,%s)"), *LaneKey(Cond), *LaneKey(TrueL), *LaneKey(FalseL));
				if (const FSsaLane* Hit = CseCache.Find(Key)) return *Hit;

				FExprPin TP = EnsurePin(TrueL);
				FExprPin FP = EnsurePin(FalseL);
				if (const FSsaCmpInfo* Info = Cond.Pin.Expr ? CmpInfoMap.Find(Cond.Pin.Expr) : nullptr)
				{
					FExprPin AP = EnsurePin(Info->A);
					FExprPin BP = EnsurePin(Info->B);
					const int32 D = FMath::Max(0, FMath::Min(FMath::Min(AP.Depth, BP.Depth), FMath::Min(TP.Depth, FP.Depth)) - 1);
					UMaterialExpressionIf* N = Spawn<UMaterialExpressionIf>(D);
					ConnectSmart(AP.Expr, AP.OutputPin, N, TEXT("A"));
					ConnectSmart(BP.Expr, BP.OutputPin, N, TEXT("B"));
					const bool Gt = (Info->Op == ESsaCmpOp::Ge || Info->Op == ESsaCmpOp::Ne);
					const bool Eq = (Info->Op == ESsaCmpOp::Ge || Info->Op == ESsaCmpOp::Eq);
					const bool Lt = (Info->Op == ESsaCmpOp::Lt || Info->Op == ESsaCmpOp::Ne);
					ConnectSmart((Gt ? TP : FP).Expr, (Gt ? TP : FP).OutputPin, N, TEXT("AGreaterThanB"));
					ConnectSmart((Eq ? TP : FP).Expr, (Eq ? TP : FP).OutputPin, N, TEXT("AEqualsB"));
					ConnectSmart((Lt ? TP : FP).Expr, (Lt ? TP : FP).OutputPin, N, TEXT("ALessThanB"));
					FSsaLane Out;
					Out.Pin = { N, TEXT(""), 1, D, false };
					Out.bIsBool = TrueL.bIsBool && FalseL.bIsBool;
					Out.bIsUint = TrueL.bIsUint && FalseL.bIsUint;
					CseCache.Add(Key, Out);
					return Out;
				}
				FExprPin CP = EnsurePin(Cond);
				const int32 D = FMath::Max(0, FMath::Min(CP.Depth, FMath::Min(TP.Depth, FP.Depth)) - 1);
				UMaterialExpressionIf* N = Spawn<UMaterialExpressionIf>(D);
				ConnectSmart(CP.Expr, CP.OutputPin, N, TEXT("A"));
				N->ConstB = 0.0f;
				ConnectSmart(TP.Expr, TP.OutputPin, N, TEXT("AGreaterThanB"));
				ConnectSmart(FP.Expr, FP.OutputPin, N, TEXT("AEqualsB"));
				ConnectSmart(TP.Expr, TP.OutputPin, N, TEXT("ALessThanB"));
				FSsaLane Out;
				Out.Pin = { N, TEXT(""), 1, D, false };
				Out.bIsBool = TrueL.bIsBool && FalseL.bIsBool;
				Out.bIsUint = TrueL.bIsUint && FalseL.bIsUint;
				CseCache.Add(Key, Out);
				return Out;
			};

			auto IsNormalFloatBits = [](uint32 U) -> bool
			{
				const uint32 Mag = U & 0x7FFFFFFFu;
				return Mag >= 0x00800000u && Mag < 0x7F800000u;
			};
			auto ReadBoolAnd = [&](const FSsaLane& A, const FSsaLane& B) -> FSsaLane
			{
				if (A.bIsBp || B.bIsBp) return MakeConstU(0u, true);
				// Handle special float/bool masks BEFORE raw integer folding so and(cmp, 0x3f800000) yields 1.0f, not 1065353216.0f!
				if (B.bIsConst && B.ConstU == 0xFFFFFFFFu) return A;
				if (A.bIsConst && A.ConstU == 0xFFFFFFFFu) return B;
				if ((B.bIsConst && B.ConstU == 0u) || (A.bIsConst && A.ConstU == 0u)) return MakeConstU(0u, true);
				if (B.bIsConst && B.ConstU == 0x3F800000u) return A.bIsConst ? MakeConstF(IsTruth(A) ? 1.0f : 0.0f) : EmitSelect(A, MakeConstF(1.0f), MakeConstF(0.0f));
				if (A.bIsConst && A.ConstU == 0x3F800000u) return B.bIsConst ? MakeConstF(IsTruth(B) ? 1.0f : 0.0f) : EmitSelect(B, MakeConstF(1.0f), MakeConstF(0.0f));
				if (B.bIsConst && B.ConstU == 0x7FFFFFFFu) return EmitUnary(TEXT("Abs"), A);
				if (A.bIsConst && A.ConstU == 0x7FFFFFFFu) return EmitUnary(TEXT("Abs"), B);
				// Arbitrary IEEE float constant mask (e.g. and(cmp, 0x3f000000) == Select(cmp, 0.5, 0.0))
				if (B.bIsConst && A.bIsBool && IsNormalFloatBits(B.ConstU)) return A.bIsConst ? MakeConstF(IsTruth(A) ? U2F(B.ConstU) : 0.0f) : EmitSelect(A, MakeConstF(U2F(B.ConstU)), MakeConstF(0.0f));
				if (A.bIsConst && B.bIsBool && IsNormalFloatBits(A.ConstU)) return B.bIsConst ? MakeConstF(IsTruth(B) ? U2F(A.ConstU) : 0.0f) : EmitSelect(B, MakeConstF(U2F(A.ConstU)), MakeConstF(0.0f));
				if (A.bIsConst && B.bIsConst) return MakeConstU(A.ConstU & B.ConstU, A.bIsBool && B.bIsBool);
				if (A.bIsBool && B.bIsBool)
				{
					FSsaLane R = EmitBin(TEXT("Mul"), A, B);
					R.bIsBool = true;
					return R;
				}
				if (B.bIsBool) return EmitSelect(B, A, MakeConstF(0.0f));
				if (A.bIsBool) return EmitSelect(A, B, MakeConstF(0.0f));
				// Exact pure-native 16-bit integer bitmask extraction (e.g. GradientNoise/SimplexNoise3D 0x8000 / 0x4000 / 8192).
				if (!A.bIsBool && !B.bIsBool && (B.bIsConst || A.bIsConst))
				{
					const FSsaLane& ValL = B.bIsConst ? A : B;
					const uint32 Mask = B.bIsConst ? B.ConstU : A.ConstU;
					if (Mask > 0u && Mask <= 0xFFFFu && !ValL.bIsConst && ValL.Pin.IsValid())
					{
						FSsaLane Sum;
						bool bHasSum = false;
						for (int32 Bit = 0; Bit < 16; ++Bit)
						{
							if ((Mask & (1u << Bit)) == 0u) continue;
							const float InvScale = 1.0f / static_cast<float>(1u << (Bit + 1));
							const float BitVal = static_cast<float>(1u << Bit);
							FSsaLane Fr = EmitUnary(TEXT("Frac"), EmitBin(TEXT("Mul"), ValL, MakeConstF(InvScale)));
							FSsaLane BitF = EmitUnary(TEXT("Floor"), EmitBin(TEXT("Mul"), Fr, MakeConstF(2.0f)));
							FSsaLane Term = (Bit > 0) ? EmitBin(TEXT("Mul"), BitF, MakeConstF(BitVal)) : BitF;
							Sum = bHasSum ? EmitBin(TEXT("Add"), Sum, Term) : Term;
							bHasSum = true;
						}
						if (bHasSum) { Sum.bIsUint = true; return Sum; }
					}
				}
				return EmitSelect(B, A, MakeConstF(0.0f));
			};
			auto FoldBitwiseIntoIf = [&](auto& Self, const FSsaLane& IfLane, uint32 Mask, int32 OpKind) -> FSsaLane
			{
				if (const UMaterialExpressionConstant* C = Cast<UMaterialExpressionConstant>(IfLane.Pin.Expr))
				{
					const uint32 U = static_cast<uint32>(static_cast<int32>(FMath::RoundToInt(C->R)));
					const uint32 R = (OpKind == 0) ? (U | Mask) : (OpKind == 1 ? (U & Mask) : (U ^ Mask));
					return MakeConstU(R);
				}
				if (const UMaterialExpressionIf* IfN = Cast<UMaterialExpressionIf>(IfLane.Pin.Expr))
				{
					if (IfN->A.Expression && IfN->AGreaterThanB.Expression && IfN->ALessThanB.Expression)
					{
						FSsaLane GtIn; GtIn.Pin = { IfN->AGreaterThanB.Expression, TEXT(""), 1, IfLane.Pin.Depth + 1, false };
						FSsaLane LtIn; LtIn.Pin = { IfN->ALessThanB.Expression, TEXT(""), 1, IfLane.Pin.Depth + 1, false };
						FSsaLane NGt = Self(Self, GtIn, Mask, OpKind);
						FSsaLane NLt = Self(Self, LtIn, Mask, OpKind);
						FSsaLane NEq = NGt;
						if (IfN->AEqualsB.Expression)
						{
							FSsaLane EqIn; EqIn.Pin = { IfN->AEqualsB.Expression, TEXT(""), 1, IfLane.Pin.Depth + 1, false };
							NEq = Self(Self, EqIn, Mask, OpKind);
						}
						if (NGt.Pin.IsValid() && NLt.Pin.IsValid() && NEq.Pin.IsValid())
						{
							UMaterialExpressionIf* OutIf = Spawn<UMaterialExpressionIf>(FMath::Max(0, IfLane.Pin.Depth));
							if (OutIf)
							{
								OutIf->ConstB = IfN->ConstB;
								OutIf->A.Connect(IfN->A.OutputIndex, IfN->A.Expression);
								if (IfN->B.Expression) OutIf->B.Connect(IfN->B.OutputIndex, IfN->B.Expression);
								ConnectSmart(NGt.Pin.Expr, NGt.Pin.OutputPin, OutIf, TEXT("AGreaterThanB"));
								ConnectSmart(NEq.Pin.Expr, NEq.Pin.OutputPin, OutIf, TEXT("AEqualsB"));
								ConnectSmart(NLt.Pin.Expr, NLt.Pin.OutputPin, OutIf, TEXT("ALessThanB"));
								FSsaLane Out;
								Out.Pin = { OutIf, TEXT(""), 1, FMath::Max(0, IfLane.Pin.Depth), false };
								Out.bIsUint = true;
								return Out;
							}
						}
					}
				}
				return FSsaLane();
			};
			auto ReadBoolOr = [&](const FSsaLane& A, const FSsaLane& B) -> FSsaLane
			{
				if (A.bIsBp && B.bIsBp) return MakeConstU(0u, true);
				if (A.bIsBp) return B;
				if (B.bIsBp) return A;
				if (A.bIsConst && B.bIsConst) return MakeConstU(A.ConstU | B.ConstU, A.bIsBool && B.bIsBool);
				if ((A.bIsConst && A.ConstU == 0xFFFFFFFFu) || (B.bIsConst && B.ConstU == 0xFFFFFFFFu)) return MakeConstU(0xFFFFFFFFu, true);
				if (A.bIsConst && A.ConstU == 0u) return B;
				if (B.bIsConst && B.ConstU == 0u) return A;
				if (B.bIsConst && B.ConstU == 0x80000000u) return EmitUnary(TEXT("Neg"), EmitUnary(TEXT("Abs"), A));
				if (A.bIsConst && A.ConstU == 0x80000000u) return EmitUnary(TEXT("Neg"), EmitUnary(TEXT("Abs"), B));
				if (B.bIsConst && A.bIsUint) { FSsaLane F = FoldBitwiseIntoIf(FoldBitwiseIntoIf, A, B.ConstU, 0); if (F.Pin.IsValid()) return F; }
				if (A.bIsConst && B.bIsUint) { FSsaLane F = FoldBitwiseIntoIf(FoldBitwiseIntoIf, B, A.ConstU, 0); if (F.Pin.IsValid()) return F; }
				FSsaLane R = EmitBin(TEXT("Max"), A, B);
				R.bIsBool = A.bIsBool && B.bIsBool;
				return R;
			};
			auto ReadBoolXor = [&](const FSsaLane& A, const FSsaLane& B) -> FSsaLane
			{
				if (A.bIsBp && B.bIsBp) return MakeConstU(0u, true);
				if (A.bIsBp) return B;
				if (B.bIsBp) return A;
				if (A.bIsConst && B.bIsConst) return MakeConstU(A.ConstU ^ B.ConstU, A.bIsBool && B.bIsBool);
				if (B.bIsConst && B.ConstU == 0x80000000u) return EmitUnary(TEXT("Neg"), A);
				if (A.bIsConst && A.ConstU == 0x80000000u) return EmitUnary(TEXT("Neg"), B);
				FSsaLane Diff = EmitBin(TEXT("Add"), A, EmitUnary(TEXT("Neg"), B));
				FSsaLane R = EmitUnary(TEXT("Abs"), Diff);
				R.bIsBool = A.bIsBool && B.bIsBool;
				return R;
			};

			auto ReadInputLane = [&](const FString& Base, TCHAR Ch) -> FSsaLane
			{
				const FString Key = Base + TEXT(".") + FString::Chr(Ch);
				if (const FSsaLane* Hit = InputLaneCache.Find(Key)) return *Hit;
				FSsaLane Out;
				const int32 Ci = SwizIdx(Ch);
				if (bVertexWpoMode)
				{
					EnsureVsBasics();
					const FString* Sem = VsAttrSemByReg.Find(Base);
					const int32* IdxP = VsAttrIdxByReg.Find(Base);
					const int32 Idx = IdxP ? *IdxP : -1;
					if (Sem && *Sem == TEXT("ATTRIBUTE"))
					{
						if (Idx == 0 || Idx == 14) Out = (Ci < 3) ? VsLocalPos[Ci] : MakeConstF(1.0f);
						else if (Idx == 1) Out = MakeConstF(Ci == 0 ? 1.0f : 0.0f);
						else if (Idx == 2) Out = MakeConstF(Ci >= 2 ? 1.0f : 0.0f);
						else if (Idx == 3)
						{
							if (!CachedVertexColor) CachedVertexColor = Spawn<UMaterialExpressionVertexColor>(8);
							Out = PinToLane(ApplyMask({ CachedVertexColor, TEXT(""), 4, 8, false }, FString::Chr(Ch), true));
						}
						else if (Idx == 4 || Idx == 5 || Idx == 6)
						{
							if (Ci >= 2) Out = MakeConstF(0.0f);
							else
							{
								const int32 UvI = Idx - 4;
								UMaterialExpressionTextureCoordinate* Tc = Spawn<UMaterialExpressionTextureCoordinate>(8);
								if (Tc) Tc->CoordinateIndex = UvI;
								Out = PinToLane(ApplyMask({ Tc, TEXT(""), 2, 8, false }, FString::Chr(Ch), true));
							}
						}
						else if (bVsHasIsmXform && (Idx == 8 || Idx == 9 || Idx == 10))
						{
							const int32 Row = Idx - 8;
							if (Ci < 3) Out = VsL2W[Row][Ci];
							else Out = VsObjPos[Row];
						}
						else Out = MakeConstU(0u);
					}
					else Out = MakeConstU(0u);
					InputLaneCache.Add(Key, Out);
					return Out;
				}
				const EInputSemantic* Sem = InputSemantics.Find(Base);
				if (Sem && *Sem == EInputSemantic::SvPosition)
				{
					if (Ch == TEXT('x') || Ch == TEXT('y'))
					{
						if (!CachedScreenPos) CachedScreenPos = Spawn<UMaterialExpressionScreenPosition>(8);
						if (!CachedViewSizeProp)
						{
							CachedViewSizeProp = Spawn<UMaterialExpressionViewProperty>(8);
							if (CachedViewSizeProp) CachedViewSizeProp->Property = MEVP_ViewSize;
						}
						FExprPin SpLane = ApplyMask({ CachedScreenPos, TEXT(""), 2, 8, false }, FString::Chr(Ch), true);
						FExprPin VsLane = ApplyMask({ CachedViewSizeProp, TEXT(""), 2, 8, false }, FString::Chr(Ch), true);
						Out = EmitBin(TEXT("Mul"), PinToLane(SpLane), PinToLane(VsLane));
					}
					else if (Ch == TEXT('w')) Out = MakeConstF(1.0f);
					else Out = MakeConstF(0.0f);
				}
				else if (Sem && (*Sem == EInputSemantic::Boilerplate || *Sem == EInputSemantic::IndirectIrradiance))
				{
					Out = MakeBpLane();
				}
				else if (Sem && *Sem == EInputSemantic::TranslatedWorldPos)
				{
					// DXBC TEXCOORD8/9 carries camera-relative TranslatedWorldPosition (WPT_CameraRelative).
					// Combined with PreViewTranslation = WPT_CameraRelative - WPT_Default on ViewCB[70],
					// both normalize(-v) -> CameraVectorWS and v - ViewCB[70] -> AbsoluteWorldPosition are exact.
					if (Ch == TEXT('w')) Out = MakeConstF(1.0f);
					else
					{
						if (!CachedTwpWs)
						{
							CachedTwpWs = Spawn<UMaterialExpressionWorldPosition>(8);
							if (CachedTwpWs) CachedTwpWs->WorldPositionShaderOffset = WPT_CameraRelative;
						}
						Out = PinToLane(ApplyMask({ CachedTwpWs, TEXT(""), 3, 8, false }, FString::Chr(Ch), true));
					}
				}
				else if (Sem && *Sem == EInputSemantic::VertexColor && Material && (Material->MaterialDomain == MD_UI || (PsViewCbSlot < 0 && bHasOriginalPositionSig)))
				{
					// TSlateMaterialShaderPSDefault already multiplies material output by Slate VertexColor (v1).
					Out = MakeConstF(1.0f);
				}
				else
				{
					CurrentDstMask = FString::Chr(Ch);
					CurrentOpCode = TEXT("mov");
					Out = PinToLane(ResolveOperand(Key));
				}
				InputLaneCache.Add(Key, Out);
				return Out;
			};

			auto ReadCbLane = [&](const FString& Base, TCHAR Ch) -> FSsaLane
			{
				const FString Key = Base + TEXT(".") + FString::Chr(Ch);
				if (const FSsaLane* Hit = CbLaneCache.Find(Key)) return *Hit;
				int32 LBr = INDEX_NONE, RBr = INDEX_NONE, Slot = -1;
				FString CbName = Base.ToLower();
				if (Base.FindChar(TEXT('['), LBr) && Base.FindChar(TEXT(']'), RBr) && RBr > LBr)
				{
					CbName = Base.Left(LBr).ToLower();
					Slot = FCString::Atoi(*Base.Mid(LBr + 1, RBr - LBr - 1));
				}
				const int32 Lane = SwizIdx(Ch);
				FSsaLane Out;
				bool bHandled = false;
				if (bVertexWpoMode)
				{
					EnsureVsBasics();
					if (CbName.Equals(ViewCbPrefix, ESearchCase::IgnoreCase))
					{
						if (Slot >= 0 && Slot <= 3)
						{
							Out = MakeConstF(Lane == Slot ? 1.0f : 0.0f);
							bHandled = true;
						}
						else if (Slot == 67)
						{
							Out = (Lane < 3) ? VsCamPos[Lane] : MakeConstF(1.0f);
							bHandled = true;
						}
						else if (Slot == 62 || Slot == 70 || Slot == 72 || Slot == 76)
						{
							if (Lane < 3)
							{
								bVsUsesPreView = true;
								if (!VsPreView[Lane].Pin.IsValid() && !VsPreView[Lane].bIsConst)
								{
									VsPreView[Lane] = EmitBin(TEXT("Add"), VsTwp[Lane], EmitUnary(TEXT("Neg"), VsWorldPos[Lane]));
									VsPreView[Lane].VsTermAxis = Lane;
									VsPreView[Lane].VsTermMask = 4;
								}
								Out = VsPreView[Lane];
							}
							else Out = MakeConstF(0.0f);
							bHandled = true;
						}
						else if (Slot == 60 || Slot == 64 || Slot == 125 || Slot == 128)
						{
							Out = MakeConstF(0.0f);
							bHandled = true;
						}
						else if (Slot == 142 && Lane == 2)
						{
							Out = VsTimeLane;
							bHandled = true;
						}
						else if (VsSoaSlots.Contains(Slot))
						{
							Out = MakeConstU(Lane == 0 ? 1u : 0u);
							bHandled = true;
						}
					}
					else if (!VsPrimCbPrefix.IsEmpty() && CbName.Equals(VsPrimCbPrefix, ESearchCase::IgnoreCase))
					{
						if (Slot >= 0 && Slot <= 2) { Out = (Lane < 3) ? VsL2W[Slot][Lane] : MakeConstF(0.0f); bHandled = true; }
						else if (Slot == 3) { Out = (Lane < 3) ? VsObjPos[Lane] : MakeConstF(1.0f); bHandled = true; }
						else if (Slot == 4 || Slot == 14)
						{
							if (Lane < 3)
							{
								EnsureVsScale();
								if (!VsInvScale[Lane].Pin.IsValid() && !VsInvScale[Lane].bIsConst)
									VsInvScale[Lane] = EmitUnary(TEXT("Rcp"), VsScale[Lane]);
								Out = VsInvScale[Lane];
							}
							else Out = MakeConstF(1.0f);
							bHandled = true;
						}
						else if (Slot == 10) { Out = (Lane < 3) ? VsObjPos[Lane] : MakeConstF(100.0f); bHandled = true; }
					}
					else if (VsPre418ClipSlot >= 0 && CbName.Equals(TEXT("cb0")) && Slot >= VsPre418ClipSlot && Slot <= VsPre418ClipSlot + 4)
					{
						const int32 Off = Slot - VsPre418ClipSlot;
						Out = (Off < 4) ? MakeConstF(Lane == Off ? 1.0f : 0.0f) : MakeConstF(0.0f);
						bHandled = true;
					}
					else if (VsPgCbSlot >= 0 && CbName.Equals(VsPgCbName, ESearchCase::IgnoreCase) && Slot == VsPgCbSlot)
					{
						Out = MakeConstU(Lane == 2 ? 1u : 0u);
						bHandled = true;
					}
				}
				const bool bIsSlateUi = (Material && Material->MaterialDomain == MD_UI) || (PsViewCbSlot < 0 && bHasOriginalPositionSig);
				if (!bHandled && CbName.Equals(ViewCbPrefix, ESearchCase::IgnoreCase))
				{
					bHandled = true;
					auto V4 = [&](float X, float Y, float Z, float W) { return (Lane == 0) ? X : (Lane == 1 ? Y : (Lane == 2 ? Z : W)); };
					auto MakeTanHalfFovLane = [&](int32 Ax) -> FSsaLane
					{
						if (!CachedTanHalfFovProp)
						{
							CachedTanHalfFovProp = Spawn<UMaterialExpressionViewProperty>(8);
							if (CachedTanHalfFovProp) CachedTanHalfFovProp->Property = MEVP_TanHalfFieldOfView;
						}
						return PinToLane(ApplyMask({ CachedTanHalfFovProp, TEXT(""), 2, 8, false }, Ax == 0 ? TEXT("x") : TEXT("y"), true));
					};
					auto MakeWorldToViewVec = [&](int32 Row) -> FExprPin
					{
						const int32 ClampedRow = FMath::Clamp(Row, 0, 3);
						if (CachedWorldToViewVec[ClampedRow].Expr)
							return CachedWorldToViewVec[ClampedRow];
						UMaterialExpression* Src = nullptr;
						if (ClampedRow < 3)
						{
							UMaterialExpressionConstant3Vector* Basis = Spawn<UMaterialExpressionConstant3Vector>(7);
							if (Basis) Basis->Constant = FLinearColor(ClampedRow == 0 ? 1.0f : 0.0f, ClampedRow == 1 ? 1.0f : 0.0f, ClampedRow == 2 ? 1.0f : 0.0f, 0.0f);
							Src = Basis;
						}
						else
						{
							if (!CachedCamPos) CachedCamPos = Spawn<UMaterialExpressionCameraPositionWS>(8);
							FExprPin CamP = MakeDemotedWS(CachedCamPos, 7);
							UMaterialExpressionMultiply* NegCam = Spawn<UMaterialExpressionMultiply>(7);
							if (NegCam)
							{
								NegCam->ConstB = -1.0f;
								ConnectSmart(CamP.Expr, CamP.OutputPin, NegCam, TEXT("A"));
							}
							Src = NegCam;
						}
						UMaterialExpressionTransform* Xf = Spawn<UMaterialExpressionTransform>(7);
						if (Xf) { Xf->TransformSourceType = TRANSFORMSOURCE_World; Xf->TransformType = TRANSFORM_View; }
						ConnectSmart(Src, TEXT(""), Xf, TEXT(""));
						CachedWorldToViewVec[ClampedRow] = { Xf, TEXT(""), 3, 7, false };
						return CachedWorldToViewVec[ClampedRow];
					};
					if (Slot == 31) Out = MakeConstF(V4(0, 0, 1, 0));
					else if (Slot == 36) Out = (Lane == 0) ? MakeTanHalfFovLane(0) : MakeConstF(0.0f);
					else if (Slot == 37) Out = (Lane == 1) ? MakeTanHalfFovLane(1) : MakeConstF(0.0f);
					else if (Slot >= 12 && Slot <= 14)
					{
						if (Lane < 3)
						{
							const FExprPin ViewVec = MakeWorldToViewVec(Slot - 12);
							Out = PinToLane(ApplyMask(ViewVec, FString::Chr(Ch), true));
						}
						else Out = MakeConstF(0.0f);
					}
					else if (Slot == 15) Out = MakeConstF(V4(0, 0, 0, 1));
					else if (Slot >= 4 && Slot <= 7 && !bIsSlateUi && !(Material && Material->MaterialDomain == MD_PostProcess))
					{
						const int32 Row = Slot - 4;
						const FExprPin ViewVec = MakeWorldToViewVec(Row);
						if (Lane == 0) Out = EmitBin(TEXT("Div"), PinToLane(ApplyMask(ViewVec, TEXT("x"), true)), MakeTanHalfFovLane(0));
						else if (Lane == 1) Out = EmitBin(TEXT("Div"), PinToLane(ApplyMask(ViewVec, TEXT("y"), true)), MakeTanHalfFovLane(1));
						else if (Lane == 2) Out = MakeConstF(0.0f);
						else Out = PinToLane(ApplyMask(ViewVec, TEXT("z"), true));
					}
					else if (Slot == 44) Out = MakeConstF(V4(1, 0, 0, 0));
					else if (Slot == 45) Out = MakeConstF(V4(0, 1, 0, 0));
					else if (Slot == 46) Out = MakeConstF(V4(0, 0, 1, 0));
					else if (Slot == 47) Out = MakeConstF(V4(0, 0, 0, 1));
					else if (Slot == 65) Out = MakeConstF(V4(0, 0, 0, -0.005f));
					else if (Slot == 66) Out = MakeConstF(V4(0.5f, -0.5f, 0.5f, 0.5f));
					else if (Slot == 70)
					{
						if (Lane < 3)
						{
							if (!CachedTwpWs)
							{
								CachedTwpWs = Spawn<UMaterialExpressionWorldPosition>(8);
								if (CachedTwpWs) CachedTwpWs->WorldPositionShaderOffset = WPT_CameraRelative;
							}
							if (!CachedWorldPos) CachedWorldPos = Spawn<UMaterialExpressionWorldPosition>(8);
							FExprPin RelLane = ApplyMask({ CachedTwpWs, TEXT(""), 3, 8, false }, FString::Chr(Ch), true);
							FExprPin AbsLane = ApplyMask({ CachedWorldPos, TEXT(""), 3, 8, false }, FString::Chr(Ch), true);
							Out = EmitBin(TEXT("Add"), PinToLane(RelLane), EmitUnary(TEXT("Neg"), PinToLane(AbsLane)));
						}
						else Out = MakeConstF(0.0f);
					}
					else if (Slot == 129 || Slot == 140 || Slot == 143 || Slot == 145 || Slot == 152 || Slot == 154) Out = MakeConstF(0.0f);
					else if (Slot == 132)
					{
						if (!CachedViewSizeProp)
						{
							CachedViewSizeProp = Spawn<UMaterialExpressionViewProperty>(8);
							if (CachedViewSizeProp) CachedViewSizeProp->Property = MEVP_ViewSize;
						}
						FExprPin VsPin = ApplyMask({ CachedViewSizeProp, TEXT(""), 2, 8, false }, (Lane & 1) ? TEXT("y") : TEXT("x"), true);
						Out = (Lane < 2) ? PinToLane(VsPin) : EmitUnary(TEXT("Rcp"), PinToLane(VsPin));
					}
					else if (Slot == 133) Out = MakeConstF(V4(0, 0, 1, 1));
					else if (Slot == 136 || Slot == 137 || Slot == 141 || Slot == 229) Out = MakeConstF(V4(0, 0, 0, 1));
					else if (bIsRvtOutputShader && Slot == 223)
				{
					// Neutral virtual texture LOD / feedback scale during material evaluation
					Out = MakeConstF(1.0f);
					bHandled = true;
				}
				else if (bIsRvtOutputShader && Slot == 225)
				{
					// Neutral virtual texture debug overlay weight (0 = real terrain color)
					Out = MakeConstF(0.0f);
					bHandled = true;
				}
				else if (Slot == 138) { Out = MakeConstF(V4(0, 0, 0, 1)); }
				else if (Slot == 139) { Out = MakeConstF(V4(0, 1, 0, 0)); }
				else if (Slot == 183) { Out = MakeConstF(0.0f); }
					else if (Slot == 142 && Lane == 1) Out = MakeConstF(0.0f);
					else if (Slot == 144) Out = MakeConstU(V4(1, 0, 1, 1) > 0.5f ? 1u : 0u, true);
					else if (Slot == 230) Out = MakeConstU(1u, true);
					else bHandled = false;
				}
				else if (!CbName.Equals(ViewCbPrefix, ESearchCase::IgnoreCase) &&
				         !CbName.Equals(MaterialCbPrefix, ESearchCase::IgnoreCase) &&
				         !PsMpcCbSlots.Contains(CbName) && Slot == 114 && Lane == 3)
				{
					// Fog/volumetric pass guard (disabled in neutral surface evaluation across UE 4.21..5.x cb slots)
					Out = MakeConstF(0.0f);
					bHandled = true;
				}
				if (!bHandled && Material && Material->MaterialDomain == MD_PostProcess &&
				    !MaterialCbPrefix.Equals(TEXT("cb0"), ESearchCase::IgnoreCase) &&
				    !ViewCbPrefix.Equals(TEXT("cb0"), ESearchCase::IgnoreCase) &&
				    CbName.Equals(TEXT("cb0"), ESearchCase::IgnoreCase))
				{
					if (Slot == 0 || Slot == 1)
					{
						Out = MakeConstF(Lane < 2 ? 0.0f : 1.0f);
						bHandled = true;
					}
					else if (Slot == 10)
					{
						if (Lane < 2) Out = MakeConstU(0u);
						else
						{
							if (!CachedViewSizeProp)
							{
								CachedViewSizeProp = Spawn<UMaterialExpressionViewProperty>(8);
								if (CachedViewSizeProp) CachedViewSizeProp->Property = MEVP_ViewSize;
							}
							FExprPin VsPin = ApplyMask({ CachedViewSizeProp, TEXT(""), 2, 8, false }, (Lane & 1) ? TEXT("y") : TEXT("x"), true);
							Out = EmitUnary(TEXT("Rcp"), PinToLane(VsPin));
						}
						bHandled = true;
					}
				}
				if (!bHandled && bIsSlateUi && !CbName.Equals(MaterialCbPrefix, ESearchCase::IgnoreCase) &&
				    (Slot == 0 || Slot == 1 || Slot == 2))
				{
					// SlateElementPixelShader View/Slate uniform block across UE 4.21..5.7:
					//   slots 0..2 default to (1,1,1,1) (InvGamma=1, InvDispGamma=1, 1, Contrast=1)
					Out = MakeConstF(1.0f);
					bHandled = true;
				}
				else if (!bHandled && bIsSlateUi && !CbName.Equals(MaterialCbPrefix, ESearchCase::IgnoreCase) &&
				         (Slot == 3 || Slot == 4 || Slot == 5))
				{
					// SlateElementPixelShader ShaderFlags / extra regs default to 0
					Out = MakeConstF(0.0f);
					bHandled = true;
				}
				else if (!bHandled && !bVertexWpoMode && Material && Material->MaterialDomain == MD_DeferredDecal &&
				         !MaterialCbPrefix.Equals(TEXT("cb0"), ESearchCase::IgnoreCase) &&
				         !ViewCbPrefix.Equals(TEXT("cb0"), ESearchCase::IgnoreCase) &&
				         CbName.Equals(TEXT("cb0"), ESearchCase::IgnoreCase) &&
				         (Slot == 13 || Slot == 14))
				{
					// DeferredDecal.usf DecalParams: x=FadeAlpha(1.0), y=LifetimeOpacity(1.0) (slot 13 in UE4, slot 14 in UE5 after DecalPositionHigh).
					Out = MakeConstF(Lane < 2 ? 1.0f : 0.0f);
					bHandled = true;
				}
				else if (!bHandled && !bVertexWpoMode && (Slot == 4 || Slot == 5 || Slot == 11) &&
				         !CbName.Equals(ViewCbPrefix, ESearchCase::IgnoreCase) &&
				         !CbName.Equals(MaterialCbPrefix, ESearchCase::IgnoreCase) &&
				         (CbName.Equals(TEXT("cb2")) || CbName.Equals(TEXT("cb3"))) &&
				         PsVertexFactory.Contains(TEXT("Niagara")))
				{
					// Niagara VF DynamicParam / SubUV / Color bound masks default to 0xFFFFFFFF (all dynamic inputs present).
					Out = MakeConstU(0xFFFFFFFFu, true);
					bHandled = true;
				}
				if (!bHandled)
				{
					CurrentDstMask = FString::Chr(Ch);
					CurrentOpCode = TEXT("mov");
					Out = PinToLane(ResolveOperand(Key));
					if (Out.bIsBp && CbName.Equals(ViewCbPrefix, ESearchCase::IgnoreCase))
					{
						// Neutral value for unmapped ViewCB slots (matches verify_material.py view_cb default 0.0f, never leaks sky/fog/exposure!).
						Out = MakeConstF(0.0f);
					}
				}
				CbLaneCache.Add(Key, Out);
				return Out;
			};

			auto ReadOp = [&](TMap<FString, TArray<FSsaLane>>& State, const FString& RawArg, bool bAsUint, FSsaLane Out[4])
			{
				FString Tok = RawArg.TrimStartAndEnd();
				bool bNeg = false, bAbs = false;
				if (Tok.StartsWith(TEXT("-"))) { bNeg = true; Tok.RightChopInline(1); }
				if (Tok.StartsWith(TEXT("|")) && Tok.EndsWith(TEXT("|"))) { bAbs = true; Tok = Tok.Mid(1, Tok.Len() - 2); }
				if (Tok.StartsWith(TEXT("l(")) && Tok.EndsWith(TEXT(")")))
				{
					ParseLitVec4(Tok, bAsUint, Out);
				}
				else
				{
					FString Base, Swiz;
					SplitRegSwizzle(Tok, Base, Swiz);
					const FString P4 = PadSwiz4(Swiz);
					if (Base.StartsWith(TEXT("v")) && Base.Len() >= 2 && FChar::IsDigit(Base[1]))
					{
						for (int32 k = 0; k < 4; ++k) Out[k] = ReadInputLane(Base, P4[k]);
					}
					else if (Base.StartsWith(TEXT("cb")))
					{
						for (int32 k = 0; k < 4; ++k) Out[k] = ReadCbLane(Base, P4[k]);
					}
					else if (Base.StartsWith(TEXT("icb[")) && IcbRows.Num() > 0)
					{
						int32 RBr = INDEX_NONE;
						Base.FindChar(TEXT(']'), RBr);
						const FString IdxExpr = (RBr > 4) ? Base.Mid(4, RBr - 4).TrimStartAndEnd() : FString();
						int32 ConstOff = 0;
						FString IdxReg;
						int32 PlusPos = INDEX_NONE;
						if (IdxExpr.FindChar(TEXT('+'), PlusPos))
						{
							IdxReg = IdxExpr.Left(PlusPos).TrimStartAndEnd();
							ConstOff = FCString::Atoi(*IdxExpr.Mid(PlusPos + 1).TrimStartAndEnd());
						}
						else if (!IdxExpr.IsEmpty() && FChar::IsDigit(IdxExpr[0]))
						{
							ConstOff = FCString::Atoi(*IdxExpr);
						}
						else IdxReg = IdxExpr;

						FSsaLane IdxLane;
						bool bDynIdx = false;
						if (!IdxReg.IsEmpty())
						{
							FString IB, IS;
							SplitRegSwizzle(IdxReg, IB, IS);
							const FString IP4 = PadSwiz4(IS);
							if (const TArray<FSsaLane>* RegVec = State.Find(IB))
							{
								IdxLane = (*RegVec)[SwizIdx(IP4[0])];
								if (IdxLane.bIsConst)
									ConstOff += static_cast<int32>(IdxLane.bIsUint ? IdxLane.ConstU : static_cast<uint32>(IdxLane.ConstF));
								else bDynIdx = true;
							}
						}
						if (!bDynIdx)
						{
							const int32 RowIdx = FMath::Clamp(ConstOff, 0, IcbRows.Num() - 1);
							for (int32 k = 0; k < 4; ++k) Out[k] = MakeConstF(IcbRows[RowIdx].V[SwizIdx(P4[k])]);
						}
						else
						{
							// Check if ICB is a standard identity matrix (very common for triplanar/WorldAligned axes):
							// icb[idx].c == (idx == c ? 1 : 0), which emits 1 If per component instead of a 3-deep chain!
							bool bIsIdentityIcb = (IcbRows.Num() >= 3 && IcbRows.Num() <= 4 && ConstOff == 0);
							for (int32 r = 0; r < IcbRows.Num() && bIsIdentityIcb; ++r)
								for (int32 c = 0; c < 4 && bIsIdentityIcb; ++c)
									if (!FMath::IsNearlyEqual(IcbRows[r].V[c], (r == c) ? 1.0f : 0.0f, 1e-5f)) bIsIdentityIcb = false;

							if (bIsIdentityIcb)
							{
								for (int32 k = 0; k < 4; ++k)
								{
									const int32 LaneC = SwizIdx(P4[k]);
									if (LaneC >= IcbRows.Num()) { Out[k] = MakeConstF(0.0f); continue; }
									const FString IcbKey = FString::Printf(TEXT("icbId(%s,%d)"), *LaneKey(IdxLane), LaneC);
									if (const FSsaLane* Hit = CseCache.Find(IcbKey)) { Out[k] = *Hit; continue; }
									FSsaLane Cond = EmitCmp(ESsaCmpOp::Eq, IdxLane, MakeConstF(static_cast<float>(LaneC)), false, false);
									FSsaLane Sel = EmitSelect(Cond, MakeConstF(1.0f), MakeConstF(0.0f));
									CseCache.Add(IcbKey, Sel);
									Out[k] = Sel;
								}
							}
							else
							{
								// Select dynamically over ICB rows (typically 3-4 rows for triplanar/WorldAligned axes)
								const int32 MaxRows = FMath::Min(IcbRows.Num(), 16);
								for (int32 k = 0; k < 4; ++k)
								{
									const int32 LaneC = SwizIdx(P4[k]);
									const FString IcbKey = FString::Printf(TEXT("icbDyn(%s,%d,%d)"), *LaneKey(IdxLane), ConstOff, LaneC);
									if (const FSsaLane* Hit = CseCache.Find(IcbKey)) { Out[k] = *Hit; continue; }
									FSsaLane Cur = MakeConstF(IcbRows[FMath::Clamp(ConstOff + MaxRows - 1, 0, IcbRows.Num() - 1)].V[LaneC]);
									for (int32 ri = MaxRows - 2; ri >= 0; --ri)
									{
										const int32 TargetRow = FMath::Clamp(ConstOff + ri, 0, IcbRows.Num() - 1);
										FSsaLane Cond = EmitCmp(ESsaCmpOp::Eq, IdxLane, MakeConstF(static_cast<float>(ri)), false, false);
										Cur = EmitSelect(Cond, MakeConstF(IcbRows[TargetRow].V[LaneC]), Cur);
									}
									CseCache.Add(IcbKey, Cur);
									Out[k] = Cur;
								}
							}
						}
					}
					else if (const TArray<FSsaLane>* RegVec = State.Find(Base))
					{
						for (int32 k = 0; k < 4; ++k) Out[k] = (*RegVec)[SwizIdx(P4[k])];
					}
					else
					{
						for (int32 k = 0; k < 4; ++k) Out[k] = MakeConstF(0.0f);
					}
				}
				if (bAbs) for (int32 k = 0; k < 4; ++k) Out[k] = EmitUnary(TEXT("Abs"), Out[k]);
				if (bNeg) for (int32 k = 0; k < 4; ++k) Out[k] = EmitUnary(TEXT("Neg"), Out[k]);
			};

			TMap<FString, FSsaLane> Tc12BcMap;
			FSsaLane TransBaseColor[3];
			bool bHasTransBaseColor = false;
			auto WriteDst = [&](TMap<FString, TArray<FSsaLane>>& State, const FString& DstTok, const FSsaLane Vals[4], bool bSat, const FSsaLane* Pred, bool bPreserveRvtTags = false)
			{
				FString Base, Mask;
				SplitRegSwizzle(DstTok.TrimStartAndEnd(), Base, Mask);
				if (Base.IsEmpty() || Base.Equals(TEXT("null"), ESearchCase::IgnoreCase)) return;
				TArray<FSsaLane>& Dst = State.FindOrAdd(Base);
				if (Dst.Num() != 4)
				{
					Dst.SetNum(4);
					for (int32 k = 0; k < 4; ++k) Dst[k] = MakeConstF(0.0f);
				}
				if (Mask.IsEmpty()) Mask = TEXT("xyzw");
				for (int32 m = 0; m < Mask.Len(); ++m)
				{
					const int32 Ci = SwizIdx(Mask[m]);
					FSsaLane V = Vals[Ci];
					if (bSat) V = EmitUnary(TEXT("Saturate"), V);
					if (Pred && !Pred->bIsBp) V = EmitSelect(*Pred, V, Dst[Ci]);
					Dst[Ci] = V;
					const FString LaneKey = Base + TEXT(".") + FString::Chr(Mask[m]);
					if (!bPreserveRvtTags && (!Pred || Pred->bIsBp))
					{
						Tc12BcMap.Remove(LaneKey);
						RvtUvSampleMap.Remove(Base);
						RvtPageTableMap.Remove(Base);
						RvtUvSampleMap.Remove(LaneKey);
						RvtPageTableMap.Remove(LaneKey);
						RvtNormalXyRawMap.Remove(LaneKey);
						RvtNormalSignZRawMap.Remove(LaneKey);
						RvtUnpackedNormXyMap.Remove(LaneKey);
						RvtNormalSignZScaledMap.Remove(LaneKey);
						RvtNormalDot2Map.Remove(LaneKey);
						RvtNormalSqrtZMap.Remove(LaneKey);
						RvtYCoCgCoRawMap.Remove(LaneKey);
						RvtYCoCgCgRawMap.Remove(LaneKey);
						RvtYCoCgScaleRawMap.Remove(LaneKey);
						RvtYCoCgScaleDenomMap.Remove(LaneKey);
						RvtYCoCgScaleMap.Remove(LaneKey);
						RvtYCoCgShiftedCoMap.Remove(LaneKey);
						RvtYCoCgShiftedCgMap.Remove(LaneKey);
						RvtYCoCgLinearMap.Remove(LaneKey);
					}
					if (Base.StartsWith(TEXT("o")))
						WrittenOutLanes.Add(LaneKey);
				}
			};

			auto MergeStates = [&](const FSsaLane& Cond, TMap<FString, TArray<FSsaLane>>& BaseState, const TMap<FString, TArray<FSsaLane>>& ThenState, const TMap<FString, TArray<FSsaLane>>& ElseState)
			{
				TSet<FString> Keys;
				for (const auto& KV : ThenState) Keys.Add(KV.Key);
				for (const auto& KV : ElseState) Keys.Add(KV.Key);
				for (const FString& K : Keys)
				{
					const TArray<FSsaLane>* TA = ThenState.Find(K);
					const TArray<FSsaLane>* EA = ElseState.Find(K);
					TArray<FSsaLane> Out;
					Out.SetNum(4);
					for (int32 c = 0; c < 4; ++c)
					{
						const FSsaLane TL = (TA && TA->Num() == 4) ? (*TA)[c] : MakeConstF(0.0f);
						const FSsaLane EL = (EA && EA->Num() == 4) ? (*EA)[c] : MakeConstF(0.0f);
						Out[c] = EmitSelect(Cond, TL, EL);
					}
					BaseState.Add(K, MoveTemp(Out));
				}
			};

			TMap<FString, ESceneTextureId> SsaEngineTexKinds;
			if (!bVertexWpoMode)
			{
				const FString InvZTok = ViewCbPrefix + TEXT("[65]");
				for (int32 si = 0; si < Insts.Num(); ++si)
				{
					const FDxbcInstruction& SI = Insts[si];
					if (!SI.OpCode.StartsWith(TEXT("sample_l")) || SI.bIsTex3D || SI.bIsTexCube || SI.Args.Num() < 3) continue;
					FString TBase, TSwiz;
					SplitRegSwizzle(SI.Args[2].TrimStartAndEnd(), TBase, TSwiz);
					if (TBase.IsEmpty() || PsTextureSlots.Contains(TBase) || SsaEngineTexKinds.Contains(TBase)) continue;
					FString DB, DM;
					SplitRegSwizzle(SI.Args[0].TrimStartAndEnd(), DB, DM);
					if (DM.Len() == 3 && si + 1 < Insts.Num())
					{
						const FString& N1 = Insts[si + 1].OpCode;
						FString N1Dst, N1M;
						if (Insts[si + 1].Args.Num() >= 3) SplitRegSwizzle(Insts[si + 1].Args[0], N1Dst, N1M);
						if ((N1 == TEXT("mad") || N1 == TEXT("mul")) && N1Dst.Equals(DB, ESearchCase::IgnoreCase) &&
						    Insts[si + 1].Args.Num() >= 3 && Insts[si + 1].Args[2].Contains(TEXT("2.000000")) &&
						    ((N1 == TEXT("mad") && Insts[si + 1].Args.Num() >= 4 && Insts[si + 1].Args[3].Contains(TEXT("-1.000000"))) ||
						     (si + 2 < Insts.Num() && Insts[si + 2].OpCode == TEXT("add") && Insts[si + 2].Args.Num() >= 3 && Insts[si + 2].Args[2].Contains(TEXT("-1.000000")))))
						{
							SsaEngineTexKinds.Add(TBase, PPI_WorldNormal);
							continue;
						}
					}
					for (int32 sj = si + 1; sj < FMath::Min(si + 10, Insts.Num()); ++sj)
					{
						bool bHasInvZ = false;
						for (const FString& ArgS : Insts[sj].Args)
							if (ArgS.Contains(InvZTok)) { bHasInvZ = true; break; }
						if (bHasInvZ) { SsaEngineTexKinds.Add(TBase, PPI_SceneDepth); break; }
					}
				}
			}

			auto SampleSsaTexture = [&](const FDxbcInstruction& Inst, const FString& DstTok, TMap<FString, TArray<FSsaLane>>& State, const FSsaLane* Pred)
			{
				if (Inst.Args.Num() < 4) return;
				FSsaLane UvL[4];
				ReadOp(State, Inst.Args[1], false, UvL);
				FString TexBase, TexSwiz;
				SplitRegSwizzle(Inst.Args[2].TrimStartAndEnd(), TexBase, TexSwiz);
				const FString TexP4 = PadSwiz4(TexSwiz);

				UTexture2D* ResolvedTex = nullptr;
				FString ResolvedTexName;
				FString ResolvedParamName;
				bool bIsEngineTex = false;
				if (PsTextureSlots.Num() > 0)
				{
					if (const FString* ExactName = PsTextureSlots.Find(TexBase))
					{
						ResolvedTexName = *ExactName;
						if (UTexture2D** Found = TextureByName.Find(*ExactName)) ResolvedTex = *Found;
						else
						{
							const FString San = FUExplorerAssetImporter::SanitizeAssetName(*ExactName);
							for (const auto& P : TextureByName)
							{
								if (P.Key.Equals(*ExactName, ESearchCase::IgnoreCase) ||
								    FUExplorerAssetImporter::SanitizeAssetName(P.Key).Equals(San, ESearchCase::IgnoreCase))
								{ ResolvedTex = P.Value; break; }
							}
						}
						if (const FString* PN = PsTextureParamNames.Find(TexBase); PN && !PN->IsEmpty())
							ResolvedParamName = *PN;
					}
					else bIsEngineTex = true;
				}
				else if (OrderedTextures.Num() > 0)
				{
					const int32 RawIdx = TexBase.StartsWith(TEXT("t")) ? FCString::Atoi(*TexBase.Mid(1)) : 0;
					const auto& TP = OrderedTextures[FMath::Max(0, RawIdx - FirstMaterialTexSlot) % OrderedTextures.Num()];
					ResolvedTexName = TP.Key;
					ResolvedTex = TP.Value;
				}
				else bIsEngineTex = true;

				const bool bNeeds3D = Inst.bIsTex3D || Inst.bIsTexCube;
				FExprPin UvPin = bNeeds3D
					? CombinePins(CombinePins(EnsurePin(UvL[0]), EnsurePin(UvL[1])), EnsurePin(UvL[2]))
					: CombinePins(EnsurePin(UvL[0]), EnsurePin(UvL[1]));
				const int32 D = FMath::Max(1, UvPin.Depth - 1);

				UMaterialExpression* TexExpr = nullptr;
				UMaterialExpressionTextureSample* AsSample = nullptr;
				if (bIsEngineTex)
				{
					if (const ESceneTextureId* EngineId = (!Inst.bIsTex3D && !Inst.bIsTexCube) ? SsaEngineTexKinds.Find(TexBase) : nullptr)
					{
						UMaterialExpressionSceneTexture* St = Spawn<UMaterialExpressionSceneTexture>(D);
						if (St)
						{
							St->SceneTextureId = *EngineId;
							St->bFiltered = (*EngineId != PPI_WorldNormal && *EngineId != PPI_SceneDepth);
							ConnectSmart(UvPin.Expr, UvPin.OutputPin, St, TEXT("Coordinates"));
						}
						if (*EngineId == PPI_WorldNormal)
						{
							// UE5 PPI_WorldNormal returns [-1,1]; DXBC expects [0,1] before `mad * 2 - 1`.
							FSsaLane Half = MakeConstF(0.5f);
							FSsaLane St4[4] = {
								EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), PinToLane(ApplyMask({ St, TEXT(""), 4, D, false }, TEXT("x"), true)), Half), Half),
								EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), PinToLane(ApplyMask({ St, TEXT(""), 4, D, false }, TEXT("y"), true)), Half), Half),
								EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), PinToLane(ApplyMask({ St, TEXT(""), 4, D, false }, TEXT("z"), true)), Half), Half),
								MakeConstF(1.0f)
							};
							FSsaLane Out[4];
							for (int32 k = 0; k < 4; ++k) Out[k] = St4[SwizIdx(TexP4[k])];
							WriteDst(State, DstTok, Out, Inst.bSaturate, Pred);
							return;
						}
						TexExpr = St;
					}
					else if (!Inst.bIsTex3D && !Inst.bIsTexCube && PsLooseTextureRegs.Contains(TexBase))
					{
						if (Material && Material->MaterialDomain == MD_PostProcess)
						{
							UMaterialExpressionSceneTexture* St = Spawn<UMaterialExpressionSceneTexture>(D);
							St->SceneTextureId = PPI_PostProcessInput0;
							St->bFiltered = true;
							ConnectSmart(UvPin.Expr, UvPin.OutputPin, St, TEXT("Coordinates"));
							TexExpr = St;
						}
						else
						{
							UMaterialExpressionSceneColor* Sc = Spawn<UMaterialExpressionSceneColor>(D);
							Sc->InputMode = EMaterialSceneAttributeInputMode::Coordinates;
							ConnectSmart(UvPin.Expr, UvPin.OutputPin, Sc, TEXT(""));
							TexExpr = Sc;
						}
					}
					else if (Inst.bIsTex3D || Inst.bIsTexCube)
					{
						// Neutral engine volume/cube sample (e.g. TranslucencyLightingVolume / volumetric fog = 0 inscatter, 1 transmittance)
						FSsaLane Id4[4] = { MakeConstF(0.0f), MakeConstF(0.0f), MakeConstF(0.0f), MakeConstF(1.0f) };
						FSsaLane Out[4];
						for (int32 k = 0; k < 4; ++k) Out[k] = Id4[SwizIdx(TexP4[k])];
						WriteDst(State, DstTok, Out, Inst.bSaturate, Pred);
						return;
					}
					else
					{
						FSsaLane Bp4[4] = { MakeBpLane(), MakeBpLane(), MakeBpLane(), MakeBpLane() };
						WriteDst(State, DstTok, Bp4, false, Pred);
						return;
					}
				}
				else if (Inst.bIsTexCube)
				{
					TexExpr = !ResolvedParamName.IsEmpty()
						? SpawnByClassPath(TEXT("/Script/Engine.MaterialExpressionTextureSampleParameterCube"), D)
						: static_cast<UMaterialExpression*>(Spawn<UMaterialExpressionTextureSample>(D));
					if (TexExpr)
					{
#if !defined(UEXPLORER_HEADLESS)
						if (!ResolvedParamName.IsEmpty())
							if (FProperty* PP = TexExpr->GetClass()->FindPropertyByName(TEXT("ParameterName")))
								*PP->ContainerPtrToValuePtr<FName>(TexExpr) = FName(*ResolvedParamName);
						UTexture* AnyCube = ResolvedTex;
						if (UTexture** FoundAny = AnyTextureByName.Find(ResolvedTexName)) AnyCube = *FoundAny;
						if (AnyCube)
							if (FObjectPropertyBase* TP = FindFProperty<FObjectPropertyBase>(TexExpr->GetClass(), TEXT("Texture")))
								TP->SetObjectPropertyValue_InContainer(TexExpr, AnyCube);
						if (UMaterialExpressionTextureBase* TB = Cast<UMaterialExpressionTextureBase>(TexExpr)) TB->AutoSetSampleType();
#else
						if (UMaterialExpressionTextureSample* TS = Cast<UMaterialExpressionTextureSample>(TexExpr))
						{ TS->bIsCube = true; TS->FallbackTexName = ResolvedTexName; if (ResolvedTex) { TS->Texture = ResolvedTex; TS->AutoSetSampleType(); } }
#endif
						ConnectSmart(UvPin.Expr, UvPin.OutputPin, TexExpr, TEXT("UVs"));
					}
				}
				else if (Inst.bIsTex3D)
				{
					TexExpr = !ResolvedParamName.IsEmpty()
						? SpawnByClassPath(TEXT("/Script/Engine.MaterialExpressionTextureSampleParameterVolume"), D)
						: static_cast<UMaterialExpression*>(Spawn<UMaterialExpressionTextureSample>(D));
					if (TexExpr)
					{
						if (UMaterialExpressionTextureSample* TS = Cast<UMaterialExpressionTextureSample>(TexExpr))
						{
#if !defined(UEXPLORER_HEADLESS)
							if (UMaterialExpressionTextureSampleParameterVolume* VP = Cast<UMaterialExpressionTextureSampleParameterVolume>(TexExpr))
								if (!ResolvedParamName.IsEmpty()) VP->ParameterName = FName(*ResolvedParamName);
							UTexture* AnyVol = ResolvedTex;
							if (UTexture** FoundAny = AnyTextureByName.Find(ResolvedTexName)) AnyVol = *FoundAny;
							if (AnyVol) { TS->Texture = AnyVol; TS->AutoSetSampleType(); }
							if (const FString* Src = PsSamplerSources.Find(TexBase))
							{
								if (*Src == TEXT("SSM_Clamp_WorldGroupSettings")) TS->SamplerSource = SSM_Clamp_WorldGroupSettings;
								else if (*Src == TEXT("SSM_Wrap_WorldGroupSettings")) TS->SamplerSource = SSM_Wrap_WorldGroupSettings;
							}
#else
							TS->bIsVolume = true;
							TS->FallbackTexName = ResolvedTexName;
							if (ResolvedTex) { TS->Texture = ResolvedTex; TS->AutoSetSampleType(); }
#endif
						}
						ConnectSmart(UvPin.Expr, UvPin.OutputPin, TexExpr, TEXT("UVs"));
					}
				}
				else
				{
					if (!ResolvedParamName.IsEmpty())
					{
						UMaterialExpressionTextureSampleParameter2D* PN = Spawn<UMaterialExpressionTextureSampleParameter2D>(D);
						if (PN) PN->ParameterName = FName(*ResolvedParamName);
						AsSample = PN;
					}
					else AsSample = Spawn<UMaterialExpressionTextureSample>(D);
					TexExpr = AsSample;
					if (AsSample)
					{
#if !defined(UEXPLORER_HEADLESS)
						if (const FString* Src = PsSamplerSources.Find(TexBase))
						{
							if (*Src == TEXT("SSM_Clamp_WorldGroupSettings")) AsSample->SamplerSource = SSM_Clamp_WorldGroupSettings;
							else if (*Src == TEXT("SSM_Wrap_WorldGroupSettings")) AsSample->SamplerSource = SSM_Wrap_WorldGroupSettings;
						}
						if (AsSample->SamplerSource == SSM_FromTextureAsset && ResolvedTex && PsTextureSlots.Num() > 12)
						{
							if (ResolvedTex->AddressX == TA_Wrap && ResolvedTex->AddressY == TA_Wrap) AsSample->SamplerSource = SSM_Wrap_WorldGroupSettings;
							else if (ResolvedTex->AddressX == TA_Clamp && ResolvedTex->AddressY == TA_Clamp) AsSample->SamplerSource = SSM_Clamp_WorldGroupSettings;
						}
#else
						AsSample->FallbackTexName = ResolvedTexName;
#endif
						if (ResolvedTex) { AsSample->Texture = ResolvedTex; AsSample->AutoSetSampleType(); }
#if !defined(UEXPLORER_HEADLESS)
						else
						{
							UTexture* Any2D = nullptr;
							if (!ResolvedTexName.IsEmpty())
							{
								if (UTexture** FoundAny = AnyTextureByName.Find(ResolvedTexName)) Any2D = *FoundAny;
								else
								{
									const FString San = FUExplorerAssetImporter::SanitizeAssetName(ResolvedTexName);
									for (const auto& P : AnyTextureByName)
									{
										if (P.Key.Equals(ResolvedTexName, ESearchCase::IgnoreCase) ||
										    FUExplorerAssetImporter::SanitizeAssetName(P.Key).Equals(San, ESearchCase::IgnoreCase))
										{ Any2D = P.Value; break; }
									}
								}
							}
							if (Any2D)
							{
								AsSample->Texture = Any2D;
								AsSample->AutoSetSampleType();
							}
							else
							{
								const bool bIsRt = ResolvedTexName.Contains(TEXT("RenderTarget"), ESearchCase::IgnoreCase) || ResolvedTexName.StartsWith(TEXT("RT_"), ESearchCase::IgnoreCase);
								const bool bIsNrm = ResolvedTexName.EndsWith(TEXT("_N"), ESearchCase::IgnoreCase) || ResolvedTexName.EndsWith(TEXT("_Normal"), ESearchCase::IgnoreCase);
								const TCHAR* FallbackPath = bIsRt ? TEXT("/Engine/EngineResources/Black.Black") : (bIsNrm ? TEXT("/Engine/EngineMaterials/DefaultNormal.DefaultNormal") : TEXT("/Engine/EngineResources/DefaultTexture.DefaultTexture"));
								if (UTexture2D* FallbackTex = LoadObject<UTexture2D>(nullptr, FallbackPath))
								{ AsSample->Texture = FallbackTex; AsSample->AutoSetSampleType(); }
							}
						}
#endif
						ConnectSmart(UvPin.Expr, UvPin.OutputPin, AsSample, TEXT("UVs"));
					}
				}

				static const TCHAR* ChPins[4] = { TEXT("R"), TEXT("G"), TEXT("B"), TEXT("A") };
				FSsaLane Raw[4];
				for (int32 c = 0; c < 4; ++c)
				{
					FExprPin ChPin = { TexExpr, ChPins[c], 1, D, false };
					if (AsSample && c < 3) ChPin = WrapNormalMapToRaw01(AsSample, ChPin, D);
					Raw[c] = PinToLane(ChPin);
				}
				FSsaLane Out[4];
				for (int32 k = 0; k < 4; ++k) Out[k] = Raw[SwizIdx(TexP4[k])];
				WriteDst(State, DstTok, Out, Inst.bSaturate, Pred);
			};

			// Clear RVT reader state so repeated/fallback runs never leak stale handles
			RvtSamples.Empty();
			RvtTexIdxToSampleIdx.Empty();
			RvtPageTableMap.Empty();
			RvtUvSampleMap.Empty();
			RvtYCoCgCoRawMap.Empty();
			RvtYCoCgCgRawMap.Empty();
			RvtYCoCgScaleRawMap.Empty();
			RvtYCoCgScaleDenomMap.Empty();
			RvtYCoCgScaleMap.Empty();
			RvtYCoCgLinearMap.Empty();
			RvtYCoCgShiftedCoMap.Empty();
			RvtYCoCgShiftedCgMap.Empty();
			RvtNormalXyRawMap.Empty();
			RvtUnpackedNormXyMap.Empty();
			RvtNormalSignZRawMap.Empty();
			RvtNormalSignZScaledMap.Empty();
			RvtNormalDot2Map.Empty();
			RvtNormalSqrtZMap.Empty();

			auto TrySsaRvtBridge = [&](const FDxbcInstruction& Inst, TMap<FString, TArray<FSsaLane>>& CurState, const FSsaLane* Pred, bool bIsSample) -> bool
			{
				if (RvtUniformDescs.Num() == 0 && RvtSamples.Num() == 0) return false;
				if (Inst.Args.Num() < 2) return false;
				// Sync referenced source operand registers from SSA state into RegValues so proven RVT helpers see live pins.
				for (int32 a = 1; a < Inst.Args.Num(); ++a)
				{
					FString Raw = Inst.Args[a].TrimStartAndEnd();
					if (Raw.StartsWith(TEXT("-"))) Raw.RightChopInline(1);
					if (Raw.StartsWith(TEXT("|")) && Raw.EndsWith(TEXT("|"))) Raw = Raw.Mid(1, Raw.Len() - 2);
					if (Raw.StartsWith(TEXT("l(")) || Raw.StartsWith(TEXT("cb")) || Raw.StartsWith(TEXT("t")) || Raw.StartsWith(TEXT("s"))) continue;
					FString B, Sw;
					SplitRegSwizzle(Raw, B, Sw);
					if (const TArray<FSsaLane>* RegVec = CurState.Find(B); RegVec && RegVec->Num() == 4)
					{
						bool bAllBp = true;
						for (int32 c = 0; c < 4; ++c) bAllBp = bAllBp && (*RegVec)[c].bIsBp;
						if (bAllBp)
						{
							FExprPin Bp; Bp.bIsBoilerplate = true;
							RegValues.Add(B, Bp);
						}
						else
						{
							FExprPin P = CombinePins(CombinePins(EnsurePin((*RegVec)[0]), EnsurePin((*RegVec)[1])), CombinePins(EnsurePin((*RegVec)[2]), EnsurePin((*RegVec)[3])));
							RegValues.Add(B, P);
						}
					}
				}
				const bool bOk = bIsSample ? TryHandleRvtPhysicalSample(Inst) : TryHandleRvtInstruction(Inst);
				if (!bOk) return false;
				FString DstBase, DstMask;
				SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
				if (DstMask.IsEmpty()) DstMask = TEXT("xyzw");
				FExprPin OutPin;
				if (FExprPin* Found = RegValues.Find(DstBase)) OutPin = *Found;
				FSsaLane Vals[4];
				for (int32 c = 0; c < 4; ++c)
				{
					if (OutPin.bIsBoilerplate) Vals[c] = MakeBpLane();
					else if (!OutPin.IsValid()) Vals[c] = MakeConstF(0.0f);
					else
					{
						const int32 Ch = FMath::Min(c, FMath::Max(0, OutPin.NumChannels - 1));
						const TCHAR* Cn = (Ch == 0) ? TEXT("x") : (Ch == 1 ? TEXT("y") : (Ch == 2 ? TEXT("z") : TEXT("w")));
						Vals[c] = PinToLane(OutPin.NumChannels > 1 ? ApplyMask(OutPin, Cn, true) : OutPin);
					}
				}
				WriteDst(CurState, Inst.Args[0], Vals, Inst.bSaturate, Pred, /*bPreserveRvtTags=*/true);
				return true;
			};

			TArray<FSsaLane> DiscardConds;
			bool bDecalDidZyxSwap = false;
			struct FSsaLimbs3 { FSsaLane L[3]; };
			TArray<FSsaLimbs3> SsaLimbsPool;
			auto SsaToLimbs3 = [&](const FSsaLane& Lane) -> int32
			{
				if (Lane.LimbId >= 0 && Lane.LimbId < SsaLimbsPool.Num()) return Lane.LimbId;
				FSsaLimbs3 Out;
				if (Lane.bIsConst)
				{
					Out.L[0] = MakeConstF(static_cast<float>(Lane.ConstU & 0x7FFu));
					Out.L[1] = MakeConstF(static_cast<float>((Lane.ConstU >> 11) & 0x7FFu));
					Out.L[2] = MakeConstF(static_cast<float>((Lane.ConstU >> 22) & 0x3FFu));
				}
				else
				{
					FSsaLane Mag = EmitUnary(TEXT("Floor"), EmitUnary(TEXT("Abs"), Lane));
					FSsaLane Zero = MakeConstF(0.0f), One = MakeConstF(1.0f);
					FSsaLane IsNeg = ReadBoolAnd(EmitCmp(ESsaCmpOp::Lt, Lane, Zero, false, false), EmitCmp(ESsaCmpOp::Ge, Mag, One, false, false));
					FSsaLane U = EmitSelect(IsNeg, EmitBin(TEXT("Add"), Mag, MakeConstF(-1.0f)), Mag);
					FSsaLane Q1 = EmitUnary(TEXT("Floor"), EmitBin(TEXT("Mul"), U, MakeConstF(1.0f / 2048.0f)));
					FSsaLane M0 = EmitBin(TEXT("Add"), U, EmitUnary(TEXT("Neg"), EmitBin(TEXT("Mul"), Q1, MakeConstF(2048.0f))));
					FSsaLane Q2 = EmitUnary(TEXT("Floor"), EmitBin(TEXT("Mul"), Q1, MakeConstF(1.0f / 2048.0f)));
					FSsaLane M1 = EmitBin(TEXT("Add"), Q1, EmitUnary(TEXT("Neg"), EmitBin(TEXT("Mul"), Q2, MakeConstF(2048.0f))));
					FSsaLane Q3 = EmitUnary(TEXT("Floor"), EmitBin(TEXT("Mul"), Q2, MakeConstF(1.0f / 1024.0f)));
					FSsaLane M2 = EmitBin(TEXT("Add"), Q2, EmitUnary(TEXT("Neg"), EmitBin(TEXT("Mul"), Q3, MakeConstF(1024.0f))));
					auto Flip = [&](const FSsaLane& M, float MaxM) { return EmitSelect(IsNeg, EmitBin(TEXT("Add"), MakeConstF(MaxM), EmitUnary(TEXT("Neg"), M)), M); };
					Out.L[0] = Flip(M0, 2047.0f);
					Out.L[1] = Flip(M1, 2047.0f);
					Out.L[2] = Flip(M2, 1023.0f);
				}
				return SsaLimbsPool.Add(Out);
			};
			auto SsaLcgLimbs3 = [&](int32 Id) -> int32
			{
				const FSsaLimbs3 A = SsaLimbsPool[Id];
				FSsaLimbs3 Out;
				FSsaLane C0 = EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), A.L[0], MakeConstF(1549.0f)), MakeConstF(863.0f));
				FSsaLane K0 = EmitUnary(TEXT("Floor"), EmitBin(TEXT("Mul"), C0, MakeConstF(1.0f / 2048.0f)));
				Out.L[0] = EmitBin(TEXT("Add"), C0, EmitUnary(TEXT("Neg"), EmitBin(TEXT("Mul"), K0, MakeConstF(2048.0f))));
				FSsaLane C1 = EmitBin(TEXT("Add"), EmitBin(TEXT("Add"), EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), A.L[0], MakeConstF(812.0f)), EmitBin(TEXT("Mul"), A.L[1], MakeConstF(1549.0f))), MakeConstF(1502.0f)), K0);
				FSsaLane K1 = EmitUnary(TEXT("Floor"), EmitBin(TEXT("Mul"), C1, MakeConstF(1.0f / 2048.0f)));
				Out.L[1] = EmitBin(TEXT("Add"), C1, EmitUnary(TEXT("Neg"), EmitBin(TEXT("Mul"), K1, MakeConstF(2048.0f))));
				FSsaLane C2 = EmitBin(TEXT("Add"), EmitBin(TEXT("Add"), EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), A.L[1], MakeConstF(812.0f)), EmitBin(TEXT("Mul"), A.L[2], MakeConstF(1549.0f))), MakeConstF(241.0f)), K1);
				FSsaLane K2 = EmitUnary(TEXT("Floor"), EmitBin(TEXT("Mul"), C2, MakeConstF(1.0f / 1024.0f)));
				Out.L[2] = EmitBin(TEXT("Add"), C2, EmitUnary(TEXT("Neg"), EmitBin(TEXT("Mul"), K2, MakeConstF(1024.0f))));
				return SsaLimbsPool.Add(Out);
			};
			auto SsaMulAddLimbs3 = [&](int32 IdA, int32 IdB, int32 IdC) -> int32
			{
				const FSsaLimbs3 A = SsaLimbsPool[IdA], B = SsaLimbsPool[IdB], Acc = SsaLimbsPool[IdC];
				FSsaLimbs3 Out;
				FSsaLane C0 = EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), A.L[0], B.L[0]), Acc.L[0]);
				FSsaLane K0 = EmitUnary(TEXT("Floor"), EmitBin(TEXT("Mul"), C0, MakeConstF(1.0f / 2048.0f)));
				Out.L[0] = EmitBin(TEXT("Add"), C0, EmitUnary(TEXT("Neg"), EmitBin(TEXT("Mul"), K0, MakeConstF(2048.0f))));
				FSsaLane C1 = EmitBin(TEXT("Add"), EmitBin(TEXT("Add"), EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), A.L[0], B.L[1]), EmitBin(TEXT("Mul"), A.L[1], B.L[0])), Acc.L[1]), K0);
				FSsaLane K1 = EmitUnary(TEXT("Floor"), EmitBin(TEXT("Mul"), C1, MakeConstF(1.0f / 2048.0f)));
				Out.L[1] = EmitBin(TEXT("Add"), C1, EmitUnary(TEXT("Neg"), EmitBin(TEXT("Mul"), K1, MakeConstF(2048.0f))));
				FSsaLane C2 = EmitBin(TEXT("Add"), EmitBin(TEXT("Add"), EmitBin(TEXT("Add"), EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), A.L[0], B.L[2]), EmitBin(TEXT("Mul"), A.L[1], B.L[1])), EmitBin(TEXT("Mul"), A.L[2], B.L[0])), Acc.L[2]), K1);
				FSsaLane K2 = EmitUnary(TEXT("Floor"), EmitBin(TEXT("Mul"), C2, MakeConstF(1.0f / 1024.0f)));
				Out.L[2] = EmitBin(TEXT("Add"), C2, EmitUnary(TEXT("Neg"), EmitBin(TEXT("Mul"), K2, MakeConstF(1024.0f))));
				return SsaLimbsPool.Add(Out);
			};
			auto SsaFromHigh16 = [&](int32 Id) -> FSsaLane
			{
				const FSsaLimbs3 V = SsaLimbsPool[Id];
				FSsaLane Hi = EmitBin(TEXT("Add"), EmitUnary(TEXT("Floor"), EmitBin(TEXT("Mul"), V.L[1], MakeConstF(1.0f / 32.0f))), EmitBin(TEXT("Mul"), V.L[2], MakeConstF(64.0f)));
				Hi.bIsUint = true;
				return Hi;
			};
			TMap<FString, TArray<FSsaLane>> State;
			TMap<FString, int32> SsaPrimRowOffsets;
			int32 SsaPrimStride = 36;
			FSsaLane VsCapturedFinalTwp[3];
			bool bVsCapturedFinalTwp = false;
			FSsaLane VsClipRowLane[3];
			bool bVsClipRowValid[3] = { false, false, false };

			// Forward-declare block runner via lambda self-ref
			auto RunBlock = [&](auto& Self, int32 StartIdx, int32 EndIdx, TMap<FString, TArray<FSsaLane>>& CurState, const FSsaLane* Pred) -> void
			{
				for (int32 i = StartIdx; i < EndIdx; ++i)
				{
					const FDxbcInstruction& Inst = Insts[i];
					const FString& Op = Inst.OpCode;
					if (Op == TEXT("ret") || Op == TEXT("nop")) continue;

					// VS WPO: track full 4-component clip-space projection (ViewCb[0..3] or pre-4.18 cb0[k..k+3])
					// Handles mul+mad+mad+add, mul+mul+add, mad on Row3, interleaved mov, and skips partial .xyw/.w screen-pos projections.
					if (bVertexWpoMode && (Op == TEXT("mul") || Op == TEXT("mad") || Op == TEXT("add")) && Inst.Args.Num() >= 3)
					{
						FString DstB, DstM;
						SplitRegSwizzle(Inst.Args[0], DstB, DstM);
						if (DstM.IsEmpty() || DstM.Equals(TEXT("xyzw"), ESearchCase::IgnoreCase))
						{
							const FString ClipCb = (VsPre418ClipSlot >= 0) ? FString(TEXT("cb0")) : ViewCbPrefix;
							const int32 K0 = (VsPre418ClipSlot >= 0) ? VsPre418ClipSlot : 0;
							auto MatchClipRow = [&](const FString& Row, FString& OutPosArg) -> bool
							{
								FString A1B, A1S, A2B, A2S;
								SplitRegSwizzle(Inst.Args[1], A1B, A1S);
								SplitRegSwizzle(Inst.Args[2], A2B, A2S);
								if (A2B.Equals(Row, ESearchCase::IgnoreCase)) { OutPosArg = Inst.Args[1]; return true; }
								if (A1B.Equals(Row, ESearchCase::IgnoreCase)) { OutPosArg = Inst.Args[2]; return true; }
								return false;
							};
							auto ReadLaneArg = [&](const FString& Arg) -> FSsaLane
							{
								FSsaLane Tmp[4];
								ReadOp(CurState, Arg, false, Tmp);
								return Tmp[0];
							};
							if (Op == TEXT("mul") || Op == TEXT("mad"))
							{
								for (int32 r = 0; r < 3; ++r)
								{
									FString PosArg;
									if (MatchClipRow(FString::Printf(TEXT("%s[%d]"), *ClipCb, K0 + r), PosArg))
									{
										VsClipRowLane[r] = ReadLaneArg(PosArg);
										bVsClipRowValid[r] = true;
									}
								}
							}
							if ((Op == TEXT("add") || Op == TEXT("mad")) && bVsClipRowValid[0] && bVsClipRowValid[1] && bVsClipRowValid[2])
							{
								FString DummyArg;
								if (MatchClipRow(FString::Printf(TEXT("%s[%d]"), *ClipCb, K0 + 3), DummyArg))
								{
									VsCapturedFinalTwp[0] = VsClipRowLane[0];
									VsCapturedFinalTwp[1] = VsClipRowLane[1];
									VsCapturedFinalTwp[2] = VsClipRowLane[2];
									bVsCapturedFinalTwp = true;
								}
							}
						}
					}

					// VS WPO: UE 5.1+ compressed GPUScene quaternion/scale decode block (0xf8800000)
					if (bVertexWpoMode && bVsHasCompressedInstScene && Op == TEXT("if_nz") && i + 4 < EndIdx)
					{
						int32 Depth = 1, ElseIdx = -1, j = i + 1;
						bool bHasF88 = false;
						while (j < EndIdx)
						{
							const FString& O2 = Insts[j].OpCode;
							if (O2 == TEXT("if_nz") || O2 == TEXT("if_z")) ++Depth;
							else if (O2 == TEXT("else") && Depth == 1) ElseIdx = j;
							else if (O2 == TEXT("endif")) { if (--Depth == 0) break; }
							else { for (const FString& ArgS : Insts[j].Args) if (ArgS.Contains(TEXT("0xf8800000"))) { bHasF88 = true; break; } }
							++j;
						}
						if (bHasF88 && ElseIdx > i)
						{
							EnsureVsScale();
							for (int32 c = 0; c < 3; ++c)
								if (!VsInvScale[c].Pin.IsValid() && !VsInvScale[c].bIsConst)
									VsInvScale[c] = EmitUnary(TEXT("Rcp"), VsScale[c]);
							auto WritePackedDst = [&](const FString& DstTok, const FSsaLane* Src, int32 NumSrc)
							{
								FString DB, DM;
								SplitRegSwizzle(DstTok.TrimStartAndEnd(), DB, DM);
								if (DM.IsEmpty()) DM = TEXT("xyzw");
								FSsaLane Z = MakeConstF(0.0f);
								FSsaLane Out4[4] = { Z, Z, Z, Z };
								for (int32 m = 0; m < DM.Len() && m < NumSrc; ++m)
									Out4[SwizIdx(DM[m])] = Src[m];
								WriteDst(CurState, DstTok, Out4, false, Pred);
							};
							FSsaLane Z = MakeConstF(0.0f);
							FSsaLane Z4[4] = { Z, Z, Z, Z };
							// Zero every register cleared in the else epilogue first (covers Tile and prev-transform temps).
							for (int32 ek = ElseIdx + 1; ek < j; ++ek)
							{
								if (Insts[ek].OpCode == TEXT("mov") && Insts[ek].Args.Num() >= 2 && Insts[ek].Args[1].Contains(TEXT("l(0")))
									WriteDst(CurState, Insts[ek].Args[0], Z4, false, Pred);
							}
							// Identify actual destinations from the top-level decode sequence (order & masks vary across UE 5.0..5.8).
							FString L2wDst[3], ObjPosDst, InvScaleDst, SignDst;
							int32 RcpIdx = -1;
							FString ScaleRegB;
							int32 ScanDepth = 1;
							for (int32 sk = i + 1; sk < ElseIdx; ++sk)
							{
								const FString& SO = Insts[sk].OpCode;
								if (SO == TEXT("if_nz") || SO == TEXT("if_z")) { ++ScanDepth; continue; }
								if (SO == TEXT("endif")) { --ScanDepth; continue; }
								if (ScanDepth != 1) continue;
								if (SO.StartsWith(TEXT("ld_structured")) && Insts[sk].Args.Num() >= 4 && !VsInstSceneReg.IsEmpty() && ObjPosDst.IsEmpty())
								{
									FString RB, RS;
									SplitRegSwizzle(Insts[sk].Args[3], RB, RS);
									if (RB.Equals(VsInstSceneReg, ESearchCase::IgnoreCase) && Insts[sk].Args[2].TrimStartAndEnd().Equals(TEXT("l(0)")))
									{
										FString DB, DM;
										SplitRegSwizzle(Insts[sk].Args[0].TrimStartAndEnd(), DB, DM);
										if (DM.Len() == 3) ObjPosDst = Insts[sk].Args[0];
									}
								}
								else if (SO == TEXT("rcp") && Insts[sk].Args.Num() >= 2 && InvScaleDst.IsEmpty())
								{
									InvScaleDst = Insts[sk].Args[0];
									RcpIdx = sk;
									FString RawS = Insts[sk].Args[1].TrimStartAndEnd();
									if (RawS.StartsWith(TEXT("|")) && RawS.EndsWith(TEXT("|")) && RawS.Len() > 2)
										RawS = RawS.Mid(1, RawS.Len() - 2);
									FString SS;
									SplitRegSwizzle(RawS, ScaleRegB, SS);
								}
								else if (SO == TEXT("movc") && Insts[sk].Args.Num() >= 4 && SignDst.IsEmpty() &&
								         Insts[sk].Args[2].Contains(TEXT("-1.0")) && Insts[sk].Args[3].Contains(TEXT("1.0")))
								{
									SignDst = Insts[sk].Args[0];
								}
							}
							if (RcpIdx > i && !ScaleRegB.IsEmpty())
							{
								ScanDepth = 1;
								for (int32 sk = i + 1; sk < RcpIdx; ++sk)
								{
									const FString& SO = Insts[sk].OpCode;
									if (SO == TEXT("if_nz") || SO == TEXT("if_z")) { ++ScanDepth; continue; }
									if (SO == TEXT("endif")) { --ScanDepth; continue; }
									if (ScanDepth != 1 || SO != TEXT("mul") || Insts[sk].Args.Num() < 3) continue;
									const FString A1 = Insts[sk].Args[1].TrimStartAndEnd();
									const FString A2 = Insts[sk].Args[2].TrimStartAndEnd();
									auto MatchAxis = [&](TCHAR Ch) -> bool
									{
										const FString Pat = ScaleRegB + TEXT(".") + FString::Chr(Ch) + FString::Chr(Ch) + FString::Chr(Ch) + FString::Chr(Ch);
										return A1.Equals(Pat, ESearchCase::IgnoreCase) || A2.Equals(Pat, ESearchCase::IgnoreCase);
									};
									if (MatchAxis(TEXT('x'))) L2wDst[0] = Insts[sk].Args[0];
									else if (MatchAxis(TEXT('y'))) L2wDst[1] = Insts[sk].Args[0];
									else if (MatchAxis(TEXT('z'))) L2wDst[2] = Insts[sk].Args[0];
								}
							}
							if (!L2wDst[0].IsEmpty() && !ObjPosDst.IsEmpty() && !InvScaleDst.IsEmpty())
							{
								WritePackedDst(L2wDst[0], VsL2W[0], 3);
								WritePackedDst(L2wDst[1], VsL2W[1], 3);
								WritePackedDst(L2wDst[2], VsL2W[2], 3);
								WritePackedDst(ObjPosDst, VsObjPos, 3);
								FString OB, OM;
								SplitRegSwizzle(ObjPosDst.TrimStartAndEnd(), OB, OM);
								if (OM.IsEmpty() || !OM.Contains(TEXT("w")))
								{
									// If the shader also sets rObj.w = 1.0 before else (UE 5.7+ dp4), mirror it.
									for (int32 sk = ElseIdx - 1; sk > i; --sk)
									{
										if (Insts[sk].OpCode == TEXT("mov") && Insts[sk].Args.Num() >= 2 &&
										    Insts[sk].Args[0].Equals(OB + TEXT(".w"), ESearchCase::IgnoreCase) &&
										    Insts[sk].Args[1].Contains(TEXT("1.0")))
										{
											FSsaLane One4[4] = { MakeConstF(1.0f), MakeConstF(1.0f), MakeConstF(1.0f), MakeConstF(1.0f) };
											WriteDst(CurState, OB + TEXT(".w"), One4, false, Pred);
											break;
										}
									}
								}
								WritePackedDst(InvScaleDst, VsInvScale, 3);
								if (!SignDst.IsEmpty())
								{
									FSsaLane One[1] = { MakeConstF(1.0f) };
									WritePackedDst(SignDst, One, 1);
								}
							}
							i = j;
							continue;
						}
					}

					// Recognize SVPositionToTranslatedWorld matrix sequence for ANY ViewCB base slot K (cb0[40..43], cb0[44..47], etc.)
					// -> CameraRelative WorldPosition (or Absolute WorldPosition when immediately followed by -PreViewTranslation)!
					if (Op == TEXT("mul") && Inst.Args.Num() == 3 && !SvPosReg.IsEmpty() && i + 3 < EndIdx)
					{
						FString B1, S1, B2, S2;
						SplitRegSwizzle(Inst.Args[1], B1, S1);
						SplitRegSwizzle(Inst.Args[2], B2, S2);
						int32 LBr = INDEX_NONE, RBr = INDEX_NONE;
						if (B1.Equals(SvPosReg, ESearchCase::IgnoreCase) && S1.StartsWith(TEXT("y")) &&
						    B2.StartsWith(ViewCbPrefix + TEXT("["), ESearchCase::IgnoreCase) &&
						    B2.FindChar(TEXT('['), LBr) && B2.FindChar(TEXT(']'), RBr) && RBr > LBr &&
						    Insts[i + 1].OpCode == TEXT("mad") && Insts[i + 2].OpCode == TEXT("mad") && Insts[i + 3].OpCode == TEXT("add"))
						{
							const int32 SlotPlus1 = FCString::Atoi(*B2.Mid(LBr + 1, RBr - LBr - 1));
							const FString Row0 = FString::Printf(TEXT("%s[%d]"), *ViewCbPrefix, SlotPlus1 - 1);
							const FString Row2 = FString::Printf(TEXT("%s[%d]"), *ViewCbPrefix, SlotPlus1 + 1);
							const FString Row3 = FString::Printf(TEXT("%s[%d]"), *ViewCbPrefix, SlotPlus1 + 2);
							if (Insts[i + 1].Args.Num() >= 4 && Insts[i + 1].Args[2].StartsWith(Row0, ESearchCase::IgnoreCase) &&
							    Insts[i + 2].Args.Num() >= 4 && Insts[i + 2].Args[2].StartsWith(Row2, ESearchCase::IgnoreCase) &&
							    Insts[i + 3].Args.Num() >= 3 && Insts[i + 3].Args[2].StartsWith(Row3, ESearchCase::IgnoreCase))
							{
								FString DstB, DstM;
								SplitRegSwizzle(Inst.Args[0], DstB, DstM);
								FString TargetB = DstB;
								FString TargetM = TEXT("xyzw");
								int32 Advance = 3;
								if (i + 4 < EndIdx && Insts[i + 4].OpCode == TEXT("div") && Insts[i + 4].Args.Num() >= 3)
								{
									FString DivS1B, DivS1S, DivS2B, DivS2S;
									SplitRegSwizzle(Insts[i + 4].Args[1], DivS1B, DivS1S);
									SplitRegSwizzle(Insts[i + 4].Args[2], DivS2B, DivS2S);
									if (DivS1B.Equals(DstB, ESearchCase::IgnoreCase) && DivS2B.Equals(DstB, ESearchCase::IgnoreCase))
									{
										Advance = 4;
										FString DivDstB, DivDstM;
										SplitRegSwizzle(Insts[i + 4].Args[0], DivDstB, DivDstM);
										if (!DivDstB.IsEmpty())
										{
											TargetB = DivDstB;
											TargetM = DivDstM.IsEmpty() ? FString(TEXT("xyz")) : DivDstM;
										}
									}
								}
								bool bSubPreView = false;
								if (i + Advance + 1 < EndIdx && Insts[i + Advance + 1].OpCode == TEXT("add") &&
								    Insts[i + Advance + 1].Args.Num() == 3)
								{
									FString SubDstB, SubDstM;
									SplitRegSwizzle(Insts[i + Advance + 1].Args[0], SubDstB, SubDstM);
									const bool bIsSameDst = SubDstB.Equals(TargetB, ESearchCase::IgnoreCase) || SubDstB.Equals(DstB, ESearchCase::IgnoreCase);
									if (bIsSameDst && (Insts[i + Advance + 1].Args[2].Contains(ViewCbPrefix + TEXT("[70]")) ||
									    Insts[i + Advance + 1].Args[2].Contains(ViewCbPrefix + TEXT("[62]"))))
									{
										bSubPreView = true;
										++Advance;
										TargetB = SubDstB;
									}
								}
								UMaterialExpressionWorldPosition* WpNode = Spawn<UMaterialExpressionWorldPosition>(8);
								if (WpNode) WpNode->WorldPositionShaderOffset = bSubPreView ? WPT_Default : WPT_CameraRelative;
								FExprPin WpPin = { WpNode, TEXT(""), 3, 7, false };
								FSsaLane Wp4[4] = {
									PinToLane(ApplyMask(WpPin, TEXT("x"), true)),
									PinToLane(ApplyMask(WpPin, TEXT("y"), true)),
									PinToLane(ApplyMask(WpPin, TEXT("z"), true)),
									MakeConstF(1.0f)
								};
								WriteDst(CurState, DstB + TEXT(".xyzw"), Wp4, false, Pred);
								if (!TargetB.Equals(DstB, ESearchCase::IgnoreCase))
									WriteDst(CurState, TargetB + TEXT(".") + TargetM, Wp4, false, Pred);
								i += Advance;
								continue;
							}
						}
					}

					if (Op == TEXT("discard_nz") || Op == TEXT("discard_z"))
					{
						if (Inst.Args.Num() >= 1)
						{
							FSsaLane A[4]; ReadOp(CurState, Inst.Args[0], false, A);
							FSsaLane C = (Op == TEXT("discard_z")) ? EmitUnary(TEXT("Not"), A[0]) : A[0];
							if (Pred && !Pred->bIsBp) C = ReadBoolAnd(*Pred, C);
							DiscardConds.Add(C);
						}
						continue;
					}

					// MD_DeferredDecal: DeferredDecal.usf computes OSPos = SvPosition * SvPositionToDecal / w -> [-1,1]
					// (with or without .zyxz swap) then `mad r0.xyz, r0.xyzx, 0.5, 0.5` -> Decal UV [0,1].
					if (!bVertexWpoMode && Material && Material->MaterialDomain == MD_DeferredDecal && Inst.Args.Num() >= 3)
					{
						FString DB, DM;
						SplitRegSwizzle(Inst.Args[0], DB, DM);
						if (Op == TEXT("div") && DM.Equals(TEXT("xyz")))
						{
							FString B1, S1, B2, S2;
							SplitRegSwizzle(Inst.Args[1], B1, S1);
							SplitRegSwizzle(Inst.Args[2], B2, S2);
							const bool bZyx = S1.Equals(TEXT("zyxz"), ESearchCase::IgnoreCase);
							const bool bXyz = S1.Equals(TEXT("xyzx"), ESearchCase::IgnoreCase);
							if (B1.Equals(B2, ESearchCase::IgnoreCase) && (bZyx || bXyz) && S2.Equals(TEXT("wwww"), ESearchCase::IgnoreCase))
							{
								bDecalDidZyxSwap = bZyx;
								UMaterialExpressionTextureCoordinate* Tc = Spawn<UMaterialExpressionTextureCoordinate>(8);
								if (Tc) Tc->CoordinateIndex = 0;
								FExprPin TcPin = { Tc, TEXT(""), 2, 8, false };
								FSsaLane U = PinToLane(ApplyMask(TcPin, TEXT("x"), true));
								FSsaLane V = PinToLane(ApplyMask(TcPin, TEXT("y"), true));
								FSsaLane Two = MakeConstF(2.0f), NegOne = MakeConstF(-1.0f);
								FSsaLane OsU = EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), U, Two), NegOne);
								FSsaLane OsV = EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), V, Two), NegOne);
								FSsaLane Zero = MakeConstF(0.0f);
								FSsaLane OsPos4[4] = {
									bZyx ? OsU : Zero,
									OsV,
									bZyx ? Zero : OsU,
									MakeConstF(1.0f)
								};
								WriteDst(CurState, DB + TEXT(".xyz"), OsPos4, false, Pred);
								continue;
							}
						}
						else if (Op == TEXT("mad") && Inst.Args.Num() >= 4 && DM.Equals(TEXT("xyz")))
						{
							float LitB = 0.0f, LitC = 0.0f;
							if (TryParseSingleLiteral(Inst.Args[2], LitB) && TryParseSingleLiteral(Inst.Args[3], LitC) &&
							    FMath::IsNearlyEqual(LitB, 0.5f, 0.01f) && FMath::IsNearlyEqual(LitC, 0.5f, 0.01f))
							{
								UMaterialExpressionTextureCoordinate* Tc = Spawn<UMaterialExpressionTextureCoordinate>(8);
								if (Tc) Tc->CoordinateIndex = 0;
								FExprPin TcPin = { Tc, TEXT(""), 2, 8, false };
								FSsaLane U = PinToLane(ApplyMask(TcPin, TEXT("x"), true));
								FSsaLane V = PinToLane(ApplyMask(TcPin, TEXT("y"), true));
								FSsaLane Half = MakeConstF(0.5f);
								FSsaLane DecalUv4[4] = {
									bDecalDidZyxSwap ? U : Half,
									V,
									bDecalDidZyxSwap ? Half : U,
									MakeConstF(1.0f)
								};
								WriteDst(CurState, DB + TEXT(".xyz"), DecalUv4, false, Pred);
								continue;
							}
						}
					}

					if (Op == TEXT("if_nz") || Op == TEXT("if_z"))
					{
						int32 Depth = 1, ElseIdx = -1, j = i + 1;
						while (j < EndIdx)
						{
							const FString& O2 = Insts[j].OpCode;
							if (O2 == TEXT("if_nz") || O2 == TEXT("if_z")) ++Depth;
							else if (O2 == TEXT("else") && Depth == 1) ElseIdx = j;
							else if (O2 == TEXT("endif")) { if (--Depth == 0) break; }
							++j;
						}
						FSsaLane CondA[4]; ReadOp(CurState, Inst.Args[0], false, CondA);
						FSsaLane Cond = (Op == TEXT("if_z")) ? EmitUnary(TEXT("Not"), CondA[0]) : CondA[0];
						if (Cond.bIsConst)
						{
							if (IsTruth(Cond)) Self(Self, i + 1, ElseIdx >= 0 ? ElseIdx : j, CurState, Pred);
							else if (ElseIdx >= 0) Self(Self, ElseIdx + 1, j, CurState, Pred);
						}
						else
						{
							TMap<FString, TArray<FSsaLane>> ThenState = CurState;
							TMap<FString, TArray<FSsaLane>> ElseState = CurState;
							Self(Self, i + 1, ElseIdx >= 0 ? ElseIdx : j, ThenState, nullptr);
							if (ElseIdx >= 0) Self(Self, ElseIdx + 1, j, ElseState, nullptr);
							MergeStates(Cond, CurState, ThenState, ElseState);
						}
						i = j;
						continue;
					}

					if (Op == TEXT("loop"))
					{
						int32 Depth = 1, j = i + 1;
						while (j < EndIdx)
						{
							if (Insts[j].OpCode == TEXT("loop")) ++Depth;
							else if (Insts[j].OpCode == TEXT("endloop")) { if (--Depth == 0) break; }
							++j;
						}
						// Bounded constant loop unroll (<= 16 iterations) for FXC loop { ige/ilt; breakc_nz; ...; iadd } endloop
						if (j - i >= 4 && (Insts[i + 1].OpCode == TEXT("ige") || Insts[i + 1].OpCode == TEXT("ilt")) &&
						    Insts[i + 2].OpCode == TEXT("breakc_nz") && Insts[j - 1].OpCode == TEXT("iadd") &&
						    Insts[i + 1].Args.Num() >= 3 && Insts[j - 1].Args.Num() >= 3)
						{
							FSsaLane CtrArr[4], LimArr[4], StepArr[4];
							ReadOp(CurState, Insts[i + 1].Args[1], true, CtrArr);
							ReadOp(CurState, Insts[i + 1].Args[2], true, LimArr);
							ReadOp(CurState, Insts[j - 1].Args[2], true, StepArr);
							const int32 Step = StepArr[0].bIsConst ? static_cast<int32>(StepArr[0].ConstU) : 0;
							const int32 Init = CtrArr[0].bIsConst ? static_cast<int32>(CtrArr[0].ConstU) : 0;
							const int32 Lim = LimArr[0].bIsConst ? static_cast<int32>(LimArr[0].ConstU) : -1;
							if (CtrArr[0].bIsConst && LimArr[0].bIsConst && StepArr[0].bIsConst && Step > 0 && Lim >= Init && (Lim - Init) / Step <= 16)
							{
								const bool bIsIge = (Insts[i + 1].OpCode == TEXT("ige"));
								for (int32 Cur = Init; bIsIge ? (Cur < Lim) : (Cur >= Lim); Cur += Step)
								{
									FSsaLane Cv = MakeConstU(static_cast<uint32>(Cur));
									FSsaLane Cv4[4] = { Cv, Cv, Cv, Cv };
									WriteDst(CurState, Insts[i + 1].Args[1], Cv4, false, Pred);
									Self(Self, i + 3, j - 1, CurState, Pred);
								}
							}
						}
						i = j;
						continue;
					}

					if (TrySsaRvtBridge(Inst, CurState, Pred, Op.StartsWith(TEXT("sample"))))
					{
						continue;
					}

					if (Op.StartsWith(TEXT("sample")))
					{
						SampleSsaTexture(Inst, Inst.Args[0], CurState, Pred);
						continue;
					}
					if (Op.StartsWith(TEXT("ld_structured")) || Op.StartsWith(TEXT("ld_raw")))
					{
						if (Inst.Args.Num() >= 4)
						{
							FString LDstB, LDstM;
							SplitRegSwizzle(Inst.Args[0], LDstB, LDstM);
							const FString ClrM = LDstM.IsEmpty() ? FString(TEXT("xyzw")) : LDstM;
							FString IdxB, IdxS;
							SplitRegSwizzle(Inst.Args[1], IdxB, IdxS);
							const FString IdxP4 = PadSwiz4(IdxS);
							int32 RowOff = -1;
							if (const int32* Hit = SsaPrimRowOffsets.Find(IdxB + TEXT(".") + FString::Chr(IdxP4[0]))) RowOff = *Hit;
							else if (const int32* HitB = SsaPrimRowOffsets.Find(IdxB)) RowOff = *HitB;
							for (int32 ci = 0; ci < ClrM.Len(); ++ci)
								SsaPrimRowOffsets.Remove(LDstB + TEXT(".") + FString::Chr(ClrM[ci]));

							int32 ByteOff = 0;
							const FString ByteTok = Inst.Args[2].TrimStartAndEnd();
							if (ByteTok.StartsWith(TEXT("l(")) && ByteTok.EndsWith(TEXT(")")))
								ByteOff = FMath::Clamp(FCString::Atoi(*ByteTok.Mid(2, ByteTok.Len() - 3)) / 4, 0, 3);

							FString ResB, ResS;
							SplitRegSwizzle(Inst.Args[3], ResB, ResS);
							const FString ResP4 = PadSwiz4(ResS);

							auto MakeObjPos3 = [&](FSsaLane Out3[3])
							{
								if (bVertexWpoMode)
								{
									EnsureVsBasics();
									Out3[0] = VsObjPos[0];
									Out3[1] = VsObjPos[1];
									Out3[2] = VsObjPos[2];
									return;
								}
								if (!CachedObjectPos.IsValid())
								{
									UMaterialExpressionObjectPositionWS* ObjPos = Spawn<UMaterialExpressionObjectPositionWS>(8);
									CachedObjectPos = MakeDemotedWS(ObjPos, 7);
								}
								Out3[0] = PinToLane(ApplyMask(CachedObjectPos, TEXT("x"), true));
								Out3[1] = PinToLane(ApplyMask(CachedObjectPos, TEXT("y"), true));
								Out3[2] = PinToLane(ApplyMask(CachedObjectPos, TEXT("z"), true));
							};
							FSsaLane Vec[4] = { MakeConstF(0.0f), MakeConstF(0.0f), MakeConstF(0.0f), MakeConstF(0.0f) };
							if (bVertexWpoMode && !VsIdSceneReg.IsEmpty() && ResB.Equals(VsIdSceneReg, ESearchCase::IgnoreCase))
							{
								Vec[0] = MakeConstU(0u);
							}
							else if (bVertexWpoMode && !VsInstSceneReg.IsEmpty() && ResB.Equals(VsInstSceneReg, ESearchCase::IgnoreCase) && !bVsHasCompressedInstScene)
							{
								EnsureVsBasics();
								FSsaLane IdxA[4]; ReadOp(CurState, Inst.Args[1], true, IdxA);
								const int32 Row = IdxA[0].bIsConst ? static_cast<int32>(IdxA[0].ConstU) : 0;
								if (Row == 0) { Vec[0] = MakeConstU(0u); }
								else if (Row >= 1 && Row <= 3) { const int32 R = Row - 1; Vec[0] = VsL2W[R][0]; Vec[1] = VsL2W[R][1]; Vec[2] = VsL2W[R][2]; Vec[3] = VsObjPos[R]; }
								else if (Row >= 4 && Row <= 6) { const int32 R = Row - 4; Vec[0] = VsL2W[R][0]; Vec[1] = VsL2W[R][1]; Vec[2] = VsL2W[R][2]; Vec[3] = VsObjPos[R]; }
							}
							else if (RowOff >= 0)
							{
								if (SsaPrimStride == 41 || SsaPrimStride == 44)
								{
									if (RowOff >= 2 && RowOff <= 4)
									{
										const int32 Ax = RowOff - 2;
										if (bVertexWpoMode) { EnsureVsBasics(); Vec[0] = VsL2W[Ax][0]; Vec[1] = VsL2W[Ax][1]; Vec[2] = VsL2W[Ax][2]; Vec[3] = VsObjPos[Ax]; }
										else { MakeObjPos3(Vec); Vec[3] = Vec[Ax]; Vec[0] = MakeConstF(0.0f); Vec[1] = MakeConstF(0.0f); Vec[2] = MakeConstF(0.0f); Vec[Ax] = MakeConstF(1.0f); }
									}
									else if (RowOff >= 5 && RowOff <= 7)
									{
										const int32 Ax = RowOff - 5;
										if (bVertexWpoMode)
										{
											EnsureVsBasics();
											Vec[0] = VsW2L[Ax][0]; Vec[1] = VsW2L[Ax][1]; Vec[2] = VsW2L[Ax][2];
											FSsaLane NegDot = EmitUnary(TEXT("Neg"), EmitBin(TEXT("Add"),
												EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), VsW2L[Ax][0], VsObjPos[0]), EmitBin(TEXT("Mul"), VsW2L[Ax][1], VsObjPos[1])),
												EmitBin(TEXT("Mul"), VsW2L[Ax][2], VsObjPos[2])));
											Vec[3] = NegDot;
										}
										else { Vec[Ax] = MakeConstF(1.0f); }
									}
									else if (RowOff == 17)
									{
										if (bVertexWpoMode)
										{
											EnsureVsScale();
											for (int32 c = 0; c < 3; ++c)
											{
												if (!VsInvScale[c].Pin.IsValid() && !VsInvScale[c].bIsConst) VsInvScale[c] = EmitUnary(TEXT("Rcp"), VsScale[c]);
												Vec[c] = VsInvScale[c];
											}
											Vec[3] = MakeConstF(100.0f);
										}
										else { Vec[0] = MakeConstF(1.0f); Vec[1] = MakeConstF(1.0f); Vec[2] = MakeConstF(1.0f); Vec[3] = MakeConstF(100.0f); }
									}
									else if (RowOff == 18) { Vec[3] = MakeConstF(100.0f); }
									else if (RowOff == 19 || RowOff == 21) { MakeObjPos3(Vec); Vec[3] = MakeConstF(0.0f); }
									else if (RowOff == 22) { Vec[1] = MakeConstF(1.0f); }
									else if (RowOff == 23)
									{
										if (bVertexWpoMode) { EnsureVsScale(); Vec[0] = VsScale[0]; Vec[1] = VsScale[1]; Vec[2] = VsScale[2]; Vec[3] = MakeConstF(1.0f); }
										else { Vec[0] = MakeConstF(1.0f); Vec[1] = MakeConstF(1.0f); Vec[2] = MakeConstF(1.0f); Vec[3] = MakeConstF(1.0f); }
									}
									else if (RowOff == 24 || RowOff == 26) { Vec[0] = MakeConstF(-100.0f); Vec[1] = MakeConstF(-100.0f); Vec[2] = MakeConstF(-100.0f); }
									else if (RowOff == 25 || RowOff == 27) { Vec[0] = MakeConstF(100.0f); Vec[1] = MakeConstF(100.0f); Vec[2] = MakeConstF(100.0f); }
								}
								else if (SsaPrimStride == 37)
								{
									if (RowOff == 18) { Vec[3] = MakeConstF(100.0f); }
									else if (RowOff == 19)
									{
										MakeObjPos3(Vec);
										if (!CachedObjRad) CachedObjRad = Spawn<UMaterialExpressionObjectRadius>(7);
										Vec[3] = PinToLane({ CachedObjRad, TEXT(""), 1, 7, false });
									}
									else if (RowOff == 25) { Vec[0] = MakeConstF(-100.0f); Vec[1] = MakeConstF(-100.0f); Vec[2] = MakeConstF(-100.0f); }
									else if (RowOff == 26) { Vec[0] = MakeConstF(100.0f); Vec[1] = MakeConstF(100.0f); Vec[2] = MakeConstF(100.0f); }
								}
								else
								{
									if (RowOff >= 0 && RowOff <= 2)
									{
										if (bVertexWpoMode) { EnsureVsBasics(); Vec[0] = VsL2W[RowOff][0]; Vec[1] = VsL2W[RowOff][1]; Vec[2] = VsL2W[RowOff][2]; }
										else
										{
											UMaterialExpressionTransform* BasisXf = Spawn<UMaterialExpressionTransform>(7);
											if (BasisXf)
											{
												BasisXf->TransformSourceType = TRANSFORMSOURCE_Local;
												BasisXf->TransformType = TRANSFORM_World;
												UMaterialExpressionConstant3Vector* UnitAxis = Spawn<UMaterialExpressionConstant3Vector>(8);
												if (UnitAxis)
													UnitAxis->Constant = FLinearColor(RowOff == 0 ? 1.0f : 0.0f, RowOff == 1 ? 1.0f : 0.0f, RowOff == 2 ? 1.0f : 0.0f, 0.0f);
												ConnectSmart(UnitAxis, TEXT(""), BasisXf, TEXT(""));
												const FExprPin BasisP = { BasisXf, TEXT(""), 3, 7, false };
												Vec[0] = PinToLane(ApplyMask(BasisP, TEXT("x"), true));
												Vec[1] = PinToLane(ApplyMask(BasisP, TEXT("y"), true));
												Vec[2] = PinToLane(ApplyMask(BasisP, TEXT("z"), true));
											}
											else { Vec[RowOff] = MakeConstF(1.0f); }
										}
									}
									else if (RowOff == 3 || RowOff == 18) { MakeObjPos3(Vec); Vec[3] = MakeConstF(1.0f); }
									else if (RowOff == 4)
									{
										if (bVertexWpoMode)
										{
											EnsureVsScale();
											for (int32 c = 0; c < 3; ++c)
											{
												if (!VsInvScale[c].Pin.IsValid() && !VsInvScale[c].bIsConst) VsInvScale[c] = EmitUnary(TEXT("Rcp"), VsScale[c]);
												Vec[c] = VsInvScale[c];
											}
											Vec[3] = MakeConstF(1.0f);
										}
										else { Vec[0] = MakeConstF(1.0f); Vec[1] = MakeConstF(1.0f); Vec[2] = MakeConstF(1.0f); Vec[3] = MakeConstF(1.0f); }
									}
									else if (RowOff == 5)
									{
										MakeObjPos3(Vec);
										UMaterialExpressionObjectRadius* ObjRad = Spawn<UMaterialExpressionObjectRadius>(7);
										Vec[3] = PinToLane({ ObjRad, TEXT(""), 1, 7, false });
									}
									else if (RowOff >= 6 && RowOff <= 8)
									{
										const int32 Ax = RowOff - 6;
										if (bVertexWpoMode)
										{
											EnsureVsBasics();
											Vec[0] = VsW2L[Ax][0]; Vec[1] = VsW2L[Ax][1]; Vec[2] = VsW2L[Ax][2];
										}
										else { Vec[Ax] = MakeConstF(1.0f); }
									}
									else if (RowOff == 9)
									{
										if (bVertexWpoMode)
										{
											EnsureVsBasics();
											for (int32 c = 0; c < 3; ++c)
											{
												Vec[c] = EmitUnary(TEXT("Neg"), EmitBin(TEXT("Add"),
													EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), VsW2L[0][c], VsObjPos[0]), EmitBin(TEXT("Mul"), VsW2L[1][c], VsObjPos[1])),
													EmitBin(TEXT("Mul"), VsW2L[2][c], VsObjPos[2])));
											}
											Vec[3] = MakeConstF(1.0f);
										}
										else { Vec[3] = MakeConstF(1.0f); }
									}
									else if (RowOff == 20 || RowOff == 21) { Vec[1] = MakeConstF(1.0f); }
									else if (RowOff == 23 || RowOff == 25) { Vec[0] = MakeConstF(-100.0f); Vec[1] = MakeConstF(-100.0f); Vec[2] = MakeConstF(-100.0f); }
									else if (RowOff == 24 || RowOff == 26) { Vec[0] = MakeConstF(100.0f); Vec[1] = MakeConstF(100.0f); Vec[2] = MakeConstF(100.0f); }
								}
							}
							FSsaLane Rot[4];
							for (int32 k = 0; k < 4; ++k) Rot[k] = Vec[(k + ByteOff) & 3];
							FSsaLane Out[4];
							for (int32 k = 0; k < 4; ++k) Out[k] = Rot[SwizIdx(ResP4[k])];
							WriteDst(CurState, Inst.Args[0], Out, false, Pred);
						}
						else if (Inst.Args.Num() >= 1)
						{
							FSsaLane Z = MakeConstU(0u, true);
							FSsaLane Z4[4] = { Z, Z, Z, Z };
							WriteDst(CurState, Inst.Args[0], Z4, false, Pred);
						}
						continue;
					}
					if (Op.StartsWith(TEXT("ld")))
					{
						if (bVertexWpoMode && Op == TEXT("ld_indexable") && Inst.Args.Num() >= 3)
						{
							EnsureVsBasics();
							FString TB, TS;
							SplitRegSwizzle(Inst.Args[2], TB, TS);
							const FString TP4 = PadSwiz4(TS);
							const int32 Tn = (TB.StartsWith(TEXT("t")) && TB.Mid(1).IsNumeric()) ? FCString::Atoi(*TB.Mid(1)) : 1;
							const int32* KindP = VsLdKindByInst.Find(i);
							const int32 Kind = KindP ? *KindP : 0;
							const bool bIsCol = (Kind == 3) || (VsColBufSlot >= 0 && Tn == VsColBufSlot) || (VsColBufSlot < 0 && Kind == 0 && Tn > VsTbBufSlot);
							FSsaLane Raw4[4] = { MakeConstF(0.0f), MakeConstF(0.0f), MakeConstF(0.0f), MakeConstF(0.0f) };
							if (Kind == 1) { Raw4[0] = MakeConstF(1.0f); }
							else if (Kind == 2) { Raw4[2] = MakeConstF(1.0f); Raw4[3] = MakeConstF(1.0f); }
							else if (bIsCol)
							{
								if (!CachedVertexColor) CachedVertexColor = Spawn<UMaterialExpressionVertexColor>(8);
								FExprPin Vc = { CachedVertexColor, TEXT(""), 4, 8, false };
								Raw4[0] = PinToLane(ApplyMask(Vc, TEXT("z"), true));
								Raw4[1] = PinToLane(ApplyMask(Vc, TEXT("y"), true));
								Raw4[2] = PinToLane(ApplyMask(Vc, TEXT("x"), true));
								Raw4[3] = PinToLane(ApplyMask(Vc, TEXT("w"), true));
							}
							else if (Kind == 4 || Kind == 5)
							{
								UMaterialExpressionTextureCoordinate* Tc = Spawn<UMaterialExpressionTextureCoordinate>(8);
								if (Tc) Tc->CoordinateIndex = (Kind == 5) ? 1 : 0;
								FSsaLane U = PinToLane(ApplyMask({ Tc, TEXT(""), 2, 8, false }, TEXT("x"), true));
								FSsaLane V = PinToLane(ApplyMask({ Tc, TEXT(""), 2, 8, false }, TEXT("y"), true));
								Raw4[0] = U; Raw4[1] = V; Raw4[2] = U; Raw4[3] = V;
							}
							else if (Tn == VsTbBufSlot)
							{
								if (TS.Equals(TEXT("wxyz"), ESearchCase::IgnoreCase)) { Raw4[0] = MakeConstF(1.0f); }
								else { Raw4[2] = MakeConstF(1.0f); Raw4[3] = MakeConstF(1.0f); }
							}
							FSsaLane Out4[4];
							for (int32 k = 0; k < 4; ++k) Out4[k] = Raw4[SwizIdx(TP4[k])];
							WriteDst(CurState, Inst.Args[0], Out4, false, Pred);
							continue;
						}
						// Engine LUT texel loads (e.g. SubsurfaceProfile SSProfilesTexture t1 -> neutral 0.5 so 0.5*2-1=0 leaves Roughness unmodified)
						if (Inst.Args.Num() >= 3)
						{
							FString TB, TS;
							SplitRegSwizzle(Inst.Args[2], TB, TS);
							if (!PsTextureSlots.Contains(TB))
							{
								FSsaLane Half = MakeConstF(0.5f);
								FSsaLane H4[4] = { Half, Half, Half, Half };
								WriteDst(CurState, Inst.Args[0], H4, false, Pred);
								continue;
							}
						}
						continue;
					}

					if (Inst.Args.Num() < 2) continue;
					const FString& Dst = Inst.Args[0];
					FSsaLane A[4], B[4], C[4], R[4];

					if (Op == TEXT("mov"))
					{
						ReadOp(CurState, Inst.Args[1], false, R);
						WriteDst(CurState, Dst, R, Inst.bSaturate, Pred);
					}
					else if (Op == TEXT("swapc") && Inst.Args.Num() >= 5)
					{
						ReadOp(CurState, Inst.Args[2], false, A);
						ReadOp(CurState, Inst.Args[3], false, B);
						ReadOp(CurState, Inst.Args[4], false, C);
						FSsaLane R0[4], R1[4];
						for (int32 k = 0; k < 4; ++k) { R0[k] = EmitSelect(A[k], C[k], B[k]); R1[k] = EmitSelect(A[k], B[k], C[k]); }
						WriteDst(CurState, Inst.Args[0], R0, false, Pred);
						WriteDst(CurState, Inst.Args[1], R1, false, Pred);
					}
					else if (Op == TEXT("movc") && Inst.Args.Num() >= 4)
					{
						ReadOp(CurState, Inst.Args[1], false, A);
						ReadOp(CurState, Inst.Args[2], false, B);
						ReadOp(CurState, Inst.Args[3], false, C);
						for (int32 k = 0; k < 4; ++k) R[k] = EmitSelect(A[k], B[k], C[k]);
						WriteDst(CurState, Dst, R, Inst.bSaturate, Pred);
					}
					else if ((Op == TEXT("add") || Op == TEXT("mul") || Op == TEXT("div") || Op == TEXT("min") || Op == TEXT("max")) && Inst.Args.Num() >= 3)
					{
						if (Op == TEXT("mul") && !bVertexWpoMode && Material && !Material->GetShadingModels().HasShadingModel(MSM_Unlit) &&
						    (Material->BlendMode == BLEND_Translucent || Material->BlendMode == BLEND_Additive) && Material->MaterialDomain == MD_Surface)
						{
							auto IsTc12Arg = [&](const FString& Arg) -> bool
							{
								FString AB, AS; SplitRegSwizzle(Arg.TrimStartAndEnd(), AB, AS);
								const EInputSemantic* S = InputSemantics.Find(AB);
								return S && *S == EInputSemantic::IndirectIrradiance;
							};
							auto MatchShBand0 = [&](const FString& Arg) -> bool
							{
								float Lit = 0.0f;
								return Arg.TrimStartAndEnd().StartsWith(TEXT("l(")) && TryParseSingleLiteral(Arg, Lit) && FMath::IsNearlyEqual(FMath::Abs(Lit), 0.886228f, 0.001f);
							};
							const bool bTc12_1 = IsTc12Arg(Inst.Args[1]);
							const bool bTc12_2 = IsTc12Arg(Inst.Args[2]);
							if (bTc12_1 != bTc12_2)
							{
								const FString& BcArg = bTc12_1 ? Inst.Args[2] : Inst.Args[1];
								FSsaLane BcL[4];
								ReadOp(CurState, BcArg, false, BcL);
								WriteDst(CurState, Dst, BcL, Inst.bSaturate, Pred);
								FString DB, DM; SplitRegSwizzle(Dst.TrimStartAndEnd(), DB, DM);
								if (DM.IsEmpty()) DM = TEXT("xyzw");
								for (int32 m = 0; m < DM.Len(); ++m)
									Tc12BcMap.Add(DB + TEXT(".") + FString::Chr(DM[m]), BcL[SwizIdx(DM[m])]);
								continue;
							}
							const bool bSh_1 = MatchShBand0(Inst.Args[1]);
							const bool bSh_2 = MatchShBand0(Inst.Args[2]);
							if ((bSh_1 != bSh_2) && Tc12BcMap.Num() > 0)
							{
								const FString& SrcArg = bSh_1 ? Inst.Args[2] : Inst.Args[1];
								FString SB, SM; SplitRegSwizzle(SrcArg.TrimStartAndEnd(), SB, SM);
								const FString SP4 = PadSwiz4(SM);
								const FSsaLane* L0 = Tc12BcMap.Find(SB + TEXT(".") + FString::Chr(SP4[0]));
								const FSsaLane* L1 = Tc12BcMap.Find(SB + TEXT(".") + FString::Chr(SP4[1]));
								const FSsaLane* L2 = Tc12BcMap.Find(SB + TEXT(".") + FString::Chr(SP4[2]));
								if (L0 && L1 && L2)
								{
									TransBaseColor[0] = *L0;
									TransBaseColor[1] = *L1;
									TransBaseColor[2] = *L2;
									bHasTransBaseColor = true;
									FSsaLane Z = MakeConstF(0.0f);
									FSsaLane Z4[4] = { Z, Z, Z, Z };
									WriteDst(CurState, Dst, Z4, false, Pred);
									continue;
								}
							}
						}
						ReadOp(CurState, Inst.Args[1], false, A);
						ReadOp(CurState, Inst.Args[2], false, B);
						const FString Bn = (Op == TEXT("add")) ? TEXT("Add") : (Op == TEXT("mul")) ? TEXT("Mul") : (Op == TEXT("div")) ? TEXT("Div") : (Op == TEXT("min")) ? TEXT("Min") : TEXT("Max");
						for (int32 k = 0; k < 4; ++k) R[k] = EmitBin(Bn, A[k], B[k]);
						WriteDst(CurState, Dst, R, Inst.bSaturate, Pred);
					}
					else if (Op == TEXT("mad") && Inst.Args.Num() >= 4)
					{
						ReadOp(CurState, Inst.Args[1], false, A);
						ReadOp(CurState, Inst.Args[2], false, B);
						ReadOp(CurState, Inst.Args[3], false, C);
						for (int32 k = 0; k < 4; ++k) R[k] = EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), A[k], B[k]), C[k]);
						WriteDst(CurState, Dst, R, Inst.bSaturate, Pred);
					}
					else if ((Op == TEXT("dp2") || Op == TEXT("dp3") || Op == TEXT("dp4")) && Inst.Args.Num() >= 3)
					{
						const int32 N = FCString::Atoi(*Op.Mid(2));
						ReadOp(CurState, Inst.Args[1], false, A);
						ReadOp(CurState, Inst.Args[2], false, B);
						FSsaLane Acc = EmitBin(TEXT("Mul"), A[0], B[0]);
						for (int32 k = 1; k < N; ++k) Acc = EmitBin(TEXT("Add"), Acc, EmitBin(TEXT("Mul"), A[k], B[k]));
						for (int32 k = 0; k < 4; ++k) R[k] = Acc;
						WriteDst(CurState, Dst, R, Inst.bSaturate, Pred);
					}
					else if (Op == TEXT("sqrt") || Op == TEXT("rsq") || Op == TEXT("rcp") || Op == TEXT("log") || Op == TEXT("exp") ||
					         Op == TEXT("frc") || Op == TEXT("round_ni") || Op == TEXT("round_pi") || Op == TEXT("round_ne") || Op == TEXT("round_z") ||
					         Op.StartsWith(TEXT("deriv_rtx")) || Op.StartsWith(TEXT("deriv_rty")))
					{
						ReadOp(CurState, Inst.Args[1], false, A);
						const FString Un = (Op == TEXT("sqrt")) ? TEXT("Sqrt") : (Op == TEXT("rsq")) ? TEXT("Rsq") : (Op == TEXT("rcp")) ? TEXT("Rcp") :
						                   (Op == TEXT("log")) ? TEXT("Log2") : (Op == TEXT("exp")) ? TEXT("Exp2") : (Op == TEXT("frc")) ? TEXT("Frac") :
						                   (Op == TEXT("round_ni")) ? TEXT("Floor") : (Op == TEXT("round_pi")) ? TEXT("Ceil") :
						                   (Op == TEXT("round_ne")) ? TEXT("Round") : (Op == TEXT("round_z")) ? TEXT("Truncate") :
						                   Op.StartsWith(TEXT("deriv_rtx")) ? TEXT("DDX") : TEXT("DDY");
						for (int32 k = 0; k < 4; ++k) R[k] = EmitUnary(Un, A[k]);
						WriteDst(CurState, Dst, R, Inst.bSaturate, Pred);
					}
					else if (Op == TEXT("sincos") && Inst.Args.Num() >= 3)
					{
						ReadOp(CurState, Inst.Args[2], false, A);
						if (!Inst.Args[0].Equals(TEXT("null"), ESearchCase::IgnoreCase))
						{
							for (int32 k = 0; k < 4; ++k) R[k] = EmitUnary(TEXT("Sin"), A[k]);
							WriteDst(CurState, Inst.Args[0], R, Inst.bSaturate, Pred);
						}
						if (!Inst.Args[1].Equals(TEXT("null"), ESearchCase::IgnoreCase))
						{
							for (int32 k = 0; k < 4; ++k) R[k] = EmitUnary(TEXT("Cos"), A[k]);
							WriteDst(CurState, Inst.Args[1], R, Inst.bSaturate, Pred);
						}
					}
					else if ((Op == TEXT("lt") || Op == TEXT("ge") || Op == TEXT("eq") || Op == TEXT("ne") ||
					          Op == TEXT("ilt") || Op == TEXT("ige") || Op == TEXT("ieq") || Op == TEXT("ine") ||
					          Op == TEXT("ult") || Op == TEXT("uge")) && Inst.Args.Num() >= 3)
					{
						const bool bInt = Op.StartsWith(TEXT("i")) || Op.StartsWith(TEXT("u"));
						const bool bUnsigned = Op.StartsWith(TEXT("u"));
						const FString Core = bInt ? Op.Mid(1) : Op;
						const ESsaCmpOp CmpOp = (Core == TEXT("lt")) ? ESsaCmpOp::Lt : (Core == TEXT("ge")) ? ESsaCmpOp::Ge : (Core == TEXT("eq")) ? ESsaCmpOp::Eq : ESsaCmpOp::Ne;
						ReadOp(CurState, Inst.Args[1], bInt, A);
						ReadOp(CurState, Inst.Args[2], bInt, B);
						for (int32 k = 0; k < 4; ++k) R[k] = EmitCmp(CmpOp, A[k], B[k], bInt, bUnsigned);
						WriteDst(CurState, Dst, R, false, Pred);
					}
					else if ((Op == TEXT("and") || Op == TEXT("or") || Op == TEXT("xor")) && Inst.Args.Num() >= 3)
					{
						ReadOp(CurState, Inst.Args[1], true, A);
						ReadOp(CurState, Inst.Args[2], true, B);
						for (int32 k = 0; k < 4; ++k)
							R[k] = (Op == TEXT("and")) ? ReadBoolAnd(A[k], B[k]) : (Op == TEXT("or") ? ReadBoolOr(A[k], B[k]) : ReadBoolXor(A[k], B[k]));
						WriteDst(CurState, Dst, R, false, Pred);
					}
					else if (Op == TEXT("not"))
					{
						ReadOp(CurState, Inst.Args[1], false, A);
						for (int32 k = 0; k < 4; ++k) R[k] = EmitUnary(TEXT("Not"), A[k]);
						WriteDst(CurState, Dst, R, false, Pred);
					}
					else if (Op == TEXT("ftou") || Op == TEXT("ftoi"))
					{
						ReadOp(CurState, Inst.Args[1], false, A);
						for (int32 k = 0; k < 4; ++k)
						{
							if (A[k].bIsConst)
								R[k] = MakeConstU(Op == TEXT("ftou") ? static_cast<uint32>(FMath::Max(0.0f, A[k].ConstF)) : static_cast<uint32>(static_cast<int32>(A[k].ConstF)));
							else
							{
								const FSsaLane Src = (Op == TEXT("ftou")) ? EmitBin(TEXT("Max"), A[k], MakeConstF(0.0f)) : A[k];
								R[k] = EmitUnary(TEXT("Truncate"), Src);
								R[k].bIsUint = true;
							}
						}
						WriteDst(CurState, Dst, R, false, Pred);
					}
					else if (Op == TEXT("utof") || Op == TEXT("itof"))
					{
						auto ReadIntArg = [&](const FString& RawArg, FSsaLane Out[4])
						{
							FString Tok = RawArg.TrimStartAndEnd();
							bool bNeg = false;
							if (Tok.StartsWith(TEXT("-"))) { bNeg = true; Tok.RightChopInline(1); }
							ReadOp(CurState, Tok, true, Out);
							for (int32 k = 0; k < 4; ++k)
							{
								if (Out[k].bIsConst)
								{
									if (bNeg) Out[k] = MakeConstU(static_cast<uint32>(-static_cast<int32>(Out[k].ConstU)));
								}
								else if (Out[k].bIsBool)
								{
									// In DXBC integer ops, runtime bool is 0xFFFFFFFF (-1), whereas our If node emits +1.0f.
									if (!bNeg) { Out[k] = EmitUnary(TEXT("Neg"), Out[k]); Out[k].bIsBool = false; Out[k].bIsUint = true; }
									else { Out[k].bIsBool = false; Out[k].bIsUint = true; }
								}
								else if (bNeg)
								{
									Out[k] = EmitUnary(TEXT("Neg"), Out[k]);
									Out[k].bIsUint = true;
								}
							}
						};
						if (Op == TEXT("itof")) ReadIntArg(Inst.Args[1], A);
						else ReadOp(CurState, Inst.Args[1], true, A);
						for (int32 k = 0; k < 4; ++k)
						{
							if (A[k].bIsConst)
								R[k] = MakeConstF(Op == TEXT("utof") ? static_cast<float>(A[k].ConstU) : static_cast<float>(static_cast<int32>(A[k].ConstU)));
							else
							{
								R[k] = A[k];
								R[k].bIsUint = false;
							}
						}
						WriteDst(CurState, Dst, R, Inst.bSaturate, Pred);
					}
					else if (Op == TEXT("iadd") && Inst.Args.Num() >= 3)
					{
						auto ReadIntArg = [&](const FString& RawArg, FSsaLane Out[4])
						{
							FString Tok = RawArg.TrimStartAndEnd();
							bool bNeg = false;
							if (Tok.StartsWith(TEXT("-"))) { bNeg = true; Tok.RightChopInline(1); }
							ReadOp(CurState, Tok, true, Out);
							for (int32 k = 0; k < 4; ++k)
							{
								if (Out[k].bIsConst)
								{
									if (bNeg) Out[k] = MakeConstU(static_cast<uint32>(-static_cast<int32>(Out[k].ConstU)));
								}
								else if (Out[k].bIsBool)
								{
									if (!bNeg) { Out[k] = EmitUnary(TEXT("Neg"), Out[k]); Out[k].bIsBool = false; Out[k].bIsUint = true; }
									else { Out[k].bIsBool = false; Out[k].bIsUint = true; }
								}
								else if (bNeg)
								{
									Out[k] = EmitUnary(TEXT("Neg"), Out[k]);
									Out[k].bIsUint = true;
								}
							}
						};
						ReadIntArg(Inst.Args[1], A);
						ReadIntArg(Inst.Args[2], B);
						for (int32 k = 0; k < 4; ++k)
						{
							if (A[k].bIsConst && B[k].bIsConst) R[k] = MakeConstU(A[k].ConstU + B[k].ConstU);
							else { R[k] = EmitBin(TEXT("Add"), A[k], B[k]); R[k].bIsUint = true; }
						}
						WriteDst(CurState, Dst, R, false, Pred);
					}
					else if (Op == TEXT("ineg"))
					{
						auto ReadIntArg = [&](const FString& RawArg, FSsaLane Out[4])
						{
							FString Tok = RawArg.TrimStartAndEnd();
							bool bNeg = false;
							if (Tok.StartsWith(TEXT("-"))) { bNeg = true; Tok.RightChopInline(1); }
							ReadOp(CurState, Tok, true, Out);
							for (int32 k = 0; k < 4; ++k)
							{
								if (Out[k].bIsConst)
								{
									if (bNeg) Out[k] = MakeConstU(static_cast<uint32>(-static_cast<int32>(Out[k].ConstU)));
								}
								else if (Out[k].bIsBool)
								{
									if (!bNeg) { Out[k] = EmitUnary(TEXT("Neg"), Out[k]); Out[k].bIsBool = false; Out[k].bIsUint = true; }
									else { Out[k].bIsBool = false; Out[k].bIsUint = true; }
								}
								else if (bNeg)
								{
									Out[k] = EmitUnary(TEXT("Neg"), Out[k]);
									Out[k].bIsUint = true;
								}
							}
						};
						ReadIntArg(Inst.Args[1], A);
						for (int32 k = 0; k < 4; ++k)
						{
							if (A[k].bIsConst) R[k] = MakeConstU(static_cast<uint32>(-static_cast<int32>(A[k].ConstU)));
							else { R[k] = EmitUnary(TEXT("Neg"), A[k]); R[k].bIsUint = true; }
						}
						WriteDst(CurState, Dst, R, false, Pred);
					}
					else if (Op == TEXT("imul") && Inst.Args.Num() >= 4)
					{
						ReadOp(CurState, Inst.Args[2], true, A);
						ReadOp(CurState, Inst.Args[3], true, B);
						// Track GPUScene PrimitiveID * Stride -> RowOffset 0 (e.g. imul null, r0.z, v1.x, l(35))
						if (!Inst.Args[1].Equals(TEXT("null"), ESearchCase::IgnoreCase))
						{
							FString DstB, DstM;
							SplitRegSwizzle(Inst.Args[1], DstB, DstM);
							if (DstM.IsEmpty()) DstM = TEXT("xyzw");
							for (int32 m = 0; m < DstM.Len(); ++m)
							{
								const int32 Ci = SwizIdx(DstM[m]);
								const uint32 StrU = B[Ci].bIsConst ? B[Ci].ConstU : (A[Ci].bIsConst ? A[Ci].ConstU : 0u);
								if (StrU == 27u || StrU == 35u || StrU == 36u || StrU == 37u || StrU == 41u || StrU == 44u)
								{
									SsaPrimStride = static_cast<int32>(StrU);
									SsaPrimRowOffsets.Add(DstB + TEXT(".") + FString::Chr(DstM[m]), 0);
								}
							}
						}
						FSsaLane Hi[4], Lo[4];
						for (int32 k = 0; k < 4; ++k)
						{
							if (A[k].bIsConst && B[k].bIsConst)
							{
								const int64 Prod = static_cast<int64>(static_cast<int32>(A[k].ConstU)) * static_cast<int64>(static_cast<int32>(B[k].ConstU));
								Lo[k] = MakeConstU(static_cast<uint32>(Prod & 0xFFFFFFFFll));
								Hi[k] = MakeConstU(static_cast<uint32>((Prod >> 32) & 0xFFFFFFFFll));
							}
							else { Lo[k] = EmitBin(TEXT("Mul"), A[k], B[k]); Lo[k].bIsUint = true; Hi[k] = MakeConstU(0u); }
						}
						WriteDst(CurState, Inst.Args[0], Hi, false, Pred);
						WriteDst(CurState, Inst.Args[1], Lo, false, Pred);
					}
					else if (Op == TEXT("imad") && Inst.Args.Num() >= 4)
					{
						ReadOp(CurState, Inst.Args[1], true, A);
						ReadOp(CurState, Inst.Args[2], true, B);
						ReadOp(CurState, Inst.Args[3], true, C);
						// Track GPUScene PrimitiveID * Stride + RowOffset per-lane (e.g. imad r4.zw, v3.xxxx, l(0,0,36,36), l(0,0,20,26))!
						{
							FString Src1B, Src1S;
							SplitRegSwizzle(Inst.Args[1], Src1B, Src1S);
							const bool bIsPrimId = bVertexWpoMode || PrimIdRegs.Contains(Src1B);
							if (bIsPrimId)
							{
								FString DstB, DstM;
								SplitRegSwizzle(Dst, DstB, DstM);
								if (DstM.IsEmpty()) DstM = TEXT("xyzw");
								for (int32 m = 0; m < DstM.Len(); ++m)
								{
									const int32 Ci = SwizIdx(DstM[m]);
									if (B[Ci].bIsConst && C[Ci].bIsConst &&
									    (B[Ci].ConstU == 27u || B[Ci].ConstU == 35u || B[Ci].ConstU == 36u || B[Ci].ConstU == 37u || B[Ci].ConstU == 41u || B[Ci].ConstU == 44u))
									{
										SsaPrimStride = static_cast<int32>(B[Ci].ConstU);
										SsaPrimRowOffsets.Add(DstB + TEXT(".") + FString::Chr(DstM[m]), static_cast<int32>(C[Ci].ConstU) % SsaPrimStride);
									}
								}
							}
						}
						for (int32 k = 0; k < 4; ++k)
						{
							if (A[k].bIsConst && B[k].bIsConst && C[k].bIsConst) R[k] = MakeConstU(A[k].ConstU * B[k].ConstU + C[k].ConstU);
							else if (B[k].bIsConst && C[k].bIsConst && B[k].ConstU == 0x0019660du && C[k].ConstU == 0x3c6ef35fu && !A[k].bIsBp)
							{
								const int32 LId = SsaLcgLimbs3(SsaToLimbs3(A[k]));
								R[k] = EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), A[k], B[k]), C[k]);
								R[k].bIsUint = true;
								R[k].LimbId = LId;
							}
							else if ((A[k].LimbId >= 0 || B[k].LimbId >= 0) && C[k].LimbId >= 0 && !A[k].bIsBp && !B[k].bIsBp && !C[k].bIsBp)
							{
								const int32 IdA = SsaToLimbs3(A[k]);
								const int32 IdB = SsaToLimbs3(B[k]);
								const int32 IdC = SsaToLimbs3(C[k]);
								const int32 LId = SsaMulAddLimbs3(IdA, IdB, IdC);
								R[k] = EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), A[k], B[k]), C[k]);
								R[k].bIsUint = true;
								R[k].LimbId = LId;
							}
							else { R[k] = EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), A[k], B[k]), C[k]); R[k].bIsUint = true; }
						}
						WriteDst(CurState, Dst, R, false, Pred);
					}
					else if ((Op == TEXT("ishl") || Op == TEXT("ushr")) && Inst.Args.Num() >= 3)
					{
						ReadOp(CurState, Inst.Args[1], true, A);
						ReadOp(CurState, Inst.Args[2], true, B);
						for (int32 k = 0; k < 4; ++k)
						{
							const uint32 Sh = B[k].bIsConst ? (B[k].ConstU & 31u) : 0u;
							if (A[k].bIsConst && B[k].bIsConst) R[k] = MakeConstU(Op == TEXT("ishl") ? (A[k].ConstU << Sh) : (A[k].ConstU >> Sh));
							else if (Op == TEXT("ushr") && B[k].bIsConst && Sh == 16u && A[k].LimbId >= 0 && A[k].LimbId < SsaLimbsPool.Num())
							{
								R[k] = SsaFromHigh16(A[k].LimbId);
							}
							else if (B[k].bIsConst && Sh <= 23u)
							{
								const float MulF = static_cast<float>(1u << Sh);
								R[k] = (Op == TEXT("ishl")) ? EmitBin(TEXT("Mul"), A[k], MakeConstF(MulF)) : EmitUnary(TEXT("Floor"), EmitBin(TEXT("Div"), A[k], MakeConstF(MulF)));
								R[k].bIsUint = true;
							}
							else R[k] = A[k];
						}
						WriteDst(CurState, Dst, R, false, Pred);
					}
					else if (Op == TEXT("udiv") && Inst.Args.Num() >= 4)
					{
						ReadOp(CurState, Inst.Args[2], true, A);
						ReadOp(CurState, Inst.Args[3], true, B);
						FSsaLane Q[4], Rem[4];
						for (int32 k = 0; k < 4; ++k)
						{
							if (A[k].bIsConst && B[k].bIsConst && B[k].ConstU != 0u)
							{
								Q[k] = MakeConstU(A[k].ConstU / B[k].ConstU);
								Rem[k] = MakeConstU(A[k].ConstU % B[k].ConstU);
							}
							else if (B[k].bIsConst && B[k].ConstU > 0u)
							{
								FSsaLane DivF = MakeConstF(static_cast<float>(B[k].ConstU));
								Q[k] = EmitUnary(TEXT("Floor"), EmitBin(TEXT("Div"), A[k], DivF));
								Q[k].bIsUint = true;
								Rem[k] = EmitBin(TEXT("Fmod"), A[k], DivF);
								Rem[k].bIsUint = true;
							}
							else { Q[k] = MakeConstU(0u); Rem[k] = MakeConstU(0u); }
						}
						WriteDst(CurState, Inst.Args[0], Q, false, Pred);
						WriteDst(CurState, Inst.Args[1], Rem, false, Pred);
					}
					else if ((Op == TEXT("umin") || Op == TEXT("umax") || Op == TEXT("imin") || Op == TEXT("imax")) && Inst.Args.Num() >= 3)
					{
						const bool bUnsigned = Op.StartsWith(TEXT("u"));
						const bool bIsMin = Op.EndsWith(TEXT("min"));
						ReadOp(CurState, Inst.Args[1], true, A);
						ReadOp(CurState, Inst.Args[2], true, B);
						const FString MinMaxOp = bIsMin ? TEXT("Min") : TEXT("Max");
						for (int32 k = 0; k < 4; ++k)
						{
							if (A[k].bIsConst && B[k].bIsConst)
							{
								if (bUnsigned)
									R[k] = MakeConstU(bIsMin ? FMath::Min(A[k].ConstU, B[k].ConstU) : FMath::Max(A[k].ConstU, B[k].ConstU));
								else
									R[k] = MakeConstU(static_cast<uint32>(bIsMin ? FMath::Min(static_cast<int32>(A[k].ConstU), static_cast<int32>(B[k].ConstU)) : FMath::Max(static_cast<int32>(A[k].ConstU), static_cast<int32>(B[k].ConstU))));
							}
							else if (!bUnsigned)
							{
								R[k] = EmitBin(MinMaxOp, A[k], B[k]);
								R[k].bIsUint = true;
							}
							else
							{
								// Exact unsigned min/max over signed-int-valued float lanes (negative values wrap above 0x7FFFFFFF!).
								const FSsaLane ZeroL = MakeConstF(0.0f);
								const bool bBNonNegConst = B[k].bIsConst && static_cast<int32>(B[k].ConstU) >= 0;
								const bool bANonNegConst = A[k].bIsConst && static_cast<int32>(A[k].ConstU) >= 0;
								if (bBNonNegConst)
								{
									FSsaLane BVal = MakeConstF(static_cast<float>(B[k].ConstU));
									FSsaLane ANeg = EmitCmp(ESsaCmpOp::Lt, A[k], ZeroL, false, false);
									R[k] = EmitSelect(ANeg, bIsMin ? BVal : A[k], EmitBin(MinMaxOp, A[k], BVal));
								}
								else if (bANonNegConst)
								{
									FSsaLane AVal = MakeConstF(static_cast<float>(A[k].ConstU));
									FSsaLane BNeg = EmitCmp(ESsaCmpOp::Lt, B[k], ZeroL, false, false);
									R[k] = EmitSelect(BNeg, bIsMin ? AVal : B[k], EmitBin(MinMaxOp, AVal, B[k]));
								}
								else
								{
									FSsaLane ANeg = EmitCmp(ESsaCmpOp::Lt, A[k], ZeroL, false, false);
									FSsaLane BNeg = EmitCmp(ESsaCmpOp::Lt, B[k], ZeroL, false, false);
									FSsaLane MM = EmitBin(MinMaxOp, A[k], B[k]);
									R[k] = EmitSelect(ANeg,
										EmitSelect(BNeg, MM, bIsMin ? B[k] : A[k]),
										EmitSelect(BNeg, bIsMin ? A[k] : B[k], MM));
								}
								R[k].bIsUint = true;
							}
						}
						WriteDst(CurState, Dst, R, false, Pred);
					}
					else if (Op == TEXT("ishr") && Inst.Args.Num() >= 3)
					{
						ReadOp(CurState, Inst.Args[1], true, A);
						ReadOp(CurState, Inst.Args[2], true, B);
						for (int32 k = 0; k < 4; ++k)
						{
							const uint32 Sh = B[k].bIsConst ? (B[k].ConstU & 31u) : 0u;
							if (A[k].bIsConst && B[k].bIsConst)
								R[k] = MakeConstU(static_cast<uint32>(static_cast<int32>(A[k].ConstU) >> Sh));
							else if (B[k].bIsConst && Sh <= 23u)
							{
								R[k] = (Sh == 0u) ? A[k] : EmitUnary(TEXT("Floor"), EmitBin(TEXT("Div"), A[k], MakeConstF(static_cast<float>(1u << Sh))));
								R[k].bIsUint = true;
							}
							else R[k] = A[k];
						}
						WriteDst(CurState, Dst, R, false, Pred);
					}
					else if (Op == TEXT("ubfe") && Inst.Args.Num() >= 4)
					{
						ReadOp(CurState, Inst.Args[1], true, A); // width
						ReadOp(CurState, Inst.Args[2], true, B); // offset
						ReadOp(CurState, Inst.Args[3], true, C); // src
						for (int32 k = 0; k < 4; ++k)
						{
							const uint32 W = A[k].bIsConst ? (A[k].ConstU & 31u) : 0u;
							const uint32 Off = B[k].bIsConst ? (B[k].ConstU & 31u) : 0u;
							if (A[k].bIsConst && B[k].bIsConst && C[k].bIsConst)
							{
								const uint32 Mask = (W == 0u) ? 0u : ((W == 32u) ? 0xFFFFFFFFu : ((1u << W) - 1u));
								R[k] = MakeConstU((W == 0u) ? 0u : ((C[k].ConstU >> Off) & Mask));
							}
							else if (A[k].bIsConst && B[k].bIsConst)
							{
								if (W == 0u) R[k] = MakeConstU(0u);
								else if (W + Off <= 24u)
								{
									FSsaLane Shifted = (Off == 0u) ? C[k] : EmitUnary(TEXT("Floor"), EmitBin(TEXT("Div"), C[k], MakeConstF(static_cast<float>(1u << Off))));
									R[k] = EmitUnary(TEXT("Floor"), EmitBin(TEXT("Fmod"), Shifted, MakeConstF(static_cast<float>(1u << W))));
									R[k].bIsUint = true;
								}
								else R[k] = C[k];
							}
							else R[k] = C[k];
						}
						WriteDst(CurState, Dst, R, false, Pred);
					}
					else if (Op == TEXT("bfi") && Inst.Args.Num() >= 5)
					{
						FSsaLane S3[4];
						ReadOp(CurState, Inst.Args[1], true, A); // width
						ReadOp(CurState, Inst.Args[2], true, B); // offset
						ReadOp(CurState, Inst.Args[3], true, C); // insert
						ReadOp(CurState, Inst.Args[4], true, S3); // base
						for (int32 k = 0; k < 4; ++k)
						{
							const uint32 W = A[k].bIsConst ? (A[k].ConstU & 31u) : 0u;
							const uint32 Off = B[k].bIsConst ? (B[k].ConstU & 31u) : 0u;
							if (A[k].bIsConst && B[k].bIsConst && C[k].bIsConst && S3[k].bIsConst)
							{
								if (W == 0u) R[k] = S3[k];
								else
								{
									const uint32 BM = ((W == 32u ? 0xFFFFFFFFu : ((1u << W) - 1u)) << Off);
									R[k] = MakeConstU(((C[k].ConstU << Off) & BM) | (S3[k].ConstU & ~BM));
								}
							}
							else if (A[k].bIsConst && B[k].bIsConst && W == 0u)
							{
								R[k] = S3[k];
							}
							else if (A[k].bIsConst && B[k].bIsConst && W + Off <= 24u)
							{
								const float POff = static_cast<float>(1u << Off);
								const float PW = static_cast<float>(1u << W);
								const float PTop = static_cast<float>(1u << (Off + W));
								FSsaLane Low = (Off == 0u) ? MakeConstF(0.0f) : EmitBin(TEXT("Fmod"), S3[k], MakeConstF(POff));
								FSsaLane Ins = EmitUnary(TEXT("Floor"), EmitBin(TEXT("Fmod"), C[k], MakeConstF(PW)));
								FSsaLane Mid = (Off == 0u) ? Ins : EmitBin(TEXT("Mul"), Ins, MakeConstF(POff));
								FSsaLane High = EmitBin(TEXT("Mul"), EmitUnary(TEXT("Floor"), EmitBin(TEXT("Div"), S3[k], MakeConstF(PTop))), MakeConstF(PTop));
								R[k] = EmitBin(TEXT("Add"), EmitBin(TEXT("Add"), Low, Mid), High);
								R[k].bIsUint = true;
							}
							else R[k] = S3[k];
						}
						WriteDst(CurState, Dst, R, false, Pred);
					}
				}
			};

			RunBlock(RunBlock, 0, Insts.Num(), State, nullptr);

			if (bVertexWpoMode)
			{
				bool bOkWpo = false;
				if (bVsCapturedFinalTwp)
				{
					EnsureVsBasics();
					FSsaLane Wpo3[3];
					bool bAllZeroConst = true;
					for (int32 c = 0; c < 3; ++c)
					{
						const FSsaLane& BaseC = (bVsIsUe57PlusGpuScene && !bVsUsesPreView) ? VsWorldPos[c] : VsTwp[c];
						Wpo3[c] = EmitBin(TEXT("Add"), VsCapturedFinalTwp[c], EmitUnary(TEXT("Neg"), BaseC));
						if (!(Wpo3[c].bIsConst && FMath::IsNearlyZero(Wpo3[c].ConstF, 1e-5f))) bAllZeroConst = false;
					}
					if (bAllZeroConst)
					{
						if (OutWasExactZero) *OutWasExactZero = true;
					}
					else
					{
						FExprPin WpoPin = CombinePins(CombinePins(EnsurePin(Wpo3[0]), EnsurePin(Wpo3[1])), EnsurePin(Wpo3[2]));
						if (WpoPin.IsValid())
						{
							EmitRoot(MP_WorldPositionOffset, WpoPin.Expr, WpoPin.OutputPin);
							bOkWpo = true;
						}
					}
				}
				RestoreVsState();
				return bOkWpo;
			}

			// Helper to pack scalar SSA lanes from an output register into a UE5 FExprPin
			auto GetOutLane = [&](const TCHAR* Reg, int32 Ci, bool& bOutWritten) -> FSsaLane
			{
				static const TCHAR Chars[4] = { TEXT('x'), TEXT('y'), TEXT('z'), TEXT('w') };
				bOutWritten = WrittenOutLanes.Contains(FString::Printf(TEXT("%s.%c"), Reg, Chars[Ci]));
				if (const TArray<FSsaLane>* Arr = State.Find(Reg); Arr && Arr->Num() == 4)
					return (*Arr)[Ci];
				return MakeConstF(0.0f);
			};
			auto GetOutVec3 = [&](const TCHAR* Reg) -> FExprPin
			{
				bool W0 = false, W1 = false, W2 = false;
				FSsaLane X = GetOutLane(Reg, 0, W0), Y = GetOutLane(Reg, 1, W1), Z = GetOutLane(Reg, 2, W2);
				if (!W0 && !W1 && !W2) return FExprPin();
				if (X.bIsBp && Y.bIsBp && Z.bIsBp) return FExprPin();
				return CombinePins(CombinePins(EnsurePin(X), EnsurePin(Y)), EnsurePin(Z));
			};
			auto GetOutScalar = [&](const TCHAR* Reg, int32 Ci) -> FExprPin
			{
				bool W = false;
				FSsaLane L = GetOutLane(Reg, Ci, W);
				if (!W || L.bIsBp) return FExprPin();
				return EnsurePin(L);
			};

			// Store o0/o0.xyz presence in RegValues so TranslateMaterialShader logging stays consistent
			FExprPin O0Xyz = GetOutVec3(TEXT("o0"));
			FExprPin O0W = GetOutScalar(TEXT("o0"), 3);
			if (O0Xyz.IsValid()) RegValues.Add(TEXT("o0.xyz"), O0Xyz);

			if (DiscardConds.Num() > 0 && Material->MaterialDomain != MD_DeferredDecal)
			{
				FSsaLane AnyDisc = DiscardConds[0];
				for (int32 di = 1; di < DiscardConds.Num(); ++di) AnyDisc = ReadBoolOr(AnyDisc, DiscardConds[di]);
				CapturedOpacityMaskPin = EnsurePin(EmitSelect(AnyDisc, MakeConstF(0.0f), MakeConstF(1.0f)));
			}

			if (bSuppressRootConnections) return O0Xyz.IsValid() || O0W.IsValid();

			const bool bIsUnlit = Material->GetShadingModels().HasShadingModel(MSM_Unlit);
			const bool bIsAddOrTrans =
				Material->BlendMode == BLEND_Additive ||
				Material->BlendMode == BLEND_Translucent ||
				Material->BlendMode == BLEND_AlphaComposite ||
				Material->BlendMode == BLEND_AlphaHoldout ||
				bIsUnlit;
			const EMaterialDomain Domain = Material->MaterialDomain;

			if (Domain == MD_LightFunction)
			{
				FExprPin Src = O0Xyz.IsValid() ? O0Xyz : GetOutScalar(TEXT("o0"), 0);
				if (Src.IsValid()) EmitRoot(MP_EmissiveColor, Src.Expr, Src.OutputPin);
			}
			else if (Domain == MD_Volume)
			{
				if (O0W.IsValid())
				{
					EmitRoot(MP_SubsurfaceColor, O0W.Expr, O0W.OutputPin);
					if (O0Xyz.IsValid())
					{
						UMaterialExpressionMax* SafeExt = Spawn<UMaterialExpressionMax>(1);
						UMaterialExpressionDivide* Albedo = Spawn<UMaterialExpressionDivide>(0);
						ConnectSmart(O0W.Expr, O0W.OutputPin, SafeExt, TEXT("A"));
						SafeExt->ConstB = 0.0001f;
						ConnectSmart(O0Xyz.Expr, O0Xyz.OutputPin, Albedo, TEXT("A"));
						ConnectSmart(SafeExt, TEXT(""), Albedo, TEXT("B"));
						EmitRoot(MP_BaseColor, Albedo, TEXT(""));
					}
				}
				else if (O0Xyz.IsValid()) EmitRoot(MP_BaseColor, O0Xyz.Expr, O0Xyz.OutputPin);
				FExprPin O1Xyz = GetOutVec3(TEXT("o1"));
				if (O1Xyz.IsValid()) EmitRoot(MP_EmissiveColor, O1Xyz.Expr, O1Xyz.OutputPin);
			}
			else if (Domain == MD_DeferredDecal)
			{
				if (O0Xyz.IsValid()) EmitRoot(MP_EmissiveColor, O0Xyz.Expr, O0Xyz.OutputPin);
				if (!bIsUnlit)
				{
					FExprPin BC = GetOutVec3(TEXT("o3"));
					const bool bFour = BC.IsValid();
					if (!bFour) BC = GetOutVec3(TEXT("o2"));
					if (BC.IsValid()) EmitRoot(MP_BaseColor, BC.Expr, BC.OutputPin);
					const TCHAR* Msr = bFour ? TEXT("o2") : TEXT("o1");
					if (FExprPin Mx = GetOutScalar(Msr, 0); Mx.IsValid()) EmitRoot(MP_Metallic, Mx.Expr, Mx.OutputPin);
					if (FExprPin My = GetOutScalar(Msr, 1); My.IsValid()) EmitRoot(MP_Specular, My.Expr, My.OutputPin);
					if (FExprPin Mz = GetOutScalar(Msr, 2); Mz.IsValid()) EmitRoot(MP_Roughness, Mz.Expr, Mz.OutputPin);
				}
				if (O0W.IsValid()) CapturedOpacityPin = O0W;
				CapturedOpacityMaskPin = FExprPin();
			}
			else if (Domain == MD_PostProcess || Domain == MD_UI)
			{
				if (Domain == MD_UI) Material->SetShadingModel(MSM_Unlit);
				if (O0Xyz.IsValid()) EmitRoot(MP_EmissiveColor, O0Xyz.Expr, O0Xyz.OutputPin);
				// Slate TSlateMaterialShaderPSDefault emits mov o0.w, 0 for BLEND_Additive; do not multiply EmissiveColor by 0.
				if (O0W.IsValid() && !(Domain == MD_UI && Material->BlendMode == BLEND_Additive)) CapturedOpacityPin = O0W;
				if (Domain == MD_UI && Material->BlendMode == BLEND_Opaque && CapturedOpacityPin.IsValid())
					Material->BlendMode = BLEND_Translucent;
			}
			else if (bIsRvtOutputShader)
			{
				bool bW0 = false, bW1 = false, bW2 = false, bWa = false;
				FSsaLane RvtBc0 = GetOutLane(TEXT("o0"), 0, bW0);
				FSsaLane RvtBc1 = GetOutLane(TEXT("o0"), 1, bW1);
				FSsaLane RvtBc2 = GetOutLane(TEXT("o0"), 2, bW2);
				FSsaLane RvtAlpha = GetOutLane(TEXT("o0"), 3, bWa);
				bool bWs = false, bWr = false, bWnx = false, bWny = false, bWnz = false;
				FSsaLane RvtSpec = GetOutLane(TEXT("o2"), 0, bWs);
				FSsaLane RvtRough = GetOutLane(TEXT("o2"), 1, bWr);
				FSsaLane RvtNormX = GetOutLane(TEXT("o1"), 0, bWnx);
				FSsaLane RvtNormY = GetOutLane(TEXT("o1"), 1, bWny);
				FSsaLane RvtNormZ = GetOutLane(TEXT("o2"), 2, bWnz);

				const bool bHasVarAlpha = bWa && !RvtAlpha.bIsBp && (!RvtAlpha.bIsConst || !FMath::IsNearlyEqual(RvtAlpha.ConstF, 1.0f, 1e-4f));
				if (bHasVarAlpha)
				{
					FSsaLane SafeAlpha = EmitBin(TEXT("Max"), RvtAlpha, MakeConstF(1e-4f));
					auto Unpremul = [&](FSsaLane& L) { if (!L.bIsBp) L = EmitBin(TEXT("Div"), L, SafeAlpha); };
					Unpremul(RvtBc0); Unpremul(RvtBc1); Unpremul(RvtBc2);
					Unpremul(RvtSpec); Unpremul(RvtRough);
					Unpremul(RvtNormX); Unpremul(RvtNormY); Unpremul(RvtNormZ);
				}

				FExprPin RvtBaseColorPin;
				if ((bW0 || bW1 || bW2) && !(RvtBc0.bIsBp && RvtBc1.bIsBp && RvtBc2.bIsBp))
				{
					RvtBaseColorPin = CombinePins(CombinePins(EnsurePin(RvtBc0), EnsurePin(RvtBc1)), EnsurePin(RvtBc2));
					EmitRoot(MP_BaseColor, RvtBaseColorPin.Expr, RvtBaseColorPin.OutputPin);
				}
				FExprPin RvtSpecPin;
				if (bWs && !RvtSpec.bIsBp)
				{
					RvtSpecPin = EnsurePin(RvtSpec);
					EmitRoot(MP_Specular, RvtSpecPin.Expr, RvtSpecPin.OutputPin);
				}
				FExprPin RvtRoughPin;
				if (bWr && !RvtRough.bIsBp)
				{
					RvtRoughPin = EnsurePin(RvtRough);
					EmitRoot(MP_Roughness, RvtRoughPin.Expr, RvtRoughPin.OutputPin);
				}
				FExprPin RvtWorldNormalPin;
				if ((bWnx || bWny) && bWnz && !RvtNormX.bIsBp && !RvtNormY.bIsBp && !RvtNormZ.bIsBp)
				{
					const FSsaLane ScaleN = MakeConstF(255.0f / 127.0f);
					const FSsaLane OffN = MakeConstF(-1.0f);
					FSsaLane WnX = EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), RvtNormX, ScaleN), OffN);
					FSsaLane WnY = EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), RvtNormY, ScaleN), OffN);
					FSsaLane WnZ = EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), RvtNormZ, ScaleN), OffN);
					RvtWorldNormalPin = CombinePins(CombinePins(EnsurePin(WnX), EnsurePin(WnY)), EnsurePin(WnZ));
					Material->bTangentSpaceNormal = false;
					EmitRoot(MP_Normal, RvtWorldNormalPin.Expr, RvtWorldNormalPin.OutputPin);
				}
#if !defined(UEXPLORER_HEADLESS)
				if (UMaterialExpressionRuntimeVirtualTextureOutput* RvtOut = Spawn<UMaterialExpressionRuntimeVirtualTextureOutput>(0))
				{
					if (RvtBaseColorPin.IsValid()) ConnectSmart(RvtBaseColorPin.Expr, RvtBaseColorPin.OutputPin, RvtOut, TEXT("BaseColor"));
					if (RvtSpecPin.IsValid()) ConnectSmart(RvtSpecPin.Expr, RvtSpecPin.OutputPin, RvtOut, TEXT("Specular"));
					if (RvtRoughPin.IsValid()) ConnectSmart(RvtRoughPin.Expr, RvtRoughPin.OutputPin, RvtOut, TEXT("Roughness"));
					if (RvtWorldNormalPin.IsValid()) ConnectSmart(RvtWorldNormalPin.Expr, RvtWorldNormalPin.OutputPin, RvtOut, TEXT("Normal"));
					if (bHasVarAlpha)
					{
						FExprPin AlphaPin = EnsurePin(RvtAlpha);
						ConnectSmart(AlphaPin.Expr, AlphaPin.OutputPin, RvtOut, TEXT("Opacity"));
					}
					if (UMaterialExpressionWorldPosition* Wp = Spawn<UMaterialExpressionWorldPosition>(1))
					{
						if (UMaterialExpressionComponentMask* WpZ = Spawn<UMaterialExpressionComponentMask>(1))
						{
							WpZ->R = 0; WpZ->G = 0; WpZ->B = 1; WpZ->A = 0;
							ConnectSmart(Wp, TEXT(""), WpZ, TEXT("Input"));
							ConnectSmart(WpZ, TEXT(""), RvtOut, TEXT("WorldHeight"));
						}
					}
				}
#endif
			}
			else if (bIsDeferredGBuffer && !bIsAddOrTrans)
			{
				if (FExprPin O3 = GetOutVec3(TEXT("o3")); O3.IsValid())
					EmitRoot(MP_BaseColor, O3.Expr, O3.OutputPin);
				if (O0Xyz.IsValid())
					EmitRoot(MP_EmissiveColor, O0Xyz.Expr, O0Xyz.OutputPin);
				if (FExprPin O1 = GetOutVec3(TEXT("o1")); O1.IsValid())
				{
					bool bTmp0 = false, bTmp1 = false, bTmp2 = false;
					FSsaLane RawO1Z = GetOutLane(TEXT("o1"), 2, bTmp2);
					// Skip raw GBuffer world-normal write when o1.z is UE 5.7/5.8's packed flag constant (0.000978),
					// otherwise UE5 re-normalizes (-0.2,-0.2,-0.998) and shifts o1.z from 0.0010 to 0.02..0.06!
					const bool bIsPackedFlagZ = RawO1Z.bIsConst && RawO1Z.ConstF >= 0.0f && RawO1Z.ConstF <= 0.002f;
					if (!bIsPackedFlagZ)
					{
						Material->bTangentSpaceNormal = false;
						FSsaLane N0 = EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), GetOutLane(TEXT("o1"), 0, bTmp0), MakeConstF(2.0f)), MakeConstF(-1.0f));
						FSsaLane N1 = EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), GetOutLane(TEXT("o1"), 1, bTmp1), MakeConstF(2.0f)), MakeConstF(-1.0f));
						FSsaLane N2 = EmitBin(TEXT("Add"), EmitBin(TEXT("Mul"), RawO1Z, MakeConstF(2.0f)), MakeConstF(-1.0f));
						FExprPin WorldN = CombinePins(CombinePins(EnsurePin(N0), EnsurePin(N1)), EnsurePin(N2));
						EmitRoot(MP_Normal, WorldN.Expr, WorldN.OutputPin);
					}
				}
				if (FExprPin O2X = GetOutScalar(TEXT("o2"), 0); O2X.IsValid()) EmitRoot(MP_Metallic, O2X.Expr, O2X.OutputPin);
				if (FExprPin O2Y = GetOutScalar(TEXT("o2"), 1); O2Y.IsValid()) EmitRoot(MP_Specular, O2Y.Expr, O2Y.OutputPin);
				if (FExprPin O2Z = GetOutScalar(TEXT("o2"), 2); O2Z.IsValid()) EmitRoot(MP_Roughness, O2Z.Expr, O2Z.OutputPin);
				if (FExprPin O2W = GetOutScalar(TEXT("o2"), 3); O2W.IsValid())
				{
					auto ConvertSsaO2W = [&](auto& Self, const FExprPin& InPin, int32& OutStaticId, bool& bOutDyn, bool bUnpacked) -> FExprPin
					{
						if (!InPin.IsValid()) return FExprPin();
						if (const UMaterialExpressionConstant* C = Cast<UMaterialExpressionConstant>(InPin.Expr))
						{
							float V = C->R;
							if (!bUnpacked && V <= 1.01f) V *= 255.0f;
							OutStaticId = FMath::Clamp(FMath::FloorToInt(V + 0.05f) & 0xF, 0, 11);
							bOutDyn = false;
							UMaterialExpressionShadingModel* SmN = Spawn<UMaterialExpressionShadingModel>(1);
							if (SmN) SmN->ShadingModel = static_cast<EMaterialShadingModel>(OutStaticId);
							return { SmN, TEXT(""), 1, 1, false };
						}
						if (const UMaterialExpressionMultiply* Mul = Cast<UMaterialExpressionMultiply>(InPin.Expr))
						{
							UMaterialExpression* Other = nullptr;
							if (const UMaterialExpressionConstant* CB = Cast<UMaterialExpressionConstant>(Mul->B.Expression); CB && FMath::IsNearlyEqual(CB->R, 1.0f / 255.0f, 1e-4f)) Other = Mul->A.Expression;
							else if (const UMaterialExpressionConstant* CA = Cast<UMaterialExpressionConstant>(Mul->A.Expression); CA && FMath::IsNearlyEqual(CA->R, 1.0f / 255.0f, 1e-4f)) Other = Mul->B.Expression;
							else if (Mul->A.Expression && !Mul->B.Expression && FMath::IsNearlyEqual(Mul->ConstB, 1.0f / 255.0f, 1e-4f)) Other = Mul->A.Expression;
							if (Other) return Self(Self, { Other, TEXT(""), 1, InPin.Depth + 1, false }, OutStaticId, bOutDyn, true);
						}
						if (const UMaterialExpressionAdd* AddN = Cast<UMaterialExpressionAdd>(InPin.Expr))
						{
							UMaterialExpression* Other = nullptr;
							if (const UMaterialExpressionConstant* CB = Cast<UMaterialExpressionConstant>(AddN->B.Expression); CB && (CB->R >= 15.0f || (bUnpacked && FMath::IsNearlyEqual(CB->R, 0.5f, 1e-3f)))) Other = AddN->A.Expression;
							else if (const UMaterialExpressionConstant* CA = Cast<UMaterialExpressionConstant>(AddN->A.Expression); CA && (CA->R >= 15.0f || (bUnpacked && FMath::IsNearlyEqual(CA->R, 0.5f, 1e-3f)))) Other = AddN->B.Expression;
							if (Other) return Self(Self, { Other, TEXT(""), 1, InPin.Depth + 1, false }, OutStaticId, bOutDyn, true);
						}
						if (const UMaterialExpressionIf* IfN = Cast<UMaterialExpressionIf>(InPin.Expr))
						{
							int32 S1 = 1, S2 = 1, S3 = 1; bool D1 = false, D2 = false, D3 = false;
							FExprPin Gt = IfN->AGreaterThanB.Expression ? Self(Self, { IfN->AGreaterThanB.Expression, TEXT(""), 1, InPin.Depth + 1, false }, S1, D1, bUnpacked) : FExprPin();
							FExprPin Eq = IfN->AEqualsB.Expression ? Self(Self, { IfN->AEqualsB.Expression, TEXT(""), 1, InPin.Depth + 1, false }, S2, D2, bUnpacked) : FExprPin();
							FExprPin Lt = IfN->ALessThanB.Expression ? Self(Self, { IfN->ALessThanB.Expression, TEXT(""), 1, InPin.Depth + 1, false }, S3, D3, bUnpacked) : FExprPin();
							if (Gt.IsValid() && Lt.IsValid())
							{
								if (!D1 && !D3 && S1 == S3 && (!Eq.IsValid() || (!D2 && S2 == S1))) { OutStaticId = S1; bOutDyn = false; return Gt; }
								bOutDyn = true;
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
					int32 StaticSmId = 1; bool bIsDynSm = false;
					FExprPin SmPin = ConvertSsaO2W(ConvertSsaO2W, O2W, StaticSmId, bIsDynSm, false);
					if (SmPin.IsValid() && !bCaptureRootPinsOnly)
					{
						if (bIsDynSm)
						{
#if !defined(UEXPLORER_HEADLESS)
							if (FProperty* SmProp = Material->GetClass()->FindPropertyByName(TEXT("ShadingModel")))
								SmProp->ImportText_Direct(TEXT("MSM_FromMaterialExpression"), SmProp->ContainerPtrToValuePtr<void>(Material), Material, PPF_None);
#else
							Material->SetShadingModel(MSM_FromMaterialExpression);
#endif
							EmitRoot(MP_ShadingModel, SmPin.Expr, SmPin.OutputPin);
							Material->RebuildShadingModelField();
						}
						else
						{
							if (Material->IsShadingModelFromMaterialExpression())
							{
#if !defined(UEXPLORER_HEADLESS)
								if (FProperty* SmProp = Material->GetClass()->FindPropertyByName(TEXT("ShadingModel")))
									SmProp->ImportText_Direct(TEXT("MSM_DefaultLit"), SmProp->ContainerPtrToValuePtr<void>(Material), Material, PPF_None);
#endif
							}
							Material->SetShadingModel(static_cast<EMaterialShadingModel>(StaticSmId));
							if (Material->IsShadingModelFromMaterialExpression()) EmitRoot(MP_ShadingModel, SmPin.Expr, SmPin.OutputPin);
							Material->RebuildShadingModelField();
						}
					}
				}
				auto SmTreeContains = [&](EMaterialShadingModel TargetSm) -> bool
				{
					if (Material->GetShadingModels().HasShadingModel(TargetSm)) return true;
					const FExpressionInput& SmRoot = Material->GetEditorOnlyData()->ShadingModelFromMaterialExpression;
					if (!SmRoot.Expression) return false;
					TArray<UMaterialExpression*> Q;
					TSet<UMaterialExpression*> Seen;
					Q.Add(SmRoot.Expression);
					Seen.Add(SmRoot.Expression);
					while (Q.Num() > 0)
					{
						UMaterialExpression* Cur = Q.Last();
						Q.Pop();
						if (const UMaterialExpressionShadingModel* SME = Cast<UMaterialExpressionShadingModel>(Cur))
							if (SME->ShadingModel == TargetSm) return true;
						for (FExpressionInputIterator It(Cur); It; ++It)
							if (It.Input && It.Input->Expression && !Seen.Contains(It.Input->Expression))
							{ Seen.Add(It.Input->Expression); Q.Add(It.Input->Expression); }
					}
					return false;
				};
				const bool bPureClearCoatFromTree =
					SmTreeContains(MSM_ClearCoat) &&
					!SmTreeContains(MSM_SubsurfaceProfile) &&
					!SmTreeContains(MSM_Subsurface) &&
					!SmTreeContains(MSM_TwoSidedFoliage) &&
					!SmTreeContains(MSM_Cloth) &&
					!SmTreeContains(MSM_Hair) &&
					!SmTreeContains(MSM_Eye);
				if (Material->GetShadingModels().HasShadingModel(MSM_ClearCoat) || bPureClearCoatFromTree)
				{
					if (FExprPin O5X = GetOutScalar(TEXT("o5"), 0); O5X.IsValid()) EmitRoot(MP_CustomData0, O5X.Expr, O5X.OutputPin);
					if (FExprPin O5Y = GetOutScalar(TEXT("o5"), 1); O5Y.IsValid()) EmitRoot(MP_CustomData1, O5Y.Expr, O5Y.OutputPin);
				}
				else if (Material->GetShadingModels().HasShadingModel(MSM_Hair))
				{
					if (FExprPin O5Z = GetOutScalar(TEXT("o5"), 2); O5Z.IsValid()) EmitRoot(MP_CustomData0, O5Z.Expr, O5Z.OutputPin);
				}
				else if (Material->GetShadingModels().HasShadingModel(MSM_Cloth))
				{
					FExprPin O5Xyz = GetOutVec3(TEXT("o5"));
					if (O5Xyz.IsValid())
					{
						UMaterialExpressionMultiply* Sq = Spawn<UMaterialExpressionMultiply>(FMath::Max(0, O5Xyz.Depth - 1));
						ConnectSmart(O5Xyz.Expr, O5Xyz.OutputPin, Sq, TEXT("A"));
						ConnectSmart(O5Xyz.Expr, O5Xyz.OutputPin, Sq, TEXT("B"));
						EmitRoot(MP_SubsurfaceColor, Sq, TEXT(""));
					}
					if (FExprPin O5W = GetOutScalar(TEXT("o5"), 3); O5W.IsValid()) EmitRoot(MP_CustomData0, O5W.Expr, O5W.OutputPin);
				}
				else if (Material->GetShadingModels().HasShadingModel(MSM_Eye))
				{
					if (FExprPin O5W = GetOutScalar(TEXT("o5"), 3); O5W.IsValid())
					{
						UMaterialExpressionOneMinus* Om = Spawn<UMaterialExpressionOneMinus>(FMath::Max(0, O5W.Depth - 1));
						ConnectSmart(O5W.Expr, O5W.OutputPin, Om, TEXT(""));
						EmitRoot(MP_CustomData0, Om, TEXT(""));
					}
				}
				else if (Material->GetShadingModels().HasShadingModel(MSM_SubsurfaceProfile))
				{
					if (FExprPin O5W = GetOutScalar(TEXT("o5"), 3); O5W.IsValid())
					{
						const UMaterialExpressionConstant* Cw = Cast<UMaterialExpressionConstant>(O5W.Expr);
						if (!Cw || !FMath::IsNearlyEqual(Cw->R, 1.0f, 1e-4f))
							EmitRoot(MP_Opacity, O5W.Expr, O5W.OutputPin);
					}
				}
				else
				{
					FExprPin O5Xyz = GetOutVec3(TEXT("o5"));
					if (O5Xyz.IsValid())
					{
						UMaterialExpressionMultiply* Sq = Spawn<UMaterialExpressionMultiply>(FMath::Max(0, O5Xyz.Depth - 1));
						ConnectSmart(O5Xyz.Expr, O5Xyz.OutputPin, Sq, TEXT("A"));
						ConnectSmart(O5Xyz.Expr, O5Xyz.OutputPin, Sq, TEXT("B"));
						EmitRoot(MP_SubsurfaceColor, Sq, TEXT(""));
					}
					if (FExprPin O5W = GetOutScalar(TEXT("o5"), 3); O5W.IsValid())
					{
						const UMaterialExpressionConstant* Cw = Cast<UMaterialExpressionConstant>(O5W.Expr);
						if (!Cw || !FMath::IsNearlyEqual(Cw->R, 1.0f, 1e-4f))
							EmitRoot(MP_Opacity, O5W.Expr, O5W.OutputPin);
					}
				}
			}
			else
			{
				if (O0Xyz.IsValid())
				{
					// Single-RT (o0-only, no o1/o3) shaders write final SceneColor/Emissive into o0 (e.g. UE4.19 forward/SSS-profile TBasePassPS).
					// 2-RT (o0+o1) shaders (e.g. UE4.17 normal+roughness) must not route o0 into EmissiveColor.
					const bool bHasO1 = WrittenOutLanes.Contains(TEXT("o1.x")) || WrittenOutLanes.Contains(TEXT("o1.y")) || WrittenOutLanes.Contains(TEXT("o1.z"));
					EmitRoot((bIsAddOrTrans || Domain == MD_PostProcess || !bHasO1) ? MP_EmissiveColor : MP_BaseColor, O0Xyz.Expr, O0Xyz.OutputPin);
					if (bIsUnlit && Domain != MD_PostProcess)
						EmitRoot(MP_BaseColor, O0Xyz.Expr, O0Xyz.OutputPin);
					else if (bHasTransBaseColor && bIsAddOrTrans && !bIsUnlit && Domain == MD_Surface)
					{
						FExprPin TransBcPin = CombinePins(CombinePins(EnsurePin(TransBaseColor[0]), EnsurePin(TransBaseColor[1])), EnsurePin(TransBaseColor[2]));
						if (TransBcPin.IsValid())
							EmitRoot(MP_BaseColor, TransBcPin.Expr, TransBcPin.OutputPin);
					}
				}
				if (O0W.IsValid() && (Material->BlendMode == BLEND_Translucent || Material->BlendMode == BLEND_AlphaComposite || Material->BlendMode == BLEND_AlphaHoldout))
					CapturedOpacityPin = O0W;
			}

			if (CapturedOpacityPin.IsValid() && Material->BlendMode != BLEND_Opaque && Material->BlendMode != BLEND_Masked &&
			    (Material->BlendMode != BLEND_Additive || Domain == MD_UI))
				EmitRoot(MP_Opacity, CapturedOpacityPin.Expr, CapturedOpacityPin.OutputPin);
			if (CapturedOpacityMaskPin.IsValid() && Material->BlendMode == BLEND_Masked)
				EmitRoot(MP_OpacityMask, CapturedOpacityMaskPin.Expr, CapturedOpacityMaskPin.OutputPin);

			return NodeCounter > 0;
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

	static int32 InferInputChannels(const FExpressionInput& In, int32 Depth = 0);

	/** Replace raw math subgraphs with native UE Engine Material Functions / high-level expressions
	 *  (FlattenNormal, Desaturation, Panner, CheapContrast) so translated graphs are cleaner and more 1:1. */
	static int32 CollapseEngineMaterialFunctions(UMaterial* Mat)
	{
		if (!Mat || !Mat->GetEditorOnlyData()) return 0;

		auto ReplaceAllUsesWithInput = [&](UMaterialExpression* OldExpr, const FExpressionInput& NewIn)
		{
			UMaterialExpression* NewExpr = NewIn.Expression;
			if (!OldExpr || !NewExpr || OldExpr == NewExpr) return;
			// Cycle safety: never replace OldExpr with a node that already depends on OldExpr.
			{
				TArray<UMaterialExpression*> Q;
				TSet<UMaterialExpression*> Seen;
				Q.Add(NewExpr);
				Seen.Add(NewExpr);
				while (Q.Num() > 0)
				{
					UMaterialExpression* Cur = Q.Last();
					Q.Pop();
					for (FExpressionInputIterator It(Cur); It; ++It)
					{
						UMaterialExpression* Dep = It.Input ? It.Input->Expression : nullptr;
						if (!Dep) continue;
						if (Dep == OldExpr) return;
						if (!Seen.Contains(Dep)) { Seen.Add(Dep); Q.Add(Dep); }
					}
				}
			}
			// Mask safety: if NewIn already carries a mask, bail if any consumer also masks OldExpr.
			TArray<FRootOutputSlot> Slots;
			CollectRootOutputSlots(Mat, Slots);
			if (NewIn.Mask)
			{
				for (UMaterialExpression* E : Mat->GetExpressions())
				{
					if (!E || E == NewExpr) continue;
					for (FExpressionInputIterator It(E); It; ++It)
						if (It.Input && It.Input->Expression == OldExpr && It.Input->Mask) return;
				}
				for (const FRootOutputSlot& S : Slots)
					if (S.Input && S.Input->Expression == OldExpr && S.Input->Mask) return;
			}
			for (UMaterialExpression* E : Mat->GetExpressions())
			{
				if (!E || E == NewExpr) continue;
				for (FExpressionInputIterator It(E); It; ++It)
				{
					if (It.Input && It.Input->Expression == OldExpr)
					{
						It.Input->Expression  = NewExpr;
						It.Input->OutputIndex = NewIn.OutputIndex;
						if (NewIn.Mask)
						{
							It.Input->Mask  = NewIn.Mask;
							It.Input->MaskR = NewIn.MaskR;
							It.Input->MaskG = NewIn.MaskG;
							It.Input->MaskB = NewIn.MaskB;
							It.Input->MaskA = NewIn.MaskA;
						}
					}
				}
			}
			for (const FRootOutputSlot& S : Slots)
			{
				if (S.Input && S.Input->Expression == OldExpr)
				{
					S.Input->Expression  = NewExpr;
					S.Input->OutputIndex = NewIn.OutputIndex;
					if (NewIn.Mask)
					{
						S.Input->Mask  = NewIn.Mask;
						S.Input->MaskR = NewIn.MaskR;
						S.Input->MaskG = NewIn.MaskG;
						S.Input->MaskB = NewIn.MaskB;
						S.Input->MaskA = NewIn.MaskA;
					}
				}
			}
		};

		auto ReplaceAllUsesOf = [&](UMaterialExpression* OldExpr, UMaterialExpression* NewExpr)
		{
			FExpressionInput Tmp;
			Tmp.Expression = NewExpr;
			Tmp.OutputIndex = 0;
			Tmp.Mask = 0;
			ReplaceAllUsesWithInput(OldExpr, Tmp);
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

		auto CopyInputOrConst = [&](const FExpressionInput& Src, float SrcConst, FExpressionInput& Dst, float& DstConst)
		{
			if (Src.Expression) CopyInput(Src, Dst);
			else { Dst.Expression = nullptr; Dst.OutputIndex = 0; Dst.Mask = 0; DstConst = SrcConst; }
		};

		auto MakeConstNode = [&](float Val) -> UMaterialExpressionConstant*
		{
			UMaterialExpressionConstant* C = NewObject<UMaterialExpressionConstant>(Mat);
			if (C) { C->R = Val; Mat->GetExpressionCollection().AddExpression(C); }
			return C;
		};

		auto MakeConstVec = [&](const TArray<float>& Vals) -> UMaterialExpression*
		{
			if (Vals.Num() == 1) return MakeConstNode(Vals[0]);
			if (Vals.Num() == 2)
			{
				auto* C2 = NewObject<UMaterialExpressionConstant2Vector>(Mat);
				if (C2) { C2->R = Vals[0]; C2->G = Vals[1]; Mat->GetExpressionCollection().AddExpression(C2); }
				return C2;
			}
			if (Vals.Num() == 3)
			{
				auto* C3 = NewObject<UMaterialExpressionConstant3Vector>(Mat);
				if (C3) { C3->Constant = FLinearColor(Vals[0], Vals[1], Vals[2], 0.0f); Mat->GetExpressionCollection().AddExpression(C3); }
				return C3;
			}
			auto* C4 = NewObject<UMaterialExpressionConstant4Vector>(Mat);
			if (C4) { C4->Constant = FLinearColor(Vals[0], Vals[1], Vals[2], Vals[3]); Mat->GetExpressionCollection().AddExpression(C4); }
			return C4;
		};

		auto MakeMaskNode = [&](const FExpressionInput& Src, uint32 R, uint32 G, uint32 B, uint32 A) -> UMaterialExpressionComponentMask*
		{
			auto* M = NewObject<UMaterialExpressionComponentMask>(Mat);
			if (M)
			{
				Mat->GetExpressionCollection().AddExpression(M);
				CopyInput(Src, M->Input);
				M->R = R; M->G = G; M->B = B; M->A = A;
			}
			return M;
		};

		auto SameInputRef = [](const FExpressionInput& A, const FExpressionInput& B) -> bool
		{
			return A.Expression == B.Expression && A.OutputIndex == B.OutputIndex &&
			       A.Mask == B.Mask &&
			       (!A.Mask || (A.MaskR == B.MaskR && A.MaskG == B.MaskG && A.MaskB == B.MaskB && A.MaskA == B.MaskA));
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
			if (const UMaterialExpressionComponentMask* M = Cast<UMaterialExpressionComponentMask>(E))
			{
				if ((M->R + M->G + M->B + M->A) != 1 || !M->Input.Expression) return false;
				const int32 Ax = M->R ? 0 : (M->G ? 1 : (M->B ? 2 : 3));
				if (const UMaterialExpressionConstant2Vector* C2 = Cast<UMaterialExpressionConstant2Vector>(M->Input.Expression))
				{
					OutVal = (Ax == 0) ? C2->R : (Ax == 1 ? C2->G : 0.0f);
					return true;
				}
				if (const UMaterialExpressionConstant3Vector* C3 = Cast<UMaterialExpressionConstant3Vector>(M->Input.Expression))
				{
					OutVal = (Ax == 0) ? C3->Constant.R : (Ax == 1 ? C3->Constant.G : (Ax == 2 ? C3->Constant.B : 0.0f));
					return true;
				}
				if (const UMaterialExpressionConstant4Vector* C4 = Cast<UMaterialExpressionConstant4Vector>(M->Input.Expression))
				{
					OutVal = (Ax == 0) ? C4->Constant.R : (Ax == 1 ? C4->Constant.G : (Ax == 2 ? C4->Constant.B : C4->Constant.A));
					return true;
				}
			}
			return false;
		};

		auto GetInlineOrConst = [&](const FExpressionInput& In, float InlineConst, float& OutVal) -> bool
		{
			if (!In.Expression) { OutVal = InlineConst; return true; }
			return GetConstScalar(In.Expression, OutVal);
		};

		auto UnwrapMaskToTexCoord = [](UMaterialExpression* E) -> UMaterialExpressionTextureCoordinate*
		{
			if (UMaterialExpressionTextureCoordinate* TC = Cast<UMaterialExpressionTextureCoordinate>(E)) return TC;
			if (UMaterialExpressionComponentMask* Mask = Cast<UMaterialExpressionComponentMask>(E))
			{
				if ((Mask->R + Mask->G + Mask->B + Mask->A) == 2)
					return Cast<UMaterialExpressionTextureCoordinate>(Mask->Input.Expression);
			}
			return nullptr;
		};

		auto ExtractMaskedAxis = [](const FExpressionInput& In, FExpressionInput& OutBase, int32& OutAxis) -> bool
		{
			if (!In.Expression) return false;
			if (const UMaterialExpressionComponentMask* M = Cast<UMaterialExpressionComponentMask>(In.Expression))
			{
				if ((M->R + M->G + M->B + M->A) != 1 || !M->Input.Expression) return false;
				if (In.Mask && (In.MaskR + In.MaskG + In.MaskB + In.MaskA) != 1) return false;
				OutAxis = M->R ? 0 : (M->G ? 1 : (M->B ? 2 : 3));
				OutBase = M->Input;
				return true;
			}
			if (In.Mask && (In.MaskR + In.MaskG + In.MaskB + In.MaskA) == 1)
			{
				OutAxis = In.MaskR ? 0 : (In.MaskG ? 1 : (In.MaskB ? 2 : 3));
				OutBase = In;
				OutBase.Mask = 0;
				OutBase.MaskR = OutBase.MaskG = OutBase.MaskB = OutBase.MaskA = 0;
				return true;
			}
			return false;
		};

		auto ExtractNegatedOperand = [&](UMaterialExpression* Cand, FExpressionInput& OutInner) -> bool
		{
			if (UMaterialExpressionMultiply* Mul = Cast<UMaterialExpressionMultiply>(Cand))
			{
				float V = 0.0f;
				if (Mul->A.Expression && GetInlineOrConst(Mul->B, Mul->ConstB, V) && FMath::IsNearlyEqual(V, -1.0f, 0.001f))
				{
					OutInner = Mul->A;
					return true;
				}
				if (Mul->B.Expression && GetInlineOrConst(Mul->A, Mul->ConstA, V) && FMath::IsNearlyEqual(V, -1.0f, 0.001f))
				{
					OutInner = Mul->B;
					return true;
				}
			}
			if (UMaterialExpressionSubtract* Sub = Cast<UMaterialExpressionSubtract>(Cand))
			{
				float V = 0.0f;
				if (Sub->B.Expression && GetInlineOrConst(Sub->A, Sub->ConstA, V) && FMath::IsNearlyZero(V, 1e-5f))
				{
					OutInner = Sub->B;
					return true;
				}
			}
			return false;
		};

		auto IsPosOneConst = [&](const FExpressionInput& In, float InlineConst) -> bool
		{
			if (!In.Expression) return FMath::IsNearlyEqual(InlineConst, 1.0f, 0.001f);
			const UMaterialExpression* C = In.Expression;
			if (const UMaterialExpressionConstant* C1 = Cast<UMaterialExpressionConstant>(C))
				return FMath::IsNearlyEqual(C1->R, 1.0f, 0.001f);
			if (const UMaterialExpressionConstant2Vector* C2 = Cast<UMaterialExpressionConstant2Vector>(C))
				return FMath::IsNearlyEqual(C2->R, 1.0f, 0.001f) && FMath::IsNearlyEqual(C2->G, 1.0f, 0.001f);
			if (const UMaterialExpressionConstant3Vector* C3 = Cast<UMaterialExpressionConstant3Vector>(C))
				return FMath::IsNearlyEqual(C3->Constant.R, 1.0f, 0.001f) && FMath::IsNearlyEqual(C3->Constant.G, 1.0f, 0.001f) && FMath::IsNearlyEqual(C3->Constant.B, 1.0f, 0.001f);
			return false;
		};

		auto AllConsumersAreWrapTexSample = [&](UMaterialExpression* Target) -> bool
		{
			if (!Target) return false;
			int32 ConsumerCount = 0;
			TArray<FRootOutputSlot> Slots;
			CollectRootOutputSlots(Mat, Slots);
			for (const FRootOutputSlot& S : Slots)
				if (S.Input && S.Input->Expression == Target) return false;
			for (UMaterialExpression* E : Mat->GetExpressions())
			{
				if (!E || E == Target) continue;
				for (FExpressionInputIterator It(E); It; ++It)
				{
					if (!It.Input || It.Input->Expression != Target) continue;
					++ConsumerCount;
					UMaterialExpressionTextureSample* Tex = Cast<UMaterialExpressionTextureSample>(E);
					if (!Tex || Tex->Coordinates.Expression != Target) return false;
					if (Tex->SamplerSource == SSM_Clamp_WorldGroupSettings) return false;
				}
			}
			return ConsumerCount > 0;
		};

		auto FlattenAppendScalars = [&](UMaterialExpression* Root, TArray<FExpressionInput>& OutLanes) -> bool
		{
			auto* App = Cast<UMaterialExpressionAppendVector>(Root);
			if (!App || !App->A.Expression || !App->B.Expression) return false;
			TArray<FExpressionInput> Stack;
			Stack.Add(App->B);
			Stack.Add(App->A);
			while (Stack.Num() > 0)
			{
				const FExpressionInput In = Stack.Last();
				Stack.Pop();
				if (!In.Expression || OutLanes.Num() >= 4) return false;
				if (!In.Mask)
				{
					if (auto* SubApp = Cast<UMaterialExpressionAppendVector>(In.Expression))
					{
						if (SubApp->A.Expression && SubApp->B.Expression)
						{
							Stack.Add(SubApp->B);
							Stack.Add(SubApp->A);
							continue;
						}
					}
				}
				if (InferInputChannels(In) != 1) return false;
				OutLanes.Add(In);
			}
			return OutLanes.Num() >= 2 && OutLanes.Num() <= 4;
		};

		auto GatherVecSource = [&](const TArray<FExpressionInput>& Lanes, const TArray<float>& InlineConsts, bool& OutIsConstVec, TArray<float>& OutConsts, bool& OutIsSplatExpr, FExpressionInput& OutBase) -> bool
		{
			const int32 N = Lanes.Num();
			if (N < 2 || N > 4) return false;
			// 1. All constant?
			OutConsts.Reset();
			bool bAllConst = true;
			for (int32 k = 0; k < N; ++k)
			{
				float V = 0.0f;
				if (!GetInlineOrConst(Lanes[k], InlineConsts[k], V)) { bAllConst = false; break; }
				OutConsts.Add(V);
			}
			if (bAllConst) { OutIsConstVec = true; OutIsSplatExpr = false; return true; }
			OutIsConstVec = false;

			// 2. All same scalar expression?
			if (Lanes[0].Expression)
			{
				bool bAllSame = true;
				for (int32 k = 1; k < N; ++k)
				{
					if (!Lanes[k].Expression || !SameInputRef(Lanes[0], Lanes[k])) { bAllSame = false; break; }
				}
				if (bAllSame) { OutIsSplatExpr = true; OutBase = Lanes[0]; return true; }
			}
			OutIsSplatExpr = false;

			// 3. Sequential masked axes 0..N-1 from the same base vector?
			FExpressionInput FirstBase;
			int32 FirstAxis = -1;
			if (!ExtractMaskedAxis(Lanes[0], FirstBase, FirstAxis) || FirstAxis != 0) return false;
			const int32 BaseCh = InferInputChannels(FirstBase);
			if (BaseCh < N) return false;
			for (int32 k = 1; k < N; ++k)
			{
				FExpressionInput B;
				int32 Ax = -1;
				if (!ExtractMaskedAxis(Lanes[k], B, Ax) || Ax != k || !SameInputRef(FirstBase, B))
					return false;
			}
			OutBase = FirstBase;
			return true;
		};

		auto ConnectGathered = [&](bool bIsConst, const TArray<float>& Consts, bool bIsSplat, const FExpressionInput& Base, int32 NeededCh, FExpressionInput& Dst, float& DstConst)
		{
			if (bIsConst)
			{
				bool bUniform = true;
				for (int32 k = 1; k < Consts.Num(); ++k)
					if (!FMath::IsNearlyEqual(Consts[0], Consts[k], 1e-6f)) { bUniform = false; break; }
				if (bUniform)
				{
					Dst.Expression = nullptr; Dst.OutputIndex = 0; Dst.Mask = 0; DstConst = Consts[0];
				}
				else
				{
					Dst.Connect(0, MakeConstVec(Consts)); Dst.Mask = 0;
				}
				return;
			}
			if (bIsSplat || InferInputChannels(Base) == NeededCh)
			{
				CopyInput(Base, Dst);
			}
			else
			{
				auto* M = MakeMaskNode(Base, 1, NeededCh >= 2 ? 1 : 0, NeededCh >= 3 ? 1 : 0, NeededCh >= 4 ? 1 : 0);
				Dst.Connect(0, M); Dst.Mask = 0;
			}
		};

		auto ExtractDotSelfVec = [&](UMaterialExpression* Cand, FExpressionInput& OutVec) -> bool
		{
			auto* Dot = Cast<UMaterialExpressionDotProduct>(Cand);
			if (!Dot || !Dot->A.Expression || !Dot->B.Expression) return false;
			if (!SameInputRef(Dot->A, Dot->B)) return false;
			OutVec = Dot->A;
			return true;
		};

		auto UnwrapNormDot = [&](UMaterialExpression* Cand, FExpressionInput& OutVec) -> bool
		{
			if (ExtractDotSelfVec(Cand, OutVec)) return true;
			if (auto* MaxN = Cast<UMaterialExpressionMax>(Cand))
			{
				float Eps = 0.0f;
				if (MaxN->A.Expression && GetInlineOrConst(MaxN->B, MaxN->ConstB, Eps) && Eps > 0.0f && Eps <= 1e-4f)
					return ExtractDotSelfVec(MaxN->A.Expression, OutVec);
				if (MaxN->B.Expression && GetInlineOrConst(MaxN->A, MaxN->ConstA, Eps) && Eps > 0.0f && Eps <= 1e-4f)
					return ExtractDotSelfVec(MaxN->B.Expression, OutVec);
			}
			return false;
		};

		auto ExtractRsqOfDotSelf = [&](UMaterialExpression* Cand, FExpressionInput& OutVec) -> bool
		{
			if (auto* Div = Cast<UMaterialExpressionDivide>(Cand))
			{
				float Num = 0.0f;
				if (GetInlineOrConst(Div->A, Div->ConstA, Num) && FMath::IsNearlyEqual(Num, 1.0f, 1e-4f))
				{
					if (auto* Sqrt = Cast<UMaterialExpressionSquareRoot>(Div->B.Expression))
						return UnwrapNormDot(Sqrt->Input.Expression, OutVec);
				}
			}
			if (auto* Pow = Cast<UMaterialExpressionPower>(Cand))
			{
				float Exp = 0.0f;
				if (GetInlineOrConst(Pow->Exponent, Pow->ConstExponent, Exp) && FMath::IsNearlyEqual(Exp, -0.5f, 1e-4f))
					return UnwrapNormDot(Pow->Base.Expression, OutVec);
			}
			return false;
		};

		auto MatchBinaryOp = [](UMaterialExpression* E, int32& OutKind, FExpressionInput*& OutA, float*& OutCA, FExpressionInput*& OutB, float*& OutCB) -> bool
		{
			if (auto* N = Cast<UMaterialExpressionAdd>(E))      { OutKind = 0; OutA = &N->A; OutCA = &N->ConstA; OutB = &N->B; OutCB = &N->ConstB; return true; }
			if (auto* N = Cast<UMaterialExpressionSubtract>(E)) { OutKind = 1; OutA = &N->A; OutCA = &N->ConstA; OutB = &N->B; OutCB = &N->ConstB; return true; }
			if (auto* N = Cast<UMaterialExpressionMultiply>(E)) { OutKind = 2; OutA = &N->A; OutCA = &N->ConstA; OutB = &N->B; OutCB = &N->ConstB; return true; }
			if (auto* N = Cast<UMaterialExpressionDivide>(E))   { OutKind = 3; OutA = &N->A; OutCA = &N->ConstA; OutB = &N->B; OutCB = &N->ConstB; return true; }
			if (auto* N = Cast<UMaterialExpressionMin>(E))      { OutKind = 4; OutA = &N->A; OutCA = &N->ConstA; OutB = &N->B; OutCB = &N->ConstB; return true; }
			if (auto* N = Cast<UMaterialExpressionMax>(E))      { OutKind = 5; OutA = &N->A; OutCA = &N->ConstA; OutB = &N->B; OutCB = &N->ConstB; return true; }
			return false;
		};

		auto DecomposeTimeTerm = [&](const FExpressionInput& In, UMaterialExpressionTime*& OutTime, FExpressionInput& OutSpeed, float& OutSpeedConst, bool& OutSpeedIsConst, bool& OutHasFrac) -> bool
		{
			if (!In.Expression) return false;
			OutHasFrac = false;
			OutSpeedIsConst = false;
			OutSpeedConst = 1.0f;
			OutTime = nullptr;
			UMaterialExpression* Cur = In.Expression;
			int32 SelectedMaskAx = -1;
			if (auto* M = Cast<UMaterialExpressionComponentMask>(Cur))
			{
				if ((M->R + M->G + M->B + M->A) != 1 || !M->Input.Expression) return false;
				SelectedMaskAx = M->R ? 0 : (M->G ? 1 : (M->B ? 2 : 3));
				Cur = M->Input.Expression;
			}
			if (auto* F = Cast<UMaterialExpressionFrac>(Cur))
			{
				if (!F->Input.Expression) return false;
				OutHasFrac = true;
				Cur = F->Input.Expression;
			}
			if (auto* M = Cast<UMaterialExpressionComponentMask>(Cur))
			{
				if ((M->R + M->G + M->B + M->A) != 1 || !M->Input.Expression) return false;
				if (SelectedMaskAx < 0) SelectedMaskAx = M->R ? 0 : (M->G ? 1 : (M->B ? 2 : 3));
				Cur = M->Input.Expression;
			}
			if (auto* T = Cast<UMaterialExpressionTime>(Cur))
			{
				OutTime = T;
				OutSpeedIsConst = true;
				OutSpeedConst = 1.0f;
				return true;
			}
			if (auto* Mul = Cast<UMaterialExpressionMultiply>(Cur))
			{
				UMaterialExpressionTime* T = Cast<UMaterialExpressionTime>(Mul->A.Expression);
				const FExpressionInput* SpIn = &Mul->B;
				float SpC = Mul->ConstB;
				if (!T)
				{
					T = Cast<UMaterialExpressionTime>(Mul->B.Expression);
					SpIn = &Mul->A;
					SpC = Mul->ConstA;
				}
				if (!T) return false;
				if (SpIn->Expression && InferInputChannels(*SpIn) != 1)
				{
					if (SelectedMaskAx < 0) return false;
					// Extract single component of constant vector speed
					if (const auto* C2 = Cast<UMaterialExpressionConstant2Vector>(SpIn->Expression))
					{
						OutSpeedConst = (SelectedMaskAx == 0) ? C2->R : C2->G;
						OutSpeedIsConst = true;
					}
					else if (const auto* C4 = Cast<UMaterialExpressionConstant4Vector>(SpIn->Expression))
					{
						OutSpeedConst = SelectedMaskAx == 0 ? C4->Constant.R : (SelectedMaskAx == 1 ? C4->Constant.G : (SelectedMaskAx == 2 ? C4->Constant.B : C4->Constant.A));
						OutSpeedIsConst = true;
					}
					else
					{
						auto* MSp = MakeMaskNode(*SpIn, SelectedMaskAx == 0, SelectedMaskAx == 1, SelectedMaskAx == 2, SelectedMaskAx == 3);
						OutSpeed.Connect(0, MSp); OutSpeed.Mask = 0;
						OutSpeedIsConst = false;
					}
					OutTime = T;
					return true;
				}
				float V = 0.0f;
				if (GetInlineOrConst(*SpIn, SpC, V))
				{
					OutSpeedIsConst = true;
					OutSpeedConst = V;
				}
				else
				{
					CopyInput(*SpIn, OutSpeed);
					OutSpeedIsConst = false;
				}
				OutTime = T;
				return true;
			}
			return false;
		};

		struct FPanLane
		{
			bool bHasTime = false;
			bool bHasFrac = false;
			bool bHasCoord = false;
			float ConstCoord = 0.0f;
			FExpressionInput Coord;
			bool bSpeedIsConst = true;
			float SpeedConst = 0.0f;
			FExpressionInput Speed;
			UMaterialExpressionTime* TimeNode = nullptr;
		};

		auto MakeCamRelWpCheck = [](UMaterialExpression* Cand) -> bool
		{
			if (const auto* WP = Cast<UMaterialExpressionWorldPosition>(Cand))
				return WP->WorldPositionShaderOffset == WPT_CameraRelative || WP->WorldPositionShaderOffset == WPT_CameraRelativeNoOffsets;
			return false;
		};

		auto DecomposePanLane = [&](const FExpressionInput& LaneIn, FPanLane& Out) -> bool
		{
			Out = FPanLane();
			if (!LaneIn.Expression) return false;
			// Pure time term (e.g. Time, Frac(Time*s), Mul(Time, s))
			if (DecomposeTimeTerm(LaneIn, Out.TimeNode, Out.Speed, Out.SpeedConst, Out.bSpeedIsConst, Out.bHasFrac))
			{
				Out.bHasTime = true;
				Out.bHasCoord = false;
				Out.ConstCoord = 0.0f;
				return true;
			}
			// Peel one TimeTerm from nested Add trees up to depth 3 (e.g. Add(base, Add(offset, Frac(Time*s))))
			TArray<FExpressionInput> AddTerms;
			bool bFoundTime = false;
			auto CollectNonTime = [&](const FExpressionInput& RootIn)
			{
				TArray<FExpressionInput> Work;
				Work.Add(RootIn);
				int32 Expanded = 0;
				while (Work.Num() > 0)
				{
					const FExpressionInput CurIn = Work.Last();
					Work.Pop();
					UMaterialExpression* Cur = CurIn.Expression;
					if (!Cur) continue;
					if (!bFoundTime)
					{
						UMaterialExpressionTime* Tn = nullptr;
						FExpressionInput Sp; float SpC = 0.0f; bool bSpC = false, bHf = false;
						if (DecomposeTimeTerm(CurIn, Tn, Sp, SpC, bSpC, bHf))
						{
							bFoundTime = true;
							Out.bHasTime = true;
							Out.TimeNode = Tn;
							Out.Speed = Sp;
							Out.SpeedConst = SpC;
							Out.bSpeedIsConst = bSpC;
							Out.bHasFrac = bHf;
							continue;
						}
					}
					if (auto* Add = Cast<UMaterialExpressionAdd>(Cur); Add && !CurIn.Mask && Expanded < 4)
					{
						++Expanded;
						if (Add->A.Expression && Add->B.Expression)
						{
							Work.Add(Add->B);
							Work.Add(Add->A);
							continue;
						}
						if (Add->A.Expression && !Add->B.Expression)
						{
							Work.Add(Add->A);
							if (!FMath::IsNearlyZero(Add->ConstB, 1e-6f))
							{
								FExpressionInput Cin; Cin.Connect(0, MakeConstNode(Add->ConstB));
								AddTerms.Add(Cin);
							}
							continue;
						}
						if (Add->B.Expression && !Add->A.Expression)
						{
							Work.Add(Add->B);
							if (!FMath::IsNearlyZero(Add->ConstA, 1e-6f))
							{
								FExpressionInput Cin; Cin.Connect(0, MakeConstNode(Add->ConstA));
								AddTerms.Add(Cin);
							}
							continue;
						}
					}
					AddTerms.Add(CurIn);
				}
			};
			if (!LaneIn.Mask && Cast<UMaterialExpressionAdd>(LaneIn.Expression))
			{
				CollectNonTime(LaneIn);
				if (bFoundTime)
				{
					if (AddTerms.Num() == 0)
					{
						Out.bHasCoord = false; Out.ConstCoord = 0.0f;
					}
					else if (AddTerms.Num() == 1)
					{
						float Cv = 0.0f;
						if (!AddTerms[0].Mask && GetConstScalar(AddTerms[0].Expression, Cv)) { Out.ConstCoord = Cv; Out.bHasCoord = false; }
						else { CopyInput(AddTerms[0], Out.Coord); Out.bHasCoord = true; }
					}
					else
					{
						FExpressionInput Acc = AddTerms[0];
						for (int32 ti = 1; ti < AddTerms.Num(); ++ti)
						{
							auto* NA = NewObject<UMaterialExpressionAdd>(Mat);
							Mat->GetExpressionCollection().AddExpression(NA);
							CopyInput(Acc, NA->A);
							CopyInput(AddTerms[ti], NA->B);
							Acc = FExpressionInput();
							Acc.Connect(0, NA);
						}
						CopyInput(Acc, Out.Coord);
						Out.bHasCoord = true;
					}
					return true;
				}
			}
			if (auto* Sub = Cast<UMaterialExpressionSubtract>(LaneIn.Expression))
			{
				if (DecomposeTimeTerm(Sub->B, Out.TimeNode, Out.Speed, Out.SpeedConst, Out.bSpeedIsConst, Out.bHasFrac) && Out.bSpeedIsConst)
				{
					Out.bHasTime = true;
					Out.SpeedConst = -Out.SpeedConst;
					if (Sub->A.Expression) { CopyInput(Sub->A, Out.Coord); Out.bHasCoord = true; }
					else { Out.ConstCoord = Sub->ConstA; Out.bHasCoord = false; }
					return true;
				}
			}
			// Static lane (only valid when paired with a time-driven sibling lane)
			float Cv = 0.0f;
			if (GetConstScalar(LaneIn.Expression, Cv)) { Out.ConstCoord = Cv; Out.bHasCoord = false; }
			else { CopyInput(LaneIn, Out.Coord); Out.bHasCoord = true; }
			Out.bSpeedIsConst = true; Out.SpeedConst = 0.0f;
			return true;
		};

		auto RefreshSnapshot = [&](TArray<UMaterialExpression*>& Snap)
		{
			Snap.Reset();
			for (UMaterialExpression* E : Mat->GetExpressions())
				if (E) Snap.Add(E);
		};

		int32 CollapsedCount = 0;
		int32 FoldedPanner = 0, FoldedDeriveN = 0, FoldedDesat = 0, FoldedMF = 0, FoldedPowVec = 0;
		TArray<UMaterialExpression*> Snapshot;

#if !defined(UEXPLORER_HEADLESS)
		// Version-compatible Engine Material Function registry (UE 5.6 - 5.9+ safe):
		// lazily resolves each MF path once, caches hits & misses, verifies input pins before committing.
		struct FEngineMFBinding
		{
			const TCHAR* PinName;
			const TCHAR* AltPinName;
			const FExpressionInput* InputPtr;
			float ConstVal;
			bool bHasInputPtr;
		};
		auto ResolveEngineMF = [](FName Key) -> UMaterialFunction*
		{
			static TMap<FName, UMaterialFunction*> MFCache;
			if (UMaterialFunction** Hit = MFCache.Find(Key)) return *Hit;

			TArray<const TCHAR*> Candidates;
			if (Key == TEXT("FlattenNormal"))
				Candidates = { TEXT("/Engine/Functions/Engine_MaterialFunctions01/Texturing/FlattenNormal.FlattenNormal") };
			else if (Key == TEXT("CheapContrast"))
				Candidates = { TEXT("/Engine/Functions/Engine_MaterialFunctions01/ImageAdjustment/CheapContrast.CheapContrast") };
			else if (Key == TEXT("CheapContrast_RGB"))
				Candidates = { TEXT("/Engine/Functions/Engine_MaterialFunctions01/ImageAdjustment/CheapContrast_RGB.CheapContrast_RGB") };
			else if (Key == TEXT("BlendAngleCorrectedNormals"))
				Candidates = { TEXT("/Engine/Functions/Engine_MaterialFunctions02/Utility/BlendAngleCorrectedNormals.BlendAngleCorrectedNormals") };
			else if (Key == TEXT("CustomRotator"))
				Candidates = { TEXT("/Engine/Functions/Engine_MaterialFunctions02/Texturing/CustomRotator.CustomRotator") };
			else if (Key == TEXT("RemapValueRange"))
				Candidates = { TEXT("/Engine/Functions/Engine_MaterialFunctions03/Math/RemapValueRange.RemapValueRange") };
			else if (Key == TEXT("ScaleUVsByCenter"))
				Candidates = { TEXT("/Engine/Functions/Engine_MaterialFunctions01/Texturing/ScaleUVsByCenter.ScaleUVsByCenter") };
			else if (Key == TEXT("SafeNormalize"))
				Candidates = { TEXT("/Engine/Functions/Engine_MaterialFunctions02/SafeNormalize.SafeNormalize") };
			else if (Key == TEXT("RemapValueRangeNormalized"))
				Candidates = { TEXT("/Engine/Functions/Engine_MaterialFunctions03/Math/RemapValueRangeNormalized.RemapValueRangeNormalized") };

			UMaterialFunction* Loaded = nullptr;
			for (const TCHAR* Path : Candidates)
			{
				if (UMaterialFunction* MF = LoadObject<UMaterialFunction>(nullptr, Path))
				{
					Loaded = MF;
					break;
				}
			}
			MFCache.Add(Key, Loaded);
			return Loaded;
		};
		auto MakeEngineMFCall = [&](FName Key, const TArray<FEngineMFBinding>& Bindings) -> UMaterialExpressionMaterialFunctionCall*
		{
			UMaterialFunction* MF = ResolveEngineMF(Key);
			if (!MF) return nullptr;
			UMaterialExpressionMaterialFunctionCall* MFCall = NewObject<UMaterialExpressionMaterialFunctionCall>(Mat);
			if (!MFCall) return nullptr;
			if (!MFCall->SetMaterialFunction(MF))
			{
				return nullptr;
			}
			// Verify all required bindings match an actual pin on this UE version's MF before mutating the graph
			TArray<int32> MatchedIdx;
			MatchedIdx.SetNum(Bindings.Num());
			for (int32 bi = 0; bi < Bindings.Num(); ++bi)
			{
				MatchedIdx[bi] = INDEX_NONE;
				for (int32 fi = 0; fi < MFCall->FunctionInputs.Num(); ++fi)
				{
					const FString Pin = MFCall->FunctionInputs[fi].ExpressionInput
						? MFCall->FunctionInputs[fi].ExpressionInput->InputName.ToString()
						: FString();
					if (Pin.Equals(Bindings[bi].PinName, ESearchCase::IgnoreCase) ||
					    (Bindings[bi].AltPinName && Pin.Equals(Bindings[bi].AltPinName, ESearchCase::IgnoreCase)))
					{
						MatchedIdx[bi] = fi;
						break;
					}
				}
				if (MatchedIdx[bi] == INDEX_NONE) return nullptr;
			}
			Mat->GetExpressionCollection().AddExpression(MFCall);
			for (int32 bi = 0; bi < Bindings.Num(); ++bi)
			{
				FExpressionInput& Dst = MFCall->FunctionInputs[MatchedIdx[bi]].Input;
				if (Bindings[bi].bHasInputPtr && Bindings[bi].InputPtr && Bindings[bi].InputPtr->Expression)
					CopyInput(*Bindings[bi].InputPtr, Dst);
				else
					Dst.Connect(0, MakeConstNode(Bindings[bi].ConstVal));
			}
			++FoldedMF;
			return MFCall;
		};
#endif

		for (int32 Iter = 0; Iter < 3; ++Iter)
		{
			const int32 IterStart = CollapsedCount;

			// Pass 1: Mask/Append simplification, identities, Sub(1,X)->OneMinus, Add(Mul(X,-1),1)->OneMinus,
			//         Add(A,Mul(B,-1))->Sub(A,B), Clamp/Saturate from Min/Max (with inline ConstA/ConstB!)
			RefreshSnapshot(Snapshot);
			for (UMaterialExpression* E : Snapshot)
			{
				if (!E) continue;

				if (auto* M = Cast<UMaterialExpressionComponentMask>(E))
				{
					if (!M->Input.Expression) continue;
					const uint32 MCount = M->R + M->G + M->B + M->A;
					const int32 InCh = InferInputChannels(M->Input);
					// Identity mask: selecting exact full input width
					if (MCount == static_cast<uint32>(InCh) && !M->Input.Mask &&
					    ((InCh == 1 && M->R) ||
					     (InCh == 2 && M->R && M->G) ||
					     (InCh == 3 && M->R && M->G && M->B) ||
					     (InCh == 4 && M->R && M->G && M->B && M->A)))
					{
						ReplaceAllUsesWithInput(M, M->Input);
						++CollapsedCount;
						continue;
					}
					// Mask(Mask(X, m1), m2) -> Mask(X, composed)
					if (auto* InnerM = Cast<UMaterialExpressionComponentMask>(M->Input.Expression))
					{
						if (InnerM->Input.Expression && !M->Input.Mask)
						{
							uint32 InnerBits[4] = { InnerM->R, InnerM->G, InnerM->B, InnerM->A };
							uint32 OuterBits[4] = { M->R, M->G, M->B, M->A };
							uint32 Mapped[4] = { 0, 0, 0, 0 };
							int32 SrcAxes[4]; int32 SrcCnt = 0;
							for (int32 a = 0; a < 4; ++a) if (InnerBits[a]) SrcAxes[SrcCnt++] = a;
							bool bOk = SrcCnt > 0;
							for (int32 o = 0; o < 4; ++o)
							{
								if (!OuterBits[o]) continue;
								if (o >= SrcCnt) { bOk = false; break; }
								Mapped[SrcAxes[o]] = 1;
							}
							if (bOk && (Mapped[0] + Mapped[1] + Mapped[2] + Mapped[3]) > 0)
							{
								CopyInput(InnerM->Input, M->Input);
								M->R = Mapped[0]; M->G = Mapped[1]; M->B = Mapped[2]; M->A = Mapped[3];
								++CollapsedCount;
								continue;
							}
						}
					}
					// Mask(AppendVector(A, B), m) -> slice directly from A or B
					if (auto* App = Cast<UMaterialExpressionAppendVector>(M->Input.Expression))
					{
						if (App->A.Expression && App->B.Expression && !M->Input.Mask)
						{
							const int32 ChA = InferInputChannels(App->A);
							const int32 ChB = InferInputChannels(App->B);
							uint32 OuterBits[4] = { M->R, M->G, M->B, M->A };
							int32 First = -1, Last = -1;
							for (int32 k = 0; k < 4; ++k) if (OuterBits[k]) { if (First < 0) First = k; Last = k; }
							if (First >= 0 && Last < ChA)
							{
								if (First == 0 && Last == ChA - 1 && MCount == static_cast<uint32>(ChA) && !App->A.Mask)
									ReplaceAllUsesWithInput(M, App->A);
								else
									CopyInput(App->A, M->Input);
								++CollapsedCount;
								continue;
							}
							if (First >= ChA && Last < ChA + ChB)
							{
								if (First == ChA && Last == ChA + ChB - 1 && MCount == static_cast<uint32>(ChB) && !App->B.Mask)
									ReplaceAllUsesWithInput(M, App->B);
								else
								{
									uint32 Sh[4] = { 0, 0, 0, 0 };
									for (int32 k = First; k <= Last; ++k)
										if (OuterBits[k] && (k - ChA) < 4) Sh[k - ChA] = 1;
									CopyInput(App->B, M->Input);
									M->R = Sh[0]; M->G = Sh[1]; M->B = Sh[2]; M->A = Sh[3];
								}
								++CollapsedCount;
								continue;
							}
						}
					}
					continue;
				}

				if (auto* Sat = Cast<UMaterialExpressionSaturate>(E))
				{
					if (auto* InnerSat = Cast<UMaterialExpressionSaturate>(Sat->Input.Expression))
					{
						if (InnerSat->Input.Expression)
						{
							CopyInput(InnerSat->Input, Sat->Input);
							++CollapsedCount;
							continue;
						}
					}
					if (auto* InnerIli = Cast<UMaterialExpressionInverseLinearInterpolate>(Sat->Input.Expression); InnerIli && !InnerIli->bClampResult)
					{
						InnerIli->bClampResult = true;
						ReplaceAllUsesOf(Sat, InnerIli);
						++CollapsedCount;
						continue;
					}
				}
				if (auto* Om = Cast<UMaterialExpressionOneMinus>(E))
				{
					if (auto* InnerOm = Cast<UMaterialExpressionOneMinus>(Om->Input.Expression); InnerOm && InnerOm->Input.Expression)
					{
						ReplaceAllUsesWithInput(Om, InnerOm->Input);
						++CollapsedCount;
						continue;
					}
				}
				if (auto* PowE2 = Cast<UMaterialExpressionPower>(E))
				{
					float BaseVal = 0.0f;
					if (PowE2->Exponent.Expression && PowE2->Base.Expression && GetConstScalar(PowE2->Base.Expression, BaseVal) && FMath::IsNearlyEqual(BaseVal, 2.0f, 1e-4f))
					{
						if (auto* Exp2 = NewObject<UMaterialExpressionExponential2>(Mat))
						{
							Mat->GetExpressionCollection().AddExpression(Exp2);
							CopyInput(PowE2->Exponent, Exp2->Input);
							ReplaceAllUsesOf(PowE2, Exp2);
							++CollapsedCount;
							continue;
						}
					}
				}
				// Constant reassociation: Mul(Mul(X, c1), c2) -> Mul(X, c1*c2) and Add(Add(X, c1), c2) -> Add(X, c1+c2)
				if (auto* MulO = Cast<UMaterialExpressionMultiply>(E))
				{
					float C1 = 0.0f, C2 = 0.0f;
					if (MulO->A.Expression && GetInlineOrConst(MulO->B, MulO->ConstB, C2))
					{
						if (auto* MulI = Cast<UMaterialExpressionMultiply>(MulO->A.Expression); MulI && MulI->A.Expression && GetInlineOrConst(MulI->B, MulI->ConstB, C1))
						{
							CopyInput(MulI->A, MulO->A);
							MulO->B.Expression = nullptr; MulO->B.Mask = 0; MulO->ConstB = C1 * C2;
							++CollapsedCount;
							continue;
						}
					}
				}
				if (auto* AddO = Cast<UMaterialExpressionAdd>(E))
				{
					float C1 = 0.0f, C2 = 0.0f;
					if (AddO->A.Expression && GetInlineOrConst(AddO->B, AddO->ConstB, C2))
					{
						if (auto* AddI = Cast<UMaterialExpressionAdd>(AddO->A.Expression); AddI && AddI->A.Expression && GetInlineOrConst(AddI->B, AddI->ConstB, C1))
						{
							CopyInput(AddI->A, AddO->A);
							AddO->B.Expression = nullptr; AddO->B.Mask = 0; AddO->ConstB = C1 + C2;
							++CollapsedCount;
							continue;
						}
						if (auto* SubI = Cast<UMaterialExpressionSubtract>(AddO->A.Expression); SubI && SubI->A.Expression && GetInlineOrConst(SubI->B, SubI->ConstB, C1))
						{
							CopyInput(SubI->A, AddO->A);
							AddO->B.Expression = nullptr; AddO->B.Mask = 0; AddO->ConstB = C2 - C1;
							++CollapsedCount;
							continue;
						}
					}
				}
				if (auto* SubO = Cast<UMaterialExpressionSubtract>(E))
				{
					float C1 = 0.0f, C2 = 0.0f;
					if (SubO->A.Expression && GetInlineOrConst(SubO->B, SubO->ConstB, C2))
					{
						if (auto* AddI = Cast<UMaterialExpressionAdd>(SubO->A.Expression); AddI && AddI->A.Expression && GetInlineOrConst(AddI->B, AddI->ConstB, C1))
						{
							CopyInput(AddI->A, SubO->A);
							SubO->B.Expression = nullptr; SubO->B.Mask = 0; SubO->ConstB = C2 - C1;
							++CollapsedCount;
							continue;
						}
						if (auto* SubI = Cast<UMaterialExpressionSubtract>(SubO->A.Expression); SubI && SubI->A.Expression && GetInlineOrConst(SubI->B, SubI->ConstB, C1))
						{
							CopyInput(SubI->A, SubO->A);
							SubO->B.Expression = nullptr; SubO->B.Mask = 0; SubO->ConstB = C1 + C2;
							++CollapsedCount;
							continue;
						}
					}
				}
				if (auto* AbsN = Cast<UMaterialExpressionAbs>(E))
				{
					if (auto* InnerAbs = Cast<UMaterialExpressionAbs>(AbsN->Input.Expression))
					{
						if (InnerAbs->Input.Expression)
						{
							CopyInput(InnerAbs->Input, AbsN->Input);
							++CollapsedCount;
							continue;
						}
					}
				}
				if (auto* Om = Cast<UMaterialExpressionOneMinus>(E))
				{
					if (auto* InnerOm = Cast<UMaterialExpressionOneMinus>(Om->Input.Expression))
					{
						if (InnerOm->Input.Expression && !InnerOm->Input.Mask)
						{
							ReplaceAllUsesWithInput(Om, InnerOm->Input);
							++CollapsedCount;
							continue;
						}
					}
				}
				if (auto* Cbs = Cast<UMaterialExpressionConstantBiasScale>(E))
				{
					if (auto* InnerCbs = Cast<UMaterialExpressionConstantBiasScale>(Cbs->Input.Expression))
					{
						if (!Cbs->Input.Mask && InnerCbs->Input.Expression &&
						    FMath::IsNearlyEqual(InnerCbs->Scale * Cbs->Scale, 1.0f, 1e-4f) &&
						    FMath::IsNearlyZero((InnerCbs->Bias * InnerCbs->Scale + Cbs->Bias) * Cbs->Scale, 1e-4f))
						{
							ReplaceAllUsesWithInput(Cbs, InnerCbs->Input);
							++CollapsedCount;
							continue;
						}
					}
				}

				if (auto* SubN = Cast<UMaterialExpressionSubtract>(E))
				{
					float V = 0.0f;
					if (SubN->A.Expression && !SubN->A.Mask && GetInlineOrConst(SubN->B, SubN->ConstB, V) && FMath::IsNearlyZero(V, 1e-6f))
					{
						ReplaceAllUsesWithInput(SubN, SubN->A);
						++CollapsedCount;
						continue;
					}
					if (SubN->B.Expression && IsPosOneConst(SubN->A, SubN->ConstA))
					{
						if (UMaterialExpressionOneMinus* OM = NewObject<UMaterialExpressionOneMinus>(Mat))
						{
							Mat->GetExpressionCollection().AddExpression(OM);
							CopyInput(SubN->B, OM->Input);
							ReplaceAllUsesOf(SubN, OM);
							++CollapsedCount;
							continue;
						}
					}
				}

				if (auto* MulN = Cast<UMaterialExpressionMultiply>(E))
				{
					float V = 0.0f;
					if (MulN->A.Expression && !MulN->A.Mask && GetInlineOrConst(MulN->B, MulN->ConstB, V) && FMath::IsNearlyEqual(V, 1.0f, 1e-6f))
					{
						ReplaceAllUsesWithInput(MulN, MulN->A);
						++CollapsedCount;
						continue;
					}
					if (MulN->B.Expression && !MulN->B.Mask && GetInlineOrConst(MulN->A, MulN->ConstA, V) && FMath::IsNearlyEqual(V, 1.0f, 1e-6f))
					{
						ReplaceAllUsesWithInput(MulN, MulN->B);
						++CollapsedCount;
						continue;
					}
					// Double negation: (-X) * -1 -> X
					FExpressionInput NegInner;
					if (MulN->A.Expression && !MulN->A.Mask && GetInlineOrConst(MulN->B, MulN->ConstB, V) && FMath::IsNearlyEqual(V, -1.0f, 1e-4f) &&
					    ExtractNegatedOperand(MulN->A.Expression, NegInner) && NegInner.Expression && !NegInner.Mask)
					{
						ReplaceAllUsesWithInput(MulN, NegInner);
						++CollapsedCount;
						continue;
					}
					// Product of two negations: (-A) * (-B) -> A * B (turns (-wp.x)^2 into wp.x^2!)
					FExpressionInput NegA, NegB;
					if (MulN->A.Expression && MulN->B.Expression && !MulN->A.Mask && !MulN->B.Mask &&
					    ExtractNegatedOperand(MulN->A.Expression, NegA) && ExtractNegatedOperand(MulN->B.Expression, NegB))
					{
						CopyInput(NegA, MulN->A);
						CopyInput(NegB, MulN->B);
						++CollapsedCount;
						continue;
					}
					// Nested constant multiply: (X * c1) * c2 -> X * (c1 * c2)
					float C2 = 0.0f;
					if (MulN->A.Expression && !MulN->A.Mask && !MulN->B.Mask && GetInlineOrConst(MulN->B, MulN->ConstB, C2))
					{
						if (auto* InnerM = Cast<UMaterialExpressionMultiply>(MulN->A.Expression))
						{
							float C1 = 0.0f;
							if (InnerM->A.Expression && !InnerM->B.Mask && GetInlineOrConst(InnerM->B, InnerM->ConstB, C1))
							{
								CopyInput(InnerM->A, MulN->A);
								MulN->B.Expression = nullptr; MulN->B.OutputIndex = 0; MulN->B.Mask = 0;
								MulN->ConstB = C1 * C2;
								++CollapsedCount;
								continue;
							}
						}
					}
				}

				if (auto* DivN = Cast<UMaterialExpressionDivide>(E))
				{
					float V = 0.0f;
					if (DivN->A.Expression && !DivN->A.Mask && GetInlineOrConst(DivN->B, DivN->ConstB, V) && FMath::IsNearlyEqual(V, 1.0f, 1e-6f))
					{
						ReplaceAllUsesWithInput(DivN, DivN->A);
						++CollapsedCount;
						continue;
					}
				}

				if (auto* AddNode = Cast<UMaterialExpressionAdd>(E))
				{
					float V = 0.0f;
					if (AddNode->A.Expression && !AddNode->A.Mask && GetInlineOrConst(AddNode->B, AddNode->ConstB, V) && FMath::IsNearlyZero(V, 1e-6f))
					{
						ReplaceAllUsesWithInput(AddNode, AddNode->A);
						++CollapsedCount;
						continue;
					}
					if (AddNode->B.Expression && !AddNode->B.Mask && GetInlineOrConst(AddNode->A, AddNode->ConstA, V) && FMath::IsNearlyZero(V, 1e-6f))
					{
						ReplaceAllUsesWithInput(AddNode, AddNode->B);
						++CollapsedCount;
						continue;
					}
					FExpressionInput NegInner;
					const FExpressionInput* PosIn = nullptr;
					float PosConst = 0.0f;
					if (AddNode->B.Expression && !AddNode->B.Mask && ExtractNegatedOperand(AddNode->B.Expression, NegInner))
					{
						PosIn = &AddNode->A; PosConst = AddNode->ConstA;
					}
					else if (AddNode->A.Expression && !AddNode->A.Mask && ExtractNegatedOperand(AddNode->A.Expression, NegInner))
					{
						PosIn = &AddNode->B; PosConst = AddNode->ConstB;
					}
					if (PosIn)
					{
						if (IsPosOneConst(*PosIn, PosConst))
						{
							if (UMaterialExpressionOneMinus* OM = NewObject<UMaterialExpressionOneMinus>(Mat))
							{
								Mat->GetExpressionCollection().AddExpression(OM);
								CopyInput(NegInner, OM->Input);
								ReplaceAllUsesOf(AddNode, OM);
								++CollapsedCount;
								continue;
							}
						}
						else
						{
							if (UMaterialExpressionSubtract* Sub = NewObject<UMaterialExpressionSubtract>(Mat))
							{
								Mat->GetExpressionCollection().AddExpression(Sub);
								CopyInputOrConst(*PosIn, PosConst, Sub->A, Sub->ConstA);
								CopyInput(NegInner, Sub->B);
								ReplaceAllUsesOf(AddNode, Sub);
								++CollapsedCount;
								continue;
							}
						}
					}
				}

				// Clamp / Saturate from Min(Max(X, MinV), MaxV) or Max(Min(X, MaxV), MinV) (incl. inline ConstA/ConstB!)
				if (auto* MinN = Cast<UMaterialExpressionMin>(E))
				{
					auto* MaxN = Cast<UMaterialExpressionMax>(MinN->A.Expression);
					const FExpressionInput* MaxBound = &MinN->B; float MaxBoundC = MinN->ConstB;
					if (!MaxN) { MaxN = Cast<UMaterialExpressionMax>(MinN->B.Expression); MaxBound = &MinN->A; MaxBoundC = MinN->ConstA; }
					if (MaxN)
					{
						float MnV = 0.0f, MxV = 1.0f;
						const bool bBIsMin = GetInlineOrConst(MaxN->B, MaxN->ConstB, MnV);
						const bool bAIsMin = !bBIsMin && GetInlineOrConst(MaxN->A, MaxN->ConstA, MnV);
						const FExpressionInput* InX = bBIsMin ? &MaxN->A : (bAIsMin ? &MaxN->B : nullptr);
						if (InX && InX->Expression && GetInlineOrConst(*MaxBound, MaxBoundC, MxV) && MnV <= MxV)
						{
							if (FMath::IsNearlyZero(MnV, 1e-4f) && FMath::IsNearlyEqual(MxV, 1.0f, 1e-4f))
							{
								if (auto* Sat = NewObject<UMaterialExpressionSaturate>(Mat))
								{
									Mat->GetExpressionCollection().AddExpression(Sat);
									CopyInput(*InX, Sat->Input);
									ReplaceAllUsesOf(MinN, Sat);
									++CollapsedCount;
									continue;
								}
							}
							if (auto* Clp = NewObject<UMaterialExpressionClamp>(Mat))
							{
								Mat->GetExpressionCollection().AddExpression(Clp);
								CopyInput(*InX, Clp->Input);
								CopyInputOrConst(bBIsMin ? MaxN->B : MaxN->A, MnV, Clp->Min, Clp->MinDefault);
								CopyInputOrConst(*MaxBound, MxV, Clp->Max, Clp->MaxDefault);
								ReplaceAllUsesOf(MinN, Clp);
								++CollapsedCount;
								continue;
							}
						}
					}
				}
				if (auto* MaxN = Cast<UMaterialExpressionMax>(E))
				{
					auto* MinN = Cast<UMaterialExpressionMin>(MaxN->A.Expression);
					const FExpressionInput* MinBound = &MaxN->B; float MinBoundC = MaxN->ConstB;
					if (!MinN) { MinN = Cast<UMaterialExpressionMin>(MaxN->B.Expression); MinBound = &MaxN->A; MinBoundC = MaxN->ConstA; }
					if (MinN)
					{
						float MxV = 1.0f, MnV = 0.0f;
						const bool bBIsMax = GetInlineOrConst(MinN->B, MinN->ConstB, MxV);
						const bool bAIsMax = !bBIsMax && GetInlineOrConst(MinN->A, MinN->ConstA, MxV);
						const FExpressionInput* InX = bBIsMax ? &MinN->A : (bAIsMax ? &MinN->B : nullptr);
						if (InX && InX->Expression && GetInlineOrConst(*MinBound, MinBoundC, MnV) && MnV <= MxV)
						{
							if (FMath::IsNearlyZero(MnV, 1e-4f) && FMath::IsNearlyEqual(MxV, 1.0f, 1e-4f))
							{
								if (auto* Sat = NewObject<UMaterialExpressionSaturate>(Mat))
								{
									Mat->GetExpressionCollection().AddExpression(Sat);
									CopyInput(*InX, Sat->Input);
									ReplaceAllUsesOf(MaxN, Sat);
									++CollapsedCount;
									continue;
								}
							}
							if (auto* Clp = NewObject<UMaterialExpressionClamp>(Mat))
							{
								Mat->GetExpressionCollection().AddExpression(Clp);
								CopyInput(*InX, Clp->Input);
								CopyInputOrConst(*MinBound, MnV, Clp->Min, Clp->MinDefault);
								CopyInputOrConst(bBIsMax ? MinN->B : MinN->A, MxV, Clp->Max, Clp->MaxDefault);
								ReplaceAllUsesOf(MaxN, Clp);
								++CollapsedCount;
								continue;
							}
						}
					}
				}
			}

			// Pass 2: Scalarized AppendVector recombination -> vector ops, identity gathers, Panner (2-axis/1-axis), Normalize
			RefreshSnapshot(Snapshot);
			for (UMaterialExpression* E : Snapshot)
			{
				auto* App = Cast<UMaterialExpressionAppendVector>(E);
				if (!App || !App->A.Expression || !App->B.Expression) continue;
				TArray<FExpressionInput> Lanes;
				if (!FlattenAppendScalars(App, Lanes)) continue;
				const int32 N = Lanes.Num();

				// 2a. Identity gather: Append(V.x, V.y[, V.z[, V.w]]) -> V or Mask(V, rg[b[a]])
				{
					TArray<float> DummyC; DummyC.SetNumZeroed(Lanes.Num());
					bool bIsC = false, bIsSp = false; TArray<float> Cs; FExpressionInput Base;
					if (GatherVecSource(Lanes, DummyC, bIsC, Cs, bIsSp, Base))
					{
						if (bIsC)
						{
							if (auto* CV = MakeConstVec(Cs)) { ReplaceAllUsesOf(App, CV); ++CollapsedCount; continue; }
						}
						else if (!bIsSp)
						{
							if (InferInputChannels(Base) == N && !Base.Mask)
							{
								ReplaceAllUsesWithInput(App, Base); ++CollapsedCount; continue;
							}
							auto* M = MakeMaskNode(Base, 1, N >= 2 ? 1 : 0, N >= 3 ? 1 : 0, N >= 4 ? 1 : 0);
							if (M) { ReplaceAllUsesOf(App, M); ++CollapsedCount; continue; }
						}
					}
				}

				// 2b. Scalarized Panner: AppendVector(LaneX, LaneY) with >= 1 Time-driven lane
				if (N == 2)
				{
					FPanLane PX, PY;
					if (DecomposePanLane(Lanes[0], PX) && DecomposePanLane(Lanes[1], PY) && (PX.bHasTime || PY.bHasTime))
					{
						const bool bSameTime = (!PX.bHasTime || !PY.bHasTime || PX.TimeNode == PY.TimeNode);
						const bool bAnyFrac = PX.bHasFrac || PY.bHasFrac;
						if (bSameTime && (!bAnyFrac || AllConsumersAreWrapTexSample(App)))
						{
							UMaterialExpressionTime* TNode = PX.TimeNode ? PX.TimeNode : PY.TimeNode;
							FExpressionInput CoordIn;
							bool bValidCoord = false;
							if (PX.bHasCoord && PY.bHasCoord)
							{
								TArray<FExpressionInput> CL; CL.Add(PX.Coord); CL.Add(PY.Coord);
								TArray<float> CC; CC.Add(0.0f); CC.Add(0.0f);
								bool bIC = false, bIS = false; TArray<float> Cs; FExpressionInput CBase;
								if (GatherVecSource(CL, CC, bIC, Cs, bIS, CBase))
								{
									if (bIC) { CoordIn.Connect(0, MakeConstVec(Cs)); bValidCoord = true; }
									else if (!bIS) { ConnectGathered(false, Cs, false, CBase, 2, CoordIn, CC[0]); bValidCoord = true; }
								}
								if (!bValidCoord)
								{
									auto* CApp = NewObject<UMaterialExpressionAppendVector>(Mat);
									if (CApp) { Mat->GetExpressionCollection().AddExpression(CApp); CopyInput(PX.Coord, CApp->A); CopyInput(PY.Coord, CApp->B); CoordIn.Connect(0, CApp); bValidCoord = true; }
								}
							}
							else if (!PX.bHasCoord && !PY.bHasCoord)
							{
								TArray<float> CC; CC.Add(PX.ConstCoord); CC.Add(PY.ConstCoord);
								CoordIn.Connect(0, MakeConstVec(CC));
								bValidCoord = true;
							}
							else
							{
								auto* CApp = NewObject<UMaterialExpressionAppendVector>(Mat);
								if (CApp)
								{
									Mat->GetExpressionCollection().AddExpression(CApp);
									if (PX.bHasCoord) { CopyInput(PX.Coord, CApp->A); CApp->B.Connect(0, MakeConstNode(PY.ConstCoord)); }
									else { CApp->A.Connect(0, MakeConstNode(PX.ConstCoord)); CopyInput(PY.Coord, CApp->B); }
									CoordIn.Connect(0, CApp);
									bValidCoord = true;
								}
							}
							if (bValidCoord)
							{
								if (auto* Pan = NewObject<UMaterialExpressionPanner>(Mat))
								{
									Mat->GetExpressionCollection().AddExpression(Pan);
									CopyInput(CoordIn, Pan->Coordinate);
									if (TNode) Pan->Time.Connect(0, TNode);
									if (PX.bSpeedIsConst && PY.bSpeedIsConst)
									{
										Pan->SpeedX = PX.SpeedConst;
										Pan->SpeedY = PY.SpeedConst;
									}
									else
									{
										auto* SApp = NewObject<UMaterialExpressionAppendVector>(Mat);
										if (SApp)
										{
											Mat->GetExpressionCollection().AddExpression(SApp);
											if (PX.bSpeedIsConst) SApp->A.Connect(0, MakeConstNode(PX.SpeedConst));
											else CopyInput(PX.Speed, SApp->A);
											if (PY.bSpeedIsConst) SApp->B.Connect(0, MakeConstNode(PY.SpeedConst));
											else CopyInput(PY.Speed, SApp->B);
											Pan->Speed.Connect(0, SApp);
										}
									}
									ReplaceAllUsesOf(App, Pan);
									++CollapsedCount;
									++FoldedPanner;
									continue;
								}
							}
						}
					}
				}

				// 2c. Scalarized Normalize / CameraVectorWS:
				//     Append(V.x * Rsq, V.y * Rsq[, V.z * Rsq]) -> Normalize(V)
				//     Append(-WP_CamRel.x * Rsq, -WP_CamRel.y * Rsq, -WP_CamRel.z * Rsq) -> CameraVectorWS
				{
					bool bNormOk = true;
					bool bAllNeg = true;
					bool bNoneNeg = true;
					FExpressionInput NormVec;
					for (int32 k = 0; k < N; ++k)
					{
						auto* Mul = Cast<UMaterialExpressionMultiply>(Lanes[k].Expression);
						if (!Mul || !Mul->A.Expression || !Mul->B.Expression) { bNormOk = false; break; }
						FExpressionInput Va, Vb, UnNeg; int32 Ax = -1;
						bool bAIsRsq = ExtractRsqOfDotSelf(Mul->A.Expression, Va);
						bool bBIsRsq = !bAIsRsq && ExtractRsqOfDotSelf(Mul->B.Expression, Va);
						if (!bAIsRsq && !bBIsRsq) { bNormOk = false; break; }
						const FExpressionInput& CompIn = bAIsRsq ? Mul->B : Mul->A;
						const bool bThisNeg = ExtractNegatedOperand(CompIn.Expression, UnNeg);
						if (bThisNeg) bNoneNeg = false; else bAllNeg = false;
						const FExpressionInput& EffComp = bThisNeg ? UnNeg : CompIn;
						if (!ExtractMaskedAxis(EffComp, Vb, Ax) || Ax != k || !SameInputRef(Va, Vb)) { bNormOk = false; break; }
						if (k == 0) NormVec = Va;
						else if (!SameInputRef(NormVec, Va)) { bNormOk = false; break; }
					}
					if (bNormOk && (bAllNeg || bNoneNeg) && NormVec.Expression && InferInputChannels(NormVec) == N)
					{
						if (bAllNeg && N == 3 && MakeCamRelWpCheck(NormVec.Expression))
						{
							if (auto* CamV = NewObject<UMaterialExpressionCameraVectorWS>(Mat))
							{
								Mat->GetExpressionCollection().AddExpression(CamV);
								ReplaceAllUsesOf(App, CamV);
								++CollapsedCount;
								continue;
							}
						}
						if (bNoneNeg)
						{
							if (auto* Norm = NewObject<UMaterialExpressionNormalize>(Mat))
							{
								Mat->GetExpressionCollection().AddExpression(Norm);
								CopyInput(NormVec, Norm->VectorInput);
								ReplaceAllUsesOf(App, Norm);
								++CollapsedCount;
								continue;
							}
						}
					}
				}

				// 2c2. CrossProduct: Append(a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x) -> CrossProduct(A, B)
				if (N == 3)
				{
					static const int32 P1[3] = { 1, 2, 0 };
					static const int32 P2[3] = { 2, 0, 1 };
					FExpressionInput CA, CB;
					bool bCrossOk = true;
					for (int32 k = 0; k < 3 && bCrossOk; ++k)
					{
						auto* Sub = Cast<UMaterialExpressionSubtract>(Lanes[k].Expression);
						if (!Sub || !Sub->A.Expression || !Sub->B.Expression) { bCrossOk = false; break; }
						auto* M1 = Cast<UMaterialExpressionMultiply>(Sub->A.Expression);
						auto* M2 = Cast<UMaterialExpressionMultiply>(Sub->B.Expression);
						if (!M1 || !M2 || !M1->A.Expression || !M1->B.Expression || !M2->A.Expression || !M2->B.Expression) { bCrossOk = false; break; }
						bool bLaneMatched = false;
						for (int32 F1 = 0; F1 < 2 && !bLaneMatched; ++F1)
						{
							FExpressionInput X1, Y1; int32 Ax1 = -1, Ay1 = -1;
							if (!ExtractMaskedAxis(F1 == 0 ? M1->A : M1->B, X1, Ax1) || Ax1 != P1[k]) continue;
							if (!ExtractMaskedAxis(F1 == 0 ? M1->B : M1->A, Y1, Ay1) || Ay1 != P2[k]) continue;
							for (int32 F2 = 0; F2 < 2 && !bLaneMatched; ++F2)
							{
								FExpressionInput X2, Y2; int32 Ax2 = -1, Ay2 = -1;
								if (!ExtractMaskedAxis(F2 == 0 ? M2->A : M2->B, X2, Ax2) || Ax2 != P2[k]) continue;
								if (!ExtractMaskedAxis(F2 == 0 ? M2->B : M2->A, Y2, Ay2) || Ay2 != P1[k]) continue;
								if (SameInputRef(X1, X2) && SameInputRef(Y1, Y2))
								{
									if (k == 0) { CA = X1; CB = Y1; bLaneMatched = true; }
									else if (SameInputRef(CA, X1) && SameInputRef(CB, Y1)) bLaneMatched = true;
								}
							}
						}
						if (!bLaneMatched) bCrossOk = false;
					}
					if (bCrossOk && CA.Expression && CB.Expression && InferInputChannels(CA) >= 3 && InferInputChannels(CB) >= 3)
					{
						if (auto* Cross = NewObject<UMaterialExpressionCrossProduct>(Mat))
						{
							Mat->GetExpressionCollection().AddExpression(Cross);
							if (InferInputChannels(CA) == 3) CopyInput(CA, Cross->A);
							else Cross->A.Connect(0, MakeMaskNode(CA, 1, 1, 1, 0));
							if (InferInputChannels(CB) == 3) CopyInput(CB, Cross->B);
							else Cross->B.Connect(0, MakeMaskNode(CB, 1, 1, 1, 0));
							ReplaceAllUsesOf(App, Cross);
							++CollapsedCount;
							continue;
						}
					}
				}

				// 2d. Vector binary ops: Append(Op(a.x,b.x), Op(a.y,b.y)[, ...]) -> Op(A, B)
				{
					int32 Kind0 = -1;
					TArray<FExpressionInput> As, Bs; TArray<float> CAs, CBs;
					bool bSame = true;
					for (int32 k = 0; k < N; ++k)
					{
						int32 K = -1; FExpressionInput *PA = nullptr, *PB = nullptr; float *PCA = nullptr, *PCB = nullptr;
						if (!MatchBinaryOp(Lanes[k].Expression, K, PA, PCA, PB, PCB) || (k > 0 && K != Kind0)) { bSame = false; break; }
						Kind0 = K;
						As.Add(*PA); CAs.Add(*PCA);
						Bs.Add(*PB); CBs.Add(*PCB);
					}
					if (bSame && Kind0 >= 0)
					{
						bool bAC = false, bAS = false, bBC = false, bBS = false;
						TArray<float> ACs, BCs; FExpressionInput ABase, BBase;
						if (GatherVecSource(As, CAs, bAC, ACs, bAS, ABase) &&
						    GatherVecSource(Bs, CBs, bBC, BCs, bBS, BBase))
						{
							// Avoid collapsing to a 1-channel op when both operands are uniform constants or scalar splats
							auto IsUniformConstVec = [](const TArray<float>& Cs) -> bool
							{
								for (int32 k = 1; k < Cs.Num(); ++k)
									if (!FMath::IsNearlyEqual(Cs[0], Cs[k], 1e-6f)) return false;
								return true;
							};
							const bool bAWide = (!bAC && !bAS) || (bAC && !IsUniformConstVec(ACs));
							const bool bBWide = (!bBC && !bBS) || (bBC && !IsUniformConstVec(BCs));
							if (bAWide || bBWide)
							{
								UMaterialExpression* NewBin = nullptr;
								FExpressionInput *DA = nullptr, *DB = nullptr; float *DCA = nullptr, *DCB = nullptr;
								switch (Kind0)
								{
								case 0: { auto* X = NewObject<UMaterialExpressionAdd>(Mat);      NewBin = X; DA = &X->A; DCA = &X->ConstA; DB = &X->B; DCB = &X->ConstB; break; }
								case 1: { auto* X = NewObject<UMaterialExpressionSubtract>(Mat); NewBin = X; DA = &X->A; DCA = &X->ConstA; DB = &X->B; DCB = &X->ConstB; break; }
								case 2: { auto* X = NewObject<UMaterialExpressionMultiply>(Mat); NewBin = X; DA = &X->A; DCA = &X->ConstA; DB = &X->B; DCB = &X->ConstB; break; }
								case 3: { auto* X = NewObject<UMaterialExpressionDivide>(Mat);   NewBin = X; DA = &X->A; DCA = &X->ConstA; DB = &X->B; DCB = &X->ConstB; break; }
								case 4: { auto* X = NewObject<UMaterialExpressionMin>(Mat);      NewBin = X; DA = &X->A; DCA = &X->ConstA; DB = &X->B; DCB = &X->ConstB; break; }
								case 5: { auto* X = NewObject<UMaterialExpressionMax>(Mat);      NewBin = X; DA = &X->A; DCA = &X->ConstA; DB = &X->B; DCB = &X->ConstB; break; }
								}
								if (NewBin)
								{
									Mat->GetExpressionCollection().AddExpression(NewBin);
									ConnectGathered(bAC, ACs, bAS, ABase, N, *DA, *DCA);
									ConnectGathered(bBC, BCs, bBS, BBase, N, *DB, *DCB);
									ReplaceAllUsesOf(App, NewBin);
									++CollapsedCount;
									continue;
								}
							}
						}
					}
				}

				// 2d2. Vector Power: Append(Pow(v.x, e), Pow(v.y, e)[, ...]) -> Power(V, e)
				{
					TArray<FExpressionInput> Bases, Exps; TArray<float> CExps, Zs;
					Zs.SetNumZeroed(N);
					bool bAllPow = true;
					for (int32 k = 0; k < N; ++k)
					{
						auto* P = Cast<UMaterialExpressionPower>(Lanes[k].Expression);
						if (!P || !P->Base.Expression) { bAllPow = false; break; }
						Bases.Add(P->Base);
						Exps.Add(P->Exponent);
						CExps.Add(P->ConstExponent);
					}
					if (bAllPow)
					{
						bool bBC = false, bBS = false, bEC = false, bES = false;
						TArray<float> BCs, ECs; FExpressionInput BBase, EBase;
						if (GatherVecSource(Bases, Zs, bBC, BCs, bBS, BBase) && !bBC && !bBS &&
						    GatherVecSource(Exps, CExps, bEC, ECs, bES, EBase))
						{
							if (auto* VPow = NewObject<UMaterialExpressionPower>(Mat))
							{
								Mat->GetExpressionCollection().AddExpression(VPow);
								float Dummy = 0.0f;
								ConnectGathered(false, BCs, false, BBase, N, VPow->Base, Dummy);
								ConnectGathered(bEC, ECs, bES, EBase, N, VPow->Exponent, VPow->ConstExponent);
								ReplaceAllUsesOf(App, VPow);
								++CollapsedCount;
								++FoldedPowVec;
								continue;
							}
						}
					}
				}

				// 2d3. Native DeriveNormalZ: Append(X, Y, Sqrt(Max(1 - (X*X + Y*Y), 0))) -> DeriveNormalZ(Append(X, Y))
				if (N == 3)
				{
					if (auto* SqrtZ = Cast<UMaterialExpressionSquareRoot>(Lanes[2].Expression); SqrtZ && SqrtZ->Input.Expression)
					{
						UMaterialExpression* InnerZ = SqrtZ->Input.Expression;
						if (auto* MaxZ = Cast<UMaterialExpressionMax>(InnerZ))
						{
							float Zv = 0.0f;
							if (MaxZ->A.Expression && GetInlineOrConst(MaxZ->B, MaxZ->ConstB, Zv) && FMath::IsNearlyZero(Zv, 1e-4f))
								InnerZ = MaxZ->A.Expression;
							else if (MaxZ->B.Expression && GetInlineOrConst(MaxZ->A, MaxZ->ConstA, Zv) && FMath::IsNearlyZero(Zv, 1e-4f))
								InnerZ = MaxZ->B.Expression;
						}
						if (auto* SubZ = Cast<UMaterialExpressionSubtract>(InnerZ); SubZ && IsPosOneConst(SubZ->A, SubZ->ConstA) && SubZ->B.Expression)
						{
							bool bMatchedXY = false;
							FExpressionInput XYVec;
							if (auto* DotXY = Cast<UMaterialExpressionDotProduct>(SubZ->B.Expression))
							{
								FExpressionInput DVec;
								if (ExtractDotSelfVec(DotXY, DVec) && InferInputChannels(DVec) == 2)
								{
									FExpressionInput B0, B1; int32 A0 = -1, A1 = -1;
									if (ExtractMaskedAxis(Lanes[0], B0, A0) && A0 == 0 && SameInputRef(B0, DVec) &&
									    ExtractMaskedAxis(Lanes[1], B1, A1) && A1 == 1 && SameInputRef(B1, DVec))
									{
										XYVec = DVec; bMatchedXY = true;
									}
								}
							}
							else if (auto* AddSq = Cast<UMaterialExpressionAdd>(SubZ->B.Expression))
							{
								auto* M0 = Cast<UMaterialExpressionMultiply>(AddSq->A.Expression);
								auto* M1 = Cast<UMaterialExpressionMultiply>(AddSq->B.Expression);
								if (M0 && M1 && M0->A.Expression && M0->B.Expression && M1->A.Expression && M1->B.Expression)
								{
									const bool b00 = SameInputRef(M0->A, M0->B) && SameInputRef(M1->A, M1->B);
									const bool bFwd = b00 && SameInputRef(M0->A, Lanes[0]) && SameInputRef(M1->A, Lanes[1]);
									const bool bRev = b00 && SameInputRef(M0->A, Lanes[1]) && SameInputRef(M1->A, Lanes[0]);
									if (bFwd || bRev)
									{
										TArray<FExpressionInput> XYL; XYL.Add(Lanes[0]); XYL.Add(Lanes[1]);
										TArray<float> Z2; Z2.SetNumZeroed(2);
										bool bIC = false, bIS = false; TArray<float> Cs; FExpressionInput BaseXY;
										if (GatherVecSource(XYL, Z2, bIC, Cs, bIS, BaseXY) && !bIC && !bIS)
										{
											float Dummy = 0.0f;
											ConnectGathered(false, Cs, false, BaseXY, 2, XYVec, Dummy);
											bMatchedXY = true;
										}
										else
										{
											auto* XYApp = NewObject<UMaterialExpressionAppendVector>(Mat);
											if (XYApp)
											{
												Mat->GetExpressionCollection().AddExpression(XYApp);
												CopyInput(Lanes[0], XYApp->A);
												CopyInput(Lanes[1], XYApp->B);
												XYVec.Connect(0, XYApp);
												bMatchedXY = true;
											}
										}
									}
								}
							}
							if (bMatchedXY && XYVec.Expression)
							{
								if (auto* DNZ = NewObject<UMaterialExpressionDeriveNormalZ>(Mat))
								{
									Mat->GetExpressionCollection().AddExpression(DNZ);
									CopyInput(XYVec, DNZ->InXY);
									ReplaceAllUsesOf(App, DNZ);
									++CollapsedCount;
									++FoldedDeriveN;
									continue;
								}
							}
						}
					}
				}

#if !defined(UEXPLORER_HEADLESS)
				// 2d4. Engine MF CustomRotator: Append(Add(dx*cos - dy*sin, cx), Add(dx*sin + dy*cos, cy))
				if (N == 2)
				{
					auto UnwrapRotBias = [&](const FExpressionInput& LaneIn, FExpressionInput& OutSum, float& OutCenter, bool& OutHasCenter) -> bool
					{
						OutHasCenter = false; OutCenter = 0.0f;
						if (auto* AddC = Cast<UMaterialExpressionAdd>(LaneIn.Expression))
						{
							float Cv = 0.0f;
							if (AddC->A.Expression && GetInlineOrConst(AddC->B, AddC->ConstB, Cv))
							{ OutSum = AddC->A; OutCenter = Cv; OutHasCenter = true; return true; }
							if (AddC->B.Expression && GetInlineOrConst(AddC->A, AddC->ConstA, Cv))
							{ OutSum = AddC->B; OutCenter = Cv; OutHasCenter = true; return true; }
						}
						return false;
					};
					auto MatchTrigPair = [&](UMaterialExpression* Cand, UMaterialExpressionSine*& OutSin, UMaterialExpressionCosine*& OutCos, bool& OutIsNegSin) -> bool
					{
						OutIsNegSin = false;
						if (auto* S = Cast<UMaterialExpressionSine>(Cand)) { OutSin = S; return true; }
						if (auto* C = Cast<UMaterialExpressionCosine>(Cand)) { OutCos = C; return true; }
						FExpressionInput UnNeg;
						if (ExtractNegatedOperand(Cand, UnNeg))
						{
							if (auto* S = Cast<UMaterialExpressionSine>(UnNeg.Expression)) { OutSin = S; OutIsNegSin = true; return true; }
						}
						return false;
					};
					FExpressionInput SumX, SumY; float Cx = 0.0f, Cy = 0.0f; bool bHx = false, bHy = false;
					if (UnwrapRotBias(Lanes[0], SumX, Cx, bHx) && UnwrapRotBias(Lanes[1], SumY, Cy, bHy) && bHx && bHy)
					{
						// Match SumX = dx*cos - dy*sin (Add or Sub) and SumY = dx*sin + dy*cos
						auto ExtractRotSum = [&](const FExpressionInput& SumIn, bool bWantMinus, FExpressionInput& OutDX, FExpressionInput& OutDY, UMaterialExpressionSine*& OutSin, UMaterialExpressionCosine*& OutCos) -> bool
						{
							const FExpressionInput* T1 = nullptr; const FExpressionInput* T2 = nullptr;
							bool bSubOp = false;
							if (auto* A = Cast<UMaterialExpressionAdd>(SumIn.Expression); A && A->A.Expression && A->B.Expression)
							{ T1 = &A->A; T2 = &A->B; }
							else if (auto* S = Cast<UMaterialExpressionSubtract>(SumIn.Expression); S && S->A.Expression && S->B.Expression)
							{ T1 = &S->A; T2 = &S->B; bSubOp = true; }
							if (!T1 || !T2) return false;
							auto* M1 = Cast<UMaterialExpressionMultiply>(T1->Expression);
							auto* M2 = Cast<UMaterialExpressionMultiply>(T2->Expression);
							if (!M1 || !M2 || !M1->A.Expression || !M1->B.Expression || !M2->A.Expression || !M2->B.Expression) return false;
							for (int32 Swap = 0; Swap < 2; ++Swap)
							{
								auto* CosMul = (Swap == 0) ? M1 : M2;
								auto* SinMul = (Swap == 0) ? M2 : M1;
								const bool bSinNegatedBySub = bSubOp && (Swap == 0);
								for (int32 CF = 0; CF < 2; ++CF)
								{
									UMaterialExpressionSine* SD = nullptr; UMaterialExpressionCosine* CFound = nullptr; bool bNS = false;
									if (!MatchTrigPair(CF == 0 ? CosMul->A.Expression : CosMul->B.Expression, SD, CFound, bNS) || !CFound) continue;
									const FExpressionInput& CosCoord = (CF == 0) ? CosMul->B : CosMul->A;
									for (int32 SF = 0; SF < 2; ++SF)
									{
										UMaterialExpressionSine* SFound = nullptr; UMaterialExpressionCosine* CD = nullptr; bool bSinNeg = false;
										if (!MatchTrigPair(SF == 0 ? SinMul->A.Expression : SinMul->B.Expression, SFound, CD, bSinNeg) || !SFound) continue;
										const bool bEffNeg = (bSinNeg != bSinNegatedBySub);
										if (bEffNeg != bWantMinus) continue;
										const FExpressionInput& SinCoord = (SF == 0) ? SinMul->B : SinMul->A;
										OutCos = CFound; OutSin = SFound;
										if (!bWantMinus) { OutDX = SinCoord; OutDY = CosCoord; } // SumY: dx*sin + dy*cos
										else             { OutDX = CosCoord; OutDY = SinCoord; } // SumX: dx*cos - dy*sin
										return true;
									}
								}
							}
							return false;
						};
						FExpressionInput Xd1, Yd1, Xd2, Yd2;
						UMaterialExpressionSine *SX = nullptr, *SY = nullptr;
						UMaterialExpressionCosine *CX = nullptr, *CY = nullptr;
						if (ExtractRotSum(SumX, true, Xd1, Yd1, SX, CX) &&
						    ExtractRotSum(SumY, false, Xd2, Yd2, SY, CY) &&
						    SX == SY && CX == CY && SX->Input.Expression && CX->Input.Expression &&
						    SameInputRef(SX->Input, CX->Input) &&
						    SameInputRef(Xd1, Xd2) && SameInputRef(Yd1, Yd2))
						{
							// Unwrap centered UV: dx = ux - Cx, dy = uy - Cy (or dx = ux + (-Cx))
							auto UnwrapCenterSub = [&](const FExpressionInput& DIn, float Cval, FExpressionInput& OutU) -> bool
							{
								if (auto* S = Cast<UMaterialExpressionSubtract>(DIn.Expression))
								{
									float V = 0.0f;
									if (S->A.Expression && GetInlineOrConst(S->B, S->ConstB, V) && FMath::IsNearlyEqual(V, Cval, 1e-3f))
									{ OutU = S->A; return true; }
								}
								if (auto* A = Cast<UMaterialExpressionAdd>(DIn.Expression))
								{
									float V = 0.0f;
									if (A->A.Expression && GetInlineOrConst(A->B, A->ConstB, V) && FMath::IsNearlyEqual(V, -Cval, 1e-3f))
									{ OutU = A->A; return true; }
									if (A->B.Expression && GetInlineOrConst(A->A, A->ConstA, V) && FMath::IsNearlyEqual(V, -Cval, 1e-3f))
									{ OutU = A->B; return true; }
								}
								return false;
							};
							FExpressionInput UX, UY;
							if (UnwrapCenterSub(Xd1, Cx, UX) && UnwrapCenterSub(Yd1, Cy, UY))
							{
								const bool bIsRadians = FMath::IsNearlyEqual(SX->Period, 6.283185f, 0.02f);
								const bool bIsTurns = FMath::IsNearlyEqual(SX->Period, 1.0f, 0.01f);
								if (bIsRadians || bIsTurns)
								{
									FExpressionInput UVIn;
									TArray<FExpressionInput> UL; UL.Add(UX); UL.Add(UY);
									TArray<float> Z2; Z2.SetNumZeroed(2);
									bool bIC = false, bIS = false; TArray<float> Cs; FExpressionInput UBase;
									if (GatherVecSource(UL, Z2, bIC, Cs, bIS, UBase) && !bIC && !bIS)
									{
										float Dummy = 0.0f; ConnectGathered(false, Cs, false, UBase, 2, UVIn, Dummy);
									}
									else
									{
										auto* UApp = NewObject<UMaterialExpressionAppendVector>(Mat);
										Mat->GetExpressionCollection().AddExpression(UApp);
										CopyInput(UX, UApp->A); CopyInput(UY, UApp->B);
										UVIn.Connect(0, UApp);
									}
									auto* CenterC2 = NewObject<UMaterialExpressionConstant2Vector>(Mat);
									Mat->GetExpressionCollection().AddExpression(CenterC2);
									CenterC2->R = Cx; CenterC2->G = Cy;
									FExpressionInput CenterIn; CenterIn.Connect(0, CenterC2);
									FExpressionInput AngIn;
									if (bIsTurns) CopyInput(SX->Input, AngIn);
									else
									{
										auto* MulTurns = NewObject<UMaterialExpressionMultiply>(Mat);
										Mat->GetExpressionCollection().AddExpression(MulTurns);
										CopyInput(SX->Input, MulTurns->A);
										MulTurns->ConstB = 1.0f / 6.2831853f;
										AngIn.Connect(0, MulTurns);
									}
									TArray<FEngineMFBinding> Binds;
									Binds.Add({ TEXT("UVs"), nullptr, &UVIn, 0.0f, true });
									Binds.Add({ TEXT("Rotation Center"), nullptr, &CenterIn, 0.0f, true });
									Binds.Add({ TEXT("Rotation Angle (0-1)"), TEXT("Rotation Angle"), &AngIn, 0.0f, true });
									if (auto* RotMF = MakeEngineMFCall(TEXT("CustomRotator"), Binds))
									{
										ReplaceAllUsesOf(App, RotMF);
										++CollapsedCount;
										continue;
									}
								}
							}
						}
					}
				}
#endif

				// 2e. Vector unary ops: Append(Sat(x), Sat(y)[, ...]) -> Sat(V)
				{
					auto MatchUnary = [](UMaterialExpression* U, int32& K, FExpressionInput*& In) -> bool
					{
						if (auto* X = Cast<UMaterialExpressionSaturate>(U))   { K = 0; In = &X->Input; return true; }
						if (auto* X = Cast<UMaterialExpressionOneMinus>(U))   { K = 1; In = &X->Input; return true; }
						if (auto* X = Cast<UMaterialExpressionAbs>(U))        { K = 2; In = &X->Input; return true; }
						if (auto* X = Cast<UMaterialExpressionFrac>(U))       { K = 3; In = &X->Input; return true; }
						if (auto* X = Cast<UMaterialExpressionFloor>(U))      { K = 4; In = &X->Input; return true; }
						if (auto* X = Cast<UMaterialExpressionCeil>(U))       { K = 5; In = &X->Input; return true; }
						if (auto* X = Cast<UMaterialExpressionRound>(U))      { K = 6; In = &X->Input; return true; }
						if (auto* X = Cast<UMaterialExpressionSquareRoot>(U)) { K = 7; In = &X->Input; return true; }
						return false;
					};
					int32 K0 = -1; TArray<FExpressionInput> Us; TArray<float> Zs; Zs.SetNumZeroed(N); bool bSame = true;
					for (int32 k = 0; k < N; ++k)
					{
						int32 K = -1; FExpressionInput* PIn = nullptr;
						if (!MatchUnary(Lanes[k].Expression, K, PIn) || (k > 0 && K != K0) || !PIn->Expression) { bSame = false; break; }
						K0 = K; Us.Add(*PIn);
					}
					if (bSame && K0 >= 0)
					{
						bool bUC = false, bUS = false; TArray<float> UCs; FExpressionInput UBase;
						if (GatherVecSource(Us, Zs, bUC, UCs, bUS, UBase) && !bUC && !bUS)
						{
							UMaterialExpression* NewU = nullptr; FExpressionInput* DIn = nullptr;
							switch (K0)
							{
							case 0: { auto* X = NewObject<UMaterialExpressionSaturate>(Mat);   NewU = X; DIn = &X->Input; break; }
							case 1: { auto* X = NewObject<UMaterialExpressionOneMinus>(Mat);   NewU = X; DIn = &X->Input; break; }
							case 2: { auto* X = NewObject<UMaterialExpressionAbs>(Mat);        NewU = X; DIn = &X->Input; break; }
							case 3: { auto* X = NewObject<UMaterialExpressionFrac>(Mat);       NewU = X; DIn = &X->Input; break; }
							case 4: { auto* X = NewObject<UMaterialExpressionFloor>(Mat);      NewU = X; DIn = &X->Input; break; }
							case 5: { auto* X = NewObject<UMaterialExpressionCeil>(Mat);       NewU = X; DIn = &X->Input; break; }
							case 6: { auto* X = NewObject<UMaterialExpressionRound>(Mat);      NewU = X; DIn = &X->Input; break; }
							case 7: { auto* X = NewObject<UMaterialExpressionSquareRoot>(Mat); NewU = X; DIn = &X->Input; break; }
							}
							if (NewU)
							{
								Mat->GetExpressionCollection().AddExpression(NewU);
								float Dummy = 0.0f;
								ConnectGathered(false, UCs, false, UBase, N, *DIn, Dummy);
								ReplaceAllUsesOf(App, NewU);
								++CollapsedCount;
								continue;
							}
						}
					}
				}

				// 2f. Vector Lerp: Append(Lerp(a.x,b.x,t), Lerp(a.y,b.y,t)[, ...]) -> Lerp(A, B, T)
				{
					TArray<FExpressionInput> LAs, LBs, LTs; TArray<float> CAs, CBs, CTs;
					bool bAllLerp = true;
					for (int32 k = 0; k < N; ++k)
					{
						auto* L = Cast<UMaterialExpressionLinearInterpolate>(Lanes[k].Expression);
						if (!L) { bAllLerp = false; break; }
						LAs.Add(L->A); CAs.Add(L->ConstA);
						LBs.Add(L->B); CBs.Add(L->ConstB);
						LTs.Add(L->Alpha); CTs.Add(L->ConstAlpha);
					}
					if (bAllLerp)
					{
						bool bAC = false, bAS = false, bBC = false, bBS = false, bTC = false, bTS = false;
						TArray<float> ACs, BCs, TCs; FExpressionInput ABase, BBase, TBase;
						if (GatherVecSource(LAs, CAs, bAC, ACs, bAS, ABase) &&
						    GatherVecSource(LBs, CBs, bBC, BCs, bBS, BBase) &&
						    GatherVecSource(LTs, CTs, bTC, TCs, bTS, TBase))
						{
							auto IsUniformConstVec = [](const TArray<float>& Cs) -> bool
							{
								for (int32 k = 1; k < Cs.Num(); ++k)
									if (!FMath::IsNearlyEqual(Cs[0], Cs[k], 1e-6f)) return false;
								return true;
							};
							const bool bAWide = (!bAC && !bAS) || (bAC && !IsUniformConstVec(ACs));
							const bool bBWide = (!bBC && !bBS) || (bBC && !IsUniformConstVec(BCs));
							const bool bTWide = (!bTC && !bTS) || (bTC && !IsUniformConstVec(TCs));
							if (bAWide || bBWide || bTWide)
							{
								if (auto* VLerp = NewObject<UMaterialExpressionLinearInterpolate>(Mat))
								{
									Mat->GetExpressionCollection().AddExpression(VLerp);
									ConnectGathered(bAC, ACs, bAS, ABase, N, VLerp->A, VLerp->ConstA);
									ConnectGathered(bBC, BCs, bBS, BBase, N, VLerp->B, VLerp->ConstB);
									ConnectGathered(bTC, TCs, bTS, TBase, N, VLerp->Alpha, VLerp->ConstAlpha);
									ReplaceAllUsesOf(App, VLerp);
									++CollapsedCount;
									continue;
								}
							}
						}
					}
				}
			}

			// Pass 3: Collapse DotProduct (dp2/dp3/dp4 from scalarized Add(Mul(...)) trees!),
			//         Normalize (Div(V,Sqrt(Dot)) / Mul(V,Rsq(Dot))), Distance, Length, Clamp
			// Iterate in reverse topological order so outer dp4/dp3 nodes collapse BEFORE inner dp2 sub-adds!
			RefreshSnapshot(Snapshot);
			for (int32 Si = Snapshot.Num() - 1; Si >= 0; --Si)
			{
				UMaterialExpression* E = Snapshot[Si];
				if (!E) continue;

				// 3a. Extend DotProduct(V.xy, W.xy) + Mul(V.z, W.z) -> DotProduct(V.xyz, W.xyz) (and dp3 -> dp4)
				if (auto* AddRoot = Cast<UMaterialExpressionAdd>(E))
				{
					bool bExtendedDot = false;
					for (int32 Flip = 0; Flip < 2 && !bExtendedDot; ++Flip)
					{
						auto* Dot = Cast<UMaterialExpressionDotProduct>(Flip == 0 ? AddRoot->A.Expression : AddRoot->B.Expression);
						auto* Mul = Cast<UMaterialExpressionMultiply>(Flip == 0 ? AddRoot->B.Expression : AddRoot->A.Expression);
						if (!Dot || !Mul || !Dot->A.Expression || !Dot->B.Expression || !Mul->A.Expression || !Mul->B.Expression) continue;
						const int32 DN = InferInputChannels(Dot->A);
						if (DN != 2 && DN != 3) continue;
						if (InferInputChannels(Dot->B) != DN) continue;
						FExpressionInput DA = Dot->A, DB = Dot->B;
						if (auto* MA = Cast<UMaterialExpressionComponentMask>(DA.Expression); MA && MA->Input.Expression)
						{
							if ((DN == 2 && MA->R && MA->G && !MA->B && !MA->A) || (DN == 3 && MA->R && MA->G && MA->B && !MA->A))
								DA = MA->Input;
						}
						if (auto* MB = Cast<UMaterialExpressionComponentMask>(DB.Expression); MB && MB->Input.Expression)
						{
							if ((DN == 2 && MB->R && MB->G && !MB->B && !MB->A) || (DN == 3 && MB->R && MB->G && MB->B && !MB->A))
								DB = MB->Input;
						}
						if (InferInputChannels(DA) < DN + 1 || InferInputChannels(DB) < DN + 1) continue;
						for (int32 MFlip = 0; MFlip < 2 && !bExtendedDot; ++MFlip)
						{
							FExpressionInput MA2, MB2; int32 AxA = -1, AxB = -1;
							if (ExtractMaskedAxis(MFlip == 0 ? Mul->A : Mul->B, MA2, AxA) && AxA == DN && SameInputRef(MA2, DA) &&
							    ExtractMaskedAxis(MFlip == 0 ? Mul->B : Mul->A, MB2, AxB) && AxB == DN && SameInputRef(MB2, DB))
							{
								const int32 NewN = DN + 1;
								if (auto* NewDot = NewObject<UMaterialExpressionDotProduct>(Mat))
								{
									Mat->GetExpressionCollection().AddExpression(NewDot);
									if (InferInputChannels(DA) == NewN) CopyInput(DA, NewDot->A);
									else NewDot->A.Connect(0, MakeMaskNode(DA, 1, 1, NewN >= 3 ? 1 : 0, NewN >= 4 ? 1 : 0));
									if (InferInputChannels(DB) == NewN) CopyInput(DB, NewDot->B);
									else NewDot->B.Connect(0, MakeMaskNode(DB, 1, 1, NewN >= 3 ? 1 : 0, NewN >= 4 ? 1 : 0));
									ReplaceAllUsesOf(AddRoot, NewDot);
									++CollapsedCount;
									bExtendedDot = true;
								}
							}
						}
					}
					if (bExtendedDot) continue;
				}

				// 3a2. Scalarized DotProduct (2, 3, or 4 Add(Mul(a.i, b.i)) terms)
				if (auto* AddRoot = Cast<UMaterialExpressionAdd>(E))
				{
					TArray<UMaterialExpression*> Terms;
					bool bValidTree = true;
					TArray<UMaterialExpression*> Stack;
					Stack.Add(AddRoot);
					while (Stack.Num() > 0 && bValidTree)
					{
						UMaterialExpression* Cur = Stack.Last();
						Stack.Pop();
						if (Terms.Num() > 4) { bValidTree = false; break; }
						if (auto* A = Cast<UMaterialExpressionAdd>(Cur))
						{
							if (!A->A.Expression || !A->B.Expression) { bValidTree = false; break; }
							Stack.Add(A->B.Expression);
							Stack.Add(A->A.Expression);
						}
						else
						{
							Terms.Add(Cur);
						}
					}
					const int32 N = Terms.Num();
					if (bValidTree && N >= 2 && N <= 4)
					{
						// Check all terms are Multiply
						TArray<UMaterialExpressionMultiply*> Muls;
						bool bAllMul = true;
						for (UMaterialExpression* T : Terms)
						{
							auto* M = Cast<UMaterialExpressionMultiply>(T);
							if (!M || (!M->A.Expression && !M->B.Expression)) { bAllMul = false; break; }
							Muls.Add(M);
						}
						if (bAllMul)
						{
							// Match against BaseA (masked axes 0..N-1 unique) and BaseB (masked axes 0..N-1 unique, or constant vec!)
							auto TryDot = [&](bool bAllowConstB) -> bool
							{
								FExpressionInput BaseA, BaseB;
								bool bHaveA = false, bHaveB = false;
								uint32 UsedAxes = 0;
								TArray<float> ConstB;
								ConstB.SetNumZeroed(N);

								for (int32 k = 0; k < N; ++k)
								{
									auto* M = Muls[k];
									FExpressionInput CandA, CandB;
									int32 AxA = -1, AxB = -1;
									float CV = 0.0f;
									bool bMatchedTerm = false;

									for (int32 Flip = 0; Flip < 2 && !bMatchedTerm; ++Flip)
									{
										const FExpressionInput& In1 = Flip == 0 ? M->A : M->B;
										const FExpressionInput& In2 = Flip == 0 ? M->B : M->A;
										const float C2 = Flip == 0 ? M->ConstB : M->ConstA;
										if (!ExtractMaskedAxis(In1, CandA, AxA) || AxA >= N) continue;
										if (bHaveA && !SameInputRef(CandA, BaseA)) continue;
										if (UsedAxes & (1u << AxA)) continue;

										if (!bAllowConstB)
										{
											if (!ExtractMaskedAxis(In2, CandB, AxB) || AxB != AxA) continue;
											if (bHaveB && !SameInputRef(CandB, BaseB)) continue;
											bMatchedTerm = true;
										}
										else
										{
											if (!GetInlineOrConst(In2, C2, CV)) continue;
											ConstB[AxA] = CV;
											bMatchedTerm = true;
										}
									}
									if (!bMatchedTerm) return false;
									if (!bHaveA) { BaseA = CandA; bHaveA = true; }
									if (!bAllowConstB && !bHaveB) { BaseB = CandB; bHaveB = true; }
									UsedAxes |= (1u << AxA);
								}

								const uint32 FullMask = (1u << N) - 1u;
								if (UsedAxes != FullMask || !bHaveA || InferInputChannels(BaseA) < N) return false;
								if (!bAllowConstB && (!bHaveB || InferInputChannels(BaseB) < N)) return false;

								if (auto* Dot = NewObject<UMaterialExpressionDotProduct>(Mat))
								{
									Mat->GetExpressionCollection().AddExpression(Dot);
									if (InferInputChannels(BaseA) == N) CopyInput(BaseA, Dot->A);
									else Dot->A.Connect(0, MakeMaskNode(BaseA, 1, N >= 2 ? 1 : 0, N >= 3 ? 1 : 0, N >= 4 ? 1 : 0));
									if (bAllowConstB)
									{
										Dot->B.Connect(0, MakeConstVec(ConstB));
									}
									else
									{
										if (InferInputChannels(BaseB) == N) CopyInput(BaseB, Dot->B);
										else Dot->B.Connect(0, MakeMaskNode(BaseB, 1, N >= 2 ? 1 : 0, N >= 3 ? 1 : 0, N >= 4 ? 1 : 0));
									}
									ReplaceAllUsesOf(AddRoot, Dot);
									++CollapsedCount;
									return true;
								}
								return false;
							};

							if (TryDot(false) || (N >= 2 && N <= 3 && TryDot(true)))
								continue;
						}
					}
				}

				// 3b. Normalize: Div(V, Sqrt(Dot(V,V))) OR Mul(V, Div(1, Sqrt(Dot(V,V)))) OR Mul(V, Pow(Dot(V,V), -0.5))
				if (auto* Div = Cast<UMaterialExpressionDivide>(E))
				{
					if (Div->A.Expression && Div->B.Expression)
					{
						if (auto* Sqrt = Cast<UMaterialExpressionSquareRoot>(Div->B.Expression))
						{
							FExpressionInput NormVec;
							if (UnwrapNormDot(Sqrt->Input.Expression, NormVec) && SameInputRef(NormVec, Div->A))
							{
								if (auto* Norm = NewObject<UMaterialExpressionNormalize>(Mat))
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
				if (auto* Mul = Cast<UMaterialExpressionMultiply>(E))
				{
					if (Mul->A.Expression && Mul->B.Expression)
					{
						FExpressionInput Va;
						if (ExtractRsqOfDotSelf(Mul->B.Expression, Va) && SameInputRef(Va, Mul->A))
						{
							if (auto* Norm = NewObject<UMaterialExpressionNormalize>(Mat))
							{
								Mat->GetExpressionCollection().AddExpression(Norm);
								CopyInput(Mul->A, Norm->VectorInput);
								ReplaceAllUsesOf(Mul, Norm);
								++CollapsedCount;
								continue;
							}
						}
						if (ExtractRsqOfDotSelf(Mul->A.Expression, Va) && SameInputRef(Va, Mul->B))
						{
							if (auto* Norm = NewObject<UMaterialExpressionNormalize>(Mat))
							{
								Mat->GetExpressionCollection().AddExpression(Norm);
								CopyInput(Mul->B, Norm->VectorInput);
								ReplaceAllUsesOf(Mul, Norm);
								++CollapsedCount;
								continue;
							}
						}
					}
				}

				// 3c. Distance / Length: Sqrt(Dot(Sub(A,B), Sub(A,B))) -> Distance(A,B); Sqrt(Dot(V,V)) -> Length(V)
				if (auto* Sqrt = Cast<UMaterialExpressionSquareRoot>(E))
				{
					FExpressionInput Vec;
					if (ExtractDotSelfVec(Sqrt->Input.Expression, Vec))
					{
						if (auto* Sub = Cast<UMaterialExpressionSubtract>(Vec.Expression))
						{
							if (Sub->A.Expression && Sub->B.Expression)
							{
								if (auto* Dist = NewObject<UMaterialExpressionDistance>(Mat))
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
						if (InferInputChannels(Vec) >= 2)
						{
							if (auto* Len = NewObject<UMaterialExpressionLength>(Mat))
							{
								Mat->GetExpressionCollection().AddExpression(Len);
								CopyInput(Vec, Len->Input);
								ReplaceAllUsesOf(Sqrt, Len);
								++CollapsedCount;
								continue;
							}
						}
					}
				}
			}

			// Pass 3d: Scalarized Normalize / CameraVectorWS lanes:
			//   Mul(Mask(V, k), Rsq(Dot(V, V))) -> Mask(Normalize(V), k)  (shared Normalize node per V!)
			//   Mul(Neg(Mask(WP_CamRel, k)), Rsq(Dot(WP_CamRel, WP_CamRel))) -> Mask(CameraVectorWS, k)
			{
				UMaterialExpressionCameraVectorWS* SharedCamVec = nullptr;
				TMap<UMaterialExpression*, UMaterialExpressionNormalize*> SharedNormByVec;
				RefreshSnapshot(Snapshot);
				for (UMaterialExpression* E : Snapshot)
				{
					auto* Mul = Cast<UMaterialExpressionMultiply>(E);
					if (!Mul || !Mul->A.Expression || !Mul->B.Expression) continue;
					FExpressionInput Va, Vb, UnNeg; int32 Ax = -1;
					const bool bAIsRsq = ExtractRsqOfDotSelf(Mul->A.Expression, Va);
					const bool bBIsRsq = !bAIsRsq && ExtractRsqOfDotSelf(Mul->B.Expression, Va);
					if (!bAIsRsq && !bBIsRsq) continue;
					if (!Va.Expression || InferInputChannels(Va) < 2) continue;
					const FExpressionInput& CompIn = bAIsRsq ? Mul->B : Mul->A;
					const bool bIsNeg = ExtractNegatedOperand(CompIn.Expression, UnNeg);
					const FExpressionInput& EffComp = bIsNeg ? UnNeg : CompIn;
					if (!ExtractMaskedAxis(EffComp, Vb, Ax) || Ax < 0 || Ax > 3 || !SameInputRef(Va, Vb)) continue;

					if (bIsNeg && InferInputChannels(Va) == 3 && MakeCamRelWpCheck(Va.Expression))
					{
						if (!SharedCamVec)
						{
							SharedCamVec = NewObject<UMaterialExpressionCameraVectorWS>(Mat);
							if (SharedCamVec) Mat->GetExpressionCollection().AddExpression(SharedCamVec);
						}
						if (SharedCamVec)
						{
							FExpressionInput CamIn; CamIn.Connect(0, SharedCamVec);
							if (auto* M = MakeMaskNode(CamIn, Ax == 0, Ax == 1, Ax == 2, Ax == 3))
							{
								ReplaceAllUsesOf(Mul, M);
								++CollapsedCount;
							}
						}
					}
					else if (!bIsNeg)
					{
						UMaterialExpressionNormalize* Norm = nullptr;
						if (UMaterialExpressionNormalize** Found = SharedNormByVec.Find(Va.Expression))
							Norm = *Found;
						else
						{
							Norm = NewObject<UMaterialExpressionNormalize>(Mat);
							if (Norm)
							{
								Mat->GetExpressionCollection().AddExpression(Norm);
								CopyInput(Va, Norm->VectorInput);
								SharedNormByVec.Add(Va.Expression, Norm);
							}
						}
						if (Norm)
						{
							FExpressionInput NIn; NIn.Connect(0, Norm);
							if (auto* M = MakeMaskNode(NIn, Ax == 0, Ax == 1, Ax == 2, Ax == 3))
							{
								ReplaceAllUsesOf(Mul, M);
								++CollapsedCount;
							}
						}
					}
				}
			}

			// Pass 4: Lerp (A + (B-A)*alpha, (B-A)*alpha + A, AND A*(1-alpha) + B*alpha, incl. inline ConstA/ConstB!)
			RefreshSnapshot(Snapshot);
			for (UMaterialExpression* E : Snapshot)
			{
				auto* AddNode = Cast<UMaterialExpressionAdd>(E);
				if (!AddNode) continue;
				bool bMatchedLerp = false;

				// 4a. Add(A, Mul(Sub(B, A), Alpha))
				for (int32 Flip = 0; Flip < 2 && !bMatchedLerp; ++Flip)
				{
					const FExpressionInput& BaseIn = Flip == 0 ? AddNode->A : AddNode->B;
					const float BaseC = Flip == 0 ? AddNode->ConstA : AddNode->ConstB;
					auto* Mul = Cast<UMaterialExpressionMultiply>(Flip == 0 ? AddNode->B.Expression : AddNode->A.Expression);
					if (!Mul) continue;
					for (int32 MFlip = 0; MFlip < 2 && !bMatchedLerp; ++MFlip)
					{
						auto* Sub = Cast<UMaterialExpressionSubtract>(MFlip == 0 ? Mul->A.Expression : Mul->B.Expression);
						const FExpressionInput& AlphaIn = MFlip == 0 ? Mul->B : Mul->A;
						const float AlphaC = MFlip == 0 ? Mul->ConstB : Mul->ConstA;
						if (!Sub) continue;
						bool bSameA = false;
						float SubBC = 0.0f, BaseCV = 0.0f;
						if (BaseIn.Expression && Sub->B.Expression && SameInputRef(Sub->B, BaseIn)) bSameA = true;
						else if (GetInlineOrConst(BaseIn, BaseC, BaseCV) && GetInlineOrConst(Sub->B, Sub->ConstB, SubBC) && FMath::IsNearlyEqual(BaseCV, SubBC, 1e-5f)) bSameA = true;
						if (!bSameA) continue;
						const int32 MaxVec = FMath::Max(BaseIn.Expression ? InferInputChannels(BaseIn) : 1, Sub->A.Expression ? InferInputChannels(Sub->A) : 1);
						if (AlphaIn.Expression && InferInputChannels(AlphaIn) > MaxVec) continue;
						if (auto* Lerp = NewObject<UMaterialExpressionLinearInterpolate>(Mat))
						{
							Mat->GetExpressionCollection().AddExpression(Lerp);
							CopyInputOrConst(BaseIn, BaseC, Lerp->A, Lerp->ConstA);
							CopyInputOrConst(Sub->A, Sub->ConstA, Lerp->B, Lerp->ConstB);
							CopyInputOrConst(AlphaIn, AlphaC, Lerp->Alpha, Lerp->ConstAlpha);
							ReplaceAllUsesOf(AddNode, Lerp);
							++CollapsedCount;
							bMatchedLerp = true;
						}
					}
				}
				if (bMatchedLerp) continue;

				// 4b. Add(Mul(A, OneMinus(Alpha)), Mul(B, Alpha))
				auto* Mul1 = Cast<UMaterialExpressionMultiply>(AddNode->A.Expression);
				auto* Mul2 = Cast<UMaterialExpressionMultiply>(AddNode->B.Expression);
				if (Mul1 && Mul2)
				{
					for (int32 F1 = 0; F1 < 2 && !bMatchedLerp; ++F1)
					{
						auto* OM = Cast<UMaterialExpressionOneMinus>(F1 == 0 ? Mul1->B.Expression : Mul1->A.Expression);
						auto* OmM = Mul1;
						auto* AlM = Mul2;
						if (!OM)
						{
							OM = Cast<UMaterialExpressionOneMinus>(F1 == 0 ? Mul2->B.Expression : Mul2->A.Expression);
							OmM = Mul2; AlM = Mul1;
						}
						if (!OM || !OM->Input.Expression) continue;
						const FExpressionInput& AIn = (OmM->A.Expression == OM) ? OmM->B : OmM->A;
						const float AC = (OmM->A.Expression == OM) ? OmM->ConstB : OmM->ConstA;
						const FExpressionInput* BIn = nullptr; float BC = 0.0f;
						if (AlM->A.Expression && SameInputRef(AlM->A, OM->Input)) { BIn = &AlM->B; BC = AlM->ConstB; }
						else if (AlM->B.Expression && SameInputRef(AlM->B, OM->Input)) { BIn = &AlM->A; BC = AlM->ConstA; }
						if (!BIn) continue;
						const int32 MaxVec = FMath::Max(AIn.Expression ? InferInputChannels(AIn) : 1, BIn->Expression ? InferInputChannels(*BIn) : 1);
						if (InferInputChannels(OM->Input) > MaxVec) continue;
						if (auto* Lerp = NewObject<UMaterialExpressionLinearInterpolate>(Mat))
						{
							Mat->GetExpressionCollection().AddExpression(Lerp);
							CopyInputOrConst(AIn, AC, Lerp->A, Lerp->ConstA);
							CopyInputOrConst(*BIn, BC, Lerp->B, Lerp->ConstB);
							CopyInput(OM->Input, Lerp->Alpha);
							ReplaceAllUsesOf(AddNode, Lerp);
							++CollapsedCount;
							bMatchedLerp = true;
						}
					}
				}
			}

			// Pass 5: Vector Panner, SmoothStep, Desaturation, Fresnel, FlattenNormal, CheapContrast
			RefreshSnapshot(Snapshot);
			for (UMaterialExpression* E : Snapshot)
			{
				if (!E) continue;

				// 5a. Vector Panner: Add(UV, [Frac](Mul(Time, Speed)))
				if (auto* AddNode = Cast<UMaterialExpressionAdd>(E))
				{
					if (AddNode->A.Expression && AddNode->B.Expression)
					{
						FPanLane P;
						bool bOk = false;
						UMaterialExpression* TimeSide = nullptr;
						const FExpressionInput* CoordIn = nullptr;
						if (DecomposeTimeTerm(AddNode->B, P.TimeNode, P.Speed, P.SpeedConst, P.bSpeedIsConst, P.bHasFrac))
						{
							CoordIn = &AddNode->A; TimeSide = AddNode->B.Expression; bOk = true;
						}
						else if (DecomposeTimeTerm(AddNode->A, P.TimeNode, P.Speed, P.SpeedConst, P.bSpeedIsConst, P.bHasFrac))
						{
							CoordIn = &AddNode->B; TimeSide = AddNode->A.Expression; bOk = true;
						}
						if (bOk && CoordIn && CoordIn->Expression && P.TimeNode && (!P.bHasFrac || AllConsumersAreWrapTexSample(AddNode)))
						{
							UMaterialExpressionTextureCoordinate* TC = UnwrapMaskToTexCoord(CoordIn->Expression);
							const auto* RawMul = Cast<UMaterialExpressionMultiply>(TimeSide);
							if (!RawMul && Cast<UMaterialExpressionComponentMask>(TimeSide))
								RawMul = Cast<UMaterialExpressionMultiply>(Cast<UMaterialExpressionComponentMask>(TimeSide)->Input.Expression);
							if (!RawMul && Cast<UMaterialExpressionFrac>(TimeSide))
								RawMul = Cast<UMaterialExpressionMultiply>(Cast<UMaterialExpressionFrac>(TimeSide)->Input.Expression);
							const FExpressionInput* SpeedSrc = nullptr;
							if (RawMul) SpeedSrc = (Cast<UMaterialExpressionTime>(RawMul->A.Expression) ? &RawMul->B : &RawMul->A);
							const bool bIs2DSpeed = SpeedSrc && (Cast<UMaterialExpressionConstant2Vector>(SpeedSrc->Expression) || Cast<UMaterialExpressionConstant4Vector>(SpeedSrc->Expression) || InferInputChannels(*SpeedSrc) == 2);
							if ((TC || InferInputChannels(*CoordIn) == 2) && bIs2DSpeed)
							{
								if (auto* Panner = NewObject<UMaterialExpressionPanner>(Mat))
								{
									Mat->GetExpressionCollection().AddExpression(Panner);
									if (TC) Panner->Coordinate.Connect(0, TC);
									else CopyInput(*CoordIn, Panner->Coordinate);
									Panner->Time.Connect(0, P.TimeNode);
									if (const auto* C2 = Cast<UMaterialExpressionConstant2Vector>(SpeedSrc->Expression))
									{
										Panner->SpeedX = C2->R; Panner->SpeedY = C2->G;
									}
									else if (const auto* C4 = Cast<UMaterialExpressionConstant4Vector>(SpeedSrc->Expression))
									{
										const auto* OuterM = Cast<UMaterialExpressionComponentMask>(TimeSide);
										if (OuterM && OuterM->B && OuterM->A && !OuterM->R && !OuterM->G)
										{ Panner->SpeedX = C4->Constant.B; Panner->SpeedY = C4->Constant.A; }
										else
										{ Panner->SpeedX = C4->Constant.R; Panner->SpeedY = C4->Constant.G; }
									}
									else
									{
										CopyInput(*SpeedSrc, Panner->Speed);
									}
									ReplaceAllUsesOf(AddNode, Panner);
									++CollapsedCount;
									continue;
								}
							}
						}
					}
				}

				// 5b. SmoothStep: Mul(Mul(T, T), Add(Mul(T, -2), 3)) or Sub(3, Mul(T, 2)) where T is already Saturate(...)
				if (auto* MulRoot = Cast<UMaterialExpressionMultiply>(E))
				{
					if (MulRoot->A.Expression && MulRoot->B.Expression)
					{
						for (int32 Flip = 0; Flip < 2; ++Flip)
						{
							auto* Sq = Cast<UMaterialExpressionMultiply>(Flip == 0 ? MulRoot->A.Expression : MulRoot->B.Expression);
							UMaterialExpression* Lin = Flip == 0 ? MulRoot->B.Expression : MulRoot->A.Expression;
							if (!Sq || !Sq->A.Expression || !Sq->B.Expression || !SameInputRef(Sq->A, Sq->B)) continue;
							auto* SatT = Cast<UMaterialExpressionSaturate>(Sq->A.Expression);
							if (!SatT || !SatT->Input.Expression) continue;
							bool bMatchedLin = false;
							if (auto* Sub = Cast<UMaterialExpressionSubtract>(Lin))
							{
								float Three = 0.0f, Two = 0.0f;
								auto* TwoM = Cast<UMaterialExpressionMultiply>(Sub->B.Expression);
								if (TwoM && GetInlineOrConst(Sub->A, Sub->ConstA, Three) && FMath::IsNearlyEqual(Three, 3.0f, 0.01f))
								{
									if ((SameInputRef(TwoM->A, Sq->A) && GetInlineOrConst(TwoM->B, TwoM->ConstB, Two) && FMath::IsNearlyEqual(Two, 2.0f, 0.01f)) ||
									    (SameInputRef(TwoM->B, Sq->A) && GetInlineOrConst(TwoM->A, TwoM->ConstA, Two) && FMath::IsNearlyEqual(Two, 2.0f, 0.01f)))
										bMatchedLin = true;
								}
							}
							else if (auto* Add = Cast<UMaterialExpressionAdd>(Lin))
							{
								for (int32 AF = 0; AF < 2 && !bMatchedLin; ++AF)
								{
									float Three = 0.0f, NegTwo = 0.0f;
									auto* TwoM = Cast<UMaterialExpressionMultiply>(AF == 0 ? Add->A.Expression : Add->B.Expression);
									if (TwoM && GetInlineOrConst(AF == 0 ? Add->B : Add->A, AF == 0 ? Add->ConstB : Add->ConstA, Three) && FMath::IsNearlyEqual(Three, 3.0f, 0.01f))
									{
										if ((SameInputRef(TwoM->A, Sq->A) && GetInlineOrConst(TwoM->B, TwoM->ConstB, NegTwo) && FMath::IsNearlyEqual(NegTwo, -2.0f, 0.01f)) ||
										    (SameInputRef(TwoM->B, Sq->A) && GetInlineOrConst(TwoM->A, TwoM->ConstA, NegTwo) && FMath::IsNearlyEqual(NegTwo, -2.0f, 0.01f)))
											bMatchedLin = true;
									}
								}
							}
							if (bMatchedLin)
							{
								if (auto* SS = NewObject<UMaterialExpressionSmoothStep>(Mat))
								{
									Mat->GetExpressionCollection().AddExpression(SS);
									SS->ConstMin = 0.0f;
									SS->ConstMax = 1.0f;
									CopyInput(SatT->Input, SS->Value);
									// Also unwrap Saturate((X - Mn) / (Mx - Mn)) into SmoothStep(Mn, Mx, X)
									if (auto* Div = Cast<UMaterialExpressionDivide>(SatT->Input.Expression))
									{
										float InvSpan = 0.0f, Mn = 0.0f;
										if (auto* SubX = Cast<UMaterialExpressionSubtract>(Div->A.Expression);
										    SubX && SubX->A.Expression && GetInlineOrConst(SubX->B, SubX->ConstB, Mn) &&
										    GetInlineOrConst(Div->B, Div->ConstB, InvSpan) && InvSpan > 1e-5f)
										{
											SS->ConstMin = Mn;
											SS->ConstMax = Mn + InvSpan;
											CopyInput(SubX->A, SS->Value);
										}
									}
									ReplaceAllUsesOf(MulRoot, SS);
									++CollapsedCount;
									break;
								}
							}
						}
					}
				}

				// 5b2. ConstantBiasScale for classic normal unpack (x*2 - 1) and pack (x*0.5 + 0.5)
				if (auto* SubCbs = Cast<UMaterialExpressionSubtract>(E))
				{
					float One = 0.0f, Two = 0.0f;
					auto* Mul2 = Cast<UMaterialExpressionMultiply>(SubCbs->A.Expression);
					if (Mul2 && Mul2->A.Expression && GetInlineOrConst(SubCbs->B, SubCbs->ConstB, One) && FMath::IsNearlyEqual(One, 1.0f, 1e-4f) &&
					    GetInlineOrConst(Mul2->B, Mul2->ConstB, Two) && FMath::IsNearlyEqual(Two, 2.0f, 1e-4f))
					{
						if (auto* Cbs = NewObject<UMaterialExpressionConstantBiasScale>(Mat))
						{
							Mat->GetExpressionCollection().AddExpression(Cbs);
							CopyInput(Mul2->A, Cbs->Input);
							Cbs->Bias = -0.5f;
							Cbs->Scale = 2.0f;
							ReplaceAllUsesOf(SubCbs, Cbs);
							++CollapsedCount;
							continue;
						}
					}
				}
				if (auto* AddCbs = Cast<UMaterialExpressionAdd>(E))
				{
					for (int32 AF = 0; AF < 2; ++AF)
					{
						float Bv = 0.0f, Sv = 0.0f;
						auto* MulK = Cast<UMaterialExpressionMultiply>(AF == 0 ? AddCbs->A.Expression : AddCbs->B.Expression);
						if (!MulK || !MulK->A.Expression) continue;
						if (!GetInlineOrConst(AF == 0 ? AddCbs->B : AddCbs->A, AF == 0 ? AddCbs->ConstB : AddCbs->ConstA, Bv)) continue;
						if (!GetInlineOrConst(MulK->B, MulK->ConstB, Sv)) continue;
						const bool bUnpack = FMath::IsNearlyEqual(Sv, 2.0f, 1e-4f) && FMath::IsNearlyEqual(Bv, -1.0f, 1e-4f);
						const bool bPack = FMath::IsNearlyEqual(Sv, 0.5f, 1e-4f) && FMath::IsNearlyEqual(Bv, 0.5f, 1e-4f);
						if (bUnpack || bPack)
						{
							if (auto* Cbs = NewObject<UMaterialExpressionConstantBiasScale>(Mat))
							{
								Mat->GetExpressionCollection().AddExpression(Cbs);
								CopyInput(MulK->A, Cbs->Input);
								Cbs->Bias = bUnpack ? -0.5f : 1.0f;
								Cbs->Scale = Sv;
								ReplaceAllUsesOf(AddCbs, Cbs);
								++CollapsedCount;
								break;
							}
						}
					}
				}

				// 5c. Desaturation: DotProduct(Color, (0.3, 0.59, 0.11)) or (0.2126, 0.7152, 0.0722) -> UMaterialExpressionDesaturation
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
								LumaVec = FLinearColor(LC3->Constant.R, LC3->Constant.G, LC3->Constant.B, 0.0f);
							else if (const UMaterialExpressionConstant4Vector* LC4 = Cast<UMaterialExpressionConstant4Vector>(LumaExpr))
								LumaVec = FLinearColor(LC4->Constant.R, LC4->Constant.G, LC4->Constant.B, 0.0f);
							if (UMaterialExpressionDesaturation* Desat = NewObject<UMaterialExpressionDesaturation>(Mat))
							{
								Desat->LuminanceFactors = LumaVec;
								Mat->GetExpressionCollection().AddExpression(Desat);
								CopyInput(bBIsLuma ? DotNode->A : DotNode->B, Desat->Input);
								ReplaceAllUsesOf(DotNode, Desat);
								++CollapsedCount;
								++FoldedDesat;
								continue;
							}
						}
					}
				}

				// 5c2. Desaturation WITH connected Fraction: Lerp(Color, Desat_no_frac(Color), Frac) -> Desat(Color, Frac)
				if (UMaterialExpressionLinearInterpolate* LerpD = Cast<UMaterialExpressionLinearInterpolate>(E))
				{
					if (LerpD->A.Expression && LerpD->B.Expression)
					{
						if (auto* InnerDesat = Cast<UMaterialExpressionDesaturation>(LerpD->B.Expression);
						    InnerDesat && !InnerDesat->Fraction.Expression && InnerDesat->Input.Expression &&
						    SameInputRef(InnerDesat->Input, LerpD->A))
						{
							if (auto* FullDesat = NewObject<UMaterialExpressionDesaturation>(Mat))
							{
								FullDesat->LuminanceFactors = InnerDesat->LuminanceFactors;
								Mat->GetExpressionCollection().AddExpression(FullDesat);
								CopyInput(LerpD->A, FullDesat->Input);
								if (LerpD->Alpha.Expression) CopyInput(LerpD->Alpha, FullDesat->Fraction);
								else FullDesat->Fraction.Connect(0, MakeConstNode(LerpD->ConstAlpha));
								ReplaceAllUsesOf(LerpD, FullDesat);
								++CollapsedCount;
								++FoldedDesat;
								continue;
							}
						}
					}
				}

				// 5d. Fresnel: Power(OneMinus(Saturate|Max(Dot(N, V), 0)), Exp) -> UMaterialExpressionFresnel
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
							float Z = 0.0f;
							if (GetInlineOrConst(InnerMax->B, InnerMax->ConstB, Z) && FMath::IsNearlyZero(Z))
								Inner = InnerMax->A.Expression;
							else if (GetInlineOrConst(InnerMax->A, InnerMax->ConstA, Z) && FMath::IsNearlyZero(Z))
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
									if (PowNode->Exponent.Expression) CopyInput(PowNode->Exponent, Fresnel->ExponentIn);
									else Fresnel->Exponent = PowNode->ConstExponent;
									ReplaceAllUsesOf(PowNode, Fresnel);
									++CollapsedCount;
									continue;
								}
							}
						}
					}
				}

				// 5e. Fold Fresnel BaseReflectFraction MAD: Add(Mul(Fresnel, 1 - F0), F0) -> Fresnel(BaseReflectFraction = F0)
				if (UMaterialExpressionAdd* AddN = Cast<UMaterialExpressionAdd>(E))
				{
					UMaterialExpressionMultiply* MulN = Cast<UMaterialExpressionMultiply>(AddN->A.Expression);
					float F0 = 0.0f;
					bool bHaveF0 = MulN && GetInlineOrConst(AddN->B, AddN->ConstB, F0);
					if (!bHaveF0)
					{
						MulN = Cast<UMaterialExpressionMultiply>(AddN->B.Expression);
						bHaveF0 = MulN && GetInlineOrConst(AddN->A, AddN->ConstA, F0);
					}
					if (bHaveF0 && F0 > 0.001f && F0 < 0.999f)
					{
						UMaterialExpressionFresnel* Fres = Cast<UMaterialExpressionFresnel>(MulN->A.Expression);
						float Scale = 0.0f;
						bool bHaveScale = Fres && GetInlineOrConst(MulN->B, MulN->ConstB, Scale);
						if (!bHaveScale)
						{
							Fres = Cast<UMaterialExpressionFresnel>(MulN->B.Expression);
							bHaveScale = Fres && GetInlineOrConst(MulN->A, MulN->ConstA, Scale);
						}
						if (bHaveScale && FMath::IsNearlyEqual(Scale + F0, 1.0f, 0.01f))
						{
							Fres->BaseReflectFraction = F0;
							ReplaceAllUsesOf(AddN, Fres);
							++CollapsedCount;
							continue;
						}
					}
				}

#if !defined(UEXPLORER_HEADLESS)
				// 5f. FlattenNormal: Lerp(Normal, (0, 0, 1), Flatness) -> Engine MF FlattenNormal
				if (UMaterialExpressionLinearInterpolate* Lerp = Cast<UMaterialExpressionLinearInterpolate>(E))
				{
					if (Lerp->A.Expression && Lerp->B.Expression && IsConst3Near(Lerp->B.Expression, 0.0f, 0.0f, 1.0f, 0.01f))
					{
						TArray<FEngineMFBinding> Binds;
						Binds.Add({ TEXT("Normal"), nullptr, &Lerp->A, 0.0f, true });
						Binds.Add({ TEXT("Flatness"), nullptr, Lerp->Alpha.Expression ? &Lerp->Alpha : nullptr, Lerp->ConstAlpha, Lerp->Alpha.Expression != nullptr });
						if (auto* MFCall = MakeEngineMFCall(TEXT("FlattenNormal"), Binds))
						{
							ReplaceAllUsesOf(Lerp, MFCall);
							++CollapsedCount;
							continue;
						}
					}
				}

				// 5g. CheapContrast / CheapContrast_RGB: Saturate(Lerp(-C, 1+C, In)) OR Saturate(Add(Mul(In, 1+2*C), -C))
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
							InPin = Lerp->Alpha; ContrastVal = -Lerp->ConstA; bMatchedCheapContrast = true;
						}
					}
					else if (UMaterialExpressionAdd* AddN = Cast<UMaterialExpressionAdd>(Sat->Input.Expression))
					{
						float Bias = 0.0f;
						UMaterialExpressionMultiply* MulN = nullptr;
						if (AddN->A.Expression && GetInlineOrConst(AddN->B, AddN->ConstB, Bias) && Bias < -0.001f)
							MulN = Cast<UMaterialExpressionMultiply>(AddN->A.Expression);
						if (MulN && MulN->A.Expression)
						{
							float Scale = 0.0f;
							if (GetInlineOrConst(MulN->B, MulN->ConstB, Scale) && FMath::Abs(Scale - (1.0f - 2.0f * Bias)) <= 0.03f)
							{
								InPin = MulN->A; ContrastVal = -Bias; bMatchedCheapContrast = true;
							}
						}
					}

					if (bMatchedCheapContrast && InPin.Expression)
					{
						const int32 InCh = InferInputChannels(InPin);
						const FName MFKey = (InCh >= 3) ? FName(TEXT("CheapContrast_RGB")) : FName(TEXT("CheapContrast"));
						if (InCh == 1 || InCh == 3)
						{
							TArray<FEngineMFBinding> Binds;
							Binds.Add({ TEXT("In"), TEXT("Input"), &InPin, 0.0f, true });
							Binds.Add({ TEXT("Contrast"), nullptr, nullptr, ContrastVal, false });
							if (auto* MFCall = MakeEngineMFCall(MFKey, Binds))
							{
								ReplaceAllUsesOf(Sat, MFCall);
								++CollapsedCount;
								continue;
							}
						}
					}
				}

				// 5i. RemapValueRange: Lerp(OutLow, OutHigh, Div(Sub(X, InLow), InHigh - InLow))
				if (UMaterialExpressionLinearInterpolate* LerpR = Cast<UMaterialExpressionLinearInterpolate>(E))
				{
					if (auto* DivR = Cast<UMaterialExpressionDivide>(LerpR->Alpha.Expression))
					{
						float InLow = 0.0f, InSpan = 0.0f, OutLow = 0.0f, OutHigh = 0.0f;
						if (auto* SubR = Cast<UMaterialExpressionSubtract>(DivR->A.Expression);
						    SubR && SubR->A.Expression && GetInlineOrConst(SubR->B, SubR->ConstB, InLow) &&
						    GetInlineOrConst(DivR->B, DivR->ConstB, InSpan) && FMath::Abs(InSpan) > 1e-5f &&
						    GetInlineOrConst(LerpR->A, LerpR->ConstA, OutLow) &&
						    GetInlineOrConst(LerpR->B, LerpR->ConstB, OutHigh) &&
						    InferInputChannels(SubR->A) == 1)
						{
							TArray<FEngineMFBinding> Binds;
							Binds.Add({ TEXT("Input"), TEXT("In"), &SubR->A, 0.0f, true });
							Binds.Add({ TEXT("Input Low"), nullptr, nullptr, InLow, false });
							Binds.Add({ TEXT("Input High"), nullptr, nullptr, InLow + InSpan, false });
							Binds.Add({ TEXT("Target Low"), nullptr, nullptr, OutLow, false });
							Binds.Add({ TEXT("Target High"), nullptr, nullptr, OutHigh, false });
							if (auto* MFCall = MakeEngineMFCall(TEXT("RemapValueRange"), Binds))
							{
								ReplaceAllUsesOf(LerpR, MFCall);
								++CollapsedCount;
								continue;
							}
						}
					}
				}

				// 5j. BlendAngleCorrectedNormals: Normalize(Sub(Mul(T, Dot(T, U)), Mul(U, T.z)))
				if (auto* NormB = Cast<UMaterialExpressionNormalize>(E); NormB && NormB->VectorInput.Expression)
				{
					if (auto* SubB = Cast<UMaterialExpressionSubtract>(NormB->VectorInput.Expression); SubB && SubB->A.Expression && SubB->B.Expression)
					{
						auto* MT = Cast<UMaterialExpressionMultiply>(SubB->A.Expression);
						auto* MU = Cast<UMaterialExpressionMultiply>(SubB->B.Expression);
						if (MT && MU && MT->A.Expression && MT->B.Expression && MU->A.Expression && MU->B.Expression)
						{
							UMaterialExpressionDotProduct* DotTU = Cast<UMaterialExpressionDotProduct>(MT->B.Expression);
							const FExpressionInput* TIn = DotTU ? &MT->A : nullptr;
							if (!DotTU) { DotTU = Cast<UMaterialExpressionDotProduct>(MT->A.Expression); TIn = DotTU ? &MT->B : nullptr; }
							if (DotTU && TIn && TIn->Expression && DotTU->A.Expression && DotTU->B.Expression)
							{
								const bool bTIsA = SameInputRef(DotTU->A, *TIn);
								const bool bTIsB = !bTIsA && SameInputRef(DotTU->B, *TIn);
								const FExpressionInput* UIn = bTIsA ? &DotTU->B : (bTIsB ? &DotTU->A : nullptr);
								if (UIn && UIn->Expression)
								{
									FExpressionInput TzBase; int32 TzAx = -1;
									bool bUOk = (SameInputRef(MU->A, *UIn) && ExtractMaskedAxis(MU->B, TzBase, TzAx) && TzAx == 2 && SameInputRef(TzBase, *TIn)) ||
									            (SameInputRef(MU->B, *UIn) && ExtractMaskedAxis(MU->A, TzBase, TzAx) && TzAx == 2 && SameInputRef(TzBase, *TIn));
									if (bUOk)
									{
										auto* AddT = Cast<UMaterialExpressionAdd>(TIn->Expression);
										auto* MulU = Cast<UMaterialExpressionMultiply>(UIn->Expression);
										if (AddT && MulU && AddT->A.Expression && AddT->B.Expression && MulU->A.Expression && MulU->B.Expression)
										{
											const bool bTAddOk = IsConst3Near(AddT->B.Expression, 0.0f, 0.0f, 1.0f, 0.01f);
											const bool bUMulOk = IsConst3Near(MulU->B.Expression, -1.0f, -1.0f, 1.0f, 0.01f);
											if (bTAddOk && bUMulOk)
											{
												TArray<FEngineMFBinding> Binds;
												Binds.Add({ TEXT("BaseNormal"), nullptr, &AddT->A, 0.0f, true });
												Binds.Add({ TEXT("AdditionalNormal"), nullptr, &MulU->A, 0.0f, true });
												if (auto* MFCall = MakeEngineMFCall(TEXT("BlendAngleCorrectedNormals"), Binds))
												{
													ReplaceAllUsesOf(NormB, MFCall);
													++CollapsedCount;
													continue;
												}
											}
										}
									}
								}
							}
						}
					}
				}
#endif
#if !defined(UEXPLORER_HEADLESS)
				// 5o. ScaleUVsByCenter (Engine MF): Add(Mul(Sub(UV, 0.5), Scale), 0.5)
				if (auto* AddSc = Cast<UMaterialExpressionAdd>(E))
				{
					float Half = 0.0f, Half2 = 0.0f;
					auto* MulSc = Cast<UMaterialExpressionMultiply>(AddSc->A.Expression);
					if (MulSc && MulSc->A.Expression && GetInlineOrConst(AddSc->B, AddSc->ConstB, Half) && FMath::IsNearlyEqual(Half, 0.5f, 1e-4f))
					{
						if (auto* SubSc = Cast<UMaterialExpressionSubtract>(MulSc->A.Expression);
						    SubSc && SubSc->A.Expression && GetInlineOrConst(SubSc->B, SubSc->ConstB, Half2) && FMath::IsNearlyEqual(Half2, 0.5f, 1e-4f) &&
						    InferInputChannels(SubSc->A) == 2)
						{
							float ConstS = 1.0f;
							const bool bHasSPin = MulSc->B.Expression != nullptr;
							if (bHasSPin || GetInlineOrConst(MulSc->B, MulSc->ConstB, ConstS))
							{
								TArray<FEngineMFBinding> Binds;
								Binds.Add({ TEXT("UVs"), TEXT("Input"), &SubSc->A, 0.0f, true });
								Binds.Add({ TEXT("Scale"), nullptr, bHasSPin ? &MulSc->B : nullptr, ConstS, bHasSPin });
								if (auto* MFCall = MakeEngineMFCall(TEXT("ScaleUVsByCenter"), Binds))
								{
									ReplaceAllUsesOf(AddSc, MFCall);
									++CollapsedCount;
									continue;
								}
							}
						}
					}
				}
				// 5p. SafeNormalize (Engine MF): Div(V, Max(Length(V), eps))
				if (auto* DivSn = Cast<UMaterialExpressionDivide>(E); DivSn && DivSn->A.Expression && DivSn->B.Expression)
				{
					if (auto* MaxSn = Cast<UMaterialExpressionMax>(DivSn->B.Expression); MaxSn && MaxSn->A.Expression)
					{
						float Eps = 0.0f;
						if (auto* LenSn = Cast<UMaterialExpressionLength>(MaxSn->A.Expression);
						    LenSn && LenSn->Input.Expression && SameInputRef(LenSn->Input, DivSn->A) &&
						    GetInlineOrConst(MaxSn->B, MaxSn->ConstB, Eps) && Eps > 0.0f && Eps <= 1e-3f)
						{
							TArray<FEngineMFBinding> Binds;
							Binds.Add({ TEXT("VectorInput"), TEXT("Input"), &DivSn->A, 0.0f, true });
							if (auto* MFCall = MakeEngineMFCall(TEXT("SafeNormalize"), Binds))
							{
								ReplaceAllUsesOf(DivSn, MFCall);
								++CollapsedCount;
								continue;
							}
						}
					}
				}
#endif
				// 5q. Exponential: Exp2(Mul(X, log2(e)=1.442695)) -> Exponential(X)
				if (auto* Exp2E = Cast<UMaterialExpressionExponential2>(E); Exp2E && Exp2E->Input.Expression)
				{
					if (auto* MulE = Cast<UMaterialExpressionMultiply>(Exp2E->Input.Expression))
					{
						float Log2E = 0.0f;
						const FExpressionInput* XIn = nullptr;
						if (MulE->A.Expression && GetInlineOrConst(MulE->B, MulE->ConstB, Log2E) && FMath::IsNearlyEqual(Log2E, 1.44269504f, 1e-4f))
							XIn = &MulE->A;
						else if (MulE->B.Expression && GetInlineOrConst(MulE->A, MulE->ConstA, Log2E) && FMath::IsNearlyEqual(Log2E, 1.44269504f, 1e-4f))
							XIn = &MulE->B;
						if (XIn)
						{
							if (auto* ExpN = NewObject<UMaterialExpressionExponential>(Mat))
							{
								Mat->GetExpressionCollection().AddExpression(ExpN);
								CopyInput(*XIn, ExpN->Input);
								ReplaceAllUsesOf(Exp2E, ExpN);
								++CollapsedCount;
								continue;
							}
						}
					}
				}
				// 5r. Logarithm / Logarithm10: Mul(Log2(X), ln(2) or log10(2)) -> Logarithm(X) / Logarithm10(X)
				if (auto* MulL = Cast<UMaterialExpressionMultiply>(E))
				{
					float Factor = 0.0f;
					UMaterialExpressionLogarithm2* Log2L = nullptr;
					if (MulL->A.Expression && GetInlineOrConst(MulL->B, MulL->ConstB, Factor))
						Log2L = Cast<UMaterialExpressionLogarithm2>(MulL->A.Expression);
					else if (MulL->B.Expression && GetInlineOrConst(MulL->A, MulL->ConstA, Factor))
						Log2L = Cast<UMaterialExpressionLogarithm2>(MulL->B.Expression);
					if (Log2L && Log2L->X.Expression)
					{
						if (FMath::IsNearlyEqual(Factor, 0.69314718f, 1e-4f))
						{
							if (auto* LnN = NewObject<UMaterialExpressionLogarithm>(Mat))
							{
								Mat->GetExpressionCollection().AddExpression(LnN);
								CopyInput(Log2L->X, LnN->Input);
								ReplaceAllUsesOf(MulL, LnN);
								++CollapsedCount;
								continue;
							}
						}
						if (FMath::IsNearlyEqual(Factor, 0.30102999f, 1e-4f))
						{
							if (auto* L10N = NewObject<UMaterialExpressionLogarithm10>(Mat))
							{
								Mat->GetExpressionCollection().AddExpression(L10N);
								CopyInput(Log2L->X, L10N->X);
								ReplaceAllUsesOf(MulL, L10N);
								++CollapsedCount;
								continue;
							}
						}
					}
				}
				// 5t. Arccosine / ArccosineFast: recognize FastMathThirdParty.ush acosFast4(x) (4th-order, 7e-5 rad -> Arccosine)
				//     and linear acosFast(x) -> ArccosineFast. Collapses ~15-18 nodes into 1 native UE5 node!
				{
					auto IsConstVal = [&](const FExpressionInput& In, float DefaultC, float Target, float Tol = 1e-3f) -> bool
					{
						float V = 0.0f;
						return GetInlineOrConst(In, DefaultC, V) && FMath::IsNearlyEqual(V, Target, Tol);
					};
					auto MatchAddConst = [&](UMaterialExpression* Node, float Target, float Tol, FExpressionInput& OutOther) -> bool
					{
						if (auto* A = Cast<UMaterialExpressionAdd>(Node))
						{
							if (A->A.Expression && IsConstVal(A->B, A->ConstB, Target, Tol)) { OutOther = A->A; return true; }
							if (A->B.Expression && IsConstVal(A->A, A->ConstA, Target, Tol)) { OutOther = A->B; return true; }
						}
						if (auto* S = Cast<UMaterialExpressionSubtract>(Node))
						{
							if (S->A.Expression && IsConstVal(S->B, S->ConstB, -Target, Tol)) { OutOther = S->A; return true; }
						}
						return false;
					};
					auto MatchMulExpr = [&](UMaterialExpression* Node, const FExpressionInput& Want, FExpressionInput& OutOther) -> bool
					{
						auto* M = Cast<UMaterialExpressionMultiply>(Node);
						if (!M) return false;
						if (M->A.Expression && SameInputRef(M->A, Want) && M->B.Expression) { OutOther = M->B; return true; }
						if (M->B.Expression && SameInputRef(M->B, Want) && M->A.Expression) { OutOther = M->A; return true; }
						return false;
					};
					auto MatchMulConst = [&](UMaterialExpression* Node, float Target, float Tol, FExpressionInput& OutOther) -> bool
					{
						auto* M = Cast<UMaterialExpressionMultiply>(Node);
						if (!M) return false;
						if (M->A.Expression && IsConstVal(M->B, M->ConstB, Target, Tol)) { OutOther = M->A; return true; }
						if (M->B.Expression && IsConstVal(M->A, M->ConstA, Target, Tol)) { OutOther = M->B; return true; }
						return false;
					};
					auto MatchNegOf = [&](UMaterialExpression* Node, UMaterialExpression* WantExpr) -> bool
					{
						if (!Node || !WantExpr) return false;
						if (auto* M = Cast<UMaterialExpressionMultiply>(Node))
						{
							float C = 0.0f;
							if (M->A.Expression == WantExpr && !M->A.Mask && GetInlineOrConst(M->B, M->ConstB, C) && FMath::IsNearlyEqual(C, -1.0f, 1e-4f)) return true;
							if (M->B.Expression == WantExpr && !M->B.Mask && GetInlineOrConst(M->A, M->ConstA, C) && FMath::IsNearlyEqual(C, -1.0f, 1e-4f)) return true;
						}
						if (auto* S = Cast<UMaterialExpressionSubtract>(Node))
						{
							float C = 0.0f;
							if (S->B.Expression == WantExpr && !S->B.Mask && GetInlineOrConst(S->A, S->ConstA, C) && FMath::IsNearlyZero(C, 1e-5f)) return true;
						}
						return false;
					};
					auto MatchConstMinus = [&](UMaterialExpression* Node, float Val, float Tol, UMaterialExpression* WantExpr) -> bool
					{
						if (!Node || !WantExpr) return false;
						if (auto* S = Cast<UMaterialExpressionSubtract>(Node))
						{
							float C = 0.0f;
							if (GetInlineOrConst(S->A, S->ConstA, C) && FMath::IsNearlyEqual(C, Val, Tol) && S->B.Expression == WantExpr && !S->B.Mask)
								return true;
						}
						FExpressionInput NegIn;
						if (MatchAddConst(Node, Val, Tol, NegIn) && !NegIn.Mask)
						{
							if (MatchNegOf(NegIn.Expression, WantExpr)) return true;
							// DXBC mad(-p, r, pi/2) emits Mul(Mul(p, -1), r) + pi/2
							if (auto* WMul = Cast<UMaterialExpressionMultiply>(WantExpr); WMul && WMul->A.Expression && WMul->B.Expression)
							{
								if (auto* NM = Cast<UMaterialExpressionMultiply>(NegIn.Expression))
								{
									if ((NM->A.Expression && MatchNegOf(NM->A.Expression, WMul->A.Expression) && SameInputRef(NM->B, WMul->B)) ||
									    (NM->A.Expression && MatchNegOf(NM->A.Expression, WMul->B.Expression) && SameInputRef(NM->B, WMul->A)) ||
									    (NM->B.Expression && MatchNegOf(NM->B.Expression, WMul->A.Expression) && SameInputRef(NM->A, WMul->B)) ||
									    (NM->B.Expression && MatchNegOf(NM->B.Expression, WMul->B.Expression) && SameInputRef(NM->A, WMul->A)))
										return true;
								}
							}
						}
						return false;
					};
					auto MatchOneMinusAbs = [&](UMaterialExpression* Node, const FExpressionInput& AbsIn) -> bool
					{
						if (auto* Om = Cast<UMaterialExpressionOneMinus>(Node))
							return Om->Input.Expression && SameInputRef(Om->Input, AbsIn);
						if (auto* S = Cast<UMaterialExpressionSubtract>(Node))
						{
							float C = 0.0f;
							return GetInlineOrConst(S->A, S->ConstA, C) && FMath::IsNearlyEqual(C, 1.0f, 1e-4f) && S->B.Expression && SameInputRef(S->B, AbsIn);
						}
						FExpressionInput Other;
						if (MatchAddConst(Node, 1.0f, 1e-4f, Other) && Other.Expression && !Other.Mask)
							return MatchNegOf(Other.Expression, AbsIn.Expression);
						return false;
					};
					auto MatchAcosPoly = [&](UMaterialExpression* SNode, const FExpressionInput& WantX, bool& bOutIs4th) -> bool
					{
						auto* SMul = Cast<UMaterialExpressionMultiply>(SNode);
						if (!SMul || !SMul->A.Expression || !SMul->B.Expression) return false;
						for (int32 Side = 0; Side < 2; ++Side)
						{
							const FExpressionInput& SqIn = (Side == 0) ? SMul->A : SMul->B;
							const FExpressionInput& PolyIn = (Side == 0) ? SMul->B : SMul->A;
							auto* Sq = Cast<UMaterialExpressionSquareRoot>(SqIn.Expression);
							if (!Sq || !Sq->Input.Expression) continue;
							UMaterialExpression* OmaExpr = Sq->Input.Expression;
							if (auto* Mx = Cast<UMaterialExpressionMax>(OmaExpr); Mx && Mx->A.Expression)
							{
								float Z = 0.0f;
								if (GetInlineOrConst(Mx->B, Mx->ConstB, Z) && FMath::IsNearlyZero(Z, 1e-5f)) OmaExpr = Mx->A.Expression;
								else if (Mx->B.Expression && GetInlineOrConst(Mx->A, Mx->ConstA, Z) && FMath::IsNearlyZero(Z, 1e-5f)) OmaExpr = Mx->B.Expression;
							}
							auto* AbsE = Cast<UMaterialExpressionAbs>(WantX.Expression);
							FExpressionInput AbsRef;
							UMaterialExpressionAbs* FoundAbs = nullptr;
							if (auto* Om = Cast<UMaterialExpressionOneMinus>(OmaExpr)) FoundAbs = Cast<UMaterialExpressionAbs>(Om->Input.Expression);
							else if (auto* S1 = Cast<UMaterialExpressionSubtract>(OmaExpr)) FoundAbs = Cast<UMaterialExpressionAbs>(S1->B.Expression);
							else if (FExpressionInput NegA; MatchAddConst(OmaExpr, 1.0f, 1e-4f, NegA) && NegA.Expression)
							{
								if (auto* MN = Cast<UMaterialExpressionMultiply>(NegA.Expression))
								{
									FoundAbs = Cast<UMaterialExpressionAbs>(MN->A.Expression);
									if (!FoundAbs) FoundAbs = Cast<UMaterialExpressionAbs>(MN->B.Expression);
								}
								else if (auto* SN = Cast<UMaterialExpressionSubtract>(NegA.Expression))
									FoundAbs = Cast<UMaterialExpressionAbs>(SN->B.Expression);
							}
							(void)AbsE;
							if (!FoundAbs || !FoundAbs->Input.Expression || !SameInputRef(FoundAbs->Input, WantX)) continue;
							AbsRef.Connect(0, FoundAbs);
							if (!MatchOneMinusAbs(OmaExpr, AbsRef)) continue;

							// Check linear acosFast: (-0.156583 * |x| + 1.5707963)
							FExpressionInput M0;
							if (MatchAddConst(PolyIn.Expression, 1.5707963f, 2e-3f, M0))
							{
								FExpressionInput X0;
								if (MatchMulConst(M0.Expression, -0.156583f, 2e-3f, X0) && SameInputRef(X0, AbsRef))
								{
									bOutIs4th = false;
									return true;
								}
							}
							// Check 4th-order acosFast4: ((((-0.0187293*|x| + 0.0742610)*|x| - 0.2121144)*|x| + 1.5707288)
							FExpressionInput P1, P2, P3, P4, P5, P6, P7;
							if (MatchAddConst(PolyIn.Expression, 1.5707288f, 2e-3f, P1) &&
							    MatchMulExpr(P1.Expression, AbsRef, P2) &&
							    MatchAddConst(P2.Expression, -0.2121144f, 2e-3f, P3) &&
							    MatchMulExpr(P3.Expression, AbsRef, P4) &&
							    MatchAddConst(P4.Expression, 0.0742610f, 2e-3f, P5) &&
							    MatchMulExpr(P5.Expression, AbsRef, P6) &&
							    MatchMulConst(P6.Expression, -0.0187293f, 2e-3f, P7) &&
							    SameInputRef(P7, AbsRef))
							{
								bOutIs4th = true;
								return true;
							}
						}
						return false;
					};

					// Form A: If(X, 0, GT=S, EQ=S, LT=PI-S)
					if (auto* IfA = Cast<UMaterialExpressionIf>(E); IfA && IfA->A.Expression && IfA->AGreaterThanB.Expression && IfA->ALessThanB.Expression)
					{
						bool bIs4th = false;
						if (IsConstVal(IfA->B, IfA->ConstB, 0.0f, 1e-5f) &&
						    MatchConstMinus(IfA->ALessThanB.Expression, 3.1415927f, 2e-3f, IfA->AGreaterThanB.Expression) &&
						    MatchAcosPoly(IfA->AGreaterThanB.Expression, IfA->A, bIs4th))
						{
							if (bIs4th)
							{
								if (auto* Ac = NewObject<UMaterialExpressionArccosine>(Mat))
								{
									Mat->GetExpressionCollection().AddExpression(Ac);
									CopyInput(IfA->A, Ac->Input);
									ReplaceAllUsesOf(IfA, Ac);
									++CollapsedCount;
									continue;
								}
							}
							else if (auto* AcF = NewObject<UMaterialExpressionArccosineFast>(Mat))
							{
								Mat->GetExpressionCollection().AddExpression(AcF);
								CopyInput(IfA->A, AcF->Input);
								ReplaceAllUsesOf(IfA, AcF);
								++CollapsedCount;
								continue;
							}
						}
					}
					// Form B (FXC DXBC): Add(S, If(X, 0, LT=Add(Mul(S, -2), PI), GT=0, EQ=0))
					bool bFoldedAcos = false;
					if (auto* AddA = Cast<UMaterialExpressionAdd>(E); AddA && AddA->A.Expression && AddA->B.Expression)
					{
						for (int32 Side = 0; Side < 2; ++Side)
						{
							UMaterialExpression* SCand = (Side == 0) ? AddA->A.Expression : AddA->B.Expression;
							auto* IfB = Cast<UMaterialExpressionIf>((Side == 0) ? AddA->B.Expression : AddA->A.Expression);
							if (!IfB || !IfB->A.Expression || !IfB->ALessThanB.Expression) continue;
							bool bIs4th = false;
							FExpressionInput Neg2S, SCheck;
							if (IsConstVal(IfB->B, IfB->ConstB, 0.0f, 1e-5f) &&
							    IsConstVal(IfB->AGreaterThanB, 0.0f, 0.0f, 1e-5f) &&
							    MatchAddConst(IfB->ALessThanB.Expression, 3.1415927f, 2e-3f, Neg2S) &&
							    MatchMulConst(Neg2S.Expression, -2.0f, 1e-3f, SCheck) &&
							    SCheck.Expression == SCand &&
							    MatchAcosPoly(SCand, IfB->A, bIs4th))
							{
								if (bIs4th)
								{
									if (auto* Ac = NewObject<UMaterialExpressionArccosine>(Mat))
									{
										Mat->GetExpressionCollection().AddExpression(Ac);
										CopyInput(IfB->A, Ac->Input);
										ReplaceAllUsesOf(AddA, Ac);
										++CollapsedCount;
										bFoldedAcos = true;
										break;
									}
								}
								else if (auto* AcF = NewObject<UMaterialExpressionArccosineFast>(Mat))
								{
									Mat->GetExpressionCollection().AddExpression(AcF);
									CopyInput(IfB->A, AcF->Input);
									ReplaceAllUsesOf(AddA, AcF);
									++CollapsedCount;
									bFoldedAcos = true;
									break;
								}
							}
						}
					}
					if (bFoldedAcos) continue;

					// 5u. Arctangent2Fast: FastMathThirdParty.ush atan2Fast(Y, X) -> 1 native Arctangent2Fast node!
					//     Matches If(Y, 0, GE=If2, LT=-If2) where If2=If(X, 0, GE=If1, LT=PI-If1) and
					//     If1=If(|X|, |Y|, GE=T3, LT=PI/2-T3), T3=R*((0.0872929*R^2-0.301895)*R^2+1), R=min(|X|,|Y|)/max(|X|,|Y|).
					if (auto* If3 = Cast<UMaterialExpressionIf>(E); If3 && If3->A.Expression && If3->AGreaterThanB.Expression && If3->ALessThanB.Expression)
					{
						auto* If2 = Cast<UMaterialExpressionIf>(If3->AGreaterThanB.Expression);
						if (If2 && If2->A.Expression && If2->AGreaterThanB.Expression && If2->ALessThanB.Expression &&
						    IsConstVal(If3->B, If3->ConstB, 0.0f, 1e-5f) &&
						    MatchNegOf(If3->ALessThanB.Expression, If2) &&
						    IsConstVal(If2->B, If2->ConstB, 0.0f, 1e-5f))
						{
							auto* If1 = Cast<UMaterialExpressionIf>(If2->AGreaterThanB.Expression);
							if (If1 && If1->A.Expression && If1->B.Expression && If1->AGreaterThanB.Expression && If1->ALessThanB.Expression &&
							    MatchConstMinus(If2->ALessThanB.Expression, 3.1415927f, 2e-3f, If1) &&
							    MatchConstMinus(If1->ALessThanB.Expression, 1.5707963f, 2e-3f, If1->AGreaterThanB.Expression))
							{
								auto* AbsX = Cast<UMaterialExpressionAbs>(If1->A.Expression);
								auto* AbsY = Cast<UMaterialExpressionAbs>(If1->B.Expression);
								if (AbsX && AbsY && AbsX->Input.Expression && AbsY->Input.Expression &&
								    SameInputRef(AbsX->Input, If2->A) && SameInputRef(AbsY->Input, If3->A))
								{
									auto* T3Mul = Cast<UMaterialExpressionMultiply>(If1->AGreaterThanB.Expression);
									if (T3Mul && T3Mul->A.Expression && T3Mul->B.Expression)
									{
										for (int32 Side = 0; Side < 2; ++Side)
										{
											const FExpressionInput& RIn = (Side == 0) ? T3Mul->A : T3Mul->B;
											const FExpressionInput& PIn = (Side == 0) ? T3Mul->B : T3Mul->A;
											auto* RDiv = Cast<UMaterialExpressionDivide>(RIn.Expression);
											if (!RDiv || !RDiv->A.Expression || !RDiv->B.Expression) continue;
											auto* Mn = Cast<UMaterialExpressionMin>(RDiv->A.Expression);
											auto* Mx = Cast<UMaterialExpressionMax>(RDiv->B.Expression);
											if (!Mn || !Mx || !Mn->A.Expression || !Mn->B.Expression || !Mx->A.Expression || !Mx->B.Expression) continue;
											const bool bMnOk = (Mn->A.Expression == AbsX && Mn->B.Expression == AbsY) || (Mn->A.Expression == AbsY && Mn->B.Expression == AbsX);
											const bool bMxOk = (Mx->A.Expression == AbsX && Mx->B.Expression == AbsY) || (Mx->A.Expression == AbsY && Mx->B.Expression == AbsX);
											if (!bMnOk || !bMxOk) continue;

											FExpressionInput Q1, Q2, Q3;
											if (MatchAddConst(PIn.Expression, 1.0f, 1e-3f, Q1))
											{
												auto* PMul1 = Cast<UMaterialExpressionMultiply>(Q1.Expression);
												if (!PMul1 || !PMul1->A.Expression || !PMul1->B.Expression) continue;
												auto CheckIsT4 = [&](UMaterialExpression* Cand) -> bool
												{
													auto* Sq = Cast<UMaterialExpressionMultiply>(Cand);
													return Sq && Sq->A.Expression == RDiv && Sq->B.Expression == RDiv;
												};
												FExpressionInput PInner;
												if (CheckIsT4(PMul1->A.Expression)) PInner = PMul1->B;
												else if (CheckIsT4(PMul1->B.Expression)) PInner = PMul1->A;
												else continue;
												if (!MatchAddConst(PInner.Expression, -0.301895f, 2e-3f, Q2)) continue;
												if (!MatchMulConst(Q2.Expression, 0.0872929f, 2e-3f, Q3) || !CheckIsT4(Q3.Expression)) continue;
												if (auto* At2 = NewObject<UMaterialExpressionArctangent2Fast>(Mat))
												{
													Mat->GetExpressionCollection().AddExpression(At2);
													CopyInput(If3->A, At2->Y);
													CopyInput(If2->A, At2->X);
													ReplaceAllUsesOf(If3, At2);
													++CollapsedCount;
													break;
												}
											}
										}
									}
								}
							}
						}
					}
				}
				// 5s. SphereMask: InverseLinearInterpolate(A=R, B=R*H, Value=Distance(P, Q), bClampResult=true) -> SphereMask(P, Q, R, H*100)
				if (auto* IliSm = Cast<UMaterialExpressionInverseLinearInterpolate>(E);
				    IliSm && IliSm->bClampResult && !IliSm->A.Expression && !IliSm->B.Expression && IliSm->Value.Expression &&
				    IliSm->ConstA > 1e-4f && IliSm->ConstB >= 0.0f && IliSm->ConstB < IliSm->ConstA - 1e-5f)
				{
					if (auto* DistSm = Cast<UMaterialExpressionDistance>(IliSm->Value.Expression); DistSm && DistSm->A.Expression && DistSm->B.Expression)
					{
						if (auto* Sm = NewObject<UMaterialExpressionSphereMask>(Mat))
						{
							Mat->GetExpressionCollection().AddExpression(Sm);
							CopyInput(DistSm->A, Sm->A);
							CopyInput(DistSm->B, Sm->B);
							Sm->AttenuationRadius = IliSm->ConstA;
							Sm->HardnessPercent = FMath::Clamp((IliSm->ConstB / IliSm->ConstA) * 100.0f, 0.0f, 99.99f);
							ReplaceAllUsesOf(IliSm, Sm);
							++CollapsedCount;
							continue;
						}
					}
				}
				// 5n. Clamped linear remap (mad_sat): Saturate(Add(Mul(X, S), B)) -> InverseLinearInterpolate(A=-B/S, B=(1-B)/S, Value=X, bClampResult=true)
				//     Collapses 3 raw nodes into 1 native UE5 node! (Runs after CheapContrast so CheapContrast keeps priority.)
				if (auto* SatM = Cast<UMaterialExpressionSaturate>(E); SatM && SatM->Input.Expression)
				{
					if (auto* AddM = Cast<UMaterialExpressionAdd>(SatM->Input.Expression); AddM && AddM->A.Expression)
					{
						float Bv = 0.0f, Sv = 0.0f;
						auto* MulM = Cast<UMaterialExpressionMultiply>(AddM->A.Expression);
						if (MulM && MulM->A.Expression && GetInlineOrConst(AddM->B, AddM->ConstB, Bv) && GetInlineOrConst(MulM->B, MulM->ConstB, Sv) &&
						    FMath::Abs(Sv) > 1e-4f && FMath::Abs(Sv - 1.0f) > 1e-4f && FMath::Abs(Bv) > 1e-4f &&
						    FMath::Abs(Sv * Bv) < 1e6f && InferInputChannels(MulM->A) == 1)
						{
							if (auto* Ili = NewObject<UMaterialExpressionInverseLinearInterpolate>(Mat))
							{
								Mat->GetExpressionCollection().AddExpression(Ili);
								Ili->ConstA = -Bv / Sv;
								Ili->ConstB = (1.0f - Bv) / Sv;
								CopyInput(MulM->A, Ili->Value);
								Ili->bClampResult = true;
								ReplaceAllUsesOf(SatM, Ili);
								++CollapsedCount;
								continue;
							}
						}
					}
				}
				// 5k. InverseLinearInterpolate: Div(Sub(X, InLow), InSpan) -> InverseLinearInterpolate(InLow, InLow+InSpan, X)
				if (auto* DivI = Cast<UMaterialExpressionDivide>(E))
				{
					float InLow = 0.0f, InSpan = 0.0f;
					if (auto* SubI = Cast<UMaterialExpressionSubtract>(DivI->A.Expression);
					    SubI && SubI->A.Expression && GetInlineOrConst(SubI->B, SubI->ConstB, InLow) &&
					    GetInlineOrConst(DivI->B, DivI->ConstB, InSpan) && FMath::Abs(InSpan) > 1e-5f)
					{
						if (auto* Ili = NewObject<UMaterialExpressionInverseLinearInterpolate>(Mat))
						{
							Mat->GetExpressionCollection().AddExpression(Ili);
							Ili->ConstA = InLow;
							Ili->ConstB = InLow + InSpan;
							CopyInput(SubI->A, Ili->Value);
							Ili->bClampResult = false;
							ReplaceAllUsesOf(DivI, Ili);
							++CollapsedCount;
							continue;
						}
					}
				}
				// 5l. Sign: If(X, 0, GT=1, EQ=0, LT=-1) -> Sign(X)
				if (auto* IfS = Cast<UMaterialExpressionIf>(E); IfS && IfS->A.Expression)
				{
					float Bv = 0.0f, Gt = 0.0f, Eq = 0.0f, Lt = 0.0f;
					if (GetInlineOrConst(IfS->B, IfS->ConstB, Bv) && FMath::IsNearlyZero(Bv) &&
					    GetInlineOrConst(IfS->AGreaterThanB, 0.0f, Gt) && FMath::IsNearlyEqual(Gt, 1.0f, 1e-4f) &&
					    GetInlineOrConst(IfS->AEqualsB, 0.0f, Eq) && FMath::IsNearlyZero(Eq) &&
					    GetInlineOrConst(IfS->ALessThanB, 0.0f, Lt) && FMath::IsNearlyEqual(Lt, -1.0f, 1e-4f))
					{
						if (auto* Sig = NewObject<UMaterialExpressionSign>(Mat))
						{
							Mat->GetExpressionCollection().AddExpression(Sig);
							CopyInput(IfS->A, Sig->Input);
							ReplaceAllUsesOf(IfS, Sig);
							++CollapsedCount;
							continue;
						}
					}
				}
				// 5m. ReflectionVectorWS: Sub(Mul(N, Mul(Dot(N, CamVec), 2)), CamVec) -> ReflectionVectorWS(CustomWorldNormal=N)
				if (auto* SubR = Cast<UMaterialExpressionSubtract>(E); SubR && SubR->A.Expression && SubR->B.Expression)
				{
					if (Cast<UMaterialExpressionCameraVectorWS>(SubR->B.Expression))
					{
						if (auto* MulN = Cast<UMaterialExpressionMultiply>(SubR->A.Expression); MulN && MulN->A.Expression && MulN->B.Expression)
						{
							auto* Mul2 = Cast<UMaterialExpressionMultiply>(MulN->B.Expression);
							const FExpressionInput* NIn = Mul2 ? &MulN->A : nullptr;
							if (!Mul2) { Mul2 = Cast<UMaterialExpressionMultiply>(MulN->A.Expression); NIn = Mul2 ? &MulN->B : nullptr; }
							if (Mul2 && NIn && NIn->Expression)
							{
								float Two = 0.0f;
								auto* DotNV = Cast<UMaterialExpressionDotProduct>(Mul2->A.Expression);
								const bool bOk2 = DotNV && GetInlineOrConst(Mul2->B, Mul2->ConstB, Two) && FMath::IsNearlyEqual(Two, 2.0f, 1e-3f);
								if (bOk2 && DotNV->A.Expression && DotNV->B.Expression)
								{
									const bool bMatch = (SameInputRef(DotNV->A, *NIn) && Cast<UMaterialExpressionCameraVectorWS>(DotNV->B.Expression)) ||
									                    (SameInputRef(DotNV->B, *NIn) && Cast<UMaterialExpressionCameraVectorWS>(DotNV->A.Expression));
									if (bMatch)
									{
										if (auto* Refl = NewObject<UMaterialExpressionReflectionVectorWS>(Mat))
										{
											Mat->GetExpressionCollection().AddExpression(Refl);
											CopyInput(*NIn, Refl->CustomWorldNormal);
											Refl->bNormalizeCustomWorldNormal = 0;
											ReplaceAllUsesOf(SubR, Refl);
											++CollapsedCount;
											continue;
										}
									}
								}
							}
						}
					}
				}
			}

			if (CollapsedCount == IterStart) break;
		}

#if !defined(UEXPLORER_HEADLESS)
		if (CollapsedCount > 0)
		{
			UE_LOG(LogUExplorerShaderTranslator, Display,
				TEXT("[UExplorer Fold] '%s': collapsed=%d (Panner=%d DeriveNormalZ=%d Desat=%d PowVec=%d EngineMF=%d)"),
				*Mat->GetName(), CollapsedCount, FoldedPanner, FoldedDeriveN, FoldedDesat, FoldedPowVec, FoldedMF);
		}
#endif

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

	static int32 InferInputChannelsMemo(const FExpressionInput& In, TMap<uint64, int32>& Memo, int32 Depth)
	{
		if (!In.Expression || Depth > 64) return 1;
		if (In.Mask)
		{
			const int32 MC = static_cast<int32>(In.MaskR + In.MaskG + In.MaskB + In.MaskA);
			if (MC > 0) return MC;
		}
		const uint64 Key = (static_cast<uint64>(reinterpret_cast<uintptr_t>(In.Expression)) << 8) ^ static_cast<uint64>(In.OutputIndex & 0xFF);
		if (const int32* Cached = Memo.Find(Key)) return *Cached;
		// Guard against cycles before recursing.
		Memo.Add(Key, 1);
		auto Rec = [&](const FExpressionInput& Sub) -> int32 { return InferInputChannelsMemo(Sub, Memo, Depth + 1); };
		auto Ret = [&](int32 Val) -> int32 { Memo.Add(Key, Val); return Val; };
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
		    Cast<UMaterialExpressionLength>(E) ||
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
		    Cast<UMaterialExpressionTransform>(E) ||
		    Cast<UMaterialExpressionPreSkinnedPosition>(E) || Cast<UMaterialExpressionPreSkinnedNormal>(E) ||
		    Cast<UMaterialExpressionPreSkinnedLocalBounds>(E) || Cast<UMaterialExpressionObjectOrientation>(E) ||
		    Cast<UMaterialExpressionSkyAtmosphereLightDirection>(E) ||
		    Cast<UMaterialExpressionSkyAtmosphereLightIlluminanceOnGround>(E) ||
		    Cast<UMaterialExpressionSkyAtmosphereLightDiskLuminance>(E) ||
		    Cast<UMaterialExpressionSkyAtmosphereViewLuminance>(E) ||
		    Cast<UMaterialExpressionSkyAtmosphereDistantLightScatteredLuminance>(E))
			return 3;
		if (Cast<UMaterialExpressionSkyAtmosphereAerialPerspective>(E))
			return 4;
		if (const UMaterialExpressionDesaturation* Desat = Cast<UMaterialExpressionDesaturation>(E))
		{
			if (!Desat->Fraction.Expression) return 1;
			if (const UMaterialExpressionConstant* Fc = Cast<UMaterialExpressionConstant>(Desat->Fraction.Expression);
				Fc && FMath::IsNearlyEqual(Fc->R, 1.0f, 1e-5f))
				return 1;
			return 3;
		}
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
				return Ret(Rec(App->A) + Rec(App->B));
		}
		if (const UMaterialExpressionAdd* N = Cast<UMaterialExpressionAdd>(E))
			return Ret(FMath::Max(Rec(N->A), Rec(N->B)));
		if (const UMaterialExpressionSubtract* N = Cast<UMaterialExpressionSubtract>(E))
			return Ret(FMath::Max(Rec(N->A), Rec(N->B)));
		if (const UMaterialExpressionMultiply* N = Cast<UMaterialExpressionMultiply>(E))
			return Ret(FMath::Max(Rec(N->A), Rec(N->B)));
		if (const UMaterialExpressionDivide* N = Cast<UMaterialExpressionDivide>(E))
			return Ret(FMath::Max(Rec(N->A), Rec(N->B)));
		if (const UMaterialExpressionMin* N = Cast<UMaterialExpressionMin>(E))
			return Ret(FMath::Max(Rec(N->A), Rec(N->B)));
		if (const UMaterialExpressionMax* N = Cast<UMaterialExpressionMax>(E))
			return Ret(FMath::Max(Rec(N->A), Rec(N->B)));
		if (const UMaterialExpressionLinearInterpolate* N = Cast<UMaterialExpressionLinearInterpolate>(E))
			return Ret(FMath::Max(Rec(N->A), Rec(N->B)));
		if (const UMaterialExpressionIf* N = Cast<UMaterialExpressionIf>(E))
			return Ret(FMath::Max(Rec(N->AGreaterThanB), Rec(N->ALessThanB)));
		if (const UMaterialExpressionDDX* N = Cast<UMaterialExpressionDDX>(E))
			return Ret(Rec(N->Value));
		if (const UMaterialExpressionDDY* N = Cast<UMaterialExpressionDDY>(E))
			return Ret(Rec(N->Value));
		if (const UMaterialExpressionNormalize* N = Cast<UMaterialExpressionNormalize>(E))
			return Ret(Rec(N->VectorInput));
		if (const UMaterialExpressionPower* N = Cast<UMaterialExpressionPower>(E))
			return Ret(FMath::Max(Rec(N->Base), Rec(N->Exponent)));
		if (const UMaterialExpressionClamp* N = Cast<UMaterialExpressionClamp>(E))
			return Ret(Rec(N->Input));
		if (const UMaterialExpressionSmoothStep* N = Cast<UMaterialExpressionSmoothStep>(E))
			return N->Value.Expression ? Ret(Rec(N->Value)) : 1;
		if (const UMaterialExpressionInverseLinearInterpolate* N = Cast<UMaterialExpressionInverseLinearInterpolate>(E))
			return N->Value.Expression ? Ret(Rec(N->Value)) : 1;
		if (const UMaterialExpressionSign* N = Cast<UMaterialExpressionSign>(E))
			return Ret(Rec(N->Input));
		if (const UMaterialExpressionExponential2* N = Cast<UMaterialExpressionExponential2>(E))
			return Ret(Rec(N->Input));
		if (const UMaterialExpressionExponential* N = Cast<UMaterialExpressionExponential>(E))
			return Ret(Rec(N->Input));
		if (const UMaterialExpressionLogarithm* N = Cast<UMaterialExpressionLogarithm>(E))
			return Ret(Rec(N->Input));
		if (const UMaterialExpressionLogarithm10* N = Cast<UMaterialExpressionLogarithm10>(E))
			return Ret(Rec(N->X));
		if (const UMaterialExpressionArccosine* N = Cast<UMaterialExpressionArccosine>(E))
			return Ret(Rec(N->Input));
		if (const UMaterialExpressionArccosineFast* N = Cast<UMaterialExpressionArccosineFast>(E))
			return Ret(Rec(N->Input));
		if (const UMaterialExpressionArctangent2Fast* N = Cast<UMaterialExpressionArctangent2Fast>(E))
			return Ret(FMath::Max(Rec(N->Y), Rec(N->X)));
		if (Cast<UMaterialExpressionSphereMask>(E))
			return 1;
		if (Cast<UMaterialExpressionReflectionVectorWS>(E))
			return 3;
		if (const UMaterialExpressionConstantBiasScale* N = Cast<UMaterialExpressionConstantBiasScale>(E))
			return Ret(Rec(N->Input));
		if (const UMaterialExpressionOneMinus* N = Cast<UMaterialExpressionOneMinus>(E))
			return Ret(Rec(N->Input));
		if (const UMaterialExpressionSaturate* N = Cast<UMaterialExpressionSaturate>(E))
			return Ret(Rec(N->Input));
		if (const UMaterialExpressionAbs* N = Cast<UMaterialExpressionAbs>(E))
			return Ret(Rec(N->Input));
		if (const UMaterialExpressionFloor* N = Cast<UMaterialExpressionFloor>(E))
			return Ret(Rec(N->Input));
		if (const UMaterialExpressionCeil* N = Cast<UMaterialExpressionCeil>(E))
			return Ret(Rec(N->Input));
		if (const UMaterialExpressionRound* N = Cast<UMaterialExpressionRound>(E))
			return Ret(Rec(N->Input));
		if (const UMaterialExpressionFrac* N = Cast<UMaterialExpressionFrac>(E))
			return Ret(Rec(N->Input));
		if (const UMaterialExpressionSine* N = Cast<UMaterialExpressionSine>(E))
			return Ret(Rec(N->Input));
		if (const UMaterialExpressionCosine* N = Cast<UMaterialExpressionCosine>(E))
			return Ret(Rec(N->Input));
		if (const UMaterialExpressionSquareRoot* N = Cast<UMaterialExpressionSquareRoot>(E))
			return Ret(Rec(N->Input));
		if (const UMaterialExpressionLogarithm2* N = Cast<UMaterialExpressionLogarithm2>(E))
			return Ret(Rec(N->X));
		if (const UMaterialExpressionReroute* RR = Cast<UMaterialExpressionReroute>(E))
			return Ret(Rec(RR->Input));
		if (Cast<UMaterialExpressionDeriveNormalZ>(E))
			return 3;
#if !defined(UEXPLORER_HEADLESS)
		if (const UMaterialExpressionMaterialFunctionCall* MF = Cast<UMaterialExpressionMaterialFunctionCall>(E); MF && MF->MaterialFunction)
		{
			const FString MFName = MF->MaterialFunction->GetName();
			if (MFName.Contains(TEXT("FlattenNormal")) || MFName.Contains(TEXT("CheapContrast_RGB")) ||
			    MFName.Contains(TEXT("BlendAngleCorrectedNormals")) || MFName.Contains(TEXT("DeriveNormalZ")))
				return 3;
			if (MFName.Contains(TEXT("CustomRotator")))
				return 2;
			return 1;
		}
#endif
		if (const UMaterialExpressionNamedRerouteDeclaration* N = Cast<UMaterialExpressionNamedRerouteDeclaration>(E))
			return Ret(Rec(N->Input));
		if (const UMaterialExpressionNamedRerouteUsage* N = Cast<UMaterialExpressionNamedRerouteUsage>(E))
			return N->Declaration ? Ret(Rec(N->Declaration->Input)) : 1;

		return 1;
	}

	static int32 InferInputChannels(const FExpressionInput& In, int32 Depth)
	{
		TMap<uint64, int32> Memo;
		return InferInputChannelsMemo(In, Memo, Depth);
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
					const FString ClsName = E->GetClass()->GetName();
					const bool bNeeds3DUv = ClsName.Contains(TEXT("Cube")) || ClsName.Contains(TEXT("Volume"));
					if (!bNeeds3DUv && TexN->Coordinates.Expression && InferInputChannels(TexN->Coordinates) > 2)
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

		auto Snap16 = [](int32 V) -> int32
		{
			return (V >= 0) ? ((V + 8) / 16) * 16 : ((V - 8) / 16) * 16;
		};

		auto CountBits = [](uint32 M) -> int32
		{
			int32 C = 0;
			while (M) { C += (M & 1u); M >>= 1; }
			return C;
		};

		auto HasAnyConnectedInput = [](UMaterialExpression* E) -> bool
		{
			if (!E) return false;
			for (FExpressionInputIterator It(E); It; ++It)
			{
				if (It.Input && It.Input->Expression) return true;
			}
			return false;
		};

		// 1. BFS backwards from connected material root outputs and custom output expressions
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

		for (UMaterialExpression* E : Mat->GetExpressions())
		{
			bool bIsCustomOut = (E && Cast<UMaterialExpressionSingleLayerWaterMaterialOutput>(E) != nullptr);
#if !defined(UEXPLORER_HEADLESS)
			bIsCustomOut = bIsCustomOut || (E && Cast<UMaterialExpressionRuntimeVirtualTextureOutput>(E) != nullptr);
#endif
			if (bIsCustomOut)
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

		// 2. Remove unreachable dead expressions and clear prior comments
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
		Mat->GetExpressionCollection().EditorComments.Empty();

		// Helper: unique named reroute identifiers
		TSet<FString> UsedRerouteNames;
		auto MakeUniqueRerouteName = [&](const FString& Desired) -> FName
		{
			FString Base = Desired.IsEmpty() ? TEXT("Shared") : Desired;
			FString Candidate = Base;
			int32 Suffix = 2;
			while (UsedRerouteNames.Contains(Candidate))
			{
				Candidate = FString::Printf(TEXT("%s_%d"), *Base, Suffix++);
			}
			UsedRerouteNames.Add(Candidate);
			return FName(*Candidate);
		};

		auto MakeFriendlySharedName = [&](UMaterialExpression* E, int32 OutIdx, int32 SharedSeq) -> FString
		{
			if (const UMaterialExpressionScalarParameter* SP = Cast<UMaterialExpressionScalarParameter>(E))
				return SP->ParameterName.ToString();
			if (const UMaterialExpressionVectorParameter* VP = Cast<UMaterialExpressionVectorParameter>(E))
				return VP->ParameterName.ToString();
			if (const UMaterialExpressionTextureSampleParameter2D* TP = Cast<UMaterialExpressionTextureSampleParameter2D>(E))
				return TP->ParameterName.ToString();
			if (const UMaterialExpressionTextureBase* TB = Cast<UMaterialExpressionTextureBase>(E))
				return TB->Texture ? TB->Texture->GetName() : FString::Printf(TEXT("Tex_%d"), SharedSeq);
			if (const UMaterialExpressionTextureCoordinate* TC = Cast<UMaterialExpressionTextureCoordinate>(E))
				return FString::Printf(TEXT("UV%d"), TC->CoordinateIndex);
			if (Cast<UMaterialExpressionTime>(E)) return TEXT("Time");
			if (Cast<UMaterialExpressionWorldPosition>(E)) return TEXT("WorldPos");
			if (Cast<UMaterialExpressionCameraVectorWS>(E)) return TEXT("CamVec");
			if (Cast<UMaterialExpressionCameraPositionWS>(E)) return TEXT("CamPos");
			if (Cast<UMaterialExpressionVertexNormalWS>(E)) return TEXT("VertexNormal");
			if (Cast<UMaterialExpressionPixelNormalWS>(E)) return TEXT("PixelNormal");
			if (Cast<UMaterialExpressionVertexColor>(E)) return TEXT("VertexColor");
			if (Cast<UMaterialExpressionConstant>(E)) return FString::Printf(TEXT("Val_%d"), SharedSeq);
			if (OutIdx > 0) return FString::Printf(TEXT("Shared_%d_O%d"), SharedSeq, OutIdx);
			return FString::Printf(TEXT("Shared_%d"), SharedSeq);
		};

		// 3a. Root Output Named Reroutes right beside the Material Root node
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

		// Group IDs:
		//   0..RootSlots.Num()-1 = Exclusive output layers
		//   GroupSharedLogic     = Nodes feeding >= 2 layers that have inputs
		//   GroupSharedInputs    = Inputless shared nodes (parameters, UVs, Time, WorldPos, standalone textures)
		const int32 GroupSharedLogic = RootSlots.Num();
		const int32 GroupSharedInputs = RootSlots.Num() + 1;
		const int32 NumGroups = RootSlots.Num() + 2;

		TMap<UMaterialExpression*, int32> NodeGroup;
		auto ComputeNodeGroup = [&](UMaterialExpression* E) -> int32
		{
			const uint32 Mask = OutputMask.FindRef(E);
			if (CountBits(Mask) == 1)
			{
				for (int32 s = 0; s < RootSlots.Num(); ++s)
					if (Mask & (1u << s)) return s;
			}
			return HasAnyConnectedInput(E) ? GroupSharedLogic : GroupSharedInputs;
		};

		TSet<UMaterialExpression*> RootUsageSet;
		for (UMaterialExpressionNamedRerouteUsage* U : RootUsages)
			if (U) RootUsageSet.Add(U);

		for (UMaterialExpression* E : Reachable)
		{
			if (!E || RootUsageSet.Contains(E)) continue;
			NodeGroup.Add(E, ComputeNodeGroup(E));
		}

		// 3b. Promote cross-group edges to clean Named Reroutes (one Declaration per (Producer, OutputIndex)
		//     and one local Usage per (Declaration, ConsumerGroup)). Keeps consumer Input.Mask untouched
		//     so multi-channel textures and custom pins remain 100% mathematically identical!
		TMap<UMaterialExpression*, TArray<TPair<UMaterialExpression*, FExpressionInput*>>> EdgeConsumers;
		for (UMaterialExpression* E : Reachable)
		{
			if (!E || RootUsageSet.Contains(E)) continue;
			for (FExpressionInputIterator It(E); It; ++It)
			{
				if (It.Input && It.Input->Expression && NodeGroup.Contains(It.Input->Expression))
				{
					EdgeConsumers.FindOrAdd(It.Input->Expression).Add(TPair<UMaterialExpression*, FExpressionInput*>(E, It.Input));
				}
			}
		}

		TMap<uint64, UMaterialExpressionNamedRerouteDeclaration*> SharedDeclsByKey;
		TMap<uint64, UMaterialExpressionNamedRerouteUsage*> LocalUsagesByDeclAndGroup;
		int32 SharedSeq = 1;
		TArray<UMaterialExpression*> NewSharedExprs;

		for (auto& Pair : EdgeConsumers)
		{
			UMaterialExpression* Prod = Pair.Key;
			if (!Prod || Cast<UMaterialExpressionNamedRerouteBase>(Prod)) continue;
			const int32 ProdGroup = NodeGroup.FindRef(Prod);

			bool bNeedsCrossGroupReroute = false;
			for (const auto& Edge : Pair.Value)
			{
				if (NodeGroup.FindRef(Edge.Key) != ProdGroup)
				{
					bNeedsCrossGroupReroute = true;
					break;
				}
			}
			if (!bNeedsCrossGroupReroute) continue;

			for (const auto& Edge : Pair.Value)
			{
				UMaterialExpression* Cons = Edge.Key;
				FExpressionInput* InPin = Edge.Value;
				const int32 ConsGroup = NodeGroup.FindRef(Cons);
				if (ConsGroup == ProdGroup) continue;

				// Clone pure scalar constants locally beside the consumer instead of creating "Val_1" Named Reroute bubbles
				if (const UMaterialExpressionConstant* SrcConst = Cast<UMaterialExpressionConstant>(Prod))
				{
					if (UMaterialExpressionConstant* LocalC = NewObject<UMaterialExpressionConstant>(Mat))
					{
						Mat->GetExpressionCollection().AddExpression(LocalC);
						LocalC->R = SrcConst->R;
						InPin->Expression = LocalC;
						InPin->OutputIndex = 0;
						InPin->SetMask(0, 0, 0, 0, 0);
						NodeGroup.Add(LocalC, ConsGroup);
						Reachable.Add(LocalC);
						continue;
					}
				}

				const int32 OutIdx = InPin->OutputIndex;
				const uint64 DeclKey = (static_cast<uint64>(reinterpret_cast<uintptr_t>(Prod)) ^ (static_cast<uint64>(OutIdx) * 0x9e3779b97f4a7c15ULL));
				UMaterialExpressionNamedRerouteDeclaration* Decl = nullptr;
				if (UMaterialExpressionNamedRerouteDeclaration** FoundDecl = SharedDeclsByKey.Find(DeclKey))
				{
					Decl = *FoundDecl;
				}
				else
				{
					Decl = NewObject<UMaterialExpressionNamedRerouteDeclaration>(Mat);
					if (!Decl) continue;
					Mat->GetExpressionCollection().AddExpression(Decl);
					Decl->Name = MakeUniqueRerouteName(MakeFriendlySharedName(Prod, OutIdx, SharedSeq++));
					Decl->VariableGuid = FGuid::NewGuid();
					Decl->NodeColor = (ProdGroup == GroupSharedInputs)
						? FLinearColor(0.20f, 0.55f, 0.78f, 1.0f)
						: FLinearColor(0.55f, 0.42f, 0.80f, 1.0f);
					Decl->Input.Expression = Prod;
					Decl->Input.OutputIndex = OutIdx;
					Decl->Input.SetMask(0, 0, 0, 0, 0);
					SharedDeclsByKey.Add(DeclKey, Decl);
					NodeGroup.Add(Decl, ProdGroup);
					Reachable.Add(Decl);
					NewSharedExprs.Add(Decl);
				}

				const uint64 UsageKey = static_cast<uint64>(reinterpret_cast<uintptr_t>(Decl)) ^ (static_cast<uint64>(ConsGroup + 1) * 0xbf58476d1ce4e5b9ULL);
				UMaterialExpressionNamedRerouteUsage* Usage = nullptr;
				if (UMaterialExpressionNamedRerouteUsage** FoundU = LocalUsagesByDeclAndGroup.Find(UsageKey))
				{
					Usage = *FoundU;
				}
				else
				{
					Usage = NewObject<UMaterialExpressionNamedRerouteUsage>(Mat);
					if (!Usage) continue;
					Mat->GetExpressionCollection().AddExpression(Usage);
					Usage->Declaration = Decl;
					Usage->DeclarationGuid = Decl->VariableGuid;
					LocalUsagesByDeclAndGroup.Add(UsageKey, Usage);
					NodeGroup.Add(Usage, ConsGroup);
					Reachable.Add(Usage);
					NewSharedExprs.Add(Usage);
				}

				// Redirect consumer pin to local Usage bubble, preserving its exact channel Mask!
				InPin->Expression = Usage;
				InPin->OutputIndex = 0;
			}
		}

		// 4. Node size estimation matching real UE5 Slate card dimensions
		auto EstimateNodeSize = [](UMaterialExpression* E, int32& OutW, int32& OutH)
		{
			if (!E) { OutW = 208; OutH = 128; return; }
			int32 NumInputs = 0;
			for (FExpressionInputIterator It(E); It; ++It) { ++NumInputs; }
			const int32 NumOutputs = E->GetOutputs().Num();
			const int32 MaxPins = FMath::Max(NumInputs, NumOutputs);

			if (Cast<UMaterialExpressionTextureBase>(E))
			{
				OutW = 256; OutH = 272;
			}
			else if (Cast<UMaterialExpressionVectorParameter>(E))
			{
				OutW = 240; OutH = 240;
			}
			else if (Cast<UMaterialExpressionMaterialFunctionCall>(E))
			{
				OutW = 288; OutH = FMath::Max(176, 80 + MaxPins * 32);
			}
			else if (Cast<UMaterialExpressionReroute>(E))
			{
				OutW = 48; OutH = 32;
			}
			else if (Cast<UMaterialExpressionNamedRerouteBase>(E))
			{
				OutW = 192; OutH = 80;
			}
			else if (Cast<UMaterialExpressionConstant>(E) || Cast<UMaterialExpressionScalarParameter>(E) ||
			         Cast<UMaterialExpressionTextureCoordinate>(E) || Cast<UMaterialExpressionTime>(E))
			{
				OutW = 192; OutH = 96;
			}
			else if (Cast<UMaterialExpressionIf>(E))
			{
				OutW = 240; OutH = 208;
			}
			else if (Cast<UMaterialExpressionLinearInterpolate>(E) || Cast<UMaterialExpressionPanner>(E) ||
			         Cast<UMaterialExpressionFresnel>(E) || Cast<UMaterialExpressionDesaturation>(E))
			{
				OutW = 224; OutH = 176;
			}
			else
			{
				OutW = 208; OutH = FMath::Max(128, 64 + MaxPins * 26);
			}
		};

		// Build group node buckets
		struct FGroupBox
		{
			int32 GroupId = -1;
			FString Title;
			FLinearColor Color = FLinearColor(0.25f, 0.25f, 0.25f, 1.0f);
			TArray<UMaterialExpression*> Nodes;
			int32 Width = 0;
			int32 Height = 0;
			int32 MinX = 0, MinY = 0, MaxX = 0, MaxY = 0;
		};

		TArray<FGroupBox> Groups;
		Groups.SetNum(NumGroups);
		for (int32 s = 0; s < RootSlots.Num(); ++s)
		{
			Groups[s].GroupId = s;
			Groups[s].Title = RootSlots[s].Name;
			Groups[s].Color = RootSlots[s].Color;
		}
		Groups[GroupSharedLogic].GroupId = GroupSharedLogic;
		Groups[GroupSharedLogic].Title = TEXT("Shared Logic");
		Groups[GroupSharedLogic].Color = FLinearColor(0.45f, 0.35f, 0.72f, 1.0f);
		Groups[GroupSharedInputs].GroupId = GroupSharedInputs;
		Groups[GroupSharedInputs].Title = TEXT("Shared Inputs");
		Groups[GroupSharedInputs].Color = FLinearColor(0.18f, 0.48f, 0.68f, 1.0f);

		for (const auto& P : NodeGroup)
		{
			if (P.Key && Groups.IsValidIndex(P.Value))
				Groups[P.Value].Nodes.Add(P.Key);
		}

		// Shelf layout for Shared Inputs (compact 3-column grid paired with each node's NamedRerouteDeclaration)
		auto LayoutSharedInputsShelf = [&](FGroupBox& Box)
		{
			if (Box.Nodes.Num() == 0) return;
			TSet<UMaterialExpression*> GroupSet;
			for (UMaterialExpression* N : Box.Nodes) GroupSet.Add(N);

			// Pair each inputless source node with its attached NamedRerouteDeclaration(s)
			TMap<UMaterialExpression*, TArray<UMaterialExpressionNamedRerouteDeclaration*>> DeclOf;
			TSet<UMaterialExpression*> PairedDecls;
			TArray<UMaterialExpression*> Sources;
			for (UMaterialExpression* N : Box.Nodes)
			{
				if (UMaterialExpressionNamedRerouteDeclaration* D = Cast<UMaterialExpressionNamedRerouteDeclaration>(N))
				{
					if (D->Input.Expression && GroupSet.Contains(D->Input.Expression))
					{
						DeclOf.FindOrAdd(D->Input.Expression).Add(D);
						PairedDecls.Add(D);
					}
				}
			}
			for (UMaterialExpression* N : Box.Nodes)
				if (!PairedDecls.Contains(N)) Sources.Add(N);

			Sources.Sort([](const UMaterialExpression& A, const UMaterialExpression& B)
			{
				return A.GetClass()->GetName() < B.GetClass()->GetName();
			});

			const int32 NumCols = (Sources.Num() <= 3) ? 1 : ((Sources.Num() <= 8) ? 2 : 3);
			constexpr int32 CellPadX = 64;
			constexpr int32 CellPadY = 32;
			constexpr int32 PairGapX = 48;
			TArray<int32> ColY; ColY.SetNumZeroed(NumCols);
			TArray<int32> ColW; ColW.SetNumZeroed(NumCols);

			// Pre-measure pair sizes to place in balanced columns (shortest column next)
			TArray<int32> AssignedCol; AssignedCol.SetNumZeroed(Sources.Num());
			TArray<int32> PairH; PairH.SetNumZeroed(Sources.Num());
			TArray<int32> PairW; PairW.SetNumZeroed(Sources.Num());
			for (int32 i = 0; i < Sources.Num(); ++i)
			{
				int32 SW = 0, SH = 0;
				EstimateNodeSize(Sources[i], SW, SH);
				int32 TotalW = SW, TotalH = SH;
				if (const auto* Ds = DeclOf.Find(Sources[i]))
				{
					TotalW += PairGapX + 192;
					TotalH = FMath::Max(TotalH, Ds->Num() * 96);
				}
				PairW[i] = Snap16(TotalW);
				PairH[i] = Snap16(TotalH);
				int32 BestCol = 0;
				for (int32 c = 1; c < NumCols; ++c)
					if (ColY[c] < ColY[BestCol]) BestCol = c;
				AssignedCol[i] = BestCol;
				ColY[BestCol] += PairH[i] + CellPadY;
				ColW[BestCol] = FMath::Max(ColW[BestCol], PairW[i]);
			}

			TArray<int32> ColX; ColX.SetNumZeroed(NumCols);
			int32 RunX = 0;
			for (int32 c = 0; c < NumCols; ++c)
			{
				ColX[c] = Snap16(RunX);
				RunX += ColW[c] + CellPadX;
				ColY[c] = 0;
			}

			Box.MinX = INT32_MAX; Box.MinY = INT32_MAX; Box.MaxX = INT32_MIN; Box.MaxY = INT32_MIN;
			for (int32 i = 0; i < Sources.Num(); ++i)
			{
				UMaterialExpression* S = Sources[i];
				const int32 c = AssignedCol[i];
				int32 SW = 0, SH = 0;
				EstimateNodeSize(S, SW, SH);
				const int32 SX = ColX[c];
				const int32 SY = Snap16(ColY[c] + (PairH[i] - SH) / 2);
				S->MaterialExpressionEditorX = SX;
				S->MaterialExpressionEditorY = SY;
				Box.MinX = FMath::Min(Box.MinX, SX);
				Box.MinY = FMath::Min(Box.MinY, SY);
				Box.MaxX = FMath::Max(Box.MaxX, SX + SW);
				Box.MaxY = FMath::Max(Box.MaxY, SY + SH);

				if (const auto* Ds = DeclOf.Find(S))
				{
					int32 DY = ColY[c];
					for (UMaterialExpressionNamedRerouteDeclaration* D : *Ds)
					{
						const int32 DX = Snap16(SX + SW + PairGapX);
						const int32 DYS = Snap16(DY + (Ds->Num() == 1 ? (PairH[i] - 80) / 2 : 0));
						D->MaterialExpressionEditorX = DX;
						D->MaterialExpressionEditorY = DYS;
						Box.MinX = FMath::Min(Box.MinX, DX);
						Box.MinY = FMath::Min(Box.MinY, DYS);
						Box.MaxX = FMath::Max(Box.MaxX, DX + 192);
						Box.MaxY = FMath::Max(Box.MaxY, DYS + 80);
						DY += 96;
					}
				}
				ColY[c] += PairH[i] + CellPadY;
			}
			Box.Width = Box.MaxX - Box.MinX;
			Box.Height = Box.MaxY - Box.MinY;
		};

		// Human-readable left-to-right recursive dataflow tree layout inside one comment box:
		//   1. Clones pure Constants locally for secondary consumers (no "Val_1" bubbles, no long wires).
		//   2. Clones NamedRerouteUsage bulbs locally when reused across distinct subtrees.
		//   3. Keeps one primary consumer directly wired to each multi-consumer expression and places
		//      compact NamedRerouteUsage bulbs directly beside secondary consumers (converting the DAG
		//      into a clean forest of non-overlapping trees with near-zero crossings and NO border rails).
		//   4. Packs each node's inputs vertically in pin order and right-aligns child roots snugly beside
		//      their parent so leaves sit immediately left of the pin they feed.
		auto LayoutSugiyamaBox = [&](FGroupBox& Box)
		{
			if (Box.Nodes.Num() == 0) return;
			TSet<UMaterialExpression*> GroupSet;
			for (UMaterialExpression* N : Box.Nodes) GroupSet.Add(N);

			// Collect distinct consumers per producer inside this box
			TMap<UMaterialExpression*, TArray<UMaterialExpression*>> DistinctCons;
			TMap<UMaterialExpression*, TArray<TPair<UMaterialExpression*, FExpressionInput*>>> AllEdges;
			for (UMaterialExpression* Cons : Box.Nodes)
			{
				for (FExpressionInputIterator It(Cons); It; ++It)
				{
					FExpressionInput* InPin = It.Input;
					if (!InPin || !InPin->Expression || !GroupSet.Contains(InPin->Expression)) continue;
					UMaterialExpression* Prod = InPin->Expression;
					DistinctCons.FindOrAdd(Prod).AddUnique(Cons);
					AllEdges.FindOrAdd(Prod).Add(TPair<UMaterialExpression*, FExpressionInput*>(Cons, InPin));
				}
			}

			// Compute rough topological depth from box roots to pick the best primary consumer
			TMap<UMaterialExpression*, int32> DepthFromRoot;
			{
				TArray<UMaterialExpression*> Q;
				for (UMaterialExpression* N : Box.Nodes)
				{
					if (!DistinctCons.Contains(N) || DistinctCons[N].Num() == 0)
					{
						DepthFromRoot.Add(N, 0);
						Q.Add(N);
					}
				}
				for (int32 qi = 0; qi < Q.Num(); ++qi)
				{
					UMaterialExpression* Cur = Q[qi];
					const int32 CurD = DepthFromRoot.FindRef(Cur);
					for (FExpressionInputIterator It(Cur); It; ++It)
					{
						if (It.Input && It.Input->Expression && GroupSet.Contains(It.Input->Expression))
						{
							UMaterialExpression* InE = It.Input->Expression;
							if (!DepthFromRoot.Contains(InE))
							{
								DepthFromRoot.Add(InE, CurD + 1);
								Q.Add(InE);
							}
						}
					}
				}
			}

			// Convert intra-group fanout (>1 distinct consumer) into pure local trees
			TArray<UMaterialExpression*> OrigNodes = Box.Nodes;
			for (UMaterialExpression* Prod : OrigNodes)
			{
				if (!Prod) continue;
				const auto* ConsList = DistinctCons.Find(Prod);
				if (!ConsList || ConsList->Num() < 2) continue;
				if (Cast<UMaterialExpressionNamedRerouteDeclaration>(Prod)) continue;
				const auto* Edges = AllEdges.Find(Prod);
				if (!Edges) continue;

				// Pick primary consumer: closest to root (deterministic tie-break by pointer order)
				UMaterialExpression* PrimaryCons = (*ConsList)[0];
				int32 BestD = DepthFromRoot.Contains(PrimaryCons) ? DepthFromRoot[PrimaryCons] : 999999;
				for (int32 ci = 1; ci < ConsList->Num(); ++ci)
				{
					UMaterialExpression* C = (*ConsList)[ci];
					const int32 CD = DepthFromRoot.Contains(C) ? DepthFromRoot[C] : 999999;
					if (CD < BestD) { BestD = CD; PrimaryCons = C; }
				}

				if (const UMaterialExpressionConstant* SrcConst = Cast<UMaterialExpressionConstant>(Prod))
				{
					for (const auto& Edge : *Edges)
					{
						if (Edge.Key == PrimaryCons) continue;
						if (UMaterialExpressionConstant* LocalC = NewObject<UMaterialExpressionConstant>(Mat))
						{
							Mat->GetExpressionCollection().AddExpression(LocalC);
							LocalC->R = SrcConst->R;
							Edge.Value->Expression = LocalC;
							Edge.Value->OutputIndex = 0;
							Edge.Value->SetMask(0, 0, 0, 0, 0);
							Box.Nodes.Add(LocalC);
							GroupSet.Add(LocalC);
						}
					}
					continue;
				}

				if (const UMaterialExpressionNamedRerouteUsage* SrcUse = Cast<UMaterialExpressionNamedRerouteUsage>(Prod))
				{
					if (!SrcUse->Declaration) continue;
					for (const auto& Edge : *Edges)
					{
						if (Edge.Key == PrimaryCons) continue;
						if (UMaterialExpressionNamedRerouteUsage* LocalU = NewObject<UMaterialExpressionNamedRerouteUsage>(Mat))
						{
							Mat->GetExpressionCollection().AddExpression(LocalU);
							LocalU->Declaration = SrcUse->Declaration;
							LocalU->DeclarationGuid = SrcUse->DeclarationGuid;
							Edge.Value->Expression = LocalU;
							Edge.Value->OutputIndex = 0;
							Box.Nodes.Add(LocalU);
							GroupSet.Add(LocalU);
						}
					}
					continue;
				}

				// General expression or parameter/texture: keep primary consumer directly wired,
				// attach one NamedRerouteDeclaration per (Prod, OutIdx) and place a local Usage
				// bulb directly beside each secondary consumer pin!
				TMap<int32, UMaterialExpressionNamedRerouteDeclaration*> LocalDecls;
				TMap<uint64, UMaterialExpressionNamedRerouteUsage*> PerConsUsage;
				for (const auto& Edge : *Edges)
				{
					UMaterialExpression* Cons = Edge.Key;
					FExpressionInput* InPin = Edge.Value;
					if (Cons == PrimaryCons) continue;

					const int32 OutIdx = InPin->OutputIndex;
					UMaterialExpressionNamedRerouteDeclaration* Decl = nullptr;
					if (UMaterialExpressionNamedRerouteDeclaration** FoundD = LocalDecls.Find(OutIdx))
					{
						Decl = *FoundD;
					}
					else
					{
						Decl = NewObject<UMaterialExpressionNamedRerouteDeclaration>(Mat);
						if (!Decl) continue;
						Mat->GetExpressionCollection().AddExpression(Decl);
						Decl->Name = MakeUniqueRerouteName(MakeFriendlySharedName(Prod, OutIdx, SharedSeq++));
						Decl->VariableGuid = FGuid::NewGuid();
						Decl->NodeColor = HasAnyConnectedInput(Prod)
							? FLinearColor(0.55f, 0.42f, 0.80f, 1.0f)
							: FLinearColor(0.20f, 0.55f, 0.78f, 1.0f);
						Decl->Input.Expression = Prod;
						Decl->Input.OutputIndex = OutIdx;
						Decl->Input.SetMask(0, 0, 0, 0, 0);
						LocalDecls.Add(OutIdx, Decl);
						Box.Nodes.Add(Decl);
						GroupSet.Add(Decl);
					}

					const uint64 UKey = reinterpret_cast<uintptr_t>(Cons) ^ (static_cast<uint64>(OutIdx + 1) * 0x9e3779b97f4a7c15ULL);
					UMaterialExpressionNamedRerouteUsage* Usage = nullptr;
					if (UMaterialExpressionNamedRerouteUsage** FoundU = PerConsUsage.Find(UKey))
					{
						Usage = *FoundU;
					}
					else
					{
						Usage = NewObject<UMaterialExpressionNamedRerouteUsage>(Mat);
						if (!Usage) continue;
						Mat->GetExpressionCollection().AddExpression(Usage);
						Usage->Declaration = Decl;
						Usage->DeclarationGuid = Decl->VariableGuid;
						PerConsUsage.Add(UKey, Usage);
						Box.Nodes.Add(Usage);
						GroupSet.Add(Usage);
					}

					InPin->Expression = Usage;
					InPin->OutputIndex = 0;
				}
			}

			// Rebuild clean intra-group input/consumer maps (in exact pin order!)
			TMap<UMaterialExpression*, TArray<UMaterialExpression*>> TreeInputs;
			TMap<UMaterialExpression*, int32> ConsumerCount;
			TMap<UMaterialExpression*, TArray<UMaterialExpressionNamedRerouteDeclaration*>> DeclAttachments;
			for (UMaterialExpression* N : Box.Nodes)
			{
				ConsumerCount.Add(N, 0);
				if (UMaterialExpressionNamedRerouteDeclaration* D = Cast<UMaterialExpressionNamedRerouteDeclaration>(N))
				{
					if (D->Input.Expression && GroupSet.Contains(D->Input.Expression) && !Cast<UMaterialExpressionNamedRerouteBase>(D->Input.Expression))
					{
						// Keep a Decl attached as a side-car right above/below its producer ONLY when the producer
						// also has a direct consumer; root Decls stay normal tree roots.
						DeclAttachments.FindOrAdd(D->Input.Expression).Add(D);
					}
				}
			}
			for (UMaterialExpression* N : Box.Nodes)
			{
				TArray<UMaterialExpression*>& Ins = TreeInputs.FindOrAdd(N);
				for (FExpressionInputIterator It(N); It; ++It)
				{
					if (It.Input && It.Input->Expression && GroupSet.Contains(It.Input->Expression))
					{
						UMaterialExpression* InE = It.Input->Expression;
						if (Cast<UMaterialExpressionNamedRerouteDeclaration>(N) &&
							DeclAttachments.Contains(InE))
						{
							// Counted below only if producer has no non-Decl consumer
						}
						Ins.AddUnique(InE);
						ConsumerCount.FindOrAdd(InE) += 1;
					}
				}
			}

			// Identify side-car Decl nodes (Decl attached to a producer that feeds a normal tree node)
			TSet<UMaterialExpression*> SidecarDecls;
			for (const auto& P : DeclAttachments)
			{
				UMaterialExpression* Prod = P.Key;
				int32 NonDeclCons = 0;
				for (UMaterialExpression* N : Box.Nodes)
				{
					if (Cast<UMaterialExpressionNamedRerouteDeclaration>(N)) continue;
					if (const auto* Ins = TreeInputs.Find(N))
						if (Ins->Contains(Prod)) ++NonDeclCons;
				}
				if (NonDeclCons > 0)
				{
					for (UMaterialExpressionNamedRerouteDeclaration* D : P.Value)
					{
						SidecarDecls.Add(D);
						ConsumerCount[D] = 1; // Placed right beside Prod, not as a separate forest root
					}
				}
			}

			// Collect forest roots (no consumers, or cycle-breakers), deepest/largest first
			TArray<UMaterialExpression*> Roots;
			for (UMaterialExpression* N : Box.Nodes)
			{
				if (SidecarDecls.Contains(N)) continue;
				if (ConsumerCount.FindRef(N) == 0)
					Roots.Add(N);
			}
			if (Roots.Num() == 0 && Box.Nodes.Num() > 0)
				Roots.Add(Box.Nodes[0]);

			constexpr int32 ColGapX = 80;
			constexpr int32 RowGapY = 24;
			constexpr int32 SubtreeGapY = 72;
			constexpr int32 SidecarGapX = 40;
			constexpr int32 SidecarStepY = 88;

			TSet<UMaterialExpression*> Placed;
			struct FSubtreeInfo
			{
				TArray<UMaterialExpression*> Nodes;
				int32 Width = 0;
				int32 Height = 0;
				int32 RootX = 0;
				int32 RootY = 0;
				int32 RootW = 0;
				int32 RootH = 0;
			};

			auto ShiftSubtree = [](FSubtreeInfo& ST, int32 DX, int32 DY)
			{
				for (UMaterialExpression* E : ST.Nodes)
				{
					E->MaterialExpressionEditorX += DX;
					E->MaterialExpressionEditorY += DY;
				}
				ST.RootX += DX;
				ST.RootY += DY;
			};

			auto PlaceSubtreeImpl = [&](auto& Self, UMaterialExpression* N) -> FSubtreeInfo
			{
				FSubtreeInfo Info;
				if (!N || Placed.Contains(N)) return Info;
				Placed.Add(N);

				int32 NW = 0, NH = 0;
				EstimateNodeSize(N, NW, NH);
				Info.RootW = NW;
				Info.RootH = NH;

				// Collect unplaced children in exact top-to-bottom pin order
				TArray<FSubtreeInfo> ChildBoxes;
				if (const auto* Ins = TreeInputs.Find(N))
				{
					for (UMaterialExpression* Child : *Ins)
					{
						if (Child && !Placed.Contains(Child) && !SidecarDecls.Contains(Child))
						{
							FSubtreeInfo CST = Self(Self, Child);
							if (CST.Nodes.Num() > 0) ChildBoxes.Add(MoveTemp(CST));
						}
					}
				}

				int32 CurY = 0;
				int32 MaxChildRight = 0;
				int32 MinChildCenterY = INT32_MAX;
				int32 MaxChildCenterY = INT32_MIN;

				for (int32 ci = 0; ci < ChildBoxes.Num(); ++ci)
				{
					const int32 RightEdge = ChildBoxes[ci].RootX + ChildBoxes[ci].RootW;
					MaxChildRight = FMath::Max(MaxChildRight, RightEdge);
				}

				for (int32 ci = 0; ci < ChildBoxes.Num(); ++ci)
				{
					FSubtreeInfo& CST = ChildBoxes[ci];
					// Right-align every child's root card to MaxChildRight so short leaves sit snugly beside N!
					const int32 DesiredShiftX = MaxChildRight - (CST.RootX + CST.RootW);
					ShiftSubtree(CST, DesiredShiftX, CurY);
					const int32 CenterY = CST.RootY + CST.RootH / 2;
					MinChildCenterY = FMath::Min(MinChildCenterY, CenterY);
					MaxChildCenterY = FMath::Max(MaxChildCenterY, CenterY);
					Info.Nodes.Append(CST.Nodes);
					CurY += CST.Height + RowGapY;
				}

				const bool bIsCompactDecl = Cast<UMaterialExpressionNamedRerouteDeclaration>(N) != nullptr && ChildBoxes.Num() == 1;
				const int32 Gap = bIsCompactDecl ? 48 : ColGapX;
				Info.RootX = (ChildBoxes.Num() > 0) ? Snap16(MaxChildRight + Gap) : 0;
				if (ChildBoxes.Num() > 0)
				{
					const int32 TargetCenter = (MinChildCenterY + MaxChildCenterY) / 2;
					Info.RootY = Snap16(FMath::Max(0, TargetCenter - NH / 2));
				}
				else
				{
					Info.RootY = 0;
				}

				N->MaterialExpressionEditorX = Info.RootX;
				N->MaterialExpressionEditorY = Info.RootY;
				Info.Nodes.Add(N);

				// Place any side-car NamedRerouteDeclaration(s) tucked directly below N (same column, zero extra width, zero wire crossings)
				if (const auto* Attached = DeclAttachments.Find(N))
				{
					int32 SideY = Info.RootY + NH + 12;
					for (UMaterialExpressionNamedRerouteDeclaration* D : *Attached)
					{
						if (SidecarDecls.Contains(D) && !Placed.Contains(D))
						{
							Placed.Add(D);
							D->MaterialExpressionEditorX = Snap16(Info.RootX + FMath::Max(0, NW - 192));
							D->MaterialExpressionEditorY = Snap16(SideY);
							Info.Nodes.Add(D);
							SideY += SidecarStepY;
						}
					}
				}

				// Recompute tight local bounding box shifted to (0, 0)
				int32 MinX = INT32_MAX, MinY = INT32_MAX, MaxX = INT32_MIN, MaxY = INT32_MIN;
				for (UMaterialExpression* E : Info.Nodes)
				{
					int32 EW = 0, EH = 0;
					EstimateNodeSize(E, EW, EH);
					MinX = FMath::Min(MinX, E->MaterialExpressionEditorX);
					MinY = FMath::Min(MinY, E->MaterialExpressionEditorY);
					MaxX = FMath::Max(MaxX, E->MaterialExpressionEditorX + EW);
					MaxY = FMath::Max(MaxY, E->MaterialExpressionEditorY + EH);
				}
				if (MinX != 0 || MinY != 0)
				{
					ShiftSubtree(Info, -MinX, -MinY);
					MaxX -= MinX; MaxY -= MinY;
				}
				Info.Width = MaxX;
				Info.Height = MaxY;
				return Info;
			};

			// Place all roots right-aligned along their root X so outputs align neatly.
			// First, split oversized subtrees (any node whose input tree exceeds MaxInlineBranchH) into
			// clean modular NamedReroute sub-blocks so giant master materials stay wide & readable
			// instead of forming an 80,000px skyscraper with 30,000px vertical wires!
			constexpr int32 MaxInlineBranchH = 1400;
			TArray<UMaterialExpression*> ExtraBranchRoots;
			{
				TMap<UMaterialExpression*, int32> EstH;
				TSet<UMaterialExpression*> Visiting;
				auto MeasureH = [&](auto& Self, UMaterialExpression* N) -> int32
				{
					if (!N || SidecarDecls.Contains(N)) return 0;
					if (const int32* Cached = EstH.Find(N)) return *Cached;
					if (Visiting.Contains(N)) return 0;
					Visiting.Add(N);
					int32 NW = 0, NH = 0;
					EstimateNodeSize(N, NW, NH);
					int32 SumC = 0;
					int32 Cnt = 0;
					if (const auto* Ins = TreeInputs.Find(N))
					{
						for (UMaterialExpression* C : *Ins)
						{
							if (C && !SidecarDecls.Contains(C))
							{
								SumC += Self(Self, C);
								++Cnt;
							}
						}
					}
					if (Cnt > 1) SumC += (Cnt - 1) * RowGapY;
					const int32 Total = FMath::Max(NH, SumC);
					Visiting.Remove(N);
					EstH.Add(N, Total);
					return Total;
				};

				for (UMaterialExpression* R : Roots) MeasureH(MeasureH, R);
				for (UMaterialExpression* N : Box.Nodes)
					if (!SidecarDecls.Contains(N)) MeasureH(MeasureH, N);

				// Walk top-down and detach any direct child whose subtree is taller than MaxInlineBranchH
				// when its parent has >= 2 children (so the parent gets a compact flat Usage bulb instead!)
				TArray<UMaterialExpression*> WalkQ = Roots;
				TSet<UMaterialExpression*> Walked;
				for (int32 qi = 0; qi < WalkQ.Num(); ++qi)
				{
					UMaterialExpression* Cur = WalkQ[qi];
					if (!Cur || Walked.Contains(Cur) || SidecarDecls.Contains(Cur)) continue;
					Walked.Add(Cur);
					if (Cast<UMaterialExpressionNamedRerouteBase>(Cur))
					{
						if (const auto* Ins = TreeInputs.Find(Cur))
							for (UMaterialExpression* C : *Ins) WalkQ.Add(C);
						continue;
					}
					TArray<UMaterialExpression*> CurChildNodes;
					int32 TotalH = 0;
					for (FExpressionInputIterator It(Cur); It; ++It)
					{
						if (It.Input && It.Input->Expression && GroupSet.Contains(It.Input->Expression) && !SidecarDecls.Contains(It.Input->Expression))
						{
							UMaterialExpression* C = It.Input->Expression;
							if (!Cast<UMaterialExpressionNamedRerouteBase>(C))
							{
								CurChildNodes.AddUnique(C);
								TotalH += EstH.FindRef(C);
							}
						}
					}
					if (CurChildNodes.Num() >= 2 && TotalH > MaxInlineBranchH)
					{
						// Detach the tallest child(ren) until remaining inline height fits comfortably
						CurChildNodes.Sort([&](const UMaterialExpression& A, const UMaterialExpression& B)
						{
							return EstH.FindRef(const_cast<UMaterialExpression*>(&A)) > EstH.FindRef(const_cast<UMaterialExpression*>(&B));
						});
						for (UMaterialExpression* BigChild : CurChildNodes)
						{
							const int32 BH = EstH.FindRef(BigChild);
							if (BH < 700 || (TotalH <= MaxInlineBranchH && BH < 1000)) continue;
							// Safety: skip if Cur references multiple distinct OutputIndex values on BigChild
							int32 FirstOutIdx = -1;
							bool bMixedOutIdx = false;
							for (FExpressionInputIterator It(Cur); It; ++It)
							{
								if (It.Input && It.Input->Expression == BigChild)
								{
									if (FirstOutIdx < 0) FirstOutIdx = It.Input->OutputIndex;
									else if (It.Input->OutputIndex != FirstOutIdx) { bMixedOutIdx = true; break; }
								}
							}
							if (bMixedOutIdx) continue;
							UMaterialExpressionNamedRerouteDeclaration* BDecl = NewObject<UMaterialExpressionNamedRerouteDeclaration>(Mat);
							UMaterialExpressionNamedRerouteUsage* BUse = NewObject<UMaterialExpressionNamedRerouteUsage>(Mat);
							if (!BDecl || !BUse) continue;
							Mat->GetExpressionCollection().AddExpression(BDecl);
							Mat->GetExpressionCollection().AddExpression(BUse);
							BDecl->Name = MakeUniqueRerouteName(FString::Printf(TEXT("Branch_%d"), SharedSeq++));
							BDecl->VariableGuid = FGuid::NewGuid();
							BDecl->NodeColor = FLinearColor(0.32f, 0.56f, 0.44f, 1.0f);
							BDecl->Input.Expression = BigChild;
							BDecl->Input.OutputIndex = FMath::Max(0, FirstOutIdx);
							BDecl->Input.SetMask(0, 0, 0, 0, 0);
							BUse->Declaration = BDecl;
							BUse->DeclarationGuid = BDecl->VariableGuid;
							for (FExpressionInputIterator It(Cur); It; ++It)
							{
								if (It.Input && It.Input->Expression == BigChild)
								{
									It.Input->Expression = BUse;
									It.Input->OutputIndex = 0;
								}
							}
							Box.Nodes.Add(BDecl); Box.Nodes.Add(BUse);
							GroupSet.Add(BDecl); GroupSet.Add(BUse);
							TreeInputs.FindOrAdd(BDecl).AddUnique(BigChild);
							if (auto* CurIns = TreeInputs.Find(Cur))
							{
								CurIns->Remove(BigChild);
								CurIns->AddUnique(BUse);
							}
							ExtraBranchRoots.Add(BDecl);
							WalkQ.Add(BigChild);
							TotalH -= BH;
						}
					}
					if (const auto* Ins = TreeInputs.Find(Cur))
						for (UMaterialExpression* C : *Ins) WalkQ.Add(C);
				}
			}
			Roots.Append(ExtraBranchRoots);

			TArray<FSubtreeInfo> RootTrees;
			for (UMaterialExpression* R : Roots)
			{
				if (Placed.Contains(R)) continue;
				FSubtreeInfo ST = PlaceSubtreeImpl(PlaceSubtreeImpl, R);
				if (ST.Nodes.Num() > 0) RootTrees.Add(MoveTemp(ST));
			}
			// Safety catch for any unreached cycle node
			for (UMaterialExpression* N : Box.Nodes)
			{
				if (!Placed.Contains(N))
				{
					FSubtreeInfo ST = PlaceSubtreeImpl(PlaceSubtreeImpl, N);
					if (ST.Nodes.Num() > 0) RootTrees.Add(MoveTemp(ST));
				}
			}

			// Compact 2D shelf packing for RootTrees inside each layer box (no 80k skyscraper!)
			int32 TotalArea = 0;
			int32 MaxTreeW = 0;
			for (const FSubtreeInfo& ST : RootTrees)
			{
				TotalArea += (ST.Width + 128) * (ST.Height + SubtreeGapY);
				MaxTreeW = FMath::Max(MaxTreeW, ST.Width);
			}
			const int32 TargetBoxW = (RootTrees.Num() <= 2)
				? MaxTreeW
				: FMath::Max(MaxTreeW, FMath::RoundToInt(FMath::Sqrt(static_cast<float>(TotalArea) * 1.6f)));

			int32 ShelfX = 0, ShelfY = 0, ShelfRowH = 0;
			Box.MinX = INT32_MAX; Box.MinY = INT32_MAX; Box.MaxX = INT32_MIN; Box.MaxY = INT32_MIN;
			constexpr int32 BranchGapX = 128;
			for (FSubtreeInfo& ST : RootTrees)
			{
				if (RootTrees.Num() <= 2)
				{
					ShiftSubtree(ST, TargetBoxW - ST.Width, ShelfY);
					ShelfY += ST.Height + SubtreeGapY;
				}
				else
				{
					if (ShelfX > 0 && ShelfX + ST.Width > TargetBoxW)
					{
						ShelfX = 0;
						ShelfY += ShelfRowH + SubtreeGapY;
						ShelfRowH = 0;
					}
					ShiftSubtree(ST, ShelfX, ShelfY);
					ShelfX += ST.Width + BranchGapX;
					ShelfRowH = FMath::Max(ShelfRowH, ST.Height);
				}
			}
			for (UMaterialExpression* N : Box.Nodes)
			{
				int32 W = 0, H = 0;
				EstimateNodeSize(N, W, H);
				Box.MinX = FMath::Min(Box.MinX, N->MaterialExpressionEditorX);
				Box.MinY = FMath::Min(Box.MinY, N->MaterialExpressionEditorY);
				Box.MaxX = FMath::Max(Box.MaxX, N->MaterialExpressionEditorX + W);
				Box.MaxY = FMath::Max(Box.MaxY, N->MaterialExpressionEditorY + H);
			}
			if (Box.MinX != INT32_MAX && Box.MinY != INT32_MAX)
			{
				for (UMaterialExpression* N : Box.Nodes)
				{
					N->MaterialExpressionEditorX -= Box.MinX;
					N->MaterialExpressionEditorY -= Box.MinY;
				}
				Box.Width = Box.MaxX - Box.MinX;
				Box.Height = Box.MaxY - Box.MinY;
				Box.MinX = 0; Box.MinY = 0; Box.MaxX = Box.Width; Box.MaxY = Box.Height;
			}
		};

		// Run internal layout for every non-empty group
		LayoutSharedInputsShelf(Groups[GroupSharedInputs]);
		LayoutSugiyamaBox(Groups[GroupSharedLogic]);
		TArray<int32> ActiveLayerIds;
		for (int32 s = 0; s < RootSlots.Num(); ++s)
		{
			if (Groups[s].Nodes.Num() > 0)
			{
				LayoutSugiyamaBox(Groups[s]);
				ActiveLayerIds.Add(s);
			}
		}

		auto ShiftBoxTo = [&](FGroupBox& Box, int32 TargetLeftX, int32 TargetTopY)
		{
			if (Box.Nodes.Num() == 0) return;
			const int32 DX = Snap16(TargetLeftX - Box.MinX);
			const int32 DY = Snap16(TargetTopY - Box.MinY);
			for (UMaterialExpression* N : Box.Nodes)
			{
				N->MaterialExpressionEditorX += DX;
				N->MaterialExpressionEditorY += DY;
			}
			Box.MinX += DX; Box.MaxX += DX;
			Box.MinY += DY; Box.MaxY += DY;
		};

		// 5. Place RootUsages cleanly beside the Material Root node (X = -320)
		{
			int32 RootY = Snap16(-RootSlots.Num() * 48);
			for (int32 i = 0; i < RootUsages.Num(); ++i)
			{
				if (UMaterialExpressionNamedRerouteUsage* U = RootUsages[i])
				{
					U->MaterialExpressionEditorX = -320;
					U->MaterialExpressionEditorY = RootY;
					RootY += 96;
				}
			}
		}

		// 6. Balanced 2-column masonry grid for output layer comment boxes (never one skyscraper or one flat line!)
		constexpr int32 BoxGapX = 160;
		constexpr int32 BoxGapY = 160;
		int32 LayerRightAnchor = -560;
		int32 LeftMostX = LayerRightAnchor;

		if (ActiveLayerIds.Num() <= 3)
		{
			int32 CurY = -384;
			for (int32 id : ActiveLayerIds)
			{
				FGroupBox& B = Groups[id];
				ShiftBoxTo(B, LayerRightAnchor - B.Width, CurY);
				LeftMostX = FMath::Min(LeftMostX, B.MinX);
				CurY = B.MaxY + BoxGapY;
			}
		}
		else
		{
			// Partition active layers into 2 balanced columns (right col next to root, left col beside it)
			TArray<int32> RightColIds, LeftColIds;
			int32 RightH = 0, LeftH = 0, RightMaxW = 0, LeftMaxW = 0;
			for (int32 id : ActiveLayerIds)
			{
				const FGroupBox& B = Groups[id];
				if (RightH <= LeftH)
				{
					RightColIds.Add(id);
					RightH += B.Height + BoxGapY;
					RightMaxW = FMath::Max(RightMaxW, B.Width);
				}
				else
				{
					LeftColIds.Add(id);
					LeftH += B.Height + BoxGapY;
					LeftMaxW = FMath::Max(LeftMaxW, B.Width);
				}
			}

			int32 CurRY = -384;
			for (int32 id : RightColIds)
			{
				FGroupBox& B = Groups[id];
				ShiftBoxTo(B, LayerRightAnchor - B.Width, CurRY);
				LeftMostX = FMath::Min(LeftMostX, B.MinX);
				CurRY = B.MaxY + BoxGapY;
			}

			const int32 LeftColRightEdge = LayerRightAnchor - RightMaxW - BoxGapX;
			int32 CurLY = -384;
			for (int32 id : LeftColIds)
			{
				FGroupBox& B = Groups[id];
				ShiftBoxTo(B, LeftColRightEdge - B.Width, CurLY);
				LeftMostX = FMath::Min(LeftMostX, B.MinX);
				CurLY = B.MaxY + BoxGapY;
			}
		}

		// Place Shared Logic and Shared Inputs neatly to the left of the layer grid
		int32 SharedCursorX = LeftMostX - BoxGapX;
		if (Groups[GroupSharedLogic].Nodes.Num() > 0)
		{
			FGroupBox& SL = Groups[GroupSharedLogic];
			ShiftBoxTo(SL, SharedCursorX - SL.Width, -384);
			SharedCursorX = SL.MinX - BoxGapX;
		}
		if (Groups[GroupSharedInputs].Nodes.Num() > 0)
		{
			FGroupBox& SI = Groups[GroupSharedInputs];
			ShiftBoxTo(SI, SharedCursorX - SI.Width, -384);
		}

		// 7. Per-box strict non-overlap enforcement + unified comment boxes around every non-empty group
		constexpr int32 PadX = 24;
		constexpr int32 PadY = 24;
		for (FGroupBox& Box : Groups)
		{
			if (Box.Nodes.Num() == 0) continue;
			for (int32 Pass = 0; Pass < 6; ++Pass)
			{
				Box.Nodes.Sort([](const UMaterialExpression& A, const UMaterialExpression& B)
				{
					if (A.MaterialExpressionEditorX != B.MaterialExpressionEditorX)
						return A.MaterialExpressionEditorX < B.MaterialExpressionEditorX;
					return A.MaterialExpressionEditorY < B.MaterialExpressionEditorY;
				});
				bool bMoved = false;
				for (int32 i = 0; i < Box.Nodes.Num(); ++i)
				{
					UMaterialExpression* A = Box.Nodes[i];
					int32 AW = 0, AH = 0;
					EstimateNodeSize(A, AW, AH);
					const int32 AX1 = A->MaterialExpressionEditorX, AX2 = AX1 + AW + PadX;
					const int32 AY1 = A->MaterialExpressionEditorY, AY2 = AY1 + AH + PadY;
					for (int32 j = i + 1; j < Box.Nodes.Num(); ++j)
					{
						UMaterialExpression* B = Box.Nodes[j];
						if (B->MaterialExpressionEditorX >= AX2) break;
						int32 BW = 0, BH = 0;
						EstimateNodeSize(B, BW, BH);
						const int32 BX1 = B->MaterialExpressionEditorX, BX2 = BX1 + BW + PadX;
						const int32 BY1 = B->MaterialExpressionEditorY, BY2 = BY1 + BH + PadY;
						if (AX1 < BX2 && AX2 > BX1 && AY1 < BY2 && AY2 > BY1)
						{
							B->MaterialExpressionEditorY = Snap16(AY2);
							bMoved = true;
						}
					}
				}
				if (!bMoved) break;
			}

			int32 MinX = INT32_MAX, MaxX = INT32_MIN, MinY = INT32_MAX, MaxY = INT32_MIN;
			for (UMaterialExpression* N : Box.Nodes)
			{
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
					Cmt->Text = Box.Title;
					Cmt->CommentColor = Box.Color;
					Cmt->MaterialExpressionEditorX = Snap16(MinX - 48);
					Cmt->MaterialExpressionEditorY = Snap16(MinY - 64);
					Cmt->SizeX = Snap16((MaxX - MinX) + 96);
					Cmt->SizeY = Snap16(FMath::Max(160, (MaxY - MinY) + 104));
					Mat->GetExpressionCollection().AddComment(Cmt);
				}
			}
		}

		return DeadExprs.Num();
	}
}

bool FUExplorerShaderTranslator::TranslateMaterialShaderWithSwitchVariants(
	UMaterial* TargetMaterial,
	const TArray<FSwitchVariantInput>& Variants,
	const TMap<FString, UTexture2D*>& ImportedTextures,
	const TMap<FString, UTexture*>* ImportedAnyTextures)
{
#if defined(UEXPLORER_HEADLESS)
	if (!TargetMaterial || Variants.Num() == 0) return false;
	return TranslateMaterialShader(TargetMaterial, Variants[0].PixelShaderAsm, Variants[0].MatObj, ImportedTextures, ImportedAnyTextures);
#else
	if (!TargetMaterial || Variants.Num() == 0) return false;
	if (Variants.Num() == 1)
		return TranslateMaterialShader(TargetMaterial, Variants[0].PixelShaderAsm, Variants[0].MatObj, ImportedTextures, ImportedAnyTextures);

	const EBlendMode SavedBlend = TargetMaterial->BlendMode;
	const bool SavedTangentSpace = TargetMaterial->bTangentSpaceNormal;
	const bool SavedUseFromExpr = TargetMaterial->IsShadingModelFromMaterialExpression();
	const EMaterialShadingModel SavedSm = TargetMaterial->GetShadingModels().GetFirstShadingModel();

	TArray<TMap<EMaterialProperty, FExprPin>> VariantRoots;
	VariantRoots.SetNum(Variants.Num());
	int32 TotalNodes = 0;
	bool bAnyWorldNormal = false;

	for (int32 vi = 0; vi < Variants.Num(); ++vi)
	{
		const FSwitchVariantInput& V = Variants[vi];
		if (V.PixelShaderAsm.IsEmpty()) continue;
		TargetMaterial->bTangentSpaceNormal = SavedTangentSpace;
		FDxbcTranslatorContext Ctx(TargetMaterial, V.MatObj, ImportedTextures, ImportedAnyTextures);
		Ctx.bCaptureRootPinsOnly = true;
		const FString EffectivePsAsm = Ctx.RemapViewCbInAsm(V.PixelShaderAsm, Ctx.PsViewCbSlot);
		Ctx.TranslatePixelShaderSsa(EffectivePsAsm);
		if (!TargetMaterial->bTangentSpaceNormal) bAnyWorldNormal = true;
		FString VertexShaderAsm;
		const bool bDomainSupportsWpo = TargetMaterial->MaterialDomain != MD_DeferredDecal &&
		                                TargetMaterial->MaterialDomain != MD_PostProcess &&
		                                TargetMaterial->MaterialDomain != MD_UI &&
		                                TargetMaterial->MaterialDomain != MD_LightFunction;
		if (bDomainSupportsWpo && V.MatObj.IsValid() && V.MatObj->TryGetStringField(TEXT("VertexShaderAsm"), VertexShaderAsm) && !VertexShaderAsm.IsEmpty())
		{
			const FString EffectiveVsAsm = Ctx.RemapViewCbInAsm(VertexShaderAsm, Ctx.VsViewCbSlot);
			bool bWasExactZero = false;
			if (EffectiveVsAsm.Contains(TEXT("0x0019660d")))
			{
				if (!Ctx.TranslateVertexWpo(EffectiveVsAsm))
					Ctx.TranslateVertexWpoSsa(EffectiveVsAsm, &bWasExactZero);
			}
			else
			{
				if (!Ctx.TranslateVertexWpoSsa(EffectiveVsAsm, &bWasExactZero) && !bWasExactZero)
					Ctx.TranslateVertexWpo(EffectiveVsAsm);
			}
		}
		VariantRoots[vi] = MoveTemp(Ctx.CapturedRoots);
		TotalNodes += Ctx.NodeCounter;
	}

	// Restore root variant base flags; MI BasePropertyOverrides govern any per-MI differences.
	TargetMaterial->BlendMode = SavedBlend;
	TargetMaterial->bTangentSpaceNormal = bAnyWorldNormal ? false : SavedTangentSpace;
	if (!SavedUseFromExpr && SavedSm != MSM_FromMaterialExpression)
	{
		TargetMaterial->SetShadingModel(SavedSm);
		TargetMaterial->RebuildShadingModelField();
	}

	// Collect all switch names that actually vary across Variants (if root omits a key,
	// infer root default as the negation of the first explicit variant override).
	TMap<FString, bool> RootDefaults = Variants[0].Switches;
	TSet<FString> AllSwitchNames;
	for (const FSwitchVariantInput& V : Variants)
		for (const auto& KV : V.Switches) AllSwitchNames.Add(KV.Key);
	for (const FString& SwName : AllSwitchNames)
	{
		if (!RootDefaults.Contains(SwName))
		{
			bool InferredDef = false;
			for (const FSwitchVariantInput& V : Variants)
			{
				if (const bool* Found = V.Switches.Find(SwName))
				{
					InferredDef = !(*Found);
					break;
				}
			}
			RootDefaults.Add(SwName, InferredDef);
		}
	}
	TArray<FString> VaryingSwitches;
	for (const FString& SwName : AllSwitchNames)
	{
		bool bAnyT = false, bAnyF = false;
		const bool Def = RootDefaults.FindRef(SwName);
		for (const FSwitchVariantInput& V : Variants)
		{
			const bool* Found = V.Switches.Find(SwName);
			const bool Val = Found ? *Found : Def;
			bAnyT = bAnyT || Val;
			bAnyF = bAnyF || !Val;
		}
		if (bAnyT && bAnyF) VaryingSwitches.Add(SwName);
	}
	VaryingSwitches.Sort();

	auto MakeDefaultForProp = [&](EMaterialProperty Prop) -> FExprPin
	{
		if (Prop == MP_Normal)
		{
			UMaterialExpressionConstant3Vector* C3 = NewObject<UMaterialExpressionConstant3Vector>(TargetMaterial);
			C3->Constant = FLinearColor(0.0f, 0.0f, 1.0f, 0.0f);
			TargetMaterial->GetExpressionCollection().AddExpression(C3);
			return { C3, TEXT(""), 3, 0, false };
		}
		if (Prop == MP_BaseColor || Prop == MP_EmissiveColor || Prop == MP_WorldPositionOffset || Prop == MP_SubsurfaceColor)
		{
			UMaterialExpressionConstant3Vector* C3 = NewObject<UMaterialExpressionConstant3Vector>(TargetMaterial);
			C3->Constant = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
			TargetMaterial->GetExpressionCollection().AddExpression(C3);
			return { C3, TEXT(""), 3, 0, false };
		}
		UMaterialExpressionConstant* C = NewObject<UMaterialExpressionConstant>(TargetMaterial);
		C->R = (Prop == MP_OpacityMask || Prop == MP_Opacity) ? 1.0f : ((Prop == MP_Specular || Prop == MP_Roughness) ? 0.5f : 0.0f);
		TargetMaterial->GetExpressionCollection().AddExpression(C);
		return { C, TEXT(""), 1, 0, false };
	};

	auto ConnectPinToInput = [&](const FExprPin& Src, FExpressionInput& Dst)
	{
		if (!Src.Expr) return;
		if (!Src.OutputPin.IsEmpty())
		{
			const TArray<FExpressionOutput>& Outs = Src.Expr->GetOutputs();
			for (int32 oi = 0; oi < Outs.Num(); ++oi)
			{
				if (Outs[oi].OutputName.ToString().Equals(Src.OutputPin, ESearchCase::IgnoreCase))
				{
					Dst.Connect(oi, Src.Expr);
					return;
				}
			}
		}
		Dst.Connect(0, Src.Expr);
	};

	int32 SwitchNodesCreated = 0;
	auto BuildSwitchTree = [&](auto& Self, const TArray<int32>& Subset, EMaterialProperty Prop) -> FExprPin
	{
		if (Subset.Num() == 0) return FExprPin();
		if (Subset.Num() == 1)
			return VariantRoots[Subset[0]].FindRef(Prop);

		bool bAnyValid = false;
		for (int32 Idx : Subset)
			if (VariantRoots[Idx].Contains(Prop)) { bAnyValid = true; break; }
		if (!bAnyValid) return FExprPin();

		FString BestSw;
		int32 BestScore = MAX_int32;
		TArray<int32> BestT, BestF;
		for (const FString& SwName : VaryingSwitches)
		{
			const bool Def = RootDefaults.FindRef(SwName);
			TArray<int32> Ts, Fs;
			for (int32 Idx : Subset)
			{
				const bool* Found = Variants[Idx].Switches.Find(SwName);
				if (Found ? *Found : Def) Ts.Add(Idx);
				else Fs.Add(Idx);
			}
			if (Ts.Num() == 0 || Fs.Num() == 0) continue;
			const int32 Score = FMath::Abs(Ts.Num() - Fs.Num());
			if (Score < BestScore)
			{
				BestScore = Score;
				BestSw = SwName;
				BestT = MoveTemp(Ts);
				BestF = MoveTemp(Fs);
			}
		}
		if (BestSw.IsEmpty())
			return VariantRoots[Subset[0]].FindRef(Prop);

		FExprPin TruePin = Self(Self, BestT, Prop);
		FExprPin FalsePin = Self(Self, BestF, Prop);
		if (TruePin.Expr == FalsePin.Expr && TruePin.OutputPin == FalsePin.OutputPin)
			return TruePin;
		if (!TruePin.Expr) TruePin = MakeDefaultForProp(Prop);
		if (!FalsePin.Expr) FalsePin = MakeDefaultForProp(Prop);

		UMaterialExpressionStaticSwitchParameter* SwNode = NewObject<UMaterialExpressionStaticSwitchParameter>(TargetMaterial);
		SwNode->ParameterName = FName(*BestSw);
		SwNode->DefaultValue = RootDefaults.FindRef(BestSw);
		SwNode->Group = FName(TEXT("Static Switches"));
		ConnectPinToInput(TruePin, SwNode->A);
		ConnectPinToInput(FalsePin, SwNode->B);
		TargetMaterial->GetExpressionCollection().AddExpression(SwNode);
		++SwitchNodesCreated;
		return { SwNode, TEXT(""), 0, 0, false };
	};

	static const EMaterialProperty Props[] = {
		MP_BaseColor, MP_Metallic, MP_Specular, MP_Roughness, MP_EmissiveColor,
		MP_Opacity, MP_OpacityMask, MP_Normal, MP_WorldPositionOffset,
		MP_SubsurfaceColor, MP_CustomData0, MP_CustomData1
	};
	TArray<int32> AllIdx;
	for (int32 vi = 0; vi < Variants.Num(); ++vi)
		if (!Variants[vi].PixelShaderAsm.IsEmpty()) AllIdx.Add(vi);

	int32 ConnectedProps = 0;
	for (EMaterialProperty Prop : Props)
	{
		bool bHasAny = false;
		for (int32 Idx : AllIdx)
			if (VariantRoots[Idx].Contains(Prop)) { bHasAny = true; break; }
		if (!bHasAny) continue;
		FExprPin RootPin = BuildSwitchTree(BuildSwitchTree, AllIdx, Prop);
		if (RootPin.Expr)
		{
			ConnectToRootSmart(RootPin.Expr, RootPin.OutputPin, Prop);
			++ConnectedProps;
		}
	}

	const int32 PrunedCount = PruneUnusedAndLayoutMaterial(TargetMaterial);
	UE_LOG(LogUExplorerShaderTranslator, Display,
		TEXT("Merged %d static-switch variants into '%s': %d StaticSwitchParameter nodes, %d root props, %d pruned, %d expressions"),
		Variants.Num(), *TargetMaterial->GetName(), SwitchNodesCreated, ConnectedProps, PrunedCount, TargetMaterial->GetExpressions().Num());
	return TotalNodes > 0 && ConnectedProps > 0;
#endif
}

bool FUExplorerShaderTranslator::TranslateMaterialShader(
	UMaterial* TargetMaterial,
	const FString& PixelShaderAsm,
	const TSharedPtr<FJsonObject>& MatObj,
	const TMap<FString, UTexture2D*>& ImportedTextures,
	const TMap<FString, UTexture*>* ImportedAnyTextures)
{
	if (!TargetMaterial || PixelShaderAsm.IsEmpty())
	{
		return false;
	}

	FDxbcTranslatorContext Ctx(TargetMaterial, MatObj, ImportedTextures, ImportedAnyTextures);
	const FString EffectivePsAsm = Ctx.RemapViewCbInAsm(PixelShaderAsm, Ctx.PsViewCbSlot);
	// OLD LEGACY TRANSLATOR (kept per request — comment out TranslatePixelShaderSsa and uncomment below to revert):
	// Ctx.ParseAndBuild(EffectivePsAsm);
	const bool bSsaOk = Ctx.TranslatePixelShaderSsa(EffectivePsAsm);
	if (!bSsaOk)
	{
		UE_LOG(LogUExplorerShaderTranslator, Warning, TEXT("TranslateMaterialShader '%s': SSA lowering returned false"), *TargetMaterial->GetName());
	}
	const bool bHasO0 = Ctx.RegValues.Contains(TEXT("o0")) || Ctx.RegValues.Contains(TEXT("o0.xyz"));

	bool bConnectedWpo = false;
	FString VertexShaderAsm;
	const bool bDomainSupportsWpo = TargetMaterial->MaterialDomain != MD_DeferredDecal &&
	                                TargetMaterial->MaterialDomain != MD_PostProcess &&
	                                TargetMaterial->MaterialDomain != MD_UI &&
	                                TargetMaterial->MaterialDomain != MD_LightFunction;
	if (bDomainSupportsWpo && MatObj.IsValid() && MatObj->TryGetStringField(TEXT("VertexShaderAsm"), VertexShaderAsm) && !VertexShaderAsm.IsEmpty())
	{
		const FString EffectiveVsAsm = Ctx.RemapViewCbInAsm(VertexShaderAsm, Ctx.VsViewCbSlot);
		bool bWasExactZero = false;
		if (EffectiveVsAsm.Contains(TEXT("0x0019660d")))
		{
			// Prefer proven legacy Rand3DPCG16 3-limb uint32 decomposition when present in VS.
			bConnectedWpo = Ctx.TranslateVertexWpo(EffectiveVsAsm);
			if (!bConnectedWpo)
				bConnectedWpo = Ctx.TranslateVertexWpoSsa(EffectiveVsAsm, &bWasExactZero);
		}
		else
		{
			bConnectedWpo = Ctx.TranslateVertexWpoSsa(EffectiveVsAsm, &bWasExactZero);
			if (!bConnectedWpo && !bWasExactZero)
				bConnectedWpo = Ctx.TranslateVertexWpo(EffectiveVsAsm);
		}
	}
	else
	{
		UE_LOG(LogUExplorerShaderTranslator, Log, TEXT("TranslateMaterialShader '%s': VertexShaderAsm empty (no VS translated)"), *TargetMaterial->GetName());
	}

	bool bConnectedRefraction = false;
	FString DistortionShaderAsm;
	if (MatObj.IsValid() && MatObj->TryGetStringField(TEXT("DistortionShaderAsm"), DistortionShaderAsm) && !DistortionShaderAsm.IsEmpty())
	{
		const FString EffectiveDistAsm = Ctx.RemapViewCbInAsm(DistortionShaderAsm, Ctx.DistViewCbSlot);
		bConnectedRefraction = Ctx.TranslateDistortionRefraction(EffectiveDistAsm, MatObj);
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

bool FUExplorerShaderTranslator::TranslateMaterialShaderLegacy(
	UMaterial* TargetMaterial,
	const FString& PixelShaderAsm,
	const TSharedPtr<FJsonObject>& MatObj,
	const TMap<FString, UTexture2D*>& ImportedTextures,
	const TMap<FString, UTexture*>* ImportedAnyTextures)
{
	if (!TargetMaterial || PixelShaderAsm.IsEmpty())
	{
		return false;
	}
	FDxbcTranslatorContext Ctx(TargetMaterial, MatObj, ImportedTextures, ImportedAnyTextures);
	const FString EffectivePsAsm = Ctx.RemapViewCbInAsm(PixelShaderAsm, Ctx.PsViewCbSlot);
	Ctx.ParseAndBuild(EffectivePsAsm);
	const bool bHasO0 = Ctx.RegValues.Contains(TEXT("o0")) || Ctx.RegValues.Contains(TEXT("o0.xyz"));

	bool bConnectedWpo = false;
	FString VertexShaderAsm;
	const bool bDomainSupportsWpo = TargetMaterial->MaterialDomain != MD_DeferredDecal &&
	                                TargetMaterial->MaterialDomain != MD_PostProcess &&
	                                TargetMaterial->MaterialDomain != MD_UI &&
	                                TargetMaterial->MaterialDomain != MD_LightFunction;
	if (bDomainSupportsWpo && MatObj.IsValid() && MatObj->TryGetStringField(TEXT("VertexShaderAsm"), VertexShaderAsm) && !VertexShaderAsm.IsEmpty())
	{
		const FString EffectiveVsAsm = Ctx.RemapViewCbInAsm(VertexShaderAsm, Ctx.VsViewCbSlot);
		bConnectedWpo = Ctx.TranslateVertexWpo(EffectiveVsAsm);
	}

	bool bConnectedRefraction = false;
	FString DistortionShaderAsm;
	if (MatObj.IsValid() && MatObj->TryGetStringField(TEXT("DistortionShaderAsm"), DistortionShaderAsm) && !DistortionShaderAsm.IsEmpty())
	{
		const FString EffectiveDistAsm = Ctx.RemapViewCbInAsm(DistortionShaderAsm, Ctx.DistViewCbSlot);
		bConnectedRefraction = Ctx.TranslateDistortionRefraction(EffectiveDistAsm, MatObj);
	}

	const int32 PrunedCount = PruneUnusedAndLayoutMaterial(TargetMaterial);
	UE_LOG(LogUExplorerShaderTranslator, Log,
		TEXT("Legacy DXBC translated '%s' -> %d UE5 nodes (%d pruned, %d remaining; o0=%d, Opacity=%d, WPO=%d, Refraction=%d)"),
		*TargetMaterial->GetName(), Ctx.NodeCounter, PrunedCount, TargetMaterial->GetExpressions().Num(),
		bHasO0 ? 1 : 0, Ctx.CapturedOpacityPin.IsValid() ? 1 : 0, bConnectedWpo ? 1 : 0, bConnectedRefraction ? 1 : 0);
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

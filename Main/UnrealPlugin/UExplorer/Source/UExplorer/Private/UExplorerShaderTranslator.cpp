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
#include "Materials/MaterialExpressionDivide.h"
#include "Materials/MaterialExpressionMax.h"
#if !defined(UEXPLORER_HEADLESS)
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
#include "Materials/MaterialExpressionLogarithm2.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialExpressionObjectPositionWS.h"
#include "Materials/MaterialExpressionObjectRadius.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionPixelDepth.h"
#include "Materials/MaterialExpressionDepthFade.h"
#include "Engine/Texture2D.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Serialization/JsonSerializer.h"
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

	enum class EInputSemantic : uint8
	{
		Unknown,
		TexCoord0,
		TexCoord2,
		TexCoord4,
		VertexColor,
		VertexNormalWS,
		VertexTangentWS,
		IsFrontFace,
		SvPosition,
		ParticleColor,
		ParticleRandom,
		ParticleTime,
		ParticlePosition,
		ParticleSize,
		ParticleVelocity,
		DynamicParameter,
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

	static bool TryParseSingleLiteral(const FString& Op, float& OutVal)
	{
		FString Trim = Op.TrimStartAndEnd();
		if (!Trim.StartsWith(TEXT("l(")) || !Trim.EndsWith(TEXT(")"))) return false;
		FString Inner = Trim.Mid(2, Trim.Len() - 3);
		TArray<FString> Parts;
		Inner.ParseIntoArray(Parts, TEXT(","), true);
		if (Parts.Num() == 0) return false;
		OutVal = FCString::Atof(*Parts[0].TrimStartAndEnd());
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
			OutVal = FCString::Atof(*Parts[FMath::Min(Lane, Parts.Num() - 1)].TrimStartAndEnd());
			return true;
		}
		bool bFirst = true;
		for (int32 k = 0; k < DstMask.Len(); ++k)
		{
			const TCHAR C = DstMask[k];
			const int32 Lane = (C == TEXT('y')) ? 1 : (C == TEXT('z')) ? 2 : (C == TEXT('w')) ? 3 : 0;
			const float V = FCString::Atof(*Parts[FMath::Min(Lane, Parts.Num() - 1)].TrimStartAndEnd());
			if (bFirst) { OutVal = V; bFirst = false; }
			else if (!FMath::IsNearlyEqual(V, OutVal, 1e-4f)) return false;
		}
		return !bFirst;
	}

	static void SplitRegSwizzle(const FString& Raw, FString& OutBase, FString& OutSwizzle)
	{
		int32 DotIdx = INDEX_NONE;
		if (Raw.FindLastChar(TEXT('.'), DotIdx))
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
		TArray<FString> Args;
	};

	static bool ParseInstruction(const FString& Line, FDxbcInstruction& OutInst)
	{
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
		int32 TokenStart = 0;
		for (int32 i = 0; i < ArgsStr.Len(); ++i)
		{
			const TCHAR Ch = ArgsStr[i];
			if (Ch == TEXT('(')) ParenDepth++;
			else if (Ch == TEXT(')')) ParenDepth--;
			else if (Ch == TEXT(',') && ParenDepth == 0)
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
		TArray<FLinearColor> EvaluatedCbSlots;
		TMap<FString, FString> CbSlotParamNames;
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
			    Cast<UMaterialExpressionDistance>(E))
				return 1;
			if (Cast<UMaterialExpressionConstant2Vector>(E) || Cast<UMaterialExpressionTextureCoordinate>(E) ||
			    Cast<UMaterialExpressionPanner>(E))
				return 2;
			if (Cast<UMaterialExpressionConstant3Vector>(E) || Cast<UMaterialExpressionWorldPosition>(E) ||
			    Cast<UMaterialExpressionObjectPositionWS>(E) || Cast<UMaterialExpressionActorPositionWS>(E) ||
			    Cast<UMaterialExpressionCameraPositionWS>(E) || Cast<UMaterialExpressionCameraVectorWS>(E) ||
			    Cast<UMaterialExpressionVertexNormalWS>(E) || Cast<UMaterialExpressionPixelNormalWS>(E) ||
			    Cast<UMaterialExpressionVectorParameter>(E) || Cast<UMaterialExpressionTextureBase>(E) ||
			    Cast<UMaterialExpressionVertexColor>(E) || Cast<UMaterialExpressionParticleColor>(E) ||
			    Cast<UMaterialExpressionCrossProduct>(E))
				return 3;
			if (Cast<UMaterialExpressionConstant4Vector>(E) || Cast<UMaterialExpressionCollectionParameter>(E)) return 4;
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
			if (const UMaterialExpressionPower* N = Cast<UMaterialExpressionPower>(E)) return InferInput(N->Base);
			if (const UMaterialExpressionLinearInterpolate* N = Cast<UMaterialExpressionLinearInterpolate>(E)) return InferBin(N->A, N->B);
			if (const UMaterialExpressionClamp* N = Cast<UMaterialExpressionClamp>(E)) return InferInput(N->Input);
			if (const UMaterialExpressionIf* N = Cast<UMaterialExpressionIf>(E)) return InferBin(N->AGreaterThanB, N->ALessThanB);
			return Fallback;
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
			const int32 D = FMath::Max(0, FMath::Min(A.Depth, B.Depth) - 1);
			UMaterialExpressionAppendVector* App = Spawn<UMaterialExpressionAppendVector>(D);
			if (!App) return A;
			ConnectSmart(A.Expr, A.OutputPin, App, TEXT("A"));
			ConnectSmart(B.Expr, B.OutputPin, App, TEXT("B"));
			return { App, TEXT(""), A.NumChannels + B.NumChannels, D, false };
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
			if (Base.Equals(TranslatedWorldPosReg) && (Mask.IsEmpty() || Mask.Contains(TEXT("x")) || Mask.Contains(TEXT("y")) || Mask.Contains(TEXT("z"))))
				TranslatedWorldPosReg.Empty();
			if (Base.Equals(CameraVecRsqBase) && (Mask.IsEmpty() || Mask.Contains(FString::Chr(CameraVecRsqLane))))
				CameraVecRsqReg.Empty();
			ClearTrackedRegSet(SvPosRectRegs, Base, Mask);
			ClearTrackedRegSet(PixelDepthRegs, Base, Mask);
			ClearTrackedRegSet(SceneDepthRegs, Base, Mask);
			ClearTrackedRegSet(SceneDepthDiffRegs, Base, Mask);
			ClearTrackedRegSet(ClipScreenPosRegs, Base, Mask);
			ClearTrackedRegSet(ClipScreenPosWRegs, Base, Mask);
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
				RegValues.Add(FString::Printf(TEXT("%s.%s"), *Base, *Mask), Pin);
			}
		}

		bool ExtractLaneFromStored(const FString& Base, TCHAR Ch, FExprPin& OutPin, bool bAllowWholeBase = true)
		{
			const FString LaneKey = FString::Printf(TEXT("%s.%c"), *Base, Ch);
			if (FExprPin* Direct = RegValues.Find(LaneKey))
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
				if (FExprPin* SrcPtr = RegValues.Find(Base + Def.KeySuffix))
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
				FString Inner = RawOp.Mid(2, RawOp.Len() - 3);
				TArray<FString> Parts;
				Inner.ParseIntoArray(Parts, TEXT(","), true);
				TArray<float> Vals;
				for (FString& P : Parts) { P.TrimStartAndEndInline(); Vals.Add(FCString::Atof(*P)); }
				// In DXBC, 4-lane literals l(a,b,c,d) are aligned to the destination write mask (e.g. .zw -> (c,d), .xzw -> (a,c,d)),
				// EXCEPT for dot products (dp2/dp3/dp4) which always consume lanes xy/xyz/xyzw regardless of dst mask!
				if (Vals.Num() == 4 && !CurrentDstMask.IsEmpty() && !CurrentDstMask.Equals(TEXT("xyzw")) && !CurrentOpCode.StartsWith(TEXT("dp")))
				{
					TArray<float> Aligned;
					if (CurrentDstMask.Contains(TEXT("x"))) Aligned.Add(Vals[0]);
					if (CurrentDstMask.Contains(TEXT("y"))) Aligned.Add(Vals[1]);
					if (CurrentDstMask.Contains(TEXT("z"))) Aligned.Add(Vals[2]);
					if (CurrentDstMask.Contains(TEXT("w"))) Aligned.Add(Vals[3]);
					if (Aligned.Num() > 0)
						Vals = MoveTemp(Aligned);
				}
				else if (Vals.Num() == 4 && CurrentOpCode == TEXT("dp2"))
				{
					Vals.SetNum(2);
				}
				else if (Vals.Num() == 4 && CurrentOpCode == TEXT("dp3"))
				{
					Vals.SetNum(3);
				}
				if (Vals.Num() <= 1)
				{
					Result = MakeConst(Vals.Num() == 1 ? Vals[0] : 0.0f, 6);
				}
				else if (Vals.Num() == 2 || (Vals.Num() == 4 && FMath::IsNearlyZero(Vals[2]) && FMath::IsNearlyZero(Vals[3])))
				{
					UMaterialExpressionConstant2Vector* C2 = Spawn<UMaterialExpressionConstant2Vector>(6);
					if (C2) { C2->R = Vals[0]; C2->G = Vals[1]; }
					Result = { C2, TEXT(""), 2, 6, false };
				}
				else if (Vals.Num() == 3 || (Vals.Num() == 4 && FMath::IsNearlyZero(Vals[3])))
				{
					UMaterialExpressionConstant3Vector* C3 = Spawn<UMaterialExpressionConstant3Vector>(6);
					if (C3) C3->Constant = FLinearColor(Vals[0], Vals[1], Vals[2], 1.0f);
					Result = { C3, TEXT(""), 3, 6, false };
				}
				else
				{
					UMaterialExpressionConstant4Vector* C4 = Spawn<UMaterialExpressionConstant4Vector>(6);
					if (C4) C4->Constant = FLinearColor(Vals[0], Vals[1], Vals[2], Vals[3]);
					Result = { C4, TEXT(""), 4, 6, false };
				}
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
					if (*Sem == EInputSemantic::ParticleColor)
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
					else if (*Sem == EInputSemantic::TexCoord0 || *Sem == EInputSemantic::TexCoord2 || *Sem == EInputSemantic::TexCoord4)
					{
						const int32 BaseCoordIdx = (*Sem == EInputSemantic::TexCoord0) ? 0 : (*Sem == EInputSemantic::TexCoord2) ? 2 : 4;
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
							const bool bIsPackedScalarSlot = (!bHasWholeName && (bHasCompNames || (CbVectorCount > 0 && SlotIdx >= CbVectorCount)));

							auto ResolveMaterialScalarLane = [&](int32 InSlot, int32 CompOff) -> FExprPin
							{
								static const TCHAR CompChars[] = { TEXT('x'), TEXT('y'), TEXT('z'), TEXT('w') };
								const TCHAR CompChar = CompChars[FMath::Clamp(CompOff, 0, 3)];
								const FString LaneKey = FString::Printf(TEXT("MAT|%s|%c"), *Base, CompChar);
								if (FExprPin* CachedLane = ParamCache.Find(LaneKey))
									return *CachedLane;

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
									Result = CombinePins(VecPin, { VecPin.Expr, TEXT("A"), 1, VecPin.Depth, false, false });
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

		void ParseHeaderAndSignature(const TArray<FString>& Lines)
		{
			InputSemantics.Empty();
			InputDynParamIndex.Empty();
			SvPosReg.Empty();
			PrimIdRegs.Empty();

			bool bInInputSig = false;
			int32 MaxCbIndex = 2;
			int32 ParsedViewCb = -1;
			const bool bIsNiagaraSprite = PsVertexFactory.Contains(TEXT("NiagaraSprite")) || PsVertexFactory.Contains(TEXT("ParticleSprite"));
			const bool bIsNiagaraRibbon = PsVertexFactory.Contains(TEXT("NiagaraRibbon"));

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
							// In TSlateMaterialShaderPSDefault (MD_UI), TEXCOORD1 (v4) carries UV0 (.xy) and UV1 (.zw)
							if (Material && Material->MaterialDomain == MD_UI)
								InputSemantics.Add(RegName, EInputSemantic::TexCoord0);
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
			PrimStructRowOffsets.Empty();
			CachedTexCoords.Empty();
			CachedDynamicParams.Empty();
			CachedVertexColor = nullptr;
			CachedVertexNormalWS = nullptr;
			CachedVertexTangentWS = nullptr;
			CachedTwoSidedSign = nullptr;
			CachedScreenPos = nullptr;
			CachedObjectPos = FExprPin();
			TranslatedWorldPosReg.Empty();
			CameraVecRsqReg.Empty();
			bSawSceneDepthSample = false;
			GraphYOffset = 0;
			bInVertexShader = false;

			TArray<FString> Lines;
			Asm.ParseIntoArrayLines(Lines, true);
			ParseHeaderAndSignature(Lines);

			// 1. Tokenize instructions while stripping UE BasePass / runtime-overlay if_nz branches
			//    (Velocity, DebugBounds, Fog, Curie overlays — keep the `else` fast-path!)
			TArray<FDxbcInstruction> Insts;
			int32 SkipIfDepth = 0;
			bool bInElseBranch = false;

			for (FString Line : Lines)
			{
				Line.TrimStartAndEndInline();
				if (Line.IsEmpty() || Line.StartsWith(TEXT("//")) || Line.StartsWith(TEXT("dcl_")) ||
					Line.StartsWith(TEXT("ps_")) || Line.StartsWith(TEXT("ret")) ||
					Line.StartsWith(TEXT("[")) || Line.StartsWith(TEXT("status=")) ||
					Line.StartsWith(TEXT("target=")) || Line.StartsWith(TEXT("ue ")) ||
					Line.StartsWith(TEXT("(")))
				{
					continue;
				}

				if (Line.StartsWith(TEXT("if_nz")) || Line.StartsWith(TEXT("if_z"))) { SkipIfDepth++; bInElseBranch = false; continue; }
				if (Line.StartsWith(TEXT("else"))) { if (SkipIfDepth == 1) bInElseBranch = true; continue; }
				if (Line.StartsWith(TEXT("endif"))) { if (SkipIfDepth > 0) SkipIfDepth--; if (SkipIfDepth == 0) bInElseBranch = false; continue; }
				if (SkipIfDepth > 0 && !bInElseBranch) continue;

				FDxbcInstruction Inst;
				if (!ParseInstruction(Line, Inst)) continue;
				Insts.Add(MoveTemp(Inst));
			}

			// 2. Walk instructions with exact UE FHLSLMaterialTranslator idiom reversal
			for (int32 i = 0; i < Insts.Num(); ++i)
			{
				const FDxbcInstruction& Inst = Insts[i];
				if (Inst.Args.Num() < 2 && Inst.OpCode != TEXT("discard_nz") && Inst.OpCode != TEXT("discard_z")) continue;
				SetActiveInst(Inst);

				// MD_LightFunction: FLightFunctionPS computes LightFunctionUV in r0.xyzw via mad(..., 0.5, 0.5) + movc -> TexCoord0!
				if (Material && Material->MaterialDomain == MD_LightFunction &&
					Inst.OpCode == TEXT("movc") && Inst.Args.Num() >= 4 && CurrentDstMask.Equals(TEXT("xyzw")) &&
					i > 0 && Insts[i - 1].OpCode == TEXT("mad") && Insts[i - 1].Args.Num() >= 4 &&
					Insts[i - 1].Args[2].Contains(TEXT("0.500000")) && Insts[i - 1].Args[3].Contains(TEXT("0.500000")))
				{
					FExprPin TC0 = GetOrSpawnTexCoord(0);
					FString DstBase, DstMask;
					SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
					SetReg(DstBase + TEXT(".xy"), TC0);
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
					continue;
				}
				if (Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3 &&
					Inst.Args[2].Contains(ViewCbPrefix + TEXT("[70]")))
				{
					// Demote UE5 LWC FWSVector3 WorldPosition -> float3 so SM6 never hits LWC mismatch
					if (!CachedWorldPos) CachedWorldPos = Spawn<UMaterialExpressionWorldPosition>(8);
					FExprPin WPosPin = MakeDemotedWS(CachedWorldPos, 7);
					if (CurrentDstMask.Len() == 1)
					{
						FString B70, S70;
						SplitRegSwizzle(Inst.Args[2], B70, S70);
						FString Eff70 = ComputeEffectiveSwizzle(S70.IsEmpty() ? TEXT("x") : S70, false);
						if (!Eff70.IsEmpty())
							WPosPin = ApplyMask(WPosPin, Eff70.Left(1), true);
					}
					SetReg(Inst.Args[0], WPosPin);
					continue;
				}

				// ScreenPosition: PixelPosition (add dst, vSvPos, -View[129]) & ViewSize AspectRatio (div View[130].x, View[130].y)
				if (Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3 && !SvPosReg.IsEmpty())
				{
					FString Base1, Sw1, Base2, Sw2;
					SplitRegSwizzle(Inst.Args[1], Base1, Sw1);
					SplitRegSwizzle(Inst.Args[2], Base2, Sw2);
					const bool bSvPos129 =
						(Base1.Equals(SvPosReg, ESearchCase::IgnoreCase) && !Inst.Args[1].StartsWith(TEXT("-")) && Inst.Args[2].Contains(ViewCbPrefix + TEXT("[129]"))) ||
						(Base2.Equals(SvPosReg, ESearchCase::IgnoreCase) && !Inst.Args[2].StartsWith(TEXT("-")) && Inst.Args[1].Contains(ViewCbPrefix + TEXT("[129]")));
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
					const bool bArg1Cb130 = Inst.Args[1].StartsWith(ViewCbPrefix + TEXT("[130]"));
					const bool bArg2Cb130 = Inst.Args[2].StartsWith(ViewCbPrefix + TEXT("[130]"));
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
						FString TwpEff = ComputeEffectiveSwizzle(TwpSwiz, false);
						if (!TwpEff.IsEmpty() && !TwpEff.Equals(TEXT("xyz")))
							CamPin = ApplyMask(CamPin, TwpEff, true);
						else if (CurrentDstMask.Len() > 0 && CurrentDstMask.Len() < 3)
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
						TranslatedWorldPosReg.Empty();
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
					else if (RowOff == 4 || CurrentDstMask.Len() == 1)
					{
						SetReg(Inst.Args[0], MakeConst(1.0f, 7));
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
					FExprPin Bp; Bp.bIsBoilerplate = true;
					SetReg(Inst.Args[0], Bp);
					continue;
				}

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
							float DefaultVal = 1.0f;
							TryParseSingleLiteral(Insts[i + 1].Args[3], DefaultVal);

							UMaterialExpressionDynamicParameter* DP = GetOrSpawnDynamicParam(ParamIdx);
							int32 DynIdx = 0;
							if (DynSwizzle.StartsWith(TEXT("y"))) DynIdx = 1;
							else if (DynSwizzle.StartsWith(TEXT("z"))) DynIdx = 2;
							else if (DynSwizzle.StartsWith(TEXT("w"))) DynIdx = 3;

							if (DP)
							{
								if (DynIdx == 0) DP->DefaultValue.R = DefaultVal;
								else if (DynIdx == 1) DP->DefaultValue.G = DefaultVal;
								else if (DynIdx == 2) DP->DefaultValue.B = DefaultVal;
								else if (DynIdx == 3) DP->DefaultValue.A = DefaultVal;
							}
							const FString PinName = DynamicParamPinForLane(DP, DynIdx);
							SetActiveInst(Insts[i + 1]);
							SetReg(Insts[i + 1].Args[0], { DP, PinName, 1, 4, false });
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
					UMaterialExpressionPower* PowNode = Spawn<UMaterialExpressionPower>(D);
					if (PowNode)
					{
						ConnectSmart(BasePin.Expr, BasePin.OutputPin, PowNode, TEXT("Base"));
						if (bLitExp)
							PowNode->ConstExponent = ExpLit;
						else if (ExpPin.IsValid())
							ConnectSmart(ExpPin.Expr, ExpPin.OutputPin, PowNode, TEXT("Exp"));
					}
					const int32 OutCh = FMath::Max(BasePin.NumChannels, (!bLitExp && ExpPin.IsValid()) ? ExpPin.NumChannels : 1);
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
					FString LogDstBase, LogDstMask, Mul1Base, Mul1Swiz;
					SplitRegSwizzle(Insts[i + 1].Args[0], LogDstBase, LogDstMask);
					SplitRegSwizzle(Insts[i + 2].Args[1], Mul1Base, Mul1Swiz);
					FString Mul1Eff = ComputeEffectiveSwizzle(Mul1Swiz, false);
					const bool bArg1IsLog = !LogDstBase.IsEmpty() && Mul1Base.Equals(LogDstBase) &&
						(LogDstMask.IsEmpty() || Mul1Eff.IsEmpty() || LogDstMask.Contains(Mul1Eff.Left(1)));
					const FString& ExpArg = bArg1IsLog ? Insts[i + 2].Args[2] : Insts[i + 2].Args[1];

					if (BasePin.IsValid())
					{
						FExprPin PowPin = EmitPowFromBaseAndExpArg(BasePin, ExpArg, Insts[i + 3].bSaturate);
						SetActiveInst(Insts[i + 3]);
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

				// Idiom 4: Additive/Translucent Opacity capture (mov_sat rN.w, src) - strictly alpha lane .w!
				if (Inst.OpCode == TEXT("mov") && Inst.bSaturate && Inst.Args.Num() >= 2 && CurrentDstMask.Equals(TEXT("w")))
				{
					FExprPin OpacSrc = ResolveOperand(Inst.Args[1]);
					if (OpacSrc.IsValid())
					{
						CapturedOpacityPin = OpacSrc;
						SetReg(Inst.Args[0], OpacSrc);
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
				if ((Inst.OpCode == TEXT("div") || Inst.OpCode == TEXT("mul")) && Inst.bSaturate && Inst.Args.Num() >= 3)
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

				// Compare instructions (lt / ge / eq / ne) saved for subsequent movc or and
				if ((Inst.OpCode == TEXT("lt") || Inst.OpCode == TEXT("ge") || Inst.OpCode == TEXT("eq") || Inst.OpCode == TEXT("ne")) && Inst.Args.Num() >= 3)
				{
					if (Inst.OpCode == TEXT("lt") && Inst.Args[1].Contains(ViewCbPrefix + TEXT("[31]")))
					{
						PixelDepthCondReg = Inst.Args[0];
						continue;
					}
					FExprPin A = ResolveOperand(Inst.Args[1]);
					FExprPin B = ResolveOperand(Inst.Args[2]);
					if (A.IsValid() && B.IsValid())
					{
						const ECompareOp Op = (Inst.OpCode == TEXT("lt")) ? ECompareOp::Lt
							: (Inst.OpCode == TEXT("eq")) ? ECompareOp::Eq
							: (Inst.OpCode == TEXT("ne")) ? ECompareOp::Ne
							: ECompareOp::Ge;
						FString CmpBase, CmpMask;
						SplitRegSwizzle(Inst.Args[0], CmpBase, CmpMask);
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
					continue;
				}

				// Standard instructions
				FExprPin OutPin;
				if (Inst.OpCode == TEXT("and") && Inst.Args.Num() >= 3)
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
					if (const FCompareCond* CmpPtr = FindCompare(Inst.Args[2]))
					{
						FCompareCond CmpCopy = *CmpPtr;
						FExprPin Val = ResolveOperand(Inst.Args[1]);
						if (Val.IsValid())
							OutPin = EmitCompareIf(CmpCopy, Val, MakeConst(0.0f, Val.Depth));
						else if (const FCompareCond* CmpPtr2 = FindCompare(Inst.Args[1]))
						{
							FCompareCond CmpCopy2 = *CmpPtr2;
							FExprPin Val2 = ResolveOperand(Inst.Args[2]);
							if (Val2.IsValid())
								OutPin = EmitCompareIf(CmpCopy2, Val2, MakeConst(0.0f, Val2.Depth));
						}
					}
					else if (const FCompareCond* CmpPtr2 = FindCompare(Inst.Args[1]))
					{
						FCompareCond CmpCopy = *CmpPtr2;
						if (Inst.Args[2].Contains(TEXT("0x3f800000")))
						{
							FString DstB, DstM; SplitRegSwizzle(Inst.Args[0], DstB, DstM);
							FString OpB, OpS; SplitRegSwizzle(Inst.Args[1], OpB, OpS);
							FString OpEff = ComputeEffectiveSwizzle(OpS, false);
							if (DstM.Len() > 1 && OpEff.Len() >= DstM.Len())
							{
								for (int32 li = 0; li < DstM.Len(); ++li)
								{
									const FString LaneOp = FString::Printf(TEXT("%s.%c"), *OpB, OpEff[li]);
									const FString LaneDst = FString::Printf(TEXT("%s.%c"), *DstB, DstM[li]);
									if (const FCompareCond* LCmp = FindCompare(LaneOp))
										SetReg(LaneDst, EmitCompareIf(*LCmp, MakeConst(1.0f, 5), MakeConst(0.0f, 5)));
								}
								continue;
							}
							OutPin = EmitCompareIf(CmpCopy, MakeConst(1.0f, 5), MakeConst(0.0f, 5));
						}
						else
						{
							FExprPin Val = ResolveOperand(Inst.Args[2]);
							if (Val.IsValid())
								OutPin = EmitCompareIf(CmpCopy, Val, MakeConst(0.0f, Val.Depth));
						}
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
							}
							else if (IsAllZeroLit(Inst.Args[2]) && FalseVal.IsValid())
							{
								OutPin = FalseVal;
							}
							else if (TrueVal.IsValid())
							{
								OutPin = TrueVal;
							}
							else if (FalseVal.IsValid())
							{
								OutPin = FalseVal;
							}
							else if (TrueVal.bIsBoilerplate || FalseVal.bIsBoilerplate)
							{
								FExprPin Bp; Bp.bIsBoilerplate = true;
								SetReg(Inst.Args[0], Bp);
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
				else if ((Inst.OpCode == TEXT("add") || Inst.OpCode == TEXT("mul") || Inst.OpCode == TEXT("div") ||
					Inst.OpCode == TEXT("min") || Inst.OpCode == TEXT("max")) && Inst.Args.Num() >= 3)
				{
					const bool bInSceneDepth = IsTrackedReg(SceneDepthRegs, Inst.Args[1]) || IsTrackedReg(SceneDepthRegs, Inst.Args[2]);
					const bool bClipPosDiv = Inst.OpCode == TEXT("div") &&
						IsTrackedReg(ClipScreenPosRegs, Inst.Args[1]) &&
						IsTrackedReg(ClipScreenPosWRegs, Inst.Args[2]);
					const bool bClipPosScale = Inst.OpCode == TEXT("mul") &&
						(IsTrackedReg(ClipScreenPosRegs, Inst.Args[1]) || IsTrackedReg(ClipScreenPosRegs, Inst.Args[2]));
					const bool bHadClipWOnDst = IsTrackedReg(ClipScreenPosWRegs, Inst.Args[0]);
					FExprPin A = ResolveOperand(Inst.Args[1]);
					FExprPin B = ResolveOperand(Inst.Args[2]);

					if (bClipPosDiv && A.IsValid() && !A.bIsBoilerplate)
					{
						SetReg(Inst.Args[0], A);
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

					// Capture & strip BasePassPS Additive Opacity premultiply right before output o0
					if (Inst.OpCode == TEXT("mul") && CurrentDstMask.Equals(TEXT("xyz")) &&
						Material->BlendMode == BLEND_Additive &&
						i + 1 < Insts.Num() && Insts[i + 1].Args.Num() >= 2 && Insts[i + 1].Args[0].StartsWith(TEXT("o0")))
					{
						if (A.NumChannels == 1 && B.NumChannels >= 3) { CapturedOpacityPin = A; SetReg(Inst.Args[0], B); continue; }
						if (B.NumChannels == 1 && A.NumChannels >= 3) { CapturedOpacityPin = B; SetReg(Inst.Args[0], A); continue; }
					}

					// Skip BasePassPS Additive Opacity premultiply (r0.xyz = Opacity * Emissive) so Emissive & Opacity stay cleanly separated!
					if (Inst.OpCode == TEXT("mul") && Material->BlendMode == BLEND_Additive && CapturedOpacityPin.IsValid() &&
						(A.Expr == CapturedOpacityPin.Expr && A.OutputPin == CapturedOpacityPin.OutputPin))
					{
						SetReg(Inst.Args[0], B);
						continue;
					}
					if (Inst.OpCode == TEXT("mul") && Material->BlendMode == BLEND_Additive && CapturedOpacityPin.IsValid() &&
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

					MatchBinaryChannels(A, B);
					const int32 D = FMath::Max(0, FMath::Min(A.Depth, B.Depth) - 1);
					UMaterialExpression* Node = nullptr;
					if (Inst.OpCode == TEXT("add")) Node = Spawn<UMaterialExpressionAdd>(D);
					else if (Inst.OpCode == TEXT("mul")) Node = Spawn<UMaterialExpressionMultiply>(D);
					else if (Inst.OpCode == TEXT("div")) Node = Spawn<UMaterialExpressionDivide>(D);
					else if (Inst.OpCode == TEXT("min")) Node = Spawn<UMaterialExpressionMin>(D);
					else Node = Spawn<UMaterialExpressionMax>(D);
					ConnectSmart(A.Expr, A.OutputPin, Node, TEXT("A"));
					ConnectSmart(B.Expr, B.OutputPin, Node, TEXT("B"));
					OutPin = { Node, TEXT(""), FMath::Max(A.NumChannels, B.NumChannels), D, false };
				}
				else if (Inst.OpCode == TEXT("mad") && Inst.Args.Num() >= 4)
				{
					const bool bInSceneDepth = IsTrackedReg(SceneDepthRegs, Inst.Args[1]) ||
						IsTrackedReg(SceneDepthRegs, Inst.Args[2]) ||
						IsTrackedReg(SceneDepthRegs, Inst.Args[3]);
					// MD_DeferredDecal: `mad r0.xyz, r0.xyzx, l(0.5, 0.5, 0.5, 0), l(0.5, 0.5, 0.5, 0)` maps
					// decal projection space [-1..1] to Decal UV [0..1] where .yz is TexCoord0!
					if (Material && Material->MaterialDomain == MD_DeferredDecal && CurrentDstMask.Equals(TEXT("xyz")))
					{
						float LitB = 0.0f, LitC = 0.0f;
						if (TryParseSingleLiteral(Inst.Args[2], LitB) && TryParseSingleLiteral(Inst.Args[3], LitC) &&
						    FMath::IsNearlyEqual(LitB, 0.5f, 0.01f) && FMath::IsNearlyEqual(LitC, 0.5f, 0.01f))
						{
							FExprPin TC0 = GetOrSpawnTexCoord(0);
							FExprPin DecalPos = CombinePins(MakeConst(0.5f, 7), TC0);
							SetReg(Inst.Args[0], DecalPos);
							continue;
						}
					}

					FExprPin A = ResolveOperand(Inst.Args[1]);
					FExprPin B = ResolveOperand(Inst.Args[2]);
					FExprPin C = ResolveOperand(Inst.Args[3]);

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
					// LightFunctionPixelShader: GreyScale = dot(Color, .3f). Keep the color itself; UE5 applies the same greyscale.
					if (Material && Material->MaterialDomain == MD_LightFunction && Inst.OpCode == TEXT("dp3"))
					{
						float Lit = 0.0f;
						if (TryParseSingleLiteral(Inst.Args[2], Lit) && FMath::IsNearlyEqual(Lit, 0.3f, 0.002f) && A.IsValid() && !A.bIsBoilerplate)
							CapturedLightFunctionColor = A;
						else if (TryParseSingleLiteral(Inst.Args[1], Lit) && FMath::IsNearlyEqual(Lit, 0.3f, 0.002f) && B.IsValid() && !B.bIsBoilerplate)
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
				else if ((Inst.OpCode == TEXT("sqrt") || Inst.OpCode == TEXT("rsq") || Inst.OpCode == TEXT("exp") ||
					Inst.OpCode == TEXT("log") || Inst.OpCode == TEXT("frc") ||
					Inst.OpCode == TEXT("round_ni") || Inst.OpCode == TEXT("round_pi") || Inst.OpCode == TEXT("round_ne")) && Inst.Args.Num() >= 2)
				{
					FExprPin A = ResolveOperand(Inst.Args[1]);
					if (A.IsValid())
					{
						const int32 D = FMath::Max(0, A.Depth - 1);
						if (Inst.OpCode == TEXT("rsq"))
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
							FExprPin Two = MakeConst(2.0f, D + 1);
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
					}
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
					if (const FCompareCond* Cmp = CompareConds.Find(CondKey))
					{
						// Standard UE BLEND_Masked pattern: add rM, Mask, -ClipVal ; lt rC, rM, 0 ; discard_nz rC
						MaskPin = Cmp->A.IsValid() ? Cmp->A : Cmp->B;
						if (UMaterialExpressionSubtract* Sub = Cast<UMaterialExpressionSubtract>(MaskPin.Expr))
						{
							if (Sub->A.Expression && Cast<UMaterialExpressionConstant>(Sub->B.Expression))
							{
								MaskPin = { Sub->A.Expression, TEXT(""), 1, MaskPin.Depth + 1, false };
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
										ConnectSmart(SafeUv.Expr, SafeUv.OutputPin, St, TEXT("UVs"));
								}
							}
							SetReg(Inst.Args[0], { St, TEXT("Color"), 4, D, false });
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
					FString TexReg = Inst.Args[2];
					FString TexBase, TexSwiz;
					SplitRegSwizzle(TexReg, TexBase, TexSwiz);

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
					if (TexNode && TexNode->SamplerType == SAMPLERTYPE_Normal && OutPin.IsValid())
					{
						// SAMPLERTYPE_Normal already unpacks [0,1] -> [-1,1], whereas DXBC sample_b returns [0,1] before mad *2 - 1.
						const int32 Dn = FMath::Max(0, D - 1);
						UMaterialExpressionMultiply* Half = Spawn<UMaterialExpressionMultiply>(Dn);
						if (Half) Half->ConstB = 0.5f;
						ConnectSmart(OutPin.Expr, OutPin.OutputPin, Half, TEXT("A"));
						UMaterialExpressionAdd* Bias = Spawn<UMaterialExpressionAdd>(Dn);
						if (Bias) Bias->ConstB = 0.5f;
						ConnectSmart(Half, TEXT(""), Bias, TEXT("A"));
						OutPin = { Bias, TEXT(""), OutPin.NumChannels, Dn, false };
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
			CurrentDstMask.Empty();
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
				if (FString(Mask).Len() == 1)
				{
					if (ResolveReg(Reg, Mask, P) && P.IsValid()) return P;
					return FExprPin();
				}
				if (FExprPin* Whole = RegValues.Find(Reg))
					return Whole->NumChannels > FString(Mask).Len() ? ApplyMask(*Whole, Mask, true) : *Whole;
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
				// FDeferredDecalPS: o3=BaseColor, o0=(Emissive, Opacity), o2=(Metallic, Specular, Roughness), o1=Normal
				FExprPin BC = FindOut(TEXT("o3"), TEXT("xyz"));
				if (BC.IsValid()) ConnectToRootSmart(BC.Expr, BC.OutputPin, MP_BaseColor);
				FExprPin Em = FindOut(TEXT("o0"), TEXT("xyz"));
				if (Em.IsValid()) ConnectToRootSmart(Em.Expr, Em.OutputPin, MP_EmissiveColor);
				FExprPin O2X, O2Y, O2Z;
				if (ResolveReg(TEXT("o2"), TEXT("x"), O2X) && O2X.IsValid()) ConnectToRootSmart(O2X.Expr, O2X.OutputPin, MP_Metallic);
				if (ResolveReg(TEXT("o2"), TEXT("y"), O2Y) && O2Y.IsValid()) ConnectToRootSmart(O2Y.Expr, O2Y.OutputPin, MP_Specular);
				if (ResolveReg(TEXT("o2"), TEXT("z"), O2Z) && O2Z.IsValid()) ConnectToRootSmart(O2Z.Expr, O2Z.OutputPin, MP_Roughness);
				if (CapturedNormalPin.IsValid()) ConnectToRootSmart(CapturedNormalPin.Expr, CapturedNormalPin.OutputPin, MP_Normal);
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
				FExprPin* O3 = RegValues.Find(TEXT("o3.xyz"));
				if (!O3) O3 = RegValues.Find(TEXT("o3"));
				if (O3 && O3->IsValid())
					ConnectToRootSmart(O3->Expr, O3->OutputPin, MP_BaseColor);

				FExprPin* O0 = RegValues.Find(TEXT("o0.xyz"));
				if (!O0) O0 = RegValues.Find(TEXT("o0"));
				if (O0 && O0->IsValid())
					ConnectToRootSmart(O0->Expr, O0->OutputPin, MP_EmissiveColor);

				FExprPin O2X, O2Y, O2Z;
				if (ResolveReg(TEXT("o2"), TEXT("x"), O2X) && O2X.IsValid())
					ConnectToRootSmart(O2X.Expr, O2X.OutputPin, MP_Metallic);
				if (ResolveReg(TEXT("o2"), TEXT("y"), O2Y) && O2Y.IsValid())
					ConnectToRootSmart(O2Y.Expr, O2Y.OutputPin, MP_Specular);
				if (ResolveReg(TEXT("o2"), TEXT("z"), O2Z) && O2Z.IsValid())
					ConnectToRootSmart(O2Z.Expr, O2Z.OutputPin, MP_Roughness);
				else if (O2Z.bIsBoilerplate)
					ConnectToRootSmart(MakeConst(0.0f, 1).Expr, TEXT(""), MP_Roughness);
				if (CapturedNormalPin.IsValid())
					ConnectToRootSmart(CapturedNormalPin.Expr, CapturedNormalPin.OutputPin, MP_Normal);
			}
			else
			{
				FExprPin* O0 = RegValues.Find(TEXT("o0.xyz"));
				if (!O0) O0 = RegValues.Find(TEXT("o0"));
				if (O0 && O0->IsValid())
				{
					ConnectToRootSmart(O0->Expr, O0->OutputPin, (bIsAdditiveOrUnlit || Material->MaterialDomain == MD_PostProcess) ? MP_EmissiveColor : MP_BaseColor);
					if (bIsUnlit && Material->MaterialDomain != MD_PostProcess)
						ConnectToRootSmart(O0->Expr, O0->OutputPin, MP_BaseColor);
					if (Material->BlendMode == BLEND_Translucent && !bIsUnlit && Material->MaterialDomain == MD_Surface)
					{
						if (CapturedBaseColorPin.IsValid())
						{
							ConnectToRootSmart(CapturedBaseColorPin.Expr, CapturedBaseColorPin.OutputPin, MP_BaseColor);
							Material->TranslucencyLightingMode = TLM_SurfacePerPixelLighting;
							// Preserve inner emissive/energy output when O0 differs from BaseColor (e.g. M_Nex_Core_Shattered, M_Skyfire_energygrid_master)
							if (O0->Expr != CapturedBaseColorPin.Expr)
							{
								ConnectToRootSmart(O0->Expr, O0->OutputPin, MP_EmissiveColor);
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
			if (Material->BlendMode == BLEND_Additive && !CapturedOpacityPin.IsValid() && CapturedOpacityMaskPin.IsValid())
			{
				CapturedOpacityPin = CapturedOpacityMaskPin;
				CapturedOpacityMaskPin = FExprPin();
			}
			if (CapturedOpacityPin.IsValid() && Material->BlendMode != BLEND_Opaque && Material->BlendMode != BLEND_Masked)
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
				MaterialCbPrefix = FString::Printf(TEXT("cb%d"), MaxVsCb);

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
			FExprPin CapturedWpoPin;
			bool bUsedSplineThicken = false;
			bool bInWpoRegion = false;
			int32 VsTexCoordLoadIdx = 0;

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

				if ((RowOff >= 0 && RowOff <= 2) || (RowOff >= 6 && RowOff <= 8))
				{
					const bool bWorldToLocal = (RowOff >= 6);
					const int32 Axis = bWorldToLocal ? (RowOff - 6) : RowOff;
					float ByteOffVal = 0.0f;
					const int32 CompIdx = TryParseSingleLiteral(InInst.Args[2], ByteOffVal) ? FMath::Clamp(static_cast<int32>(ByteOffVal) / 4, 0, 3) : 0;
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
					UMaterialExpressionObjectPositionWS* ObjPos = Spawn<UMaterialExpressionObjectPositionWS>(8);
					SetReg(InInst.Args[0], MakeDemotedWS(ObjPos, 7));
				}
				else if (RowOff == 9)
				{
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
				else
				{
					// Offsets >= 19 (e.g. 32, 33, 35 = Fortnite CustomPrimitiveData pickaxe-hit bounce) -> mark as boilerplate
					FExprPin Bp; Bp.bIsBoilerplate = true;
					SetReg(InInst.Args[0], Bp);
				}
				return true;
			};

			for (const FString& RawLine : Lines)
			{
				FString Line = RawLine.TrimStartAndEnd();
				if (Line.IsEmpty() || Line.StartsWith(TEXT("//")) || Line.StartsWith(TEXT("dcl_")) ||
					Line.StartsWith(TEXT("vs_")) || Line.StartsWith(TEXT("[")) || Line.StartsWith(TEXT("ue ")) ||
					Line.StartsWith(TEXT("status=")) || Line.StartsWith(TEXT("target=")) || Line.StartsWith(TEXT("(")))
				{
					continue;
				}

				FDxbcInstruction Inst;
				if (!ParseInstruction(Line, Inst)) continue;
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
						break;
				}

				// Phase 1: Detect BasePassVS boilerplate establishing LocalToWorld basis, ObjectWorldPosition, and TranslatedWorldPosition
				if (!bInWpoRegion)
				{
					if (TrackVsPrimStructOffsets(Inst) || HandleVsStructuredLoad(Inst))
						continue;
					if (Inst.OpCode == TEXT("ld_indexable") && Inst.Args.Num() >= 3 && CurrentDstMask.Equals(TEXT("xyzw")))
					{
						// Vertex color buffer fetch in Phase 1 (e.g. LocalVF t4)
						if (!CachedVertexColor) CachedVertexColor = Spawn<UMaterialExpressionVertexColor>(8);
						FExprPin VcRgb = { CachedVertexColor, TEXT(""), 3, 8, false };
						FExprPin VcA = { CachedVertexColor, TEXT("A"), 1, 8, false };
						SetReg(Inst.Args[0], CombinePins(VcRgb, VcA));
						continue;
					}
					if (Inst.OpCode == TEXT("mad") && Inst.Args.Num() >= 4 && CurrentDstMask.Equals(TEXT("yzw")) && Inst.Args[0].StartsWith(TEXT("r0.")))
					{
						// Phase 1 tangent-to-world basis in r0.yzw: r6.yyzx is BinormalWS (N x T), otherwise VertexNormalWS
						if (!CachedVertexNormalWS) CachedVertexNormalWS = Spawn<UMaterialExpressionVertexNormalWS>(8);
						if (Inst.Args[2].Contains(TEXT(".yyzx")))
						{
							bUsedSplineThicken = true;
							UMaterialExpressionVertexTangentWS* VT = Spawn<UMaterialExpressionVertexTangentWS>(8);
							FExprPin NPin = { CachedVertexNormalWS, TEXT(""), 3, 8, false };
							FExprPin TPin = { VT, TEXT(""), 3, 8, false };
							FExprPin NYzx = ApplyMask(NPin, TEXT("yzx"), true);
							FExprPin TZxy = ApplyMask(TPin, TEXT("zxy"), true);
							FExprPin NZxy = ApplyMask(NPin, TEXT("zxy"), true);
							FExprPin TYzx = ApplyMask(TPin, TEXT("yzx"), true);
							UMaterialExpressionMultiply* M1 = Spawn<UMaterialExpressionMultiply>(7);
							ConnectSmart(NYzx.Expr, NYzx.OutputPin, M1, TEXT("A"));
							ConnectSmart(TZxy.Expr, TZxy.OutputPin, M1, TEXT("B"));
							UMaterialExpressionMultiply* M2 = Spawn<UMaterialExpressionMultiply>(7);
							ConnectSmart(NZxy.Expr, NZxy.OutputPin, M2, TEXT("A"));
							ConnectSmart(TYzx.Expr, TYzx.OutputPin, M2, TEXT("B"));
							UMaterialExpressionMultiply* NegM2 = Spawn<UMaterialExpressionMultiply>(6);
							if (NegM2) NegM2->ConstB = -1.0f;
							ConnectSmart(M2, TEXT(""), NegM2, TEXT("A"));
							UMaterialExpressionAdd* CrossNode = Spawn<UMaterialExpressionAdd>(5);
							ConnectSmart(M1, TEXT(""), CrossNode, TEXT("A"));
							ConnectSmart(NegM2, TEXT(""), CrossNode, TEXT("B"));
							SetReg(Inst.Args[0], { CrossNode, TEXT(""), 3, 5, false });
						}
						else
						{
							SetReg(Inst.Args[0], { CachedVertexNormalWS, TEXT(""), 3, 8, false });
						}
						continue;
					}
					if (Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3)
					{
						if (Inst.Args[2].Contains(ViewCbPrefix + TEXT("[70]")) && !Inst.Args[2].StartsWith(TEXT("-")))
						{
							FString DstBase, DstMask;
							SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
							PreViewAddDst = DstBase;

							// Bind ObjectWorldPosition register (Args[1]) on the exact lanes read by this add
							FString ObjBase, ObjSwiz;
							SplitRegSwizzle(Inst.Args[1], ObjBase, ObjSwiz);
							FString ObjEff = ComputeEffectiveSwizzle(ObjSwiz, false);
							UMaterialExpressionObjectPositionWS* ObjPos = Spawn<UMaterialExpressionObjectPositionWS>(8);
							FExprPin ObjPin = MakeDemotedWS(ObjPos, 7);
							if (ObjEff.Len() == 3)
								SetReg(ObjBase + TEXT(".") + ObjEff, ObjPin);
							else
								SetReg(ObjBase + TEXT(".xyz"), ObjPin);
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
					continue;
				}

				// Phase 2: Translate WPO math between TranslatedWorldPosition and clip-space projection
				if (TrackVsPrimStructOffsets(Inst) || HandleVsStructuredLoad(Inst))
					continue;

				if (Inst.OpCode == TEXT("ld_indexable") && Inst.Args.Num() >= 3)
				{
					if (PsVertexFactory.Contains(TEXT("NiagaraSprite")) || PsVertexFactory.Contains(TEXT("ParticleSprite")))
					{
						FExprPin Bp; Bp.bIsBoilerplate = true;
						SetReg(Inst.Args[0], Bp);
						continue;
					}
					UMaterialExpressionTextureCoordinate* UV = Spawn<UMaterialExpressionTextureCoordinate>(8);
					if (UV) UV->CoordinateIndex = FMath::Min(VsTexCoordLoadIdx++, 3);
					SetReg(Inst.Args[0], { UV, TEXT(""), 2, 8, false });
					continue;
				}

				// AbsoluteWorldPosition = TranslatedWorldPosition - PreViewTranslation (<ViewCb>[70])
				if (Inst.OpCode == TEXT("add") && Inst.Args.Num() >= 3 &&
					Inst.Args[2].Contains(TEXT("-") + ViewCbPrefix + TEXT("[70]")))
				{
					FString Base1, Sw1;
					SplitRegSwizzle(Inst.Args[1], Base1, Sw1);
					FString Eff1 = ComputeEffectiveSwizzle(Sw1, false);
					UMaterialExpressionWorldPosition* WP = Spawn<UMaterialExpressionWorldPosition>(8);
					FExprPin WpPin = MakeDemotedWS(WP, 7);
					if (!Eff1.IsEmpty() && !Eff1.Equals(TEXT("xyz"))) WpPin = ApplyMask(WpPin, Eff1, true);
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

				// Compare instructions saved for movc
				if (Inst.OpCode == TEXT("ge") && Inst.Args.Num() >= 3)
				{
					FExprPin A = ResolveOperand(Inst.Args[1]);
					FExprPin B = ResolveOperand(Inst.Args[2]);
					if (A.IsValid() && B.IsValid())
					{
						FCompareCond Cmp{ A, B, ECompareOp::Ge };
						CompareConds.Add(Inst.Args[0], Cmp);
					}
					continue;
				}
				if (Inst.OpCode == TEXT("lt") && Inst.Args.Num() >= 3)
				{
					FExprPin A = ResolveOperand(Inst.Args[1]);
					FExprPin B = ResolveOperand(Inst.Args[2]);
					if (A.IsValid() && B.IsValid())
					{
						FCompareCond Cmp{ A, B, ECompareOp::Lt };
						CompareConds.Add(Inst.Args[0], Cmp);
					}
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

					FCompareCond* CmpPtr = CompareConds.Find(Inst.Args[1]);
					if (!CmpPtr) CmpPtr = CompareConds.Find(CondEffKey);
					if (!CmpPtr) CmpPtr = CompareConds.Find(CondBase);
					FCompareCond CmpCopy;
					const bool bHasCmp = (CmpPtr != nullptr);
					if (bHasCmp) CmpCopy = *CmpPtr;

					FExprPin TrueVal = ResolveOperand(Inst.Args[2]);
					FExprPin FalseVal = ResolveOperand(Inst.Args[3]);
					if (bHasCmp && TrueVal.IsValid() && FalseVal.IsValid())
					{
						OutPin = EmitCompareIf(CmpCopy, TrueVal, FalseVal);
					}
					else if (TrueVal.IsValid())
					{
						OutPin = TrueVal;
					}
					else if (FalseVal.IsValid())
					{
						OutPin = FalseVal;
					}
				}
				else if (Inst.OpCode == TEXT("mov") && Inst.Args.Num() >= 2)
				{
					OutPin = ResolveOperand(Inst.Args[1]);
				}
				else if ((Inst.OpCode == TEXT("add") || Inst.OpCode == TEXT("mul") || Inst.OpCode == TEXT("div") ||
					Inst.OpCode == TEXT("min") || Inst.OpCode == TEXT("max") ||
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
						if (Inst.OpCode == TEXT("add")) Node = Spawn<UMaterialExpressionAdd>(D);
						else if (Inst.OpCode == TEXT("mul")) Node = Spawn<UMaterialExpressionMultiply>(D);
						else if (Inst.OpCode == TEXT("div")) Node = Spawn<UMaterialExpressionDivide>(D);
						else if (Inst.OpCode == TEXT("min")) Node = Spawn<UMaterialExpressionMin>(D);
						else if (Inst.OpCode == TEXT("max")) Node = Spawn<UMaterialExpressionMax>(D);
						else Node = Spawn<UMaterialExpressionDotProduct>(D);
						if (Node)
						{
							ConnectSmart(A.Expr, A.OutputPin, Node, TEXT("A"));
							ConnectSmart(B.Expr, B.OutputPin, Node, TEXT("B"));
							OutPin = { Node, TEXT(""), OutCh, D, false };
						}
					}
				}
				else if (Inst.OpCode == TEXT("mad") && Inst.Args.Num() >= 4)
				{
					// MD_DeferredDecal: `mad r0.xyz, r0.xyzx, l(0.5, 0.5, 0.5, 0), l(0.5, 0.5, 0.5, 0)` maps
					// decal projection space [-1..1] to Decal UV [0..1] where .yz is TexCoord0!
					if (Material && Material->MaterialDomain == MD_DeferredDecal && CurrentDstMask.Equals(TEXT("xyz")))
					{
						float LitB = 0.0f, LitC = 0.0f;
						if (TryParseSingleLiteral(Inst.Args[2], LitB) && TryParseSingleLiteral(Inst.Args[3], LitC) &&
						    FMath::IsNearlyEqual(LitB, 0.5f, 0.01f) && FMath::IsNearlyEqual(LitC, 0.5f, 0.01f))
						{
							FExprPin TC0 = GetOrSpawnTexCoord(0);
							FExprPin DecalPos = CombinePins(MakeConst(0.5f, 7), TC0);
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
				else if ((Inst.OpCode == TEXT("frc") || Inst.OpCode == TEXT("sqrt") || Inst.OpCode == TEXT("rsq") ||
					Inst.OpCode == TEXT("exp") || Inst.OpCode == TEXT("round_ni") || Inst.OpCode == TEXT("round_pi")) && Inst.Args.Num() >= 2)
				{
					FExprPin A = ResolveOperand(Inst.Args[1]);
					if (A.IsValid())
					{
						const int32 D = FMath::Max(0, A.Depth - 1);
						if (Inst.OpCode == TEXT("frc"))
						{
							UMaterialExpressionFrac* F = Spawn<UMaterialExpressionFrac>(D);
							ConnectSmart(A.Expr, A.OutputPin, F, TEXT(""));
							OutPin = { F, TEXT(""), A.NumChannels, D, false };
						}
						else if (Inst.OpCode == TEXT("sqrt"))
						{
							UMaterialExpressionSquareRoot* S = Spawn<UMaterialExpressionSquareRoot>(D);
							ConnectSmart(A.Expr, A.OutputPin, S, TEXT(""));
							OutPin = { S, TEXT(""), A.NumChannels, D, false };
						}
						else if (Inst.OpCode == TEXT("rsq"))
						{
							UMaterialExpressionSquareRoot* S = Spawn<UMaterialExpressionSquareRoot>(D);
							ConnectSmart(A.Expr, A.OutputPin, S, TEXT(""));
							UMaterialExpressionDivide* Div = Spawn<UMaterialExpressionDivide>(FMath::Max(0, D - 1));
							if (Div) Div->ConstA = 1.0f;
							ConnectSmart(S, TEXT(""), Div, TEXT("B"));
							OutPin = { Div, TEXT(""), A.NumChannels, FMath::Max(0, D - 1), false };
						}
						else if (Inst.OpCode == TEXT("exp"))
						{
							FExprPin Two = MakeConst(2.0f, D + 1);
							UMaterialExpressionPower* Pow = Spawn<UMaterialExpressionPower>(D);
							ConnectSmart(Two.Expr, Two.OutputPin, Pow, TEXT("Base"));
							ConnectSmart(A.Expr, A.OutputPin, Pow, TEXT("Exp"));
							OutPin = { Pow, TEXT(""), A.NumChannels, D, false };
						}
						else if (Inst.OpCode == TEXT("round_ni"))
						{
							UMaterialExpressionFloor* Fl = Spawn<UMaterialExpressionFloor>(D);
							ConnectSmart(A.Expr, A.OutputPin, Fl, TEXT(""));
							OutPin = { Fl, TEXT(""), A.NumChannels, D, false };
						}
						else
						{
							UMaterialExpressionCeil* Ce = Spawn<UMaterialExpressionCeil>(D);
							ConnectSmart(A.Expr, A.OutputPin, Ce, TEXT(""));
							OutPin = { Ce, TEXT(""), A.NumChannels, D, false };
						}
					}
				}
				else if (Inst.OpCode.StartsWith(TEXT("sample")) && Inst.Args.Num() >= 3)
				{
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
									ResolvedTex = *Found;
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
#if !defined(UEXPLORER_HEADLESS)
				if (bUsedSplineThicken && VertexShaderAsm.Contains(ViewCbPrefix + TEXT("[67]")))
				{
					if (UMaterialFunction* SplineThickenMF = LoadObject<UMaterialFunction>(nullptr, TEXT("/Engine/Functions/Engine_MaterialFunctions01/WorldPositionOffset/SplineThicken.SplineThicken")))
					{
						UMaterialExpressionMaterialFunctionCall* MFCall = Spawn<UMaterialExpressionMaterialFunctionCall>(2);
						if (MFCall && MFCall->SetMaterialFunction(SplineThickenMF))
						{
							MFCall->UpdateFromFunctionResource(true);
							for (const FFunctionExpressionInput& In : MFCall->FunctionInputs)
							{
								if (!In.ExpressionInput) continue;
								const FString InName = In.ExpressionInput->InputName.ToString();
								if (In.ExpressionInput->InputType == FunctionInput_Scalar && InName.Contains(TEXT("Width")))
								{
									FExprPin WidthPin;
									for (const auto& Pair : ParamCache)
									{
										if (Pair.Key.Contains(TEXT("SplineWidth"), ESearchCase::IgnoreCase) ||
											Pair.Key.Equals(TEXT("Width"), ESearchCase::IgnoreCase))
										{
											WidthPin = Pair.Value;
											break;
										}
									}
									if (!WidthPin.IsValid()) WidthPin = MakeConst(1.0f, 3);
									ConnectSmart(WidthPin.Expr, WidthPin.OutputPin, MFCall, InName);
								}
								else if (In.ExpressionInput->InputType == FunctionInput_Vector2 && InName.Contains(TEXT("UV")))
								{
									ConnectSmart(GetOrSpawnTexCoord(0).Expr, TEXT(""), MFCall, InName);
								}
							}
							FString OutName;
							for (const FFunctionExpressionOutput& Out : MFCall->FunctionOutputs)
							{
								if (Out.ExpressionOutput)
								{
									const FString Cand = Out.ExpressionOutput->OutputName.ToString();
									if (Cand.Contains(TEXT("World")) || OutName.IsEmpty())
										OutName = Cand;
								}
							}
							WpoOut = { MFCall, OutName, 3, 2, false };
						}
					}
				}
#endif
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

			ParseAndBuild(DistortionShaderAsm);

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
						if (UMaterialExpressionDesaturation* Desat = NewObject<UMaterialExpressionDesaturation>(Mat))
						{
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

		// Fixed-width sources
		if (Cast<UMaterialExpressionConstant>(E) || Cast<UMaterialExpressionScalarParameter>(E) ||
		    Cast<UMaterialExpressionTime>(E) || Cast<UMaterialExpressionPixelDepth>(E) ||
		    Cast<UMaterialExpressionDepthFade>(E) || Cast<UMaterialExpressionDotProduct>(E) ||
		    Cast<UMaterialExpressionFresnel>(E) || Cast<UMaterialExpressionDistance>(E) ||
		    Cast<UMaterialExpressionObjectRadius>(E) || Cast<UMaterialExpressionTwoSidedSign>(E))
			return 1;
		if (Cast<UMaterialExpressionConstant2Vector>(E) || Cast<UMaterialExpressionTextureCoordinate>(E) ||
		    Cast<UMaterialExpressionPanner>(E) || Cast<UMaterialExpressionScreenPosition>(E))
			return 2;
		if (Cast<UMaterialExpressionConstant3Vector>(E) || Cast<UMaterialExpressionWorldPosition>(E) ||
		    Cast<UMaterialExpressionObjectPositionWS>(E) || Cast<UMaterialExpressionActorPositionWS>(E) ||
		    Cast<UMaterialExpressionCameraPositionWS>(E) || Cast<UMaterialExpressionCameraVectorWS>(E) ||
		    Cast<UMaterialExpressionVertexNormalWS>(E) || Cast<UMaterialExpressionPixelNormalWS>(E) ||
		    Cast<UMaterialExpressionCrossProduct>(E) || Cast<UMaterialExpressionTransform>(E) ||
		    Cast<UMaterialExpressionDesaturation>(E))
			return 3;
		if (Cast<UMaterialExpressionConstant4Vector>(E) || Cast<UMaterialExpressionCollectionParameter>(E))
			return 4;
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
		if (const UMaterialExpressionNormalize* N = Cast<UMaterialExpressionNormalize>(E))
			return InferInputChannels(N->VectorInput, Depth + 1);
		if (const UMaterialExpressionPower* N = Cast<UMaterialExpressionPower>(E))
			return InferInputChannels(N->Base, Depth + 1);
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
				for (int32 SlotIdx = 0; SlotIdx < RootSlots.Num(); ++SlotIdx)
				{
					if (Mask & (1u << SlotIdx))
					{
						LayerNodes[SlotIdx].Add(E);
						break;
					}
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
		if (Cast<UMaterialExpressionTextureBase>(E)) ++TexSampleCount;
		if (Cast<UMaterialExpressionScalarParameter>(E) || Cast<UMaterialExpressionVectorParameter>(E) || Cast<UMaterialExpressionTextureSampleParameter2D>(E))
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

	// Extract UE compiled HLSL + compile & disassemble SM5 DXBC (Pixel + Vertex/WPO + Distortion)
	FString UeCompiledHlsl;
	FString UePsDxbcAsm, UeVsDxbcAsm, UeDistDxbcAsm;
	TArray<FString> CompileErrors;

	auto DisassembleDxbcBuffer = [](const uint8* Data, int32 Size) -> FString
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
			return Result;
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
				for (const TPair<FShaderId, TShaderRef<FShader>>& Pair : ShaderList)
				{
					const TShaderRef<FShader>& SRef = Pair.Value;
					if (!SRef.IsValid()) continue;
					const int32 ResIdx = SRef->GetResourceIndex();
					if (!ResCode->ShaderCodeResources.IsValidIndex(ResIdx)) continue;

					const FString TypeName = SRef.GetType() ? FString(SRef.GetType()->GetName()) : FString();
					const EShaderFrequency Freq = SRef->GetFrequency();

					// Prefer BasePass / Decal / Slate / PostProcess / LightFunction / Distortion shaders
					const bool bIsPreferredPS = (Freq == SF_Pixel) && (
						TypeName.Contains(TEXT("BasePassPS")) || TypeName.Contains(TEXT("DeferredDecalPS")) ||
						TypeName.Contains(TEXT("SlateMaterialShaderPS")) || TypeName.Contains(TEXT("PostProcessMaterialPS")) ||
						TypeName.Contains(TEXT("LightFunctionPS")));
					const bool bIsPreferredVS = (Freq == SF_Vertex) && (
						TypeName.Contains(TEXT("BasePassVS")) || TypeName.Contains(TEXT("DeferredDecalVS")) ||
						TypeName.Contains(TEXT("SlateMaterialShaderVS")) || TypeName.Contains(TEXT("PostProcessMaterialVS")));
					const bool bIsDistPS = (Freq == SF_Pixel) && TypeName.Contains(TEXT("Distortion"));

					if (!bIsPreferredPS && !bIsPreferredVS && !bIsDistPS) continue;
					if (bIsPreferredPS && !UePsDxbcAsm.IsEmpty()) continue;
					if (bIsPreferredVS && !UeVsDxbcAsm.IsEmpty()) continue;
					if (bIsDistPS && !UeDistDxbcAsm.IsEmpty()) continue;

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

					// Strip engine-only boilerplate (comments, dcl_, Velocity/Fog/Lumen if_nz blocks, structured buffer plumbing)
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

					const FString CleanDisasm = StripEngineBoilerplate(Disasm);
					if (bIsDistPS) UeDistDxbcAsm = FString::Printf(TEXT("// UE ShaderType: %s (boilerplate-stripped)\n%s"), *TypeName, *CleanDisasm);
					else if (bIsPreferredPS) UePsDxbcAsm = FString::Printf(TEXT("// UE ShaderType: %s (boilerplate-stripped)\n%s"), *TypeName, *CleanDisasm);
					else if (bIsPreferredVS) UeVsDxbcAsm = FString::Printf(TEXT("// UE ShaderType: %s (boilerplate-stripped)\n%s"), *TypeName, *CleanDisasm);
				}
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

	FString PakPkgPath, BlendModeStr, ShadingModelStr, DomainStr, PsShaderType;
	FString PakPsAsm, PakVsAsm, PakDistAsm;
	if (MatObj.IsValid())
	{
		MatObj->TryGetStringField(TEXT("PackagePath"), PakPkgPath);
		MatObj->TryGetStringField(TEXT("BlendMode"), BlendModeStr);
		MatObj->TryGetStringField(TEXT("ShadingModel"), ShadingModelStr);
		MatObj->TryGetStringField(TEXT("MaterialDomain"), DomainStr);
		MatObj->TryGetStringField(TEXT("PsShaderType"), PsShaderType);
		MatObj->TryGetStringField(TEXT("PixelShaderAsm"), PakPsAsm);
		MatObj->TryGetStringField(TEXT("VertexShaderAsm"), PakVsAsm);
		MatObj->TryGetStringField(TEXT("DistortionShaderAsm"), PakDistAsm);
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

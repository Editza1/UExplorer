// Level Sequence + Widget Blueprint import for UExplorer exports (sequence.json / widget.json).
// Both files are generic property dumps of the cooked objects (UExplorer/Export/PropertyJson.cs):
//   structs -> objects, arrays -> arrays, object refs -> { "$ref": "/Pkg/Path.Object", "$class": "...", "$props": {...} },
//   FText -> { "$text": "..." }, enums -> "Enum::Value" or "Value". Movie scene channels are objects with Times + Values.

#include "UExplorerAssetImporter.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Components/ActorComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "Fonts/CompositeFont.h"
#include "Curves/CurveBase.h"
#include "Curves/CurveLinearColorAtlas.h"
#include "FileHelpers.h"
#include "Materials/MaterialInterface.h"
#include "Misc/EngineVersionComparison.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/UObjectIterator.h"

#include "LevelSequence.h"
#include "MovieScene.h"
#include "MovieSceneTrack.h"
#include "MovieSceneSection.h"
#include "MovieSceneSpawnable.h"
#include "MovieScenePossessable.h"
#include "MovieSceneObjectBindingID.h"
#include "Channels/MovieSceneChannelProxy.h"
#include "Channels/MovieSceneDoubleChannel.h"
#include "Channels/MovieSceneFloatChannel.h"
#include "Channels/MovieSceneBoolChannel.h"
#include "Channels/MovieSceneByteChannel.h"
#include "Channels/MovieSceneIntegerChannel.h"
#include "Tracks/MovieScenePropertyTrack.h"
#include "Tracks/MovieSceneByteTrack.h"
#include "Tracks/MovieSceneCameraCutTrack.h"
#include "Sections/MovieSceneCameraCutSection.h"
#include "Sections/MovieSceneParameterSection.h"
#include "Animation/MovieSceneWidgetMaterialTrack.h"

#include "WidgetBlueprint.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Components/Widget.h"
#include "Components/PanelWidget.h"
#include "Components/PanelSlot.h"
#include "Components/Overlay.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/RichTextBlock.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/WidgetSwitcher.h"
#include "Components/SafeZone.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/HorizontalBox.h"
#include "Components/Visual.h"
#include "Animation/WidgetAnimation.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "UObject/StrongObjectPtr.h"

DEFINE_LOG_CATEGORY_STATIC(LogUExplorerSeqWidget, Log, All);

namespace UExplorerSeqWidget
{
	using FJsonObjPtr = TSharedPtr<FJsonObject>;

	// ------------------------------------------------------------------ reference resolution

	struct FRefContext
	{
		TMap<FString, FString> Meshes;          // pak path -> mesh json
		TMap<FString, FString> Materials;       // pak path -> material json
		TMap<FString, FString> Textures;        // pak path -> png
		TMap<FString, FString> TextureJsons;    // pak path -> texture.json
		TMap<FString, FString> TexturePackages; // pak path -> texture package path
		TMap<FString, FString> Curves;          // pak path -> curve.json / curve_atlas.json
		TMap<FString, FString> Fonts;           // pak path -> font.json
		TMap<FString, FString> FontFaces;       // pak path -> font_face.json
		TMap<FString, FString> SubSequences;    // pak path -> sequence json
		TMap<FString, FString> Widgets;         // pak path -> widget json
		TMap<FString, FString> Resolved;        // pak path -> UE object path (cache)
	};

	static void ReadStringMap(const FJsonObjPtr& Root, const TCHAR* Field, TMap<FString, FString>& Out)
	{
		const TSharedPtr<FJsonObject>* Obj = nullptr;
		if (Root->TryGetObjectField(Field, Obj) && Obj)
			for (const auto& Pair : (*Obj)->Values)
				Out.Add(FString(Pair.Key), Pair.Value->AsString());
	}

	static FString ObjectNameOf(const FString& Path)
	{
		FString Left, Right;
		if (Path.Split(TEXT("."), &Left, &Right, ESearchCase::CaseSensitive, ESearchDir::FromEnd)) return Right;
		FString Name = FPaths::GetBaseFilename(Path);
		return Name;
	}

	static FString PackageOf(const FString& Path)
	{
		FString Left, Right;
		if (Path.Split(TEXT("."), &Left, &Right, ESearchCase::CaseSensitive, ESearchDir::FromEnd)) return Left;
		return Path;
	}

	// Forward
	FString ResolveRef(const FString& PakPath, const FString& Class, FRefContext& Ctx);

	// ------------------------------------------------------------------ JSON -> ImportText

	static bool IsIdentifier(const FString& S)
	{
		if (S.IsEmpty()) return false;
		for (TCHAR C : S)
			if (!FChar::IsAlnum(C) && C != TEXT('_')) return false;
		return true;
	}

	static FString Quote(const FString& S)
	{
		return TEXT("\"") + S.ReplaceCharWithEscapedChar() + TEXT("\"");
	}

	static FString ToImportText(const TSharedPtr<FJsonValue>& V, FRefContext& Ctx, bool& bOutValid)
	{
		bOutValid = true;
		if (!V.IsValid() || V->IsNull()) { bOutValid = false; return FString(); }
		switch (V->Type)
		{
		case EJson::Boolean: return V->AsBool() ? TEXT("True") : TEXT("False");
		case EJson::Number:
		{
			const double D = V->AsNumber();
			if (FMath::IsNearlyEqual(D, FMath::RoundToDouble(D)) && FMath::Abs(D) < 2147483647.0)
				return FString::Printf(TEXT("%lld"), static_cast<long long>(FMath::RoundToDouble(D)));
			return FString::SanitizeFloat(D);
		}
		case EJson::String:
		{
			FString S = V->AsString();
			int32 Idx = INDEX_NONE;
			if (S.FindLastChar(TEXT(':'), Idx) && S.Contains(TEXT("::"))) S = S.Mid(Idx + 1); // Enum::Value -> Value
			return IsIdentifier(S) ? S : Quote(S);
		}
		case EJson::Array:
		{
			TArray<FString> Parts;
			for (const TSharedPtr<FJsonValue>& E : V->AsArray())
			{
				bool bOk = false;
				const FString T = ToImportText(E, Ctx, bOk);
				if (bOk) Parts.Add(T);
			}
			return TEXT("(") + FString::Join(Parts, TEXT(",")) + TEXT(")");
		}
		case EJson::Object:
		{
			const FJsonObjPtr O = V->AsObject();
			FString Text;
			if (O->TryGetStringField(TEXT("$text"), Text))
				return FString::Printf(TEXT("INVTEXT(%s)"), *Quote(Text));
			FString Ref;
			if (O->TryGetStringField(TEXT("$ref"), Ref))
			{
				FString Class;
				O->TryGetStringField(TEXT("$class"), Class);
				const FString Path = ResolveRef(Ref, Class, Ctx);
				if (Path.IsEmpty()) { bOutValid = false; return FString(); }
				return Quote(Path);
			}
			TArray<FString> Parts;
			for (const auto& Pair : O->Values)
			{
				const FString Key(Pair.Key);
				if (Key.StartsWith(TEXT("$")) || Key.Contains(TEXT("["))) continue;
				bool bOk = false;
				const FString T = ToImportText(Pair.Value, Ctx, bOk);
				if (bOk) Parts.Add(Key + TEXT("=") + T);
			}
			return TEXT("(") + FString::Join(Parts, TEXT(",")) + TEXT(")");
		}
		default:
			bOutValid = false;
			return FString();
		}
	}

	static bool IsChannelObject(const TSharedPtr<FJsonValue>& V)
	{
		if (!V.IsValid() || V->Type != EJson::Object) return false;
		const FJsonObjPtr O = V->AsObject();
		return O->HasField(TEXT("Times")) && O->HasField(TEXT("Values"));
	}

	/** Sets every property of Obj that exists in Props (by name) through ImportText. Object properties are only written when the
	 *  reference resolves to an existing asset and the property is not an instanced subobject. */
	/** Properties that point at widgets, slots, widget trees or animations (directly or inside arrays / maps / sets).
	 *  Cooked values for these are paths into the cooked package; writing them corrupts UMG's internal links. */
	static bool IsUnsafeWidgetProperty(const FProperty* Prop)
	{
		if (!Prop) return true;
		if (Prop->HasAnyPropertyFlags(CPF_Transient | CPF_DuplicateTransient | CPF_EditorOnly)) return true;
		if (const FObjectPropertyBase* OP = CastField<FObjectPropertyBase>(Prop))
		{
			const UClass* C = OP->PropertyClass;
			return !C || C->IsChildOf(UVisual::StaticClass()) || C->IsChildOf(UWidgetTree::StaticClass()) ||
				C->IsChildOf(UWidgetAnimation::StaticClass()) || C->GetName().Contains(TEXT("Slot")) ||
				OP->HasAnyPropertyFlags(CPF_InstancedReference | CPF_ContainsInstancedReference);
		}
		if (const FArrayProperty* AP = CastField<FArrayProperty>(Prop)) return IsUnsafeWidgetProperty(AP->Inner);
		if (const FSetProperty* SP = CastField<FSetProperty>(Prop)) return IsUnsafeWidgetProperty(SP->ElementProp);
		if (const FMapProperty* MP = CastField<FMapProperty>(Prop)) return IsUnsafeWidgetProperty(MP->KeyProp) || IsUnsafeWidgetProperty(MP->ValueProp);
		if (CastField<FDelegateProperty>(Prop) || CastField<FMulticastDelegateProperty>(Prop) || CastField<FInterfaceProperty>(Prop)) return true;
		return false;
	}

	static int32 ApplyProperties(UObject* Obj, const FJsonObjPtr& Props, FRefContext& Ctx, const TSet<FString>& Skip, const TSet<FString>* OnlyThese = nullptr)
	{
		if (!Obj || !Props.IsValid()) return 0;
		int32 Count = 0;
		for (const auto& Pair : Props->Values)
		{
			const FString Key(Pair.Key);
			if (Skip.Contains(Key) || Key.Contains(TEXT("[")) || Key.StartsWith(TEXT("$"))) continue;
			if (OnlyThese && !OnlyThese->Contains(Key)) continue;
			if (IsChannelObject(Pair.Value)) continue;
			FProperty* Prop = Obj->GetClass()->FindPropertyByName(FName(*Key));
			if (!Prop) continue;
			if (FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Prop))
			{
				if (ObjProp->HasAnyPropertyFlags(CPF_InstancedReference | CPF_ContainsInstancedReference)) continue;
			}
			if ((Obj->IsA<UVisual>() || Obj->IsA<UUserWidget>()) && IsUnsafeWidgetProperty(Prop)) continue;
			bool bOk = false;
			const FString Text = ToImportText(Pair.Value, Ctx, bOk);
			if (!bOk || Text.IsEmpty()) continue;
			if (Prop->ImportText_Direct(*Text, Prop->ContainerPtrToValuePtr<void>(Obj), Obj, PPF_None))
				++Count;
			else
				UE_LOG(LogUExplorerSeqWidget, Verbose, TEXT("ImportText failed for %s.%s = %s"), *Obj->GetName(), *Key, *Text);
		}
		return Count;
	}

	static FString SanitizeObjectName(const FString& In)
	{
		FString Out;
		for (const TCHAR C : In)
			Out.AppendChar(FChar::IsAlnum(C) || C == TEXT('_') ? C : TEXT('_'));
		return Out;
	}

	static UClass* FindClassByName(const FString& ClassName)
	{
		if (ClassName.IsEmpty()) return nullptr;
		if (UClass* C = FindFirstObject<UClass>(*ClassName, EFindFirstObjectOptions::None)) return C;
		return nullptr;
	}

	// ------------------------------------------------------------------ channels

	static ERichCurveInterpMode ParseInterp(const FString& S)
	{
		if (S.Contains(TEXT("Linear"))) return RCIM_Linear;
		if (S.Contains(TEXT("Constant"))) return RCIM_Constant;
		if (S.Contains(TEXT("None"))) return RCIM_None;
		return RCIM_Cubic;
	}
	static ERichCurveTangentMode ParseTangentMode(const FString& S)
	{
		if (S.Contains(TEXT("SmartAuto"))) return RCTM_SmartAuto;
		if (S.Contains(TEXT("User"))) return RCTM_User;
		if (S.Contains(TEXT("Break"))) return RCTM_Break;
		if (S.Contains(TEXT("None"))) return RCTM_None;
		return RCTM_Auto;
	}
	static ERichCurveTangentWeightMode ParseWeightMode(const FString& S)
	{
		if (S.Contains(TEXT("Both"))) return RCTWM_WeightedBoth;
		if (S.Contains(TEXT("Arrive"))) return RCTWM_WeightedArrive;
		if (S.Contains(TEXT("Leave"))) return RCTWM_WeightedLeave;
		return RCTWM_WeightedNone;
	}
	static ERichCurveExtrapolation ParseExtrap(const FString& S)
	{
		if (S.Contains(TEXT("CycleWithOffset"))) return RCCE_CycleWithOffset;
		if (S.Contains(TEXT("Cycle"))) return RCCE_Cycle;
		if (S.Contains(TEXT("Oscillate"))) return RCCE_Oscillate;
		if (S.Contains(TEXT("Linear"))) return RCCE_Linear;
		if (S.Contains(TEXT("None"))) return RCCE_None;
		return RCCE_Constant;
	}

	struct FExportedKey
	{
		int32 Frame = 0;
		double Value = 0.0;
		bool bBool = false;
		ERichCurveInterpMode Interp = RCIM_Cubic;
		ERichCurveTangentMode TangentMode = RCTM_Auto;
		float Arrive = 0, Leave = 0, ArriveW = 0, LeaveW = 0;
		ERichCurveTangentWeightMode WeightMode = RCTWM_WeightedNone;
	};
	struct FExportedChannel
	{
		enum EKind { Numeric, Bool, Integer } Kind = Numeric;
		TArray<FExportedKey> Keys;
		bool bHasDefault = false;
		double Default = 0.0;
		ERichCurveExtrapolation Pre = RCCE_Constant, Post = RCCE_Constant;
	};

	static int32 FrameOf(const TSharedPtr<FJsonValue>& V)
	{
		if (!V.IsValid()) return 0;
		if (V->Type == EJson::Number) return static_cast<int32>(V->AsNumber());
		if (V->Type == EJson::Object)
		{
			double D = 0; if (V->AsObject()->TryGetNumberField(TEXT("Value"), D)) return static_cast<int32>(D);
		}
		return 0;
	}

	static bool ParseChannel(const FJsonObjPtr& O, FExportedChannel& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Times = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!O->TryGetArrayField(TEXT("Times"), Times) || !O->TryGetArrayField(TEXT("Values"), Values) || !Times || !Values) return false;
		bool bKindSet = false;
		for (int32 i = 0; i < Times->Num() && i < Values->Num(); ++i)
		{
			FExportedKey K;
			K.Frame = FrameOf((*Times)[i]);
			const TSharedPtr<FJsonValue>& V = (*Values)[i];
			if (V->Type == EJson::Boolean) { K.bBool = V->AsBool(); K.Value = K.bBool ? 1 : 0; if (!bKindSet) { Out.Kind = FExportedChannel::Bool; bKindSet = true; } }
			else if (V->Type == EJson::Number) { K.Value = V->AsNumber(); if (!bKindSet) { Out.Kind = FExportedChannel::Integer; bKindSet = true; } }
			else if (V->Type == EJson::Object)
			{
				const FJsonObjPtr VO = V->AsObject();
				VO->TryGetNumberField(TEXT("Value"), K.Value);
				FString S;
				if (VO->TryGetStringField(TEXT("InterpMode"), S)) K.Interp = ParseInterp(S);
				if (VO->TryGetStringField(TEXT("TangentMode"), S)) K.TangentMode = ParseTangentMode(S);
				const TSharedPtr<FJsonObject>* Tan = nullptr;
				if (VO->TryGetObjectField(TEXT("Tangent"), Tan) && Tan)
				{
					double D = 0;
					if ((*Tan)->TryGetNumberField(TEXT("ArriveTangent"), D)) K.Arrive = static_cast<float>(D);
					if ((*Tan)->TryGetNumberField(TEXT("LeaveTangent"), D)) K.Leave = static_cast<float>(D);
					if ((*Tan)->TryGetNumberField(TEXT("ArriveTangentWeight"), D)) K.ArriveW = static_cast<float>(D);
					if ((*Tan)->TryGetNumberField(TEXT("LeaveTangentWeight"), D)) K.LeaveW = static_cast<float>(D);
					if ((*Tan)->TryGetStringField(TEXT("TangentWeightMode"), S)) K.WeightMode = ParseWeightMode(S);
				}
				if (!bKindSet) { Out.Kind = FExportedChannel::Numeric; bKindSet = true; }
			}
			Out.Keys.Add(K);
		}
		O->TryGetBoolField(TEXT("bHasDefaultValue"), Out.bHasDefault);
		const TSharedPtr<FJsonValue> Def = O->TryGetField(TEXT("DefaultValue"));
		if (Def.IsValid())
		{
			if (Def->Type == EJson::Boolean) { Out.Default = Def->AsBool() ? 1 : 0; if (!bKindSet) { Out.Kind = FExportedChannel::Bool; bKindSet = true; } }
			else if (Def->Type == EJson::Number) Out.Default = Def->AsNumber();
		}
		FString S;
		if (O->TryGetStringField(TEXT("PreInfinityExtrap"), S)) Out.Pre = ParseExtrap(S);
		if (O->TryGetStringField(TEXT("PostInfinityExtrap"), S)) Out.Post = ParseExtrap(S);
		if (!bKindSet && Def.IsValid() && Def->Type == EJson::Number) Out.Kind = FExportedChannel::Numeric;
		return true;
	}

	static void CollectChannels(const TSharedPtr<FJsonValue>& V, TArray<FExportedChannel>& Out)
	{
		if (!V.IsValid()) return;
		if (V->Type == EJson::Object)
		{
			const FJsonObjPtr O = V->AsObject();
			if (O->HasField(TEXT("$ref"))) return; // other objects
			if (IsChannelObject(V))
			{
				FExportedChannel Ch;
				if (ParseChannel(O, Ch)) Out.Add(MoveTemp(Ch));
				return;
			}
			for (const auto& Pair : O->Values) CollectChannels(Pair.Value, Out);
		}
		else if (V->Type == EJson::Array)
		{
			for (const TSharedPtr<FJsonValue>& E : V->AsArray()) CollectChannels(E, Out);
		}
	}

	template<typename ChannelType, typename ValueType>
	static void FillCurveChannel(ChannelType* Ch, const FExportedChannel& Src)
	{
		if (!Ch) return;
		auto Data = Ch->GetData();
		for (const FExportedKey& K : Src.Keys)
		{
			ValueType V(static_cast<decltype(ValueType::Value)>(K.Value));
			V.InterpMode = K.Interp;
			V.TangentMode = K.TangentMode;
			V.Tangent.ArriveTangent = K.Arrive;
			V.Tangent.LeaveTangent = K.Leave;
			V.Tangent.ArriveTangentWeight = K.ArriveW;
			V.Tangent.LeaveTangentWeight = K.LeaveW;
			V.Tangent.TangentWeightMode = K.WeightMode;
			Data.AddKey(FFrameNumber(K.Frame), V);
		}
		if (Src.bHasDefault) Ch->SetDefault(static_cast<decltype(ValueType::Value)>(Src.Default));
		Ch->PreInfinityExtrap = Src.Pre;
		Ch->PostInfinityExtrap = Src.Post;
		Ch->AutoSetTangents();
	}

	static void FillParameterSection(UMovieSceneParameterSection* Param, const FJsonObjPtr& SP)
	{
		if (!Param || !SP.IsValid()) return;

		auto GetSubChannel = [](const FJsonObjPtr& Obj, const TCHAR* Field, FExportedChannel& Out) -> bool
		{
			const TSharedPtr<FJsonObject>* C = nullptr;
			return Obj->TryGetObjectField(Field, C) && C && (*C).IsValid() && ParseChannel(*C, Out);
		};
		auto ClearAndFillFloat = [](FMovieSceneFloatChannel& Dst, const FExportedChannel& Src)
		{
			auto Data = Dst.GetData();
			while (Data.GetTimes().Num() > 0) Data.RemoveKey(0);
			FillCurveChannel<FMovieSceneFloatChannel, FMovieSceneFloatValue>(&Dst, Src);
		};

		const TArray<TSharedPtr<FJsonValue>>* Scalars = nullptr;
		if (SP->TryGetArrayField(TEXT("ScalarParameterNamesAndCurves"), Scalars) && Scalars)
		{
			for (const TSharedPtr<FJsonValue>& E : *Scalars)
			{
				const FJsonObjPtr EO = E->AsObject();
				if (!EO.IsValid()) continue;
				const FName PName(*EO->GetStringField(TEXT("ParameterName")));
				FExportedChannel Ch;
				if (!GetSubChannel(EO, TEXT("ParameterCurve"), Ch)) continue;
				Param->AddScalarParameterKey(PName, FFrameNumber(0), 0.f);
				for (FScalarParameterNameAndCurve& Entry : Param->GetScalarParameterNamesAndCurves())
				{
					if (Entry.ParameterName == PName)
					{
						ClearAndFillFloat(Entry.ParameterCurve, Ch);
						break;
					}
				}
			}
		}

		const TArray<TSharedPtr<FJsonValue>>* Bools = nullptr;
		if (SP->TryGetArrayField(TEXT("BoolParameterNamesAndCurves"), Bools) && Bools)
		{
			for (const TSharedPtr<FJsonValue>& E : *Bools)
			{
				const FJsonObjPtr EO = E->AsObject();
				if (!EO.IsValid()) continue;
				const FName PName(*EO->GetStringField(TEXT("ParameterName")));
				FExportedChannel Ch;
				if (!GetSubChannel(EO, TEXT("ParameterCurve"), Ch)) continue;
				for (const FExportedKey& K : Ch.Keys)
					Param->AddBoolParameterKey(PName, FFrameNumber(K.Frame), K.Value != 0.0);
			}
		}

		const TArray<TSharedPtr<FJsonValue>>* Vec2s = nullptr;
		if (SP->TryGetArrayField(TEXT("Vector2DParameterNamesAndCurves"), Vec2s) && Vec2s)
		{
			for (const TSharedPtr<FJsonValue>& E : *Vec2s)
			{
				const FJsonObjPtr EO = E->AsObject();
				if (!EO.IsValid()) continue;
				const FName PName(*EO->GetStringField(TEXT("ParameterName")));
				FExportedChannel X, Y;
				const bool bX = GetSubChannel(EO, TEXT("XCurve"), X);
				const bool bY = GetSubChannel(EO, TEXT("YCurve"), Y);
				if (!bX && !bY) continue;
				Param->AddVector2DParameterKey(PName, FFrameNumber(0), FVector2D::ZeroVector);
				for (FVector2DParameterNameAndCurves& Entry : Param->GetVector2DParameterNamesAndCurves())
				{
					if (Entry.ParameterName == PName)
					{
						if (bX) ClearAndFillFloat(Entry.XCurve, X);
						if (bY) ClearAndFillFloat(Entry.YCurve, Y);
						break;
					}
				}
			}
		}

		const TArray<TSharedPtr<FJsonValue>>* Vecs = nullptr;
		if (SP->TryGetArrayField(TEXT("VectorParameterNamesAndCurves"), Vecs) && Vecs)
		{
			for (const TSharedPtr<FJsonValue>& E : *Vecs)
			{
				const FJsonObjPtr EO = E->AsObject();
				if (!EO.IsValid()) continue;
				const FName PName(*EO->GetStringField(TEXT("ParameterName")));
				FExportedChannel X, Y, Z;
				const bool bX = GetSubChannel(EO, TEXT("XCurve"), X);
				const bool bY = GetSubChannel(EO, TEXT("YCurve"), Y);
				const bool bZ = GetSubChannel(EO, TEXT("ZCurve"), Z);
				if (!bX && !bY && !bZ) continue;
				Param->AddVectorParameterKey(PName, FFrameNumber(0), FVector::ZeroVector);
				for (FVectorParameterNameAndCurves& Entry : Param->GetVectorParameterNamesAndCurves())
				{
					if (Entry.ParameterName == PName)
					{
						if (bX) ClearAndFillFloat(Entry.XCurve, X);
						if (bY) ClearAndFillFloat(Entry.YCurve, Y);
						if (bZ) ClearAndFillFloat(Entry.ZCurve, Z);
						break;
					}
				}
			}
		}

		const TArray<TSharedPtr<FJsonValue>>* Colors = nullptr;
		if (SP->TryGetArrayField(TEXT("ColorParameterNamesAndCurves"), Colors) && Colors)
		{
			for (const TSharedPtr<FJsonValue>& E : *Colors)
			{
				const FJsonObjPtr EO = E->AsObject();
				if (!EO.IsValid()) continue;
				const FName PName(*EO->GetStringField(TEXT("ParameterName")));
				FExportedChannel R, G, B, A;
				const bool bR = GetSubChannel(EO, TEXT("RedCurve"), R);
				const bool bG = GetSubChannel(EO, TEXT("GreenCurve"), G);
				const bool bB = GetSubChannel(EO, TEXT("BlueCurve"), B);
				const bool bA = GetSubChannel(EO, TEXT("AlphaCurve"), A);
				if (!bR && !bG && !bB && !bA) continue;
				Param->AddColorParameterKey(PName, FFrameNumber(0), FLinearColor::White);
				for (FColorParameterNameAndCurves& Entry : Param->GetColorParameterNamesAndCurves())
				{
					if (Entry.ParameterName == PName)
					{
						if (bR) ClearAndFillFloat(Entry.RedCurve, R);
						if (bG) ClearAndFillFloat(Entry.GreenCurve, G);
						if (bB) ClearAndFillFloat(Entry.BlueCurve, B);
						if (bA) ClearAndFillFloat(Entry.AlphaCurve, A);
						break;
					}
				}
			}
		}
	}

	static void FillSectionChannels(UMovieSceneSection* Section, const TArray<FExportedChannel>& Channels)
	{
		FMovieSceneChannelProxy& Proxy = Section->GetChannelProxy();
		TArrayView<FMovieSceneDoubleChannel*> Doubles = Proxy.GetChannels<FMovieSceneDoubleChannel>();
		TArrayView<FMovieSceneFloatChannel*> Floats = Proxy.GetChannels<FMovieSceneFloatChannel>();
		TArrayView<FMovieSceneBoolChannel*> Bools = Proxy.GetChannels<FMovieSceneBoolChannel>();
		TArrayView<FMovieSceneByteChannel*> Bytes = Proxy.GetChannels<FMovieSceneByteChannel>();
		TArrayView<FMovieSceneIntegerChannel*> Ints = Proxy.GetChannels<FMovieSceneIntegerChannel>();
		int32 Di = 0, Fi = 0, Bi = 0, Yi = 0, Ii = 0;
		for (const FExportedChannel& C : Channels)
		{
			if (C.Kind == FExportedChannel::Numeric)
			{
				if (Di < Doubles.Num()) FillCurveChannel<FMovieSceneDoubleChannel, FMovieSceneDoubleValue>(Doubles[Di++], C);
				else if (Fi < Floats.Num()) FillCurveChannel<FMovieSceneFloatChannel, FMovieSceneFloatValue>(Floats[Fi++], C);
			}
			else if (C.Kind == FExportedChannel::Bool && Bi < Bools.Num())
			{
				FMovieSceneBoolChannel* Ch = Bools[Bi++];
				auto Data = Ch->GetData();
				for (const FExportedKey& K : C.Keys) Data.AddKey(FFrameNumber(K.Frame), K.Value != 0.0);
				if (C.bHasDefault) Ch->SetDefault(C.Default != 0.0);
			}
			else if (C.Kind == FExportedChannel::Integer)
			{
				if (Yi < Bytes.Num())
				{
					FMovieSceneByteChannel* Ch = Bytes[Yi++];
					auto Data = Ch->GetData();
					for (const FExportedKey& K : C.Keys) Data.AddKey(FFrameNumber(K.Frame), static_cast<uint8>(K.Value));
					if (C.bHasDefault) Ch->SetDefault(static_cast<uint8>(C.Default));
				}
				else if (Ii < Ints.Num())
				{
					FMovieSceneIntegerChannel* Ch = Ints[Ii++];
					auto Data = Ch->GetData();
					for (const FExportedKey& K : C.Keys) Data.AddKey(FFrameNumber(K.Frame), static_cast<int32>(K.Value));
					if (C.bHasDefault) Ch->SetDefault(static_cast<int32>(C.Default));
				}
			}
		}
	}

	static TRangeBound<FFrameNumber> ParseBound(const TSharedPtr<FJsonObject>* B)
	{
		if (!B || !B->IsValid()) return TRangeBound<FFrameNumber>::Open();
		FString Type;
		(*B)->TryGetStringField(TEXT("Type"), Type);
		const int32 Frame = FrameOf((*B)->TryGetField(TEXT("Value")));
		if (Type.Contains(TEXT("Open"))) return TRangeBound<FFrameNumber>::Open();
		if (Type.Contains(TEXT("Exclusive"))) return TRangeBound<FFrameNumber>::Exclusive(FFrameNumber(Frame));
		return TRangeBound<FFrameNumber>::Inclusive(FFrameNumber(Frame));
	}

	static bool ParseFrameRange(const FJsonObjPtr& Props, const TCHAR* Field, TRange<FFrameNumber>& Out)
	{
		const TSharedPtr<FJsonObject>* R = nullptr;
		if (!Props->TryGetObjectField(Field, R) || !R) return false;
		const TSharedPtr<FJsonObject>* Val = nullptr;
		const FJsonObjPtr Range = ((*R)->TryGetObjectField(TEXT("Value"), Val) && Val) ? *Val : *R;
		const TSharedPtr<FJsonObject>* Lo = nullptr;
		const TSharedPtr<FJsonObject>* Hi = nullptr;
		Range->TryGetObjectField(TEXT("LowerBound"), Lo);
		Range->TryGetObjectField(TEXT("UpperBound"), Hi);
		Out = TRange<FFrameNumber>(ParseBound(Lo), ParseBound(Hi));
		return true;
	}

	static FFrameRate ParseRate(const FJsonObjPtr& Props, const TCHAR* Field, const FFrameRate& Fallback)
	{
		const TSharedPtr<FJsonObject>* R = nullptr;
		if (!Props.IsValid() || !Props->TryGetObjectField(Field, R) || !R) return Fallback;
		double N = 0, D = 0;
		(*R)->TryGetNumberField(TEXT("Numerator"), N);
		(*R)->TryGetNumberField(TEXT("Denominator"), D);
		return (N > 0 && D > 0) ? FFrameRate(static_cast<int32>(N), static_cast<int32>(D)) : Fallback;
	}

	static FJsonObjPtr PropsOfRef(const TSharedPtr<FJsonValue>& V, FString* OutClass = nullptr)
	{
		if (!V.IsValid() || V->Type != EJson::Object) return nullptr;
		const FJsonObjPtr O = V->AsObject();
		if (OutClass) O->TryGetStringField(TEXT("$class"), *OutClass);
		const TSharedPtr<FJsonObject>* P = nullptr;
		return (O->TryGetObjectField(TEXT("$props"), P) && P) ? *P : nullptr;
	}

	static FGuid ParseGuid(const FString& S)
	{
		FGuid G;
		FString Clean = S.Replace(TEXT("-"), TEXT(""));
		if (FGuid::Parse(S, G) || FGuid::Parse(Clean, G)) return G;
		return FGuid();
	}

	// ------------------------------------------------------------------ editor world lookup

	static AActor* FindActorInEditorWorld(const FString& Name)
	{
		if (!GEditor || Name.IsEmpty()) return nullptr;
		UWorld* World = GEditor->GetEditorWorldContext().World();
		if (!World) return nullptr;
		AActor* Prefix = nullptr;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* A = *It;
			if (A->GetName().Equals(Name, ESearchCase::IgnoreCase) || A->GetActorLabel().Equals(Name, ESearchCase::IgnoreCase))
				return A;
			if (!Prefix && (A->GetActorLabel().StartsWith(Name, ESearchCase::IgnoreCase) || A->GetName().StartsWith(Name, ESearchCase::IgnoreCase)))
				Prefix = A;
		}
		return Prefix;
	}

	// ------------------------------------------------------------------ resolve refs (imports dependencies on demand)

	FString ResolveRef(const FString& PakPath, const FString& Class, FRefContext& Ctx)
	{
		if (PakPath.IsEmpty() || PakPath == TEXT("None")) return FString();
		if (const FString* Cached = Ctx.Resolved.Find(PakPath)) return *Cached;
		FString Result;
		if (PakPath.StartsWith(TEXT("/Script/")) || PakPath.StartsWith(TEXT("/Engine/")))
		{
			Result = PakPath;
		}
		else if (const FString* CurveJson = Ctx.Curves.Find(PakPath))
		{
			if (CurveJson->EndsWith(TEXT("curve_atlas.json"), ESearchCase::IgnoreCase))
			{
				if (UCurveLinearColorAtlas* A = FUExplorerAssetImporter::ImportCurveAtlasFromJson(*CurveJson))
					Result = A->GetPathName();
			}
			else if (UCurveBase* C = FUExplorerAssetImporter::ImportCurveFromJson(*CurveJson))
			{
				Result = C->GetPathName();
			}
		}
		else if (const FString* FontJson = Ctx.Fonts.Find(PakPath))
		{
			if (UFont* F = FUExplorerAssetImporter::ImportFontFromJson(*FontJson))
				Result = F->GetPathName();
		}
		else if (const FString* FontFaceJson = Ctx.FontFaces.Find(PakPath))
		{
			if (UFontFace* FF = FUExplorerAssetImporter::ImportFontFaceFromJson(*FontFaceJson))
				Result = FF->GetPathName();
		}
		else if (const FString* TexJson = Ctx.TextureJsons.Find(PakPath))
		{
			if (UTexture* T = FUExplorerAssetImporter::ImportTextureFromJson(*TexJson))
				Result = T->GetPathName();
		}
		else if (const FString* Png = Ctx.Textures.Find(PakPath))
		{
			const FString* Pkg = Ctx.TexturePackages.Find(PakPath);
			if (UTexture2D* T = FUExplorerAssetImporter::ImportTexturePng(*Png, FUExplorerAssetImporter::PackagePathToDestFolder(Pkg ? *Pkg : PackageOf(PakPath), TEXT("/Game/UExplorer/Textures"))))
				Result = T->GetPathName();
		}
		else if (const FString* MatJson = Ctx.Materials.Find(PakPath))
		{
			if (UMaterialInterface* M = FUExplorerAssetImporter::ImportMaterialFromJson(*MatJson))
				Result = M->GetPathName();
		}
		else if (const FString* MeshJson = Ctx.Meshes.Find(PakPath))
		{
			if (UStaticMesh* SM = FUExplorerAssetImporter::ImportStaticMeshFromJson(*MeshJson))
				Result = SM->GetPathName();
		}
		else if (const FString* SeqJson = Ctx.SubSequences.Find(PakPath))
		{
			if (ULevelSequence* Sub = FUExplorerAssetImporter::ImportLevelSequenceFromJson(*SeqJson))
				Result = Sub->GetPathName();
		}
		else if (const FString* WidgetJson = Ctx.Widgets.Find(PakPath))
		{
			if (UWidgetBlueprint* W = FUExplorerAssetImporter::ImportWidgetFromJson(*WidgetJson))
				Result = W->GeneratedClass ? W->GeneratedClass->GetPathName() : W->GetPathName();
		}
		if (Result.IsEmpty())
		{
			// Already imported earlier (same folder mapping as the other importers)?
			const FString Dest = FUExplorerAssetImporter::PackagePathToDestFolder(PackageOf(PakPath), TEXT("/Game/UExplorer"));
			const FString Name = FUExplorerAssetImporter::SanitizeAssetName(ObjectNameOf(PakPath));
			const FString Candidate = FString::Printf(TEXT("%s/%s.%s"), *Dest, *Name, *Name);
			if (UObject* Existing = LoadObject<UObject>(nullptr, *Candidate, nullptr, LOAD_NoWarn | LOAD_Quiet))
				Result = Existing->GetPathName();
		}
		if (Result.IsEmpty())
			UE_LOG(LogUExplorerSeqWidget, Log, TEXT("Unresolved reference %s (%s): left as default"), *PakPath, *Class);
		Ctx.Resolved.Add(PakPath, Result);
		return Result;
	}

	static UObject* CreateAssetObject(UClass* Class, const FString& PakPackagePath, const FString& Name, const FString& Fallback)
	{
		const FString Dest = FUExplorerAssetImporter::PackagePathToDestFolder(PakPackagePath, Fallback);
		const FString AssetName = FUExplorerAssetImporter::SanitizeAssetName(Name);
		const FString PackageName = Dest / AssetName;
		if (UObject* Existing = LoadObject<UObject>(nullptr, *FString::Printf(TEXT("%s.%s"), *PackageName, *AssetName), nullptr, LOAD_NoWarn | LOAD_Quiet))
			return Existing->IsA(Class) ? Existing : nullptr;
		UPackage* Package = CreatePackage(*PackageName);
		Package->FullyLoad();
		UObject* Obj = NewObject<UObject>(Package, Class, FName(*AssetName), RF_Public | RF_Standalone | RF_Transactional);
		FAssetRegistryModule::AssetCreated(Obj);
		return Obj;
	}
}

using namespace UExplorerSeqWidget;

// ====================================================================== Level Sequence

ULevelSequence* FUExplorerAssetImporter::ImportLevelSequenceFromJson(const FString& SequenceJsonPath)
{
	const FJsonObjPtr Root = LoadJsonObjectFromFile(SequenceJsonPath);
	if (!Root.IsValid()) return nullptr;

	static TMap<FString, ULevelSequence*> InProgress; // guards recursive sub-sequences
	if (ULevelSequence** Existing = InProgress.Find(SequenceJsonPath)) return *Existing;

	FRefContext Ctx;
	ReadStringMap(Root, TEXT("Meshes"), Ctx.Meshes);
	ReadStringMap(Root, TEXT("Materials"), Ctx.Materials);
	ReadStringMap(Root, TEXT("Textures"), Ctx.Textures);
	ReadStringMap(Root, TEXT("TextureJsons"), Ctx.TextureJsons);
	ReadStringMap(Root, TEXT("TexturePackagePaths"), Ctx.TexturePackages);
	ReadStringMap(Root, TEXT("Curves"), Ctx.Curves);
	ReadStringMap(Root, TEXT("Fonts"), Ctx.Fonts);
	ReadStringMap(Root, TEXT("FontFaces"), Ctx.FontFaces);
	ReadStringMap(Root, TEXT("SubSequences"), Ctx.SubSequences);

	const FString Name = Root->GetStringField(TEXT("Name"));
	FString PkgPath;
	Root->TryGetStringField(TEXT("PackagePath"), PkgPath);

	ULevelSequence* Sequence = Cast<ULevelSequence>(CreateAssetObject(ULevelSequence::StaticClass(), PkgPath, Name, TEXT("/Game/UExplorer/Sequences")));
	if (!Sequence)
	{
		UE_LOG(LogUExplorerSeqWidget, Error, TEXT("Could not create Level Sequence '%s'"), *Name);
		return nullptr;
	}
	InProgress.Add(SequenceJsonPath, Sequence);
	Sequence->Modify();

	// Fresh movie scene every import (re-export replaces the content)
	Sequence->Initialize();
	UMovieScene* MovieScene = Sequence->GetMovieScene();

	const TSharedPtr<FJsonObject>* MsObj = nullptr;
	if (!Root->TryGetObjectField(TEXT("MovieScene"), MsObj) || !MsObj)
	{
		InProgress.Remove(SequenceJsonPath);
		return Sequence;
	}
	const FJsonObjPtr MS = *MsObj;

	const FFrameRate Tick = ParseRate(MS, TEXT("TickResolution"), FFrameRate(24000, 1));
	const FFrameRate Display = ParseRate(MS, TEXT("DisplayRate"), FFrameRate(30, 1));
	MovieScene->SetTickResolutionDirectly(Tick);
	MovieScene->SetDisplayRate(Display);
	TRange<FFrameNumber> Playback;
	if (ParseFrameRange(MS, TEXT("PlaybackRange"), Playback) && Playback.HasLowerBound() && Playback.HasUpperBound())
		MovieScene->SetPlaybackRange(Playback.GetLowerBoundValue(), (Playback.GetUpperBoundValue() - Playback.GetLowerBoundValue()).Value);

	// Binding references (LevelSequence.BindingReferences): guid -> actor / component name in the level
	TMap<FGuid, FString> BoundNames;
	const TSharedPtr<FJsonObject>* SeqProps = nullptr;
	if (Root->TryGetObjectField(TEXT("Sequence"), SeqProps) && SeqProps)
	{
		const TSharedPtr<FJsonObject>* BR = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Map = nullptr;
		if ((*SeqProps)->TryGetObjectField(TEXT("BindingReferences"), BR) && BR && (*BR)->TryGetArrayField(TEXT("BindingIdToReferences"), Map) && Map)
		{
			for (const TSharedPtr<FJsonValue>& E : *Map)
			{
				const FJsonObjPtr EO = E->AsObject();
				if (!EO.IsValid()) continue;
				const FGuid Guid = ParseGuid(EO->GetStringField(TEXT("Key")));
				const TSharedPtr<FJsonObject>* Val = nullptr;
				const TArray<TSharedPtr<FJsonValue>>* Refs = nullptr;
				if (!EO->TryGetObjectField(TEXT("Value"), Val) || !Val || !(*Val)->TryGetArrayField(TEXT("References"), Refs) || !Refs || Refs->Num() == 0) continue;
				const FJsonObjPtr R0 = (*Refs)[0]->AsObject();
				FString ObjPath;
				if (!R0->TryGetStringField(TEXT("ObjectPath"), ObjPath) || ObjPath.IsEmpty())
				{
					const TSharedPtr<FJsonObject>* Ext = nullptr;
					if (R0->TryGetObjectField(TEXT("ExternalObjectPath"), Ext) && Ext) (*Ext)->TryGetStringField(TEXT("$sub"), ObjPath);
				}
				FString Last = ObjPath;
				int32 Dot = INDEX_NONE;
				if (Last.FindLastChar(TEXT('.'), Dot)) Last = Last.Mid(Dot + 1);
				if (!Last.IsEmpty()) BoundNames.Add(Guid, Last);
			}
		}
	}

	TMap<FGuid, FGuid> GuidMap; // exported guid -> new guid
	TMap<FGuid, UObject*> BoundObjects;
	UWorld* EditorWorld = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;

	// Spawnables
	const TArray<TSharedPtr<FJsonValue>>* Spawnables = nullptr;
	if (MS->TryGetArrayField(TEXT("Spawnables"), Spawnables) && Spawnables)
	{
		for (const TSharedPtr<FJsonValue>& SV : *Spawnables)
		{
			const FJsonObjPtr S = SV->AsObject();
			if (!S.IsValid()) continue;
			const FGuid OldGuid = ParseGuid(S->GetStringField(TEXT("Guid")));
			const FString SpawnName = S->GetStringField(TEXT("Name"));
			FString TemplateClass;
			const FJsonObjPtr TemplateProps = PropsOfRef(S->TryGetField(TEXT("ObjectTemplate")), &TemplateClass);
			UClass* Cls = FindClassByName(TemplateClass);
			if (!Cls || !Cls->IsChildOf(AActor::StaticClass()))
			{
				UE_LOG(LogUExplorerSeqWidget, Warning, TEXT("Spawnable '%s': class '%s' not found in UE5, using a plain Actor"), *SpawnName, *TemplateClass);
				Cls = AActor::StaticClass();
			}
			AActor* Template = NewObject<AActor>(MovieScene, Cls, MakeUniqueObjectName(MovieScene, Cls, FName(*SpawnName)), RF_Transactional);
			if (TemplateProps.IsValid())
			{
				// Components: template properties that reference subobjects carry their own $props
				for (const auto& Pair : TemplateProps->Values)
				{
					FString CompClass;
					const FJsonObjPtr CompProps = PropsOfRef(Pair.Value, &CompClass);
					if (!CompProps.IsValid()) continue;
					if (FObjectPropertyBase* OP = CastField<FObjectPropertyBase>(Template->GetClass()->FindPropertyByName(FName(Pair.Key))))
					{
						if (UObject* Comp = OP->GetObjectPropertyValue_InContainer(Template))
							ApplyProperties(Comp, CompProps, Ctx, { TEXT("AttachParent"), TEXT("AttachChildren"), TEXT("BodyInstance"), TEXT("LightmapType") });
					}
				}
				ApplyProperties(Template, TemplateProps, Ctx, { TEXT("RootComponent") });
			}
			const FGuid NewGuid = MovieScene->AddSpawnable(SpawnName, *Template);
			GuidMap.Add(OldGuid, NewGuid);
		}
	}

	// Possessables (parents first so component bindings can attach to them)
	const TArray<TSharedPtr<FJsonValue>>* Possessables = nullptr;
	if (MS->TryGetArrayField(TEXT("Possessables"), Possessables) && Possessables)
	{
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			for (const TSharedPtr<FJsonValue>& PV : *Possessables)
			{
				const FJsonObjPtr P = PV->AsObject();
				if (!P.IsValid()) continue;
				FString ParentStr;
				P->TryGetStringField(TEXT("ParentGuid"), ParentStr);
				const FGuid ParentGuid = ParseGuid(ParentStr);
				const bool bHasParent = ParentGuid.IsValid();
				if ((Pass == 0) == bHasParent) continue;

				const FGuid OldGuid = ParseGuid(P->GetStringField(TEXT("Guid")));
				const FString PossName = P->GetStringField(TEXT("Name"));
				const FString* BoundName = BoundNames.Find(OldGuid);
				const FString LookupName = BoundName ? *BoundName : PossName;

				UObject* Bound = nullptr;
				UObject* Context = EditorWorld;
				if (!bHasParent)
				{
					Bound = FindActorInEditorWorld(LookupName);
				}
				else if (const FGuid* NewParent = GuidMap.Find(ParentGuid))
				{
					if (UObject** ParentObj = BoundObjects.Find(*NewParent))
					{
						if (AActor* ParentActor = Cast<AActor>(*ParentObj))
						{
							Context = ParentActor;
							for (UActorComponent* Comp : ParentActor->GetComponents())
								if (Comp && (Comp->GetName().Equals(LookupName, ESearchCase::IgnoreCase) || Comp->GetName().StartsWith(LookupName)))
								{ Bound = Comp; break; }
						}
					}
				}

				FString ClassName;
				if (const TSharedPtr<FJsonValue> ClassV = P->TryGetField(TEXT("PossessedObjectClass")); ClassV.IsValid())
				{
					if (ClassV->Type == EJson::Object) ClassV->AsObject()->TryGetStringField(TEXT("$name"), ClassName);
					else ClassName = ClassV->AsString();
				}
				UClass* Cls = Bound ? Bound->GetClass() : FindClassByName(ClassName);
				if (!Cls) Cls = bHasParent ? UActorComponent::StaticClass() : AActor::StaticClass();

				const FGuid NewGuid = MovieScene->AddPossessable(PossName, Cls);
				GuidMap.Add(OldGuid, NewGuid);
				if (bHasParent)
				{
					if (const FGuid* NewParent = GuidMap.Find(ParentGuid))
						if (FMovieScenePossessable* Poss = MovieScene->FindPossessable(NewGuid))
							Poss->SetParent(*NewParent, MovieScene);
				}
				if (Bound)
				{
					Sequence->BindPossessableObject(NewGuid, *Bound, Context);
					BoundObjects.Add(NewGuid, Bound);
				}
				else
				{
					UE_LOG(LogUExplorerSeqWidget, Warning, TEXT("Possessable '%s' (%s): no matching object in the open level; binding left empty (rebind in Sequencer)"), *PossName, *LookupName);
				}
			}
		}
	}

	// Tracks
	auto ImportTrack = [&](const TSharedPtr<FJsonValue>& TrackV, const FGuid* BindingGuid)
	{
		FString TrackClass;
		const FJsonObjPtr TP = PropsOfRef(TrackV, &TrackClass);
		if (!TP.IsValid()) return;
		UClass* Cls = FindClassByName(TrackClass);
		if (!Cls || !Cls->IsChildOf(UMovieSceneTrack::StaticClass()))
		{
			UE_LOG(LogUExplorerSeqWidget, Warning, TEXT("Track class '%s' not available in UE5, skipped"), *TrackClass);
			return;
		}
		if (TrackClass.Contains(TEXT("EventTrack")))
		{
			UE_LOG(LogUExplorerSeqWidget, Log, TEXT("Event track skipped (events are blueprint logic)"));
			return;
		}
		UMovieSceneTrack* Track = nullptr;
		if (Cls->IsChildOf(UMovieSceneCameraCutTrack::StaticClass()))
			Track = MovieScene->GetCameraCutTrack() ? MovieScene->GetCameraCutTrack() : MovieScene->AddCameraCutTrack(Cls);
		else
			Track = BindingGuid ? MovieScene->AddTrack(Cls, *BindingGuid) : MovieScene->AddTrack(Cls);
		if (!Track) return;

		if (UMovieScenePropertyTrack* PT = Cast<UMovieScenePropertyTrack>(Track))
		{
			FString PropName, PropPath;
			const TSharedPtr<FJsonObject>* PB = nullptr;
			if (TP->TryGetObjectField(TEXT("PropertyBinding"), PB) && PB)
			{
				(*PB)->TryGetStringField(TEXT("PropertyName"), PropName);
				(*PB)->TryGetStringField(TEXT("PropertyPath"), PropPath);
			}
			if (PropName.IsEmpty()) TP->TryGetStringField(TEXT("PropertyName"), PropName);
			if (PropPath.IsEmpty()) TP->TryGetStringField(TEXT("PropertyPath"), PropPath);
			if (!PropName.IsEmpty()) PT->SetPropertyNameAndPath(FName(*PropName), PropPath.IsEmpty() ? PropName : PropPath);
		}
		static const TSet<FString> TrackProps = { TEXT("MaterialIndex"), TEXT("bEvalNearestSection"), TEXT("DisplayName") };
		ApplyProperties(Track, TP, Ctx, {}, &TrackProps);

		const TArray<TSharedPtr<FJsonValue>>* Sections = nullptr;
		if (!TP->TryGetArrayField(TEXT("Sections"), Sections) || !Sections) return;
		for (const TSharedPtr<FJsonValue>& SV : *Sections)
		{
			FString SectionClass;
			const FJsonObjPtr SP = PropsOfRef(SV, &SectionClass);
			if (!SP.IsValid()) continue;
			UMovieSceneSection* Section = Track->CreateNewSection();
			if (!Section) continue;
			TRange<FFrameNumber> Range;
			if (ParseFrameRange(SP, TEXT("SectionRange"), Range)) Section->SetRange(Range);
			double Row = 0;
			if (SP->TryGetNumberField(TEXT("RowIndex"), Row)) Section->SetRowIndex(static_cast<int32>(Row));
			bool bActive = true;
			if (SP->TryGetBoolField(TEXT("bIsActive"), bActive)) Section->SetIsActive(bActive);

			if (UMovieSceneCameraCutSection* Cut = Cast<UMovieSceneCameraCutSection>(Section))
			{
				const TSharedPtr<FJsonObject>* Cam = nullptr;
				FString GuidStr;
				if (SP->TryGetObjectField(TEXT("CameraBindingID"), Cam) && Cam && (*Cam)->TryGetStringField(TEXT("Guid"), GuidStr))
					if (const FGuid* NewCam = GuidMap.Find(ParseGuid(GuidStr)))
						Cut->SetCameraBindingID(UE::MovieScene::FRelativeObjectBindingID(*NewCam));
			}
			else if (UMovieSceneParameterSection* Param = Cast<UMovieSceneParameterSection>(Section))
			{
				FillParameterSection(Param, SP);
			}
			else
			{
				TArray<FExportedChannel> Channels;
				for (const auto& Pair : SP->Values)
				{
					const FString Key(Pair.Key);
					if (Key == TEXT("SectionRange") || Key == TEXT("Easing") || Key == TEXT("EvalOptions")) continue;
					CollectChannels(Pair.Value, Channels);
				}
				FillSectionChannels(Section, Channels);
				// Asset references and simple settings (skeletal animation Params, sub-sequence, sound, looping)
				static const TSet<FString> SectionProps = { TEXT("Params"), TEXT("SubSequence"), TEXT("Sound"), TEXT("bLooping"), TEXT("Parameters"), TEXT("StartFrameOffset") };
				ApplyProperties(Section, SP, Ctx, {}, &SectionProps);
			}
			Track->AddSection(*Section);
		}
	};

	const TArray<TSharedPtr<FJsonValue>>* Bindings = nullptr;
	if (MS->TryGetArrayField(TEXT("ObjectBindings"), Bindings) && Bindings)
	{
		for (const TSharedPtr<FJsonValue>& BV : *Bindings)
		{
			const FJsonObjPtr B = BV->AsObject();
			if (!B.IsValid()) continue;
			const FGuid* NewGuid = GuidMap.Find(ParseGuid(B->GetStringField(TEXT("ObjectGuid"))));
			if (!NewGuid) continue;
			const TArray<TSharedPtr<FJsonValue>>* Tracks = nullptr;
			if (B->TryGetArrayField(TEXT("Tracks"), Tracks) && Tracks)
				for (const TSharedPtr<FJsonValue>& T : *Tracks) ImportTrack(T, NewGuid);
		}
	}
	for (const TCHAR* Field : { TEXT("MasterTracks"), TEXT("Tracks") })
	{
		const TArray<TSharedPtr<FJsonValue>>* Tracks = nullptr;
		if (MS->TryGetArrayField(Field, Tracks) && Tracks)
			for (const TSharedPtr<FJsonValue>& T : *Tracks) ImportTrack(T, nullptr);
	}
	if (const TSharedPtr<FJsonValue> Cut = MS->TryGetField(TEXT("CameraCutTrack")); Cut.IsValid() && Cut->Type == EJson::Object)
		ImportTrack(Cut, nullptr);

	Sequence->MarkPackageDirty();
	UEditorLoadingAndSavingUtils::SavePackages({ Sequence->GetOutermost() }, false);
	InProgress.Remove(SequenceJsonPath);
	UE_LOG(LogUExplorerSeqWidget, Log, TEXT("Imported Level Sequence '%s' (%d bindings, tick %d/%d)"), *Sequence->GetName(), GuidMap.Num(), Tick.Numerator, Tick.Denominator);
	return Sequence;
}

// ====================================================================== Widget Blueprint

namespace UExplorerSeqWidget
{
	static const TSet<FString> WidgetPropSkip = { TEXT("Slot"), TEXT("Slots"), TEXT("WidgetTree"), TEXT("Font"), TEXT("Style"), TEXT("ScrollStyle") };

	static FJsonObjPtr SanitizeFontJson(const FJsonObjPtr& FontObj, FRefContext& Ctx)
	{
		if (!FontObj.IsValid()) return nullptr;
		FJsonObjPtr Copy = MakeShared<FJsonObject>(*FontObj);
		FString FontRef;
		const TSharedPtr<FJsonObject>* FO = nullptr;
		bool bHasResolvedFont = false;
		if (Copy->TryGetObjectField(TEXT("FontObject"), FO) && FO && (*FO).IsValid() &&
			(*FO)->TryGetStringField(TEXT("$ref"), FontRef) && !FontRef.IsEmpty() && FontRef != TEXT("None"))
		{
			bHasResolvedFont = FontRef.StartsWith(TEXT("/Engine/")) || !ResolveRef(FontRef, TEXT("Font"), Ctx).IsEmpty();
		}
		if (!bHasResolvedFont)
		{
			Copy->RemoveField(TEXT("FontObject"));
			FString Typeface;
			if (Copy->TryGetStringField(TEXT("TypefaceFontName"), Typeface))
			{
				if (Typeface.Contains(TEXT("Bold"), ESearchCase::IgnoreCase) ||
					Typeface.Contains(TEXT("Black"), ESearchCase::IgnoreCase) ||
					Typeface.Contains(TEXT("Heavy"), ESearchCase::IgnoreCase))
					Copy->SetStringField(TEXT("TypefaceFontName"), TEXT("Bold"));
				else if (Typeface.Contains(TEXT("Light"), ESearchCase::IgnoreCase) ||
						 Typeface.Contains(TEXT("Thin"), ESearchCase::IgnoreCase))
					Copy->SetStringField(TEXT("TypefaceFontName"), TEXT("Light"));
				else if (Typeface.Contains(TEXT("Italic"), ESearchCase::IgnoreCase))
					Copy->SetStringField(TEXT("TypefaceFontName"), TEXT("Italic"));
				else
					Copy->SetStringField(TEXT("TypefaceFontName"), TEXT("Regular"));
			}
		}
		else
		{
			FString Typeface;
			if (Copy->TryGetStringField(TEXT("TypefaceFontName"), Typeface) &&
				(Typeface.IsEmpty() || Typeface.Equals(TEXT("None"), ESearchCase::IgnoreCase)))
				Copy->RemoveField(TEXT("TypefaceFontName"));
		}
		double SizeVal = 0.0;
		if (Copy->TryGetNumberField(TEXT("Size"), SizeVal) && SizeVal <= 0.0)
			Copy->RemoveField(TEXT("Size"));
		Copy->RemoveField(TEXT("FontMaterial"));
		return Copy;
	}

	static bool ReadLinearColorFromJson(const FJsonObjPtr& Obj, FLinearColor& Out)
	{
		if (!Obj.IsValid()) return false;
		const TSharedPtr<FJsonObject>* Spec = nullptr;
		const FJsonObjPtr Src = (Obj->TryGetObjectField(TEXT("SpecifiedColor"), Spec) && Spec && (*Spec).IsValid()) ? *Spec : Obj;
		double R = 0.0, G = 0.0, B = 0.0, A = 1.0;
		const bool bHasAny = Src->TryGetNumberField(TEXT("R"), R) | Src->TryGetNumberField(TEXT("G"), G) |
			Src->TryGetNumberField(TEXT("B"), B) | Src->TryGetNumberField(TEXT("A"), A);
		if (!bHasAny) return false;
		Out = FLinearColor(static_cast<float>(R), static_cast<float>(G), static_cast<float>(B), static_cast<float>(A));
		return true;
	}

	static bool ReadMarginFromJson(const FJsonObjPtr& Obj, FMargin& Out)
	{
		if (!Obj.IsValid()) return false;
		double L = 0.0, T = 0.0, R = 0.0, B = 0.0;
		const bool bHasAny = Obj->TryGetNumberField(TEXT("Left"), L) | Obj->TryGetNumberField(TEXT("Top"), T) |
			Obj->TryGetNumberField(TEXT("Right"), R) | Obj->TryGetNumberField(TEXT("Bottom"), B);
		if (!bHasAny) return false;
		Out = FMargin(static_cast<float>(L), static_cast<float>(T), static_cast<float>(R), static_cast<float>(B));
		return true;
	}

	static FJsonObjPtr GetStyleProps(const FJsonObjPtr& Props)
	{
		if (!Props.IsValid()) return nullptr;
		const TSharedPtr<FJsonObject>* StyleObj = nullptr;
		if (!Props->TryGetObjectField(TEXT("Style"), StyleObj) || !StyleObj || !(*StyleObj).IsValid()) return nullptr;
		const TSharedPtr<FJsonObject>* StyleProps = nullptr;
		if (!(*StyleObj)->TryGetObjectField(TEXT("$styleProps"), StyleProps) || !StyleProps || !(*StyleProps).IsValid()) return nullptr;
		return *StyleProps;
	}

	static void ApplyFont(UWidget* W, const FJsonObjPtr& Props, FRefContext& Ctx)
	{
		// FSlateFontInfo: keep size / typeface / spacing / outline; the font asset itself is engine content or not exported
		const TSharedPtr<FJsonObject>* Font = nullptr;
		if (!Props->TryGetObjectField(TEXT("Font"), Font) || !Font) return;
		FProperty* Prop = W->GetClass()->FindPropertyByName(TEXT("Font"));
		if (!Prop) return;
		FJsonObjPtr Copy = SanitizeFontJson(*Font, Ctx);
		if (!Copy.IsValid() || Copy->Values.Num() == 0) return;
		bool bOk = false;
		const FString Text = ToImportText(MakeShared<FJsonValueObject>(Copy), Ctx, bOk);
		if (bOk && !Text.IsEmpty() && Text != TEXT("()"))
			Prop->ImportText_Direct(*Text, Prop->ContainerPtrToValuePtr<void>(W), W, PPF_None);
	}

	static bool IsUsableWidgetClass(const UClass* Cls, const UWidgetTree* Tree)
	{
		if (!Cls || !Cls->IsChildOf(UWidget::StaticClass())) return false;
		if (Cls->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists)) return false;
		const FString N = Cls->GetName();
		if (N.StartsWith(TEXT("SKEL_")) || N.StartsWith(TEXT("REINST_")) || N.StartsWith(TEXT("TRASHCLASS_"))) return false;
		// a widget blueprint must not contain itself (directly or through a class that is still being built)
		if (const UWidgetBlueprint* Owner = Tree ? Tree->GetTypedOuter<UWidgetBlueprint>() : nullptr)
		{
			if (Cls == Owner->GeneratedClass || Cls == Owner->SkeletonGeneratedClass) return false;
		}
		if (const UWidgetBlueprintGeneratedClass* WC = Cast<UWidgetBlueprintGeneratedClass>(Cls))
		{
			if (const UBlueprint* BP = Cast<UBlueprint>(WC->ClassGeneratedBy))
			{
				if (BP->bBeingCompiled || BP->Status == BS_Error) return false;
			}
		}
		return true;
	}

	static UClass* FindFallbackWidgetClass(const FString& ClassName)
	{
		if (ClassName.IsEmpty()) return UOverlay::StaticClass();
		if (ClassName.Contains(TEXT("RichText"), ESearchCase::IgnoreCase)) return URichTextBlock::StaticClass();
		if (ClassName.Contains(TEXT("TextBlock"), ESearchCase::IgnoreCase) || ClassName.Contains(TEXT("NumericText"), ESearchCase::IgnoreCase) || ClassName.EndsWith(TEXT("Text"), ESearchCase::IgnoreCase)) return UTextBlock::StaticClass();
		if (ClassName.Contains(TEXT("LazyImage"), ESearchCase::IgnoreCase) || ClassName.EndsWith(TEXT("Image"), ESearchCase::IgnoreCase)) return UImage::StaticClass();
		if (ClassName.Contains(TEXT("Switcher"), ESearchCase::IgnoreCase)) return UWidgetSwitcher::StaticClass();
		if (ClassName.EndsWith(TEXT("Button"), ESearchCase::IgnoreCase) || ClassName.Contains(TEXT("ButtonBase"), ESearchCase::IgnoreCase) || ClassName.Contains(TEXT("ButtonLegacy"), ESearchCase::IgnoreCase)) return UButton::StaticClass();
		if (ClassName.EndsWith(TEXT("Border"), ESearchCase::IgnoreCase)) return UBorder::StaticClass();
		if (ClassName.Contains(TEXT("SafeZone"), ESearchCase::IgnoreCase)) return USafeZone::StaticClass();
		if (ClassName.Contains(TEXT("ScaleBox"), ESearchCase::IgnoreCase)) return UScaleBox::StaticClass();
		if (ClassName.Contains(TEXT("ScrollBox"), ESearchCase::IgnoreCase)) return UScrollBox::StaticClass();
		if (ClassName.Contains(TEXT("SizeBox"), ESearchCase::IgnoreCase)) return USizeBox::StaticClass();
		if (ClassName.Contains(TEXT("VerticalBox"), ESearchCase::IgnoreCase)) return UVerticalBox::StaticClass();
		if (ClassName.Contains(TEXT("HorizontalBox"), ESearchCase::IgnoreCase)) return UHorizontalBox::StaticClass();
		return UOverlay::StaticClass();
	}

	static void ApplyTextStyleFallback(UWidget* W, const FJsonObjPtr& Props, FRefContext& Ctx)
	{
		UTextBlock* TB = Cast<UTextBlock>(W);
		if (!TB) return;
		const FJsonObjPtr StyleProps = GetStyleProps(Props);
		if (!StyleProps.IsValid()) return;

		// Match UCommonTextBlock::UpdateFromStyle(): Style drives font / color / shadow / margin / line height / strike brush,
		// replacing cooked designer sentinels such as ColorAndOpacity=(1,0,1,1).
		const TSharedPtr<FJsonObject>* FontObj = nullptr;
		if (StyleProps->TryGetObjectField(TEXT("Font"), FontObj) && FontObj && (*FontObj).IsValid())
		{
			FJsonObjPtr Copy = SanitizeFontJson(*FontObj, Ctx);
			if (Copy.IsValid() && Copy->Values.Num() > 0)
			{
				if (FProperty* FontProp = TB->GetClass()->FindPropertyByName(TEXT("Font")))
				{
					bool bOk = false;
					const FString Text = ToImportText(MakeShared<FJsonValueObject>(Copy), Ctx, bOk);
					if (bOk && !Text.IsEmpty() && Text != TEXT("()"))
						FontProp->ImportText_Direct(*Text, FontProp->ContainerPtrToValuePtr<void>(TB), TB, PPF_None);
				}
			}
		}

		bool bAppliedColor = false;
		const TSharedPtr<FJsonObject>* ColorObj = nullptr;
		if (StyleProps->TryGetObjectField(TEXT("Color"), ColorObj) && ColorObj && (*ColorObj).IsValid())
		{
			FLinearColor Col = FLinearColor::White;
			if (ReadLinearColorFromJson(*ColorObj, Col))
			{
				TB->SetColorAndOpacity(FSlateColor(Col));
				bAppliedColor = true;
			}
		}
		if (!bAppliedColor)
		{
			const FLinearColor Cur = TB->GetColorAndOpacity().GetSpecifiedColor();
			if (Cur.R >= 0.99f && Cur.G <= 0.01f && Cur.B >= 0.99f && Cur.A >= 0.99f)
				TB->SetColorAndOpacity(FSlateColor(FLinearColor::White));
		}

		bool bUsesDropShadow = true;
		const bool bHasShadowFlag = StyleProps->TryGetBoolField(TEXT("bUsesDropShadow"), bUsesDropShadow);
		if (bHasShadowFlag && !bUsesDropShadow)
		{
			TB->SetShadowOffset(FVector2D::ZeroVector);
			TB->SetShadowColorAndOpacity(FLinearColor::Transparent);
		}
		else
		{
			const TSharedPtr<FJsonObject>* ShOff = nullptr;
			if (StyleProps->TryGetObjectField(TEXT("ShadowOffset"), ShOff) && ShOff && (*ShOff).IsValid())
			{
				double X = 0.0, Y = 0.0;
				(*ShOff)->TryGetNumberField(TEXT("X"), X);
				(*ShOff)->TryGetNumberField(TEXT("Y"), Y);
				TB->SetShadowOffset(FVector2D(X, Y));
			}
			const TSharedPtr<FJsonObject>* ShCol = nullptr;
			if ((StyleProps->TryGetObjectField(TEXT("ShadowColor"), ShCol) ||
				 StyleProps->TryGetObjectField(TEXT("ShadowColorAndOpacity"), ShCol)) && ShCol && (*ShCol).IsValid())
			{
				FLinearColor Col = FLinearColor::Black;
				if (ReadLinearColorFromJson(*ShCol, Col))
					TB->SetShadowColorAndOpacity(Col);
			}
		}

		const TSharedPtr<FJsonObject>* MarginObj = nullptr;
		if (StyleProps->TryGetObjectField(TEXT("Margin"), MarginObj) && MarginObj && (*MarginObj).IsValid())
		{
			FMargin M;
			if (ReadMarginFromJson(*MarginObj, M))
				TB->SetMargin(M);
		}

		double LineHeight = 0.0;
		if (StyleProps->TryGetNumberField(TEXT("LineHeightPercentage"), LineHeight) && LineHeight > 0.0)
			TB->SetLineHeightPercentage(static_cast<float>(LineHeight));

		bool bApplyBottom = true;
		if (StyleProps->TryGetBoolField(TEXT("ApplyLineHeightToBottomLine"), bApplyBottom))
			TB->SetApplyLineHeightToBottomLine(bApplyBottom);

		const TSharedPtr<FJsonObject>* StrikeObj = nullptr;
		if (StyleProps->TryGetObjectField(TEXT("StrikeBrush"), StrikeObj) && StrikeObj && (*StrikeObj).IsValid())
		{
			if (FProperty* StrikeProp = TB->GetClass()->FindPropertyByName(TEXT("StrikeBrush")))
			{
				bool bOk = false;
				const FString Text = ToImportText(MakeShared<FJsonValueObject>(*StrikeObj), Ctx, bOk);
				if (bOk && !Text.IsEmpty() && Text != TEXT("()"))
					StrikeProp->ImportText_Direct(*Text, StrikeProp->ContainerPtrToValuePtr<void>(TB), TB, PPF_None);
			}
		}
	}

	static void ApplyBorderStyleFallback(UWidget* W, const FJsonObjPtr& Props, FRefContext& Ctx)
	{
		UBorder* Border = Cast<UBorder>(W);
		if (!Border) return;
		const FJsonObjPtr StyleProps = GetStyleProps(Props);
		if (!StyleProps.IsValid()) return;

		// Match UCommonBorder::SynchronizeProperties(): Style->Background overrides Background.
		const TSharedPtr<FJsonObject>* BgObj = nullptr;
		if (StyleProps->TryGetObjectField(TEXT("Background"), BgObj) && BgObj && (*BgObj).IsValid())
		{
			if (FProperty* BgProp = Border->GetClass()->FindPropertyByName(TEXT("Background")))
			{
				bool bOk = false;
				const FString Text = ToImportText(MakeShared<FJsonValueObject>(*BgObj), Ctx, bOk);
				if (bOk && !Text.IsEmpty() && Text != TEXT("()"))
					BgProp->ImportText_Direct(*Text, BgProp->ContainerPtrToValuePtr<void>(Border), Border, PPF_None);
			}
			// UCommonBorder initializes Background.DrawAs = NoDrawType, while FSlateBrush defaults to Image;
			// styles that omit DrawAs rely on Image when ResourceObject is assigned.
			if (!(*BgObj)->HasField(TEXT("DrawAs")) && (*BgObj)->HasField(TEXT("ResourceObject")) &&
				Border->Background.GetResourceObject() != nullptr &&
				Border->Background.DrawAs == ESlateBrushDrawType::NoDrawType)
			{
				Border->Background.DrawAs = ESlateBrushDrawType::Image;
			}
		}

		if (!Props->HasField(TEXT("Padding")))
		{
			const TSharedPtr<FJsonObject>* PadObj = nullptr;
			if ((StyleProps->TryGetObjectField(TEXT("ContentPadding"), PadObj) ||
				 StyleProps->TryGetObjectField(TEXT("Padding"), PadObj)) && PadObj && (*PadObj).IsValid())
			{
				FMargin M;
				if (ReadMarginFromJson(*PadObj, M))
					Border->SetPadding(M);
			}
		}
		if (!Props->HasField(TEXT("BrushColor")))
		{
			const TSharedPtr<FJsonObject>* ColObj = nullptr;
			if (StyleProps->TryGetObjectField(TEXT("BrushColor"), ColObj) && ColObj && (*ColObj).IsValid())
			{
				FLinearColor Col = FLinearColor::White;
				if (ReadLinearColorFromJson(*ColObj, Col))
					Border->SetBrushColor(Col);
			}
		}
		static const TSet<FString> AlignProps = { TEXT("HorizontalAlignment"), TEXT("VerticalAlignment") };
		for (const FString& AP : AlignProps)
		{
			if (!Props->HasField(AP) && StyleProps->HasField(AP))
			{
				const TSet<FString> Only = { AP };
				ApplyProperties(Border, StyleProps, Ctx, {}, &Only);
			}
		}
	}

	static void ApplyButtonStyleFallback(UWidget* W, const FJsonObjPtr& Props, FRefContext& Ctx)
	{
		UButton* Button = Cast<UButton>(W);
		if (!Button || Props->HasField(TEXT("WidgetStyle"))) return;
		const FJsonObjPtr StyleProps = GetStyleProps(Props);
		if (!StyleProps.IsValid()) return;

		FJsonObjPtr Built = MakeShared<FJsonObject>();
		auto CopyField = [&](const TCHAR* SrcKey, const TCHAR* DstKey)
		{
			if (TSharedPtr<FJsonValue> V = StyleProps->TryGetField(SrcKey); V.IsValid() && !V->IsNull())
				Built->SetField(DstKey, V);
		};

		bool bSingleMat = false;
		if (StyleProps->TryGetBoolField(TEXT("bSingleMaterial"), bSingleMat) && bSingleMat && StyleProps->HasField(TEXT("SingleMaterialBrush")))
		{
			CopyField(TEXT("SingleMaterialBrush"), TEXT("Normal"));
			CopyField(TEXT("SingleMaterialBrush"), TEXT("Hovered"));
			CopyField(TEXT("SingleMaterialBrush"), TEXT("Pressed"));
			CopyField(TEXT("SingleMaterialBrush"), TEXT("Disabled"));
		}
		else
		{
			CopyField(TEXT("NormalBase"), TEXT("Normal"));
			CopyField(TEXT("NormalHovered"), TEXT("Hovered"));
			CopyField(TEXT("NormalPressed"), TEXT("Pressed"));
			CopyField(TEXT("Disabled"), TEXT("Disabled"));
		}
		if (StyleProps->HasField(TEXT("ButtonPadding"))) CopyField(TEXT("ButtonPadding"), TEXT("NormalPadding"));
		else CopyField(TEXT("NormalPadding"), TEXT("NormalPadding"));
		if (StyleProps->HasField(TEXT("CustomPadding"))) CopyField(TEXT("CustomPadding"), TEXT("PressedPadding"));
		else CopyField(TEXT("PressedPadding"), TEXT("PressedPadding"));

		if (Built->Values.Num() == 0) return;
		if (FProperty* StyleProp = Button->GetClass()->FindPropertyByName(TEXT("WidgetStyle")))
		{
			bool bOk = false;
			const FString Text = ToImportText(MakeShared<FJsonValueObject>(Built), Ctx, bOk);
			if (bOk && !Text.IsEmpty() && Text != TEXT("()"))
				StyleProp->ImportText_Direct(*Text, StyleProp->ContainerPtrToValuePtr<void>(Button), Button, PPF_None);
		}
	}

	static UWidget* BuildWidget(UWidgetTree* Tree, const FJsonObjPtr& Node, FRefContext& Ctx, int32 Depth = 0)
	{
		if (!IsValid(Tree) || !Node.IsValid() || Depth > 48)
		{
			return nullptr;
		}
		const FString Name = Node->GetStringField(TEXT("Name"));
		FString ClassName = Node->GetStringField(TEXT("Class"));
		UClass* Cls = nullptr;
		FString ClassRefPath, ClassRefClass;
		const TSharedPtr<FJsonObject>* ClassRef = nullptr;
		if (Node->TryGetObjectField(TEXT("ClassRef"), ClassRef) && ClassRef)
		{
			(*ClassRef)->TryGetStringField(TEXT("$ref"), ClassRefPath);
			(*ClassRef)->TryGetStringField(TEXT("$class"), ClassRefClass);
		}
		if (ClassRefClass == TEXT("WidgetBlueprintGeneratedClass"))
		{
			const FString Path = ResolveRef(ClassRefPath, ClassRefClass, Ctx);
			Cls = Path.IsEmpty() ? nullptr : LoadObject<UClass>(nullptr, *Path);
		}
		if (!IsUsableWidgetClass(Cls, Tree)) Cls = FindClassByName(ClassName);
		if (!IsUsableWidgetClass(Cls, Tree))
		{
			Cls = FindFallbackWidgetClass(ClassName);
			UE_LOG(LogUExplorerSeqWidget, Warning, TEXT("Widget '%s': class '%s' not usable here, mapped to '%s'"), *Name, *ClassName, *Cls->GetName());
		}
		// widget names must be unique inside the tree; reusing a live name would replace (and free) that widget
		FName WidgetName = FName(*SanitizeObjectName(Name));
		if (WidgetName.IsNone() || StaticFindObjectFast(nullptr, Tree, WidgetName) != nullptr)
			WidgetName = MakeUniqueObjectName(Tree, Cls, WidgetName.IsNone() ? FName(*Cls->GetName()) : WidgetName);
		UWidget* W = Tree->ConstructWidget<UWidget>(Cls, WidgetName);
		if (!IsValid(W)) return nullptr;
		// Keep W rooted against GC triggered by nested WidgetBlueprint CompileBlueprint/SavePackages calls
		TStrongObjectPtr<UWidget> GuardW(W);

		const TSharedPtr<FJsonObject>* Props = nullptr;
		if (Node->TryGetObjectField(TEXT("Properties"), Props) && Props)
		{
			ApplyProperties(W, *Props, Ctx, WidgetPropSkip);
			ApplyFont(W, *Props, Ctx);
			ApplyTextStyleFallback(W, *Props, Ctx);
			ApplyBorderStyleFallback(W, *Props, Ctx);
			ApplyButtonStyleFallback(W, *Props, Ctx);
		}

		const TArray<TSharedPtr<FJsonValue>>* Children = nullptr;
		if (UPanelWidget* Panel = Cast<UPanelWidget>(W))
		{
			if (Node->TryGetArrayField(TEXT("Children"), Children) && Children)
			{
				for (const TSharedPtr<FJsonValue>& CV : *Children)
				{
					const FJsonObjPtr CO = CV->AsObject();
					if (!CO.IsValid()) continue;
					if (!IsValid(Panel) || !Panel->CanAddMoreChildren())
					{
						UE_LOG(LogUExplorerSeqWidget, Warning, TEXT("'%s' (%s) takes a single child; extra child skipped"), IsValid(Panel) ? *Panel->GetName() : TEXT("null"), IsValid(Panel) ? *Panel->GetClass()->GetName() : TEXT("null"));
						break;
					}
					UWidget* Child = BuildWidget(Tree, CO, Ctx, Depth + 1);
					if (!IsValid(Child) || Child == Panel || !IsValid(Panel)) continue;
					TStrongObjectPtr<UWidget> GuardChild(Child);
					if (Child->Slot && !IsValid(Child->Slot)) Child->Slot = nullptr;
					if (UPanelSlot* PanelSlot = Panel->AddChild(Child))
					{
						const TSharedPtr<FJsonObject>* SlotProps = nullptr;
						if (CO->TryGetObjectField(TEXT("Slot"), SlotProps) && SlotProps)
							ApplyProperties(PanelSlot, *SlotProps, Ctx, { TEXT("Parent"), TEXT("Content") });
						// slot properties are plain structs (layout / padding / alignment); re-link in case ImportText touched them
						PanelSlot->Parent = Panel;
						PanelSlot->Content = Child;
						PanelSlot->SynchronizeProperties();
					}
				}
			}
		}
		return W;
	}
}

UWidgetBlueprint* FUExplorerAssetImporter::ImportWidgetFromJson(const FString& WidgetJsonPath)
{
	const FJsonObjPtr Root = LoadJsonObjectFromFile(WidgetJsonPath);
	if (!Root.IsValid()) return nullptr;

	static TMap<FString, UWidgetBlueprint*> InProgress;
	if (UWidgetBlueprint** Existing = InProgress.Find(WidgetJsonPath)) return *Existing;

	FRefContext Ctx;
	ReadStringMap(Root, TEXT("Materials"), Ctx.Materials);
	ReadStringMap(Root, TEXT("Textures"), Ctx.Textures);
	ReadStringMap(Root, TEXT("TextureJsons"), Ctx.TextureJsons);
	ReadStringMap(Root, TEXT("TexturePackagePaths"), Ctx.TexturePackages);
	ReadStringMap(Root, TEXT("Curves"), Ctx.Curves);
	ReadStringMap(Root, TEXT("Fonts"), Ctx.Fonts);
	ReadStringMap(Root, TEXT("FontFaces"), Ctx.FontFaces);
	ReadStringMap(Root, TEXT("Widgets"), Ctx.Widgets);

	const FString Name = SanitizeAssetName(Root->GetStringField(TEXT("Name")));
	FString PkgPath;
	Root->TryGetStringField(TEXT("PackagePath"), PkgPath);
	const FString Dest = PackagePathToDestFolder(PkgPath, TEXT("/Game/UExplorer/Widgets"));
	const FString PackageName = Dest / Name;

	UWidgetBlueprint* WBP = LoadObject<UWidgetBlueprint>(nullptr, *FString::Printf(TEXT("%s.%s"), *PackageName, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!WBP)
	{
		UPackage* Package = CreatePackage(*PackageName);
		Package->FullyLoad();
		WBP = Cast<UWidgetBlueprint>(FKismetEditorUtilities::CreateBlueprint(UUserWidget::StaticClass(), Package, FName(*Name), BPTYPE_Normal,
			UWidgetBlueprint::StaticClass(), UWidgetBlueprintGeneratedClass::StaticClass()));
		if (!WBP)
		{
			UE_LOG(LogUExplorerSeqWidget, Error, TEXT("Could not create Widget Blueprint '%s'"), *PackageName);
			return nullptr;
		}
		FAssetRegistryModule::AssetCreated(WBP);
	}
	InProgress.Add(WidgetJsonPath, WBP);
	TStrongObjectPtr<UWidgetBlueprint> GuardWBP(WBP);

	// Import child Widget Blueprints first so their CompileBlueprint() calls never run while this WBP's WidgetTree is half-built.
	for (const auto& Pair : Ctx.Widgets)
	{
		if (!Pair.Value.IsEmpty())
			ResolveRef(Pair.Key, TEXT("WidgetBlueprintGeneratedClass"), Ctx);
	}

	WBP->Modify();

	const TMap<FName, FGuid> SavedGuids = WBP->WidgetVariableNameToGuidMap;
	WBP->WidgetVariableNameToGuidMap.Empty();
	WBP->GeneratedVariables.Empty();

	for (UWidgetAnimation* OldAnim : WBP->Animations)
	{
		if (OldAnim)
			OldAnim->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
	}
	WBP->Animations.Empty();

	UWidgetTree* Tree = WBP->WidgetTree;
	TArray<UWidget*> Old;
	Tree->GetAllWidgets(Old);
	for (UWidget* W : Old)
	{
		Tree->RemoveWidget(W);
		// free the name so the rebuilt widget can reuse it
		W->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
	}
	Tree->RootWidget = nullptr;

	const TSharedPtr<FJsonObject>* RootNode = nullptr;
	if (Root->TryGetObjectField(TEXT("Root"), RootNode) && RootNode)
		Tree->RootWidget = BuildWidget(Tree, *RootNode, Ctx);

	auto EnsureWidgetGuids = [&SavedGuids](UWidgetBlueprint* BP)
	{
		if (!BP) return;
		TSet<FName> ValidNames;
		if (BP->WidgetTree)
		{
			TArray<UWidget*> AllW;
			BP->WidgetTree->GetAllWidgets(AllW);
			for (UWidget* WG : AllW)
			{
				if (WG)
				{
					ValidNames.Add(WG->GetFName());
				}
			}
		}
		for (UWidgetAnimation* A : BP->Animations)
		{
			if (A)
			{
				ValidNames.Add(A->GetFName());
			}
		}

		TSet<FGuid> UsedGuids;
		for (auto It = BP->WidgetVariableNameToGuidMap.CreateIterator(); It; ++It)
		{
			if (!ValidNames.Contains(It.Key()))
			{
				It.RemoveCurrent();
				continue;
			}
			if (!It.Value().IsValid() || UsedGuids.Contains(It.Value()))
			{
				It.Value() = FGuid::NewGuid();
			}
			UsedGuids.Add(It.Value());
		}

		for (const FName& VName : ValidNames)
		{
			if (!BP->WidgetVariableNameToGuidMap.Contains(VName))
			{
				FGuid NewGuid;
				if (const FGuid* Prev = SavedGuids.Find(VName); Prev && Prev->IsValid() && !UsedGuids.Contains(*Prev))
					NewGuid = *Prev;
				else
					NewGuid = FGuid::NewGuid();
				BP->WidgetVariableNameToGuidMap.Add(VName, NewGuid);
				UsedGuids.Add(NewGuid);
			}
		}

		// Clear generated variables so WidgetBlueprintCompiler regenerates them cleanly on re-import
		BP->GeneratedVariables.Empty();
	};

	EnsureWidgetGuids(WBP);
	FKismetEditorUtilities::CompileBlueprint(WBP);

	// UserWidget defaults (ColorAndOpacity, Padding, ...) on the generated class default object
	const TSharedPtr<FJsonObject>* Defaults = nullptr;
	if (WBP->GeneratedClass && Root->TryGetObjectField(TEXT("Defaults"), Defaults) && Defaults)
	{
		if (UObject* CDO = WBP->GeneratedClass->GetDefaultObject())
		{
			ApplyProperties(CDO, *Defaults, Ctx, { TEXT("WidgetTree"), TEXT("Slot"), TEXT("bHasScriptImplementedTick"), TEXT("bHasScriptImplementedPaint") });
			CDO->MarkPackageDirty();
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* Anims = nullptr;
	if (Root->TryGetArrayField(TEXT("Animations"), Anims) && Anims && Anims->Num() > 0)
	{
		for (UWidgetAnimation* OldAnim : WBP->Animations)
		{
			if (OldAnim)
			{
				WBP->WidgetVariableNameToGuidMap.Remove(OldAnim->GetFName());
				OldAnim->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
			}
		}
		WBP->Animations.Empty();
		for (const TSharedPtr<FJsonValue>& AV : *Anims)
		{
			const FJsonObjPtr AO = AV->AsObject();
			if (!AO.IsValid()) continue;
			const FString AnimName = SanitizeObjectName(AO->GetStringField(TEXT("Name")));
			const TSharedPtr<FJsonObject>* MsObj = nullptr;
			if (!AO->TryGetObjectField(TEXT("MovieScene"), MsObj) || !MsObj || !(*MsObj).IsValid()) continue;
			const FJsonObjPtr MS = *MsObj;

			UWidgetAnimation* Anim = NewObject<UWidgetAnimation>(WBP, FName(*AnimName), RF_Transactional);
			Anim->MovieScene = NewObject<UMovieScene>(Anim, FName(TEXT("MovieScene")), RF_Transactional);
			UMovieScene* MovieScene = Anim->MovieScene;
			const FFrameRate Tick = ParseRate(MS, TEXT("TickResolution"), FFrameRate(24000, 1));
			const FFrameRate Display = ParseRate(MS, TEXT("DisplayRate"), FFrameRate(30, 1));
			MovieScene->SetTickResolutionDirectly(Tick);
			MovieScene->SetDisplayRate(Display);
			TRange<FFrameNumber> Playback;
			if (ParseFrameRange(MS, TEXT("PlaybackRange"), Playback) && Playback.HasLowerBound() && Playback.HasUpperBound())
				MovieScene->SetPlaybackRange(Playback.GetLowerBoundValue(), (Playback.GetUpperBoundValue() - Playback.GetLowerBoundValue()).Value);

			TMap<FGuid, FJsonObjPtr> ExportedBindings;
			const TSharedPtr<FJsonObject>* AnimProps = nullptr;
			if (AO->TryGetObjectField(TEXT("Properties"), AnimProps) && AnimProps && (*AnimProps).IsValid())
			{
				const TArray<TSharedPtr<FJsonValue>>* ABs = nullptr;
				if ((*AnimProps)->TryGetArrayField(TEXT("AnimationBindings"), ABs) && ABs)
				{
					for (const TSharedPtr<FJsonValue>& ABV : *ABs)
					{
						const FJsonObjPtr ABO = ABV->AsObject();
						if (!ABO.IsValid()) continue;
						FString GuidStr;
						if (ABO->TryGetStringField(TEXT("AnimationGuid"), GuidStr))
						{
							const FGuid G = ParseGuid(GuidStr);
							if (G.IsValid()) ExportedBindings.Add(G, ABO);
						}
					}
				}
			}

			TMap<FGuid, FGuid> GuidMap;
			const TArray<TSharedPtr<FJsonValue>>* Possessables = nullptr;
			if (MS->TryGetArrayField(TEXT("Possessables"), Possessables) && Possessables)
			{
				for (const TSharedPtr<FJsonValue>& PV : *Possessables)
				{
					const FJsonObjPtr P = PV->AsObject();
					if (!P.IsValid()) continue;
					const FGuid OldGuid = ParseGuid(P->GetStringField(TEXT("Guid")));
					const FString PossName = P->GetStringField(TEXT("Name"));

					FString WidgetNameStr = PossName;
					FString SlotWidgetNameStr;
					bool bIsRootWidget = false;
					if (const FJsonObjPtr* ABO = ExportedBindings.Find(OldGuid); ABO && (*ABO).IsValid())
					{
						FString WName;
						if ((*ABO)->TryGetStringField(TEXT("WidgetName"), WName) && !WName.IsEmpty() && !WName.Equals(TEXT("None"), ESearchCase::IgnoreCase))
							WidgetNameStr = WName;
						FString SName;
						if ((*ABO)->TryGetStringField(TEXT("SlotWidgetName"), SName) && !SName.IsEmpty() && !SName.Equals(TEXT("None"), ESearchCase::IgnoreCase))
							SlotWidgetNameStr = SName;
						(*ABO)->TryGetBoolField(TEXT("bIsRootWidget"), bIsRootWidget);
					}

					const FName CleanWidgetName(*SanitizeObjectName(WidgetNameStr));
					const FName CleanSlotName = SlotWidgetNameStr.IsEmpty() ? NAME_None : FName(*SanitizeObjectName(SlotWidgetNameStr));
					UWidget* TargetWidget = bIsRootWidget ? Tree->RootWidget.Get() : Tree->FindWidget(CleanWidgetName);
					if (!TargetWidget && !CleanWidgetName.IsNone())
						TargetWidget = Tree->FindWidget(FName(*SanitizeObjectName(PossName)));

					FString PossClassName;
					if (const TSharedPtr<FJsonValue> ClassV = P->TryGetField(TEXT("PossessedObjectClass")); ClassV.IsValid())
					{
						if (ClassV->Type == EJson::Object) ClassV->AsObject()->TryGetStringField(TEXT("$name"), PossClassName);
						else PossClassName = ClassV->AsString();
					}
					UClass* Cls = nullptr;
					if (CleanSlotName != NAME_None) Cls = FindClassByName(PossClassName);
					if (!Cls && TargetWidget) Cls = TargetWidget->GetClass();
					if (!Cls) Cls = FindClassByName(PossClassName);
					if (!Cls) Cls = UWidget::StaticClass();

					const FGuid NewGuid = MovieScene->AddPossessable(PossName, Cls);
					GuidMap.Add(OldGuid, NewGuid);
					FWidgetAnimationBinding Binding;
					Binding.WidgetName = CleanWidgetName;
					Binding.SlotWidgetName = CleanSlotName;
					Binding.bIsRootWidget = bIsRootWidget;
					Binding.AnimationGuid = NewGuid;
					Anim->AnimationBindings.Add(Binding);
				}
			}

			const TArray<TSharedPtr<FJsonValue>>* Bindings = nullptr;
			if (MS->TryGetArrayField(TEXT("ObjectBindings"), Bindings) && Bindings)
			{
				for (const TSharedPtr<FJsonValue>& BV : *Bindings)
				{
					const FJsonObjPtr B = BV->AsObject();
					if (!B.IsValid()) continue;
					const FGuid* NewGuid = GuidMap.Find(ParseGuid(B->GetStringField(TEXT("ObjectGuid"))));
					if (!NewGuid) continue;
					const TArray<TSharedPtr<FJsonValue>>* Tracks = nullptr;
					if (!B->TryGetArrayField(TEXT("Tracks"), Tracks) || !Tracks) continue;
					for (const TSharedPtr<FJsonValue>& TV : *Tracks)
					{
						FString TrackClass;
						const FJsonObjPtr TP = PropsOfRef(TV, &TrackClass);
						if (!TP.IsValid()) continue;
						UClass* Cls = FindClassByName(TrackClass);
						if (!Cls || !Cls->IsChildOf(UMovieSceneTrack::StaticClass())) continue;
						UMovieSceneTrack* Track = MovieScene->AddTrack(Cls, *NewGuid);
						if (!Track) continue;
						if (UMovieScenePropertyTrack* PT = Cast<UMovieScenePropertyTrack>(Track))
						{
							FString PropName, PropPath;
							const TSharedPtr<FJsonObject>* PB = nullptr;
							if (TP->TryGetObjectField(TEXT("PropertyBinding"), PB) && PB)
							{
								(*PB)->TryGetStringField(TEXT("PropertyName"), PropName);
								(*PB)->TryGetStringField(TEXT("PropertyPath"), PropPath);
							}
							if (PropName.IsEmpty()) TP->TryGetStringField(TEXT("PropertyName"), PropName);
							if (PropPath.IsEmpty()) TP->TryGetStringField(TEXT("PropertyPath"), PropPath);
							if (!PropName.IsEmpty()) PT->SetPropertyNameAndPath(FName(*PropName), PropPath.IsEmpty() ? PropName : PropPath);
						}
						if (UMovieSceneWidgetMaterialTrack* WMT = Cast<UMovieSceneWidgetMaterialTrack>(Track))
						{
							const TArray<TSharedPtr<FJsonValue>>* PathArr = nullptr;
							if (TP->TryGetArrayField(TEXT("BrushPropertyNamePath"), PathArr) && PathArr && PathArr->Num() > 0)
							{
								TArray<FName> NamePath;
								for (const TSharedPtr<FJsonValue>& PV : *PathArr)
								{
									if (PV.IsValid() && PV->Type == EJson::String)
										NamePath.Add(FName(*PV->AsString()));
								}
								if (NamePath.Num() > 0) WMT->SetBrushPropertyNamePath(MoveTemp(NamePath));
							}
						}
						if (UMovieSceneByteTrack* BT = Cast<UMovieSceneByteTrack>(Track))
						{
							const TSharedPtr<FJsonObject>* EnumObj = nullptr;
							FString EnumName;
							if (TP->TryGetObjectField(TEXT("Enum"), EnumObj) && EnumObj && (*EnumObj)->TryGetStringField(TEXT("$name"), EnumName) && !EnumName.IsEmpty())
							{
								if (UEnum* EnumAsset = FindFirstObject<UEnum>(*EnumName, EFindFirstObjectOptions::None))
									BT->SetEnum(EnumAsset);
							}
						}
						static const TSet<FString> WidgetTrackProps = { TEXT("MaterialIndex"), TEXT("bEvalNearestSection"), TEXT("DisplayName") };
						ApplyProperties(Track, TP, Ctx, {}, &WidgetTrackProps);

						const TArray<TSharedPtr<FJsonValue>>* Sections = nullptr;
						if (!TP->TryGetArrayField(TEXT("Sections"), Sections) || !Sections) continue;
						for (const TSharedPtr<FJsonValue>& SV : *Sections)
						{
							FString SectionClass;
							const FJsonObjPtr SP = PropsOfRef(SV, &SectionClass);
							if (!SP.IsValid()) continue;
							UMovieSceneSection* Section = Track->CreateNewSection();
							if (!Section) continue;
							TRange<FFrameNumber> Range;
							if (ParseFrameRange(SP, TEXT("SectionRange"), Range)) Section->SetRange(Range);
							double Row = 0;
							if (SP->TryGetNumberField(TEXT("RowIndex"), Row)) Section->SetRowIndex(static_cast<int32>(Row));
							bool bActive = true;
							if (SP->TryGetBoolField(TEXT("bIsActive"), bActive)) Section->SetIsActive(bActive);

							if (UMovieSceneParameterSection* Param = Cast<UMovieSceneParameterSection>(Section))
							{
								FillParameterSection(Param, SP);
							}
							else
							{
								TArray<FExportedChannel> Channels;
								for (const auto& Pair : SP->Values)
								{
									const FString Key(Pair.Key);
									if (Key == TEXT("SectionRange") || Key == TEXT("Easing") || Key == TEXT("EvalOptions")) continue;
									CollectChannels(Pair.Value, Channels);
								}
								FillSectionChannels(Section, Channels);
							}
							Track->AddSection(*Section);
						}
					}
				}
			}
			WBP->Animations.Add(Anim);
		}
		EnsureWidgetGuids(WBP);
		FKismetEditorUtilities::CompileBlueprint(WBP);
	}

	WBP->MarkPackageDirty();
	UEditorLoadingAndSavingUtils::SavePackages({ WBP->GetOutermost() }, false);
	InProgress.Remove(WidgetJsonPath);
	UE_LOG(LogUExplorerSeqWidget, Log, TEXT("Imported Widget Blueprint '%s' (%d animations)"), *WBP->GetPathName(), WBP->Animations.Num());
	return WBP;
}

// ====================================================================== Fonts & FontFaces

namespace UExplorerSeqWidget
{
	static EFontHinting ParseFontHinting(const FString& S)
	{
		if (S.Contains(TEXT("AutoLight"))) return EFontHinting::AutoLight;
		if (S.Contains(TEXT("Auto"))) return EFontHinting::Auto;
		if (S.Contains(TEXT("Monochrome"))) return EFontHinting::Monochrome;
		if (S.Contains(TEXT("None"))) return EFontHinting::None;
		return EFontHinting::Default;
	}

	static EFontLoadingPolicy ParseFontLoadingPolicy(const FString& S)
	{
		if (S.Contains(TEXT("Inline"))) return EFontLoadingPolicy::Inline;
		// Avoid streaming from a non-existent cooked .ufont path inside editor assets.
		return EFontLoadingPolicy::LazyLoad;
	}

	static EFontLayoutMethod ParseFontLayoutMethod(const FString& S)
	{
		if (S.Contains(TEXT("BoundingBox"))) return EFontLayoutMethod::BoundingBox;
		return EFontLayoutMethod::Metrics;
	}

	static TRangeBound<int32> ParseInt32Bound(const TSharedPtr<FJsonObject>* B)
	{
		if (!B || !B->IsValid()) return TRangeBound<int32>::Open();
		FString Type;
		(*B)->TryGetStringField(TEXT("Type"), Type);
		double Val = 0.0;
		(*B)->TryGetNumberField(TEXT("Value"), Val);
		const int32 IntVal = static_cast<int32>(FMath::RoundToDouble(Val));
		if (Type.Contains(TEXT("Open"))) return TRangeBound<int32>::Open();
		if (Type.Contains(TEXT("Exclusive"))) return TRangeBound<int32>::Exclusive(IntVal);
		return TRangeBound<int32>::Inclusive(IntVal);
	}
}

UFontFace* FUExplorerAssetImporter::ImportFontFaceFromJson(const FString& FontFaceJsonPath)
{
	const FJsonObjPtr Root = LoadJsonObjectFromFile(FontFaceJsonPath);
	if (!Root.IsValid()) return nullptr;

	const FString Name = Root->GetStringField(TEXT("Name"));
	FString PkgPath, FontFilePath;
	Root->TryGetStringField(TEXT("PackagePath"), PkgPath);
	Root->TryGetStringField(TEXT("FontFile"), FontFilePath);

	TArray<uint8> FontBytes;
	if (FontFilePath.IsEmpty() || !FFileHelper::LoadFileToArray(FontBytes, *FontFilePath) || FontBytes.Num() == 0)
	{
		UE_LOG(LogUExplorerSeqWidget, Warning, TEXT("FontFace '%s': could not load font file '%s'"), *Name, *FontFilePath);
		return nullptr;
	}

	UFontFace* Face = Cast<UFontFace>(CreateAssetObject(UFontFace::StaticClass(), PkgPath, Name, TEXT("/Game/UExplorer/Fonts")));
	if (!Face)
	{
		UE_LOG(LogUExplorerSeqWidget, Error, TEXT("Could not create FontFace '%s'"), *Name);
		return nullptr;
	}

	FString HintStr, PolicyStr, LayoutStr;
	Root->TryGetStringField(TEXT("Hinting"), HintStr);
	Root->TryGetStringField(TEXT("LoadingPolicy"), PolicyStr);
	Root->TryGetStringField(TEXT("LayoutMethod"), LayoutStr);

	Face->Modify();
	if (Face->FontFaceData->HasData())
		Face->FontFaceData = FFontFaceData::MakeFontFaceData();
	Face->InitializeFromBulkData(FontFilePath, ParseFontHinting(HintStr), FontBytes.GetData(), FontBytes.Num());
	Face->LoadingPolicy = ParseFontLoadingPolicy(PolicyStr);
	Face->LayoutMethod = ParseFontLayoutMethod(LayoutStr);

	bool bAsc = false, bDesc = false;
	double AscVal = 0.0, DescVal = 0.0, StrikePct = 60.0;
	if (Root->TryGetBoolField(TEXT("bIsAscendOverridden"), bAsc)) Face->bIsAscendOverridden = bAsc;
	if (Root->TryGetNumberField(TEXT("AscendOverriddenValue"), AscVal)) Face->AscendOverriddenValue = static_cast<int32>(AscVal);
	if (Root->TryGetBoolField(TEXT("bIsDescendOverridden"), bDesc)) Face->bIsDescendOverridden = bDesc;
	if (Root->TryGetNumberField(TEXT("DescendOverriddenValue"), DescVal)) Face->DescendOverriddenValue = static_cast<int32>(DescVal);
	if (Root->TryGetNumberField(TEXT("StrikeBrushHeightPercentage"), StrikePct)) Face->StrikeBrushHeightPercentage = static_cast<int32>(StrikePct);

	Face->MarkPackageDirty();
	UEditorLoadingAndSavingUtils::SavePackages({ Face->GetOutermost() }, false);
	UE_LOG(LogUExplorerSeqWidget, Log, TEXT("Imported FontFace '%s' (%d bytes)"), *Face->GetPathName(), FontBytes.Num());
	return Face;
}

UFont* FUExplorerAssetImporter::ImportFontFromJson(const FString& FontJsonPath)
{
	const FJsonObjPtr Root = LoadJsonObjectFromFile(FontJsonPath);
	if (!Root.IsValid()) return nullptr;

	static TMap<FString, UFont*> InProgress;
	if (UFont** Existing = InProgress.Find(FontJsonPath)) return *Existing;

	const FString Name = Root->GetStringField(TEXT("Name"));
	FString PkgPath;
	Root->TryGetStringField(TEXT("PackagePath"), PkgPath);

	UFont* Font = Cast<UFont>(CreateAssetObject(UFont::StaticClass(), PkgPath, Name, TEXT("/Game/UExplorer/Fonts")));
	if (!Font)
	{
		UE_LOG(LogUExplorerSeqWidget, Error, TEXT("Could not create Font '%s'"), *Name);
		return nullptr;
	}
	InProgress.Add(FontJsonPath, Font);
	TStrongObjectPtr<UFont> GuardFont(Font);

	TMap<FString, UFontFace*> LoadedFaces;
	const TSharedPtr<FJsonObject>* FaceMap = nullptr;
	if (Root->TryGetObjectField(TEXT("FontFaces"), FaceMap) && FaceMap && (*FaceMap).IsValid())
	{
		for (const auto& Pair : (*FaceMap)->Values)
		{
			if (!Pair.Value.IsValid() || Pair.Value->Type != EJson::String) continue;
			const FString FaceJson = Pair.Value->AsString();
			if (UFontFace* FF = ImportFontFaceFromJson(FaceJson))
				LoadedFaces.Add(FString(Pair.Key), FF);
		}
	}

	auto FillTypeface = [&LoadedFaces](FTypeface& Dst, const TArray<TSharedPtr<FJsonValue>>* Entries)
	{
		if (!Entries) return;
		for (const TSharedPtr<FJsonValue>& EV : *Entries)
		{
			if (!EV.IsValid() || EV->Type != EJson::Object) continue;
			const FJsonObjPtr EO = EV->AsObject();
			FString EntryName, FaceRef;
			EO->TryGetStringField(TEXT("Name"), EntryName);
			EO->TryGetStringField(TEXT("FontFace"), FaceRef);
			double SubIdx = 0.0;
			EO->TryGetNumberField(TEXT("SubFaceIndex"), SubIdx);

			UFontFace* const* FoundFace = FaceRef.IsEmpty() ? nullptr : LoadedFaces.Find(FaceRef);
			if (!FoundFace || !*FoundFace) continue;

			FTypefaceEntry Entry{ FName(*EntryName) };
			Entry.Font = FFontData(*FoundFace, static_cast<int32>(SubIdx));
			Dst.Fonts.Add(MoveTemp(Entry));
		}
	};

	Font->Modify();
	Font->FontCacheType = EFontCacheType::Runtime;
#if !UE_VERSION_OLDER_THAN(5, 7, 0)
	Font->RuntimeFontSource = ERuntimeFontSource::Asset;
#endif

	double LegacySize = 16.0, Scale = 1.0;
	if (Root->TryGetNumberField(TEXT("LegacyFontSize"), LegacySize) && LegacySize >= 1.0)
		Font->LegacyFontSize = static_cast<int32>(LegacySize);
	FString LegacyName;
	if (Root->TryGetStringField(TEXT("LegacyFontName"), LegacyName) && !LegacyName.IsEmpty() && !LegacyName.Equals(TEXT("None"), ESearchCase::IgnoreCase))
		Font->LegacyFontName = FName(*LegacyName);
	if (Root->TryGetNumberField(TEXT("ScalingFactor"), Scale) && Scale > 0.0)
		Font->ScalingFactor = static_cast<float>(Scale);

#if UE_VERSION_OLDER_THAN(5, 7, 0)
	FCompositeFont& CF = Font->CompositeFont;
#else
	FCompositeFont& CF = Font->GetMutableInternalCompositeFont();
#endif
	CF.DefaultTypeface.Fonts.Empty();
	CF.FallbackTypeface.Typeface.Fonts.Empty();
	CF.SubTypefaces.Empty();

	bool bEnableAscDesc = true;
	if (Root->TryGetBoolField(TEXT("bEnableAscentDescentOverride"), bEnableAscDesc))
		CF.bEnableAscentDescentOverride = bEnableAscDesc;

	const TArray<TSharedPtr<FJsonValue>>* DefaultArr = nullptr;
	if (Root->TryGetArrayField(TEXT("DefaultTypeface"), DefaultArr) && DefaultArr)
		FillTypeface(CF.DefaultTypeface, DefaultArr);

	const TSharedPtr<FJsonObject>* FallbackObj = nullptr;
	if (Root->TryGetObjectField(TEXT("FallbackTypeface"), FallbackObj) && FallbackObj && (*FallbackObj).IsValid())
	{
		double FbScale = 1.0;
		if ((*FallbackObj)->TryGetNumberField(TEXT("ScalingFactor"), FbScale) && FbScale > 0.0)
			CF.FallbackTypeface.ScalingFactor = static_cast<float>(FbScale);
		const TArray<TSharedPtr<FJsonValue>>* FbFonts = nullptr;
		if ((*FallbackObj)->TryGetArrayField(TEXT("Fonts"), FbFonts) && FbFonts)
			FillTypeface(CF.FallbackTypeface.Typeface, FbFonts);
	}

	const TArray<TSharedPtr<FJsonValue>>* SubsArr = nullptr;
	if (Root->TryGetArrayField(TEXT("SubTypefaces"), SubsArr) && SubsArr)
	{
		for (const TSharedPtr<FJsonValue>& SV : *SubsArr)
		{
			if (!SV.IsValid() || SV->Type != EJson::Object) continue;
			const FJsonObjPtr SO = SV->AsObject();
			FCompositeSubFont Sub;
			double SubScale = 1.0;
			if (SO->TryGetNumberField(TEXT("ScalingFactor"), SubScale) && SubScale > 0.0)
				Sub.ScalingFactor = static_cast<float>(SubScale);
			SO->TryGetStringField(TEXT("Cultures"), Sub.Cultures);
#if WITH_EDITORONLY_DATA
			FString EdName;
			if (SO->TryGetStringField(TEXT("EditorName"), EdName) && !EdName.IsEmpty() && !EdName.Equals(TEXT("None"), ESearchCase::IgnoreCase))
				Sub.EditorName = FName(*EdName);
#endif
			const TArray<TSharedPtr<FJsonValue>>* Ranges = nullptr;
			if (SO->TryGetArrayField(TEXT("CharacterRanges"), Ranges) && Ranges)
			{
				for (const TSharedPtr<FJsonValue>& RV : *Ranges)
				{
					if (!RV.IsValid() || RV->Type != EJson::Object) continue;
					const FJsonObjPtr RO = RV->AsObject();
					const TSharedPtr<FJsonObject>* Lo = nullptr;
					const TSharedPtr<FJsonObject>* Hi = nullptr;
					RO->TryGetObjectField(TEXT("LowerBound"), Lo);
					RO->TryGetObjectField(TEXT("UpperBound"), Hi);
					Sub.CharacterRanges.Add(FInt32Range(ParseInt32Bound(Lo), ParseInt32Bound(Hi)));
				}
			}
			const TArray<TSharedPtr<FJsonValue>>* SubFonts = nullptr;
			if (SO->TryGetArrayField(TEXT("Fonts"), SubFonts) && SubFonts)
				FillTypeface(Sub.Typeface, SubFonts);
			if (Sub.Typeface.Fonts.Num() > 0)
				CF.SubTypefaces.Add(MoveTemp(Sub));
		}
	}

#if WITH_EDITORONLY_DATA
	CF.MakeDirty();
#endif
	Font->MarkPackageDirty();
	UEditorLoadingAndSavingUtils::SavePackages({ Font->GetOutermost() }, false);
	InProgress.Remove(FontJsonPath);
	UE_LOG(LogUExplorerSeqWidget, Log, TEXT("Imported Font '%s' (default=%d, fallback=%d, sub=%d, faces=%d)"),
		*Font->GetPathName(), CF.DefaultTypeface.Fonts.Num(), CF.FallbackTypeface.Typeface.Fonts.Num(), CF.SubTypefaces.Num(), LoadedFaces.Num());
	return Font;
}

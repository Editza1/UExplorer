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
#include "Materials/MaterialInterface.h"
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
#include "Tracks/MovieSceneCameraCutTrack.h"
#include "Sections/MovieSceneCameraCutSection.h"
#include "Sections/MovieSceneParameterSection.h"

#include "WidgetBlueprint.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Components/Widget.h"
#include "Components/PanelWidget.h"
#include "Components/PanelSlot.h"
#include "Components/Overlay.h"
#include "Components/Visual.h"
#include "Animation/WidgetAnimation.h"
#include "Kismet2/KismetEditorUtilities.h"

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
		TMap<FString, FString> TexturePackages; // pak path -> texture package path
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
	ReadStringMap(Root, TEXT("TexturePackagePaths"), Ctx.TexturePackages);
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
				const TArray<TSharedPtr<FJsonValue>>* Scalars = nullptr;
				if (SP->TryGetArrayField(TEXT("ScalarParameterNamesAndCurves"), Scalars) && Scalars)
					for (const TSharedPtr<FJsonValue>& E : *Scalars)
					{
						const FJsonObjPtr EO = E->AsObject();
						FString PName = EO->GetStringField(TEXT("ParameterName"));
						const TSharedPtr<FJsonObject>* Curve = nullptr;
						FExportedChannel Ch;
						if (EO->TryGetObjectField(TEXT("ParameterCurve"), Curve) && Curve && ParseChannel(*Curve, Ch))
							for (const FExportedKey& K : Ch.Keys) Param->AddScalarParameterKey(FName(*PName), FFrameNumber(K.Frame), static_cast<float>(K.Value));
					}
				const TArray<TSharedPtr<FJsonValue>>* Colors = nullptr;
				if (SP->TryGetArrayField(TEXT("ColorParameterNamesAndCurves"), Colors) && Colors)
					for (const TSharedPtr<FJsonValue>& E : *Colors)
					{
						const FJsonObjPtr EO = E->AsObject();
						FString PName = EO->GetStringField(TEXT("ParameterName"));
						FExportedChannel R, G, B, A;
						auto Get = [&](const TCHAR* F, FExportedChannel& Out) { const TSharedPtr<FJsonObject>* C = nullptr; if (EO->TryGetObjectField(F, C) && C) ParseChannel(*C, Out); };
						Get(TEXT("RedCurve"), R); Get(TEXT("GreenCurve"), G); Get(TEXT("BlueCurve"), B); Get(TEXT("AlphaCurve"), A);
						for (int32 k = 0; k < R.Keys.Num(); ++k)
						{
							const FLinearColor Col(static_cast<float>(R.Keys[k].Value),
								static_cast<float>(G.Keys.IsValidIndex(k) ? G.Keys[k].Value : 0.0),
								static_cast<float>(B.Keys.IsValidIndex(k) ? B.Keys[k].Value : 0.0),
								static_cast<float>(A.Keys.IsValidIndex(k) ? A.Keys[k].Value : 1.0));
							Param->AddColorParameterKey(FName(*PName), FFrameNumber(R.Keys[k].Frame), Col);
						}
					}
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
	InProgress.Remove(SequenceJsonPath);
	UE_LOG(LogUExplorerSeqWidget, Log, TEXT("Imported Level Sequence '%s' (%d bindings, tick %d/%d)"), *Sequence->GetName(), GuidMap.Num(), Tick.Numerator, Tick.Denominator);
	return Sequence;
}

// ====================================================================== Widget Blueprint

namespace UExplorerSeqWidget
{
	static const TSet<FString> WidgetPropSkip = { TEXT("Slot"), TEXT("Slots"), TEXT("WidgetTree"), TEXT("Font") };

	static void ApplyFont(UWidget* W, const FJsonObjPtr& Props, FRefContext& Ctx)
	{
		// FSlateFontInfo: keep size / typeface / spacing / outline; the font asset itself is engine content or not exported
		const TSharedPtr<FJsonObject>* Font = nullptr;
		if (!Props->TryGetObjectField(TEXT("Font"), Font) || !Font) return;
		FProperty* Prop = W->GetClass()->FindPropertyByName(TEXT("Font"));
		if (!Prop) return;
		TSharedPtr<FJsonObject> Copy = MakeShared<FJsonObject>(**Font);
		FString FontRef;
		const TSharedPtr<FJsonObject>* FO = nullptr;
		if (Copy->TryGetObjectField(TEXT("FontObject"), FO) && FO && (*FO)->TryGetStringField(TEXT("$ref"), FontRef) && !FontRef.StartsWith(TEXT("/Engine/")))
			Copy->RemoveField(TEXT("FontObject"));
		Copy->RemoveField(TEXT("FontMaterial"));
		bool bOk = false;
		const FString Text = ToImportText(MakeShared<FJsonValueObject>(Copy), Ctx, bOk);
		if (bOk) Prop->ImportText_Direct(*Text, Prop->ContainerPtrToValuePtr<void>(W), W, PPF_None);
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
			UE_LOG(LogUExplorerSeqWidget, Warning, TEXT("Widget '%s': class '%s' not usable here, replaced by an Overlay"), *Name, *ClassName);
			Cls = UOverlay::StaticClass();
		}
		// widget names must be unique inside the tree; reusing a live name would replace (and free) that widget
		FName WidgetName = FName(*SanitizeObjectName(Name));
		if (WidgetName.IsNone() || StaticFindObjectFast(nullptr, Tree, WidgetName) != nullptr)
			WidgetName = MakeUniqueObjectName(Tree, Cls, WidgetName.IsNone() ? FName(*Cls->GetName()) : WidgetName);
		UWidget* W = Tree->ConstructWidget<UWidget>(Cls, WidgetName);
		if (!IsValid(W)) return nullptr;

		const TSharedPtr<FJsonObject>* Props = nullptr;
		if (Node->TryGetObjectField(TEXT("Properties"), Props) && Props)
		{
			ApplyProperties(W, *Props, Ctx, WidgetPropSkip);
			ApplyFont(W, *Props, Ctx);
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
					if (!Panel->CanAddMoreChildren())
					{
						UE_LOG(LogUExplorerSeqWidget, Warning, TEXT("'%s' (%s) takes a single child; extra child skipped"), *Panel->GetName(), *Panel->GetClass()->GetName());
						break;
					}
					UWidget* Child = BuildWidget(Tree, CO, Ctx, Depth + 1);
					if (!IsValid(Child) || Child == Panel) continue;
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
	ReadStringMap(Root, TEXT("TexturePackagePaths"), Ctx.TexturePackages);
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
	WBP->Modify();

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
		UE_LOG(LogUExplorerSeqWidget, Warning, TEXT("Widget '%s' has %d animations: widget animation import is not implemented yet"), *Name, Anims->Num());

	WBP->MarkPackageDirty();
	InProgress.Remove(WidgetJsonPath);
	UE_LOG(LogUExplorerSeqWidget, Log, TEXT("Imported Widget Blueprint '%s'"), *WBP->GetPathName());
	return WBP;
}

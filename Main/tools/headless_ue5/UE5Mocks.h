#pragma once
#include "CoreMinimal.h"

// ---- Enums ----
enum EBlendMode { BLEND_Opaque, BLEND_Masked, BLEND_Translucent, BLEND_Additive, BLEND_Modulate };
enum EMaterialShadingModel { MSM_Unlit, MSM_DefaultLit, MSM_Subsurface, MSM_PreintegratedSkin, MSM_ClearCoat, MSM_SubsurfaceProfile, MSM_TwoSidedFoliage };
enum EMaterialProperty {
    MP_BaseColor, MP_Metallic, MP_Specular, MP_Roughness, MP_Normal, MP_EmissiveColor,
    MP_Opacity, MP_OpacityMask, MP_WorldPositionOffset, MP_AmbientOcclusion, MP_MAX
};
enum EMaterialSamplerType {
    SAMPLERTYPE_Color, SAMPLERTYPE_Grayscale, SAMPLERTYPE_Alpha, SAMPLERTYPE_Normal,
    SAMPLERTYPE_Masks, SAMPLERTYPE_LinearColor, SAMPLERTYPE_LinearGrayscale
};
enum ETextureCompressionSettings { TC_Default, TC_Normalmap, TC_Masks };
enum EPositionOrigin { EPos_AbsoluteWorldPosition };

// ---- JSON Parser ----
class FJsonObject;
class FJsonValue {
public:
    enum EType { Null, Bool, Number, String, Array, Object };
    EType Type = Null;
    bool BoolVal = false;
    double NumVal = 0.0;
    FString StrVal;
    TArray<TSharedPtr<FJsonValue>> ArrVal;
    TSharedPtr<FJsonObject> ObjVal;

    double AsNumber() const { return NumVal; }
    bool AsBool() const { return BoolVal; }
    FString AsString() const { return StrVal; }
    const TArray<TSharedPtr<FJsonValue>>& AsArray() const { return ArrVal; }
    bool TryGetArray(const TArray<TSharedPtr<FJsonValue>>*& Out) const {
        if (Type == Array) { Out = &ArrVal; return true; }
        return false;
    }
    TSharedPtr<FJsonObject> AsObject() const { return ObjVal; }
};

class FJsonObject {
public:
    TMap<FString, TSharedPtr<FJsonValue>> Values;

    bool HasField(const FString& K) const { return Values.Contains(K); }
    FString GetStringField(const FString& K) const {
        if (const auto* p = Values.Find(K)) return (*p)->StrVal;
        return FString();
    }
    double GetNumberField(const FString& K) const {
        if (const auto* p = Values.Find(K)) return (*p)->NumVal;
        return 0.0;
    }
    bool TryGetStringField(const FString& K, FString& Out) const {
        if (const auto* p = Values.Find(K)) if ((*p)->Type == FJsonValue::String) { Out = (*p)->StrVal; return true; }
        return false;
    }
    bool TryGetNumberField(const FString& K, double& Out) const {
        if (const auto* p = Values.Find(K)) if ((*p)->Type == FJsonValue::Number) { Out = (*p)->NumVal; return true; }
        return false;
    }
    bool TryGetNumberField(const FString& K, int32& Out) const {
        if (const auto* p = Values.Find(K)) if ((*p)->Type == FJsonValue::Number) { Out = (int32)(*p)->NumVal; return true; }
        return false;
    }
    bool TryGetBoolField(const FString& K, bool& Out) const {
        if (const auto* p = Values.Find(K)) if ((*p)->Type == FJsonValue::Bool) { Out = (*p)->BoolVal; return true; }
        return false;
    }
    bool TryGetArrayField(const FString& K, const TArray<TSharedPtr<FJsonValue>>*& Out) const {
        if (const auto* p = Values.Find(K)) if ((*p)->Type == FJsonValue::Array) { Out = &(*p)->ArrVal; return true; }
        return false;
    }
    bool TryGetObjectField(const FString& K, const TSharedPtr<FJsonObject>*& Out) const {
        if (const auto* p = Values.Find(K)) if ((*p)->Type == FJsonValue::Object) { Out = &(*p)->ObjVal; return true; }
        return false;
    }
    TSharedPtr<FJsonObject> GetObjectField(const FString& K) const {
        if (const auto* p = Values.Find(K)) return (*p)->ObjVal;
        return nullptr;
    }
};

class TJsonReaderFactory_Reader {
public:
    std::wstring Src;
    size_t Pos = 0;
    void SkipWs() { while (Pos < Src.size() && std::iswspace(Src[Pos])) ++Pos; }
    FString ParseStr() {
        ++Pos; // '"'
        std::wstring Out;
        while (Pos < Src.size() && Src[Pos] != L'"') {
            if (Src[Pos] == L'\\' && Pos + 1 < Src.size()) {
                ++Pos;
                wchar_t c = Src[Pos++];
                if (c == L'n') Out.push_back(L'\n');
                else if (c == L'r') Out.push_back(L'\r');
                else if (c == L't') Out.push_back(L'\t');
                else Out.push_back(c);
            } else Out.push_back(Src[Pos++]);
        }
        if (Pos < Src.size()) ++Pos;
        return FString(std::move(Out));
    }
    TSharedPtr<FJsonValue> ParseVal() {
        SkipWs();
        auto V = MakeShared<FJsonValue>();
        if (Pos >= Src.size()) return V;
        wchar_t c = Src[Pos];
        if (c == L'"') { V->Type = FJsonValue::String; V->StrVal = ParseStr(); return V; }
        if (c == L'{') {
            V->Type = FJsonValue::Object; V->ObjVal = MakeShared<FJsonObject>();
            ++Pos; SkipWs();
            if (Pos < Src.size() && Src[Pos] == L'}') { ++Pos; return V; }
            while (Pos < Src.size()) {
                SkipWs();
                FString Key = ParseStr();
                SkipWs(); if (Pos < Src.size() && Src[Pos] == L':') ++Pos;
                V->ObjVal->Values.Add(Key, ParseVal());
                SkipWs();
                if (Pos < Src.size() && Src[Pos] == L',') { ++Pos; continue; }
                if (Pos < Src.size() && Src[Pos] == L'}') { ++Pos; break; }
                break;
            }
            return V;
        }
        if (c == L'[') {
            V->Type = FJsonValue::Array;
            ++Pos; SkipWs();
            if (Pos < Src.size() && Src[Pos] == L']') { ++Pos; return V; }
            while (Pos < Src.size()) {
                V->ArrVal.Add(ParseVal());
                SkipWs();
                if (Pos < Src.size() && Src[Pos] == L',') { ++Pos; continue; }
                if (Pos < Src.size() && Src[Pos] == L']') { ++Pos; break; }
                break;
            }
            return V;
        }
        if (Src.compare(Pos, 4, L"true") == 0) { Pos += 4; V->Type = FJsonValue::Bool; V->BoolVal = true; return V; }
        if (Src.compare(Pos, 5, L"false") == 0) { Pos += 5; V->Type = FJsonValue::Bool; V->BoolVal = false; return V; }
        if (Src.compare(Pos, 4, L"null") == 0) { Pos += 4; V->Type = FJsonValue::Null; return V; }
        size_t endp = Pos;
        while (endp < Src.size() && (std::iswdigit(Src[endp]) || Src[endp] == L'-' || Src[endp] == L'+' || Src[endp] == L'.' || Src[endp] == L'e' || Src[endp] == L'E')) ++endp;
        V->Type = FJsonValue::Number;
        V->NumVal = std::wcstod(Src.substr(Pos, endp - Pos).c_str(), nullptr);
        Pos = endp;
        return V;
    }
};
template<typename CharT = wchar_t>
struct TJsonReaderFactory {
    static TSharedPtr<TJsonReaderFactory_Reader> Create(const FString& S) {
        auto R = MakeShared<TJsonReaderFactory_Reader>();
        R->Src = S.Data;
        return R;
    }
};
template<typename T> using TJsonReader = TJsonReaderFactory_Reader;
struct FJsonSerializer {
    static bool Deserialize(const TSharedPtr<TJsonReaderFactory_Reader>& Reader, TSharedPtr<FJsonObject>& OutObj) {
        if (!Reader) return false;
        auto V = Reader->ParseVal();
        if (V && V->Type == FJsonValue::Object) { OutObj = V->ObjVal; return true; }
        return false;
    }
};

// ---- File Helpers ----
struct FFileHelper {
    static bool LoadFileToString(FString& Out, const wchar_t* Path) {
        std::ifstream f(Path, std::ios::binary);
        if (!f) return false;
        std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        Out.Data.assign(bytes.begin(), bytes.end());
        return true;
    }
    static bool SaveStringToFile(const FString& Str, const wchar_t* Path) {
        std::ofstream f(Path, std::ios::binary);
        if (!f) return false;
        std::string bytes(Str.Data.begin(), Str.Data.end());
        f.write(bytes.data(), bytes.size());
        return true;
    }
};
struct FPaths {
    static FString GetPath(const FString& P) {
        int32 idx = INDEX_NONE;
        FString N = P.Replace(TEXT("\\"), TEXT("/"));
        if (N.FindLastChar(L'/', idx)) return N.Left(idx);
        return FString();
    }
    static FString Combine(const FString& A, const FString& B) { return A + TEXT("/") + B; }
    static bool FileExists(const FString& P) {
        std::ifstream f(*P); return (bool)f;
    }
    static FString ProjectSavedDir() { return TEXT("."); }
};
struct IFileManager {
    static IFileManager& Get() { static IFileManager Inst; return Inst; }
    void MakeDirectory(const wchar_t*, bool = false) {}
};

// ---- Assets ----
class UTexture2D : public UObject {
public:
    FString Name;
    bool SRGB = true;
    ETextureCompressionSettings CompressionSettings = TC_Default;
    const wchar_t* GetClassName() const override { return L"UTexture2D"; }
};
struct FCollectionScalarParameter { FName ParameterName; float DefaultValue = 0.0f; FGuid Id; };
struct FCollectionVectorParameter { FName ParameterName; FLinearColor DefaultValue; FGuid Id; };
class UMaterialParameterCollection : public UObject {
public:
    FString Name;
    TArray<FCollectionScalarParameter> ScalarParameters;
    TArray<FCollectionVectorParameter> VectorParameters;
    const wchar_t* GetClassName() const override { return L"UMaterialParameterCollection"; }
};

// ---- Material Expressions ----
struct FExprInputLink {
    class UMaterialExpression* Src = nullptr;
    FString SrcPin;
    FString DstPin;
};

struct FExpressionOutput { FName OutputName; };

class UMaterialExpression : public UObject {
public:
    int32 Id = 0;
    int32 MaterialExpressionEditorX = 0;
    int32 MaterialExpressionEditorY = 0;
    TArray<FExprInputLink> Inputs;
    const TArray<FExpressionOutput>& GetOutputs() const {
        static TArray<FExpressionOutput> Dummy;
        return Dummy;
    }
    void ConnectInput(const FString& DstPin, UMaterialExpression* Src, const FString& SrcPin) {
        for (auto& L : Inputs) {
            if (L.DstPin.Equals(DstPin, ESearchCase::IgnoreCase)) { L.Src = Src; L.SrcPin = SrcPin; return; }
        }
        Inputs.Add({Src, SrcPin, DstPin});
    }
    const FExprInputLink* FindInput(const FString& Pin) const {
        for (const auto& L : Inputs) if (L.DstPin.Equals(Pin, ESearchCase::IgnoreCase)) return &L;
        return nullptr;
    }
    const FExprInputLink* FindFirstInput() const { return Inputs.Num() > 0 ? &Inputs[0] : nullptr; }
};

#define DECL_EXPR(Name, Body) \
class Name : public UMaterialExpression { \
public: \
    static UObject* StaticClass() { static Name Prototype; return &Prototype; } \
    virtual UMaterialExpression* Clone() const { return new Name(); } \
    const wchar_t* GetClassName() const override { return TEXT(#Name); } \
    Body \
};

struct FExpressionInput {
    UMaterialExpression* Expression = nullptr;
    void Connect(int32, UMaterialExpression* E) { Expression = E; }
};

DECL_EXPR(UMaterialExpressionAdd, float ConstA = 0.0f; float ConstB = 1.0f;)
DECL_EXPR(UMaterialExpressionSubtract, float ConstA = 1.0f; float ConstB = 1.0f;)
DECL_EXPR(UMaterialExpressionMultiply, float ConstA = 0.0f; float ConstB = 1.0f;)
DECL_EXPR(UMaterialExpressionDivide, float ConstA = 1.0f; float ConstB = 2.0f;)
DECL_EXPR(UMaterialExpressionPower, float ConstExponent = 2.0f;)
DECL_EXPR(UMaterialExpressionSquareRoot, )
DECL_EXPR(UMaterialExpressionDotProduct, )
DECL_EXPR(UMaterialExpressionMin, float ConstA = 0.0f; float ConstB = 1.0f;)
DECL_EXPR(UMaterialExpressionMax, float ConstA = 0.0f; float ConstB = 1.0f;)
DECL_EXPR(UMaterialExpressionIf, float ConstB = 0.0f; float ConstAEqualsB = 0.0f; FExpressionInput A; FExpressionInput B; FExpressionInput AGreaterThanB; FExpressionInput AEqualsB; FExpressionInput ALessThanB;)
DECL_EXPR(UMaterialExpressionSaturate, )
DECL_EXPR(UMaterialExpressionAbs, )
DECL_EXPR(UMaterialExpressionOneMinus, )
DECL_EXPR(UMaterialExpressionFrac, )
DECL_EXPR(UMaterialExpressionFloor, )
DECL_EXPR(UMaterialExpressionCeil, )
DECL_EXPR(UMaterialExpressionRound, )
DECL_EXPR(UMaterialExpressionLinearInterpolate, float ConstA = 0.0f; float ConstB = 1.0f; float ConstAlpha = 0.5f;)
DECL_EXPR(UMaterialExpressionSine, float Period = 1.0f;)
DECL_EXPR(UMaterialExpressionCosine, float Period = 1.0f;)
DECL_EXPR(UMaterialExpressionConstant, float R = 0.0f;)
DECL_EXPR(UMaterialExpressionConstant2Vector, float R = 0.0f; float G = 0.0f;)
DECL_EXPR(UMaterialExpressionConstant3Vector, FLinearColor Constant;)
DECL_EXPR(UMaterialExpressionConstant4Vector, FLinearColor Constant;)
DECL_EXPR(UMaterialExpressionScalarParameter, FName ParameterName; float DefaultValue = 0.0f;)
DECL_EXPR(UMaterialExpressionVectorParameter, FName ParameterName; FLinearColor DefaultValue;)
DECL_EXPR(UMaterialExpressionCollectionParameter, UMaterialParameterCollection* Collection = nullptr; FName ParameterName; FGuid ParameterId;)
DECL_EXPR(UMaterialExpressionTextureBase, UTexture2D* Texture = nullptr; EMaterialSamplerType SamplerType = SAMPLERTYPE_Color;)
class UMaterialExpressionTextureSampleParameter2D : public UMaterialExpressionTextureBase {
public:
    FName ParameterName;
    static UObject* StaticClass() { static UMaterialExpressionTextureSampleParameter2D P; return &P; }
    const wchar_t* GetClassName() const override { return L"UMaterialExpressionTextureSampleParameter2D"; }
    void AutoSetSampleType() {
        if (!Texture) return;
        if (Texture->CompressionSettings == TC_Normalmap) SamplerType = SAMPLERTYPE_Normal;
        else if (Texture->CompressionSettings == TC_Masks) SamplerType = SAMPLERTYPE_Masks;
        else if (!Texture->SRGB) SamplerType = SAMPLERTYPE_LinearColor;
        else SamplerType = SAMPLERTYPE_Color;
    }
};
DECL_EXPR(UMaterialExpressionTextureCoordinate, int32 CoordinateIndex = 0;)
DECL_EXPR(UMaterialExpressionComponentMask, uint32 R = 0; uint32 G = 0; uint32 B = 0; uint32 A = 0;)
DECL_EXPR(UMaterialExpressionAppendVector, )
DECL_EXPR(UMaterialExpressionParticleColor, )
DECL_EXPR(UMaterialExpressionDynamicParameter, int32 ParameterIndex = 0; FLinearColor DefaultValue = FLinearColor(1,1,1,1);)
DECL_EXPR(UMaterialExpressionTime, )
enum EMaterialVectorCoordTransformSource { TRANSFORMSOURCE_Tangent = 0, TRANSFORMSOURCE_Local = 1, TRANSFORMSOURCE_World = 2, TRANSFORMSOURCE_View = 3, TRANSFORMSOURCE_Camera = 4 };
enum EMaterialVectorCoordTransform { TRANSFORM_Tangent = 0, TRANSFORM_Local = 1, TRANSFORM_World = 2, TRANSFORM_View = 3, TRANSFORM_Camera = 4 };
DECL_EXPR(UMaterialExpressionTransform, int32 TransformSourceType = TRANSFORMSOURCE_Tangent; int32 TransformType = TRANSFORM_World;)
DECL_EXPR(UMaterialExpressionVertexColor, )
DECL_EXPR(UMaterialExpressionVertexNormalWS, )
DECL_EXPR(UMaterialExpressionVertexTangentWS, )
DECL_EXPR(UMaterialExpressionTwoSidedSign, )
DECL_EXPR(UMaterialExpressionLogarithm2, )
DECL_EXPR(UMaterialExpressionWorldPosition, EPositionOrigin WorldPositionOriginType = EPos_AbsoluteWorldPosition;)
DECL_EXPR(UMaterialExpressionObjectPositionWS, )
DECL_EXPR(UMaterialExpressionObjectRadius, )
DECL_EXPR(UMaterialExpressionCameraVectorWS, )
DECL_EXPR(UMaterialExpressionCameraPositionWS, )
DECL_EXPR(UMaterialExpressionPixelDepth, )
DECL_EXPR(UMaterialExpressionDepthFade, float OpacityDefault = 1.0f; float FadeDistanceDefault = 100.0f;)
DECL_EXPR(UMaterialExpressionScreenPosition, )
namespace EMaterialSceneAttributeInputMode { enum Type { Coordinates = 0, OffsetFraction = 1 }; }
DECL_EXPR(UMaterialExpressionSceneColor, EMaterialSceneAttributeInputMode::Type InputMode = EMaterialSceneAttributeInputMode::Coordinates;)

inline UClass* StaticLoadClass(UClass*, UObject*, const wchar_t* Path) {
    if (Path && std::wcsstr(Path, L"MaterialExpressionScreenPosition")) return UMaterialExpressionScreenPosition::StaticClass();
    return nullptr;
}

struct FMaterialShadingModelField {
    EMaterialShadingModel M = MSM_DefaultLit;
    bool HasShadingModel(EMaterialShadingModel Check) const { return M == Check; }
};

class UMaterial : public UObject {
public:
    FString Name;
    EBlendMode BlendMode = BLEND_Opaque;
    EMaterialShadingModel ShadingModel = MSM_DefaultLit;
    bool TwoSided = false;
    TArray<UMaterialExpression*> Expressions;
    TMap<int32, FExprInputLink> PropertyLinks;
    TArray<FString> FailedConnects;

    FString GetName() const { return Name; }
    void SetShadingModel(EMaterialShadingModel M) { ShadingModel = M; }
    FMaterialShadingModelField GetShadingModels() const { return {ShadingModel}; }
    void PreEditChange(UObject*) {}
    void PostEditChange() {}
    void MarkPackageDirty() {}
    ~UMaterial() { for (auto* e : Expressions) delete e; }
};

struct UMaterialEditingLibrary {
    static UMaterialExpression* CreateMaterialExpression(UMaterial* Mat, UObject* Cls, int32 X = 0, int32 Y = 0) {
        if (!Mat || !Cls) return nullptr;
        UMaterialExpression* E = nullptr;
        if (Cls == UMaterialExpressionAdd::StaticClass()) E = new UMaterialExpressionAdd();
        else if (Cls == UMaterialExpressionSubtract::StaticClass()) E = new UMaterialExpressionSubtract();
        else if (Cls == UMaterialExpressionMultiply::StaticClass()) E = new UMaterialExpressionMultiply();
        else if (Cls == UMaterialExpressionDivide::StaticClass()) E = new UMaterialExpressionDivide();
        else if (Cls == UMaterialExpressionPower::StaticClass()) E = new UMaterialExpressionPower();
        else if (Cls == UMaterialExpressionSquareRoot::StaticClass()) E = new UMaterialExpressionSquareRoot();
        else if (Cls == UMaterialExpressionDotProduct::StaticClass()) E = new UMaterialExpressionDotProduct();
        else if (Cls == UMaterialExpressionMin::StaticClass()) E = new UMaterialExpressionMin();
        else if (Cls == UMaterialExpressionMax::StaticClass()) E = new UMaterialExpressionMax();
        else if (Cls == UMaterialExpressionIf::StaticClass()) E = new UMaterialExpressionIf();
        else if (Cls == UMaterialExpressionSaturate::StaticClass()) E = new UMaterialExpressionSaturate();
        else if (Cls == UMaterialExpressionAbs::StaticClass()) E = new UMaterialExpressionAbs();
        else if (Cls == UMaterialExpressionOneMinus::StaticClass()) E = new UMaterialExpressionOneMinus();
        else if (Cls == UMaterialExpressionFrac::StaticClass()) E = new UMaterialExpressionFrac();
        else if (Cls == UMaterialExpressionFloor::StaticClass()) E = new UMaterialExpressionFloor();
        else if (Cls == UMaterialExpressionCeil::StaticClass()) E = new UMaterialExpressionCeil();
        else if (Cls == UMaterialExpressionRound::StaticClass()) E = new UMaterialExpressionRound();
        else if (Cls == UMaterialExpressionLinearInterpolate::StaticClass()) E = new UMaterialExpressionLinearInterpolate();
        else if (Cls == UMaterialExpressionSine::StaticClass()) E = new UMaterialExpressionSine();
        else if (Cls == UMaterialExpressionCosine::StaticClass()) E = new UMaterialExpressionCosine();
        else if (Cls == UMaterialExpressionConstant::StaticClass()) E = new UMaterialExpressionConstant();
        else if (Cls == UMaterialExpressionConstant2Vector::StaticClass()) E = new UMaterialExpressionConstant2Vector();
        else if (Cls == UMaterialExpressionConstant3Vector::StaticClass()) E = new UMaterialExpressionConstant3Vector();
        else if (Cls == UMaterialExpressionConstant4Vector::StaticClass()) E = new UMaterialExpressionConstant4Vector();
        else if (Cls == UMaterialExpressionScalarParameter::StaticClass()) E = new UMaterialExpressionScalarParameter();
        else if (Cls == UMaterialExpressionVectorParameter::StaticClass()) E = new UMaterialExpressionVectorParameter();
        else if (Cls == UMaterialExpressionCollectionParameter::StaticClass()) E = new UMaterialExpressionCollectionParameter();
        else if (Cls == UMaterialExpressionTextureSampleParameter2D::StaticClass()) E = new UMaterialExpressionTextureSampleParameter2D();
        else if (Cls == UMaterialExpressionTextureCoordinate::StaticClass()) E = new UMaterialExpressionTextureCoordinate();
        else if (Cls == UMaterialExpressionComponentMask::StaticClass()) E = new UMaterialExpressionComponentMask();
        else if (Cls == UMaterialExpressionAppendVector::StaticClass()) E = new UMaterialExpressionAppendVector();
        else if (Cls == UMaterialExpressionParticleColor::StaticClass()) E = new UMaterialExpressionParticleColor();
        else if (Cls == UMaterialExpressionDynamicParameter::StaticClass()) E = new UMaterialExpressionDynamicParameter();
        else if (Cls == UMaterialExpressionTime::StaticClass()) E = new UMaterialExpressionTime();
        else if (Cls == UMaterialExpressionVertexColor::StaticClass()) E = new UMaterialExpressionVertexColor();
        else if (Cls == UMaterialExpressionVertexNormalWS::StaticClass()) E = new UMaterialExpressionVertexNormalWS();
        else if (Cls == UMaterialExpressionVertexTangentWS::StaticClass()) E = new UMaterialExpressionVertexTangentWS();
        else if (Cls == UMaterialExpressionTwoSidedSign::StaticClass()) E = new UMaterialExpressionTwoSidedSign();
        else if (Cls == UMaterialExpressionLogarithm2::StaticClass()) E = new UMaterialExpressionLogarithm2();
        else if (Cls == UMaterialExpressionWorldPosition::StaticClass()) E = new UMaterialExpressionWorldPosition();
        else if (Cls == UMaterialExpressionObjectPositionWS::StaticClass()) E = new UMaterialExpressionObjectPositionWS();
        else if (Cls == UMaterialExpressionObjectRadius::StaticClass()) E = new UMaterialExpressionObjectRadius();
        else if (Cls == UMaterialExpressionCameraVectorWS::StaticClass()) E = new UMaterialExpressionCameraVectorWS();
        else if (Cls == UMaterialExpressionCameraPositionWS::StaticClass()) E = new UMaterialExpressionCameraPositionWS();
        else if (Cls == UMaterialExpressionPixelDepth::StaticClass()) E = new UMaterialExpressionPixelDepth();
        else if (Cls == UMaterialExpressionDepthFade::StaticClass()) E = new UMaterialExpressionDepthFade();
        else if (Cls == UMaterialExpressionSceneColor::StaticClass()) E = new UMaterialExpressionSceneColor();
        else if (Cls == UMaterialExpressionTransform::StaticClass()) E = new UMaterialExpressionTransform();
        else if (Cls == UMaterialExpressionScreenPosition::StaticClass()) E = new UMaterialExpressionScreenPosition();
        if (E) {
            E->Id = Mat->Expressions.Num();
            E->MaterialExpressionEditorX = X;
            E->MaterialExpressionEditorY = Y;
            Mat->Expressions.Add(E);
        }
        return E;
    }
    static bool ConnectMaterialExpressions(UMaterialExpression* From, const FString& FromPin, UMaterialExpression* To, const FString& ToPin) {
        if (!From || !To) return false;
        FString NormPin = ToPin;
        if (NormPin.Equals(TEXT("A > B"))) NormPin = TEXT("AGreaterThanB");
        else if (NormPin.Equals(TEXT("A == B"))) NormPin = TEXT("AEqualsB");
        else if (NormPin.Equals(TEXT("A < B"))) NormPin = TEXT("ALessThanB");
        To->ConnectInput(NormPin, From, FromPin);
        return true;
    }
    static bool ConnectMaterialProperty(UMaterialExpression* From, const FString& FromPin, EMaterialProperty Prop) {
        if (!From || !ActiveMaterial) return false;
        ActiveMaterial->PropertyLinks.Add((int32)Prop, {From, FromPin, TEXT("")});
        return true;
    }
    static void DeleteAllMaterialExpressions(UMaterial* Mat) {
        if (!Mat) return;
        for (auto* e : Mat->Expressions) delete e;
        Mat->Expressions.Empty();
        Mat->PropertyLinks.Empty();
    }
    static void RecompileMaterial(UMaterial*) {}
    static inline UMaterial* ActiveMaterial = nullptr;
};

// ---- Unused module/asset stubs for RunElimDeviceTest ----
struct IAssetTools {
    UObject* CreateAsset(const FString&, const FString&, UObject*, void*) { return new UMaterial(); }
};
struct FAssetToolsModule {
    IAssetTools& Get() { static IAssetTools Inst; return Inst; }
};
struct FModuleManager {
    template<typename T> static T& LoadModuleChecked(const char*) { static T Inst; return Inst; }
};
template<typename T> T* NewObject() { return new T(); }
class UMaterialFactoryNew { public: UMaterial* FactoryCreateNew(UObject*, UObject*, FName, int32, UObject*, void*) { return new UMaterial(); } };
class UPackage : public UObject {};
inline UPackage* CreatePackage(const wchar_t*) { return new UPackage(); }
inline FString FPackageName_Filename;
struct FPackageName { static bool TryConvertLongPackageNameToFilename(const FString&, FString&) { return false; } };
template<typename T> T* LoadObject(UObject*, const wchar_t*) { return nullptr; }
struct FAssetRegistryModule { static void AssetCreated(UObject*) {} };
#define RF_Public 1
#define RF_Standalone 2

struct FUExplorerAssetImporter {
    static FString SanitizeAssetName(const FString& S) { return S; }
    static UMaterialParameterCollection* ImportMpcFromJson(const FString& Path) {
        FString Txt;
        if (!FFileHelper::LoadFileToString(Txt, *Path)) return nullptr;
        TSharedPtr<FJsonObject> Obj;
        auto Reader = TJsonReaderFactory<>::Create(Txt);
        if (!FJsonSerializer::Deserialize(Reader, Obj) || !Obj.IsValid()) return nullptr;
        auto* MPC = new UMaterialParameterCollection();
        MPC->Name = Obj->GetStringField(TEXT("Name"));
        const TArray<TSharedPtr<FJsonValue>>* Scalars = nullptr;
        if (Obj->TryGetArrayField(TEXT("ScalarParameters"), Scalars) && Scalars) {
            for (const auto& V : *Scalars) {
                auto O = V->AsObject();
                if (!O.IsValid()) continue;
                FCollectionScalarParameter P;
                P.ParameterName = FName(*O->GetStringField(TEXT("Name")));
                P.DefaultValue = (float)O->GetNumberField(TEXT("Value"));
                MPC->ScalarParameters.Add(P);
            }
        }
        const TArray<TSharedPtr<FJsonValue>>* Vectors = nullptr;
        if (Obj->TryGetArrayField(TEXT("VectorParameters"), Vectors) && Vectors) {
            for (const auto& V : *Vectors) {
                auto O = V->AsObject();
                if (!O.IsValid()) continue;
                FCollectionVectorParameter P;
                P.ParameterName = FName(*O->GetStringField(TEXT("Name")));
                const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
                if (O->TryGetArrayField(TEXT("Value"), Arr) && Arr && Arr->Num() >= 4) {
                    P.DefaultValue = FLinearColor((float)(*Arr)[0]->AsNumber(), (float)(*Arr)[1]->AsNumber(), (float)(*Arr)[2]->AsNumber(), (float)(*Arr)[3]->AsNumber());
                }
                MPC->VectorParameters.Add(P);
            }
        }
        return MPC;
    }
    static UTexture2D* ImportTextureFromFile(const FString&, const FString&, bool = true) { return nullptr; }
};

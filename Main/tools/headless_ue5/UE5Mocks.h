#pragma once
#include "CoreMinimal.h"

// ---- Enums ----
enum EBlendMode { BLEND_Opaque, BLEND_Masked, BLEND_Translucent, BLEND_Additive, BLEND_Modulate, BLEND_AlphaComposite, BLEND_AlphaHoldout };
enum EMaterialDomain { MD_Surface, MD_DeferredDecal, MD_LightFunction, MD_Volume, MD_PostProcess, MD_UI, MD_RuntimeVirtualTexture };
enum EMaterialShadingModel { MSM_Unlit, MSM_DefaultLit, MSM_Subsurface, MSM_PreintegratedSkin, MSM_ClearCoat, MSM_SubsurfaceProfile, MSM_TwoSidedFoliage, MSM_Hair, MSM_Cloth, MSM_Eye, MSM_SingleLayerWater, MSM_ThinTranslucent, MSM_FromMaterialExpression };
enum EMaterialProperty {
    MP_BaseColor, MP_Metallic, MP_Specular, MP_Roughness, MP_Anisotropy, MP_EmissiveColor,
    MP_Opacity, MP_OpacityMask, MP_Normal, MP_Tangent, MP_WorldPositionOffset,
    MP_SubsurfaceColor, MP_CustomData0, MP_CustomData1, MP_AmbientOcclusion,
    MP_Refraction, MP_CustomizedUVs0, MP_CustomizedUVs1, MP_CustomizedUVs2, MP_CustomizedUVs3,
    MP_PixelDepthOffset, MP_ShadingModel, MP_MAX
};
enum EMaterialSamplerType {
    SAMPLERTYPE_Color, SAMPLERTYPE_Grayscale, SAMPLERTYPE_Alpha, SAMPLERTYPE_Normal,
    SAMPLERTYPE_Masks, SAMPLERTYPE_LinearColor, SAMPLERTYPE_LinearGrayscale
};
enum ETextureCompressionSettings { TC_Default, TC_Normalmap, TC_Masks };
enum EPositionOrigin { EPos_AbsoluteWorldPosition };
enum EWorldPositionIncludedOffsets { WPT_Default = 0, WPT_ExcludeAllShaderOffsets = 1, WPT_CameraRelative = 2, WPT_CameraRelativeNoOffsets = 3 };
enum ESceneTextureId { PPI_SceneColor = 0, PPI_SceneDepth = 1, PPI_WorldNormal = 8, PPI_CustomDepth = 13, PPI_PostProcessInput0 = 14, PPI_AmbientOcclusion = 18 };
enum EMaterialExposedViewProperty {
    MEVP_BufferSize = 0, MEVP_FieldOfView = 1, MEVP_TanHalfFieldOfView = 2, MEVP_ViewSize = 3,
    MEVP_NearPlane = 19
};
enum ECustomMaterialOutputType { CMOT_Float1 = 0, CMOT_Float2 = 1, CMOT_Float3 = 2, CMOT_Float4 = 3, CMOT_MaterialAttributes = 4, CMOT_MAX = 5 };
namespace ERefractionMode { enum Type { RM_IndexOfRefraction = 0, RM_PixelNormalOffset = 1 }; }
enum EMaterialClampMode { ClampMode_FromMaterialExpression = 0, EClampMode_Clamp = 0, EClampMode_ClampMin = 1, EClampMode_ClampMax = 2 };
enum ETextureMipValueMode { TMVM_None = 0, TMVM_MipLevel = 1, TMVM_MipBias = 2, TMVM_Derivative = 3 };
enum EFunctionInputType { FunctionInput_Scalar, FunctionInput_Vector2, FunctionInput_Vector3, FunctionInput_Vector4, FunctionInput_Texture2D, FunctionInput_StaticBool };
enum EShaderPlatform { SP_PCD3D_SM5 = 0 };
enum EShaderFrequency { SF_Vertex = 0, SF_Pixel = 2 };
namespace EMaterialQualityLevel { enum Type { Low = 0, High = 1, Medium = 2, Epic = 3, Num = 4 }; }
enum class EMaterialShaderPrecompileMode { Default = 0, None = 1 };
enum ECompressionFlags { COMPRESS_None = 0 };
enum ETranslucencyLightingMode {
    TLM_VolumetricNonDirectional = 0, TLM_VolumetricDirectional = 1,
    TLM_VolumetricPerVertexNonDirectional = 2, TLM_VolumetricPerVertexDirectional = 3,
    TLM_Surface = 4, TLM_SurfacePerPixelLighting = 5
};
namespace EJson { enum Type { Null, Bool, Number, String, Array, Object }; }

// ---- JSON Parser ----
class FJsonObject;
class FJsonValue {
public:
    using EType = EJson::Type;
    static constexpr EJson::Type Null = EJson::Null;
    static constexpr EJson::Type Bool = EJson::Bool;
    static constexpr EJson::Type Number = EJson::Number;
    static constexpr EJson::Type String = EJson::String;
    static constexpr EJson::Type Array = EJson::Array;
    static constexpr EJson::Type Object = EJson::Object;
    EJson::Type Type = EJson::Null;
    bool BoolVal = false;
    double NumVal = 0.0;
    FString StrVal;
    TArray<TSharedPtr<FJsonValue>> ArrVal;
    TSharedPtr<FJsonObject> ObjVal;

    double AsNumber() const { return NumVal; }
    bool AsBool() const { return BoolVal; }
    FString AsString() const { return StrVal; }
    bool TryGetString(FString& Out) const {
        if (Type == EJson::String) { Out = StrVal; return true; }
        return false;
    }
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

// ---- File & Platform & Shader Helpers ----
struct IFileManager {
    static IFileManager& Get() { static IFileManager Inst; return Inst; }
    void MakeDirectory(const wchar_t*, bool = false) {}
};
struct FFileHelper {
    enum class EEncodingOptions { AutoDetect, ForceAnsi, ForceUnicode, ForceUTF8, ForceUTF8WithoutBOM };
    static bool LoadFileToString(FString& Out, const wchar_t* Path) {
        std::ifstream f(Path, std::ios::binary);
        if (!f) return false;
        std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        Out.Data.assign(bytes.begin(), bytes.end());
        return true;
    }
    static bool SaveStringToFile(const FString& Str, const wchar_t* Path, EEncodingOptions = EEncodingOptions::AutoDetect, IFileManager* = nullptr, uint32 = 0) {
        std::ofstream f(Path, std::ios::binary);
        if (!f) return false;
        std::string bytes;
        bytes.reserve(Str.Data.size());
        for (wchar_t c : Str.Data) bytes.push_back((char)(c & 0xFF));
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
    static FString GetBaseFilename(const FString& P, bool bRemovePath = true) {
        FString N = P.Replace(TEXT("\\"), TEXT("/"));
        if (bRemovePath) {
            int32 idx = INDEX_NONE;
            if (N.FindLastChar(L'/', idx)) N = N.Mid(idx + 1);
        }
        int32 dot = INDEX_NONE;
        if (N.FindLastChar(L'.', dot)) N = N.Left(dot);
        return N;
    }
    static FString Combine(const FString& A, const FString& B) { return A + TEXT("/") + B; }
    static FString Combine(const FString& A, const FString& B, const FString& C) { return A + TEXT("/") + B + TEXT("/") + C; }
    static bool FileExists(const FString& P) {
        std::ifstream f(*P); return (bool)f;
    }
    static FString ProjectSavedDir() { return TEXT("."); }
};
struct FPlatformProcess {
    static void* GetDllHandle(const wchar_t*) { return nullptr; }
    static void* GetDllExport(void*, const wchar_t*) { return nullptr; }
    static void FreeDllHandle(void*) {}
};
struct FCompression {
    static bool UncompressMemory(FName, void*, int32, const void*, int32, ECompressionFlags = COMPRESS_None) { return false; }
};
inline FName GetShaderCompressionFormat() { return FName(); }
struct IPlugin {
    FString GetBaseDir() const { return TEXT("."); }
};
struct IPluginManager {
    static IPluginManager& Get() { static IPluginManager Inst; return Inst; }
    TSharedPtr<IPlugin> FindPlugin(const wchar_t*) { return MakeShared<IPlugin>(); }
};
struct FVertexFactoryType {
    const wchar_t* GetName() const { return TEXT("FLocalVertexFactory"); }
};
struct FShaderId {
    const FVertexFactoryType* VertexFactoryType = nullptr;
    FString DebugName;
    bool operator==(const FShaderId& O) const { return VertexFactoryType == O.VertexFactoryType && DebugName == O.DebugName; }
};
struct FShader {
    struct FShaderType { const wchar_t* GetName() const { return TEXT("TBasePassPS"); } };
    static inline FShaderType StaticType;
    const FShaderType* GetType() const { return &StaticType; }
    uint32 GetOutputHash() const { return 0; }
    int32 GetResourceIndex() const { return INDEX_NONE; }
    EShaderFrequency GetFrequency() const { return SF_Pixel; }
};
template<typename T>
struct TShaderRef {
    T* Ptr = nullptr;
    bool IsValid() const { return Ptr != nullptr; }
    T* operator->() const { return Ptr; }
    const typename T::FShaderType* GetType() const { return Ptr ? Ptr->GetType() : nullptr; }
    T* GetShader() const { return Ptr; }
};
struct FShaderCodeResource {
    FSharedBuffer GetCodeBuffer() const { return {}; }
    TConstArrayView<uint8> GetCodeView() const { return {}; }
    TConstArrayView<uint8> GetUncompressedCodeView() const { return {}; }
    int32 GetUncompressedSize() const { return 0; }
};
struct FShaderMapResourceCode {
    TArray<FShaderCodeResource> ShaderCodeResources;
};
struct FMaterialShaderMap {
    void GetShaderList(TMap<FShaderId, TShaderRef<FShader>>&) const {}
    FShaderMapResourceCode* GetResourceCode() const { return nullptr; }
};
struct FMaterialResource {
    void SetMaterial(void*, void*, EShaderPlatform, EMaterialQualityLevel::Type, bool = false, void* = nullptr) {}
    bool GetMaterialExpressionSource(FString&) { return false; }
    TArray<FString> GetCompileErrors() const { return {}; }
    bool CacheShaders(EMaterialShaderPrecompileMode, bool = false, TArray<FString>* = nullptr) { return false; }
    void FinishCompilation() {}
    FMaterialShaderMap* GetGameThreadShaderMap() const { return nullptr; }
    bool PrepareDestroy_GameThread() { return false; }
    void PrepareDestroy_RenderThread() {}
};
struct FGlobalShaderMap {};
inline FGlobalShaderMap* GetGlobalShaderMap(EShaderPlatform) { return nullptr; }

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
class UMaterial;
class UMaterialFunction;
class UMaterialExpression;

struct FExpressionInput {
    UMaterialExpression* Expression = nullptr;
    int32 OutputIndex = 0;
    uint32 Mask = 0;
    uint32 MaskR = 0;
    uint32 MaskG = 0;
    uint32 MaskB = 0;
    uint32 MaskA = 0;

    void Connect(int32 InOutputIndex, UMaterialExpression* InExpression) {
        Expression = InExpression;
        OutputIndex = InOutputIndex;
    }
    void SetMask(uint32 InMask, uint32 R, uint32 G, uint32 B, uint32 A) {
        Mask = InMask; MaskR = R; MaskG = G; MaskB = B; MaskA = A;
    }
    bool IsConnected() const { return Expression != nullptr; }
};

struct FExprInputLink {
    UMaterialExpression* Src = nullptr;
    FString SrcPin;
    FString DstPin;
};

struct FExpressionOutput { FName OutputName; };

struct FNamedInputSlot {
    FString PinName;
    FExpressionInput* InputPtr = nullptr;
};

class UMaterialExpression : public UObject {
public:
    int32 Id = 0;
    int32 MaterialExpressionEditorX = 0;
    int32 MaterialExpressionEditorY = 0;
    UMaterial* Material = nullptr;
    UMaterialFunction* Function = nullptr;
    FString Desc;
    TArray<FNamedInputSlot> NamedInputSlots;
    TArray<FExpressionInput*> UniqueInputs;
    TArray<FExpressionOutput> Outputs;
    TMap<FExpressionInput*, FString> SrcPinByPtr;

    void RegInput(const wchar_t* Name, FExpressionInput* Ptr, bool bPrimary = true) {
        NamedInputSlots.Add({FString(Name), Ptr});
        if (bPrimary && !UniqueInputs.Contains(Ptr)) UniqueInputs.Add(Ptr);
    }
    void RegOutput(const wchar_t* Name) {
        Outputs.Add({FName(Name)});
    }
    virtual FExpressionInput* FindInputSlot(const FString& DstPin) const {
        if (DstPin.IsEmpty()) return UniqueInputs.Num() > 0 ? UniqueInputs[0] : nullptr;
        for (const auto& S : NamedInputSlots) {
            if (S.PinName.Equals(DstPin, ESearchCase::IgnoreCase)) return S.InputPtr;
        }
        return nullptr;
    }
    virtual FString FindPinNameForPtr(const FExpressionInput* Ptr) const {
        for (const auto& S : NamedInputSlots) {
            if (S.InputPtr == Ptr && !S.PinName.IsEmpty()) return S.PinName;
        }
        return TEXT("");
    }
    const TArray<FExpressionOutput>& GetOutputs() const {
        return Outputs;
    }
    virtual bool ConnectInput(const FString& DstPin, UMaterialExpression* Src, const FString& SrcPin) {
        FExpressionInput* Slot = FindInputSlot(DstPin);
        if (!Slot) return false;
        int32 OutIdx = 0;
        uint32 M = 0, R = 0, G = 0, B = 0, A = 0;
        if (SrcPin.Equals(TEXT("R"), ESearchCase::IgnoreCase) || SrcPin.Equals(TEXT("X"), ESearchCase::IgnoreCase)) { OutIdx = 1; M = R = 1; }
        else if (SrcPin.Equals(TEXT("G"), ESearchCase::IgnoreCase) || SrcPin.Equals(TEXT("Y"), ESearchCase::IgnoreCase)) { OutIdx = 2; M = G = 1; }
        else if (SrcPin.Equals(TEXT("B"), ESearchCase::IgnoreCase) || SrcPin.Equals(TEXT("Z"), ESearchCase::IgnoreCase)) { OutIdx = 3; M = B = 1; }
        else if (SrcPin.Equals(TEXT("A"), ESearchCase::IgnoreCase) || SrcPin.Equals(TEXT("W"), ESearchCase::IgnoreCase)) { OutIdx = 4; M = A = 1; }
        else if (SrcPin.Equals(TEXT("RGB"), ESearchCase::IgnoreCase)) { OutIdx = 0; M = R = G = B = 1; }
        else if (SrcPin.Equals(TEXT("RGBA"), ESearchCase::IgnoreCase)) { OutIdx = 5; M = R = G = B = A = 1; }
        else if (Src && !SrcPin.IsEmpty()) {
            const TArray<FExpressionOutput>& Outs = Src->GetOutputs();
            for (int32 oi = 0; oi < Outs.Num(); ++oi) {
                if (Outs[oi].OutputName.ToString().Equals(SrcPin, ESearchCase::IgnoreCase)) {
                    OutIdx = oi;
                    break;
                }
            }
        }
        Slot->Connect(OutIdx, Src);
        Slot->SetMask(M, R, G, B, A);
        SrcPinByPtr.Add(Slot, SrcPin);
        return true;
    }
    FString GetSrcPinForPtr(FExpressionInput* Ptr) const {
        if (const FString* P = SrcPinByPtr.Find(Ptr)) return *P;
        if (Ptr && Ptr->Mask) {
            if (Ptr->MaskR && !Ptr->MaskG && !Ptr->MaskB && !Ptr->MaskA) return TEXT("R");
            if (!Ptr->MaskR && Ptr->MaskG && !Ptr->MaskB && !Ptr->MaskA) return TEXT("G");
            if (!Ptr->MaskR && !Ptr->MaskG && Ptr->MaskB && !Ptr->MaskA) return TEXT("B");
            if (!Ptr->MaskR && !Ptr->MaskG && !Ptr->MaskB && Ptr->MaskA) return TEXT("A");
            if (Ptr->MaskR && Ptr->MaskG && Ptr->MaskB && !Ptr->MaskA) return TEXT("RGB");
        }
        return TEXT("");
    }
};

struct FExpressionInputIterator {
    UMaterialExpression* Expr = nullptr;
    int32 Index = 0;
    FExpressionInput* Input = nullptr;
    explicit FExpressionInputIterator(UMaterialExpression* E) : Expr(E) {
        if (Expr && Index < Expr->UniqueInputs.Num()) Input = Expr->UniqueInputs[Index];
    }
    explicit operator bool() const { return Input != nullptr; }
    FExpressionInputIterator& operator++() {
        ++Index;
        Input = (Expr && Index < Expr->UniqueInputs.Num()) ? Expr->UniqueInputs[Index] : nullptr;
        return *this;
    }
};

#define DECL_EXPR(Name, CtorBody, Body) \
class Name : public UMaterialExpression { \
public: \
    Name() { CtorBody } \
    static UObject* StaticClass() { static Name Prototype; return &Prototype; } \
    virtual UMaterialExpression* Clone() const { return new Name(); } \
    const wchar_t* GetClassName() const override { return TEXT(#Name); } \
    Body \
};

#define DECL_BIN_EXPR(Name, Body) DECL_EXPR(Name, RegInput(TEXT("A"), &A); RegInput(TEXT("B"), &B);, FExpressionInput A; FExpressionInput B; Body)
#define DECL_UNARY_EXPR(Name, Body) DECL_EXPR(Name, RegInput(TEXT("Input"), &Input);, FExpressionInput Input; Body)

DECL_BIN_EXPR(UMaterialExpressionAdd, float ConstA = 0.0f; float ConstB = 1.0f;)
DECL_BIN_EXPR(UMaterialExpressionSubtract, float ConstA = 1.0f; float ConstB = 1.0f;)
DECL_BIN_EXPR(UMaterialExpressionMultiply, float ConstA = 0.0f; float ConstB = 1.0f;)
DECL_BIN_EXPR(UMaterialExpressionDivide, float ConstA = 1.0f; float ConstB = 2.0f;)
DECL_EXPR(UMaterialExpressionPower, RegInput(TEXT("Base"), &Base); RegInput(TEXT("Exp"), &Exponent); RegInput(TEXT("Exponent"), &Exponent, false);, FExpressionInput Base; FExpressionInput Exponent; float ConstExponent = 2.0f;)
DECL_UNARY_EXPR(UMaterialExpressionSquareRoot, )
DECL_BIN_EXPR(UMaterialExpressionDotProduct, )
DECL_BIN_EXPR(UMaterialExpressionCrossProduct, )
DECL_EXPR(UMaterialExpressionNormalize, RegInput(TEXT("VectorInput"), &VectorInput); RegInput(TEXT("Input"), &VectorInput, false);, FExpressionInput VectorInput;)
DECL_UNARY_EXPR(UMaterialExpressionLength, )
DECL_BIN_EXPR(UMaterialExpressionDistance, )
DECL_EXPR(UMaterialExpressionSmoothStep, RegInput(TEXT("Min"), &Min); RegInput(TEXT("Max"), &Max); RegInput(TEXT("Value"), &Value);, FExpressionInput Min; FExpressionInput Max; FExpressionInput Value; float ConstMin = 0.0f; float ConstMax = 1.0f; float ConstValue = 0.0f;)
DECL_EXPR(UMaterialExpressionInverseLinearInterpolate, RegInput(TEXT("A"), &A); RegInput(TEXT("B"), &B); RegInput(TEXT("Value"), &Value);, FExpressionInput A; FExpressionInput B; FExpressionInput Value; float ConstA = 0.0f; float ConstB = 1.0f; float ConstValue = 0.0f; bool bClampResult = false;)
DECL_EXPR(UMaterialExpressionSphereMask, RegInput(TEXT("A"), &A); RegInput(TEXT("B"), &B); RegInput(TEXT("Radius"), &Radius); RegInput(TEXT("Hardness"), &Hardness);, FExpressionInput A; FExpressionInput B; FExpressionInput Radius; FExpressionInput Hardness; float AttenuationRadius = 256.0f; float HardnessPercent = 100.0f;)
DECL_EXPR(UMaterialExpressionReflectionVectorWS, RegInput(TEXT("CustomWorldNormal"), &CustomWorldNormal);, FExpressionInput CustomWorldNormal; uint32 bNormalizeCustomWorldNormal = 0;)
DECL_UNARY_EXPR(UMaterialExpressionSign,)
DECL_UNARY_EXPR(UMaterialExpressionExponential2,)
DECL_UNARY_EXPR(UMaterialExpressionExponential,)
DECL_UNARY_EXPR(UMaterialExpressionLogarithm,)
DECL_EXPR(UMaterialExpressionLogarithm10, RegInput(TEXT("X"), &X);, FExpressionInput X;)
DECL_UNARY_EXPR(UMaterialExpressionArccosine,)
DECL_UNARY_EXPR(UMaterialExpressionArccosineFast,)
DECL_EXPR(UMaterialExpressionArctangent2Fast, RegInput(TEXT("Y"), &Y); RegInput(TEXT("X"), &X);, FExpressionInput Y; FExpressionInput X;)
DECL_BIN_EXPR(UMaterialExpressionMin, float ConstA = 0.0f; float ConstB = 1.0f;)
DECL_BIN_EXPR(UMaterialExpressionMax, float ConstA = 0.0f; float ConstB = 1.0f;)
DECL_EXPR(UMaterialExpressionClamp, RegInput(TEXT("Input"), &Input); RegInput(TEXT("Min"), &Min); RegInput(TEXT("Max"), &Max);, FExpressionInput Input; FExpressionInput Min; FExpressionInput Max; int32 ClampMode = 0; float MinDefault = 0.0f; float MaxDefault = 1.0f;)
DECL_EXPR(UMaterialExpressionIf,
    RegInput(TEXT("A"), &A); RegInput(TEXT("B"), &B);
    RegInput(TEXT("AGreaterThanB"), &AGreaterThanB); RegInput(TEXT("A > B"), &AGreaterThanB, false);
    RegInput(TEXT("AEqualsB"), &AEqualsB); RegInput(TEXT("A == B"), &AEqualsB, false);
    RegInput(TEXT("ALessThanB"), &ALessThanB); RegInput(TEXT("A < B"), &ALessThanB, false);,
    float ConstB = 0.0f; float ConstAEqualsB = 0.0f; float EqualsThreshold = 0.00001f;
    FExpressionInput A; FExpressionInput B; FExpressionInput AGreaterThanB; FExpressionInput AEqualsB; FExpressionInput ALessThanB;)
DECL_UNARY_EXPR(UMaterialExpressionSaturate, )
DECL_EXPR(UMaterialExpressionPanner, RegInput(TEXT("Coordinate"), &Coordinate); RegInput(TEXT("Time"), &Time); RegInput(TEXT("Speed"), &Speed);, FExpressionInput Coordinate; FExpressionInput Time; FExpressionInput Speed; float SpeedX = 0.0f; float SpeedY = 0.0f; uint32 ConstCoordinate = 0; bool bFractionalPart = false;)
DECL_UNARY_EXPR(UMaterialExpressionAbs, )
DECL_UNARY_EXPR(UMaterialExpressionOneMinus, )
DECL_UNARY_EXPR(UMaterialExpressionConstantBiasScale, float Bias = 1.0f; float Scale = 0.5f;)
DECL_UNARY_EXPR(UMaterialExpressionFrac, )
DECL_UNARY_EXPR(UMaterialExpressionFloor, )
DECL_UNARY_EXPR(UMaterialExpressionCeil, )
DECL_UNARY_EXPR(UMaterialExpressionRound, )
DECL_UNARY_EXPR(UMaterialExpressionTruncate, )
DECL_UNARY_EXPR(UMaterialExpressionTruncateLWC, )
DECL_BIN_EXPR(UMaterialExpressionFmod, )
DECL_EXPR(UMaterialExpressionStep, RegInput(TEXT("Y"), &Y); RegInput(TEXT("X"), &X);, FExpressionInput Y; FExpressionInput X; float ConstY = 0.0f; float ConstX = 1.0f;)
DECL_EXPR(UMaterialExpressionLinearInterpolate, RegInput(TEXT("A"), &A); RegInput(TEXT("B"), &B); RegInput(TEXT("Alpha"), &Alpha);, FExpressionInput A; FExpressionInput B; FExpressionInput Alpha; float ConstA = 0.0f; float ConstB = 1.0f; float ConstAlpha = 0.5f;)
DECL_UNARY_EXPR(UMaterialExpressionSine, float Period = 1.0f;)
DECL_UNARY_EXPR(UMaterialExpressionCosine, float Period = 1.0f;)
DECL_EXPR(UMaterialExpressionDesaturation, RegInput(TEXT("Input"), &Input); RegInput(TEXT("Fraction"), &Fraction);, FExpressionInput Input; FExpressionInput Fraction; FLinearColor LuminanceFactors = FLinearColor(0.3f, 0.59f, 0.11f, 0.0f);)
DECL_EXPR(UMaterialExpressionFresnel, RegInput(TEXT("ExponentIn"), &ExponentIn); RegInput(TEXT("BaseReflectFractionIn"), &BaseReflectFractionIn); RegInput(TEXT("Normal"), &Normal);, FExpressionInput ExponentIn; FExpressionInput BaseReflectFractionIn; FExpressionInput Normal; float Exponent = 5.0f; float BaseReflectFraction = 0.04f;)
DECL_EXPR(UMaterialExpressionConstant, , float R = 0.0f;)
DECL_EXPR(UMaterialExpressionConstant2Vector, , float R = 0.0f; float G = 0.0f;)
DECL_EXPR(UMaterialExpressionConstant3Vector, , FLinearColor Constant;)
DECL_EXPR(UMaterialExpressionConstant4Vector, , FLinearColor Constant;)
DECL_EXPR(UMaterialExpressionScalarParameter, , FName ParameterName; float DefaultValue = 0.0f; bool bUseCustomPrimitiveData = false; uint8 PrimitiveDataIndex = 0; int32 SortPriority = 32; FName Group;)
DECL_EXPR(UMaterialExpressionVectorParameter, , FName ParameterName; FLinearColor DefaultValue; int32 SortPriority = 32; FName Group;)
DECL_EXPR(UMaterialExpressionCollectionParameter, , UMaterialParameterCollection* Collection = nullptr; FName ParameterName; FGuid ParameterId;)

class UMaterialExpressionTextureBase : public UMaterialExpression {
public:
    UTexture2D* Texture = nullptr;
    EMaterialSamplerType SamplerType = SAMPLERTYPE_Color;
    static UObject* StaticClass() { static UMaterialExpressionTextureBase P; return &P; }
    const wchar_t* GetClassName() const override { return L"UMaterialExpressionTextureBase"; }
};
enum ESamplerSourceMode { SSM_FromTextureAsset = 0, SSM_Wrap_WorldGroupSettings = 1, SSM_Clamp_WorldGroupSettings = 2 };
class UMaterialExpressionTextureSample : public UMaterialExpressionTextureBase {
public:
    FExpressionInput Coordinates;
    FExpressionInput MipValue;
    ETextureMipValueMode MipValueMode = TMVM_None;
    ESamplerSourceMode SamplerSource = SSM_FromTextureAsset;
    int32 ConstMipValue = 0;
    FString FallbackTexName;
    bool bIsVolume = false;
    bool bIsCube = false;
    UMaterialExpressionTextureSample() {
        RegInput(TEXT("UVs"), &Coordinates);
        RegInput(TEXT("Coordinates"), &Coordinates, false);
        RegInput(TEXT("MipValue"), &MipValue);
    }
    void AutoSetSampleType() {
        if (!Texture) return;
        if (Texture->CompressionSettings == TC_Normalmap) SamplerType = SAMPLERTYPE_Normal;
        else if (Texture->CompressionSettings == TC_Masks) SamplerType = SAMPLERTYPE_Masks;
        else if (!Texture->SRGB) SamplerType = SAMPLERTYPE_LinearColor;
        else SamplerType = SAMPLERTYPE_Color;
    }
    static UObject* StaticClass() { static UMaterialExpressionTextureSample P; return &P; }
    const wchar_t* GetClassName() const override { return L"UMaterialExpressionTextureSample"; }
};
class UMaterialExpressionTextureSampleParameter2D : public UMaterialExpressionTextureSample {
public:
    FName ParameterName;
    static UObject* StaticClass() { static UMaterialExpressionTextureSampleParameter2D P; return &P; }
    const wchar_t* GetClassName() const override { return L"UMaterialExpressionTextureSampleParameter2D"; }
};
class UMaterialExpressionTextureSampleParameterVolume : public UMaterialExpressionTextureSampleParameter2D {
public:
    static UObject* StaticClass() { static UMaterialExpressionTextureSampleParameterVolume P; return &P; }
    const wchar_t* GetClassName() const override { return L"UMaterialExpressionTextureSampleParameterVolume"; }
};

enum class ERuntimeVirtualTextureMaterialType : uint8 {
    BaseColor = 0,
    Mask4 = 1,
    BaseColor_Normal_Roughness = 2,
    BaseColor_Normal_Specular = 3,
    BaseColor_Normal_Specular_YCoCg = 4,
    BaseColor_Normal_Specular_Mask_YCoCg = 5,
    WorldHeight = 6,
    Displacement = 7,
    Count = 8
};

class URuntimeVirtualTexture : public UObject {
public:
    ERuntimeVirtualTextureMaterialType MaterialType = ERuntimeVirtualTextureMaterialType::BaseColor_Normal_Specular;
    bool bSinglePhysicalSpace = true;
    bool bAdaptive = false;
    ERuntimeVirtualTextureMaterialType GetMaterialType() const { return MaterialType; }
    bool GetSinglePhysicalSpace() const { return bSinglePhysicalSpace; }
    bool GetAdaptivePageTable() const { return bAdaptive; }
    static UObject* StaticClass() { static URuntimeVirtualTexture P; return &P; }
};

class UMaterialExpressionRuntimeVirtualTextureSample : public UMaterialExpression {
public:
    FExpressionInput Coordinates;
    FExpressionInput WorldPosition;
    FExpressionInput MipValue;
    FExpressionInput DDX;
    FExpressionInput DDY;
    URuntimeVirtualTexture* VirtualTexture = nullptr;
    ERuntimeVirtualTextureMaterialType MaterialType = ERuntimeVirtualTextureMaterialType::BaseColor;
    bool bSinglePhysicalSpace = true;
    bool bAdaptive = false;
    EPositionOrigin WorldPositionOriginType = EPos_AbsoluteWorldPosition;

    UMaterialExpressionRuntimeVirtualTextureSample() {
        RegInput(TEXT("Coordinates"), &Coordinates);
        RegInput(TEXT("WorldPosition"), &WorldPosition);
        RegInput(TEXT("MipValue"), &MipValue);
        RegInput(TEXT("DDX"), &DDX);
        RegInput(TEXT("DDY"), &DDY);
        RegOutput(TEXT("BaseColor"));
        RegOutput(TEXT("Specular"));
        RegOutput(TEXT("Roughness"));
        RegOutput(TEXT("Normal"));
        RegOutput(TEXT("WorldHeight"));
        RegOutput(TEXT("Mask"));
        RegOutput(TEXT("Displacement"));
        RegOutput(TEXT("Mask4"));
    }
    static UObject* StaticClass() { static UMaterialExpressionRuntimeVirtualTextureSample P; return &P; }
    const wchar_t* GetClassName() const override { return L"UMaterialExpressionRuntimeVirtualTextureSample"; }
};

class UMaterialExpressionRuntimeVirtualTextureSampleParameter : public UMaterialExpressionRuntimeVirtualTextureSample {
public:
    FName ParameterName;
    FName Group;
    int32 SortPriority = 32;
    FGuid ExpressionGUID;
    static UObject* StaticClass() { static UMaterialExpressionRuntimeVirtualTextureSampleParameter P; return &P; }
    const wchar_t* GetClassName() const override { return L"UMaterialExpressionRuntimeVirtualTextureSampleParameter"; }
};

DECL_EXPR(UMaterialExpressionTextureCoordinate, , int32 CoordinateIndex = 0;)
DECL_UNARY_EXPR(UMaterialExpressionComponentMask, uint32 R = 0; uint32 G = 0; uint32 B = 0; uint32 A = 0;)
DECL_BIN_EXPR(UMaterialExpressionAppendVector, )
DECL_EXPR(UMaterialExpressionParticleColor, , )
DECL_EXPR(UMaterialExpressionParticleRandom, , )
DECL_EXPR(UMaterialExpressionParticleRelativeTime, , )
DECL_EXPR(UMaterialExpressionParticlePositionWS, , )
DECL_EXPR(UMaterialExpressionParticleRadius, , )
DECL_EXPR(UMaterialExpressionParticleSize, , )
DECL_EXPR(UMaterialExpressionParticleDirection, , )
DECL_EXPR(UMaterialExpressionParticleSpeed, , )
DECL_EXPR(UMaterialExpressionDynamicParameter, , int32 ParameterIndex = 0; FLinearColor DefaultValue = FLinearColor(1,1,1,1);)
DECL_EXPR(UMaterialExpressionTime, , )
DECL_EXPR(UMaterialExpressionDeriveNormalZ, RegInput(TEXT("InXY"), &InXY);, FExpressionInput InXY;)
DECL_EXPR(UMaterialExpressionReroute, RegInput(TEXT("Input"), &Input);, FExpressionInput Input;)
enum EMaterialVectorCoordTransformSource { TRANSFORMSOURCE_Tangent = 0, TRANSFORMSOURCE_Local = 1, TRANSFORMSOURCE_World = 2, TRANSFORMSOURCE_View = 3, TRANSFORMSOURCE_Camera = 4 };
enum EMaterialVectorCoordTransform { TRANSFORM_Tangent = 0, TRANSFORM_Local = 1, TRANSFORM_World = 2, TRANSFORM_View = 3, TRANSFORM_Camera = 4 };
DECL_UNARY_EXPR(UMaterialExpressionTransform, int32 TransformSourceType = TRANSFORMSOURCE_Tangent; int32 TransformType = TRANSFORM_World;)
DECL_EXPR(UMaterialExpressionVertexColor, , )
DECL_EXPR(UMaterialExpressionVertexNormalWS, , )
DECL_EXPR(UMaterialExpressionVertexTangentWS, , )
DECL_EXPR(UMaterialExpressionPixelNormalWS, , )
DECL_EXPR(UMaterialExpressionTwoSidedSign, , )
DECL_EXPR(UMaterialExpressionLogarithm2, RegInput(TEXT("X"), &X);, FExpressionInput X;)
DECL_EXPR(UMaterialExpressionWorldPosition, , EPositionOrigin WorldPositionOriginType = EPos_AbsoluteWorldPosition; EWorldPositionIncludedOffsets WorldPositionShaderOffset = WPT_Default;)
DECL_EXPR(UMaterialExpressionObjectPositionWS, , )
DECL_EXPR(UMaterialExpressionActorPositionWS, , )
DECL_EXPR(UMaterialExpressionObjectRadius, , )
DECL_EXPR(UMaterialExpressionCameraVectorWS, , )
DECL_EXPR(UMaterialExpressionCameraPositionWS, , )
DECL_EXPR(UMaterialExpressionPixelDepth, , )
DECL_EXPR(UMaterialExpressionSceneDepth, , )
DECL_EXPR(UMaterialExpressionPerInstanceFadeAmount, , )
DECL_EXPR(UMaterialExpressionDepthFade, RegInput(TEXT("InOpacity"), &InOpacity); RegInput(TEXT("Opacity"), &InOpacity, false); RegInput(TEXT("FadeDistance"), &FadeDistance);, FExpressionInput InOpacity; FExpressionInput FadeDistance; float OpacityDefault = 1.0f; float FadeDistanceDefault = 100.0f;)
DECL_EXPR(UMaterialExpressionScreenPosition, , )
DECL_EXPR(UMaterialExpressionParticleMacroUV, , )
namespace EMaterialSceneAttributeInputMode { enum Type { Coordinates = 0, OffsetFraction = 1 }; }
DECL_UNARY_EXPR(UMaterialExpressionSceneColor, EMaterialSceneAttributeInputMode::Type InputMode = EMaterialSceneAttributeInputMode::Coordinates;)
DECL_EXPR(UMaterialExpressionSceneTexture, RegInput(TEXT("Coordinates"), &Coordinates); RegInput(TEXT("UVs"), &Coordinates, false);, FExpressionInput Coordinates; ESceneTextureId SceneTextureId = PPI_SceneColor; bool bFiltered = false;)
DECL_EXPR(UMaterialExpressionShadingModel, , EMaterialShadingModel ShadingModel = MSM_DefaultLit;)
DECL_EXPR(UMaterialExpressionDDX, RegInput(TEXT("Value"), &Value);, FExpressionInput Value;)
DECL_EXPR(UMaterialExpressionDDY, RegInput(TEXT("Value"), &Value);, FExpressionInput Value;)
DECL_EXPR(UMaterialExpressionViewProperty, , TEnumAsByte<EMaterialExposedViewProperty> Property = MEVP_BufferSize;)
DECL_EXPR(UMaterialExpressionPreSkinnedPosition, , )
DECL_EXPR(UMaterialExpressionPreSkinnedNormal, , )
DECL_EXPR(UMaterialExpressionObjectOrientation, , )
DECL_EXPR(UMaterialExpressionPerInstanceRandom, , )
DECL_EXPR(UMaterialExpressionSkyAtmosphereAerialPerspective, , )
DECL_EXPR(UMaterialExpressionSkyAtmosphereDistantLightScatteredLuminance, , )
DECL_EXPR(UMaterialExpressionSkyAtmosphereLightDirection, , int32 LightIndex = 0;)
DECL_EXPR(UMaterialExpressionSkyAtmosphereLightIlluminanceOnGround, , int32 LightIndex = 0;)
class UMaterialExpressionSkyAtmosphereViewLuminance : public UMaterialExpression {
public:
    FExpressionInput WorldDirection;
    UMaterialExpressionSkyAtmosphereViewLuminance() { RegInput(TEXT("WorldDirection"), &WorldDirection, false); }
    static UObject* StaticClass() { static UMaterialExpressionSkyAtmosphereViewLuminance P; return &P; }
    const wchar_t* GetClassName() const override { return L"UMaterialExpressionSkyAtmosphereViewLuminance"; }
};
class UMaterialExpressionSkyAtmosphereLightDiskLuminance : public UMaterialExpression {
public:
    int32 LightIndex = 0;
    FExpressionInput DiskAngularDiameterOverride;
    UMaterialExpressionSkyAtmosphereLightDiskLuminance() { RegInput(TEXT("DiskAngularDiameterOverride"), &DiskAngularDiameterOverride, false); }
    static UObject* StaticClass() { static UMaterialExpressionSkyAtmosphereLightDiskLuminance P; return &P; }
    const wchar_t* GetClassName() const override { return L"UMaterialExpressionSkyAtmosphereLightDiskLuminance"; }
};
class UMaterialExpressionPreSkinnedLocalBounds : public UMaterialExpression {
public:
    UMaterialExpressionPreSkinnedLocalBounds() {
        RegOutput(TEXT("Half Extents"));
        RegOutput(TEXT("Min"));
        RegOutput(TEXT("Max"));
    }
    static UObject* StaticClass() { static UMaterialExpressionPreSkinnedLocalBounds P; return &P; }
    const wchar_t* GetClassName() const override { return L"UMaterialExpressionPreSkinnedLocalBounds"; }
};
class UMaterialExpressionSingleLayerWaterMaterialOutput : public UMaterialExpression {
public:
    FExpressionInput ScatteringCoefficients;
    FExpressionInput AbsorptionCoefficients;
    FExpressionInput PhaseG;
    FExpressionInput ColorScaleBehindWater;
    UMaterialExpressionSingleLayerWaterMaterialOutput() {
        RegInput(TEXT("ScatteringCoefficients"), &ScatteringCoefficients, false);
        RegInput(TEXT("AbsorptionCoefficients"), &AbsorptionCoefficients, false);
        RegInput(TEXT("PhaseG"), &PhaseG, false);
        RegInput(TEXT("ColorScaleBehindWater"), &ColorScaleBehindWater, false);
    }
    static UObject* StaticClass() { static UMaterialExpressionSingleLayerWaterMaterialOutput P; return &P; }
    const wchar_t* GetClassName() const override { return L"UMaterialExpressionSingleLayerWaterMaterialOutput"; }
};
struct FCustomInput {
    FName InputName;
    FExpressionInput Input;
};
class UMaterialExpressionCustom : public UMaterialExpression {
public:
    FString Code;
    TEnumAsByte<ECustomMaterialOutputType> OutputType = CMOT_Float3;
    FString Description = TEXT("Custom");
    TArray<FCustomInput> Inputs;
    void RebuildOutputs() {
        NamedInputSlots.Empty();
        UniqueInputs.Empty();
        for (FCustomInput& CI : Inputs) {
            RegInput(*CI.InputName.ToString(), &CI.Input);
        }
    }
    FExpressionInput* FindInputSlot(const FString& Pin) const override {
        for (const FCustomInput& CI : Inputs) {
            if (CI.InputName.ToString().Equals(Pin, ESearchCase::IgnoreCase))
                return const_cast<FExpressionInput*>(&CI.Input);
        }
        return UMaterialExpression::FindInputSlot(Pin);
    }
    FString FindPinNameForPtr(const FExpressionInput* Ptr) const override {
        for (const FCustomInput& CI : Inputs) {
            if (&CI.Input == Ptr) return CI.InputName.ToString();
        }
        return UMaterialExpression::FindPinNameForPtr(Ptr);
    }
    bool ConnectInput(const FString& DstPin, UMaterialExpression* From, const FString& FromPin) override {
        RebuildOutputs();
        return UMaterialExpression::ConnectInput(DstPin, From, FromPin);
    }
    static UObject* StaticClass() { static UMaterialExpressionCustom P; return &P; }
    const wchar_t* GetClassName() const override { return L"UMaterialExpressionCustom"; }
};

class UMaterialExpressionNamedRerouteBase : public UMaterialExpression {
public:
    static UObject* StaticClass() { static UMaterialExpressionNamedRerouteBase P; return &P; }
    const wchar_t* GetClassName() const override { return L"UMaterialExpressionNamedRerouteBase"; }
};
class UMaterialExpressionNamedRerouteDeclaration : public UMaterialExpressionNamedRerouteBase {
public:
    FName Name;
    FGuid VariableGuid;
    FLinearColor NodeColor = FLinearColor::White;
    FExpressionInput Input;
    UMaterialExpressionNamedRerouteDeclaration() { RegInput(TEXT("Input"), &Input); }
    static UObject* StaticClass() { static UMaterialExpressionNamedRerouteDeclaration P; return &P; }
    const wchar_t* GetClassName() const override { return L"UMaterialExpressionNamedRerouteDeclaration"; }
};
class UMaterialExpressionNamedRerouteUsage : public UMaterialExpressionNamedRerouteBase {
public:
    UMaterialExpressionNamedRerouteDeclaration* Declaration = nullptr;
    FGuid DeclarationGuid;
    static UObject* StaticClass() { static UMaterialExpressionNamedRerouteUsage P; return &P; }
    const wchar_t* GetClassName() const override { return L"UMaterialExpressionNamedRerouteUsage"; }
};
DECL_EXPR(UMaterialExpressionComment, , FString Text; int32 SizeX = 200; int32 SizeY = 120; FLinearColor CommentColor = FLinearColor::White; bool bCommentBubbleVisible = false;)
DECL_EXPR(UMaterialExpressionFunctionInput, , FName InputName; EFunctionInputType InputType = FunctionInput_Vector3; bool bUsePreviewValueAsDefault = false; FVector4f PreviewValue;)
DECL_EXPR(UMaterialExpressionFunctionOutput, RegInput(TEXT("A"), &A);, FName OutputName; FExpressionInput A;)
struct FFunctionExpressionInput { UMaterialExpressionFunctionInput* ExpressionInput = nullptr; FExpressionInput Input; };
class UMaterialExpressionMaterialFunctionCall : public UMaterialExpression {
public:
    UMaterialFunction* MaterialFunction = nullptr;
    TArray<FFunctionExpressionInput> FunctionInputs;
    bool SetMaterialFunction(UMaterialFunction* MF) { MaterialFunction = MF; return true; }
    static UObject* StaticClass() { static UMaterialExpressionMaterialFunctionCall P; return &P; }
    const wchar_t* GetClassName() const override { return L"UMaterialExpressionMaterialFunctionCall"; }
};

inline UClass* StaticLoadClass(UClass*, UObject*, const wchar_t* Path) {
    if (Path && std::wcsstr(Path, L"MaterialExpressionScreenPosition")) return UMaterialExpressionScreenPosition::StaticClass();
    if (Path && std::wcsstr(Path, L"MaterialExpressionSceneDepth")) return UMaterialExpressionSceneDepth::StaticClass();
    if (Path && std::wcsstr(Path, L"MaterialExpressionParticleMacroUV")) return UMaterialExpressionParticleMacroUV::StaticClass();
    if (Path && std::wcsstr(Path, L"MaterialExpressionRuntimeVirtualTextureSampleParameter")) return UMaterialExpressionRuntimeVirtualTextureSampleParameter::StaticClass();
    if (Path && std::wcsstr(Path, L"MaterialExpressionRuntimeVirtualTextureSample")) return UMaterialExpressionRuntimeVirtualTextureSample::StaticClass();
    if (Path && std::wcsstr(Path, L"MaterialExpressionTextureSampleParameterVolume")) return UMaterialExpressionTextureSampleParameterVolume::StaticClass();
    return nullptr;
}

struct FMaterialShadingModelField {
    EMaterialShadingModel M = MSM_DefaultLit;
    bool HasShadingModel(EMaterialShadingModel Check) const { return M == Check; }
};

struct FMaterialExpressionCollection {
    TArray<UMaterialExpression*> Expressions;
    TArray<UMaterialExpressionComment*> EditorComments;
    void AddExpression(UMaterialExpression* E) {
        if (!E) return;
        if (!Expressions.Contains(E)) {
            E->Id = Expressions.Num();
            Expressions.Add(E);
        }
    }
    void RemoveExpression(UMaterialExpression* E) {
        Expressions.Remove(E);
    }
    void AddComment(UMaterialExpressionComment* C) {
        if (C && !EditorComments.Contains(C)) EditorComments.Add(C);
    }
    void Empty() {
        Expressions.Empty();
        EditorComments.Empty();
    }
};

class UMaterialEditorOnlyData {
public:
    FExpressionInput BaseColor;
    FExpressionInput Metallic;
    FExpressionInput Specular;
    FExpressionInput Roughness;
    FExpressionInput Anisotropy;
    FExpressionInput EmissiveColor;
    FExpressionInput Opacity;
    FExpressionInput OpacityMask;
    FExpressionInput Normal;
    FExpressionInput Tangent;
    FExpressionInput WorldPositionOffset;
    FExpressionInput SubsurfaceColor;
    FExpressionInput CustomData0;
    FExpressionInput CustomData1;
    FExpressionInput AmbientOcclusion;
    FExpressionInput Refraction;
    FExpressionInput PixelDepthOffset;
    FExpressionInput ShadingModelFromMaterialExpression;
    FExpressionInput CustomizedUVs[8];

    FExpressionInput* GetInputForProperty(EMaterialProperty Prop) {
        switch (Prop) {
            case MP_BaseColor: return &BaseColor;
            case MP_Metallic: return &Metallic;
            case MP_Specular: return &Specular;
            case MP_Roughness: return &Roughness;
            case MP_Anisotropy: return &Anisotropy;
            case MP_EmissiveColor: return &EmissiveColor;
            case MP_Opacity: return &Opacity;
            case MP_OpacityMask: return &OpacityMask;
            case MP_Normal: return &Normal;
            case MP_Tangent: return &Tangent;
            case MP_WorldPositionOffset: return &WorldPositionOffset;
            case MP_SubsurfaceColor: return &SubsurfaceColor;
            case MP_CustomData0: return &CustomData0;
            case MP_CustomData1: return &CustomData1;
            case MP_AmbientOcclusion: return &AmbientOcclusion;
            case MP_Refraction: return &Refraction;
            case MP_CustomizedUVs0: return &CustomizedUVs[0];
            case MP_CustomizedUVs1: return &CustomizedUVs[1];
            case MP_CustomizedUVs2: return &CustomizedUVs[2];
            case MP_CustomizedUVs3: return &CustomizedUVs[3];
            case MP_PixelDepthOffset: return &PixelDepthOffset;
            case MP_ShadingModel: return &ShadingModelFromMaterialExpression;
            default: return nullptr;
        }
    }
};

class UMaterial : public UObject {
public:
    FString Name;
    TEnumAsByte<EBlendMode> BlendMode = BLEND_Opaque;
    TEnumAsByte<EMaterialDomain> MaterialDomain = MD_Surface;
    EMaterialShadingModel ShadingModel = MSM_DefaultLit;
    ERefractionMode::Type RefractionMethod = ERefractionMode::RM_IndexOfRefraction;
    TEnumAsByte<ETranslucencyLightingMode> TranslucencyLightingMode = TLM_Surface;
    int32 NumCustomizedUVs = 0;
    bool TwoSided = false;
    bool DitherOpacityMask = false;
    bool bTangentSpaceNormal = true;
    bool bCastDynamicShadowAsMasked = false;
    float OpacityMaskClipValue = 0.3333f;
    UMaterialEditorOnlyData EditorOnlyData;
    FMaterialExpressionCollection Collection;
    TArray<UMaterialExpression*> OwnedAllocated;
    TMap<int32, FExprInputLink> PropertyLinks;
    TArray<FString> FailedConnects;

    FString GetName() const override { return Name; }
    UMaterialEditorOnlyData* GetEditorOnlyData() { return &EditorOnlyData; }
    const UMaterialEditorOnlyData* GetEditorOnlyData() const { return &EditorOnlyData; }
    FMaterialExpressionCollection& GetExpressionCollection() { return Collection; }
    TConstArrayView<UMaterialExpression*> GetExpressions() const {
        return TConstArrayView<UMaterialExpression*>{Collection.Expressions.Vec.data(), Collection.Expressions.Num()};
    }
    TArray<UMaterialExpression*>& GetExpressionsRef() { return Collection.Expressions; }
    void SetShadingModel(EMaterialShadingModel M) { ShadingModel = M; }
    bool IsShadingModelFromMaterialExpression() const { return ShadingModel == MSM_FromMaterialExpression; }
    void RebuildShadingModelField() {}
    FMaterialShadingModelField GetShadingModels() const { return {ShadingModel}; }
    void PreEditChange(UObject*) {}
    void PostEditChange() {}
    void MarkPackageDirty() {}
    ~UMaterial() {
        TArray<UMaterialExpression*> All;
        for (auto* e : Collection.Expressions) if (e && !All.Contains(e)) All.Add(e);
        for (auto* e : OwnedAllocated) if (e && !All.Contains(e)) All.Add(e);
        for (auto* e : All) delete e;
    }
};

class UMaterialFunction : public UObject {
public:
    FString Name;
    FMaterialExpressionCollection Collection;
    FString GetName() const override { return Name; }
    FMaterialExpressionCollection& GetExpressionCollection() { return Collection; }
    TConstArrayView<UMaterialExpression*> GetExpressions() const {
        return TConstArrayView<UMaterialExpression*>{Collection.Expressions.Vec.data(), Collection.Expressions.Num()};
    }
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
        else if (Cls == UMaterialExpressionCrossProduct::StaticClass()) E = new UMaterialExpressionCrossProduct();
        else if (Cls == UMaterialExpressionNormalize::StaticClass()) E = new UMaterialExpressionNormalize();
        else if (Cls == UMaterialExpressionLength::StaticClass()) E = new UMaterialExpressionLength();
        else if (Cls == UMaterialExpressionDistance::StaticClass()) E = new UMaterialExpressionDistance();
        else if (Cls == UMaterialExpressionSmoothStep::StaticClass()) E = new UMaterialExpressionSmoothStep();
        else if (Cls == UMaterialExpressionInverseLinearInterpolate::StaticClass()) E = new UMaterialExpressionInverseLinearInterpolate();
        else if (Cls == UMaterialExpressionSphereMask::StaticClass()) E = new UMaterialExpressionSphereMask();
        else if (Cls == UMaterialExpressionReflectionVectorWS::StaticClass()) E = new UMaterialExpressionReflectionVectorWS();
        else if (Cls == UMaterialExpressionSign::StaticClass()) E = new UMaterialExpressionSign();
        else if (Cls == UMaterialExpressionExponential2::StaticClass()) E = new UMaterialExpressionExponential2();
        else if (Cls == UMaterialExpressionExponential::StaticClass()) E = new UMaterialExpressionExponential();
        else if (Cls == UMaterialExpressionLogarithm::StaticClass()) E = new UMaterialExpressionLogarithm();
        else if (Cls == UMaterialExpressionLogarithm10::StaticClass()) E = new UMaterialExpressionLogarithm10();
        else if (Cls == UMaterialExpressionArccosine::StaticClass()) E = new UMaterialExpressionArccosine();
        else if (Cls == UMaterialExpressionArccosineFast::StaticClass()) E = new UMaterialExpressionArccosineFast();
        else if (Cls == UMaterialExpressionArctangent2Fast::StaticClass()) E = new UMaterialExpressionArctangent2Fast();
        else if (Cls == UMaterialExpressionMin::StaticClass()) E = new UMaterialExpressionMin();
        else if (Cls == UMaterialExpressionMax::StaticClass()) E = new UMaterialExpressionMax();
        else if (Cls == UMaterialExpressionClamp::StaticClass()) E = new UMaterialExpressionClamp();
        else if (Cls == UMaterialExpressionIf::StaticClass()) E = new UMaterialExpressionIf();
        else if (Cls == UMaterialExpressionSaturate::StaticClass()) E = new UMaterialExpressionSaturate();
        else if (Cls == UMaterialExpressionPanner::StaticClass()) E = new UMaterialExpressionPanner();
        else if (Cls == UMaterialExpressionDeriveNormalZ::StaticClass()) E = new UMaterialExpressionDeriveNormalZ();
        else if (Cls == UMaterialExpressionReroute::StaticClass()) E = new UMaterialExpressionReroute();
        else if (Cls == UMaterialExpressionAbs::StaticClass()) E = new UMaterialExpressionAbs();
        else if (Cls == UMaterialExpressionOneMinus::StaticClass()) E = new UMaterialExpressionOneMinus();
        else if (Cls == UMaterialExpressionConstantBiasScale::StaticClass()) E = new UMaterialExpressionConstantBiasScale();
        else if (Cls == UMaterialExpressionFrac::StaticClass()) E = new UMaterialExpressionFrac();
        else if (Cls == UMaterialExpressionFloor::StaticClass()) E = new UMaterialExpressionFloor();
        else if (Cls == UMaterialExpressionCeil::StaticClass()) E = new UMaterialExpressionCeil();
        else if (Cls == UMaterialExpressionRound::StaticClass()) E = new UMaterialExpressionRound();
        else if (Cls == UMaterialExpressionTruncate::StaticClass()) E = new UMaterialExpressionTruncate();
        else if (Cls == UMaterialExpressionTruncateLWC::StaticClass()) E = new UMaterialExpressionTruncateLWC();
        else if (Cls == UMaterialExpressionFmod::StaticClass()) E = new UMaterialExpressionFmod();
        else if (Cls == UMaterialExpressionStep::StaticClass()) E = new UMaterialExpressionStep();
        else if (Cls == UMaterialExpressionLinearInterpolate::StaticClass()) E = new UMaterialExpressionLinearInterpolate();
        else if (Cls == UMaterialExpressionSine::StaticClass()) E = new UMaterialExpressionSine();
        else if (Cls == UMaterialExpressionCosine::StaticClass()) E = new UMaterialExpressionCosine();
        else if (Cls == UMaterialExpressionDesaturation::StaticClass()) E = new UMaterialExpressionDesaturation();
        else if (Cls == UMaterialExpressionFresnel::StaticClass()) E = new UMaterialExpressionFresnel();
        else if (Cls == UMaterialExpressionConstant::StaticClass()) E = new UMaterialExpressionConstant();
        else if (Cls == UMaterialExpressionConstant2Vector::StaticClass()) E = new UMaterialExpressionConstant2Vector();
        else if (Cls == UMaterialExpressionConstant3Vector::StaticClass()) E = new UMaterialExpressionConstant3Vector();
        else if (Cls == UMaterialExpressionConstant4Vector::StaticClass()) E = new UMaterialExpressionConstant4Vector();
        else if (Cls == UMaterialExpressionScalarParameter::StaticClass()) E = new UMaterialExpressionScalarParameter();
        else if (Cls == UMaterialExpressionVectorParameter::StaticClass()) E = new UMaterialExpressionVectorParameter();
        else if (Cls == UMaterialExpressionCollectionParameter::StaticClass()) E = new UMaterialExpressionCollectionParameter();
        else if (Cls == UMaterialExpressionTextureSample::StaticClass()) E = new UMaterialExpressionTextureSample();
        else if (Cls == UMaterialExpressionTextureSampleParameter2D::StaticClass()) E = new UMaterialExpressionTextureSampleParameter2D();
        else if (Cls == UMaterialExpressionTextureSampleParameterVolume::StaticClass()) E = new UMaterialExpressionTextureSampleParameterVolume();
        else if (Cls == UMaterialExpressionRuntimeVirtualTextureSample::StaticClass()) E = new UMaterialExpressionRuntimeVirtualTextureSample();
        else if (Cls == UMaterialExpressionRuntimeVirtualTextureSampleParameter::StaticClass()) E = new UMaterialExpressionRuntimeVirtualTextureSampleParameter();
        else if (Cls == UMaterialExpressionTextureCoordinate::StaticClass()) E = new UMaterialExpressionTextureCoordinate();
        else if (Cls == UMaterialExpressionComponentMask::StaticClass()) E = new UMaterialExpressionComponentMask();
        else if (Cls == UMaterialExpressionAppendVector::StaticClass()) E = new UMaterialExpressionAppendVector();
        else if (Cls == UMaterialExpressionParticleColor::StaticClass()) E = new UMaterialExpressionParticleColor();
        else if (Cls == UMaterialExpressionDynamicParameter::StaticClass()) E = new UMaterialExpressionDynamicParameter();
        else if (Cls == UMaterialExpressionTime::StaticClass()) E = new UMaterialExpressionTime();
        else if (Cls == UMaterialExpressionVertexColor::StaticClass()) E = new UMaterialExpressionVertexColor();
        else if (Cls == UMaterialExpressionVertexNormalWS::StaticClass()) E = new UMaterialExpressionVertexNormalWS();
        else if (Cls == UMaterialExpressionVertexTangentWS::StaticClass()) E = new UMaterialExpressionVertexTangentWS();
        else if (Cls == UMaterialExpressionPixelNormalWS::StaticClass()) E = new UMaterialExpressionPixelNormalWS();
        else if (Cls == UMaterialExpressionTwoSidedSign::StaticClass()) E = new UMaterialExpressionTwoSidedSign();
        else if (Cls == UMaterialExpressionLogarithm2::StaticClass()) E = new UMaterialExpressionLogarithm2();
        else if (Cls == UMaterialExpressionWorldPosition::StaticClass()) E = new UMaterialExpressionWorldPosition();
        else if (Cls == UMaterialExpressionObjectPositionWS::StaticClass()) E = new UMaterialExpressionObjectPositionWS();
        else if (Cls == UMaterialExpressionActorPositionWS::StaticClass()) E = new UMaterialExpressionActorPositionWS();
        else if (Cls == UMaterialExpressionObjectRadius::StaticClass()) E = new UMaterialExpressionObjectRadius();
        else if (Cls == UMaterialExpressionCameraVectorWS::StaticClass()) E = new UMaterialExpressionCameraVectorWS();
        else if (Cls == UMaterialExpressionCameraPositionWS::StaticClass()) E = new UMaterialExpressionCameraPositionWS();
        else if (Cls == UMaterialExpressionPixelDepth::StaticClass()) E = new UMaterialExpressionPixelDepth();
        else if (Cls == UMaterialExpressionSceneDepth::StaticClass()) E = new UMaterialExpressionSceneDepth();
        else if (Cls == UMaterialExpressionPerInstanceFadeAmount::StaticClass()) E = new UMaterialExpressionPerInstanceFadeAmount();
        else if (Cls == UMaterialExpressionDepthFade::StaticClass()) E = new UMaterialExpressionDepthFade();
        else if (Cls == UMaterialExpressionSceneColor::StaticClass()) E = new UMaterialExpressionSceneColor();
        else if (Cls == UMaterialExpressionSceneTexture::StaticClass()) E = new UMaterialExpressionSceneTexture();
        else if (Cls == UMaterialExpressionTransform::StaticClass()) E = new UMaterialExpressionTransform();
        else if (Cls == UMaterialExpressionScreenPosition::StaticClass()) E = new UMaterialExpressionScreenPosition();
        else if (Cls == UMaterialExpressionParticleMacroUV::StaticClass()) E = new UMaterialExpressionParticleMacroUV();
        else if (Cls == UMaterialExpressionShadingModel::StaticClass()) E = new UMaterialExpressionShadingModel();
        else if (Cls == UMaterialExpressionDDX::StaticClass()) E = new UMaterialExpressionDDX();
        else if (Cls == UMaterialExpressionDDY::StaticClass()) E = new UMaterialExpressionDDY();
        else if (Cls == UMaterialExpressionViewProperty::StaticClass()) E = new UMaterialExpressionViewProperty();
        else if (Cls == UMaterialExpressionPreSkinnedPosition::StaticClass()) E = new UMaterialExpressionPreSkinnedPosition();
        else if (Cls == UMaterialExpressionPreSkinnedNormal::StaticClass()) E = new UMaterialExpressionPreSkinnedNormal();
        else if (Cls == UMaterialExpressionPreSkinnedLocalBounds::StaticClass()) E = new UMaterialExpressionPreSkinnedLocalBounds();
        else if (Cls == UMaterialExpressionObjectOrientation::StaticClass()) E = new UMaterialExpressionObjectOrientation();
        else if (Cls == UMaterialExpressionPerInstanceRandom::StaticClass()) E = new UMaterialExpressionPerInstanceRandom();
        else if (Cls == UMaterialExpressionSkyAtmosphereAerialPerspective::StaticClass()) E = new UMaterialExpressionSkyAtmosphereAerialPerspective();
        else if (Cls == UMaterialExpressionSkyAtmosphereDistantLightScatteredLuminance::StaticClass()) E = new UMaterialExpressionSkyAtmosphereDistantLightScatteredLuminance();
        else if (Cls == UMaterialExpressionSkyAtmosphereLightDirection::StaticClass()) E = new UMaterialExpressionSkyAtmosphereLightDirection();
        else if (Cls == UMaterialExpressionSkyAtmosphereLightIlluminanceOnGround::StaticClass()) E = new UMaterialExpressionSkyAtmosphereLightIlluminanceOnGround();
        else if (Cls == UMaterialExpressionSkyAtmosphereLightDiskLuminance::StaticClass()) E = new UMaterialExpressionSkyAtmosphereLightDiskLuminance();
        else if (Cls == UMaterialExpressionSkyAtmosphereViewLuminance::StaticClass()) E = new UMaterialExpressionSkyAtmosphereViewLuminance();
        else if (Cls == UMaterialExpressionSingleLayerWaterMaterialOutput::StaticClass()) E = new UMaterialExpressionSingleLayerWaterMaterialOutput();
        else if (Cls == UMaterialExpressionCustom::StaticClass()) E = new UMaterialExpressionCustom();
        if (E) {
            E->Material = Mat;
            E->MaterialExpressionEditorX = X;
            E->MaterialExpressionEditorY = Y;
            Mat->GetExpressionCollection().AddExpression(E);
            Mat->OwnedAllocated.Add(E);
        }
        return E;
    }
    static bool ConnectMaterialExpressions(UMaterialExpression* From, const FString& FromPin, UMaterialExpression* To, const FString& ToPin) {
        if (!From || !To) return false;
        return To->ConnectInput(ToPin, From, FromPin);
    }
    static bool ConnectMaterialProperty(UMaterialExpression* From, const FString& FromPin, EMaterialProperty Prop) {
        if (!From || !ActiveMaterial) return false;
        ActiveMaterial->PropertyLinks.Add((int32)Prop, {From, FromPin, TEXT("")});
        if (FExpressionInput* Slot = ActiveMaterial->EditorOnlyData.GetInputForProperty(Prop)) {
            int32 OutIdx = 0;
            uint32 M = 0, R = 0, G = 0, B = 0, A = 0;
            if (FromPin.Equals(TEXT("R"), ESearchCase::IgnoreCase) || FromPin.Equals(TEXT("X"), ESearchCase::IgnoreCase)) { OutIdx = 1; M = R = 1; }
            else if (FromPin.Equals(TEXT("G"), ESearchCase::IgnoreCase) || FromPin.Equals(TEXT("Y"), ESearchCase::IgnoreCase)) { OutIdx = 2; M = G = 1; }
            else if (FromPin.Equals(TEXT("B"), ESearchCase::IgnoreCase) || FromPin.Equals(TEXT("Z"), ESearchCase::IgnoreCase)) { OutIdx = 3; M = B = 1; }
            else if (FromPin.Equals(TEXT("A"), ESearchCase::IgnoreCase) || FromPin.Equals(TEXT("W"), ESearchCase::IgnoreCase)) { OutIdx = 4; M = A = 1; }
            else if (FromPin.Equals(TEXT("RGB"), ESearchCase::IgnoreCase)) { OutIdx = 0; M = R = G = B = 1; }
            else if (FromPin.Equals(TEXT("RGBA"), ESearchCase::IgnoreCase)) { OutIdx = 5; M = R = G = B = A = 1; }
            else if (!FromPin.IsEmpty()) {
                const TArray<FExpressionOutput>& Outs = From->GetOutputs();
                for (int32 oi = 0; oi < Outs.Num(); ++oi) {
                    if (Outs[oi].OutputName.ToString().Equals(FromPin, ESearchCase::IgnoreCase)) {
                        OutIdx = oi;
                        break;
                    }
                }
            }
            Slot->Connect(OutIdx, From);
            Slot->SetMask(M, R, G, B, A);
        }
        return true;
    }
    static void DeleteAllMaterialExpressions(UMaterial* Mat) {
        if (!Mat) return;
        for (auto* e : Mat->OwnedAllocated) delete e;
        Mat->OwnedAllocated.Empty();
        Mat->Collection.Empty();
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
template<typename T> T* NewObject(UObject* Outer = nullptr) {
    T* Obj = new T();
    if constexpr (std::is_base_of_v<UObject, T>) Obj->Outer = Outer;
    if constexpr (std::is_base_of_v<UMaterialExpression, T>) {
        if (auto* Mat = dynamic_cast<UMaterial*>(Outer)) {
            Obj->Material = Mat;
            Mat->OwnedAllocated.Add(Obj);
        } else if (auto* MF = dynamic_cast<UMaterialFunction*>(Outer)) {
            Obj->Function = MF;
        }
    }
    return Obj;
}
class UMaterialFactoryNew : public UObject { public: UMaterial* FactoryCreateNew(UObject*, UObject*, FName, int32, UObject*, void*) { return new UMaterial(); } };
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
    static FString PackagePathToDestFolder(const FString& PkgPath, const FString& BaseDest) {
        return BaseDest;
    }
    static TSharedPtr<FJsonObject> LoadJsonObjectFromFile(const FString& Path) {
        FString Txt;
        if (!FFileHelper::LoadFileToString(Txt, *Path)) return nullptr;
        TSharedPtr<FJsonObject> Obj;
        auto Reader = TJsonReaderFactory<>::Create(Txt);
        if (!FJsonSerializer::Deserialize(Reader, Obj) || !Obj.IsValid()) return nullptr;
        return Obj;
    }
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

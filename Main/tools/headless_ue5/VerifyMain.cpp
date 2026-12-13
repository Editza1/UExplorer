#include "UE5Mocks.h"
#include "UExplorerShaderTranslator.h"
#include <array>
#include <iomanip>

struct FVec4 {
    float v[4] = {0, 0, 0, 0};
    float operator[](int i) const { return v[i]; }
    float& operator[](int i) { return v[i]; }
};

struct FTestEnv {
    float u = 0, v = 0;
    float cam[3] = {0, 0, 1};
    float wpos[3] = {0, 0, 0};
    float opos[3] = {120, -30, 15};
    float oscale[3] = {2.5f, 2.5f, 2.5f};
    float vcol[4] = {0, 0, 0, 1};
    float time = 1.0f;
    int k = 0;
};

static FVec4 SampleTex(const FString& TexName, float su, float sv, int kk) {
    // Deterministic hash matching verify_material.py
    float r = 0.15f + 0.7f * (std::sin(su * 12.3f + kk) * 0.5f + 0.5f);
    float g = 0.15f + 0.7f * (std::cos(sv * 9.7f + kk) * 0.5f + 0.5f);
    float b = 0.15f + 0.7f * (std::sin((su + sv) * 7.1f + kk * 0.37f) * 0.5f + 0.5f);
    float a = 0.8f;
    if (TexName.EndsWith(TEXT("_N"), ESearchCase::IgnoreCase)) {
        r = 0.5f + 0.2f * std::sin(su * 5.0f);
        g = 0.5f + 0.2f * std::cos(sv * 5.0f);
        b = 0.95f;
        // SAMPLERTYPE_Normal unpacks [0,1] -> [-1,1]
        r = r * 2.0f - 1.0f;
        g = g * 2.0f - 1.0f;
        b = b * 2.0f - 1.0f;
    }
    return {r, g, b, a};
}

static FVec4 EvalExpr(const UMaterialExpression* E, const FString& OutPin, const FTestEnv& Env, std::map<const UMaterialExpression*, FVec4>& Memo, int& OutCh);

static FVec4 EvalInput(const UMaterialExpression* E, const FString& PinName, float DefaultScalar, const FTestEnv& Env, std::map<const UMaterialExpression*, FVec4>& Memo, int& OutCh) {
    const FExprInputLink* L = PinName.IsEmpty() ? E->FindFirstInput() : E->FindInput(PinName);
    if (!L || !L->Src) {
        OutCh = 1;
        return {DefaultScalar, DefaultScalar, DefaultScalar, DefaultScalar};
    }
    return EvalExpr(L->Src, L->SrcPin, Env, Memo, OutCh);
}

static FVec4 SlicePin(FVec4 Val, int SrcCh, const FString& OutPin, int& OutCh) {
    if (OutPin.Equals(TEXT("R"), ESearchCase::IgnoreCase) || OutPin.Equals(TEXT("X"), ESearchCase::IgnoreCase)) { OutCh = 1; return {Val[0], Val[0], Val[0], Val[0]}; }
    if (OutPin.Equals(TEXT("G"), ESearchCase::IgnoreCase) || OutPin.Equals(TEXT("Y"), ESearchCase::IgnoreCase)) { OutCh = 1; return {Val[1], Val[1], Val[1], Val[1]}; }
    if (OutPin.Equals(TEXT("B"), ESearchCase::IgnoreCase) || OutPin.Equals(TEXT("Z"), ESearchCase::IgnoreCase)) { OutCh = 1; return {Val[2], Val[2], Val[2], Val[2]}; }
    if (OutPin.Equals(TEXT("A"), ESearchCase::IgnoreCase) || OutPin.Equals(TEXT("W"), ESearchCase::IgnoreCase)) { OutCh = 1; return {Val[3], Val[3], Val[3], Val[3]}; }
    if (OutPin.Equals(TEXT("RGB"), ESearchCase::IgnoreCase)) { OutCh = 3; return {Val[0], Val[1], Val[2], Val[0]}; }
    OutCh = SrcCh;
    return Val;
}

static FVec4 EvalExpr(const UMaterialExpression* E, const FString& OutPin, const FTestEnv& Env, std::map<const UMaterialExpression*, FVec4>& Memo, int& OutCh) {
    if (!E) { OutCh = 1; return {0, 0, 0, 0}; }
    FVec4 Res{};
    int BaseCh = 1;

    if (auto* C = dynamic_cast<const UMaterialExpressionConstant*>(E)) {
        Res = {C->R, C->R, C->R, C->R}; BaseCh = 1;
    } else if (auto* C2 = dynamic_cast<const UMaterialExpressionConstant2Vector*>(E)) {
        Res = {C2->R, C2->G, 0, 0}; BaseCh = 2;
    } else if (auto* C3 = dynamic_cast<const UMaterialExpressionConstant3Vector*>(E)) {
        Res = {C3->Constant.R, C3->Constant.G, C3->Constant.B, 1.0f}; BaseCh = 3;
    } else if (auto* C4 = dynamic_cast<const UMaterialExpressionConstant4Vector*>(E)) {
        Res = {C4->Constant.R, C4->Constant.G, C4->Constant.B, C4->Constant.A}; BaseCh = 4;
    } else if (auto* SP = dynamic_cast<const UMaterialExpressionScalarParameter*>(E)) {
        Res = {SP->DefaultValue, SP->DefaultValue, SP->DefaultValue, SP->DefaultValue}; BaseCh = 1;
    } else if (auto* VP = dynamic_cast<const UMaterialExpressionVectorParameter*>(E)) {
        Res = {VP->DefaultValue.R, VP->DefaultValue.G, VP->DefaultValue.B, VP->DefaultValue.A}; BaseCh = 3;
    } else if (auto* TC = dynamic_cast<const UMaterialExpressionTextureCoordinate*>(E)) {
        float m = (TC->CoordinateIndex == 0) ? 1.0f : (TC->CoordinateIndex <= 2) ? 0.5f : 0.25f;
        Res = {Env.u * m, Env.v * m, 0, 0}; BaseCh = 2;
    } else if (dynamic_cast<const UMaterialExpressionVertexColor*>(E)) {
        Res = {Env.vcol[0], Env.vcol[1], Env.vcol[2], Env.vcol[3]}; BaseCh = 3;
    } else if (dynamic_cast<const UMaterialExpressionParticleColor*>(E)) {
        Res = {1, 1, 1, 1}; BaseCh = 4;
    } else if (dynamic_cast<const UMaterialExpressionCameraPositionWS*>(E)) {
        Res = {Env.wpos[0] + Env.cam[0]*200.0f, Env.wpos[1] + Env.cam[1]*200.0f, Env.wpos[2] + Env.cam[2]*200.0f, 1}; BaseCh = 3;
    } else if (dynamic_cast<const UMaterialExpressionScreenPosition*>(E)) {
        Res = {-Env.cam[0]*200.0f, -Env.cam[1]*200.0f, 0, 0}; BaseCh = 2;
    } else if (dynamic_cast<const UMaterialExpressionPixelDepth*>(E)) {
        Res = {200, 200, 200, 200}; BaseCh = 1;
    } else if (dynamic_cast<const UMaterialExpressionDepthFade*>(E)) {
        Res = {1, 1, 1, 1}; BaseCh = 1;
    } else if (dynamic_cast<const UMaterialExpressionVertexNormalWS*>(E)) {
        Res = {0, 0, 1, 1}; BaseCh = 3;
    } else if (dynamic_cast<const UMaterialExpressionVertexTangentWS*>(E)) {
        Res = {1, 0, 0, 0}; BaseCh = 3;
    } else if (dynamic_cast<const UMaterialExpressionCameraVectorWS*>(E)) {
        Res = {Env.cam[0], Env.cam[1], Env.cam[2], 0}; BaseCh = 3;
    } else if (dynamic_cast<const UMaterialExpressionWorldPosition*>(E)) {
        Res = {Env.wpos[0], Env.wpos[1], Env.wpos[2], 0}; BaseCh = 3;
    } else if (dynamic_cast<const UMaterialExpressionObjectPositionWS*>(E)) {
        Res = {Env.opos[0], Env.opos[1], Env.opos[2], 0}; BaseCh = 3;
    } else if (dynamic_cast<const UMaterialExpressionObjectRadius*>(E)) {
        Res = {1, 1, 1, 1}; BaseCh = 1;
    } else if (dynamic_cast<const UMaterialExpressionTime*>(E)) {
        Res = {Env.time, Env.time, Env.time, Env.time}; BaseCh = 1;
    } else if (dynamic_cast<const UMaterialExpressionTwoSidedSign*>(E)) {
        Res = {1, 1, 1, 1}; BaseCh = 1;
    } else if (auto* Tex = dynamic_cast<const UMaterialExpressionTextureSampleParameter2D*>(E)) {
        int chU = 2;
        FVec4 uv = E->FindInput(TEXT("UVs")) ? EvalInput(E, TEXT("UVs"), 0.0f, Env, Memo, chU) : FVec4{Env.u, Env.v, 0, 0};
        Res = SampleTex(Tex->Texture ? Tex->Texture->Name : Tex->ParameterName.ToString(), uv[0], uv[1], Env.k);
        BaseCh = 3;
    } else if (auto* CM = dynamic_cast<const UMaterialExpressionComponentMask*>(E)) {
        int ch = 1;
        FVec4 S = EvalInput(E, TEXT(""), 0.0f, Env, Memo, ch);
        int idx = 0;
        if (CM->R) Res[idx++] = S[0];
        if (CM->G) Res[idx++] = S[1];
        if (CM->B) Res[idx++] = S[2];
        if (CM->A) Res[idx++] = S[3];
        BaseCh = std::max(1, idx);
        for (int i = idx; i < 4; ++i) Res[i] = idx > 0 ? Res[idx - 1] : 0.0f;
    } else if (dynamic_cast<const UMaterialExpressionAppendVector*>(E)) {
        int ca = 1, cb = 1;
        FVec4 A = EvalInput(E, TEXT("A"), 0.0f, Env, Memo, ca);
        FVec4 B = EvalInput(E, TEXT("B"), 0.0f, Env, Memo, cb);
        int pos = 0;
        for (int i = 0; i < ca && pos < 4; ++i) Res[pos++] = A[i];
        for (int i = 0; i < cb && pos < 4; ++i) Res[pos++] = B[i];
        BaseCh = std::max(1, pos);
    } else if (auto* Add = dynamic_cast<const UMaterialExpressionAdd*>(E)) {
        int ca = 1, cb = 1;
        FVec4 A = EvalInput(E, TEXT("A"), Add->ConstA, Env, Memo, ca);
        FVec4 B = EvalInput(E, TEXT("B"), Add->ConstB, Env, Memo, cb);
        BaseCh = std::max(ca, cb);
        for (int i = 0; i < 4; ++i) Res[i] = A[i] + B[i];
    } else if (auto* Sub = dynamic_cast<const UMaterialExpressionSubtract*>(E)) {
        int ca = 1, cb = 1;
        FVec4 A = EvalInput(E, TEXT("A"), Sub->ConstA, Env, Memo, ca);
        FVec4 B = EvalInput(E, TEXT("B"), Sub->ConstB, Env, Memo, cb);
        BaseCh = std::max(ca, cb);
        for (int i = 0; i < 4; ++i) Res[i] = A[i] - B[i];
    } else if (auto* Mul = dynamic_cast<const UMaterialExpressionMultiply*>(E)) {
        int ca = 1, cb = 1;
        FVec4 A = EvalInput(E, TEXT("A"), Mul->ConstA, Env, Memo, ca);
        FVec4 B = EvalInput(E, TEXT("B"), Mul->ConstB, Env, Memo, cb);
        BaseCh = std::max(ca, cb);
        for (int i = 0; i < 4; ++i) Res[i] = A[i] * B[i];
    } else if (auto* Div = dynamic_cast<const UMaterialExpressionDivide*>(E)) {
        int ca = 1, cb = 1;
        FVec4 A = EvalInput(E, TEXT("A"), Div->ConstA, Env, Memo, ca);
        FVec4 B = EvalInput(E, TEXT("B"), Div->ConstB, Env, Memo, cb);
        BaseCh = std::max(ca, cb);
        for (int i = 0; i < 4; ++i) Res[i] = (std::fabs(B[i]) > 1e-12f) ? (A[i] / B[i]) : 0.0f;
    } else if (auto* MinE = dynamic_cast<const UMaterialExpressionMin*>(E)) {
        int ca = 1, cb = 1;
        FVec4 A = EvalInput(E, TEXT("A"), MinE->ConstA, Env, Memo, ca);
        FVec4 B = EvalInput(E, TEXT("B"), MinE->ConstB, Env, Memo, cb);
        BaseCh = std::max(ca, cb);
        for (int i = 0; i < 4; ++i) Res[i] = std::min(A[i], B[i]);
    } else if (auto* MaxE = dynamic_cast<const UMaterialExpressionMax*>(E)) {
        int ca = 1, cb = 1;
        FVec4 A = EvalInput(E, TEXT("A"), MaxE->ConstA, Env, Memo, ca);
        FVec4 B = EvalInput(E, TEXT("B"), MaxE->ConstB, Env, Memo, cb);
        BaseCh = std::max(ca, cb);
        for (int i = 0; i < 4; ++i) Res[i] = std::max(A[i], B[i]);
    } else if (auto* Pow = dynamic_cast<const UMaterialExpressionPower*>(E)) {
        int ca = 1, cb = 1;
        FVec4 A = EvalInput(E, TEXT("Base"), 0.0f, Env, Memo, ca);
        FVec4 B = EvalInput(E, TEXT("Exp"), Pow->ConstExponent, Env, Memo, cb);
        BaseCh = std::max(ca, cb);
        for (int i = 0; i < 4; ++i) Res[i] = (A[i] <= 0.0f) ? 0.0f : std::pow(A[i], B[i]);
    } else if (auto* Lerp = dynamic_cast<const UMaterialExpressionLinearInterpolate*>(E)) {
        int ca = 1, cb = 1, cal = 1;
        FVec4 A = EvalInput(E, TEXT("A"), Lerp->ConstA, Env, Memo, ca);
        FVec4 B = EvalInput(E, TEXT("B"), Lerp->ConstB, Env, Memo, cb);
        FVec4 Al = EvalInput(E, TEXT("Alpha"), Lerp->ConstAlpha, Env, Memo, cal);
        BaseCh = std::max(ca, cb);
        for (int i = 0; i < 4; ++i) Res[i] = A[i] + (B[i] - A[i]) * Al[i];
    } else if (dynamic_cast<const UMaterialExpressionDotProduct*>(E)) {
        int ca = 1, cb = 1;
        FVec4 A = EvalInput(E, TEXT("A"), 0.0f, Env, Memo, ca);
        FVec4 B = EvalInput(E, TEXT("B"), 0.0f, Env, Memo, cb);
        int lanes = std::max(ca, cb);
        float d = 0.0f;
        for (int i = 0; i < lanes; ++i) d += A[i] * B[i];
        Res = {d, d, d, d}; BaseCh = 1;
    } else if (dynamic_cast<const UMaterialExpressionSaturate*>(E)) {
        FVec4 A = EvalInput(E, TEXT(""), 0.0f, Env, Memo, BaseCh);
        for (int i = 0; i < 4; ++i) Res[i] = std::min(1.0f, std::max(0.0f, A[i]));
    } else if (dynamic_cast<const UMaterialExpressionAbs*>(E)) {
        FVec4 A = EvalInput(E, TEXT(""), 0.0f, Env, Memo, BaseCh);
        for (int i = 0; i < 4; ++i) Res[i] = std::fabs(A[i]);
    } else if (dynamic_cast<const UMaterialExpressionOneMinus*>(E)) {
        FVec4 A = EvalInput(E, TEXT(""), 0.0f, Env, Memo, BaseCh);
        for (int i = 0; i < 4; ++i) Res[i] = 1.0f - A[i];
    } else if (dynamic_cast<const UMaterialExpressionFrac*>(E)) {
        FVec4 A = EvalInput(E, TEXT(""), 0.0f, Env, Memo, BaseCh);
        for (int i = 0; i < 4; ++i) Res[i] = A[i] - std::floor(A[i]);
    } else if (dynamic_cast<const UMaterialExpressionFloor*>(E)) {
        FVec4 A = EvalInput(E, TEXT(""), 0.0f, Env, Memo, BaseCh);
        for (int i = 0; i < 4; ++i) Res[i] = std::floor(A[i]);
    } else if (dynamic_cast<const UMaterialExpressionCeil*>(E)) {
        FVec4 A = EvalInput(E, TEXT(""), 0.0f, Env, Memo, BaseCh);
        for (int i = 0; i < 4; ++i) Res[i] = std::ceil(A[i]);
    } else if (dynamic_cast<const UMaterialExpressionRound*>(E)) {
        FVec4 A = EvalInput(E, TEXT(""), 0.0f, Env, Memo, BaseCh);
        for (int i = 0; i < 4; ++i) Res[i] = std::round(A[i]);
    } else if (dynamic_cast<const UMaterialExpressionSquareRoot*>(E)) {
        FVec4 A = EvalInput(E, TEXT(""), 0.0f, Env, Memo, BaseCh);
        for (int i = 0; i < 4; ++i) Res[i] = std::sqrt(std::max(0.0f, A[i]));
    } else if (dynamic_cast<const UMaterialExpressionLogarithm2*>(E)) {
        FVec4 A = EvalInput(E, TEXT(""), 1.0f, Env, Memo, BaseCh);
        for (int i = 0; i < 4; ++i) Res[i] = std::log2(std::max(1e-12f, A[i]));
    } else if (auto* SinE = dynamic_cast<const UMaterialExpressionSine*>(E)) {
        FVec4 A = EvalInput(E, TEXT(""), 0.0f, Env, Memo, BaseCh);
        float k = UE_TWO_PI / std::max(1e-6f, SinE->Period);
        for (int i = 0; i < 4; ++i) Res[i] = std::sin(A[i] * k);
    } else if (auto* CosE = dynamic_cast<const UMaterialExpressionCosine*>(E)) {
        FVec4 A = EvalInput(E, TEXT(""), 0.0f, Env, Memo, BaseCh);
        float k = UE_TWO_PI / std::max(1e-6f, CosE->Period);
        for (int i = 0; i < 4; ++i) Res[i] = std::cos(A[i] * k);
    } else if (auto* IfE = dynamic_cast<const UMaterialExpressionIf*>(E)) {
        int ca = 1, cb = 1, ct = 1, ce = 1, cl = 1;
        float A = EvalInput(E, TEXT("A"), 0.0f, Env, Memo, ca)[0];
        float B = EvalInput(E, TEXT("B"), IfE->ConstB, Env, Memo, cb)[0];
        FVec4 Gt = EvalInput(E, TEXT("AGreaterThanB"), 0.0f, Env, Memo, ct);
        FVec4 Eq = E->FindInput(TEXT("AEqualsB")) ? EvalInput(E, TEXT("AEqualsB"), 0.0f, Env, Memo, ce) : Gt;
        FVec4 Lt = EvalInput(E, TEXT("ALessThanB"), 0.0f, Env, Memo, cl);
        BaseCh = std::max(ct, cl);
        Res = (A > B) ? Gt : (A < B) ? Lt : Eq;
    }

    return SlicePin(Res, BaseCh, OutPin, OutCh);
}

static void DumpTree(const UMaterialExpression* E, const FString& Pin, int Depth, const FTestEnv& Env) {
    if (!E || Depth > 8) return;
    std::map<const UMaterialExpression*, FVec4> Memo;
    int ch = 3;
    FVec4 V = EvalExpr(E, Pin, Env, Memo, ch);
    for (int i = 0; i < Depth; ++i) std::wprintf(L"  ");
    FString Extra;
    if (auto* SP = dynamic_cast<const UMaterialExpressionScalarParameter*>(E)) Extra = FString::Printf(TEXT(" name=%ls def=%.3f"), *SP->ParameterName.ToString(), SP->DefaultValue);
    if (auto* VP = dynamic_cast<const UMaterialExpressionVectorParameter*>(E)) Extra = FString::Printf(TEXT(" name=%ls"), *VP->ParameterName.ToString());
    if (auto* SinE = dynamic_cast<const UMaterialExpressionSine*>(E)) Extra = FString::Printf(TEXT(" period=%.3f"), SinE->Period);
    std::wprintf(L"%ls [%ls] (id=%d%ls) -> (%.3f, %.3f, %.3f)\n", E->GetClassName(), *Pin, E->Id, *Extra, V[0], V[1], V[2]);
    for (const auto& L : E->Inputs) {
        for (int i = 0; i < Depth; ++i) std::wprintf(L"  ");
        std::wprintf(L"  .%ls <-\n", *L.DstPin);
        DumpTree(L.Src, L.SrcPin, Depth + 1, Env);
    }
}

static FString JsonEscape(const FString& S) {
    FString Out;
    for (wchar_t c : S.Data) {
        if (c == L'\\') Out += TEXT("\\\\");
        else if (c == L'"') Out += TEXT("\\\"");
        else if (c == L'\n') Out += TEXT("\\n");
        else if (c == L'\r') Out += TEXT("\\r");
        else Out.AppendChar(c);
    }
    return Out;
}

static void DumpGraphJson(const UMaterial& Mat, const wchar_t* OutPath) {
    std::wostringstream ss;
    ss << std::setprecision(12);
    ss << L"{\n  \"Name\": \"" << JsonEscape(Mat.Name).Data << L"\",\n";
    ss << L"  \"BlendMode\": " << (int)Mat.BlendMode << L",\n";
    ss << L"  \"ShadingModel\": " << (int)Mat.ShadingModel << L",\n";
    ss << L"  \"TwoSided\": " << (Mat.TwoSided ? L"true" : L"false") << L",\n";
    ss << L"  \"Props\": {\n";
    bool firstP = true;
    for (const auto& KV : Mat.PropertyLinks) {
        if (!firstP) ss << L",\n";
        firstP = false;
        ss << L"    \"" << KV.Key << L"\": {\"id\": " << (KV.Value.Src ? KV.Value.Src->Id : -1)
           << L", \"pin\": \"" << JsonEscape(KV.Value.SrcPin).Data << L"\"}";
    }
    ss << L"\n  },\n  \"Nodes\": [\n";
    for (int i = 0; i < Mat.Expressions.Num(); ++i) {
        const UMaterialExpression* E = Mat.Expressions[i];
        ss << L"    {\"id\": " << E->Id << L", \"cls\": \"" << E->GetClassName() << L"\"";
        if (auto* C = dynamic_cast<const UMaterialExpressionConstant*>(E)) ss << L", \"r\": " << C->R;
        else if (auto* C2 = dynamic_cast<const UMaterialExpressionConstant2Vector*>(E)) ss << L", \"r\": " << C2->R << L", \"g\": " << C2->G;
        else if (auto* C3 = dynamic_cast<const UMaterialExpressionConstant3Vector*>(E)) ss << L", \"rgb\": [" << C3->Constant.R << L"," << C3->Constant.G << L"," << C3->Constant.B << L"]";
        else if (auto* C4 = dynamic_cast<const UMaterialExpressionConstant4Vector*>(E)) ss << L", \"rgba\": [" << C4->Constant.R << L"," << C4->Constant.G << L"," << C4->Constant.B << L"," << C4->Constant.A << L"]";
        else if (auto* SP = dynamic_cast<const UMaterialExpressionScalarParameter*>(E)) ss << L", \"name\": \"" << JsonEscape(SP->ParameterName.ToString()).Data << L"\", \"val\": " << SP->DefaultValue;
        else if (auto* VP = dynamic_cast<const UMaterialExpressionVectorParameter*>(E)) ss << L", \"name\": \"" << JsonEscape(VP->ParameterName.ToString()).Data << L"\", \"rgba\": [" << VP->DefaultValue.R << L"," << VP->DefaultValue.G << L"," << VP->DefaultValue.B << L"," << VP->DefaultValue.A << L"]";
        else if (auto* Tex = dynamic_cast<const UMaterialExpressionTextureSampleParameter2D*>(E)) ss << L", \"tex\": \"" << JsonEscape(Tex->Texture ? Tex->Texture->Name : Tex->ParameterName.ToString()).Data << L"\", \"stype\": " << (int)Tex->SamplerType;
        else if (auto* TC = dynamic_cast<const UMaterialExpressionTextureCoordinate*>(E)) ss << L", \"uv\": " << TC->CoordinateIndex;
        else if (auto* CM = dynamic_cast<const UMaterialExpressionComponentMask*>(E)) ss << L", \"mask\": [" << CM->R << L"," << CM->G << L"," << CM->B << L"," << CM->A << L"]";
        else if (auto* Add = dynamic_cast<const UMaterialExpressionAdd*>(E)) ss << L", \"ca\": " << Add->ConstA << L", \"cb\": " << Add->ConstB;
        else if (auto* Sub = dynamic_cast<const UMaterialExpressionSubtract*>(E)) ss << L", \"ca\": " << Sub->ConstA << L", \"cb\": " << Sub->ConstB;
        else if (auto* Mul = dynamic_cast<const UMaterialExpressionMultiply*>(E)) ss << L", \"ca\": " << Mul->ConstA << L", \"cb\": " << Mul->ConstB;
        else if (auto* Div = dynamic_cast<const UMaterialExpressionDivide*>(E)) ss << L", \"ca\": " << Div->ConstA << L", \"cb\": " << Div->ConstB;
        else if (auto* MinE = dynamic_cast<const UMaterialExpressionMin*>(E)) ss << L", \"ca\": " << MinE->ConstA << L", \"cb\": " << MinE->ConstB;
        else if (auto* MaxE = dynamic_cast<const UMaterialExpressionMax*>(E)) ss << L", \"ca\": " << MaxE->ConstA << L", \"cb\": " << MaxE->ConstB;
        else if (auto* Pow = dynamic_cast<const UMaterialExpressionPower*>(E)) ss << L", \"ce\": " << Pow->ConstExponent;
        else if (auto* Lerp = dynamic_cast<const UMaterialExpressionLinearInterpolate*>(E)) ss << L", \"ca\": " << Lerp->ConstA << L", \"cb\": " << Lerp->ConstB << L", \"cal\": " << Lerp->ConstAlpha;
        else if (auto* SinE = dynamic_cast<const UMaterialExpressionSine*>(E)) ss << L", \"per\": " << SinE->Period;
        else if (auto* CosE = dynamic_cast<const UMaterialExpressionCosine*>(E)) ss << L", \"per\": " << CosE->Period;
        else if (auto* IfE = dynamic_cast<const UMaterialExpressionIf*>(E)) ss << L", \"cb\": " << IfE->ConstB;
        else if (auto* Xf = dynamic_cast<const UMaterialExpressionTransform*>(E)) ss << L", \"st\": " << Xf->TransformSourceType << L", \"dt\": " << Xf->TransformType;
        else if (auto* CP = dynamic_cast<const UMaterialExpressionCollectionParameter*>(E)) {
            FLinearColor V(0,0,0,0);
            int MpcCh = 4;
            if (CP->Collection) {
                for (const auto& SP : CP->Collection->ScalarParameters) {
                    if (SP.ParameterName == CP->ParameterName) { V = FLinearColor(SP.DefaultValue, SP.DefaultValue, SP.DefaultValue, SP.DefaultValue); MpcCh = 1; break; }
                }
                if (MpcCh == 4) {
                    for (const auto& VP : CP->Collection->VectorParameters) {
                        if (VP.ParameterName == CP->ParameterName) { V = VP.DefaultValue; break; }
                    }
                }
            }
            ss << L", \"name\": \"" << JsonEscape(CP->ParameterName.ToString()).Data << L"\", \"ch\": " << MpcCh << L", \"rgba\": [" << V.R << L"," << V.G << L"," << V.B << L"," << V.A << L"]";
        }
        ss << L", \"in\": [";
        for (int j = 0; j < E->Inputs.Num(); ++j) {
            if (j > 0) ss << L",";
            ss << L"{\"dst\": \"" << JsonEscape(E->Inputs[j].DstPin).Data << L"\", \"id\": " << (E->Inputs[j].Src ? E->Inputs[j].Src->Id : -1) << L", \"src\": \"" << JsonEscape(E->Inputs[j].SrcPin).Data << L"\"}";
        }
        ss << L"]}";
        if (i + 1 < Mat.Expressions.Num()) ss << L",";
        ss << L"\n";
    }
    ss << L"  ]\n}\n";
    FFileHelper::SaveStringToFile(FString(ss.str()), OutPath);
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) {
        std::wprintf(L"Usage: verify_translator.exe <material_export_dir>\n");
        return 1;
    }
    FString Dir = argv[1];
    FString JsonStr, AsmStr;
    if (!FFileHelper::LoadFileToString(JsonStr, *(Dir + TEXT("/material.json")))) {
        std::wprintf(L"Failed to load material.json\n"); return 2;
    }
    if (!FFileHelper::LoadFileToString(AsmStr, *(Dir + TEXT("/pixel_shader.asm")))) {
        std::wprintf(L"Failed to load pixel_shader.asm\n"); return 3;
    }
    TSharedPtr<FJsonObject> MatObj;
    auto Reader = TJsonReaderFactory<>::Create(JsonStr);
    if (!FJsonSerializer::Deserialize(Reader, MatObj) || !MatObj) {
        std::wprintf(L"Failed to parse material.json\n"); return 4;
    }

    TMap<FString, UTexture2D*> ImportedTextures;
    TArray<UTexture2D*> OwnedTex;
    const TSharedPtr<FJsonObject>* TexObj = nullptr;
    if (MatObj->TryGetObjectField(TEXT("Textures"), TexObj) && TexObj && *TexObj) {
        for (const auto& KV : (*TexObj)->Values) {
            UTexture2D* T = new UTexture2D();
            T->Name = KV.Key;
            if (KV.Key.EndsWith(TEXT("_N"), ESearchCase::IgnoreCase) || KV.Key.EndsWith(TEXT("_Normal"), ESearchCase::IgnoreCase)) {
                T->CompressionSettings = TC_Normalmap; T->SRGB = false;
            } else if (KV.Key.EndsWith(TEXT("_M"), ESearchCase::IgnoreCase) || KV.Key.EndsWith(TEXT("_Mask"), ESearchCase::IgnoreCase)) {
                T->CompressionSettings = TC_Masks; T->SRGB = false;
            }
            ImportedTextures.Add(KV.Key, T);
            OwnedTex.Add(T);
        }
    }

    UMaterial Mat;
    Mat.Name = MatObj->GetStringField(TEXT("Name"));
    FString BlendStr, SmStr;
    if (MatObj->TryGetStringField(TEXT("BlendMode"), BlendStr)) {
        if (BlendStr.Contains(TEXT("Masked"))) Mat.BlendMode = BLEND_Masked;
        else if (BlendStr.Contains(TEXT("Translucent"))) Mat.BlendMode = BLEND_Translucent;
        else if (BlendStr.Contains(TEXT("Additive"))) Mat.BlendMode = BLEND_Additive;
        else if (BlendStr.Contains(TEXT("Modulate"))) Mat.BlendMode = BLEND_Modulate;
    }
    if (MatObj->TryGetStringField(TEXT("ShadingModel"), SmStr)) {
        if (SmStr.Contains(TEXT("Unlit"))) Mat.SetShadingModel(MSM_Unlit);
        else Mat.SetShadingModel(MSM_DefaultLit);
    }
    UMaterialEditingLibrary::ActiveMaterial = &Mat;
    bool bOk = FUExplorerShaderTranslator::TranslateMaterialShader(&Mat, AsmStr, MatObj, ImportedTextures);
    if (argc >= 4 && std::wcscmp(argv[2], L"--dump-json") == 0) {
        DumpGraphJson(Mat, argv[3]);
        for (auto* T : OwnedTex) delete T;
        return bOk ? 0 : 10;
    }
    std::wprintf(L"Translated '%ls': ok=%d exprs=%d\n", *Mat.Name, bOk ? 1 : 0, Mat.Expressions.Num());

    const FExprInputLink* EmissiveLink = Mat.PropertyLinks.Find((int32)MP_EmissiveColor);
    for (int k = 0; k < 6; ++k) {
        FTestEnv Env;
        Env.k = k;
        Env.u = 0.17f + 0.13f * k;
        Env.v = 0.23f + 0.11f * k;
        float cx = 0.2f * (k - 2), cy = -0.4f, cz = 0.85f;
        float cl = std::sqrt(cx*cx + cy*cy + cz*cz);
        Env.cam[0] = cx/cl; Env.cam[1] = cy/cl; Env.cam[2] = cz/cl;
        Env.wpos[0] = 100.0f + 30.0f*k; Env.wpos[1] = -50.0f + 20.0f*k; Env.wpos[2] = 10.0f*k;
        Env.vcol[0] = (k < 4) ? 0.15f * k : 0.0f;
        Env.time = 1.37f + 0.4f * k;

        if (k == 0 && EmissiveLink && EmissiveLink->Src) DumpTree(EmissiveLink->Src, EmissiveLink->SrcPin, 0, Env);

        FVec4 Out{}; int ch = 3;
        if (EmissiveLink && EmissiveLink->Src) {
            std::map<const UMaterialExpression*, FVec4> Memo;
            Out = EvalExpr(EmissiveLink->Src, EmissiveLink->SrcPin, Env, Memo, ch);
        }
        std::wprintf(L"CPP Sample %d: Emissive=(%.4f, %.4f, %.4f)\n", k, Out[0], Out[1], Out[2]);
    }

    for (auto* T : OwnedTex) delete T;
    return 0;
}

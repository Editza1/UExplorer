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

static FString ResolvePinFromInput(const UMaterialExpression* E, const FExpressionInput* In) {
    if (!In || !In->Expression) return TEXT("");
    FString S = E ? E->GetSrcPinForPtr(const_cast<FExpressionInput*>(In)) : TEXT("");
    if (!S.IsEmpty()) return S;
    if (In->Mask) {
        if (In->MaskR && !In->MaskG && !In->MaskB && !In->MaskA) return TEXT("R");
        if (!In->MaskR && In->MaskG && !In->MaskB && !In->MaskA) return TEXT("G");
        if (!In->MaskR && !In->MaskG && In->MaskB && !In->MaskA) return TEXT("B");
        if (!In->MaskR && !In->MaskG && !In->MaskB && In->MaskA) return TEXT("A");
        if (In->MaskR && In->MaskG && In->MaskB && !In->MaskA) return TEXT("RGB");
        if (In->MaskR && In->MaskG && In->MaskB && In->MaskA) return TEXT("RGBA");
    }
    if (In->Expression && In->Expression->Outputs.Num() > 0 &&
        In->OutputIndex >= 0 && In->OutputIndex < In->Expression->Outputs.Num()) {
        return In->Expression->Outputs[In->OutputIndex].OutputName.ToString();
    }
    if (In->OutputIndex == 1) return TEXT("R");
    if (In->OutputIndex == 2) return TEXT("G");
    if (In->OutputIndex == 3) return TEXT("B");
    if (In->OutputIndex == 4) return TEXT("A");
    if (In->OutputIndex == 5) return TEXT("RGBA");
    return TEXT("");
}

static FVec4 EvalExpr(const UMaterialExpression* E, const FString& OutPin, const FTestEnv& Env, std::map<const UMaterialExpression*, FVec4>& Memo, int& OutCh);

static FVec4 EvalInput(const UMaterialExpression* E, const FString& PinName, float DefaultScalar, const FTestEnv& Env, std::map<const UMaterialExpression*, FVec4>& Memo, int& OutCh) {
    FExpressionInput* In = E ? E->FindInputSlot(PinName) : nullptr;
    if (!In || !In->Expression) {
        OutCh = 1;
        return {DefaultScalar, DefaultScalar, DefaultScalar, DefaultScalar};
    }
    return EvalExpr(In->Expression, ResolvePinFromInput(E, In), Env, Memo, OutCh);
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
    } else if (dynamic_cast<const UMaterialExpressionParticleRandom*>(E)) {
        Res = {0.5f, 0.5f, 0.5f, 0.5f}; BaseCh = 1;
    } else if (dynamic_cast<const UMaterialExpressionParticleMacroUV*>(E)) {
        float su = (-Env.cam[0] * 200.0f) / 1920.0f;
        float sv = (-Env.cam[1] * 200.0f) / 1080.0f;
        Res = {(su - 0.5f) * 2.0f - 0.5f, (sv - 0.5f) * (-2.0f) - 0.5f, 0.0f, 0.0f}; BaseCh = 2;
    } else if (auto* ST = dynamic_cast<const UMaterialExpressionSceneTexture*>(E)) {
        if (ST->SceneTextureId == PPI_SceneDepth || ST->SceneTextureId == PPI_CustomDepth) {
            Res = {200.0f, 200.0f, 200.0f, 200.0f}; BaseCh = 4;
        } else {
            Res = SampleTex(TEXT("SceneTexture"), (-Env.cam[0] * 200.0f) / 1920.0f, (-Env.cam[1] * 200.0f) / 1080.0f, Env.k); BaseCh = 4;
        }
    } else if (auto* VP = dynamic_cast<const UMaterialExpressionViewProperty*>(E)) {
        if (VP->Property == MEVP_ViewSize || VP->Property == MEVP_BufferSize) {
            Res = {1920.0f, 1080.0f, 0.0f, 0.0f}; BaseCh = 2;
        } else {
            Res = {1.0f, 1.0f, 0.0f, 0.0f}; BaseCh = 1;
        }
    } else if (dynamic_cast<const UMaterialExpressionPreSkinnedPosition*>(E)) {
        Res = {Env.wpos[0] - Env.opos[0], Env.wpos[1] - Env.opos[1], Env.wpos[2] - Env.opos[2], 1.0f}; BaseCh = 3;
    } else if (dynamic_cast<const UMaterialExpressionPreSkinnedNormal*>(E)) {
        Res = {0, 0, 1, 0}; BaseCh = 3;
    } else if (dynamic_cast<const UMaterialExpressionObjectOrientation*>(E)) {
        Res = {0, 0, 1, 0}; BaseCh = 3;
    } else if (dynamic_cast<const UMaterialExpressionPerInstanceRandom*>(E)) {
        Res = {0.5f, 0.5f, 0.5f, 0.5f}; BaseCh = 1;
    } else if (dynamic_cast<const UMaterialExpressionPreSkinnedLocalBounds*>(E)) {
        if (OutPin.Equals(TEXT("Min"), ESearchCase::IgnoreCase)) { Res = {-50, -50, -50, 0}; BaseCh = 3; }
        else if (OutPin.Equals(TEXT("Max"), ESearchCase::IgnoreCase)) { Res = {50, 50, 50, 0}; BaseCh = 3; }
        else { Res = {50, 50, 50, 0}; BaseCh = 3; }
    } else if (dynamic_cast<const UMaterialExpressionSkyAtmosphereLightDirection*>(E)) {
        Res = {0.0f, 0.0f, 1.0f, 0.0f}; BaseCh = 3;
    } else if (dynamic_cast<const UMaterialExpressionSkyAtmosphereLightIlluminanceOnGround*>(E) ||
               dynamic_cast<const UMaterialExpressionSkyAtmosphereLightDiskLuminance*>(E) ||
               dynamic_cast<const UMaterialExpressionSkyAtmosphereViewLuminance*>(E)) {
        Res = {1.0f, 1.0f, 1.0f, 1.0f}; BaseCh = 3;
    } else if (auto* Cust = dynamic_cast<const UMaterialExpressionCustom*>(E)) {
        if (Cust->Description.Contains(TEXT("Rand3DPCG16")) && Cust->Inputs.Num() >= 1) {
            int cp = 3;
            FVec4 P = EvalInput(E, Cust->Inputs[0].InputName.ToString(), 0.0f, Env, Memo, cp);
            uint32_t vx = (uint32_t)(int32_t)std::floor(P[0]) * 1664525u + 1013904223u;
            uint32_t vy = (uint32_t)(int32_t)std::floor(P[1]) * 1664525u + 1013904223u;
            uint32_t vz = (uint32_t)(int32_t)std::floor(P[2]) * 1664525u + 1013904223u;
            vx += vy * vz; vy += vz * vx; vz += vx * vy;
            vx += vy * vz; vy += vz * vx; vz += vx * vy;
            Res = {(float)(vx >> 16u), (float)(vy >> 16u), (float)(vz >> 16u), 0.0f};
            BaseCh = 3;
        } else if (Cust->Description.Contains(TEXT("BitMaskAnd")) && Cust->Inputs.Num() >= 1) {
            BaseCh = (Cust->OutputType == CMOT_Float3) ? 3 : (Cust->OutputType == CMOT_Float2) ? 2 : (Cust->OutputType == CMOT_Float4) ? 4 : 1;
            int ca = BaseCh;
            FVec4 A = EvalInput(E, Cust->Inputs[0].InputName.ToString(), 0.0f, Env, Memo, ca);
            uint32 masks[4] = {0, 0, 0, 0};
            std::wstring s = Cust->Code.Data;
            size_t pos = s.rfind(L"uint");
            if (pos != std::wstring::npos) {
                size_t p2 = s.find(L'(', pos);
                if (p2 != std::wstring::npos) {
                    int mi = 0;
                    size_t cur = p2 + 1;
                    while (mi < BaseCh && cur < s.size()) {
                        while (cur < s.size() && !std::iswdigit(s[cur])) ++cur;
                        if (cur >= s.size()) break;
                        wchar_t* endp = nullptr;
                        masks[mi++] = (uint32)std::wcstoul(&s[cur], &endp, 10);
                        cur = endp ? (size_t)(endp - s.c_str()) : s.size();
                    }
                }
            }
            Res = {0, 0, 0, 0};
            for (int k = 0; k < BaseCh; ++k) Res[k] = (float)(((uint32)A[k]) & masks[k]);
        } else {
            Res = {0, 0, 0, 0}; BaseCh = (Cust->OutputType == CMOT_Float3) ? 3 : (Cust->OutputType == CMOT_Float2) ? 2 : (Cust->OutputType == CMOT_Float4) ? 4 : 1;
        }
    } else if (dynamic_cast<const UMaterialExpressionCameraPositionWS*>(E)) {
        Res = {Env.wpos[0] + Env.cam[0]*200.0f, Env.wpos[1] + Env.cam[1]*200.0f, Env.wpos[2] + Env.cam[2]*200.0f, 1}; BaseCh = 3;
    } else if (dynamic_cast<const UMaterialExpressionScreenPosition*>(E)) {
        Res = {-Env.cam[0]*200.0f, -Env.cam[1]*200.0f, 0, 0}; BaseCh = 2;
    } else if (dynamic_cast<const UMaterialExpressionPixelDepth*>(E)) {
        Res = {200, 200, 200, 200}; BaseCh = 1;
    } else if (auto* DfE = dynamic_cast<const UMaterialExpressionDepthFade*>(E)) {
        int chOp = 1, chFd = 1;
        FVec4 Op = EvalInput(E, TEXT("InOpacity"), DfE->OpacityDefault, Env, Memo, chOp);
        FVec4 Fd = EvalInput(E, TEXT("FadeDistance"), DfE->FadeDistanceDefault, Env, Memo, chFd);
        float Fade = std::min(1.0f, std::max(0.0f, (200.0f - 200.0f) / std::max(Fd[0], 1e-5f)));
        Res = {Op[0] * Fade, Op[1] * Fade, Op[2] * Fade, Op[3] * Fade}; BaseCh = 1;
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
    } else if (dynamic_cast<const UMaterialExpressionReroute*>(E)) {
        int c0 = 1;
        Res = EvalInput(E, TEXT("Input"), 0.0f, Env, Memo, c0); BaseCh = c0;
    } else if (dynamic_cast<const UMaterialExpressionDeriveNormalZ*>(E)) {
        int c0 = 2;
        FVec4 xy = EvalInput(E, TEXT("InXY"), 0.0f, Env, Memo, c0);
        float z = std::sqrt(std::max(0.0f, std::min(1.0f, 1.0f - (xy[0] * xy[0] + xy[1] * xy[1]))));
        Res = {xy[0], xy[1], z, 0.0f}; BaseCh = 3;
    } else if (auto* Ili = dynamic_cast<const UMaterialExpressionInverseLinearInterpolate*>(E)) {
        int ca = 1, cb = 1, cv = 1;
        FVec4 a = EvalInput(E, TEXT("A"), Ili->ConstA, Env, Memo, ca);
        FVec4 b = EvalInput(E, TEXT("B"), Ili->ConstB, Env, Memo, cb);
        FVec4 v = EvalInput(E, TEXT("Value"), Ili->ConstValue, Env, Memo, cv);
        for (int i = 0; i < 4; ++i) {
            float d = b[i] - a[i];
            float t = (std::fabs(d) > 1e-12f) ? ((v[i] - a[i]) / d) : 0.0f;
            if (Ili->bClampResult) t = std::max(0.0f, std::min(1.0f, t));
            Res[i] = t;
        }
        BaseCh = std::max(std::max(ca, cb), cv);
    } else if (auto* SignN = dynamic_cast<const UMaterialExpressionSign*>(E)) {
        int c0 = 1;
        FVec4 v = EvalInput(E, TEXT("Input"), 0.0f, Env, Memo, c0);
        for (int i = 0; i < 4; ++i) Res[i] = (v[i] > 0.0f) ? 1.0f : ((v[i] < 0.0f) ? -1.0f : 0.0f);
        BaseCh = c0;
    } else if (auto* Exp2N = dynamic_cast<const UMaterialExpressionExponential2*>(E)) {
        int c0 = 1;
        FVec4 v = EvalInput(E, TEXT("Input"), 0.0f, Env, Memo, c0);
        for (int i = 0; i < 4; ++i) Res[i] = std::pow(2.0f, v[i]);
        BaseCh = c0;
    } else if (dynamic_cast<const UMaterialExpressionExponential*>(E)) {
        int c0 = 1;
        FVec4 v = EvalInput(E, TEXT("Input"), 0.0f, Env, Memo, c0);
        for (int i = 0; i < 4; ++i) Res[i] = std::exp(v[i]);
        BaseCh = c0;
    } else if (dynamic_cast<const UMaterialExpressionLogarithm*>(E)) {
        int c0 = 1;
        FVec4 v = EvalInput(E, TEXT("Input"), 1.0f, Env, Memo, c0);
        for (int i = 0; i < 4; ++i) Res[i] = std::log(std::max(1e-12f, v[i]));
        BaseCh = c0;
    } else if (dynamic_cast<const UMaterialExpressionLogarithm10*>(E)) {
        int c0 = 1;
        FVec4 v = EvalInput(E, TEXT("X"), 1.0f, Env, Memo, c0);
        for (int i = 0; i < 4; ++i) Res[i] = std::log10(std::max(1e-12f, v[i]));
        BaseCh = c0;
    } else if (dynamic_cast<const UMaterialExpressionArccosine*>(E)) {
        int c0 = 1;
        FVec4 v = EvalInput(E, TEXT("Input"), 0.0f, Env, Memo, c0);
        for (int i = 0; i < 4; ++i) Res[i] = std::acos(std::max(-1.0f, std::min(1.0f, v[i])));
        BaseCh = c0;
    } else if (dynamic_cast<const UMaterialExpressionArccosineFast*>(E)) {
        int c0 = 1;
        FVec4 v = EvalInput(E, TEXT("Input"), 0.0f, Env, Memo, c0);
        for (int i = 0; i < 4; ++i) Res[i] = std::acos(std::max(-1.0f, std::min(1.0f, v[i])));
        BaseCh = c0;
    } else if (dynamic_cast<const UMaterialExpressionArctangent2Fast*>(E)) {
        int c0 = 1, c1 = 1;
        FVec4 yv = EvalInput(E, TEXT("Y"), 0.0f, Env, Memo, c0);
        FVec4 xv = EvalInput(E, TEXT("X"), 1.0f, Env, Memo, c1);
        for (int i = 0; i < 4; ++i) Res[i] = std::atan2(yv[i], xv[i]);
        BaseCh = std::max(c0, c1);
    } else if (auto* SmN = dynamic_cast<const UMaterialExpressionSphereMask*>(E)) {
        int c0 = 1, c1 = 1, c2 = 1, c3 = 1;
        FVec4 av = EvalInput(E, TEXT("A"), 0.0f, Env, Memo, c0);
        FVec4 bv = EvalInput(E, TEXT("B"), 0.0f, Env, Memo, c1);
        FVec4 rv = EvalInput(E, TEXT("Radius"), SmN->AttenuationRadius, Env, Memo, c2);
        FVec4 hv = EvalInput(E, TEXT("Hardness"), SmN->HardnessPercent * 0.01f, Env, Memo, c3);
        int ch = std::max(c0, c1);
        float d2 = 0.0f;
        for (int i = 0; i < ch; ++i) { float df = av[i] - bv[i]; d2 += df * df; }
        float dist = std::sqrt(d2);
        float invR = 1.0f / std::max(1e-5f, rv[0]);
        float invH = 1.0f / std::max(1e-5f, 1.0f - hv[0]);
        float m = std::max(0.0f, std::min(1.0f, (1.0f - dist * invR) * invH));
        Res = { m, m, m, m };
        BaseCh = 1;
    } else if (auto* ReflN = dynamic_cast<const UMaterialExpressionReflectionVectorWS*>(E)) {
        int cn = 3;
        FVec4 n = (E->FindInputSlot(TEXT("CustomWorldNormal")) && E->FindInputSlot(TEXT("CustomWorldNormal"))->Expression)
            ? EvalInput(E, TEXT("CustomWorldNormal"), 0.0f, Env, Memo, cn) : FVec4{0, 0, 1, 0};
        if (ReflN->bNormalizeCustomWorldNormal) {
            float l = std::sqrt(n[0]*n[0] + n[1]*n[1] + n[2]*n[2]);
            if (l > 1e-6f) { n[0]/=l; n[1]/=l; n[2]/=l; }
        }
        float d = n[0]*Env.cam[0] + n[1]*Env.cam[1] + n[2]*Env.cam[2];
        Res = {2*d*n[0] - Env.cam[0], 2*d*n[1] - Env.cam[1], 2*d*n[2] - Env.cam[2], 0.0f}; BaseCh = 3;
    } else if (dynamic_cast<const UMaterialExpressionTwoSidedSign*>(E)) {
        Res = {1, 1, 1, 1}; BaseCh = 1;
    } else if (auto* TexP = dynamic_cast<const UMaterialExpressionTextureSampleParameter2D*>(E)) {
        int chU = 2;
        FVec4 uv = E->FindInputSlot(TEXT("UVs")) && E->FindInputSlot(TEXT("UVs"))->Expression ? EvalInput(E, TEXT("UVs"), 0.0f, Env, Memo, chU) : FVec4{Env.u, Env.v, 0, 0};
        Res = SampleTex(TexP->Texture ? TexP->Texture->Name : TexP->ParameterName.ToString(), uv[0], uv[1], Env.k);
        BaseCh = 3;
    } else if (auto* TexS = dynamic_cast<const UMaterialExpressionTextureSample*>(E)) {
        int chU = 2;
        FVec4 uv = E->FindInputSlot(TEXT("UVs")) && E->FindInputSlot(TEXT("UVs"))->Expression ? EvalInput(E, TEXT("UVs"), 0.0f, Env, Memo, chU) : FVec4{Env.u, Env.v, 0, 0};
        Res = SampleTex(TexS->Texture ? TexS->Texture->Name : TEXT("Tex"), uv[0], uv[1], Env.k);
        BaseCh = 3;
    } else if (auto* Rvt = dynamic_cast<const UMaterialExpressionRuntimeVirtualTextureSample*>(E)) {
        int chU = 3;
        float rvtU = 0.0f, rvtV = 0.0f;
        if (E->FindInputSlot(TEXT("Coordinates")) && E->FindInputSlot(TEXT("Coordinates"))->Expression) {
            FVec4 uv = EvalInput(E, TEXT("Coordinates"), 0.0f, Env, Memo, chU);
            rvtU = uv[0]; rvtV = uv[1];
        } else {
            FVec4 wp = (E->FindInputSlot(TEXT("WorldPosition")) && E->FindInputSlot(TEXT("WorldPosition"))->Expression)
                ? EvalInput(E, TEXT("WorldPosition"), 0.0f, Env, Memo, chU)
                : FVec4{Env.wpos[0], Env.wpos[1], Env.wpos[2], 0.0f};
            rvtU = (wp[0] + 130048.0f) / 262144.0f;
            rvtV = (wp[1] + 130048.0f) / 262144.0f;
        }
        rvtU = std::max(0.0f, std::min(0.999985f, rvtU));
        rvtV = std::max(0.0f, std::min(0.999985f, rvtV));
        rvtU = rvtU - std::floor(rvtU);
        rvtV = rvtV - std::floor(rvtV);
        FVec4 S0 = SampleTex(TEXT("t6"), rvtU, rvtV, Env.k);
        FVec4 S1 = SampleTex(TEXT("t7"), rvtU, rvtV, Env.k);
        FVec4 S2 = SampleTex(TEXT("t8"), rvtU, rvtV, Env.k);
        const bool bYCoCg = (Rvt->MaterialType == ERuntimeVirtualTextureMaterialType::BaseColor_Normal_Specular_YCoCg ||
                             Rvt->MaterialType == ERuntimeVirtualTextureMaterialType::BaseColor_Normal_Specular_Mask_YCoCg);
        if (OutPin.Equals(TEXT("Specular"), ESearchCase::IgnoreCase)) {
            Res = {S2[0], S2[0], S2[0], S2[0]}; BaseCh = 1;
        } else if (OutPin.Equals(TEXT("Roughness"), ESearchCase::IgnoreCase)) {
            Res = {S2[1], S2[1], S2[1], S2[1]}; BaseCh = 1;
        } else if (OutPin.Equals(TEXT("Mask"), ESearchCase::IgnoreCase)) {
            Res = {S2[3], S2[3], S2[3], S2[3]}; BaseCh = 1;
        } else if (OutPin.Equals(TEXT("Normal"), ESearchCase::IgnoreCase)) {
            float nx = S1[0] * (255.0f / 127.0f) - 1.0f;
            float ny = S1[1] * (255.0f / 127.0f) - 1.0f;
            float sz = S2[2] * 2.0f - 1.0f;
            float nz = std::sqrt(std::max(0.0f, 1.0f - (nx * nx + ny * ny))) * sz;
            Res = {nx, ny, nz, 1.0f}; BaseCh = 3;
        } else if (bYCoCg) {
            float sc = 1.0f / (S0[2] * 31.875f + 1.0f);
            float co = (S0[0] - 128.0f / 255.0f) * sc;
            float cg = (S0[1] - 128.0f / 255.0f) * sc;
            float y = S0[3];
            Res = {y + co - cg, y + cg, y - co - cg, 1.0f}; BaseCh = 3;
        } else {
            Res = S0; BaseCh = 3;
        }
    } else if (auto* Usage = dynamic_cast<const UMaterialExpressionNamedRerouteUsage*>(E)) {
        if (Usage->Declaration) {
            return EvalExpr(Usage->Declaration, OutPin, Env, Memo, OutCh);
        }
    } else if (dynamic_cast<const UMaterialExpressionNamedRerouteDeclaration*>(E)) {
        Res = EvalInput(E, TEXT("Input"), 0.0f, Env, Memo, BaseCh);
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
    } else if (auto* Cbs = dynamic_cast<const UMaterialExpressionConstantBiasScale*>(E)) {
        FVec4 A = EvalInput(E, TEXT(""), 0.0f, Env, Memo, BaseCh);
        for (int i = 0; i < 4; ++i) Res[i] = (A[i] + Cbs->Bias) * Cbs->Scale;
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
    } else if (dynamic_cast<const UMaterialExpressionTruncate*>(E)) {
        FVec4 A = EvalInput(E, TEXT(""), 0.0f, Env, Memo, BaseCh);
        for (int i = 0; i < 4; ++i) Res[i] = std::trunc(A[i]);
    } else if (dynamic_cast<const UMaterialExpressionTruncateLWC*>(E)) {
        Res = EvalInput(E, TEXT(""), 0.0f, Env, Memo, BaseCh);
    } else if (dynamic_cast<const UMaterialExpressionFmod*>(E)) {
        int ca = 1, cb = 1;
        FVec4 A = EvalInput(E, TEXT("A"), 0.0f, Env, Memo, ca);
        FVec4 B = EvalInput(E, TEXT("B"), 1.0f, Env, Memo, cb);
        BaseCh = std::max(ca, cb);
        for (int i = 0; i < 4; ++i) Res[i] = (std::fabs(B[i]) > 1e-12f) ? std::fmod(A[i], B[i]) : 0.0f;
    } else if (auto* StepE = dynamic_cast<const UMaterialExpressionStep*>(E)) {
        int cy = 1, cx = 1;
        FVec4 Y = EvalInput(E, TEXT("Y"), StepE->ConstY, Env, Memo, cy);
        FVec4 X = EvalInput(E, TEXT("X"), StepE->ConstX, Env, Memo, cx);
        BaseCh = std::max(cy, cx);
        for (int i = 0; i < 4; ++i) Res[i] = (X[i] >= Y[i]) ? 1.0f : 0.0f;
    } else if (dynamic_cast<const UMaterialExpressionSquareRoot*>(E)) {
        FVec4 A = EvalInput(E, TEXT(""), 0.0f, Env, Memo, BaseCh);
        for (int i = 0; i < 4; ++i) Res[i] = std::sqrt(std::max(0.0f, A[i]));
    } else if (auto* LogE = dynamic_cast<const UMaterialExpressionLogarithm2*>(E)) {
        FVec4 A = EvalInput(E, TEXT("X"), 1.0f, Env, Memo, BaseCh);
        for (int i = 0; i < 4; ++i) Res[i] = std::log2(std::max(1e-12f, A[i]));
    } else if (dynamic_cast<const UMaterialExpressionNormalize*>(E)) {
        FVec4 A = EvalInput(E, TEXT("VectorInput"), 0.0f, Env, Memo, BaseCh);
        float len2 = 0.0f;
        for (int i = 0; i < BaseCh; ++i) len2 += A[i] * A[i];
        float inv = len2 > 1e-12f ? (1.0f / std::sqrt(len2)) : 0.0f;
        for (int i = 0; i < 4; ++i) Res[i] = A[i] * inv;
    } else if (dynamic_cast<const UMaterialExpressionDistance*>(E)) {
        int ca = 1, cb = 1;
        FVec4 A = EvalInput(E, TEXT("A"), 0.0f, Env, Memo, ca);
        FVec4 B = EvalInput(E, TEXT("B"), 0.0f, Env, Memo, cb);
        int lanes = std::max(ca, cb);
        float d2 = 0.0f;
        for (int i = 0; i < lanes; ++i) { float d = A[i] - B[i]; d2 += d * d; }
        float dist = std::sqrt(d2);
        Res = {dist, dist, dist, dist}; BaseCh = 1;
    } else if (dynamic_cast<const UMaterialExpressionLength*>(E)) {
        int ca = 1;
        FVec4 A = EvalInput(E, TEXT(""), 0.0f, Env, Memo, ca);
        float d2 = 0.0f;
        for (int i = 0; i < ca; ++i) d2 += A[i] * A[i];
        float len = std::sqrt(d2);
        Res = {len, len, len, len}; BaseCh = 1;
    } else if (auto* SS = dynamic_cast<const UMaterialExpressionSmoothStep*>(E)) {
        int cmn = 1, cmx = 1, cv = 1;
        FVec4 Mn = EvalInput(E, TEXT("Min"), SS->ConstMin, Env, Memo, cmn);
        FVec4 Mx = EvalInput(E, TEXT("Max"), SS->ConstMax, Env, Memo, cmx);
        FVec4 V = EvalInput(E, TEXT("Value"), SS->ConstValue, Env, Memo, cv);
        BaseCh = cv;
        for (int i = 0; i < 4; ++i) {
            float d = Mx[i] - Mn[i];
            float t = std::abs(d) > 1e-12f ? std::max(0.0f, std::min(1.0f, (V[i] - Mn[i]) / d)) : 0.0f;
            Res[i] = t * t * (3.0f - 2.0f * t);
        }
    } else if (auto* Clp = dynamic_cast<const UMaterialExpressionClamp*>(E)) {
        int cx = 1, cmn = 1, cmx = 1;
        FVec4 X = EvalInput(E, TEXT("Input"), 0.0f, Env, Memo, cx);
        FVec4 Mn = EvalInput(E, TEXT("Min"), Clp->MinDefault, Env, Memo, cmn);
        FVec4 Mx = EvalInput(E, TEXT("Max"), Clp->MaxDefault, Env, Memo, cmx);
        BaseCh = cx;
        for (int i = 0; i < 4; ++i) Res[i] = std::min(Mx[i], std::max(Mn[i], X[i]));
    } else if (auto* Pan = dynamic_cast<const UMaterialExpressionPanner*>(E)) {
        int cc = 2, ct = 1, cs = 2;
        FVec4 C = (E->FindInputSlot(TEXT("Coordinate")) && E->FindInputSlot(TEXT("Coordinate"))->Expression) ? EvalInput(E, TEXT("Coordinate"), 0.0f, Env, Memo, cc) : FVec4{Env.u, Env.v, 0, 0};
        FVec4 T = (E->FindInputSlot(TEXT("Time")) && E->FindInputSlot(TEXT("Time"))->Expression) ? EvalInput(E, TEXT("Time"), Env.time, Env, Memo, ct) : FVec4{Env.time, Env.time, Env.time, Env.time};
        FVec4 S = (E->FindInputSlot(TEXT("Speed")) && E->FindInputSlot(TEXT("Speed"))->Expression) ? EvalInput(E, TEXT("Speed"), 0.0f, Env, Memo, cs) : FVec4{Pan->SpeedX, Pan->SpeedY, 0, 0};
        Res = {C[0] + T[0] * S[0], C[1] + T[0] * S[1], 0, 0}; BaseCh = 2;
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
        FVec4 Eq = (E->FindInputSlot(TEXT("AEqualsB")) && E->FindInputSlot(TEXT("AEqualsB"))->Expression) ? EvalInput(E, TEXT("AEqualsB"), 0.0f, Env, Memo, ce) : Gt;
        FVec4 Lt = EvalInput(E, TEXT("ALessThanB"), 0.0f, Env, Memo, cl);
        BaseCh = std::max(ct, cl);
        Res = (A > B) ? Gt : (A < B) ? Lt : Eq;
    } else if (auto* SME = dynamic_cast<const UMaterialExpressionShadingModel*>(E)) {
        float smv = (float)(int)SME->ShadingModel;
        Res = {smv, smv, smv, smv}; BaseCh = 1;
    } else if (dynamic_cast<const UMaterialExpressionDDX*>(E) || dynamic_cast<const UMaterialExpressionDDY*>(E)) {
        (void)EvalInput(E, TEXT("Value"), 0.0f, Env, Memo, BaseCh);
        Res = {0, 0, 0, 0}; BaseCh = 1;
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
    for (const FExpressionInput* In : E->UniqueInputs) {
        if (!In || !In->Expression) continue;
        for (int i = 0; i < Depth; ++i) std::wprintf(L"  ");
        std::wprintf(L"  .%ls <-\n", *E->FindPinNameForPtr(In));
        DumpTree(In->Expression, ResolvePinFromInput(E, In), Depth + 1, Env);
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

static const wchar_t* MaterialPropToString(EMaterialProperty P) {
    switch (P) {
        case MP_BaseColor: return L"BaseColor";
        case MP_Metallic: return L"Metallic";
        case MP_Specular: return L"Specular";
        case MP_Roughness: return L"Roughness";
        case MP_Anisotropy: return L"Anisotropy";
        case MP_EmissiveColor: return L"EmissiveColor";
        case MP_Opacity: return L"Opacity";
        case MP_OpacityMask: return L"OpacityMask";
        case MP_Normal: return L"Normal";
        case MP_Tangent: return L"Tangent";
        case MP_WorldPositionOffset: return L"WorldPositionOffset";
        case MP_SubsurfaceColor: return L"SubsurfaceColor";
        case MP_CustomData0: return L"CustomData0";
        case MP_CustomData1: return L"CustomData1";
        case MP_AmbientOcclusion: return L"AmbientOcclusion";
        case MP_Refraction: return L"Refraction";
        case MP_CustomizedUVs0: return L"CustomizedUVs0";
        case MP_CustomizedUVs1: return L"CustomizedUVs1";
        case MP_CustomizedUVs2: return L"CustomizedUVs2";
        case MP_CustomizedUVs3: return L"CustomizedUVs3";
        case MP_PixelDepthOffset: return L"PixelDepthOffset";
        case MP_ShadingModel: return L"ShadingModel";
        default: return L"Unknown";
    }
}

static void DumpGraphJson(const UMaterial& Mat, const wchar_t* OutPath) {
    TConstArrayView<UMaterialExpression*> Exprs = Mat.GetExpressions();
    std::map<const UMaterialExpression*, int32> NodeId;
    for (int32 i = 0; i < Exprs.Num(); ++i) NodeId[Exprs.GetData()[i]] = i;
    auto GetId = [&](const UMaterialExpression* P) -> int32 {
        auto It = NodeId.find(P);
        return (It != NodeId.end()) ? It->second : (P ? P->Id : -1);
    };

    std::wostringstream ss;
    ss << std::setprecision(12);
    ss << L"{\n  \"Name\": \"" << JsonEscape(Mat.Name).Data << L"\",\n";
    ss << L"  \"BlendMode\": " << (int)Mat.BlendMode << L",\n";
    ss << L"  \"MaterialDomain\": " << (int)Mat.MaterialDomain << L",\n";
    ss << L"  \"ShadingModel\": " << (int)Mat.ShadingModel << L",\n";
    ss << L"  \"TwoSided\": " << (Mat.TwoSided ? L"true" : L"false") << L",\n";
    ss << L"  \"OpacityMaskClipValue\": " << Mat.OpacityMaskClipValue << L",\n";
    ss << L"  \"DitherOpacityMask\": " << (Mat.DitherOpacityMask ? L"true" : L"false") << L",\n";
    ss << L"  \"TangentSpaceNormal\": " << (Mat.bTangentSpaceNormal ? L"true" : L"false") << L",\n";
    ss << L"  \"Props\": {\n";
    bool firstP = true;
    const UMaterialEditorOnlyData* Ed = Mat.GetEditorOnlyData();
    for (int p = 0; p < (int)MP_MAX; ++p) {
        const FExpressionInput* Slot = const_cast<UMaterialEditorOnlyData*>(Ed)->GetInputForProperty((EMaterialProperty)p);
        if (Slot && Slot->Expression) {
            if (!firstP) ss << L",\n";
            firstP = false;
            ss << L"    \"" << MaterialPropToString((EMaterialProperty)p) << L"\": {\"id\": " << GetId(Slot->Expression)
               << L", \"pin\": \"" << JsonEscape(ResolvePinFromInput(nullptr, Slot)).Data << L"\"}";
        } else if (const FExprInputLink* L = Mat.PropertyLinks.Find(p)) {
            if (L->Src) {
                if (!firstP) ss << L",\n";
                firstP = false;
                ss << L"    \"" << MaterialPropToString((EMaterialProperty)p) << L"\": {\"id\": " << GetId(L->Src)
                   << L", \"pin\": \"" << JsonEscape(L->SrcPin).Data << L"\"}";
            }
        }
    }
    ss << L"\n  },\n  \"Nodes\": [\n";
    for (int i = 0; i < Exprs.Num(); ++i) {
        const UMaterialExpression* E = Exprs.GetData()[i];
        ss << L"    {\"id\": " << GetId(E) << L", \"cls\": \"" << E->GetClassName() << L"\", \"x\": " << E->MaterialExpressionEditorX << L", \"y\": " << E->MaterialExpressionEditorY;
        if (auto* C = dynamic_cast<const UMaterialExpressionConstant*>(E)) ss << L", \"r\": " << C->R;
        else if (auto* C2 = dynamic_cast<const UMaterialExpressionConstant2Vector*>(E)) ss << L", \"r\": " << C2->R << L", \"g\": " << C2->G;
        else if (auto* C3 = dynamic_cast<const UMaterialExpressionConstant3Vector*>(E)) ss << L", \"rgb\": [" << C3->Constant.R << L"," << C3->Constant.G << L"," << C3->Constant.B << L"]";
        else if (auto* C4 = dynamic_cast<const UMaterialExpressionConstant4Vector*>(E)) ss << L", \"rgba\": [" << C4->Constant.R << L"," << C4->Constant.G << L"," << C4->Constant.B << L"," << C4->Constant.A << L"]";
        else if (auto* SP = dynamic_cast<const UMaterialExpressionScalarParameter*>(E)) ss << L", \"name\": \"" << JsonEscape(SP->ParameterName.ToString()).Data << L"\", \"val\": " << SP->DefaultValue;
        else if (auto* VP = dynamic_cast<const UMaterialExpressionVectorParameter*>(E)) ss << L", \"name\": \"" << JsonEscape(VP->ParameterName.ToString()).Data << L"\", \"rgba\": [" << VP->DefaultValue.R << L"," << VP->DefaultValue.G << L"," << VP->DefaultValue.B << L"," << VP->DefaultValue.A << L"]";
        else if (auto* VolP = dynamic_cast<const UMaterialExpressionTextureSampleParameterVolume*>(E)) ss << L", \"tex\": \"" << JsonEscape(VolP->Texture ? VolP->Texture->Name : (!VolP->FallbackTexName.IsEmpty() ? VolP->FallbackTexName : VolP->ParameterName.ToString())).Data << L"\", \"param\": \"" << JsonEscape(VolP->ParameterName.ToString()).Data << L"\", \"stype\": " << (int)VolP->SamplerType << L", \"mip\": " << (int)VolP->MipValueMode;
        else if (auto* TexP = dynamic_cast<const UMaterialExpressionTextureSampleParameter2D*>(E)) ss << L", \"tex\": \"" << JsonEscape(TexP->Texture ? TexP->Texture->Name : TexP->ParameterName.ToString()).Data << L"\", \"param\": \"" << JsonEscape(TexP->ParameterName.ToString()).Data << L"\", \"stype\": " << (int)TexP->SamplerType << L", \"mip\": " << (int)TexP->MipValueMode;
        else if (auto* TexS = dynamic_cast<const UMaterialExpressionTextureSample*>(E)) ss << L", \"tex\": \"" << JsonEscape(TexS->Texture ? TexS->Texture->Name : (!TexS->FallbackTexName.IsEmpty() ? TexS->FallbackTexName : TEXT("Tex"))).Data << L"\", \"stype\": " << (int)TexS->SamplerType << L", \"mip\": " << (int)TexS->MipValueMode << (TexS->bIsVolume ? L", \"vol\": true" : L"") << (TexS->bIsCube ? L", \"cube\": true" : L"");
        else if (auto* StepE = dynamic_cast<const UMaterialExpressionStep*>(E)) ss << L", \"cy\": " << StepE->ConstY << L", \"cx\": " << StepE->ConstX;
        else if (auto* RvtP = dynamic_cast<const UMaterialExpressionRuntimeVirtualTextureSampleParameter*>(E)) ss << L", \"param\": \"" << JsonEscape(RvtP->ParameterName.ToString()).Data << L"\", \"mt\": " << (int)RvtP->MaterialType;
        else if (auto* RvtS = dynamic_cast<const UMaterialExpressionRuntimeVirtualTextureSample*>(E)) ss << L", \"mt\": " << (int)RvtS->MaterialType;
        else if (auto* TC = dynamic_cast<const UMaterialExpressionTextureCoordinate*>(E)) ss << L", \"uv\": " << TC->CoordinateIndex;
        else if (auto* CM = dynamic_cast<const UMaterialExpressionComponentMask*>(E)) ss << L", \"mask\": [" << CM->R << L"," << CM->G << L"," << CM->B << L"," << CM->A << L"]";
        else if (auto* Add = dynamic_cast<const UMaterialExpressionAdd*>(E)) ss << L", \"ca\": " << Add->ConstA << L", \"cb\": " << Add->ConstB;
        else if (auto* Sub = dynamic_cast<const UMaterialExpressionSubtract*>(E)) ss << L", \"ca\": " << Sub->ConstA << L", \"cb\": " << Sub->ConstB;
        else if (auto* Mul = dynamic_cast<const UMaterialExpressionMultiply*>(E)) ss << L", \"ca\": " << Mul->ConstA << L", \"cb\": " << Mul->ConstB;
        else if (auto* Div = dynamic_cast<const UMaterialExpressionDivide*>(E)) ss << L", \"ca\": " << Div->ConstA << L", \"cb\": " << Div->ConstB;
        else if (auto* MinE = dynamic_cast<const UMaterialExpressionMin*>(E)) ss << L", \"ca\": " << MinE->ConstA << L", \"cb\": " << MinE->ConstB;
        else if (auto* MaxE = dynamic_cast<const UMaterialExpressionMax*>(E)) ss << L", \"ca\": " << MaxE->ConstA << L", \"cb\": " << MaxE->ConstB;
        else if (auto* Clp = dynamic_cast<const UMaterialExpressionClamp*>(E)) ss << L", \"cmin\": " << Clp->MinDefault << L", \"cmax\": " << Clp->MaxDefault << L", \"cmode\": " << Clp->ClampMode;
        else if (auto* SS = dynamic_cast<const UMaterialExpressionSmoothStep*>(E)) ss << L", \"cmin\": " << SS->ConstMin << L", \"cmax\": " << SS->ConstMax << L", \"cval\": " << SS->ConstValue;
        else if (auto* Ili = dynamic_cast<const UMaterialExpressionInverseLinearInterpolate*>(E)) ss << L", \"ca\": " << Ili->ConstA << L", \"cb\": " << Ili->ConstB << L", \"cv\": " << Ili->ConstValue << L", \"clamp\": " << (Ili->bClampResult ? L"true" : L"false");
        else if (auto* Refl = dynamic_cast<const UMaterialExpressionReflectionVectorWS*>(E)) ss << L", \"norm\": " << (Refl->bNormalizeCustomWorldNormal ? L"true" : L"false");
        else if (dynamic_cast<const UMaterialExpressionSign*>(E)) {}
        else if (dynamic_cast<const UMaterialExpressionExponential2*>(E)) {}
        else if (dynamic_cast<const UMaterialExpressionExponential*>(E)) {}
        else if (dynamic_cast<const UMaterialExpressionLogarithm*>(E)) {}
        else if (dynamic_cast<const UMaterialExpressionLogarithm10*>(E)) {}
        else if (dynamic_cast<const UMaterialExpressionArccosine*>(E)) {}
        else if (dynamic_cast<const UMaterialExpressionArccosineFast*>(E)) {}
        else if (dynamic_cast<const UMaterialExpressionArctangent2Fast*>(E)) {}
        else if (auto* SmJ = dynamic_cast<const UMaterialExpressionSphereMask*>(E)) ss << L", \"rad\": " << SmJ->AttenuationRadius << L", \"hard\": " << SmJ->HardnessPercent;
        else if (auto* Cbs = dynamic_cast<const UMaterialExpressionConstantBiasScale*>(E)) ss << L", \"bias\": " << Cbs->Bias << L", \"scale\": " << Cbs->Scale;
        else if (auto* Pow = dynamic_cast<const UMaterialExpressionPower*>(E)) ss << L", \"ce\": " << Pow->ConstExponent;
        else if (auto* Lerp = dynamic_cast<const UMaterialExpressionLinearInterpolate*>(E)) ss << L", \"ca\": " << Lerp->ConstA << L", \"cb\": " << Lerp->ConstB << L", \"cal\": " << Lerp->ConstAlpha;
        else if (auto* Pan = dynamic_cast<const UMaterialExpressionPanner*>(E)) ss << L", \"sx\": " << Pan->SpeedX << L", \"sy\": " << Pan->SpeedY;
        else if (dynamic_cast<const UMaterialExpressionDeriveNormalZ*>(E)) {}
        else if (dynamic_cast<const UMaterialExpressionReroute*>(E)) {}
        else if (auto* SinE = dynamic_cast<const UMaterialExpressionSine*>(E)) ss << L", \"per\": " << SinE->Period;
        else if (auto* CosE = dynamic_cast<const UMaterialExpressionCosine*>(E)) ss << L", \"per\": " << CosE->Period;
        else if (auto* Desat = dynamic_cast<const UMaterialExpressionDesaturation*>(E)) ss << L", \"luma\": [" << Desat->LuminanceFactors.R << L"," << Desat->LuminanceFactors.G << L"," << Desat->LuminanceFactors.B << L"]";
        else if (auto* Fres = dynamic_cast<const UMaterialExpressionFresnel*>(E)) ss << L", \"ce\": " << Fres->Exponent << L", \"f0\": " << Fres->BaseReflectFraction;
        else if (auto* IfE = dynamic_cast<const UMaterialExpressionIf*>(E)) ss << L", \"cb\": " << IfE->ConstB << L", \"eq\": " << IfE->ConstAEqualsB;
        else if (auto* Xf = dynamic_cast<const UMaterialExpressionTransform*>(E)) ss << L", \"st\": " << Xf->TransformSourceType << L", \"dt\": " << Xf->TransformType;
        else if (auto* Df = dynamic_cast<const UMaterialExpressionDepthFade*>(E)) ss << L", \"op\": " << Df->OpacityDefault << L", \"fd\": " << Df->FadeDistanceDefault;
        else if (auto* St = dynamic_cast<const UMaterialExpressionSceneTexture*>(E)) ss << L", \"stid\": " << (int)St->SceneTextureId << L", \"filt\": " << (St->bFiltered ? L"true" : L"false");
        else if (auto* VP = dynamic_cast<const UMaterialExpressionViewProperty*>(E)) ss << L", \"prop\": " << (int)VP->Property;
        else if (auto* WP = dynamic_cast<const UMaterialExpressionWorldPosition*>(E)) ss << L", \"wpt\": " << (int)WP->WorldPositionShaderOffset;
        else if (auto* Cust = dynamic_cast<const UMaterialExpressionCustom*>(E)) ss << L", \"outtype\": " << (int)Cust->OutputType << L", \"desc\": \"" << JsonEscape(Cust->Description).Data << L"\", \"code\": \"" << JsonEscape(Cust->Code).Data << L"\"";
        else if (auto* Slw = dynamic_cast<const UMaterialExpressionSingleLayerWaterMaterialOutput*>(E)) ss << L", \"slw\": true";
        else if (auto* SkyDir = dynamic_cast<const UMaterialExpressionSkyAtmosphereLightDirection*>(E)) ss << L", \"lidx\": " << SkyDir->LightIndex;
        else if (auto* SkyGnd = dynamic_cast<const UMaterialExpressionSkyAtmosphereLightIlluminanceOnGround*>(E)) ss << L", \"lidx\": " << SkyGnd->LightIndex;
        else if (auto* SkyDisk = dynamic_cast<const UMaterialExpressionSkyAtmosphereLightDiskLuminance*>(E)) ss << L", \"lidx\": " << SkyDisk->LightIndex;
        else if (auto* SME = dynamic_cast<const UMaterialExpressionShadingModel*>(E)) ss << L", \"sm\": " << (int)SME->ShadingModel;
        else if (auto* NRDecl = dynamic_cast<const UMaterialExpressionNamedRerouteDeclaration*>(E)) ss << L", \"name\": \"" << JsonEscape(NRDecl->Name.ToString()).Data << L"\"";
        else if (auto* NRUse = dynamic_cast<const UMaterialExpressionNamedRerouteUsage*>(E)) ss << L", \"decl\": " << GetId(NRUse->Declaration);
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
        bool firstIn = true;
        for (int j = 0; j < E->UniqueInputs.Num(); ++j) {
            FExpressionInput* In = E->UniqueInputs[j];
            if (!In || !In->Expression) continue;
            if (!firstIn) ss << L",";
            firstIn = false;
            ss << L"{\"dst\": \"" << JsonEscape(E->FindPinNameForPtr(In)).Data << L"\", \"id\": " << GetId(In->Expression) << L", \"src\": \"" << JsonEscape(ResolvePinFromInput(E, In)).Data << L"\"}";
        }
        ss << L"]}";
        if (i + 1 < Exprs.Num()) ss << L",";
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
            bool bUsedMeta = false;
            if (KV.Value.IsValid() && KV.Value->Type == EJson::Object && KV.Value->AsObject()) {
                auto TO = KV.Value->AsObject();
                bool bSrgb = true;
                if (TO->TryGetBoolField(TEXT("SRGB"), bSrgb)) { T->SRGB = bSrgb; bUsedMeta = true; }
                FString CompStr;
                if (TO->TryGetStringField(TEXT("CompressionSettings"), CompStr)) {
                    bUsedMeta = true;
                    if (CompStr.Contains(TEXT("Normalmap"))) T->CompressionSettings = TC_Normalmap;
                    else if (CompStr.Contains(TEXT("Masks"))) T->CompressionSettings = TC_Masks;
                }
            }
            if (!bUsedMeta) {
                if (KV.Key.EndsWith(TEXT("_N"), ESearchCase::IgnoreCase) || KV.Key.EndsWith(TEXT("_Normal"), ESearchCase::IgnoreCase)) {
                    T->CompressionSettings = TC_Normalmap; T->SRGB = false;
                } else if (KV.Key.EndsWith(TEXT("_M"), ESearchCase::IgnoreCase) || KV.Key.EndsWith(TEXT("_Mask"), ESearchCase::IgnoreCase)) {
                    T->CompressionSettings = TC_Masks; T->SRGB = false;
                }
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
        else if (BlendStr.Contains(TEXT("AlphaComposite"))) Mat.BlendMode = BLEND_AlphaComposite;
        else if (BlendStr.Contains(TEXT("AlphaHoldout"))) Mat.BlendMode = BLEND_AlphaHoldout;
    }
    if (MatObj->TryGetStringField(TEXT("ShadingModel"), SmStr)) {
        if (SmStr.Contains(TEXT("Unlit"))) Mat.SetShadingModel(MSM_Unlit);
        else if (SmStr.Contains(TEXT("FromMaterialExpression"))) Mat.SetShadingModel(MSM_FromMaterialExpression);
        else if (SmStr.Contains(TEXT("SubsurfaceProfile"))) Mat.SetShadingModel(MSM_SubsurfaceProfile);
        else if (SmStr.Contains(TEXT("PreintegratedSkin"))) Mat.SetShadingModel(MSM_PreintegratedSkin);
        else if (SmStr.Contains(TEXT("TwoSidedFoliage"))) Mat.SetShadingModel(MSM_TwoSidedFoliage);
        else if (SmStr.Contains(TEXT("Subsurface"))) Mat.SetShadingModel(MSM_Subsurface);
        else if (SmStr.Contains(TEXT("ClearCoat"))) Mat.SetShadingModel(MSM_ClearCoat);
        else if (SmStr.Contains(TEXT("Hair"))) Mat.SetShadingModel(MSM_Hair);
        else if (SmStr.Contains(TEXT("Cloth"))) Mat.SetShadingModel(MSM_Cloth);
        else if (SmStr.Contains(TEXT("Eye"))) Mat.SetShadingModel(MSM_Eye);
        else if (SmStr.Contains(TEXT("SingleLayerWater"))) Mat.SetShadingModel(MSM_SingleLayerWater);
        else if (SmStr.Contains(TEXT("ThinTranslucent"))) Mat.SetShadingModel(MSM_ThinTranslucent);
        else Mat.SetShadingModel(MSM_DefaultLit);
    }
    bool bTwoSided = false;
    if (MatObj->TryGetBoolField(TEXT("TwoSided"), bTwoSided)) Mat.TwoSided = bTwoSided;
    FString DomStr, TlmStr;
    if (MatObj->TryGetStringField(TEXT("MaterialDomain"), DomStr)) {
        if (DomStr.Contains(TEXT("DeferredDecal"))) Mat.MaterialDomain = MD_DeferredDecal;
        else if (DomStr.Contains(TEXT("LightFunction"))) Mat.MaterialDomain = MD_LightFunction;
        else if (DomStr.Contains(TEXT("Volume"))) Mat.MaterialDomain = MD_Volume;
        else if (DomStr.Contains(TEXT("PostProcess"))) Mat.MaterialDomain = MD_PostProcess;
        else if (DomStr.Contains(TEXT("UI"))) Mat.MaterialDomain = MD_UI;
    }
    if (MatObj->TryGetStringField(TEXT("TranslucencyLightingMode"), TlmStr)) {
        if (TlmStr.Contains(TEXT("VolumetricPerVertexDirectional"))) Mat.TranslucencyLightingMode = TLM_VolumetricPerVertexDirectional;
        else if (TlmStr.Contains(TEXT("VolumetricPerVertexNonDirectional"))) Mat.TranslucencyLightingMode = TLM_VolumetricPerVertexNonDirectional;
        else if (TlmStr.Contains(TEXT("VolumetricDirectional"))) Mat.TranslucencyLightingMode = TLM_VolumetricDirectional;
        else if (TlmStr.Contains(TEXT("VolumetricNonDirectional"))) Mat.TranslucencyLightingMode = TLM_VolumetricNonDirectional;
        else if (TlmStr.Contains(TEXT("SurfacePerPixelLighting"))) Mat.TranslucencyLightingMode = TLM_SurfacePerPixelLighting;
        else if (TlmStr.Contains(TEXT("Surface"))) Mat.TranslucencyLightingMode = TLM_Surface;
    }
    UMaterialEditingLibrary::ActiveMaterial = &Mat;
    bool bUseLegacy = false;
    for (int a = 2; a < argc; ++a) {
        if (std::wcscmp(argv[a], L"--legacy") == 0) bUseLegacy = true;
    }
    bool bOk = bUseLegacy
        ? FUExplorerShaderTranslator::TranslateMaterialShaderLegacy(&Mat, AsmStr, MatObj, ImportedTextures)
        : FUExplorerShaderTranslator::TranslateMaterialShader(&Mat, AsmStr, MatObj, ImportedTextures);
    if (argc >= 4 && std::wcscmp(argv[2], L"--dump-json") == 0) {
        DumpGraphJson(Mat, argv[3]);
        for (auto* T : OwnedTex) delete T;
        return bOk ? 0 : 10;
    }
    std::wprintf(L"Translated '%ls': ok=%d exprs=%d\n", *Mat.Name, bOk ? 1 : 0, Mat.GetExpressions().Num());

    const FExpressionInput& EmissiveIn = Mat.GetEditorOnlyData()->EmissiveColor;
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
        Env.vcol[1] = 0.15f + 0.12f * k;
        Env.vcol[2] = 0.8f - 0.1f * k;
        Env.vcol[3] = 1.0f;
        Env.time = 1.37f + 0.4f * k;

        if (k == 0 && EmissiveIn.Expression) DumpTree(EmissiveIn.Expression, ResolvePinFromInput(nullptr, &EmissiveIn), 0, Env);

        FVec4 Out{}; int ch = 3;
        if (EmissiveIn.Expression) {
            std::map<const UMaterialExpression*, FVec4> Memo;
            Out = EvalExpr(EmissiveIn.Expression, ResolvePinFromInput(nullptr, &EmissiveIn), Env, Memo, ch);
        }
        std::wprintf(L"CPP Sample %d: Emissive=(%.4f, %.4f, %.4f)\n", k, Out[0], Out[1], Out[2]);
    }

    for (auto* T : OwnedTex) delete T;
    return 0;
}

#include "UExplorerShaderTranslator.h"
#include "UExplorerAssetImporter.h"

#include "Engine/Texture2D.h"
#include "HAL/PlatformProcess.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant2Vector.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionConstant4Vector.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionDynamicParameter.h"
#include "Materials/MaterialExpressionObjectPositionWS.h"
#include "Materials/MaterialExpressionParticleColor.h"
#include "Materials/MaterialExpressionScreenPosition.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionTwoSidedSign.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionVertexTangentWS.h"
#include "Materials/MaterialExpressionViewProperty.h"
#include "Materials/MaterialExpressionWorldPosition.h"

DEFINE_LOG_CATEGORY_STATIC(LogUExplorerHlslLifter, Log, All);

namespace UExplorer::HlslLifter
{
	static bool IsFiniteFloat(float V) { return FMath::IsFinite(V); }

	static FString FmtFloat(float V)
	{
		if (FMath::IsNaN(V)) return TEXT("0.0f");
		if (!FMath::IsFinite(V)) return V < 0.0f ? TEXT("-3.4028234e38f") : TEXT("3.4028234e38f");
		if (V == 0.0f) return TEXT("0.0f");
		FString S = FString::Printf(TEXT("%.9g"), V);
		if (!S.Contains(TEXT(".")) && !S.Contains(TEXT("e")) && !S.Contains(TEXT("E")))
		{
			S += TEXT(".0");
		}
		return S + TEXT("f");
	}

	static FString FmtUIntFromFloatBits(float V)
	{
		uint32 Bits = 0;
		FMemory::Memcpy(&Bits, &V, sizeof(uint32));
		return FString::Printf(TEXT("0x%08Xu"), Bits);
	}

	static bool TryParseHexOrDecUInt(const FString& Raw, uint32& OutVal)
	{
		FString S = Raw.TrimStartAndEnd();
		bool bNeg = false;
		if (S.StartsWith(TEXT("-"))) { bNeg = true; S = S.Mid(1).TrimStartAndEnd(); }
		else if (S.StartsWith(TEXT("+"))) { S = S.Mid(1).TrimStartAndEnd(); }

		if (S.StartsWith(TEXT("0x"), ESearchCase::IgnoreCase))
		{
			uint64 Acc = 0;
			const FString H = S.Mid(2);
			if (H.IsEmpty()) return false;
			for (int32 i = 0; i < H.Len(); ++i)
			{
				const TCHAR C = H[i];
				if (C >= TEXT('0') && C <= TEXT('9')) Acc = (Acc << 4) | uint64(C - TEXT('0'));
				else if (C >= TEXT('a') && C <= TEXT('f')) Acc = (Acc << 4) | uint64(10 + C - TEXT('a'));
				else if (C >= TEXT('A') && C <= TEXT('F')) Acc = (Acc << 4) | uint64(10 + C - TEXT('A'));
				else return false;
			}
			OutVal = bNeg ? static_cast<uint32>(-static_cast<int64>(Acc)) : static_cast<uint32>(Acc);
			return true;
		}
		if (S.Contains(TEXT("INF"), ESearchCase::IgnoreCase))
		{
			const float F = bNeg ? -3.4028234e38f : 3.4028234e38f;
			FMemory::Memcpy(&OutVal, &F, sizeof(uint32));
			return true;
		}
		if (S.Contains(TEXT("IND"), ESearchCase::IgnoreCase) || S.Contains(TEXT("NAN"), ESearchCase::IgnoreCase))
		{
			OutVal = 0u;
			return true;
		}
		if (S.Contains(TEXT(".")) || S.Contains(TEXT("e")) || S.Contains(TEXT("E")))
		{
			const float F = (bNeg ? -1.0f : 1.0f) * FCString::Atof(*S);
			FMemory::Memcpy(&OutVal, &F, sizeof(uint32));
			return true;
		}
		int64 Acc = 0;
		for (int32 i = 0; i < S.Len(); ++i)
		{
			const TCHAR C = S[i];
			if (C < TEXT('0') || C > TEXT('9')) return false;
			Acc = Acc * 10 + (C - TEXT('0'));
		}
		OutVal = static_cast<uint32>(bNeg ? -Acc : Acc);
		return true;
	}

	static FString ParseLiteralToken(const FString& Tok, bool bAsFloat)
	{
		FString S = Tok.TrimStartAndEnd();
		if (S.Contains(TEXT("INF"), ESearchCase::IgnoreCase))
		{
			const bool bNeg = S.StartsWith(TEXT("-"));
			if (bAsFloat) return bNeg ? TEXT("-3.4028234e38f") : TEXT("3.4028234e38f");
			return bNeg ? TEXT("0xFF7FFFFFu") : TEXT("0x7F7FFFFFu");
		}
		if (S.Contains(TEXT("IND"), ESearchCase::IgnoreCase) || S.Contains(TEXT("NAN"), ESearchCase::IgnoreCase))
		{
			return bAsFloat ? TEXT("0.0f") : TEXT("0u");
		}
		if (bAsFloat)
		{
			if (S.StartsWith(TEXT("0x"), ESearchCase::IgnoreCase) || S.StartsWith(TEXT("-0x"), ESearchCase::IgnoreCase))
			{
				uint32 Bits = 0;
				TryParseHexOrDecUInt(S, Bits);
				return FString::Printf(TEXT("asfloat(0x%08Xu)"), Bits);
			}
			const float F = FCString::Atof(*S);
			return FmtFloat(F);
		}
		uint32 Bits = 0;
		TryParseHexOrDecUInt(S, Bits);
		return FString::Printf(TEXT("0x%08Xu"), Bits);
	}

	static void SplitRegSwizzle(const FString& Raw, FString& OutBase, FString& OutSwiz)
	{
		int32 DotIdx = INDEX_NONE;
		int32 RBr = INDEX_NONE;
		const bool bHasBr = Raw.FindLastChar(TEXT(']'), RBr);
		if (Raw.FindLastChar(TEXT('.'), DotIdx) && (!bHasBr || DotIdx > RBr))
		{
			OutBase = Raw.Left(DotIdx);
			OutSwiz = Raw.Mid(DotIdx + 1);
		}
		else
		{
			OutBase = Raw;
			OutSwiz.Empty();
		}
	}

	static int32 LaneIdx(TCHAR C)
	{
		if (C == TEXT('y') || C == TEXT('g')) return 1;
		if (C == TEXT('z') || C == TEXT('b')) return 2;
		if (C == TEXT('w') || C == TEXT('a')) return 3;
		return 0;
	}

	struct FInst
	{
		FString Op;
		bool bSat = false;
		TArray<FString> Args;
	};

	static bool ParseInst(const FString& RawLine, FInst& Out)
	{
		FString Line = RawLine.TrimStartAndEnd();
		// Strip trailing comments
		const int32 Cmt = Line.Find(TEXT("//"));
		if (Cmt != INDEX_NONE) Line = Line.Left(Cmt).TrimEnd();
		if (Line.IsEmpty()) return false;

		// Strip [precise(...)] annotations
		for (;;)
		{
			const int32 P = Line.Find(TEXT("[precise"), ESearchCase::IgnoreCase);
			if (P == INDEX_NONE) break;
			const int32 RelEnd = Line.Mid(P).Find(TEXT("]"));
			if (RelEnd == INDEX_NONE) break;
			const int32 End = P + RelEnd;
			Line = (Line.Left(P > 0 && Line[P - 1] == TEXT(' ') ? P - 1 : P) + Line.Mid(End + 1)).TrimStartAndEnd();
		}

		int32 Space = INDEX_NONE;
		int32 PD = 0;
		for (int32 i = 0; i < Line.Len(); ++i)
		{
			const TCHAR C = Line[i];
			if (C == TEXT('(')) ++PD;
			else if (C == TEXT(')')) PD = FMath::Max(0, PD - 1);
			else if (FChar::IsWhitespace(C) && PD == 0) { Space = i; break; }
		}
		if (Space == INDEX_NONE)
		{
			Out.Op = Line.ToLower();
			return true;
		}
		Out.Op = Line.Left(Space).ToLower();
		int32 ParenInOp = INDEX_NONE;
		if (Out.Op.FindChar(TEXT('('), ParenInOp)) Out.Op = Out.Op.Left(ParenInOp);
		if (Out.Op.EndsWith(TEXT("_sat")))
		{
			Out.bSat = true;
			Out.Op.LeftChopInline(4);
		}
		const FString Rest = Line.Mid(Space + 1);
		int32 PDepth = 0, BDepth = 0, Start = 0;
		for (int32 i = 0; i < Rest.Len(); ++i)
		{
			const TCHAR C = Rest[i];
			if (C == TEXT('(')) ++PDepth;
			else if (C == TEXT(')')) PDepth = FMath::Max(0, PDepth - 1);
			else if (C == TEXT('[')) ++BDepth;
			else if (C == TEXT(']')) BDepth = FMath::Max(0, BDepth - 1);
			else if (C == TEXT(',') && PDepth == 0 && BDepth == 0)
			{
				Out.Args.Add(Rest.Mid(Start, i - Start).TrimStartAndEnd());
				Start = i + 1;
			}
		}
		Out.Args.Add(Rest.Mid(Start).TrimStartAndEnd());
		return true;
	}

	struct FInputSigElem
	{
		FString Reg;
		FString Semantic;
		int32 Index = 0;
	};

	static TArray<FInputSigElem> ParseInputSignature(const FString& Asm)
	{
		TArray<FInputSigElem> Res;
		bool bInSig = false;
		TArray<FString> Lines;
		Asm.ParseIntoArrayLines(Lines);
		for (const FString& Raw : Lines)
		{
			const FString L = Raw.TrimStartAndEnd();
			if (L.StartsWith(TEXT("// Input signature:"))) { bInSig = true; continue; }
			if (bInSig)
			{
				if (L.StartsWith(TEXT("// Output signature:")) || !L.StartsWith(TEXT("//"))) break;
				const FString Body = L.Mid(2).TrimStartAndEnd();
				if (Body.IsEmpty() || Body.StartsWith(TEXT("Name")) || Body.StartsWith(TEXT("---"))) continue;
				if (Body.StartsWith(TEXT("no Input"))) break;
				TArray<FString> Toks;
				Body.ParseIntoArrayWS(Toks);
				if (Toks.Num() >= 4)
				{
					FInputSigElem E;
					E.Semantic = Toks[0];
					E.Index = FCString::Atoi(*Toks[1]);
					E.Reg = TEXT("v") + Toks[3];
					Res.Add(E);
				}
			}
		}
		return Res;
	}

	struct FLifterState
	{
		UMaterial* Mat = nullptr;
		TSharedPtr<FJsonObject> MatObj;
		const TMap<FString, UTexture2D*>* ImportedTextures = nullptr;
		UMaterialExpressionCustom* Custom = nullptr;
		TSet<FString> AddedInputs;
		int32 NodeX = -900;
		int32 NodeY = -400;

		int32 MatCbSlot = -1;
		int32 ViewCbSlot = -1;
		TMap<FString, int32> MpcCbSlots;
		TMap<int32, int32> ViewCbRemap;
		TMap<FString, FString> TexSlots;
		TMap<FString, FString> TexParamNames;
		TArray<FLinearColor> EvalCbSlots;
		TMap<FString, FString> TexDims; // "t0" -> "2d" | "cube" | "3d"
		TSet<int32> UsedTexRegs;
		TMap<int32, FString> BoundTexPinNames;
		bool bIsVs = false;
		bool bIsUi = false;
		bool bIsPostProcess = false;
		bool bIsDeferredGBuffer = false;
		bool bIsMasked = false;
		FString PsVertexFactory;
		FString SvPosOutputReg = TEXT("o5");
		bool bUsesClip = false;
		int32 MaxTempReg = 0;
		int32 MaxOutReg = 3;
		TMap<int32, int32> IndexableTemps;
		TSet<int32> DeclaredInputs;
		TSet<int32> UsedCbs;
		TMap<int32, int32> MaxCbSlot;

		FString AddInputExpr(const FString& PinName, UMaterialExpression* Expr, int32 OutIdx = 0)
		{
			if (!Custom || !Expr) return PinName;
			if (!AddedInputs.Contains(PinName))
			{
				AddedInputs.Add(PinName);
				FCustomInput In;
				In.InputName = FName(*PinName);
				In.Input.Connect(OutIdx, Expr);
				Custom->Inputs.Add(In);
			}
			return PinName;
		}

		template<typename T>
		T* SpawnExpr()
		{
			T* E = NewObject<T>(Mat);
			if (E)
			{
				E->MaterialExpressionEditorX = NodeX;
				E->MaterialExpressionEditorY = NodeY;
				NodeY += 110;
				Mat->GetExpressionCollection().AddExpression(E);
			}
			return E;
		}

		FString RemapViewCbInAsm(const FString& InAsm, int32 InViewCbSlot) const
		{
			if (ViewCbRemap.Num() == 0 || InViewCbSlot < 0 || InAsm.IsEmpty()) return InAsm;
			const FString Prefix = FString::Printf(TEXT("cb%d["), InViewCbSlot);
			const int32 Len = InAsm.Len();
			FString Out;
			Out.Reserve(Len + 32);
			int32 Pos = 0;
			while (Pos < Len)
			{
				const int32 Found = InAsm.Find(Prefix, ESearchCase::IgnoreCase, ESearchDir::FromStart, Pos);
				if (Found == INDEX_NONE) { Out.Append(*InAsm + Pos, Len - Pos); break; }
				const int32 NumStart = Found + Prefix.Len();
				int32 NumEnd = NumStart;
				while (NumEnd < Len && FChar::IsDigit(InAsm[NumEnd])) ++NumEnd;
				const bool bValidPrev = (Found == 0) || (!FChar::IsAlnum(InAsm[Found - 1]) && InAsm[Found - 1] != TEXT('_'));
				if (bValidPrev && NumEnd > NumStart && NumEnd < Len && InAsm[NumEnd] == TEXT(']'))
				{
					const int32 OldIdx = FCString::Atoi(*InAsm.Mid(NumStart, NumEnd - NumStart));
					if (const int32* NewIdx = ViewCbRemap.Find(OldIdx); NewIdx && *NewIdx != OldIdx)
					{
						Out.Append(*InAsm + Pos, NumStart - Pos);
						Out.AppendInt(*NewIdx);
						Pos = NumEnd;
						continue;
					}
				}
				Out.Append(*InAsm + Pos, NumStart - Pos);
				Pos = NumStart;
			}
			return Out;
		}

		FString MaskSwiz(const FString& Expr4, const FString& Swiz) const
		{
			if (Swiz.IsEmpty() || Swiz == TEXT("xyzw")) return Expr4;
			return FString::Printf(TEXT("(%s).%s"), *Expr4, *Swiz);
		}

		FString ExpandTo4(const FString& Expr, const FString& Swiz) const
		{
			if (Swiz.Len() == 4) return Expr;
			if (Swiz.Len() == 1) return FString::Printf(TEXT("(%s).xxxx"), *Expr);
			if (Swiz.Len() == 2) return FString::Printf(TEXT("(%s).xyyy"), *Expr);
			if (Swiz.Len() == 3) return FString::Printf(TEXT("(%s).xyzz"), *Expr);
			return Expr;
		}

		FString ResolveBase(const FString& Base) const
		{
			if (Base == TEXT("null")) return TEXT("float4(0,0,0,0)");
			if (Base.StartsWith(TEXT("r")) && Base.Len() > 1 && FChar::IsDigit(Base[1]))
			{
				return FString::Printf(TEXT("r%d"), FCString::Atoi(*Base.Mid(1)));
			}
			if (Base.StartsWith(TEXT("oDepth"))) return TEXT("oDepth4");
			if (Base.StartsWith(TEXT("o")) && Base.Len() > 1 && FChar::IsDigit(Base[1]))
			{
				return FString::Printf(TEXT("o%d"), FCString::Atoi(*Base.Mid(1)));
			}
			if (Base.StartsWith(TEXT("v")) && Base.Len() > 1 && FChar::IsDigit(Base[1]))
			{
				return FString::Printf(TEXT("v%d"), FCString::Atoi(*Base.Mid(1)));
			}
			if (Base.StartsWith(TEXT("x")))
			{
				const int32 LB = Base.Find(TEXT("["));
				const int32 RB = Base.Find(TEXT("]"));
				if (LB != INDEX_NONE && RB > LB)
				{
					const int32 Idx = FCString::Atoi(*Base.Mid(1, LB - 1));
					const FString Sub = Base.Mid(LB + 1, RB - LB - 1);
					return FString::Printf(TEXT("x%d[clamp((int)(%s), 0, %d)]"), Idx, *TranslateIdxExpr(Sub), FMath::Max(0, IndexableTemps.FindRef(Idx) - 1));
				}
			}
			if (Base.StartsWith(TEXT("cb")))
			{
				const int32 LB = Base.Find(TEXT("["));
				const int32 RB = Base.Find(TEXT("]"));
				if (LB != INDEX_NONE && RB > LB)
				{
					const int32 CbNum = FCString::Atoi(*Base.Mid(2, LB - 2));
					const FString Sub = Base.Mid(LB + 1, RB - LB - 1);
					const int32 MaxIdx = FMath::Max(0, MaxCbSlot.FindRef(CbNum));
					return FString::Printf(TEXT("cb%d_val[clamp((int)(%s), 0, %d)]"), CbNum, *TranslateIdxExpr(Sub), MaxIdx);
				}
			}
			return TEXT("float4(0,0,0,0)");
		}

		FString TranslateIdxExpr(const FString& Raw) const
		{
			FString S = Raw.TrimStartAndEnd();
			if (S.IsEmpty()) return TEXT("0");
			if (S.IsNumeric() || (S.StartsWith(TEXT("-")) && S.Mid(1).IsNumeric())) return S;
			// Handle "r0.x + 12" style index expressions
			TArray<FString> Parts;
			S.Replace(TEXT("-"), TEXT("+-")).ParseIntoArray(Parts, TEXT("+"), true);
			TArray<FString> Out;
			for (FString P : Parts)
			{
				P = P.TrimStartAndEnd();
				if (P.IsEmpty()) continue;
				const bool bNeg = P.StartsWith(TEXT("-"));
				if (bNeg) P = P.Mid(1).TrimStartAndEnd();
				if (P.IsNumeric())
				{
					Out.Add((bNeg ? TEXT("-") : TEXT("")) + P);
				}
				else
				{
					FString RB, RS;
					SplitRegSwizzle(P, RB, RS);
					const TCHAR Lane = RS.IsEmpty() ? TEXT('x') : RS[0];
					Out.Add(FString::Printf(TEXT("%sasint((%s).%c)"), bNeg ? TEXT("-") : TEXT(""), *ResolveBase(RB), Lane));
				}
			}
			return Out.Num() > 0 ? FString::Join(Out, TEXT(" + ")) : TEXT("0");
		}

		// Returns a float4 expression (or scalar/swizzled expression matching DstLen).
		FString TranslateSrc(const FString& RawArg, const FString& DstMask, bool bAsFloat = true) const
		{
			FString S = RawArg.TrimStartAndEnd();
			bool bNeg = false;
			bool bAbs = false;
			if (S.StartsWith(TEXT("-"))) { bNeg = true; S = S.Mid(1).TrimStartAndEnd(); }
			if (S.StartsWith(TEXT("|")) && S.EndsWith(TEXT("|")) && S.Len() >= 2)
			{
				bAbs = true;
				S = S.Mid(1, S.Len() - 2).TrimStartAndEnd();
			}

			const int32 DstLen = FMath::Clamp(DstMask.IsEmpty() ? 4 : DstMask.Len(), 1, 4);
			FString Expr;

			if (S.StartsWith(TEXT("l("), ESearchCase::IgnoreCase) && S.EndsWith(TEXT(")")))
			{
				FString Inner = S.Mid(2, S.Len() - 3);
				TArray<FString> Parts;
				Inner.ParseIntoArray(Parts, TEXT(","), true);
				if (Parts.Num() == 1)
				{
					const FString Lit = ParseLiteralToken(Parts[0], bAsFloat);
					if (DstLen == 1) Expr = Lit;
					else Expr = FString::Printf(TEXT("%s(%s)"), bAsFloat ? TEXT("float4") : TEXT("uint4"), *FString::Join(TArray<FString>{Lit, Lit, Lit, Lit}, TEXT(",")));
				}
				else
				{
					FString V[4];
					for (int32 i = 0; i < 4; ++i)
						V[i] = i < Parts.Num() ? ParseLiteralToken(Parts[i], bAsFloat) : (bAsFloat ? TEXT("0.0f") : TEXT("0u"));
					if (DstLen == 1)
					{
						Expr = V[LaneIdx(DstMask[0])];
					}
					else
					{
						TArray<FString> Picked;
						for (int32 i = 0; i < DstLen; ++i)
							Picked.Add(V[LaneIdx(DstMask[i])]);
						while (Picked.Num() < 4 && DstLen == 4) Picked.Add(V[3]);
						if (DstLen == 4) Expr = FString::Printf(TEXT("%s(%s,%s,%s,%s)"), bAsFloat ? TEXT("float4") : TEXT("uint4"), *Picked[0], *Picked[1], *Picked[2], *Picked[3]);
						else if (DstLen == 3) Expr = FString::Printf(TEXT("%s(%s,%s,%s)"), bAsFloat ? TEXT("float3") : TEXT("uint3"), *Picked[0], *Picked[1], *Picked[2]);
						else Expr = FString::Printf(TEXT("%s(%s,%s)"), bAsFloat ? TEXT("float2") : TEXT("uint2"), *Picked[0], *Picked[1]);
					}
				}
				if (bAsFloat)
				{
					if (bAbs) Expr = FString::Printf(TEXT("abs(%s)"), *Expr);
					if (bNeg) Expr = FString::Printf(TEXT("(-(%s))"), *Expr);
				}
				else if (bNeg)
				{
					Expr = FString::Printf(TEXT("asuint(-asint(%s))"), *Expr);
				}
				return Expr;
			}

			FString Base, Swiz;
			SplitRegSwizzle(S, Base, Swiz);
			FString BaseVal = ResolveBase(Base);
			if (bAsFloat)
			{
				if (Swiz.IsEmpty())
				{
					Expr = DstLen == 1 ? FString::Printf(TEXT("(%s).x"), *BaseVal)
						: DstLen == 2 ? FString::Printf(TEXT("(%s).xy"), *BaseVal)
						: DstLen == 3 ? FString::Printf(TEXT("(%s).xyz"), *BaseVal)
						: BaseVal;
				}
				else
				{
					FString Eff;
					if (Swiz.Len() == 1)
					{
						for (int32 i = 0; i < DstLen; ++i) Eff.AppendChar(Swiz[0]);
					}
					else if (DstMask.IsEmpty() || DstMask.Len() == 4)
					{
						Eff = Swiz.Left(DstLen);
						while (Eff.Len() < DstLen) Eff.AppendChar(Swiz[Swiz.Len() - 1]);
					}
					else
					{
						// In DXBC, dst masked write (e.g. "add r0.yz, r1.xyzw, r2.zwxy") reads the dst-lane indices from src swizzle!
						for (int32 i = 0; i < DstLen; ++i)
						{
							const int32 LI = FMath::Clamp(LaneIdx(DstMask[i]), 0, Swiz.Len() - 1);
							Eff.AppendChar(Swiz[LI]);
						}
					}
					Expr = FString::Printf(TEXT("(%s).%s"), *BaseVal, *Eff);
				}
				if (bAbs) Expr = FString::Printf(TEXT("abs(%s)"), *Expr);
				if (bNeg) Expr = FString::Printf(TEXT("(-(%s))"), *Expr);
			}
			else
			{
				FString Flt = TranslateSrc(RawArg.Replace(TEXT("-"), TEXT("")).Replace(TEXT("|"), TEXT("")), DstMask, true);
				Expr = FString::Printf(TEXT("asuint(%s)"), *Flt);
				if (bNeg) Expr = FString::Printf(TEXT("asuint(-asint(%s))"), *Expr);
			}
			return Expr;
		}

		// Returns raw float4 swizzled identically for dot products & sample coordinates (no dst-lane selection).
		FString TranslateRawSrc(const FString& RawArg, int32 NumComps, bool bAsFloat = true) const
		{
			const FString FullMask = FString(TEXT("xyzw")).Left(FMath::Clamp(NumComps, 1, 4));
			FString S = RawArg.TrimStartAndEnd();
			bool bNeg = false, bAbs = false;
			if (S.StartsWith(TEXT("-"))) { bNeg = true; S = S.Mid(1).TrimStartAndEnd(); }
			if (S.StartsWith(TEXT("|")) && S.EndsWith(TEXT("|")) && S.Len() >= 2)
			{
				bAbs = true;
				S = S.Mid(1, S.Len() - 2).TrimStartAndEnd();
			}
			if (S.StartsWith(TEXT("l("), ESearchCase::IgnoreCase) && S.EndsWith(TEXT(")")))
			{
				return TranslateSrc(RawArg, FullMask, bAsFloat);
			}
			FString Base, Swiz;
			SplitRegSwizzle(S, Base, Swiz);
			FString Eff = Swiz.IsEmpty() ? FullMask : Swiz.Left(NumComps);
			while (Eff.Len() < NumComps) Eff.AppendChar(Eff.IsEmpty() ? TEXT('x') : Eff[Eff.Len() - 1]);
			FString E = FString::Printf(TEXT("(%s).%s"), *ResolveBase(Base), *Eff);
			if (!bAsFloat) E = FString::Printf(TEXT("asuint(%s)"), *E);
			else
			{
				if (bAbs) E = FString::Printf(TEXT("abs(%s)"), *E);
				if (bNeg) E = FString::Printf(TEXT("(-(%s))"), *E);
			}
			return E;
		}

		FString EmitWrite(const FString& DstArg, const FString& ValExpr, bool bSat, bool bValIsUint = false) const
		{
			FString Base, Mask;
			SplitRegSwizzle(DstArg, Base, Mask);
			if (Base == TEXT("null")) return FString();
			FString Target = ResolveBase(Base);
			FString Val = bValIsUint ? FString::Printf(TEXT("asfloat(%s)"), *ValExpr) : ValExpr;
			if (bSat && !bValIsUint) Val = FString::Printf(TEXT("saturate(%s)"), *Val);
			if (Mask.IsEmpty() || Mask == TEXT("xyzw"))
				return FString::Printf(TEXT("  %s = %s;\n"), *Target, *Val);
			return FString::Printf(TEXT("  %s.%s = %s;\n"), *Target, *Mask, *Val);
		}

		FString EmitTexSample(const FString& Op, const TArray<FString>& Args)
		{
			// sample[_sat] dst, coord, tN.swiz, sM[, offset/lod/dx/dy]
			if (Args.Num() < 4) return FString();
			FString DstBase, DstMask;
			SplitRegSwizzle(Args[0], DstBase, DstMask);
			if (DstBase == TEXT("null")) return FString();

			FString TexBase, TexSwiz;
			SplitRegSwizzle(Args[2], TexBase, TexSwiz);
			const int32 TIdx = TexBase.StartsWith(TEXT("t")) ? FCString::Atoi(*TexBase.Mid(1)) : -1;
			const FString Dim = TexDims.FindRef(TexBase);
			const bool bCube = (Dim == TEXT("cube"));
			const bool b3D = (Dim == TEXT("3d"));
			const int32 CoordComps = (bCube || b3D) ? 3 : 2;
			const FString Coord = TranslateRawSrc(Args[1], CoordComps, true);

			FString Sample4;
			if (const FString* PinName = BoundTexPinNames.Find(TIdx))
			{
				const FString Smp = *PinName + TEXT("Sampler");
				if (Op == TEXT("sample_l") && Args.Num() >= 5)
				{
					const FString Lod = TranslateRawSrc(Args[4], 1, true);
					Sample4 = FString::Printf(TEXT("%s.SampleLevel(%s, %s, %s)"), **PinName, *Smp, *Coord, *Lod);
				}
				else if (Op == TEXT("sample_b") && Args.Num() >= 5)
				{
					const FString Bias = TranslateRawSrc(Args[4], 1, true);
					Sample4 = FString::Printf(TEXT("%s.SampleLevel(%s, %s, %s)"), **PinName, *Smp, *Coord, *Bias);
				}
				else if (Op == TEXT("sample_d") && Args.Num() >= 6)
				{
					const FString Dx = TranslateRawSrc(Args[4], CoordComps, true);
					const FString Dy = TranslateRawSrc(Args[5], CoordComps, true);
					Sample4 = FString::Printf(TEXT("%s.SampleGrad(%s, %s, %s, %s)"), **PinName, *Smp, *Coord, *Dx, *Dy);
				}
				else if (Op == TEXT("ld"))
				{
					const FString ICoord = TranslateRawSrc(Args[1], 3, false);
					Sample4 = FString::Printf(TEXT("%s.Load(asint(%s))"), **PinName, *ICoord);
				}
				else
				{
					Sample4 = bIsVs
						? FString::Printf(TEXT("%s.SampleLevel(%s, %s, 0.0f)"), **PinName, *Smp, *Coord)
						: FString::Printf(TEXT("%s.Sample(%s, %s)"), **PinName, *Smp, *Coord);
				}
			}
			else
			{
				// Unbound engine/scene/cube/volume texture fallback
				Sample4 = bIsPostProcess ? TEXT("float4(0.5f, 0.5f, 0.5f, 1.0f)") : TEXT("float4(0.5f, 0.5f, 0.5f, 1.0f)");
			}

			if (TexSwiz.IsEmpty()) TexSwiz = TEXT("xyzw");
			if (DstMask.IsEmpty() || DstMask == TEXT("xyzw"))
			{
				if (TexSwiz != TEXT("xyzw"))
					Sample4 = FString::Printf(TEXT("(%s).%s"), *Sample4, *TexSwiz);
			}
			else
			{
				// In DXBC, dst write mask picks lane indices out of the 4-component swizzled resource result.
				FString Eff;
				for (int32 i = 0; i < DstMask.Len(); ++i)
				{
					const int32 LI = FMath::Clamp(LaneIdx(DstMask[i]), 0, TexSwiz.Len() - 1);
					Eff.AppendChar(TexSwiz[LI]);
				}
				Sample4 = FString::Printf(TEXT("(%s).%s"), *Sample4, *Eff);
			}
			return EmitWrite(Args[0], Sample4, false);
		}

		void BuildCbAndInputDecls(FString& Code, const TArray<FInputSigElem>& Sig)
		{
			// Declare vertex/interpolator input registers v0..vN
			const bool bIsNiagaraSprite = PsVertexFactory.Contains(TEXT("NiagaraSprite")) || PsVertexFactory.Contains(TEXT("ParticleSprite"));
			const bool bIsNiagaraRibbon = PsVertexFactory.Contains(TEXT("NiagaraRibbon"));
			const bool bIsNiagaraMesh = PsVertexFactory.Contains(TEXT("NiagaraMesh"));
			const bool bHasTc0 = Sig.ContainsByPredicate([](const FInputSigElem& E) { return E.Semantic == TEXT("TEXCOORD") && E.Index == 0; });

			UMaterialExpressionWorldPosition* WPosExpr = nullptr;
			UMaterialExpressionObjectPositionWS* OPosExpr = nullptr;
			UMaterialExpressionCameraPositionWS* CamPosExpr = nullptr;
			UMaterialExpressionTime* TimeExpr = nullptr;
			UMaterialExpressionViewProperty* ViewSizeExpr = nullptr;
			UMaterialExpressionVertexColor* VColExpr = nullptr;
			UMaterialExpressionParticleColor* PColExpr = nullptr;
			UMaterialExpressionVertexNormalWS* NormExpr = nullptr;
			UMaterialExpressionVertexTangentWS* TangExpr = nullptr;
			UMaterialExpressionTwoSidedSign* TwoSidedExpr = nullptr;
			UMaterialExpressionScreenPosition* ScreenPosExpr = nullptr;
			TMap<int32, UMaterialExpressionTextureCoordinate*> TcExprs;

			auto GetWPos = [&]() { if (!WPosExpr) { WPosExpr = SpawnExpr<UMaterialExpressionWorldPosition>(); WPosExpr->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets; } return AddInputExpr(TEXT("In_WorldPos"), WPosExpr); };
			auto GetOPos = [&]() { if (!OPosExpr) OPosExpr = SpawnExpr<UMaterialExpressionObjectPositionWS>(); return AddInputExpr(TEXT("In_ObjPos"), OPosExpr); };
			auto GetCamPos = [&]() { if (!CamPosExpr) CamPosExpr = SpawnExpr<UMaterialExpressionCameraPositionWS>(); return AddInputExpr(TEXT("In_CamPos"), CamPosExpr); };
			auto GetTime = [&]() { if (!TimeExpr) TimeExpr = SpawnExpr<UMaterialExpressionTime>(); return AddInputExpr(TEXT("In_Time"), TimeExpr); };
			auto GetViewSize = [&]() { if (!ViewSizeExpr) { ViewSizeExpr = SpawnExpr<UMaterialExpressionViewProperty>(); ViewSizeExpr->Property = MEVP_ViewSize; } return AddInputExpr(TEXT("In_ViewSize"), ViewSizeExpr); };
			auto GetVCol = [&]() { if (!VColExpr) VColExpr = SpawnExpr<UMaterialExpressionVertexColor>(); return AddInputExpr(TEXT("In_VCol"), VColExpr); };
			auto GetPCol = [&]() { if (!PColExpr) PColExpr = SpawnExpr<UMaterialExpressionParticleColor>(); return AddInputExpr(TEXT("In_PCol"), PColExpr); };
			auto GetNorm = [&]() { if (!NormExpr) NormExpr = SpawnExpr<UMaterialExpressionVertexNormalWS>(); return AddInputExpr(TEXT("In_NormWS"), NormExpr); };
			auto GetTang = [&]() { if (!TangExpr) TangExpr = SpawnExpr<UMaterialExpressionVertexTangentWS>(); return AddInputExpr(TEXT("In_TangWS"), TangExpr); };
			auto GetTwoSided = [&]() { if (!TwoSidedExpr) TwoSidedExpr = SpawnExpr<UMaterialExpressionTwoSidedSign>(); return AddInputExpr(TEXT("In_TwoSided"), TwoSidedExpr); };
			auto GetScreenPos = [&]() { if (!ScreenPosExpr) ScreenPosExpr = SpawnExpr<UMaterialExpressionScreenPosition>(); return AddInputExpr(TEXT("In_ScreenPos"), ScreenPosExpr); };
			auto GetTc = [&](int32 Idx)
			{
				UMaterialExpressionTextureCoordinate*& T = TcExprs.FindOrAdd(Idx);
				if (!T) { T = SpawnExpr<UMaterialExpressionTextureCoordinate>(); T->CoordinateIndex = FMath::Clamp(Idx, 0, 7); }
				return AddInputExpr(FString::Printf(TEXT("In_UV%d"), Idx), T);
			};

			const FString WPos = GetWPos();
			const FString OPos = GetOPos();
			const FString CamPos = GetCamPos();
			const FString Time = GetTime();
			const FString ViewSize = GetViewSize();

			// Wire declared input registers v0..vN
			TMap<int32, FInputSigElem> SigByReg;
			for (const FInputSigElem& E : Sig)
			{
				if (E.Reg.StartsWith(TEXT("v")))
					SigByReg.Add(FCString::Atoi(*E.Reg.Mid(1)), E);
			}
			for (int32 RegIdx : DeclaredInputs)
			{
				FString Init = TEXT("float4(0,0,0,1)");
				if (const FInputSigElem* E = SigByReg.Find(RegIdx))
				{
					const FString& Sem = E->Semantic;
					const int32 Idx = E->Index;
					if (bIsVs)
					{
						if (Sem == TEXT("ATTRIBUTE") && Idx == 0) Init = FString::Printf(TEXT("float4((%s) - (%s), 1.0f)"), *WPos, *OPos);
						else if (Sem == TEXT("ATTRIBUTE") && Idx == 1) Init = FString::Printf(TEXT("float4(%s, 0.0f)"), *GetTang());
						else if (Sem == TEXT("ATTRIBUTE") && Idx == 2) Init = FString::Printf(TEXT("float4(%s, 1.0f)"), *GetNorm());
						else if (Sem == TEXT("ATTRIBUTE") && Idx == 3) Init = FString::Printf(TEXT("float4(%s, 1.0f)"), *GetVCol());
						else if (Sem == TEXT("ATTRIBUTE") && Idx >= 4 && Idx <= 7) Init = FString::Printf(TEXT("float4(%s, 0.0f, 0.0f)"), *GetTc(Idx - 4));
						else if (Sem == TEXT("ATTRIBUTE") && Idx == 8) Init = FString::Printf(TEXT("float4(1.0f, 0.0f, 0.0f, (%s).x)"), *OPos);
						else if (Sem == TEXT("ATTRIBUTE") && Idx == 9) Init = FString::Printf(TEXT("float4(0.0f, 1.0f, 0.0f, (%s).y)"), *OPos);
						else if (Sem == TEXT("ATTRIBUTE") && Idx == 10) Init = FString::Printf(TEXT("float4(0.0f, 0.0f, 1.0f, (%s).z)"), *OPos);
					}
					else
					{
						if (Sem == TEXT("TEXCOORD") && Idx == 10) Init = FString::Printf(TEXT("float4(%s, 0.0f)"), *GetTang());
						else if (Sem == TEXT("TEXCOORD") && Idx == 11) Init = FString::Printf(TEXT("float4(%s, 1.0f)"), *GetNorm());
						else if (Sem == TEXT("TANGENTX")) Init = FString::Printf(TEXT("float4(%s, 0.0f)"), *GetTang());
						else if (Sem == TEXT("TANGENTZ")) Init = FString::Printf(TEXT("float4(%s, 1.0f)"), *GetNorm());
						else if (Sem == TEXT("SV_IsFrontFace")) Init = FString::Printf(TEXT("((%s) > 0.0f) ? float4(1,1,1,1) : float4(0,0,0,0)"), *GetTwoSided());
						else if (Sem == TEXT("COLOR") && Idx == 0) Init = bIsUi ? TEXT("float4(1,1,1,1)") : FString::Printf(TEXT("float4(%s, 1.0f)"), *GetVCol());
						else if (Sem == TEXT("COLOR") && Idx == 1) Init = FString::Printf(TEXT("float4(%s, 1.0f)"), *GetPCol());
						else if (Sem == TEXT("COLOR") && Idx >= 2 && Idx <= 5)
						{
							UMaterialExpressionDynamicParameter* DP = SpawnExpr<UMaterialExpressionDynamicParameter>();
							DP->ParameterIndex = Idx - 2;
							const FString R = AddInputExpr(FString::Printf(TEXT("In_Dyn%dR"), Idx - 2), DP, 0);
							const FString G = AddInputExpr(FString::Printf(TEXT("In_Dyn%dG"), Idx - 2), DP, 1);
							const FString B = AddInputExpr(FString::Printf(TEXT("In_Dyn%dB"), Idx - 2), DP, 2);
							const FString A = AddInputExpr(FString::Printf(TEXT("In_Dyn%dA"), Idx - 2), DP, 3);
							Init = FString::Printf(TEXT("float4(%s,%s,%s,%s)"), *R, *G, *B, *A);
						}
						else if (Sem == TEXT("TEXCOORD") && Idx == 0)
						{
							Init = (bIsNiagaraSprite || bIsNiagaraRibbon)
								? FString::Printf(TEXT("float4(%s, 1.0f)"), *GetPCol())
								: FString::Printf(TEXT("float4(%s, %s)"), *GetTc(0), *GetTc(1));
						}
						else if (Sem == TEXT("TEXCOORD") && Idx == 1)
						{
							Init = (bIsUi || bIsNiagaraSprite || (bIsNiagaraMesh && !bHasTc0))
								? FString::Printf(TEXT("float4(%s, 0.0f, 0.0f)"), *GetTc(0))
								: FString::Printf(TEXT("float4(%s, 0.0f, 0.0f)"), *GetTc(1));
						}
						else if (Sem == TEXT("TEXCOORD") && Idx == 2)
						{
							Init = bIsNiagaraRibbon
								? FString::Printf(TEXT("float4(%s, 1.0f)"), *GetPCol())
								: FString::Printf(TEXT("float4(%s, 0.0f, 0.0f)"), *GetTc(2));
						}
						else if (Sem == TEXT("TEXCOORD") && Idx == 3)
						{
							Init = FString::Printf(TEXT("float4(%s, 0.0f, 0.0f)"), *GetTc(bIsNiagaraRibbon ? 0 : 3));
						}
						else if (Sem == TEXT("TEXCOORD") && Idx == 9) Init = FString::Printf(TEXT("float4(%s, 1.0f)"), *WPos);
						else if (Sem == TEXT("TEXCOORD") && Idx < 8) Init = FString::Printf(TEXT("float4(%s, 0.0f, 0.0f)"), *GetTc(Idx));
						else if (Sem == TEXT("PARTICLE_COLOR")) Init = FString::Printf(TEXT("float4(%s, 1.0f)"), *GetPCol());
						else if (Sem == TEXT("PARTICLE_DYNAMIC_PARAM"))
						{
							UMaterialExpressionDynamicParameter* DP = SpawnExpr<UMaterialExpressionDynamicParameter>();
							const FString R = AddInputExpr(TEXT("In_Dyn0R"), DP, 0);
							const FString G = AddInputExpr(TEXT("In_Dyn0G"), DP, 1);
							const FString B = AddInputExpr(TEXT("In_Dyn0B"), DP, 2);
							const FString A = AddInputExpr(TEXT("In_Dyn0A"), DP, 3);
							Init = FString::Printf(TEXT("float4(%s,%s,%s,%s)"), *R, *G, *B, *A);
						}
						else if (Sem.Equals(TEXT("SV_Position"), ESearchCase::IgnoreCase))
						{
							Init = FString::Printf(TEXT("float4((%s) * (%s), 0.0f, 1.0f)"), *GetScreenPos(), *ViewSize);
						}
					}
				}
				Code += FString::Printf(TEXT("  float4 v%d = %s;\n"), RegIdx, *Init);
			}

			// Constant buffer declarations
			for (int32 CbIdx : UsedCbs)
			{
				const int32 Count = FMath::Max(1, MaxCbSlot.FindRef(CbIdx) + 1);
				if (CbIdx == MatCbSlot)
				{
					Code += FString::Printf(TEXT("  float4 cb%d_val[%d];\n"), CbIdx, Count);
					for (int32 s = 0; s < Count; ++s)
					{
						if (EvalCbSlots.IsValidIndex(s))
						{
							const FLinearColor& C = EvalCbSlots[s];
							Code += FString::Printf(TEXT("  cb%d_val[%d] = float4(%s,%s,%s,%s);\n"), CbIdx, s, *FmtFloat(C.R), *FmtFloat(C.G), *FmtFloat(C.B), *FmtFloat(C.A));
						}
						else
						{
							Code += FString::Printf(TEXT("  cb%d_val[%d] = float4(0,0,0,0);\n"), CbIdx, s);
						}
					}
				}
				else if (CbIdx == ViewCbSlot)
				{
					Code += FString::Printf(TEXT("  float4 cb%d_val[%d];\n  for (int _ci = 0; _ci < %d; ++_ci) cb%d_val[_ci] = float4(0,0,0,0);\n"), CbIdx, Count, Count, CbIdx);
					auto SetV = [&](int32 Slot, const FString& Expr)
					{
						if (Slot < Count) Code += FString::Printf(TEXT("  cb%d_val[%d] = %s;\n"), CbIdx, Slot, *Expr);
					};
					SetV(0, TEXT("float4(1,0,0,0)")); SetV(1, TEXT("float4(0,1,0,0)")); SetV(2, TEXT("float4(0,0,1,0)")); SetV(3, TEXT("float4(0,0,0,1)"));
					SetV(12, TEXT("float4(1,0,0,0)")); SetV(13, TEXT("float4(0,1,0,0)")); SetV(14, TEXT("float4(0,0,1,0)"));
					SetV(16, TEXT("float4(1,0,0,0)")); SetV(17, TEXT("float4(0,1,0,0)")); SetV(18, TEXT("float4(0,0,1,0)"));
					SetV(24, TEXT("float4(1,0,0,0)")); SetV(25, TEXT("float4(0,1,0,0)")); SetV(26, TEXT("float4(0,0,1,0)"));
					SetV(31, TEXT("float4(0,0,0,1)"));
					SetV(44, TEXT("float4(1,0,0,0)")); SetV(45, TEXT("float4(0,1,0,0)")); SetV(46, TEXT("float4(0,0,1,0)")); SetV(47, TEXT("float4(0,0,0,1)"));
					SetV(65, TEXT("float4(0,0,0,-0.005f)"));
					SetV(66, TEXT("float4(0.5f,-0.5f,0.5f,0.5f)"));
					SetV(67, FString::Printf(TEXT("float4(%s, 0.0f)"), *CamPos));
					SetV(70, TEXT("float4(0,0,0,0)"));
					SetV(130, FString::Printf(TEXT("float4(%s, 1.0f/max(%s, float2(1,1)))"), *ViewSize, *ViewSize));
					SetV(132, FString::Printf(TEXT("float4(%s, 1.0f/max(%s, float2(1,1)))"), *ViewSize, *ViewSize));
					SetV(133, TEXT("float4(0,0,1,1)"));
					SetV(135, TEXT("float4(1,1,1,1)"));
					SetV(136, TEXT("float4(0,0,0,1)"));
					SetV(137, TEXT("float4(0,0,0,1)"));
					SetV(138, TEXT("float4(0,0,0,1)"));
					SetV(139, TEXT("float4(0,1,0,0)"));
					SetV(141, TEXT("float4(0,0,0,1)"));
					SetV(142, FString::Printf(TEXT("float4(0,0,%s,%s)"), *Time, *Time));
					SetV(144, TEXT("float4(asfloat(1u),0,asfloat(1u),asfloat(1u))"));
					SetV(229, TEXT("float4(0,0,0,1)"));
					SetV(230, TEXT("float4(asfloat(1u),asfloat(1u),asfloat(1u),asfloat(1u))"));
					SetV(232, TEXT("float4(asfloat(0xFFFFFFFFu),0,0,0)"));
				}
				else if (CbIdx == 1)
				{
					Code += FString::Printf(TEXT("  float4 cb1_val[%d];\n  for (int _ci = 0; _ci < %d; ++_ci) cb1_val[_ci] = float4(1,1,1,1);\n"), Count, Count);
					auto SetP = [&](int32 Slot, const FString& Expr)
					{
						if (Slot < Count) Code += FString::Printf(TEXT("  cb1_val[%d] = %s;\n"), Slot, *Expr);
					};
					SetP(0, TEXT("float4(1,0,0,0)")); SetP(1, TEXT("float4(0,1,0,0)")); SetP(2, TEXT("float4(0,0,1,0)"));
					SetP(3, FString::Printf(TEXT("float4(%s, 1.0f)"), *OPos));
					SetP(5, FString::Printf(TEXT("float4(%s, 100.0f)"), *OPos));
					SetP(6, TEXT("float4(1,0,0,0)")); SetP(7, TEXT("float4(0,1,0,0)")); SetP(8, TEXT("float4(0,0,1,0)"));
					SetP(9, FString::Printf(TEXT("float4(-(%s), 1.0f)"), *OPos));
					SetP(18, FString::Printf(TEXT("float4(%s, 1.0f)"), *OPos));
					SetP(20, TEXT("float4(0,1,0,0)"));
					SetP(24, TEXT("float4(0.25f,0.25f,0.25f,0.25f)"));
					SetP(26, TEXT("float4(0,0,0,0)"));
					SetP(34, TEXT("float4(0,0,0,0)"));
					SetP(114, TEXT("float4(0,0,0,0)"));
				}
				else
				{
					Code += FString::Printf(TEXT("  float4 cb%d_val[%d];\n  for (int _ci = 0; _ci < %d; ++_ci) cb%d_val[_ci] = float4(1,1,1,1);\n"), CbIdx, Count, Count, CbIdx);
				}
			}

			// Temp & output registers
			Code += FString::Printf(TEXT("  float4 _uex_prim_row[36];\n  for (int _pi = 0; _pi < 36; ++_pi) _uex_prim_row[_pi] = float4(1,1,1,1);\n"));
			Code += TEXT("  _uex_prim_row[0] = float4(1,0,0,0); _uex_prim_row[1] = float4(0,1,0,0); _uex_prim_row[2] = float4(0,0,1,0);\n");
			Code += FString::Printf(TEXT("  _uex_prim_row[3] = float4(%s, 1.0f); _uex_prim_row[5] = float4(%s, 100.0f);\n"), *OPos, *OPos);
			Code += TEXT("  _uex_prim_row[6] = float4(1,0,0,0); _uex_prim_row[7] = float4(0,1,0,0); _uex_prim_row[8] = float4(0,0,1,0);\n");
			Code += FString::Printf(TEXT("  _uex_prim_row[9] = float4(-(%s), 1.0f); _uex_prim_row[18] = float4(%s, 1.0f);\n"), *OPos, *OPos);
			Code += TEXT("  _uex_prim_row[20] = float4(0,1,0,0); _uex_prim_row[24] = float4(0.25f,0.25f,0.25f,0.25f);\n");
			Code += TEXT("  _uex_prim_row[26] = float4(0,0,0,0); _uex_prim_row[34] = float4(0,0,0,0);\n");
			for (int32 i = 0; i <= MaxTempReg; ++i)
				Code += FString::Printf(TEXT("  float4 r%d = float4(0,0,0,0);\n"), i);
			for (const auto& Pair : IndexableTemps)
				Code += FString::Printf(TEXT("  float4 x%d[%d];\n  for (int _xi=0;_xi<%d;++_xi) x%d[_xi]=float4(0,0,0,0);\n"), Pair.Key, Pair.Value, Pair.Value, Pair.Key);
			for (int32 i = 0; i <= MaxOutReg; ++i)
				Code += FString::Printf(TEXT("  float4 o%d = float4(0,0,0,0);\n"), i);
			Code += TEXT("  float4 oDepth4 = float4(0,0,0,0);\n");
			Code += TEXT("  bool _uex_discarded = false;\n");
		}

		void PreScan(const TArray<FString>& Lines)
		{
			for (const FString& Raw : Lines)
			{
				const FString L = Raw.TrimStartAndEnd();
				if (L.IsEmpty() || L.StartsWith(TEXT("//"))) continue;

				if (L.StartsWith(TEXT("dcl_temps")))
				{
					TArray<FString> T; L.ParseIntoArrayWS(T);
					if (T.Num() >= 2) MaxTempReg = FMath::Max(MaxTempReg, FCString::Atoi(*T[1]) - 1);
					continue;
				}
				if (L.StartsWith(TEXT("dcl_indexableTemp")))
				{
					// dcl_indexableTemp x0[16], 4
					const int32 XIdx = L.Find(TEXT("x"));
					const int32 LB = L.Find(TEXT("["));
					const int32 RB = L.Find(TEXT("]"));
					if (XIdx != INDEX_NONE && LB > XIdx && RB > LB)
						IndexableTemps.Add(FCString::Atoi(*L.Mid(XIdx + 1, LB - XIdx - 1)), FMath::Max(1, FCString::Atoi(*L.Mid(LB + 1, RB - LB - 1))));
					continue;
				}
				if (L.StartsWith(TEXT("dcl_resource_texture2d")))
				{
					const int32 TI = L.Find(TEXT("t"), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
					if (TI != INDEX_NONE) TexDims.Add(TEXT("t") + FString::FromInt(FCString::Atoi(*L.Mid(TI + 1))), TEXT("2d"));
					continue;
				}
				if (L.StartsWith(TEXT("dcl_resource_texturecube")))
				{
					const int32 TI = L.Find(TEXT("t"), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
					if (TI != INDEX_NONE) TexDims.Add(TEXT("t") + FString::FromInt(FCString::Atoi(*L.Mid(TI + 1))), TEXT("cube"));
					continue;
				}
				if (L.StartsWith(TEXT("dcl_resource_texture3d")))
				{
					const int32 TI = L.Find(TEXT("t"), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
					if (TI != INDEX_NONE) TexDims.Add(TEXT("t") + FString::FromInt(FCString::Atoi(*L.Mid(TI + 1))), TEXT("3d"));
					continue;
				}
				if (L.StartsWith(TEXT("dcl_output_siv")) && L.Contains(TEXT("position")))
				{
					TArray<FString> T; L.ParseIntoArrayWS(T);
					if (T.Num() >= 2)
					{
						FString B, S; SplitRegSwizzle(T[1].Replace(TEXT(","), TEXT("")), B, S);
						SvPosOutputReg = B;
					}
				}
				if (L.StartsWith(TEXT("dcl_output")))
				{
					TArray<FString> T; L.ParseIntoArrayWS(T);
					if (T.Num() >= 2 && T[1].StartsWith(TEXT("o")) && T[1].Len() > 1 && FChar::IsDigit(T[1][1]))
						MaxOutReg = FMath::Max(MaxOutReg, FCString::Atoi(*T[1].Mid(1)));
					continue;
				}
				if (L.StartsWith(TEXT("dcl_input")))
				{
					TArray<FString> T; L.ParseIntoArrayWS(T);
					for (const FString& Tok : T)
					{
						if (Tok.StartsWith(TEXT("v")) && Tok.Len() > 1 && FChar::IsDigit(Tok[1]))
						{
							DeclaredInputs.Add(FCString::Atoi(*Tok.Mid(1)));
							break;
						}
					}
					continue;
				}
				if (L.StartsWith(TEXT("dcl_"))) continue;

				// Track max cb slot and temp/out/tex refs in instructions
				FInst Inst;
				if (!ParseInst(L, Inst)) continue;
				if (Inst.Op == TEXT("discard_z") || Inst.Op == TEXT("discard_nz")) bUsesClip = true;
				for (const FString& A : Inst.Args)
				{
					FString Clean = A;
					Clean.RemoveFromStart(TEXT("-"));
					if (Clean.StartsWith(TEXT("|"))) Clean = Clean.Mid(1);
					if (Clean.EndsWith(TEXT("|"))) Clean.LeftChopInline(1);
					FString Base, Swiz;
					SplitRegSwizzle(Clean, Base, Swiz);
					if (Base.StartsWith(TEXT("cb")))
					{
						const int32 LB = Base.Find(TEXT("["));
						const int32 RB = Base.Find(TEXT("]"));
						if (LB != INDEX_NONE && RB > LB)
						{
							const int32 CbNum = FCString::Atoi(*Base.Mid(2, LB - 2));
							UsedCbs.Add(CbNum);
							const FString Sub = Base.Mid(LB + 1, RB - LB - 1);
							if (Sub.IsNumeric())
								MaxCbSlot.FindOrAdd(CbNum) = FMath::Max(MaxCbSlot.FindRef(CbNum), FCString::Atoi(*Sub));
							else
								MaxCbSlot.FindOrAdd(CbNum) = FMath::Max(MaxCbSlot.FindRef(CbNum), FMath::Max(EvalCbSlots.Num() + 4, 240));
						}
					}
					else if (Base.StartsWith(TEXT("r")) && Base.Len() > 1 && FChar::IsDigit(Base[1]))
						MaxTempReg = FMath::Max(MaxTempReg, FCString::Atoi(*Base.Mid(1)));
					else if (Base.StartsWith(TEXT("o")) && Base.Len() > 1 && FChar::IsDigit(Base[1]))
						MaxOutReg = FMath::Max(MaxOutReg, FCString::Atoi(*Base.Mid(1)));
					else if (Base.StartsWith(TEXT("t")) && Base.Len() > 1 && FChar::IsDigit(Base[1]))
						UsedTexRegs.Add(FCString::Atoi(*Base.Mid(1)));
					else if (Base.StartsWith(TEXT("v")) && Base.Len() > 1 && FChar::IsDigit(Base[1]))
						DeclaredInputs.Add(FCString::Atoi(*Base.Mid(1)));
				}
			}
			// Ensure EvalCbSlots bounds are covered when MatCbSlot is dynamically indexed
			if (MatCbSlot >= 0 && UsedCbs.Contains(MatCbSlot) && EvalCbSlots.Num() > 0)
				MaxCbSlot.FindOrAdd(MatCbSlot) = FMath::Max(MaxCbSlot.FindRef(MatCbSlot), EvalCbSlots.Num() - 1);
			if (ViewCbSlot >= 0 && UsedCbs.Contains(ViewCbSlot))
				MaxCbSlot.FindOrAdd(ViewCbSlot) = FMath::Max(MaxCbSlot.FindRef(ViewCbSlot), 232);
		}

		void BindTextures()
		{
			if (!ImportedTextures) return;
			for (int32 TIdx : UsedTexRegs)
			{
				const FString TKey = FString::Printf(TEXT("t%d"), TIdx);
				const FString Dim = TexDims.FindRef(TKey);
				if (Dim == TEXT("cube") || Dim == TEXT("3d")) continue;
				const FString* TexName = TexSlots.Find(TKey);
				if (!TexName || TexName->IsEmpty()) continue;
				UTexture2D* const* Found = ImportedTextures->Find(*TexName);
				if (!Found || !*Found) continue;
				const FString PinName = FString::Printf(TEXT("Tex_t%d"), TIdx);
				UMaterialExpressionTextureObject* TObj = SpawnExpr<UMaterialExpressionTextureObject>();
				if (!TObj) continue;
				TObj->Texture = *Found;
				TObj->SamplerType = (*Found)->CompressionSettings == TC_Normalmap ? SAMPLERTYPE_Normal : SAMPLERTYPE_LinearColor;
				AddInputExpr(PinName, TObj, 0);
				BoundTexPinNames.Add(TIdx, PinName);
			}
		}

		FString TranslateBody(const TArray<FString>& Lines)
		{
			FString Code;
			int32 LoopId = 0;
			int32 Depth = 0;
			for (const FString& Raw : Lines)
			{
				const FString L = Raw.TrimStartAndEnd();
				if (L.IsEmpty() || L.StartsWith(TEXT("//")) || L.StartsWith(TEXT("dcl_")) ||
					L.StartsWith(TEXT("ps_")) || L.StartsWith(TEXT("vs_")) || L.StartsWith(TEXT("cs_")))
					continue;

				FInst Inst;
				if (!ParseInst(L, Inst)) continue;
				const FString& Op = Inst.Op;

				if (Op == TEXT("ret")) { continue; }
				if (Op == TEXT("else")) { Code += TEXT("  } else {\n"); continue; }
				if (Op == TEXT("endif")) { Code += TEXT("  }\n"); Depth = FMath::Max(0, Depth - 1); continue; }
				if (Op == TEXT("endloop")) { Code += TEXT("  }\n"); Depth = FMath::Max(0, Depth - 1); continue; }
				if (Op == TEXT("endswitch")) { Code += TEXT("  }\n"); Depth = FMath::Max(0, Depth - 1); continue; }
				if (Op == TEXT("break")) { Code += TEXT("  break;\n"); continue; }
				if (Op == TEXT("loop")) { Code += FString::Printf(TEXT("  for (int _uex_l%d = 0; _uex_l%d < 128; ++_uex_l%d) {\n"), LoopId, LoopId, LoopId); ++LoopId; ++Depth; continue; }
				if (Op == TEXT("if_z") && Inst.Args.Num() >= 1) { Code += FString::Printf(TEXT("  if (asuint(%s) == 0u) {\n"), *TranslateRawSrc(Inst.Args[0], 1, true)); ++Depth; continue; }
				if (Op == TEXT("if_nz") && Inst.Args.Num() >= 1) { Code += FString::Printf(TEXT("  if (asuint(%s) != 0u) {\n"), *TranslateRawSrc(Inst.Args[0], 1, true)); ++Depth; continue; }
				if (Op == TEXT("breakc_z") && Inst.Args.Num() >= 1) { Code += FString::Printf(TEXT("  if (asuint(%s) == 0u) break;\n"), *TranslateRawSrc(Inst.Args[0], 1, true)); continue; }
				if (Op == TEXT("breakc_nz") && Inst.Args.Num() >= 1) { Code += FString::Printf(TEXT("  if (asuint(%s) != 0u) break;\n"), *TranslateRawSrc(Inst.Args[0], 1, true)); continue; }
				if (Op == TEXT("switch") && Inst.Args.Num() >= 1) { Code += FString::Printf(TEXT("  switch (asint(%s)) {\n"), *TranslateRawSrc(Inst.Args[0], 1, true)); ++Depth; continue; }
				if (Op == TEXT("case") && Inst.Args.Num() >= 1) { Code += FString::Printf(TEXT("  case %s:\n"), *TranslateRawSrc(Inst.Args[0], 1, false)); continue; }
				if (Op == TEXT("default")) { Code += TEXT("  default:\n"); continue; }
				if (Op == TEXT("discard_z") && Inst.Args.Num() >= 1)
				{
					if (!bIsVs) Code += FString::Printf(TEXT("  if (asuint(%s) == 0u) { _uex_discarded = true; clip(-1.0f); }\n"), *TranslateRawSrc(Inst.Args[0], 1, true));
					continue;
				}
				if (Op == TEXT("discard_nz") && Inst.Args.Num() >= 1)
				{
					if (!bIsVs) Code += FString::Printf(TEXT("  if (asuint(%s) != 0u) { _uex_discarded = true; clip(-1.0f); }\n"), *TranslateRawSrc(Inst.Args[0], 1, true));
					continue;
				}

				if (Op == TEXT("sample") || Op == TEXT("sample_l") || Op == TEXT("sample_b") || Op == TEXT("sample_d") || Op == TEXT("ld"))
				{
					Code += EmitTexSample(Op, Inst.Args);
					continue;
				}
				if (Op == TEXT("ld_structured_indexable") && Inst.Args.Num() >= 4)
				{
					// ld_structured_indexable(...) dst.mask, rowIdx, byteOffset, tN.swiz
					FString DstBase, DstMask, TexBase, TexSwiz;
					SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
					SplitRegSwizzle(Inst.Args[3], TexBase, TexSwiz);
					if (DstBase != TEXT("null"))
					{
						if (TexSwiz.IsEmpty()) TexSwiz = TEXT("xyzw");
						const FString RowIdx = FString::Printf(TEXT("((uint)asint(%s) %% 36u)"), *TranslateRawSrc(Inst.Args[1], 1, true));
						const FString RowExpr = FString::Printf(TEXT("_uex_prim_row[%s]"), *RowIdx);
						FString Eff;
						if (DstMask.IsEmpty() || DstMask == TEXT("xyzw"))
							Eff = TexSwiz;
						else
						{
							for (int32 mi = 0; mi < DstMask.Len(); ++mi)
								Eff.AppendChar(TexSwiz[FMath::Clamp(LaneIdx(DstMask[mi]), 0, TexSwiz.Len() - 1)]);
						}
						Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("(%s).%s"), *RowExpr, *Eff), false);
					}
					continue;
				}

				if (Op == TEXT("sincos") && Inst.Args.Num() >= 3)
				{
					FString B0, M0, B1, M1;
					SplitRegSwizzle(Inst.Args[0], B0, M0);
					SplitRegSwizzle(Inst.Args[1], B1, M1);
					const FString EffM = (B0 != TEXT("null")) ? M0 : M1;
					const FString Ang = TranslateSrc(Inst.Args[2], EffM.IsEmpty() ? TEXT("xyzw") : EffM, true);
					if (B0 != TEXT("null")) Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("sin(%s)"), *Ang), Inst.bSat);
					if (B1 != TEXT("null")) Code += EmitWrite(Inst.Args[1], FString::Printf(TEXT("cos(%s)"), *Ang), Inst.bSat);
					continue;
				}

				if (Op == TEXT("imul") && Inst.Args.Num() >= 4)
				{
					FString BHi, MHi, BLo, MLo;
					SplitRegSwizzle(Inst.Args[0], BHi, MHi);
					SplitRegSwizzle(Inst.Args[1], BLo, MLo);
					const FString Eff = MLo.IsEmpty() ? MHi : MLo;
					const FString A = TranslateSrc(Inst.Args[2], Eff, false);
					const FString B = TranslateSrc(Inst.Args[3], Eff, false);
					if (BLo != TEXT("null")) Code += EmitWrite(Inst.Args[1], FString::Printf(TEXT("(%s * %s)"), *A, *B), false, true);
					if (BHi != TEXT("null")) Code += EmitWrite(Inst.Args[0], TEXT("0u"), false, true);
					continue;
				}

				if (Inst.Args.Num() < 2) continue;
				FString DstBase, DstMask;
				SplitRegSwizzle(Inst.Args[0], DstBase, DstMask);
				const FString Mask = DstMask.IsEmpty() ? TEXT("xyzw") : DstMask;
				const int32 DstLen = FMath::Clamp(Mask.Len(), 1, 4);
				const FString FType = DstLen == 1 ? TEXT("float") : FString::Printf(TEXT("float%d"), DstLen);
				const FString UType = DstLen == 1 ? TEXT("uint") : FString::Printf(TEXT("uint%d"), DstLen);
				const FString IType = DstLen == 1 ? TEXT("int") : FString::Printf(TEXT("int%d"), DstLen);

				auto S = [&](int32 Idx, bool bF = true) { return TranslateSrc(Inst.Args[Idx], Mask, bF); };

				if (Op == TEXT("mov")) { Code += EmitWrite(Inst.Args[0], S(1), Inst.bSat); }
				else if (Op == TEXT("movc") && Inst.Args.Num() >= 4) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("((%s != 0u) ? %s : %s)"), *S(1, false), *S(2), *S(3)), Inst.bSat); }
				else if (Op == TEXT("add") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("(%s + %s)"), *S(1), *S(2)), Inst.bSat); }
				else if (Op == TEXT("mul") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("(%s * %s)"), *S(1), *S(2)), Inst.bSat); }
				else if (Op == TEXT("mad") && Inst.Args.Num() >= 4) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("(%s * %s + %s)"), *S(1), *S(2), *S(3)), Inst.bSat); }
				else if (Op == TEXT("div") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("(%s / %s)"), *S(1), *S(2)), Inst.bSat); }
				else if (Op == TEXT("min") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("min(%s, %s)"), *S(1), *S(2)), Inst.bSat); }
				else if (Op == TEXT("max") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("max(%s, %s)"), *S(1), *S(2)), Inst.bSat); }
				else if (Op == TEXT("dp2") && Inst.Args.Num() >= 3)
				{
					const FString D = FString::Printf(TEXT("dot(%s, %s)"), *TranslateRawSrc(Inst.Args[1], 2), *TranslateRawSrc(Inst.Args[2], 2));
					Code += EmitWrite(Inst.Args[0], DstLen == 1 ? D : FString::Printf(TEXT("(%s)(%s)"), *FType, *D), Inst.bSat);
				}
				else if (Op == TEXT("dp3") && Inst.Args.Num() >= 3)
				{
					const FString D = FString::Printf(TEXT("dot(%s, %s)"), *TranslateRawSrc(Inst.Args[1], 3), *TranslateRawSrc(Inst.Args[2], 3));
					Code += EmitWrite(Inst.Args[0], DstLen == 1 ? D : FString::Printf(TEXT("(%s)(%s)"), *FType, *D), Inst.bSat);
				}
				else if (Op == TEXT("dp4") && Inst.Args.Num() >= 3)
				{
					const FString D = FString::Printf(TEXT("dot(%s, %s)"), *TranslateRawSrc(Inst.Args[1], 4), *TranslateRawSrc(Inst.Args[2], 4));
					Code += EmitWrite(Inst.Args[0], DstLen == 1 ? D : FString::Printf(TEXT("(%s)(%s)"), *FType, *D), Inst.bSat);
				}
				else if (Op == TEXT("sqrt")) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("sqrt(max(%s, 0.0f))"), *S(1)), Inst.bSat); }
				else if (Op == TEXT("rsq")) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("rsqrt(%s)"), *S(1)), Inst.bSat); }
				else if (Op == TEXT("rcp")) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("rcp(%s)"), *S(1)), Inst.bSat); }
				else if (Op == TEXT("log")) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("log2(%s)"), *S(1)), Inst.bSat); }
				else if (Op == TEXT("exp")) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("exp2(%s)"), *S(1)), Inst.bSat); }
				else if (Op == TEXT("frc")) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("frac(%s)"), *S(1)), Inst.bSat); }
				else if (Op == TEXT("round_ni")) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("floor(%s)"), *S(1)), Inst.bSat); }
				else if (Op == TEXT("round_pi")) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("ceil(%s)"), *S(1)), Inst.bSat); }
				else if (Op == TEXT("round_z")) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("trunc(%s)"), *S(1)), Inst.bSat); }
				else if (Op == TEXT("round_ne")) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("round(%s)"), *S(1)), Inst.bSat); }
				else if (Op.StartsWith(TEXT("deriv_rtx"))) { Code += EmitWrite(Inst.Args[0], bIsVs ? TEXT("0.0f") : FString::Printf(TEXT("ddx(%s)"), *S(1)), Inst.bSat); }
				else if (Op.StartsWith(TEXT("deriv_rty"))) { Code += EmitWrite(Inst.Args[0], bIsVs ? TEXT("0.0f") : FString::Printf(TEXT("ddy(%s)"), *S(1)), Inst.bSat); }
				// Float comparisons -> 0xFFFFFFFFu / 0u
				else if (Op == TEXT("lt") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("((%s < %s) ? (%s)0xFFFFFFFFu : (%s)0u)"), *S(1), *S(2), *UType, *UType), false, true); }
				else if (Op == TEXT("ge") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("((%s >= %s) ? (%s)0xFFFFFFFFu : (%s)0u)"), *S(1), *S(2), *UType, *UType), false, true); }
				else if (Op == TEXT("eq") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("((%s == %s) ? (%s)0xFFFFFFFFu : (%s)0u)"), *S(1), *S(2), *UType, *UType), false, true); }
				else if (Op == TEXT("ne") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("((%s != %s) ? (%s)0xFFFFFFFFu : (%s)0u)"), *S(1), *S(2), *UType, *UType), false, true); }
				// Int/uint comparisons
				else if (Op == TEXT("ult") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("((%s < %s) ? (%s)0xFFFFFFFFu : (%s)0u)"), *S(1, false), *S(2, false), *UType, *UType), false, true); }
				else if (Op == TEXT("uge") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("((%s >= %s) ? (%s)0xFFFFFFFFu : (%s)0u)"), *S(1, false), *S(2, false), *UType, *UType), false, true); }
				else if (Op == TEXT("ilt") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("((asint(%s) < asint(%s)) ? (%s)0xFFFFFFFFu : (%s)0u)"), *S(1, false), *S(2, false), *UType, *UType), false, true); }
				else if (Op == TEXT("ige") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("((asint(%s) >= asint(%s)) ? (%s)0xFFFFFFFFu : (%s)0u)"), *S(1, false), *S(2, false), *UType, *UType), false, true); }
				else if (Op == TEXT("ieq") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("((%s == %s) ? (%s)0xFFFFFFFFu : (%s)0u)"), *S(1, false), *S(2, false), *UType, *UType), false, true); }
				else if (Op == TEXT("ine") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("((%s != %s) ? (%s)0xFFFFFFFFu : (%s)0u)"), *S(1, false), *S(2, false), *UType, *UType), false, true); }
				// Bitwise / integer math
				else if (Op == TEXT("and") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("(%s & %s)"), *S(1, false), *S(2, false)), false, true); }
				else if (Op == TEXT("or") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("(%s | %s)"), *S(1, false), *S(2, false)), false, true); }
				else if (Op == TEXT("xor") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("(%s ^ %s)"), *S(1, false), *S(2, false)), false, true); }
				else if (Op == TEXT("not")) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("(~(%s))"), *S(1, false)), false, true); }
				else if (Op == TEXT("ishl") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("(%s << (%s & 31u))"), *S(1, false), *S(2, false)), false, true); }
				else if (Op == TEXT("ushr") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("(%s >> (%s & 31u))"), *S(1, false), *S(2, false)), false, true); }
				else if (Op == TEXT("ishr") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("asuint(asint(%s) >> (%s & 31u))"), *S(1, false), *S(2, false)), false, true); }
				else if (Op == TEXT("iadd") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("(%s + %s)"), *S(1, false), *S(2, false)), false, true); }
				else if (Op == TEXT("ineg")) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("asuint(-asint(%s))"), *S(1, false)), false, true); }
				else if (Op == TEXT("imad") && Inst.Args.Num() >= 4) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("(%s * %s + %s)"), *S(1, false), *S(2, false), *S(3, false)), false, true); }
				else if (Op == TEXT("imin") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("asuint(min(asint(%s), asint(%s)))"), *S(1, false), *S(2, false)), false, true); }
				else if (Op == TEXT("imax") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("asuint(max(asint(%s), asint(%s)))"), *S(1, false), *S(2, false)), false, true); }
				else if (Op == TEXT("umin") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("min(%s, %s)"), *S(1, false), *S(2, false)), false, true); }
				else if (Op == TEXT("umax") && Inst.Args.Num() >= 3) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("max(%s, %s)"), *S(1, false), *S(2, false)), false, true); }
				else if (Op == TEXT("utof")) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("(%s)(%s)"), *FType, *S(1, false)), Inst.bSat); }
				else if (Op == TEXT("itof")) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("(%s)(asint(%s))"), *FType, *S(1, false)), Inst.bSat); }
				else if (Op == TEXT("ftou")) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("(%s)(%s)"), *UType, *S(1)), false, true); }
				else if (Op == TEXT("ftoi")) { Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("asuint((%s)(%s))"), *IType, *S(1)), false, true); }
				else if (Op == TEXT("bfi") && Inst.Args.Num() >= 5)
				{
					Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("(((%s & ((1u << (%s & 31u)) - 1u)) << (%s & 31u)) | (%s & ~(((1u << (%s & 31u)) - 1u) << (%s & 31u))))"), *S(3, false), *S(1, false), *S(2, false), *S(4, false), *S(1, false), *S(2, false)), false, true);
				}
				else if (Op == TEXT("ubfe") && Inst.Args.Num() >= 4)
				{
					Code += EmitWrite(Inst.Args[0], FString::Printf(TEXT("((%s >> (%s & 31u)) & ((1u << (%s & 31u)) - 1u))"), *S(3, false), *S(2, false), *S(1, false)), false, true);
				}
				else
				{
					Code += FString::Printf(TEXT("  // unhandled op: %s\n"), *L);
				}
			}
			return Code;
		}
	};

	static void LoadCommonMeta(FLifterState& S, const TSharedPtr<FJsonObject>& MatObj, bool bIsVs)
	{
		S.bIsVs = bIsVs;
		S.MatObj = MatObj;
		if (!MatObj.IsValid()) return;
		double N = 0;
		if (MatObj->TryGetNumberField(bIsVs ? TEXT("VsMaterialCbSlot") : TEXT("PsMaterialCbSlot"), N)) S.MatCbSlot = static_cast<int32>(N);
		if (MatObj->TryGetNumberField(bIsVs ? TEXT("VsViewCbSlot") : TEXT("PsViewCbSlot"), N)) S.ViewCbSlot = static_cast<int32>(N);
		MatObj->TryGetStringField(TEXT("PsVertexFactory"), S.PsVertexFactory);
		const TSharedPtr<FJsonObject>* RemapObj = nullptr;
		if (MatObj->TryGetObjectField(TEXT("ViewCbRemap"), RemapObj) && RemapObj && RemapObj->IsValid())
		{
			for (const auto& P : (*RemapObj)->Values)
				if (P.Value.IsValid() && P.Value->Type == EJson::Number)
					S.ViewCbRemap.Add(FCString::Atoi(*FString(P.Key)), static_cast<int32>(P.Value->AsNumber()));
		}
		const TSharedPtr<FJsonObject>* TexSlotsObj = nullptr;
		if (MatObj->TryGetObjectField(bIsVs ? TEXT("VsTextureSlots") : TEXT("PsTextureSlots"), TexSlotsObj) && TexSlotsObj && TexSlotsObj->IsValid())
			for (const auto& P : (*TexSlotsObj)->Values)
				S.TexSlots.Add(FString(P.Key), P.Value->AsString());
		if (bIsVs && S.TexSlots.Num() == 0 && MatObj->TryGetObjectField(TEXT("PsTextureSlots"), TexSlotsObj) && TexSlotsObj && TexSlotsObj->IsValid())
			for (const auto& P : (*TexSlotsObj)->Values)
				S.TexSlots.Add(FString(P.Key), P.Value->AsString());
		const TArray<TSharedPtr<FJsonValue>>* EvalArr = nullptr;
		if (MatObj->TryGetArrayField(TEXT("EvaluatedCbSlots"), EvalArr) && EvalArr)
		{
			for (const auto& V : *EvalArr)
			{
				const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
				if (V.IsValid() && V->TryGetArray(A) && A && A->Num() >= 4)
					S.EvalCbSlots.Add(FLinearColor(float((*A)[0]->AsNumber()), float((*A)[1]->AsNumber()), float((*A)[2]->AsNumber()), float((*A)[3]->AsNumber())));
			}
		}
	}
}

bool FUExplorerShaderTranslator::TranslateMaterialShaderCustomHlsl(
	UMaterial* TargetMaterial,
	const FString& PixelShaderAsm,
	const TSharedPtr<FJsonObject>& MatObj,
	const TMap<FString, UTexture2D*>& ImportedTextures)
{
	using namespace UExplorer::HlslLifter;
	if (!TargetMaterial || PixelShaderAsm.IsEmpty()) return false;

	const bool bIsUi = (TargetMaterial->MaterialDomain == MD_UI);
	const bool bIsPP = (TargetMaterial->MaterialDomain == MD_PostProcess);
	const bool bIsLF = (TargetMaterial->MaterialDomain == MD_LightFunction);
	const bool bIsVol = (TargetMaterial->MaterialDomain == MD_Volume);
	const bool bIsUnlit = TargetMaterial->GetShadingModels().HasShadingModel(MSM_Unlit);
	const bool bIsTranslucent = (TargetMaterial->BlendMode == BLEND_Translucent || TargetMaterial->BlendMode == BLEND_Additive ||
		TargetMaterial->BlendMode == BLEND_Modulate || TargetMaterial->BlendMode == BLEND_AlphaComposite || TargetMaterial->BlendMode == BLEND_AlphaHoldout);
	const bool bIsMasked = (TargetMaterial->BlendMode == BLEND_Masked);
	const bool bIsGBuffer = (!bIsUi && !bIsPP && !bIsLF && !bIsVol && !bIsUnlit && !bIsTranslucent);

	// 1) Pixel Shader Custom HLSL node
	FLifterState Ps;
	Ps.Mat = TargetMaterial;
	Ps.ImportedTextures = &ImportedTextures;
	Ps.bIsUi = bIsUi;
	Ps.bIsPostProcess = bIsPP;
	Ps.bIsDeferredGBuffer = bIsGBuffer;
	Ps.bIsMasked = bIsMasked;
	LoadCommonMeta(Ps, MatObj, false);

	const FString EffectivePsAsm = Ps.RemapViewCbInAsm(PixelShaderAsm, Ps.ViewCbSlot);
	TArray<FString> PsLines;
	EffectivePsAsm.ParseIntoArrayLines(PsLines);
	const TArray<FInputSigElem> PsSig = ParseInputSignature(EffectivePsAsm);

	UMaterialExpressionCustom* PsNode = Ps.SpawnExpr<UMaterialExpressionCustom>();
	if (!PsNode) return false;
	PsNode->MaterialExpressionEditorX = -260;
	PsNode->MaterialExpressionEditorY = -120;
	PsNode->Description = TEXT("UExplorer_DXBC_PS_Lifter");
	PsNode->OutputType = CMOT_Float3; // Return value = EmissiveColor
	Ps.Custom = PsNode;

	if (bIsGBuffer)
	{
		FCustomOutput OutBC; OutBC.OutputName = TEXT("OutBaseColor"); OutBC.OutputType = CMOT_Float3; PsNode->AdditionalOutputs.Add(OutBC);
		FCustomOutput OutN;  OutN.OutputName  = TEXT("OutNormal");    OutN.OutputType  = CMOT_Float3; PsNode->AdditionalOutputs.Add(OutN);
		FCustomOutput OutM;  OutM.OutputName  = TEXT("OutMetallic");  OutM.OutputType  = CMOT_Float1; PsNode->AdditionalOutputs.Add(OutM);
		FCustomOutput OutS;  OutS.OutputName  = TEXT("OutSpecular");  OutS.OutputType  = CMOT_Float1; PsNode->AdditionalOutputs.Add(OutS);
		FCustomOutput OutR;  OutR.OutputName  = TEXT("OutRoughness"); OutR.OutputType  = CMOT_Float1; PsNode->AdditionalOutputs.Add(OutR);
		if (bIsMasked)
		{
			FCustomOutput OutOM; OutOM.OutputName = TEXT("OutOpacityMask"); OutOM.OutputType = CMOT_Float1; PsNode->AdditionalOutputs.Add(OutOM);
		}
		TargetMaterial->bTangentSpaceNormal = false;
	}
	else if (bIsTranslucent)
	{
		FCustomOutput OutOp; OutOp.OutputName = TEXT("OutOpacity"); OutOp.OutputType = CMOT_Float1; PsNode->AdditionalOutputs.Add(OutOp);
	}
	else if (bIsMasked)
	{
		FCustomOutput OutOM; OutOM.OutputName = TEXT("OutOpacityMask"); OutOM.OutputType = CMOT_Float1; PsNode->AdditionalOutputs.Add(OutOM);
	}

	Ps.PreScan(PsLines);
	Ps.BindTextures();

	FString PsCode;
	Ps.BuildCbAndInputDecls(PsCode, PsSig);
	PsCode += Ps.TranslateBody(PsLines);
	if (bIsGBuffer)
	{
		PsCode += TEXT("  OutBaseColor = o3.xyz;\n");
		PsCode += TEXT("  OutNormal = (dot(o1.xyz * 2.0f - 1.0f, o1.xyz * 2.0f - 1.0f) > 1e-6f) ? normalize(o1.xyz * 2.0f - 1.0f) : float3(0,0,1);\n");
		PsCode += TEXT("  OutMetallic = saturate(o2.x);\n");
		PsCode += TEXT("  OutSpecular = saturate(o2.y);\n");
		PsCode += TEXT("  OutRoughness = saturate(o2.z);\n");
		if (bIsMasked) PsCode += TEXT("  OutOpacityMask = _uex_discarded ? 0.0f : 1.0f;\n");
	}
	else if (bIsTranslucent)
	{
		if (TargetMaterial->BlendMode == BLEND_Additive || TargetMaterial->BlendMode == BLEND_Modulate)
			PsCode += TEXT("  OutOpacity = 1.0f;\n");
		else
			PsCode += TEXT("  OutOpacity = saturate(o0.w);\n");
	}
	else if (bIsMasked)
	{
		PsCode += TEXT("  OutOpacityMask = _uex_discarded ? 0.0f : 1.0f;\n");
	}
	PsCode += TEXT("  return o0.xyz;\n");
	PsNode->Code = PsCode;
	PsNode->RebuildOutputs();

	UMaterialEditingLibrary::ConnectMaterialProperty(PsNode, TEXT(""), MP_EmissiveColor);
	if (bIsGBuffer)
	{
		UMaterialEditingLibrary::ConnectMaterialProperty(PsNode, TEXT("OutBaseColor"), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(PsNode, TEXT("OutNormal"), MP_Normal);
		UMaterialEditingLibrary::ConnectMaterialProperty(PsNode, TEXT("OutMetallic"), MP_Metallic);
		UMaterialEditingLibrary::ConnectMaterialProperty(PsNode, TEXT("OutSpecular"), MP_Specular);
		UMaterialEditingLibrary::ConnectMaterialProperty(PsNode, TEXT("OutRoughness"), MP_Roughness);
		if (bIsMasked) UMaterialEditingLibrary::ConnectMaterialProperty(PsNode, TEXT("OutOpacityMask"), MP_OpacityMask);
	}
	else if (bIsTranslucent)
	{
		UMaterialEditingLibrary::ConnectMaterialProperty(PsNode, TEXT("OutOpacity"), MP_Opacity);
	}
	else if (bIsMasked)
	{
		UMaterialEditingLibrary::ConnectMaterialProperty(PsNode, TEXT("OutOpacityMask"), MP_OpacityMask);
	}

	// 2) Vertex Shader WPO Custom HLSL node (when VertexShaderAsm is present and has ATTRIBUTE0)
	bool bConnectedWpo = false;
	FString VertexShaderAsm;
	if (MatObj.IsValid() && MatObj->TryGetStringField(TEXT("VertexShaderAsm"), VertexShaderAsm) && !VertexShaderAsm.IsEmpty())
	{
		FLifterState Vs;
		Vs.Mat = TargetMaterial;
		Vs.ImportedTextures = &ImportedTextures;
		LoadCommonMeta(Vs, MatObj, true);
		const FString EffectiveVsAsm = Vs.RemapViewCbInAsm(VertexShaderAsm, Vs.ViewCbSlot);
		const TArray<FInputSigElem> VsSig = ParseInputSignature(EffectiveVsAsm);
		const bool bHasAttr0 = VsSig.ContainsByPredicate([](const FInputSigElem& E) { return E.Semantic == TEXT("ATTRIBUTE") && E.Index == 0; });
		if (bHasAttr0 && !Vs.PsVertexFactory.Contains(TEXT("ParticleSprite")) && !Vs.PsVertexFactory.Contains(TEXT("Niagara")))
		{
			TArray<FString> VsLines;
			EffectiveVsAsm.ParseIntoArrayLines(VsLines);
			UMaterialExpressionCustom* VsNode = Vs.SpawnExpr<UMaterialExpressionCustom>();
			if (VsNode)
			{
				VsNode->MaterialExpressionEditorX = -260;
				VsNode->MaterialExpressionEditorY = 260;
				VsNode->Description = TEXT("UExplorer_DXBC_VS_WPO_Lifter");
				VsNode->OutputType = CMOT_Float3;
				Vs.Custom = VsNode;
				Vs.PreScan(VsLines);
				Vs.BindTextures();
				FString VsCode;
				Vs.BuildCbAndInputDecls(VsCode, VsSig);
				VsCode += Vs.TranslateBody(VsLines);
				VsCode += FString::Printf(TEXT("  return %s.xyz - In_WorldPos.xyz;\n"), *Vs.SvPosOutputReg);
				VsNode->Code = VsCode;
				VsNode->RebuildOutputs();
				bConnectedWpo = UMaterialEditingLibrary::ConnectMaterialProperty(VsNode, TEXT(""), MP_WorldPositionOffset);
			}
		}
	}

	UE_LOG(LogUExplorerHlslLifter, Display,
		TEXT("[HLSL Lifter] '%s': PS=%d chars (%d inputs, %d cbs, %d tex), WPO=%d"),
		*TargetMaterial->GetName(), PsCode.Len(), PsNode->Inputs.Num(), Ps.UsedCbs.Num(), Ps.BoundTexPinNames.Num(), bConnectedWpo ? 1 : 0);
	return true;
}

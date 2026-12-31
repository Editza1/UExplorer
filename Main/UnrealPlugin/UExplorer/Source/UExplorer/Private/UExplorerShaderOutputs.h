#pragma once

#include "Materials/Material.h"

namespace UExplorer::Shader
{
	struct FRootOutputSlot
	{
		FString Name;
		FExpressionInput* Input;
		FLinearColor Color;
	};

	inline void CollectRootOutputSlots(UMaterial* Mat, TArray<FRootOutputSlot>& OutSlots)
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
#ifdef UEXPLORER_HEADLESS
		AddIfValid(TEXT("ClearCoat"),           Ed->CustomData0,                        FLinearColor(0.85f, 0.70f, 0.25f, 1.f));
		AddIfValid(TEXT("ClearCoatRoughness"),  Ed->CustomData1,                        FLinearColor(0.75f, 0.60f, 0.20f, 1.f));
#else
		AddIfValid(TEXT("ClearCoat"),           Ed->ClearCoat,                          FLinearColor(0.85f, 0.70f, 0.25f, 1.f));
		AddIfValid(TEXT("ClearCoatRoughness"),  Ed->ClearCoatRoughness,                 FLinearColor(0.75f, 0.60f, 0.20f, 1.f));
#endif
	}
}

#include "UExplorerAuditCommandlet.h"

#include "UExplorerAssetImporter.h"
#include "UExplorerDotNetHost.h"
#include "UExplorerSettings.h"

#include "HAL/IConsoleManager.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/EngineVersionComparison.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UObject/UObjectIterator.h"
#include "WidgetBlueprint.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Animation/WidgetAnimation.h"
#include "Animation/MovieSceneWidgetMaterialTrack.h"
#include "Tracks/MovieSceneByteTrack.h"
#include "Tracks/MovieScenePropertyTrack.h"
#include "Sections/MovieSceneParameterSection.h"
#include "MovieScene.h"
#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Actor.h"
#include "Animation/SkeletalMeshActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "PhysicsEngine/BodySetup.h"
#include "Misc/FileHelper.h"
#include "NiagaraSystem.h"
#include "NiagaraEmitter.h"
#include "NiagaraScript.h"
#include "NiagaraScriptSource.h"
#include "NiagaraGraph.h"
#include "NiagaraNodeFunctionCall.h"
#include "NiagaraNodeInput.h"
#include "NiagaraNodeOutput.h"
#include "NiagaraDataInterfaceColorCurve.h"
#include "NiagaraDataInterfaceCurve.h"
#include "NiagaraDataInterfaceVectorCurve.h"
#include "NiagaraDataInterfaceVector2DCurve.h"

DEFINE_LOG_CATEGORY_STATIC(LogUExplorerAudit, Log, All);

UUExplorerAuditCommandlet::UUExplorerAuditCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UUExplorerAuditCommandlet::Main(const FString& Params)
{
	UE_LOG(LogUExplorerAudit, Display, TEXT("=== UExplorer Headless HLSL Audit Starting ==="));

	FString TranslatorMode;
	if (FParse::Value(*Params, TEXT("TranslatorMode="), TranslatorMode) && !TranslatorMode.IsEmpty())
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("uexplorer.TranslatorMode")))
		{
			Var->Set(*TranslatorMode.TrimStartAndEnd(), ECVF_SetByCommandline);
			UE_LOG(LogUExplorerAudit, Display, TEXT("TranslatorMode = %s"), *Var->GetString());
		}
	}

	FString NiagaraMode;
	if (FParse::Value(*Params, TEXT("NiagaraMode="), NiagaraMode) && !NiagaraMode.IsEmpty())
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("uexplorer.NiagaraMode")))
		{
			Var->Set(*NiagaraMode.TrimStartAndEnd(), ECVF_SetByCommandline);
			UE_LOG(LogUExplorerAudit, Display, TEXT("NiagaraMode = %s"), *Var->GetString());
		}
	}

	// 1. Clear HLSLReports folder
	FString ReportsDir;
	if (TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("UExplorer")))
		ReportsDir = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Saved"), TEXT("HLSLReports"));
	else
		ReportsDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("UExplorer"), TEXT("HLSLReports"));

	if (IFileManager::Get().DirectoryExists(*ReportsDir))
	{
		TArray<FString> OldReports;
		IFileManager::Get().FindFiles(OldReports, *FPaths::Combine(ReportsDir, TEXT("*_hlslreport.txt")), true, false);
		IFileManager::Get().FindFiles(OldReports, *FPaths::Combine(ReportsDir, TEXT("*_audit.json")), true, false);
		for (const FString& F : OldReports)
		{
			IFileManager::Get().Delete(*FPaths::Combine(ReportsDir, F), false, true, true);
		}
		UE_LOG(LogUExplorerAudit, Display, TEXT("Cleared %d old HLSL reports in %s"), OldReports.Num(), *ReportsDir);
	}

	// 1b. Optional direct manifest import mode (bypasses pak mount so pre-exported multi-version / dynamic-key assets can be verified in UE 5.9).
	FString ManifestListStr;
	if (FParse::Value(*Params, TEXT("Manifests="), ManifestListStr) && !ManifestListStr.IsEmpty())
	{
		FUExplorerAssetImporter::SetOutputPlugin(TEXT("UExplorerVerify"), {});
		TArray<FString> ManifestPaths;
		const TCHAR* Delims[] = { TEXT(";"), TEXT("+") };
		ManifestListStr.ParseIntoArray(ManifestPaths, Delims, 2, true);
		int32 OkCount = 0, FailCount = 0;
		for (FString MPath : ManifestPaths)
		{
			MPath = MPath.TrimStartAndEnd().TrimQuotes();
			if (MPath.IsEmpty()) continue;
			const bool bOk = FUExplorerAssetImporter::ImportManifestFile(MPath);
			UE_LOG(LogUExplorerAudit, Display, TEXT("[%s] Manifest '%s'"), bOk ? TEXT("OK") : TEXT("FAIL-IMP"), *MPath);
			if (bOk) ++OkCount; else ++FailCount;
		}
		if (FParse::Param(*Params, TEXT("DumpWidgets")))
		{
			for (TObjectIterator<UWidgetBlueprint> It; It; ++It)
			{
				UWidgetBlueprint* BP = *It;
				if (!BP || !BP->GetPathName().StartsWith(TEXT("/UExplorerVerify/"))) continue;
				UE_LOG(LogUExplorerAudit, Display, TEXT("[WBP] %s (Anims=%d)"), *BP->GetPathName(), BP->Animations.Num());
				if (BP->WidgetTree)
				{
					TArray<UWidget*> AllW;
					BP->WidgetTree->GetAllWidgets(AllW);
					for (UWidget* W : AllW)
					{
						if (UTextBlock* TB = Cast<UTextBlock>(W))
						{
							const FLinearColor C = TB->GetColorAndOpacity().GetSpecifiedColor();
							const FSlateFontInfo& F = TB->GetFont();
							const FVector2D Sh = TB->GetShadowOffset();
							const FLinearColor ShC = TB->GetShadowColorAndOpacity();
							UE_LOG(LogUExplorerAudit, Display, TEXT("  [TEXT] %s (%s): Col=(%.2f,%.2f,%.2f,%.2f) Font=%s Size=%.1f Type=%s Out=%d OutMat=%s Sh=(%.1f,%.1f) ShC=(%.2f,%.2f,%.2f,%.2f)"),
								*TB->GetName(), *TB->GetClass()->GetName(), C.R, C.G, C.B, C.A,
								F.FontObject ? *F.FontObject->GetName() : TEXT("None"), F.Size, *F.TypefaceFontName.ToString(),
								F.OutlineSettings.OutlineSize, F.OutlineSettings.OutlineMaterial ? *F.OutlineSettings.OutlineMaterial->GetName() : TEXT("None"),
								Sh.X, Sh.Y, ShC.R, ShC.G, ShC.B, ShC.A);
						}
						else if (UBorder* Br = Cast<UBorder>(W))
						{
							const FSlateBrush& B = Br->Background;
							const FLinearColor TC = B.TintColor.GetSpecifiedColor();
							UE_LOG(LogUExplorerAudit, Display, TEXT("  [BORDER] %s (%s): DrawAs=%d Res=%s Tint=(%.2f,%.2f,%.2f,%.2f)"),
								*Br->GetName(), *Br->GetClass()->GetName(), static_cast<int32>(B.DrawAs),
								B.GetResourceObject() ? *B.GetResourceObject()->GetName() : TEXT("None"), TC.R, TC.G, TC.B, TC.A);
						}
						else if (UButton* Bt = Cast<UButton>(W))
						{
							const FButtonStyle& S = Bt->GetStyle();
							UE_LOG(LogUExplorerAudit, Display, TEXT("  [BUTTON] %s: Normal=%s Hovered=%s Pressed=%s Disabled=%s"),
								*Bt->GetName(),
								S.Normal.GetResourceObject() ? *S.Normal.GetResourceObject()->GetName() : TEXT("None"),
								S.Hovered.GetResourceObject() ? *S.Hovered.GetResourceObject()->GetName() : TEXT("None"),
								S.Pressed.GetResourceObject() ? *S.Pressed.GetResourceObject()->GetName() : TEXT("None"),
								S.Disabled.GetResourceObject() ? *S.Disabled.GetResourceObject()->GetName() : TEXT("None"));
						}
					}
				}
				for (UWidgetAnimation* Anim : BP->Animations)
				{
					if (!Anim) continue;
					FString BDesc;
					for (const FWidgetAnimationBinding& AB : Anim->AnimationBindings)
						BDesc += FString::Printf(TEXT("%s(slot=%s,root=%d) "), *AB.WidgetName.ToString(), *AB.SlotWidgetName.ToString(), AB.bIsRootWidget ? 1 : 0);
					UE_LOG(LogUExplorerAudit, Display, TEXT("  [ANIM] %s: Bindings=[%s]"), *Anim->GetName(), *BDesc.TrimEnd());
					if (const UMovieScene* MS = Anim->MovieScene)
					{
						for (const FMovieSceneBinding& B : MS->GetBindings())
						{
							for (UMovieSceneTrack* T : B.GetTracks())
							{
								if (!T) continue;
								FString Extra;
								if (UMovieSceneWidgetMaterialTrack* WMT = Cast<UMovieSceneWidgetMaterialTrack>(T))
								{
									TArray<FString> Parts;
									for (const FName& N : WMT->GetBrushPropertyNamePath()) Parts.Add(N.ToString());
									Extra = TEXT("BrushPath=[") + FString::Join(Parts, TEXT(",")) + TEXT("]");
								}
								else if (UMovieSceneByteTrack* BT = Cast<UMovieSceneByteTrack>(T))
								{
									Extra = FString::Printf(TEXT("Prop=%s Enum=%s"), *BT->GetPropertyName().ToString(), BT->GetEnum() ? *BT->GetEnum()->GetName() : TEXT("None"));
								}
								else if (UMovieScenePropertyTrack* PT = Cast<UMovieScenePropertyTrack>(T))
								{
									Extra = FString::Printf(TEXT("Prop=%s"), *PT->GetPropertyName().ToString());
								}
								FString Secs;
								for (UMovieSceneSection* S : T->GetAllSections())
								{
									if (UMovieSceneParameterSection* PS = Cast<UMovieSceneParameterSection>(S))
									{
										TSet<FName> PNames;
										PS->GetParameterNames(PNames);
										TArray<FString> PN;
										for (const FName& N : PNames) PN.Add(N.ToString());
										int32 ScalarKeys = 0, ColorKeys = 0;
										for (const auto& E : PS->GetScalarParameterNamesAndCurves()) ScalarKeys += E.ParameterCurve.GetNumKeys();
										for (const auto& E : PS->GetColorParameterNamesAndCurves()) ColorKeys += E.RedCurve.GetNumKeys();
										Secs += FString::Printf(TEXT("Params(%s,sKeys=%d,cKeys=%d) "), *FString::Join(PN, TEXT(",")), ScalarKeys, ColorKeys);
									}
									else if (S)
									{
										Secs += S->GetClass()->GetName() + TEXT(" ");
									}
								}
								UE_LOG(LogUExplorerAudit, Display, TEXT("    [TRACK] %s %s Secs=[%s]"), *T->GetClass()->GetName(), *Extra, *Secs.TrimEnd());
							}
						}
					}
				}
			}
			for (TObjectIterator<UFont> It; It; ++It)
			{
				UFont* F = *It;
				if (!F || !F->GetPathName().StartsWith(TEXT("/UExplorerVerify/"))) continue;
#if UE_VERSION_OLDER_THAN(5, 7, 0)
				const FCompositeFont& CF = F->CompositeFont;
#else
				const FCompositeFont& CF = F->GetInternalCompositeFont();
#endif
				UE_LOG(LogUExplorerAudit, Display, TEXT("  [FONT] %s: Default=%d Fallback=%d Sub=%d LegacySize=%d"),
					*F->GetPathName(), CF.DefaultTypeface.Fonts.Num(), CF.FallbackTypeface.Typeface.Fonts.Num(), CF.SubTypefaces.Num(), F->LegacyFontSize);
			}
			for (TObjectIterator<UFontFace> It; It; ++It)
			{
				UFontFace* FF = *It;
				if (!FF || !FF->GetPathName().StartsWith(TEXT("/UExplorerVerify/"))) continue;
				UE_LOG(LogUExplorerAudit, Display, TEXT("  [FONTFACE] %s: Bytes=%d Policy=%d"),
					*FF->GetPathName(), FF->GetFontFaceData()->GetData().Num(), static_cast<int32>(FF->LoadingPolicy));
			}
		}
		if (FParse::Param(*Params, TEXT("DumpMeshes")))
		{
			for (TObjectIterator<UStaticMesh> It; It; ++It)
			{
				UStaticMesh* SM = *It;
				if (!SM || !SM->GetPathName().StartsWith(TEXT("/UExplorerVerify/"))) continue;
				UE_LOG(LogUExplorerAudit, Display, TEXT("[SM] %s (Slots=%d)"), *SM->GetPathName(), SM->GetStaticMaterials().Num());
				const TArray<FStaticMaterial>& Mats = SM->GetStaticMaterials();
				for (int32 i = 0; i < Mats.Num(); ++i)
				{
					UE_LOG(LogUExplorerAudit, Display, TEXT("  [SLOT %d] SlotName=%s Imported=%s Mat=%s"),
						i, *Mats[i].MaterialSlotName.ToString(), *Mats[i].ImportedMaterialSlotName.ToString(),
						Mats[i].MaterialInterface ? *Mats[i].MaterialInterface->GetName() : TEXT("None"));
				}
				if (const UBodySetup* BS = SM->GetBodySetup())
				{
					UE_LOG(LogUExplorerAudit, Display, TEXT("  [COLLISION] TraceFlag=%d DoubleSided=%d Profile=%s Enabled=%d ObjectType=%d SimPhysics=%d Boxes=%d Spheres=%d Sphyls=%d Convex=%d Tapered=%d"),
						static_cast<int32>(BS->GetCollisionTraceFlag()),
						BS->bDoubleSidedGeometry ? 1 : 0,
						*BS->DefaultInstance.GetCollisionProfileName().ToString(),
						static_cast<int32>(BS->DefaultInstance.GetCollisionEnabled()),
						static_cast<int32>(BS->DefaultInstance.GetObjectType()),
						BS->DefaultInstance.bSimulatePhysics ? 1 : 0,
						BS->AggGeom.BoxElems.Num(), BS->AggGeom.SphereElems.Num(), BS->AggGeom.SphylElems.Num(),
						BS->AggGeom.ConvexElems.Num(), BS->AggGeom.TaperedCapsuleElems.Num());
					for (int32 i = 0; i < BS->AggGeom.BoxElems.Num(); ++i)
					{
						const FKBoxElem& E = BS->AggGeom.BoxElems[i];
						UE_LOG(LogUExplorerAudit, Display, TEXT("    [BOX %d] Center=(%.2f,%.2f,%.2f) Size=(%.2f,%.2f,%.2f) Rot=(P=%.2f,Y=%.2f,R=%.2f) CollisionEnabled=%d RestOffset=%.2f"),
							i, E.Center.X, E.Center.Y, E.Center.Z, E.X, E.Y, E.Z,
							E.Rotation.Pitch, E.Rotation.Yaw, E.Rotation.Roll,
							static_cast<int32>(E.GetCollisionEnabled()), E.RestOffset);
					}
					for (int32 i = 0; i < BS->AggGeom.SphereElems.Num(); ++i)
					{
						const FKSphereElem& E = BS->AggGeom.SphereElems[i];
						UE_LOG(LogUExplorerAudit, Display, TEXT("    [SPHERE %d] Center=(%.2f,%.2f,%.2f) Radius=%.2f"), i, E.Center.X, E.Center.Y, E.Center.Z, E.Radius);
					}
					for (int32 i = 0; i < BS->AggGeom.SphylElems.Num(); ++i)
					{
						const FKSphylElem& E = BS->AggGeom.SphylElems[i];
						UE_LOG(LogUExplorerAudit, Display, TEXT("    [SPHYL %d] Center=(%.2f,%.2f,%.2f) Radius=%.2f Length=%.2f"), i, E.Center.X, E.Center.Y, E.Center.Z, E.Radius, E.Length);
					}
					for (int32 i = 0; i < BS->AggGeom.ConvexElems.Num(); ++i)
					{
						const FKConvexElem& E = BS->AggGeom.ConvexElems[i];
						UE_LOG(LogUExplorerAudit, Display, TEXT("    [CONVEX %d] Verts=%d Indices=%d ElemBox=(Min=%.2f,%.2f,%.2f Max=%.2f,%.2f,%.2f)"),
							i, E.VertexData.Num(), E.IndexData.Num(),
							E.ElemBox.Min.X, E.ElemBox.Min.Y, E.ElemBox.Min.Z, E.ElemBox.Max.X, E.ElemBox.Max.Y, E.ElemBox.Max.Z);
					}
				}
				else
				{
					UE_LOG(LogUExplorerAudit, Display, TEXT("  [COLLISION] No BodySetup"));
				}
			}
		}
		if (FParse::Param(*Params, TEXT("DumpSkeletal")))
		{
			for (TObjectIterator<USkeletalMesh> It; It; ++It)
			{
				USkeletalMesh* SK = *It;
				if (!SK || !SK->GetPathName().StartsWith(TEXT("/UExplorerVerify/"))) continue;
				UE_LOG(LogUExplorerAudit, Display, TEXT("[SKM] %s (Bones=%d LODs=%d Bounds=(O=%.1f,%.1f,%.1f E=%.1f,%.1f,%.1f) Mats=%d)"),
					*SK->GetPathName(), SK->GetRefSkeleton().GetNum(), SK->GetLODNum(),
					SK->GetImportedBounds().Origin.X, SK->GetImportedBounds().Origin.Y, SK->GetImportedBounds().Origin.Z,
					SK->GetImportedBounds().BoxExtent.X, SK->GetImportedBounds().BoxExtent.Y, SK->GetImportedBounds().BoxExtent.Z,
					SK->GetMaterials().Num());
				const TArray<FSkeletalMaterial>& SKMats = SK->GetMaterials();
				for (int32 i = 0; i < SKMats.Num(); ++i)
				{
					UE_LOG(LogUExplorerAudit, Display, TEXT("  [SKSLOT %d] SlotName=%s Mat=%s"),
						i, *SKMats[i].MaterialSlotName.ToString(),
						SKMats[i].MaterialInterface ? *SKMats[i].MaterialInterface->GetName() : TEXT("None"));
				}
			}
			UWorld* EditorWorld = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
			for (TObjectIterator<ASkeletalMeshActor> It; It; ++It)
			{
				ASkeletalMeshActor* SMA = *It;
				if (!SMA || (EditorWorld && SMA->GetWorld() != EditorWorld)) continue;
				USkeletalMeshComponent* SMC = SMA->GetSkeletalMeshComponent();
				const USkeletalMesh* SkAsset = SMC ? SMC->GetSkeletalMeshAsset() : nullptr;
				UE_LOG(LogUExplorerAudit, Display, TEXT("[SKACTOR] Label=%s Mesh=%s Loc=(%.2f,%.2f,%.2f) Rot=(P=%.2f,Y=%.2f,R=%.2f) Scale=(%.2f,%.2f,%.2f) OverrideMats=%d"),
					*SMA->GetActorLabel(), SkAsset ? *SkAsset->GetPathName() : TEXT("None"),
					SMA->GetActorLocation().X, SMA->GetActorLocation().Y, SMA->GetActorLocation().Z,
					SMA->GetActorRotation().Pitch, SMA->GetActorRotation().Yaw, SMA->GetActorRotation().Roll,
					SMA->GetActorScale3D().X, SMA->GetActorScale3D().Y, SMA->GetActorScale3D().Z,
					SMC ? SMC->GetNumMaterials() : 0);
				if (SMC)
				{
					for (int32 i = 0; i < SMC->GetNumMaterials(); ++i)
					{
						UMaterialInterface* M = SMC->GetMaterial(i);
						UE_LOG(LogUExplorerAudit, Display, TEXT("  [SKAMAT %d] %s"), i, M ? *M->GetPathName() : TEXT("None"));
					}
				}
			}
		}
		if (FParse::Param(*Params, TEXT("DumpNiagara")))
		{
			const FString NiagaraReportsDir = FPaths::Combine(FPaths::GetPath(ReportsDir), TEXT("NiagaraReports"));
			IFileManager::Get().MakeDirectory(*NiagaraReportsDir, true);
			for (TObjectIterator<UNiagaraSystem> It; It; ++It)
			{
				UNiagaraSystem* Sys = *It;
				if (!Sys || !Sys->GetPathName().StartsWith(TEXT("/UExplorerVerify/"))) continue;
				UE_LOG(LogUExplorerAudit, Display, TEXT("[NIAGARA] %s (Emitters=%d, Valid=%d, Ready=%d)"),
					*Sys->GetPathName(), Sys->GetNumEmitters(), Sys->IsValid() ? 1 : 0, Sys->IsReadyToRun() ? 1 : 0);
				for (const FNiagaraEmitterHandle& H : Sys->GetEmitterHandles())
				{
					const FVersionedNiagaraEmitterData* ED = H.GetEmitterData();
					if (!ED) continue;
					UE_LOG(LogUExplorerAudit, Display, TEXT("  [EM] %s (Unique=%s, En=%d, Local=%d, Sim=%d, Valid=%d, Ready=%d)"),
						*H.GetName().ToString(), *H.GetUniqueInstanceName(), H.GetIsEnabled() ? 1 : 0,
						ED->bLocalSpace ? 1 : 0, static_cast<int32>(ED->SimTarget),
						ED->IsValid() ? 1 : 0, ED->IsReadyToRun() ? 1 : 0);
					if (UNiagaraScriptSource* Src = Cast<UNiagaraScriptSource>(ED->GraphSource))
					{
						if (Src->NodeGraph)
						{
							for (UEdGraphNode* N : Src->NodeGraph->Nodes)
							{
								if (UNiagaraNodeFunctionCall* Fn = Cast<UNiagaraNodeFunctionCall>(N))
								{
									FString Sw;
									for (UEdGraphPin* P : Fn->Pins)
									{
										if (P && P->Direction == EGPD_Input && P->PinType.PinSubCategoryObject.IsValid() && Cast<UEnum>(P->PinType.PinSubCategoryObject.Get()))
											Sw += FString::Printf(TEXT("%s=%s "), *P->PinName.ToString(), *P->DefaultValue);
									}
									UE_LOG(LogUExplorerAudit, Display, TEXT("    [FN] %s (%s) %s"),
										*Fn->GetFunctionName(), Fn->FunctionScript ? *Fn->FunctionScript->GetName() : TEXT("Inline"), *Sw.TrimEnd());
								}
								else if (UNiagaraNodeInput* In = Cast<UNiagaraNodeInput>(N))
								{
#if UE_VERSION_OLDER_THAN(5, 9, 0)
									static FObjectPropertyBase* const DataInterfaceProp = FindFProperty<FObjectPropertyBase>(UNiagaraNodeInput::StaticClass(), TEXT("DataInterface"));
									UNiagaraDataInterface* InputDI = DataInterfaceProp ? Cast<UNiagaraDataInterface>(DataInterfaceProp->GetObjectPropertyValue_InContainer(In)) : nullptr;
#else
									UNiagaraDataInterface* InputDI = In->GetDataInterface();
#endif
									if (UNiagaraDataInterfaceColorCurve* CC = Cast<UNiagaraDataInterfaceColorCurve>(InputDI))
									{
										UE_LOG(LogUExplorerAudit, Display, TEXT("    [COLOR_DI] %s bUseLUT=%d keys=(R=%d G=%d B=%d A=%d) R0=%.3f A0=%.3f R1=%.3f A1=%.3f"),
											*In->Input.GetName().ToString(), CC->bUseLUT ? 1 : 0,
											CC->RedCurve.GetNumKeys(), CC->GreenCurve.GetNumKeys(), CC->BlueCurve.GetNumKeys(), CC->AlphaCurve.GetNumKeys(),
											CC->RedCurve.GetNumKeys() > 0 ? CC->RedCurve.GetFirstKey().Value : -1.f,
											CC->AlphaCurve.GetNumKeys() > 0 ? CC->AlphaCurve.GetFirstKey().Value : -1.f,
											CC->RedCurve.GetNumKeys() > 0 ? CC->RedCurve.GetLastKey().Value : -1.f,
											CC->AlphaCurve.GetNumKeys() > 0 ? CC->AlphaCurve.GetLastKey().Value : -1.f);
									}
									else if (UNiagaraDataInterfaceCurve* FC = Cast<UNiagaraDataInterfaceCurve>(InputDI))
									{
										UE_LOG(LogUExplorerAudit, Display, TEXT("    [FLOAT_DI] %s bUseLUT=%d keys=%d"),
											*In->Input.GetName().ToString(), FC->bUseLUT ? 1 : 0, FC->Curve.GetNumKeys());
									}
									else if (UNiagaraDataInterfaceVectorCurve* VC = Cast<UNiagaraDataInterfaceVectorCurve>(InputDI))
									{
										UE_LOG(LogUExplorerAudit, Display, TEXT("    [VEC3_DI] %s bUseLUT=%d keys=(%d,%d,%d)"),
											*In->Input.GetName().ToString(), VC->bUseLUT ? 1 : 0,
											VC->XCurve.GetNumKeys(), VC->YCurve.GetNumKeys(), VC->ZCurve.GetNumKeys());
									}
									else if (UNiagaraDataInterfaceVector2DCurve* V2C = Cast<UNiagaraDataInterfaceVector2DCurve>(InputDI))
									{
										UE_LOG(LogUExplorerAudit, Display, TEXT("    [VEC2_DI] %s bUseLUT=%d keys=(%d,%d)"),
											*In->Input.GetName().ToString(), V2C->bUseLUT ? 1 : 0,
											V2C->XCurve.GetNumKeys(), V2C->YCurve.GetNumKeys());
									}
								}
							}
						}
					}
					const ENiagaraScriptUsage Stages[] = { ENiagaraScriptUsage::ParticleSpawnScript, ENiagaraScriptUsage::ParticleUpdateScript };
					const TCHAR* StageNames[] = { TEXT("Spawn"), TEXT("Update") };
					for (int32 si = 0; si < 2; ++si)
					{
						if (UNiagaraScript* Sc = ED->GetScript(Stages[si], FGuid()))
						{
							const FNiagaraVMExecutableData& VM = Sc->GetVMExecutableData();
							UE_LOG(LogUExplorerAudit, Display, TEXT("    [%s] Status=%d OpCount=%u Events=%d Err='%s' HlslLen=%d Dis=%d"),
								StageNames[si], static_cast<int32>(VM.LastCompileStatus), VM.LastOpCount,
								VM.LastCompileEvents.Num(), *VM.ErrorMsg, VM.LastHlslTranslation.Len(), Sc->GetCachedDefaultDataInterfaces().Num());
							for (const FNiagaraScriptDataInterfaceInfo& DInfo : Sc->GetCachedDefaultDataInterfaces())
							{
								if (const UNiagaraDataInterfaceColorCurve* CC = Cast<UNiagaraDataInterfaceColorCurve>(DInfo.DataInterface))
								{
									UE_LOG(LogUExplorerAudit, Display, TEXT("      [COMPILED_CC] %s bUseLUT=%d keys=(%d,%d,%d,%d) R0=%.3f A0=%.3f R1=%.3f A1=%.3f"),
										*DInfo.Name.ToString(), CC->bUseLUT ? 1 : 0,
										CC->RedCurve.GetNumKeys(), CC->GreenCurve.GetNumKeys(), CC->BlueCurve.GetNumKeys(), CC->AlphaCurve.GetNumKeys(),
										CC->RedCurve.GetNumKeys() > 0 ? CC->RedCurve.GetFirstKey().Value : -1.f,
										CC->AlphaCurve.GetNumKeys() > 0 ? CC->AlphaCurve.GetFirstKey().Value : -1.f,
										CC->RedCurve.GetNumKeys() > 0 ? CC->RedCurve.GetLastKey().Value : -1.f,
										CC->AlphaCurve.GetNumKeys() > 0 ? CC->AlphaCurve.GetLastKey().Value : -1.f);
								}
							}
							for (const FNiagaraCompileEvent& Ev : VM.LastCompileEvents)
							{
								UE_LOG(LogUExplorerAudit, Display, TEXT("      [EV sev=%d] %s"), static_cast<int32>(Ev.Severity), *Ev.Message);
							}
							const FString HlslPath = FPaths::Combine(NiagaraReportsDir, FString::Printf(TEXT("%s_%s_%s.hlsl"), *Sys->GetName(), *H.GetName().ToString(), StageNames[si]));
							if (!VM.LastHlslTranslation.IsEmpty())
								FFileHelper::SaveStringToFile(VM.LastHlslTranslation, *HlslPath);
							// Dump RapidIterationParameters
							TArray<FNiagaraVariable> RipVars;
							Sc->RapidIterationParameters.GetParameters(RipVars);
							for (const FNiagaraVariable& RV : RipVars)
							{
								FString ValStr;
								if (RV.GetType() == FNiagaraTypeDefinition::GetFloatDef())
									ValStr = FString::Printf(TEXT("%.4f"), Sc->RapidIterationParameters.GetParameterValue<float>(RV));
								else if (RV.GetType() == FNiagaraTypeDefinition::GetVec3Def())
								{
									const FVector3f V = Sc->RapidIterationParameters.GetParameterValue<FVector3f>(RV);
									ValStr = FString::Printf(TEXT("(%.3f,%.3f,%.3f)"), V.X, V.Y, V.Z);
								}
								else if (RV.GetType() == FNiagaraTypeDefinition::GetVec2Def())
								{
									const FVector2f V = Sc->RapidIterationParameters.GetParameterValue<FVector2f>(RV);
									ValStr = FString::Printf(TEXT("(%.3f,%.3f)"), V.X, V.Y);
								}
								else if (RV.GetType() == FNiagaraTypeDefinition::GetColorDef())
								{
									const FLinearColor C = Sc->RapidIterationParameters.GetParameterValue<FLinearColor>(RV);
									ValStr = FString::Printf(TEXT("(%.3f,%.3f,%.3f,%.3f)"), C.R, C.G, C.B, C.A);
								}
								else if (RV.GetType() == FNiagaraTypeDefinition::GetQuatDef())
								{
									const FQuat4f Q = Sc->RapidIterationParameters.GetParameterValue<FQuat4f>(RV);
									ValStr = FString::Printf(TEXT("(%.3f,%.3f,%.3f,%.3f)"), Q.X, Q.Y, Q.Z, Q.W);
								}
								if (!ValStr.IsEmpty())
									UE_LOG(LogUExplorerAudit, Display, TEXT("      [RIP] %s = %s"), *RV.GetName().ToString(), *ValStr);
							}
						}
					}
				}
			}
		}
		UE_LOG(LogUExplorerAudit, Display, TEXT("=== Manifest Audit Finished: Succeeded=%d, Failed=%d (Reports in %s) ==="), OkCount, FailCount, *ReportsDir);
		return FailCount > 0 ? 1 : 0;
	}

	// 2. Load UExplorer.Host and mount paks synchronously
	FString HostErr;
	if (!FUExplorerDotNetHost::Get().EnsureLoaded(HostErr))
	{
		UE_LOG(LogUExplorerAudit, Error, TEXT("Failed to load UExplorer.Host: %s"), *HostErr);
		return 1;
	}

	const TSharedRef<FJsonObject> MountReq = UUExplorerSettings::Get().MakeMountRequest();
	FString CliGameDir, CliEngineVer, CliAesKey, CliMappings;
	if (FParse::Value(*Params, TEXT("GameDir="), CliGameDir) && !CliGameDir.IsEmpty())
		MountReq->SetStringField(TEXT("gameDirectory"), CliGameDir);
	if (FParse::Value(*Params, TEXT("EngineVersion="), CliEngineVer) && !CliEngineVer.IsEmpty())
		MountReq->SetStringField(TEXT("engineVersion"), CliEngineVer);
	if (FParse::Value(*Params, TEXT("MainAesKey="), CliAesKey) && !CliAesKey.IsEmpty())
		MountReq->SetStringField(TEXT("mainAesKey"), CliAesKey);
	if (FParse::Value(*Params, TEXT("Mappings="), CliMappings) && !CliMappings.IsEmpty())
		MountReq->SetStringField(TEXT("mappings"), CliMappings);
	const TSharedPtr<FJsonObject> MountRes = FUExplorerDotNetHost::Get().Call(MountReq);
	if (!MountRes.IsValid() || !MountRes->GetBoolField(TEXT("ok")))
	{
		UE_LOG(LogUExplorerAudit, Error, TEXT("Mount failed: %s"), MountRes.IsValid() ? *MountRes->GetStringField(TEXT("error")) : TEXT("null"));
		return 1;
	}

	TMap<FString, FString> PluginRoots;
	if (const TSharedPtr<FJsonObject> RootsRes = FUExplorerDotNetHost::Get().Call(TEXT("pluginroots")); RootsRes.IsValid())
	{
		const TSharedPtr<FJsonObject>* RootsObj = nullptr;
		if (RootsRes->TryGetObjectField(TEXT("roots"), RootsObj) && RootsObj)
		{
			for (const auto& Pair : (*RootsObj)->Values)
				PluginRoots.Add(FString(Pair.Key), Pair.Value->AsString());
		}
	}

	const FString OutputOverride = UUExplorerSettings::Get().OutputPluginName;
	const FString GameRoot = MountRes->GetStringField(TEXT("gameRoot"));
	const FString PluginName = OutputOverride.IsEmpty()
		? (GameRoot.IsEmpty() ? FString(TEXT("UExplorerGame")) : GameRoot)
		: OutputOverride;
	FUExplorerAssetImporter::SetOutputPlugin(PluginName, PluginRoots);

	UE_LOG(LogUExplorerAudit, Display, TEXT("Mounted %s (%d files), output plugin = /%s/"),
		*MountRes->GetStringField(TEXT("game")),
		static_cast<int32>(MountRes->GetNumberField(TEXT("files"))),
		*PluginName);

	// 3. Parse target materials list (or -Sample=N for diverse sampling)
	TArray<FString> Targets;
	int32 SampleCount = 0;
	if (FParse::Value(*Params, TEXT("Sample="), SampleCount) && SampleCount > 0)
	{
		TSharedRef<FJsonObject> SearchReq = MakeShared<FJsonObject>();
		SearchReq->SetStringField(TEXT("cmd"), TEXT("search"));
		SearchReq->SetStringField(TEXT("query"), TEXT("M_"));
		SearchReq->SetNumberField(TEXT("limit"), 10000);
		const TSharedPtr<FJsonObject> SearchRes = FUExplorerDotNetHost::Get().Call(SearchReq);
		const TArray<TSharedPtr<FJsonValue>>* Assets = nullptr;
		if (SearchRes.IsValid() && SearchRes->TryGetArrayField(TEXT("assets"), Assets) && Assets)
		{
			TArray<FString> AllMats;
			for (const TSharedPtr<FJsonValue>& V : *Assets)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				if (!O.IsValid()) continue;
				const FString Kind = O->GetStringField(TEXT("kind"));
				if (Kind.Equals(TEXT("Material"), ESearchCase::IgnoreCase))
				{
					AllMats.Add(O->GetStringField(TEXT("name")));
				}
			}
			const int32 Step = FMath::Max(1, AllMats.Num() / SampleCount);
			for (int32 i = 0; i < AllMats.Num() && Targets.Num() < SampleCount; i += Step)
			{
				Targets.Add(AllMats[i]);
			}
			UE_LOG(LogUExplorerAudit, Display, TEXT("Sampled %d diverse Materials (from %d total search hits, %d Material hits)"), Targets.Num(), Assets->Num(), AllMats.Num());
		}
	}
	else
	{
		FString MatListStr;
		if (!FParse::Value(*Params, TEXT("Materials="), MatListStr) || MatListStr.IsEmpty())
		{
			MatListStr = TEXT("M_UI_MoleCirclePulse,M_UI_MoleFactionLogo,M_UI_VotingStatusBG,M_UI_LevelUpEffects,M_UI_RestXPMarker,M_NewMole_AquariumGlass,M_OceanTop,M_WaterFall_Basev2,M_SCMachine_ActiveBeacon,M_VotingTargetOutline,M_MoleDecalMaster_Stain,M_TargetingRing_Decal,M_Fritter_Jabber,M_Mole_ElimDevice_Ring,M_BaseSimple_4Layers,M_Nex_Core_Shattered,M_Skyfire_energygrid_master");
		}
		const TCHAR* Delims[] = { TEXT(","), TEXT(";"), TEXT("+") };
		MatListStr.ParseIntoArray(Targets, Delims, 3, true);
	}

	int32 Succeeded = 0, Missing = 0, Failed = 0;
	for (FString Target : Targets)
	{
		Target = Target.TrimStartAndEnd();
		if (Target.IsEmpty()) continue;

		TSharedRef<FJsonObject> SearchReq = MakeShared<FJsonObject>();
		SearchReq->SetStringField(TEXT("cmd"), TEXT("search"));
		SearchReq->SetStringField(TEXT("query"), Target);
		SearchReq->SetNumberField(TEXT("limit"), 50);
		const TSharedPtr<FJsonObject> SearchRes = FUExplorerDotNetHost::Get().Call(SearchReq);

		FString MatchedPath;
		const TArray<TSharedPtr<FJsonValue>>* Assets = nullptr;
		if (SearchRes.IsValid() && SearchRes->TryGetArrayField(TEXT("assets"), Assets) && Assets)
		{
			for (const TSharedPtr<FJsonValue>& V : *Assets)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				if (!O.IsValid()) continue;
				const FString Name = O->GetStringField(TEXT("name"));
				if (Name.Equals(Target, ESearchCase::IgnoreCase))
				{
					MatchedPath = O->GetStringField(TEXT("path"));
					break;
				}
			}
			// Fallback: first material whose name contains Target
			if (MatchedPath.IsEmpty())
			{
				for (const TSharedPtr<FJsonValue>& V : *Assets)
				{
					const TSharedPtr<FJsonObject> O = V->AsObject();
					if (!O.IsValid()) continue;
					const FString Kind = O->GetStringField(TEXT("kind"));
					if (Kind == TEXT("Material") || Kind == TEXT("MaterialInstance"))
					{
						MatchedPath = O->GetStringField(TEXT("path"));
						Target = O->GetStringField(TEXT("name"));
						break;
					}
				}
			}
			for (TObjectIterator<UFont> It; It; ++It)
			{
				UFont* F = *It;
				if (!F || !F->GetPathName().StartsWith(TEXT("/UExplorerVerify/"))) continue;
#if UE_VERSION_OLDER_THAN(5, 7, 0)
				const FCompositeFont& CF = F->CompositeFont;
#else
				const FCompositeFont& CF = F->GetInternalCompositeFont();
#endif
				UE_LOG(LogUExplorerAudit, Display, TEXT("  [FONT] %s: Default=%d Fallback=%d Sub=%d LegacySize=%d"),
					*F->GetPathName(), CF.DefaultTypeface.Fonts.Num(), CF.FallbackTypeface.Typeface.Fonts.Num(), CF.SubTypefaces.Num(), F->LegacyFontSize);
			}
			for (TObjectIterator<UFontFace> It; It; ++It)
			{
				UFontFace* FF = *It;
				if (!FF || !FF->GetPathName().StartsWith(TEXT("/UExplorerVerify/"))) continue;
				UE_LOG(LogUExplorerAudit, Display, TEXT("  [FONTFACE] %s: Bytes=%d Policy=%d"),
					*FF->GetPathName(), FF->GetFontFaceData()->GetData().Num(), static_cast<int32>(FF->LoadingPolicy));
			}
		}

		if (MatchedPath.IsEmpty())
		{
			UE_LOG(LogUExplorerAudit, Warning, TEXT("[MISS] '%s' not found in mounted paks"), *Target);
			++Missing;
			continue;
		}

		TSharedRef<FJsonObject> ExpReq = MakeShared<FJsonObject>();
		ExpReq->SetStringField(TEXT("cmd"), TEXT("export"));
		ExpReq->SetStringField(TEXT("path"), MatchedPath);
		ExpReq->SetStringField(TEXT("name"), Target);
		const TSharedPtr<FJsonObject> ExpRes = FUExplorerDotNetHost::Get().Call(ExpReq);

		if (!ExpRes.IsValid() || !ExpRes->GetBoolField(TEXT("ok")))
		{
			UE_LOG(LogUExplorerAudit, Warning, TEXT("[FAIL-EXP] '%s' (%s): %s"), *Target, *MatchedPath,
				ExpRes.IsValid() ? *ExpRes->GetStringField(TEXT("message")) : TEXT("null"));
			++Failed;
			continue;
		}

		const FString Manifest = ExpRes->GetStringField(TEXT("manifest"));
		const bool bOk = FUExplorerAssetImporter::ImportManifestFile(Manifest);
		if (bOk)
		{
			UE_LOG(LogUExplorerAudit, Display, TEXT("[OK] '%s' (%s)"), *Target, *MatchedPath);
			++Succeeded;
		}
		else
		{
			UE_LOG(LogUExplorerAudit, Warning, TEXT("[FAIL-IMP] '%s' (%s)"), *Target, *MatchedPath);
			++Failed;
		}
	}

	UE_LOG(LogUExplorerAudit, Display, TEXT("=== Audit Finished: Succeeded=%d, Missing=%d, Failed=%d (Reports in %s) ==="),
		Succeeded, Missing, Failed, *ReportsDir);
	return 0;
}

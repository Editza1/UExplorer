#include "UExplorerModule.h"
#include "UExplorerAssetImporter.h"
#include "UExplorerShaderTranslator.h"
#include "UExplorerPakSession.h"
#include "UExplorerSettings.h"
#include "UExplorerBulkImporter.h"
#include "UExplorerContentDataSource.h"
#include "ContentBrowserDataSubsystem.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "ISettingsModule.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"
#include "HttpServerModule.h"
#include "IHttpRouter.h"
#include "HttpServerRequest.h"
#include "HttpServerResponse.h"
#include "ToolMenus.h"
#include "Misc/EngineVersionComparison.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Misc/ScopeLock.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Dom/JsonObject.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialExpression.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionTextureSampleParameter.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant2Vector.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionConstant4Vector.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "MaterialShared.h"
#include "NiagaraSystem.h"
#include "NiagaraEmitter.h"
#include "NiagaraScript.h"
#include "NiagaraScriptSource.h"
#include "NiagaraGraph.h"
#include "NiagaraNodeFunctionCall.h"
#include "NiagaraNodeOutput.h"
#include "ViewModels/Stack/NiagaraStackGraphUtilities.h"
#include "ObjectTools.h"
#include "ImageUtils.h"
#include "Misc/ObjectThumbnail.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraMeshRendererProperties.h"
#include "NiagaraLightRendererProperties.h"
#include "NiagaraActor.h"
#include "NiagaraComponent.h"
#include "Engine/SceneCapture2D.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Editor.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogUExplorerBridge, Log, All);

static FString GetBridgeQueueDirectory()
{
	FString LocalAppData = FPlatformMisc::GetEnvironmentVariable(TEXT("LOCALAPPDATA"));
	if (LocalAppData.IsEmpty())
	{
		LocalAppData = FPaths::ProjectSavedDir();
	}
	return FPaths::Combine(LocalAppData, TEXT("UExplorer"), TEXT("UnrealBridge"), TEXT("Queue"));
}

void FUExplorerModule::StartupModule()
{
	UE_LOG(LogUExplorerBridge, Log, TEXT("UExplorerBridge module starting (port %u)..."), BridgePort);
	StartHttpListener();

	// Create and register the pak ghost data source for the native Content Browser.
	PakDataSource = NewObject<UUExplorerContentDataSource>(GetTransientPackage(), TEXT("UExplorerPakDataSource"));
	PakDataSource->AddToRoot(); // keep alive
	PakDataSource->Initialize(/*bAutoRegister=*/true);

	// UExplorer runs in-process now: no queued manifests are imported automatically.
	if (UUExplorerSettings::Get().bMountOnStartup)
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
		{
			FUExplorerPakSession::MountAsync(nullptr);
			return false;
		}), 1.0f);
	}

	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FUExplorerModule::RegisterMenus));

}

void FUExplorerModule::ShutdownModule()
{
	if (TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
		TickerHandle.Reset();
	}
	StopHttpListener();
	UToolMenus::UnRegisterStartupCallback(this);
	UToolMenus::UnregisterOwner(this);

	// Shut down and release the pak ghost data source safely (guard against engine exit purge
	// where UObject subsystem / ContentBrowserDataSubsystem may already be torn down).
	if (PakDataSource)
	{
		if (UObjectInitialized() && !GExitPurge && !IsEngineExitRequested() && IsValid(PakDataSource))
		{
			PakDataSource->Shutdown();
			PakDataSource->RemoveFromRoot();
		}
		PakDataSource = nullptr;
	}
}

void FUExplorerModule::RegisterMenus()
{
	FToolMenuOwnerScoped OwnerScoped(this);
	if (UToolMenu* ToolbarMenu = UToolMenus::Get()->ExtendMenu("LevelEditor.LevelEditorToolBar.PlayToolBar"))
	{
		FToolMenuSection& Section = ToolbarMenu->FindOrAddSection("UExplorerBridge");
		Section.AddEntry(FToolMenuEntry::InitComboButton(
			"UExplorerMenu",
			FUIAction(),
			FOnGetContent::CreateLambda([]() -> TSharedRef<SWidget>
			{
				FMenuBuilder Menu(true, nullptr);
				FUExplorerBulkImporter& Bulk = FUExplorerBulkImporter::Get();
				Menu.AddMenuEntry(FText::FromString(TEXT("Mount Paks")), FText::FromString(TEXT("Mount with Project Settings > Plugins > UExplorer")), FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([] { FUExplorerPakSession::MountAsync(nullptr); }),
						FCanExecuteAction::CreateLambda([] { return !FUExplorerPakSession::IsMounting(); })));
				Menu.AddMenuEntry(FText::FromString(TEXT("Import Everything From Paks")), FText::FromString(TEXT("Convert every supported asset into the game plugin (pak layout). Resumable.")), FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([] { FUExplorerBulkImporter::Get().Start(); }),
						FCanExecuteAction::CreateLambda([] { return !FUExplorerBulkImporter::Get().IsRunning(); })));
				Menu.AddMenuEntry(FText::FromString(Bulk.IsPaused() ? TEXT("Resume Import") : TEXT("Pause Import")), FText::GetEmpty(), FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([] { FUExplorerBulkImporter::Get().TogglePause(); }),
						FCanExecuteAction::CreateLambda([] { return FUExplorerBulkImporter::Get().IsRunning(); })));
				Menu.AddMenuEntry(FText::FromString(TEXT("Cancel Import")), FText::GetEmpty(), FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([] { FUExplorerBulkImporter::Get().Cancel(); }),
						FCanExecuteAction::CreateLambda([] { return FUExplorerBulkImporter::Get().IsRunning(); })));
				Menu.AddMenuEntry(FText::FromString(TEXT("Reset Import Journal")), FText::FromString(TEXT("Forget which assets were already imported / failed, so the next run retries everything")), FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([] { FUExplorerBulkImporter::Get().ResetJournal(); }),
						FCanExecuteAction::CreateLambda([] { return !FUExplorerBulkImporter::Get().IsRunning(); })));
				return Menu.MakeWidget();
			}),
			FText::FromString(TEXT("UExplorer")),
			FText::FromString(TEXT("UExplorer: mount the game's paks and import everything into the game plugin")),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Import")));

		Section.AddEntry(FToolMenuEntry::InitToolBarButton(
			"UExplorerSettings",
			FUIAction(FExecuteAction::CreateLambda([]
			{
				if (ISettingsModule* Settings = FModuleManager::GetModulePtr<ISettingsModule>("Settings"))
					Settings->ShowViewer("Project", "Plugins", "UExplorerSettings");
			})),
			FText::FromString(TEXT("Settings")),
			FText::FromString(TEXT("UExplorer settings (game folder, version, AES keys / mappings, output plugin)")),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Settings")));

		Section.AddEntry(FToolMenuEntry::InitToolBarButton(
			"UExplorerTestElimDevice",
			FUIAction(FExecuteAction::CreateStatic(&FUExplorerShaderTranslator::RunElimDeviceTest)),
			FText::FromString(TEXT("Test ElimDevice")),
			FText::FromString(TEXT("Run built-in C++ Shader-to-Node Translator test on M_Mole_ElimDevice_Ring and NS_Mole_ElimDevice_Idle")),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Play")));
	}
}

void FUExplorerModule::StartHttpListener()
{
	FHttpServerModule& HttpServerModule = FHttpServerModule::Get();
	TSharedPtr<IHttpRouter> Router = HttpServerModule.GetHttpRouter(BridgePort);
	if (!Router.IsValid())
	{
		UE_LOG(LogUExplorerBridge, Warning, TEXT("Failed to bind UExplorerBridge HTTP router on port %u"), BridgePort);
		return;
	}

	ImportRouteHandle = Router->BindRoute(
		FHttpPath(TEXT("/import")),
		EHttpServerRequestVerbs::VERB_POST,
		FHttpRequestHandler::CreateLambda([this](const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
		{
			FString Body;
			FFileHelper::BufferToString(Body, Request.Body.GetData(), Request.Body.Num());

			// Defer import to FTSTicker (main loop outside TaskGraph) so UE5 Interchange
			// does not re-enter the GameThread TaskGraph queue and trip RecursionGuard.
			{
				FScopeLock Lock(&PendingManifestsMutex);
				PendingHttpManifests.Add(MoveTemp(Body));
			}

			TUniquePtr<FHttpServerResponse> Response = FHttpServerResponse::Create(TEXT("{\"status\":\"queued\"}"), TEXT("application/json"));
			OnComplete(MoveTemp(Response));
			return true;
		}));

	auto JsonResp = [](const TSharedRef<FJsonObject>& Obj)
	{
		FString Out;
		TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
		FJsonSerializer::Serialize(Obj, Writer);
		return FHttpServerResponse::Create(Out, TEXT("application/json"));
	};

	InspectRouteHandles.Add(Router->BindRoute(
		FHttpPath(TEXT("/hlsl")),
		EHttpServerRequestVerbs::VERB_GET,
		FHttpRequestHandler::CreateLambda([JsonResp](const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
		{
			TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
			const FString* AssetPtr = Request.QueryParams.Find(TEXT("asset"));
			const FString AssetPath = AssetPtr ? *AssetPtr : FString();
			Root->SetStringField(TEXT("asset"), AssetPath);
			UMaterialInterface* MatIf = !AssetPath.IsEmpty() ? LoadObject<UMaterialInterface>(nullptr, *AssetPath) : nullptr;
			if (!MatIf)
			{
				Root->SetBoolField(TEXT("ok"), false);
				Root->SetStringField(TEXT("error"), TEXT("Material not found"));
				OnComplete(JsonResp(Root));
				return true;
			}
			FString FullSource;
			bool bGotSource = false;
#if UE_VERSION_OLDER_THAN(5, 7, 0)
			if (FMaterialResource* Res = MatIf->GetMaterialResource(GMaxRHIFeatureLevel))
#else
			if (FMaterialResource* Res = MatIf->GetMaterialResource(GMaxRHIShaderPlatform))
#endif
			{
				bGotSource = Res->GetMaterialExpressionSource(FullSource);
			}
			Root->SetBoolField(TEXT("ok"), bGotSource);
			Root->SetStringField(TEXT("class"), MatIf->GetClass()->GetName());
			Root->SetStringField(TEXT("hlsl"), FullSource);
			OnComplete(JsonResp(Root));
			return true;
		})));

	InspectRouteHandles.Add(Router->BindRoute(
		FHttpPath(TEXT("/material-nodes")),
		EHttpServerRequestVerbs::VERB_GET,
		FHttpRequestHandler::CreateLambda([JsonResp](const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
		{
			TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
			const FString* AssetPtr = Request.QueryParams.Find(TEXT("asset"));
			const FString AssetPath = AssetPtr ? *AssetPtr : FString();
			Root->SetStringField(TEXT("asset"), AssetPath);
			UMaterialInterface* MatIf = !AssetPath.IsEmpty() ? LoadObject<UMaterialInterface>(nullptr, *AssetPath) : nullptr;
			if (!MatIf)
			{
				Root->SetBoolField(TEXT("ok"), false);
				Root->SetStringField(TEXT("error"), TEXT("Material not found"));
				OnComplete(JsonResp(Root));
				return true;
			}
			Root->SetBoolField(TEXT("ok"), true);
			Root->SetStringField(TEXT("class"), MatIf->GetClass()->GetName());
			if (UMaterialInstance* MI = Cast<UMaterialInstance>(MatIf))
			{
				Root->SetStringField(TEXT("parent"), MI->Parent ? MI->Parent->GetPathName() : TEXT(""));
				TArray<TSharedPtr<FJsonValue>> Scalars, Vectors, Textures;
				for (const FScalarParameterValue& P : MI->ScalarParameterValues)
				{
					TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
					O->SetStringField(TEXT("name"), P.ParameterInfo.Name.ToString());
					O->SetNumberField(TEXT("value"), P.ParameterValue);
					Scalars.Add(MakeShared<FJsonValueObject>(O));
				}
				for (const FVectorParameterValue& P : MI->VectorParameterValues)
				{
					TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
					O->SetStringField(TEXT("name"), P.ParameterInfo.Name.ToString());
					O->SetStringField(TEXT("value"), P.ParameterValue.ToString());
					Vectors.Add(MakeShared<FJsonValueObject>(O));
				}
				for (const FTextureParameterValue& P : MI->TextureParameterValues)
				{
					TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
					O->SetStringField(TEXT("name"), P.ParameterInfo.Name.ToString());
					O->SetStringField(TEXT("value"), P.ParameterValue ? P.ParameterValue->GetPathName() : TEXT("null"));
					Textures.Add(MakeShared<FJsonValueObject>(O));
				}
				Root->SetArrayField(TEXT("miScalars"), Scalars);
				Root->SetArrayField(TEXT("miVectors"), Vectors);
				Root->SetArrayField(TEXT("miTextures"), Textures);
			}
			if (UMaterial* BaseMat = MatIf->GetMaterial())
			{
				Root->SetStringField(TEXT("baseMaterial"), BaseMat->GetPathName());
				Root->SetNumberField(TEXT("blendMode"), static_cast<int32>(BaseMat->BlendMode.GetValue()));
				Root->SetBoolField(TEXT("twoSided"), BaseMat->TwoSided != 0);
				if (UMaterialEditorOnlyData* Ed = BaseMat->GetEditorOnlyData())
				{
					TMap<UMaterialExpression*, int32> ExprIdx;
					TArray<TSharedPtr<FJsonValue>> NodesArr;
					int32 Idx = 0;
					for (UMaterialExpression* Expr : Ed->ExpressionCollection.Expressions)
					{
						if (Expr) ExprIdx.Add(Expr, Idx++);
					}
					for (UMaterialExpression* Expr : Ed->ExpressionCollection.Expressions)
					{
						if (!Expr) continue;
						TSharedRef<FJsonObject> EObj = MakeShared<FJsonObject>();
						EObj->SetNumberField(TEXT("idx"), ExprIdx[Expr]);
						EObj->SetStringField(TEXT("class"), Expr->GetClass()->GetName());
						if (const UMaterialExpressionConstant* C = Cast<UMaterialExpressionConstant>(Expr))
							EObj->SetNumberField(TEXT("val"), C->R);
						else if (const UMaterialExpressionScalarParameter* SP = Cast<UMaterialExpressionScalarParameter>(Expr))
						{
							EObj->SetStringField(TEXT("param"), SP->ParameterName.ToString());
							EObj->SetNumberField(TEXT("val"), SP->DefaultValue);
						}
						else if (const UMaterialExpressionVectorParameter* VP = Cast<UMaterialExpressionVectorParameter>(Expr))
						{
							EObj->SetStringField(TEXT("param"), VP->ParameterName.ToString());
							EObj->SetStringField(TEXT("val"), VP->DefaultValue.ToString());
						}
						else if (const UMaterialExpressionTextureSampleParameter* TP = Cast<UMaterialExpressionTextureSampleParameter>(Expr))
						{
							EObj->SetStringField(TEXT("param"), TP->ParameterName.ToString());
							EObj->SetStringField(TEXT("tex"), TP->Texture ? TP->Texture->GetPathName() : TEXT("null"));
						}
						else if (const UMaterialExpressionMaterialFunctionCall* MF = Cast<UMaterialExpressionMaterialFunctionCall>(Expr))
						{
							EObj->SetStringField(TEXT("func"), MF->MaterialFunction ? MF->MaterialFunction->GetPathName() : TEXT("null"));
						}
						TArray<TSharedPtr<FJsonValue>> Ins;
						for (FExpressionInputIterator It(Expr); It; ++It)
						{
							if (It.Input && It.Input->Expression)
							{
								TSharedRef<FJsonObject> InObj = MakeShared<FJsonObject>();
								InObj->SetStringField(TEXT("pin"), Expr->GetInputName(It.Index).ToString());
								const int32* SrcIdx = ExprIdx.Find(It.Input->Expression);
								InObj->SetNumberField(TEXT("src"), SrcIdx ? *SrcIdx : -1);
								InObj->SetNumberField(TEXT("outIdx"), It.Input->OutputIndex);
								Ins.Add(MakeShared<FJsonValueObject>(InObj));
							}
						}
						EObj->SetArrayField(TEXT("inputs"), Ins);
						NodesArr.Add(MakeShared<FJsonValueObject>(EObj));
					}
					Root->SetArrayField(TEXT("nodes"), NodesArr);

					TSharedRef<FJsonObject> Outputs = MakeShared<FJsonObject>();
					auto AddOut = [&](const TCHAR* Name, const FExpressionInput& In)
					{
						if (In.Expression)
						{
							const int32* SrcIdx = ExprIdx.Find(In.Expression);
							Outputs->SetNumberField(Name, SrcIdx ? *SrcIdx : -1);
						}
					};
					AddOut(TEXT("BaseColor"), Ed->BaseColor);
					AddOut(TEXT("Metallic"), Ed->Metallic);
					AddOut(TEXT("Specular"), Ed->Specular);
					AddOut(TEXT("Roughness"), Ed->Roughness);
					AddOut(TEXT("EmissiveColor"), Ed->EmissiveColor);
					AddOut(TEXT("Opacity"), Ed->Opacity);
					AddOut(TEXT("OpacityMask"), Ed->OpacityMask);
					AddOut(TEXT("Normal"), Ed->Normal);
					AddOut(TEXT("WorldPositionOffset"), Ed->WorldPositionOffset);
					Root->SetObjectField(TEXT("outputs"), Outputs);
				}
			}
			OnComplete(JsonResp(Root));
			return true;
		})));

	InspectRouteHandles.Add(Router->BindRoute(
		FHttpPath(TEXT("/niagara")),
		EHttpServerRequestVerbs::VERB_GET,
		FHttpRequestHandler::CreateLambda([JsonResp](const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
		{
			TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
			const FString* AssetPtr = Request.QueryParams.Find(TEXT("asset"));
			const FString AssetPath = AssetPtr ? *AssetPtr : FString();
			Root->SetStringField(TEXT("asset"), AssetPath);
			UNiagaraSystem* Sys = !AssetPath.IsEmpty() ? LoadObject<UNiagaraSystem>(nullptr, *AssetPath) : nullptr;
			if (!Sys)
			{
				Root->SetBoolField(TEXT("ok"), false);
				Root->SetStringField(TEXT("error"), TEXT("NiagaraSystem not found"));
				OnComplete(JsonResp(Root));
				return true;
			}
			Root->SetBoolField(TEXT("ok"), true);
			TArray<TSharedPtr<FJsonValue>> EmArr;
			for (int32 i = 0; i < Sys->GetNumEmitters(); ++i)
			{
				const FNiagaraEmitterHandle& Handle = Sys->GetEmitterHandle(i);
				TSharedRef<FJsonObject> EObj = MakeShared<FJsonObject>();
				EObj->SetStringField(TEXT("name"), Handle.GetName().ToString());
				EObj->SetBoolField(TEXT("enabled"), Handle.GetIsEnabled());
				if (const FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData())
				{
					EObj->SetBoolField(TEXT("localSpace"), Data->bLocalSpace);
					TArray<TSharedPtr<FJsonValue>> RendArr;
					for (const UNiagaraRendererProperties* R : Data->GetRenderers())
					{
						if (!R) continue;
						TSharedRef<FJsonObject> RObj = MakeShared<FJsonObject>();
						RObj->SetStringField(TEXT("class"), R->GetClass()->GetName());
						RObj->SetBoolField(TEXT("enabled"), R->GetIsEnabled());
						if (const UNiagaraSpriteRendererProperties* SR = Cast<UNiagaraSpriteRendererProperties>(R))
						{
							RObj->SetStringField(TEXT("material"), SR->Material ? SR->Material->GetPathName() : TEXT("null"));
							RObj->SetStringField(TEXT("colorBinding"), SR->ColorBinding.GetParamMapBindableVariable().GetName().ToString());
							RObj->SetStringField(TEXT("dynamicMaterialBinding"), SR->DynamicMaterialBinding.GetParamMapBindableVariable().GetName().ToString());
						}
						else if (const UNiagaraMeshRendererProperties* MR = Cast<UNiagaraMeshRendererProperties>(R))
						{
							RObj->SetNumberField(TEXT("facingMode"), static_cast<int32>(MR->FacingMode));
							RObj->SetStringField(TEXT("mesh"), MR->Meshes.Num() > 0 && MR->Meshes[0].Mesh ? MR->Meshes[0].Mesh->GetPathName() : TEXT("null"));
							RObj->SetStringField(TEXT("material"), MR->OverrideMaterials.Num() > 0 && MR->OverrideMaterials[0].ExplicitMat ? MR->OverrideMaterials[0].ExplicitMat->GetPathName() : TEXT("null"));
							RObj->SetStringField(TEXT("colorBinding"), MR->ColorBinding.GetParamMapBindableVariable().GetName().ToString());
							RObj->SetStringField(TEXT("dynamicMaterialBinding"), MR->DynamicMaterialBinding.GetParamMapBindableVariable().GetName().ToString());
						}
						RendArr.Add(MakeShared<FJsonValueObject>(RObj));
					}
					EObj->SetArrayField(TEXT("renderers"), RendArr);

					TArray<TSharedPtr<FJsonValue>> ModArr;
					if (const UNiagaraScriptSource* Src = Cast<UNiagaraScriptSource>(Data->GraphSource))
					{
						if (Src->NodeGraph)
						{
							for (const UEdGraphNode* Node : Src->NodeGraph->Nodes)
							{
								const UNiagaraNodeFunctionCall* Fn = Cast<UNiagaraNodeFunctionCall>(Node);
								if (!Fn) continue;
								TSharedRef<FJsonObject> MObj = MakeShared<FJsonObject>();
								MObj->SetStringField(TEXT("module"), Fn->GetFunctionName());
								TArray<TSharedPtr<FJsonValue>> PinsArr;
								for (const UEdGraphPin* Pin : Fn->Pins)
								{
									if (!Pin || Pin->Direction != EGPD_Input || Pin->DefaultValue.IsEmpty()) continue;
									TSharedRef<FJsonObject> PObj = MakeShared<FJsonObject>();
									PObj->SetStringField(TEXT("pin"), Pin->PinName.ToString());
									PObj->SetStringField(TEXT("val"), Pin->DefaultValue);
									PinsArr.Add(MakeShared<FJsonValueObject>(PObj));
								}
								MObj->SetArrayField(TEXT("pins"), PinsArr);
								TArray<FNiagaraVariable> ExpectedVars;
								FNiagaraStackGraphUtilities::GetStackFunctionInputs(*Fn, ExpectedVars, FCompileConstantResolver(Handle.GetInstance(), ENiagaraScriptUsage::ParticleUpdateScript), FNiagaraStackGraphUtilities::ENiagaraGetStackFunctionInputPinsOptions::ModuleInputsOnly);
								TArray<TSharedPtr<FJsonValue>> ExpArr;
								for (const FNiagaraVariable& V : ExpectedVars)
								{
									ExpArr.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("%s (%s)"), *V.GetName().ToString(), *V.GetType().GetName())));
								}
								MObj->SetArrayField(TEXT("expectedInputs"), ExpArr);
								TArray<TSharedPtr<FJsonValue>> OvArr;
								for (const UEdGraphPin* FnPin : Fn->Pins)
								{
									if (!FnPin || FnPin->Direction != EGPD_Input || FnPin->LinkedTo.Num() == 0) continue;
									UEdGraphNode* LinkedNode = FnPin->LinkedTo[0] ? FnPin->LinkedTo[0]->GetOwningNode() : nullptr;
									if (LinkedNode && LinkedNode->GetClass()->GetName().Contains(TEXT("ParameterMapSet")))
									{
										for (const UEdGraphPin* OvPin : LinkedNode->Pins)
										{
											if (!OvPin || OvPin->Direction != EGPD_Input || OvPin->PinName == TEXT("Add") || OvPin->PinName == TEXT("ParameterMap")) continue;
											TSharedRef<FJsonObject> OObj = MakeShared<FJsonObject>();
											OObj->SetStringField(TEXT("pin"), OvPin->PinName.ToString());
											OObj->SetStringField(TEXT("val"), OvPin->DefaultValue);
											OObj->SetBoolField(TEXT("linked"), OvPin->LinkedTo.Num() > 0);
											OvArr.Add(MakeShared<FJsonValueObject>(OObj));
										}
									}
								}
								MObj->SetArrayField(TEXT("overrides"), OvArr);
								ModArr.Add(MakeShared<FJsonValueObject>(MObj));
							}
						}
					}
					EObj->SetArrayField(TEXT("modules"), ModArr);
				}
				EmArr.Add(MakeShared<FJsonValueObject>(EObj));
			}
			Root->SetArrayField(TEXT("emitters"), EmArr);
			OnComplete(JsonResp(Root));
			return true;
		})));

	InspectRouteHandles.Add(Router->BindRoute(
		FHttpPath(TEXT("/screenshot")),
		EHttpServerRequestVerbs::VERB_GET,
		FHttpRequestHandler::CreateLambda([JsonResp](const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
		{
			TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
			const FString* AssetPtr = Request.QueryParams.Find(TEXT("asset"));
			const FString* OutPtr = Request.QueryParams.Find(TEXT("out"));
			const FString AssetPath = AssetPtr ? *AssetPtr : FString();
			FString OutPath = OutPtr ? *OutPtr : FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("UExplorerPreview.png"));
			Root->SetStringField(TEXT("asset"), AssetPath);
			Root->SetStringField(TEXT("out"), OutPath);

			UObject* Asset = !AssetPath.IsEmpty() ? StaticLoadObject(UObject::StaticClass(), nullptr, *AssetPath) : nullptr;
			if (!Asset)
			{
				Root->SetBoolField(TEXT("ok"), false);
				Root->SetStringField(TEXT("error"), TEXT("Asset not found"));
				OnComplete(JsonResp(Root));
				return true;
			}

			// For UNiagaraSystem, render live simulated particles via a temporary ANiagaraActor + USceneCaptureComponent2D
			if (UNiagaraSystem* NiagaraSys = Cast<UNiagaraSystem>(Asset))
			{
				UWorld* EdWorld = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
				if (EdWorld)
				{
					FActorSpawnParameters SP;
					SP.ObjectFlags |= RF_Transient;
					SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					const FVector PreviewOrigin(0.0, 0.0, 50000.0);
					ANiagaraActor* NActor = EdWorld->SpawnActor<ANiagaraActor>(ANiagaraActor::StaticClass(), FTransform(PreviewOrigin), SP);
					ASceneCapture2D* CapActor = EdWorld->SpawnActor<ASceneCapture2D>(ASceneCapture2D::StaticClass(), FTransform(PreviewOrigin + FVector(-400.0, 0.0, 120.0)), SP);
					if (NActor && CapActor && NActor->GetNiagaraComponent() && CapActor->GetCaptureComponent2D())
					{
						UNiagaraComponent* NComp = NActor->GetNiagaraComponent();
						NComp->SetAsset(NiagaraSys);
						NComp->SetTickBehavior(ENiagaraTickBehavior::ForceTickFirst);
						NComp->SetAutoActivate(true);
						NComp->Activate(true);
						NComp->AdvanceSimulationByTime(2.5f, 1.0f / 30.0f);
						NComp->UpdateBounds();
						NComp->MarkRenderDynamicDataDirty();
						EdWorld->SendAllEndOfFrameUpdates();
						FlushRenderingCommands();

						const FBoxSphereBounds B = NComp->Bounds;
						const FVector Focus = B.SphereRadius > 5.0 ? B.Origin : PreviewOrigin;
						double Dist = FMath::Clamp(B.SphereRadius * 1.35, 110.0, 1200.0);
						if (const FString* DistPtr = Request.QueryParams.Find(TEXT("dist")))
						{
							const double OverrideDist = FCString::Atod(**DistPtr);
							if (OverrideDist > 10.0) Dist = OverrideDist;
						}
						const FVector CamPos = Focus + FVector(-Dist, Dist * 0.35, Dist * 0.25);
						CapActor->SetActorLocationAndRotation(CamPos, (Focus - CamPos).Rotation());

						UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>(GetTransientPackage());
						RT->RenderTargetFormat = RTF_RGBA8;
						RT->ClearColor = FLinearColor(0.02f, 0.02f, 0.03f, 1.0f);
						RT->InitAutoFormat(512, 512);
						RT->UpdateResourceImmediate(true);

						USceneCaptureComponent2D* Cap = CapActor->GetCaptureComponent2D();
						Cap->TextureTarget = RT;
						Cap->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
						Cap->bCaptureEveryFrame = false;
						Cap->bCaptureOnMovement = false;
						Cap->ShowFlags.SetAtmosphere(false);
						Cap->ShowFlags.SetFog(false);
						Cap->ShowFlags.SetVolumetricFog(false);
						Cap->ShowFlags.SetSkyLighting(false);
						Cap->ShowOnlyActors.Empty();
						Cap->ShowOnlyActors.Add(NActor);
						Cap->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
						Cap->CaptureScene();

						TArray<FColor> Pixels;
						if (FTextureRenderTargetResource* RTRes = RT->GameThread_GetRenderTargetResource())
						{
							RTRes->ReadPixels(Pixels);
						}
						for (FColor& C : Pixels) { C.A = 255; }
						TArray<uint8> PngData;
						FImageUtils::ThumbnailCompressImageArray(512, 512, Pixels, PngData);
						const bool bSaved = Pixels.Num() == 512 * 512 && FFileHelper::SaveArrayToFile(PngData, *OutPath);

						NActor->Destroy();
						CapActor->Destroy();

						Root->SetBoolField(TEXT("ok"), bSaved);
						Root->SetNumberField(TEXT("width"), 512);
						Root->SetNumberField(TEXT("height"), 512);
						Root->SetNumberField(TEXT("boundsRadius"), B.SphereRadius);
						if (!bSaved) Root->SetStringField(TEXT("error"), TEXT("Failed to capture Niagara RT"));
						OnComplete(JsonResp(Root));
						return true;
					}
					if (NActor) NActor->Destroy();
					if (CapActor) CapActor->Destroy();
				}
			}

			FObjectThumbnail* Thumb = ThumbnailTools::GenerateThumbnailForObjectToSaveToDisk(Asset);
			if (!Thumb || Thumb->GetImageWidth() <= 0 || Thumb->GetImageHeight() <= 0)
			{
				Root->SetBoolField(TEXT("ok"), false);
				Root->SetStringField(TEXT("error"), TEXT("Failed to render thumbnail"));
				OnComplete(JsonResp(Root));
				return true;
			}

			const int32 W = Thumb->GetImageWidth();
			const int32 H = Thumb->GetImageHeight();
			const TArray<uint8>& Raw = Thumb->GetUncompressedImageData();
			if (Raw.Num() < W * H * 4)
			{
				Root->SetBoolField(TEXT("ok"), false);
				Root->SetStringField(TEXT("error"), TEXT("Empty thumbnail pixel buffer"));
				OnComplete(JsonResp(Root));
				return true;
			}

			TArray<FColor> Pixels;
			Pixels.SetNumUninitialized(W * H);
			FMemory::Memcpy(Pixels.GetData(), Raw.GetData(), W * H * 4);
			for (FColor& C : Pixels) { if (C.A == 0) C.A = 255; }

			TArray<uint8> PngData;
			FImageUtils::ThumbnailCompressImageArray(W, H, Pixels, PngData);
			const bool bSaved = FFileHelper::SaveArrayToFile(PngData, *OutPath);
			Root->SetBoolField(TEXT("ok"), bSaved);
			Root->SetNumberField(TEXT("width"), W);
			Root->SetNumberField(TEXT("height"), H);
			if (!bSaved) Root->SetStringField(TEXT("error"), TEXT("Failed to write PNG"));
			OnComplete(JsonResp(Root));
			return true;
		})));

	HttpServerModule.StartAllListeners();
	UE_LOG(LogUExplorerBridge, Log, TEXT("UExplorerBridge listening on http://127.0.0.1:%u/(import|hlsl|material-nodes|niagara|screenshot)"), BridgePort);
}

void FUExplorerModule::StopHttpListener()
{
	if (FHttpServerModule::IsAvailable())
	{
		TSharedPtr<IHttpRouter> Router = FHttpServerModule::Get().GetHttpRouter(BridgePort);
		if (Router.IsValid())
		{
			if (ImportRouteHandle.IsValid())
				Router->UnbindRoute(ImportRouteHandle);
			for (FHttpRouteHandle& H : InspectRouteHandles)
			{
				if (H.IsValid()) Router->UnbindRoute(H);
			}
		}
	}
	ImportRouteHandle.Reset();
	InspectRouteHandles.Empty();
}

bool FUExplorerModule::OnTickPollQueue(float DeltaTime)
{
	TArray<FString> ManifestsToProcess;
	{
		FScopeLock Lock(&PendingManifestsMutex);
		if (PendingHttpManifests.Num() > 0)
		{
			ManifestsToProcess = MoveTemp(PendingHttpManifests);
		}
	}

	for (const FString& ManifestJson : ManifestsToProcess)
	{
		FUExplorerAssetImporter::ImportManifestJson(ManifestJson);
	}

	return true;
}

void FUExplorerModule::ImportAllQueuedManifests()
{
	const FString QueueDir = GetBridgeQueueDirectory();
	if (!IFileManager::Get().DirectoryExists(*QueueDir))
	{
		return;
	}

	TArray<FString> QueueFiles;
	IFileManager::Get().FindFiles(QueueFiles, *FPaths::Combine(QueueDir, TEXT("*.json")), true, false);
	if (QueueFiles.Num() == 0)
	{
		return;
	}

	QueueFiles.Sort();
	for (const FString& FileName : QueueFiles)
	{
		const FString FullPath = FPaths::Combine(QueueDir, FileName);
		// Move the manifest out of the queue BEFORE importing: if the import crashes the editor, the manifest is left as
		// *.inprogress and is not picked up again on the next start (no crash loop). Failed imports are kept as *.failed.
		const FString InProgressPath = FullPath + TEXT(".inprogress");
		if (!IFileManager::Get().Move(*InProgressPath, *FullPath, true, true))
		{
			UE_LOG(LogUExplorerBridge, Warning, TEXT("Could not claim queued manifest %s, skipping"), *FullPath);
			continue;
		}
		UE_LOG(LogUExplorerBridge, Log, TEXT("Processing queued UExplorer manifest: %s"), *FullPath);
		const bool bOk = FUExplorerAssetImporter::ImportManifestFile(InProgressPath);
		if (bOk)
			IFileManager::Get().Delete(*InProgressPath, false, true, true);
		else
			IFileManager::Get().Move(*(FullPath + TEXT(".failed")), *InProgressPath, true, true);
	}
}

IMPLEMENT_MODULE(FUExplorerModule, UExplorer)

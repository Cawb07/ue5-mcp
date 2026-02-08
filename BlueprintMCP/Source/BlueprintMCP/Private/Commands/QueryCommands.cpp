#include "BlueprintMCPCommands.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "EditorAssetLibrary.h"
#include "WidgetBlueprint.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Widget.h"
#include "Components/PanelWidget.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Dom/JsonValue.h"

TSharedPtr<FJsonObject> FBlueprintMCPCommands::ListAssets(TSharedPtr<FJsonObject> Params)
{
	FString Path = Params->GetStringField(TEXT("path"));
	FString ClassFilter = Params->GetStringField(TEXT("class_filter"));
	bool bRecursive = true;

	if (Params->HasField(TEXT("recursive")))
	{
		bRecursive = Params->GetBoolField(TEXT("recursive"));
	}

	if (Path.IsEmpty())
	{
		Path = TEXT("/Game");
	}

	IAssetRegistry& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();

	TArray<FAssetData> AssetDataList;

	FARFilter Filter;
	Filter.PackagePaths.Add(FName(*Path));
	Filter.bRecursivePaths = bRecursive;

	if (!ClassFilter.IsEmpty())
	{
		// ClassFilter can be "Blueprint", "WidgetBlueprint", etc.
		// Try to find the class to get its proper path
		UClass* FilterClass = UClass::TryFindTypeSlow<UClass>(ClassFilter);
		if (FilterClass)
		{
			Filter.ClassPaths.Add(FilterClass->GetClassPathName());
		}
	}

	AssetRegistry.GetAssets(Filter, AssetDataList);

	TArray<TSharedPtr<FJsonValue>> Assets;
	for (const FAssetData& AssetData : AssetDataList)
	{
		TSharedPtr<FJsonObject> AssetObj = MakeShared<FJsonObject>();
		AssetObj->SetStringField(TEXT("name"), AssetData.AssetName.ToString());
		AssetObj->SetStringField(TEXT("path"), AssetData.GetObjectPathString());
		AssetObj->SetStringField(TEXT("class"), AssetData.AssetClassPath.GetAssetName().ToString());
		AssetObj->SetStringField(TEXT("package"), AssetData.PackageName.ToString());
		Assets.Add(MakeShared<FJsonValueObject>(AssetObj));
	}

	TSharedPtr<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetBoolField(TEXT("success"), true);
	Result->SetArrayField(TEXT("assets"), Assets);
	Result->SetNumberField(TEXT("count"), Assets.Num());
	return Result;
}

TSharedPtr<FJsonObject> FBlueprintMCPCommands::GetBlueprintGraph(TSharedPtr<FJsonObject> Params)
{
	FString BlueprintPath = Params->GetStringField(TEXT("blueprint_path"));
	FString GraphName = Params->GetStringField(TEXT("graph_name"));

	if (BlueprintPath.IsEmpty())
	{
		return MakeErrorResult(TEXT("Missing required param: blueprint_path"));
	}

	FString Error;
	UBlueprint* Blueprint = LoadBlueprintAsset(BlueprintPath, Error);
	if (!Blueprint)
	{
		return MakeErrorResult(Error);
	}

	UEdGraph* Graph = nullptr;
	if (GraphName.IsEmpty() || GraphName == TEXT("EventGraph"))
	{
		if (Blueprint->UbergraphPages.Num() > 0)
		{
			Graph = Blueprint->UbergraphPages[0];
		}
	}
	else
	{
		Graph = FindGraph(Blueprint, GraphName);
	}

	if (!Graph)
	{
		return MakeErrorResult(TEXT("Graph not found"));
	}

	TArray<TSharedPtr<FJsonValue>> Nodes;
	for (UEdGraphNode* Node : Graph->Nodes)
	{
		TSharedPtr<FJsonObject> NodeObj = MakeShared<FJsonObject>();
		NodeObj->SetStringField(TEXT("node_id"), Node->NodeGuid.ToString());
		NodeObj->SetStringField(TEXT("title"), Node->GetNodeTitle(ENodeTitleType::FullTitle).ToString());
		NodeObj->SetStringField(TEXT("class"), Node->GetClass()->GetName());
		NodeObj->SetNumberField(TEXT("pos_x"), Node->NodePosX);
		NodeObj->SetNumberField(TEXT("pos_y"), Node->NodePosY);
		NodeObj->SetStringField(TEXT("comment"), Node->NodeComment);

		TArray<TSharedPtr<FJsonValue>> PinArray;
		for (UEdGraphPin* Pin : Node->Pins)
		{
			TSharedPtr<FJsonObject> PinObj = MakeShared<FJsonObject>();
			PinObj->SetStringField(TEXT("name"), Pin->PinName.ToString());
			PinObj->SetStringField(TEXT("friendly_name"),
				Pin->PinFriendlyName.IsEmpty() ? Pin->PinName.ToString() : Pin->PinFriendlyName.ToString());
			PinObj->SetStringField(TEXT("direction"), Pin->Direction == EGPD_Input ? TEXT("Input") : TEXT("Output"));
			PinObj->SetStringField(TEXT("type"), Pin->PinType.PinCategory.ToString());
			PinObj->SetStringField(TEXT("default_value"), Pin->DefaultValue);
			PinObj->SetBoolField(TEXT("is_connected"), Pin->LinkedTo.Num() > 0);

			// List connections
			TArray<TSharedPtr<FJsonValue>> Connections;
			for (UEdGraphPin* LinkedPin : Pin->LinkedTo)
			{
				TSharedPtr<FJsonObject> ConnObj = MakeShared<FJsonObject>();
				ConnObj->SetStringField(TEXT("node_id"), LinkedPin->GetOwningNode()->NodeGuid.ToString());
				ConnObj->SetStringField(TEXT("pin_name"), LinkedPin->PinName.ToString());
				Connections.Add(MakeShared<FJsonValueObject>(ConnObj));
			}
			PinObj->SetArrayField(TEXT("connections"), Connections);

			PinArray.Add(MakeShared<FJsonValueObject>(PinObj));
		}
		NodeObj->SetArrayField(TEXT("pins"), PinArray);

		Nodes.Add(MakeShared<FJsonValueObject>(NodeObj));
	}

	TSharedPtr<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetBoolField(TEXT("success"), true);
	Result->SetStringField(TEXT("graph_name"), Graph->GetName());
	Result->SetArrayField(TEXT("nodes"), Nodes);
	Result->SetNumberField(TEXT("node_count"), Nodes.Num());
	return Result;
}

static void BuildWidgetTreeJson(UWidget* Widget, TSharedPtr<FJsonObject> OutObj)
{
	if (!Widget) return;

	OutObj->SetStringField(TEXT("name"), Widget->GetName());
	OutObj->SetStringField(TEXT("class"), Widget->GetClass()->GetName());
	OutObj->SetBoolField(TEXT("is_visible"), Widget->IsVisible());

	UPanelWidget* Panel = Cast<UPanelWidget>(Widget);
	if (Panel)
	{
		TArray<TSharedPtr<FJsonValue>> Children;
		for (int32 i = 0; i < Panel->GetChildrenCount(); i++)
		{
			UWidget* Child = Panel->GetChildAt(i);
			TSharedPtr<FJsonObject> ChildObj = MakeShared<FJsonObject>();
			BuildWidgetTreeJson(Child, ChildObj);
			Children.Add(MakeShared<FJsonValueObject>(ChildObj));
		}
		OutObj->SetArrayField(TEXT("children"), Children);
	}
}

TSharedPtr<FJsonObject> FBlueprintMCPCommands::GetWidgetTree(TSharedPtr<FJsonObject> Params)
{
	FString BlueprintPath = Params->GetStringField(TEXT("blueprint_path"));
	if (BlueprintPath.IsEmpty())
	{
		return MakeErrorResult(TEXT("Missing required param: blueprint_path"));
	}

	FString Error;
	UWidgetBlueprint* WidgetBP = LoadWidgetBlueprintAsset(BlueprintPath, Error);
	if (!WidgetBP)
	{
		return MakeErrorResult(Error);
	}

	TSharedPtr<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetBoolField(TEXT("success"), true);

	if (WidgetBP->WidgetTree && WidgetBP->WidgetTree->RootWidget)
	{
		TSharedPtr<FJsonObject> RootObj = MakeShared<FJsonObject>();
		BuildWidgetTreeJson(WidgetBP->WidgetTree->RootWidget, RootObj);
		Result->SetObjectField(TEXT("root"), RootObj);
	}
	else
	{
		Result->SetField(TEXT("root"), MakeShared<FJsonValueNull>());
	}

	return Result;
}

TSharedPtr<FJsonObject> FBlueprintMCPCommands::GetBlueprintVariables(TSharedPtr<FJsonObject> Params)
{
	FString BlueprintPath = Params->GetStringField(TEXT("blueprint_path"));
	if (BlueprintPath.IsEmpty())
	{
		return MakeErrorResult(TEXT("Missing required param: blueprint_path"));
	}

	FString Error;
	UBlueprint* Blueprint = LoadBlueprintAsset(BlueprintPath, Error);
	if (!Blueprint)
	{
		return MakeErrorResult(Error);
	}

	TArray<TSharedPtr<FJsonValue>> Variables;
	for (const FBPVariableDescription& Var : Blueprint->NewVariables)
	{
		TSharedPtr<FJsonObject> VarObj = MakeShared<FJsonObject>();
		VarObj->SetStringField(TEXT("name"), Var.VarName.ToString());
		VarObj->SetStringField(TEXT("type"), Var.VarType.PinCategory.ToString());
		VarObj->SetStringField(TEXT("default_value"), Var.DefaultValue);
		VarObj->SetStringField(TEXT("friendly_name"), Var.FriendlyName);
		VarObj->SetBoolField(TEXT("is_instance_editable"),
			Var.PropertyFlags & CPF_Edit ? true : false);
		Variables.Add(MakeShared<FJsonValueObject>(VarObj));
	}

	TSharedPtr<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetBoolField(TEXT("success"), true);
	Result->SetArrayField(TEXT("variables"), Variables);
	return Result;
}

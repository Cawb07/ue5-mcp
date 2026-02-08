#include "BlueprintMCPCommands.h"
#include "WidgetBlueprint.h"
#include "EdGraph/EdGraph.h"
#include "Dom/JsonValue.h"

TSharedPtr<FJsonObject> FBlueprintMCPCommands::Execute(const FString& Method, TSharedPtr<FJsonObject> Params)
{
	if (!Params.IsValid())
	{
		Params = MakeShared<FJsonObject>();
	}

	// Route to handler
	if (Method == TEXT("create_blueprint"))           return CreateBlueprint(Params);
	if (Method == TEXT("create_widget_blueprint"))    return CreateWidgetBlueprint(Params);
	if (Method == TEXT("duplicate_asset"))            return DuplicateAsset(Params);
	if (Method == TEXT("delete_asset"))               return DeleteAsset(Params);

	if (Method == TEXT("add_blueprint_node"))         return AddBlueprintNode(Params);
	if (Method == TEXT("connect_pins"))               return ConnectPins(Params);
	if (Method == TEXT("add_blueprint_variable"))     return AddBlueprintVariable(Params);
	if (Method == TEXT("compile_blueprint"))          return CompileBlueprint(Params);

	if (Method == TEXT("add_widget_child"))           return AddWidgetChild(Params);
	if (Method == TEXT("set_widget_property"))        return SetWidgetProperty(Params);
	if (Method == TEXT("bind_widget_event"))          return BindWidgetEvent(Params);

	if (Method == TEXT("create_input_action"))        return CreateInputAction(Params);
	if (Method == TEXT("create_input_mapping_context")) return CreateInputMappingContext(Params);
	if (Method == TEXT("add_input_mapping"))          return AddInputMapping(Params);

	if (Method == TEXT("list_assets"))                return ListAssets(Params);
	if (Method == TEXT("get_blueprint_graph"))        return GetBlueprintGraph(Params);
	if (Method == TEXT("get_widget_tree"))            return GetWidgetTree(Params);
	if (Method == TEXT("get_blueprint_variables"))    return GetBlueprintVariables(Params);

	// Ping/health check
	if (Method == TEXT("ping"))
	{
		return MakeSuccess(TEXT("pong"));
	}

	return nullptr; // Unknown method
}

// === Helper Methods ===

UBlueprint* FBlueprintMCPCommands::LoadBlueprintAsset(const FString& AssetPath, FString& OutError)
{
	UObject* LoadedObj = StaticLoadObject(UBlueprint::StaticClass(), nullptr, *AssetPath);
	if (!LoadedObj)
	{
		// Try appending the asset name (e.g., "/Game/BP/MyBP" -> "/Game/BP/MyBP.MyBP")
		FString FullPath = AssetPath;
		if (!FullPath.Contains(TEXT(".")))
		{
			FString AssetName = FPaths::GetCleanFilename(AssetPath);
			FullPath = AssetPath + TEXT(".") + AssetName;
			LoadedObj = StaticLoadObject(UBlueprint::StaticClass(), nullptr, *FullPath);
		}
	}

	UBlueprint* Blueprint = Cast<UBlueprint>(LoadedObj);
	if (!Blueprint)
	{
		OutError = FString::Printf(TEXT("Failed to load Blueprint: %s"), *AssetPath);
	}
	return Blueprint;
}

UWidgetBlueprint* FBlueprintMCPCommands::LoadWidgetBlueprintAsset(const FString& AssetPath, FString& OutError)
{
	UObject* LoadedObj = StaticLoadObject(UWidgetBlueprint::StaticClass(), nullptr, *AssetPath);
	if (!LoadedObj)
	{
		FString FullPath = AssetPath;
		if (!FullPath.Contains(TEXT(".")))
		{
			FString AssetName = FPaths::GetCleanFilename(AssetPath);
			FullPath = AssetPath + TEXT(".") + AssetName;
			LoadedObj = StaticLoadObject(UWidgetBlueprint::StaticClass(), nullptr, *FullPath);
		}
	}

	UWidgetBlueprint* WidgetBP = Cast<UWidgetBlueprint>(LoadedObj);
	if (!WidgetBP)
	{
		OutError = FString::Printf(TEXT("Failed to load Widget Blueprint: %s"), *AssetPath);
	}
	return WidgetBP;
}

UEdGraph* FBlueprintMCPCommands::FindGraph(UBlueprint* Blueprint, const FString& GraphName)
{
	if (!Blueprint) return nullptr;

	for (UEdGraph* Graph : Blueprint->UbergraphPages)
	{
		if (Graph->GetName() == GraphName)
			return Graph;
	}
	for (UEdGraph* Graph : Blueprint->FunctionGraphs)
	{
		if (Graph->GetName() == GraphName)
			return Graph;
	}
	return nullptr;
}

UEdGraphNode* FBlueprintMCPCommands::FindNodeById(UEdGraph* Graph, const FString& NodeId)
{
	if (!Graph) return nullptr;

	FGuid SearchGuid;
	FGuid::Parse(NodeId, SearchGuid);

	for (UEdGraphNode* Node : Graph->Nodes)
	{
		if (Node->NodeGuid == SearchGuid)
		{
			return Node;
		}
	}
	return nullptr;
}

TSharedPtr<FJsonObject> FBlueprintMCPCommands::MakeSuccess(const FString& Message)
{
	TSharedPtr<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetBoolField(TEXT("success"), true);
	if (!Message.IsEmpty())
	{
		Result->SetStringField(TEXT("message"), Message);
	}
	return Result;
}

TSharedPtr<FJsonObject> FBlueprintMCPCommands::MakeErrorResult(const FString& Message)
{
	TSharedPtr<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetStringField(TEXT("error"), Message);
	return Result;
}

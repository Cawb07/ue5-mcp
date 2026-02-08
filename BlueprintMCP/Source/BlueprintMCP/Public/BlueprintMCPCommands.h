#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

/**
 * Handles all Blueprint manipulation commands.
 * Each method corresponds to a JSON-RPC method name.
 * All methods execute on the Game Thread (caller's responsibility).
 */
class FBlueprintMCPCommands : public TSharedFromThis<FBlueprintMCPCommands>
{
public:
	/** Route a method name to the appropriate handler */
	TSharedPtr<FJsonObject> Execute(const FString& Method, TSharedPtr<FJsonObject> Params);

private:
	// === Asset Commands ===
	TSharedPtr<FJsonObject> CreateBlueprint(TSharedPtr<FJsonObject> Params);
	TSharedPtr<FJsonObject> CreateWidgetBlueprint(TSharedPtr<FJsonObject> Params);
	TSharedPtr<FJsonObject> DuplicateAsset(TSharedPtr<FJsonObject> Params);
	TSharedPtr<FJsonObject> DeleteAsset(TSharedPtr<FJsonObject> Params);

	// === Blueprint Graph Commands ===
	TSharedPtr<FJsonObject> AddBlueprintNode(TSharedPtr<FJsonObject> Params);
	TSharedPtr<FJsonObject> ConnectPins(TSharedPtr<FJsonObject> Params);
	TSharedPtr<FJsonObject> AddBlueprintVariable(TSharedPtr<FJsonObject> Params);
	TSharedPtr<FJsonObject> CompileBlueprint(TSharedPtr<FJsonObject> Params);

	// === Widget Commands ===
	TSharedPtr<FJsonObject> AddWidgetChild(TSharedPtr<FJsonObject> Params);
	TSharedPtr<FJsonObject> SetWidgetProperty(TSharedPtr<FJsonObject> Params);
	TSharedPtr<FJsonObject> BindWidgetEvent(TSharedPtr<FJsonObject> Params);

	// === Input Commands ===
	TSharedPtr<FJsonObject> CreateInputAction(TSharedPtr<FJsonObject> Params);
	TSharedPtr<FJsonObject> CreateInputMappingContext(TSharedPtr<FJsonObject> Params);
	TSharedPtr<FJsonObject> AddInputMapping(TSharedPtr<FJsonObject> Params);

	// === Query Commands ===
	TSharedPtr<FJsonObject> ListAssets(TSharedPtr<FJsonObject> Params);
	TSharedPtr<FJsonObject> GetBlueprintGraph(TSharedPtr<FJsonObject> Params);
	TSharedPtr<FJsonObject> GetWidgetTree(TSharedPtr<FJsonObject> Params);
	TSharedPtr<FJsonObject> GetBlueprintVariables(TSharedPtr<FJsonObject> Params);

	// === Helpers ===
	class UBlueprint* LoadBlueprintAsset(const FString& AssetPath, FString& OutError);
	class UWidgetBlueprint* LoadWidgetBlueprintAsset(const FString& AssetPath, FString& OutError);
	class UEdGraph* FindGraph(UBlueprint* Blueprint, const FString& GraphName);
	class UEdGraphNode* FindNodeById(UEdGraph* Graph, const FString& NodeId);
	TSharedPtr<FJsonObject> MakeSuccess(const FString& Message = TEXT(""));
	TSharedPtr<FJsonObject> MakeErrorResult(const FString& Message);
};

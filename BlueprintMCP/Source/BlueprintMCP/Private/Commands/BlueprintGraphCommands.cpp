#include "BlueprintMCPCommands.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_InputAction.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_Select.h"
#include "InputAction.h"
#include "K2Node_EnhancedInputAction.h"
#include "K2Node_SpawnActorFromClass.h"
#include "EdGraphSchema_K2.h"
#include "KismetCompiler.h"
#include "EdGraph/EdGraph.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "UObject/SavePackage.h"
#include "Dom/JsonValue.h"

TSharedPtr<FJsonObject> FBlueprintMCPCommands::AddBlueprintNode(TSharedPtr<FJsonObject> Params)
{
	FString BlueprintPath = Params->GetStringField(TEXT("blueprint_path"));
	FString GraphName = Params->GetStringField(TEXT("graph_name"));
	FString NodeType = Params->GetStringField(TEXT("node_type"));
	int32 PosX = (int32)Params->GetNumberField(TEXT("position_x"));
	int32 PosY = (int32)Params->GetNumberField(TEXT("position_y"));

	if (BlueprintPath.IsEmpty() || NodeType.IsEmpty())
	{
		return MakeErrorResult(TEXT("Missing required params: blueprint_path, node_type"));
	}

	FString Error;
	UBlueprint* Blueprint = LoadBlueprintAsset(BlueprintPath, Error);
	if (!Blueprint)
	{
		return MakeErrorResult(Error);
	}

	// Find or use default event graph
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
		return MakeErrorResult(FString::Printf(TEXT("Graph not found: %s"), *GraphName));
	}

	UEdGraphNode* NewNode = nullptr;

	// === CallFunction ===
	if (NodeType == TEXT("CallFunction"))
	{
		FString TargetClass = Params->GetStringField(TEXT("target_class"));
		FString FunctionName = Params->GetStringField(TEXT("function_name"));

		if (FunctionName.IsEmpty())
		{
			return MakeErrorResult(TEXT("CallFunction requires function_name"));
		}

		UK2Node_CallFunction* FuncNode = NewObject<UK2Node_CallFunction>(Graph);

		// Find the function
		UClass* ClassToSearch = nullptr;
		if (!TargetClass.IsEmpty())
		{
			ClassToSearch = UClass::TryFindTypeSlow<UClass>(TargetClass);
			if (!ClassToSearch)
			{
				ClassToSearch = LoadObject<UClass>(nullptr, *TargetClass);
			}
		}

		UFunction* Function = nullptr;
		if (ClassToSearch)
		{
			Function = ClassToSearch->FindFunctionByName(FName(*FunctionName));
		}

		if (!Function)
		{
			// Search broadly
			for (TObjectIterator<UClass> It; It; ++It)
			{
				Function = It->FindFunctionByName(FName(*FunctionName));
				if (Function)
				{
					break;
				}
			}
		}

		if (Function)
		{
			FuncNode->SetFromFunction(Function);
		}
		else
		{
			FuncNode->FunctionReference.SetExternalMember(FName(*FunctionName),
				ClassToSearch ? ClassToSearch : UObject::StaticClass());
		}

		FuncNode->CreateNewGuid();
		FuncNode->PostPlacedNewNode();
		FuncNode->AllocateDefaultPins();
		FuncNode->NodePosX = PosX;
		FuncNode->NodePosY = PosY;
		Graph->AddNode(FuncNode, false, false);
		NewNode = FuncNode;
	}
	// === Event (BeginPlay, Tick, etc.) ===
	else if (NodeType == TEXT("Event"))
	{
		FString EventName = Params->GetStringField(TEXT("event_name"));
		if (EventName.IsEmpty())
		{
			return MakeErrorResult(TEXT("Event requires event_name"));
		}

		UK2Node_Event* EventNode = NewObject<UK2Node_Event>(Graph);
		EventNode->EventReference.SetExternalMember(FName(*EventName), AActor::StaticClass());
		EventNode->bOverrideFunction = true;
		EventNode->CreateNewGuid();
		EventNode->PostPlacedNewNode();
		EventNode->AllocateDefaultPins();
		EventNode->NodePosX = PosX;
		EventNode->NodePosY = PosY;
		Graph->AddNode(EventNode, false, false);
		NewNode = EventNode;
	}
	// === CustomEvent ===
	else if (NodeType == TEXT("CustomEvent"))
	{
		FString EventName = Params->GetStringField(TEXT("event_name"));
		if (EventName.IsEmpty())
		{
			return MakeErrorResult(TEXT("CustomEvent requires event_name"));
		}

		UK2Node_CustomEvent* CustomEventNode = NewObject<UK2Node_CustomEvent>(Graph);
		CustomEventNode->CustomFunctionName = FName(*EventName);
		CustomEventNode->CreateNewGuid();
		CustomEventNode->PostPlacedNewNode();
		CustomEventNode->AllocateDefaultPins();
		CustomEventNode->NodePosX = PosX;
		CustomEventNode->NodePosY = PosY;
		Graph->AddNode(CustomEventNode, false, false);
		NewNode = CustomEventNode;
	}
	// === EnhancedInputAction ===
	else if (NodeType == TEXT("InputAction") || NodeType == TEXT("EnhancedInputAction"))
	{
		FString ActionPath = Params->GetStringField(TEXT("action_path"));
		if (ActionPath.IsEmpty())
		{
			return MakeErrorResult(TEXT("InputAction requires action_path"));
		}

		UInputAction* InputAction = LoadObject<UInputAction>(nullptr, *ActionPath);
		if (!InputAction)
		{
			return MakeErrorResult(FString::Printf(TEXT("Failed to load InputAction: %s"), *ActionPath));
		}

		UK2Node_EnhancedInputAction* ActionNode = NewObject<UK2Node_EnhancedInputAction>(Graph);
		ActionNode->InputAction = InputAction;
		ActionNode->CreateNewGuid();
		ActionNode->PostPlacedNewNode();
		ActionNode->AllocateDefaultPins();
		ActionNode->NodePosX = PosX;
		ActionNode->NodePosY = PosY;
		Graph->AddNode(ActionNode, false, false);
		NewNode = ActionNode;
	}
	// === Branch (if/else) ===
	else if (NodeType == TEXT("Branch"))
	{
		UK2Node_IfThenElse* BranchNode = NewObject<UK2Node_IfThenElse>(Graph);
		BranchNode->CreateNewGuid();
		BranchNode->PostPlacedNewNode();
		BranchNode->AllocateDefaultPins();
		BranchNode->NodePosX = PosX;
		BranchNode->NodePosY = PosY;
		Graph->AddNode(BranchNode, false, false);
		NewNode = BranchNode;
	}
	// === VariableGet ===
	else if (NodeType == TEXT("VariableGet"))
	{
		FString VarName = Params->GetStringField(TEXT("variable_name"));
		if (VarName.IsEmpty())
		{
			return MakeErrorResult(TEXT("VariableGet requires variable_name"));
		}

		UK2Node_VariableGet* GetNode = NewObject<UK2Node_VariableGet>(Graph);
		GetNode->VariableReference.SetSelfMember(FName(*VarName));
		GetNode->CreateNewGuid();
		GetNode->PostPlacedNewNode();
		GetNode->AllocateDefaultPins();
		GetNode->NodePosX = PosX;
		GetNode->NodePosY = PosY;
		Graph->AddNode(GetNode, false, false);
		NewNode = GetNode;
	}
	// === VariableSet ===
	else if (NodeType == TEXT("VariableSet"))
	{
		FString VarName = Params->GetStringField(TEXT("variable_name"));
		if (VarName.IsEmpty())
		{
			return MakeErrorResult(TEXT("VariableSet requires variable_name"));
		}

		UK2Node_VariableSet* SetNode = NewObject<UK2Node_VariableSet>(Graph);
		SetNode->VariableReference.SetSelfMember(FName(*VarName));
		SetNode->CreateNewGuid();
		SetNode->PostPlacedNewNode();
		SetNode->AllocateDefaultPins();
		SetNode->NodePosX = PosX;
		SetNode->NodePosY = PosY;
		Graph->AddNode(SetNode, false, false);
		NewNode = SetNode;
	}
	// === Cast ===
	else if (NodeType == TEXT("Cast"))
	{
		FString TargetClass = Params->GetStringField(TEXT("target_class"));
		if (TargetClass.IsEmpty())
		{
			return MakeErrorResult(TEXT("Cast requires target_class"));
		}

		UClass* CastToClass = UClass::TryFindTypeSlow<UClass>(TargetClass);
		if (!CastToClass)
		{
			CastToClass = LoadObject<UClass>(nullptr, *TargetClass);
		}
		if (!CastToClass)
		{
			return MakeErrorResult(FString::Printf(TEXT("Cast target class not found: %s"), *TargetClass));
		}

		UK2Node_DynamicCast* CastNode = NewObject<UK2Node_DynamicCast>(Graph);
		CastNode->TargetType = CastToClass;
		CastNode->CreateNewGuid();
		CastNode->PostPlacedNewNode();
		CastNode->AllocateDefaultPins();
		CastNode->NodePosX = PosX;
		CastNode->NodePosY = PosY;
		Graph->AddNode(CastNode, false, false);
		NewNode = CastNode;
	}
	// === CreateWidget (via CallFunction on UWidgetBlueprintLibrary) ===
	else if (NodeType == TEXT("CreateWidget"))
	{
		UK2Node_CallFunction* FuncNode = NewObject<UK2Node_CallFunction>(Graph);

		UFunction* CreateFunc = UWidgetBlueprintLibrary::StaticClass()->FindFunctionByName(FName("Create"));
		if (CreateFunc)
		{
			FuncNode->SetFromFunction(CreateFunc);
		}
		else
		{
			FuncNode->FunctionReference.SetExternalMember(
				FName("Create"), UWidgetBlueprintLibrary::StaticClass());
		}

		FuncNode->CreateNewGuid();
		FuncNode->PostPlacedNewNode();
		FuncNode->AllocateDefaultPins();
		FuncNode->NodePosX = PosX;
		FuncNode->NodePosY = PosY;
		Graph->AddNode(FuncNode, false, false);
		NewNode = FuncNode;
	}
	// === Select ===
	else if (NodeType == TEXT("Select"))
	{
		UK2Node_Select* SelectNode = NewObject<UK2Node_Select>(Graph);
		SelectNode->CreateNewGuid();
		SelectNode->PostPlacedNewNode();
		SelectNode->AllocateDefaultPins();
		SelectNode->NodePosX = PosX;
		SelectNode->NodePosY = PosY;
		Graph->AddNode(SelectNode, false, false);
		NewNode = SelectNode;
	}
	// === SpawnActor ===
	else if (NodeType == TEXT("SpawnActor"))
	{
		UK2Node_SpawnActorFromClass* SpawnNode = NewObject<UK2Node_SpawnActorFromClass>(Graph);
		SpawnNode->CreateNewGuid();
		SpawnNode->PostPlacedNewNode();
		SpawnNode->AllocateDefaultPins();
		SpawnNode->NodePosX = PosX;
		SpawnNode->NodePosY = PosY;
		Graph->AddNode(SpawnNode, false, false);
		NewNode = SpawnNode;
	}
	else
	{
		return MakeErrorResult(FString::Printf(TEXT("Unknown node type: %s"), *NodeType));
	}

	if (!NewNode)
	{
		return MakeErrorResult(TEXT("Failed to create node"));
	}

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);

	// Return node info
	TSharedPtr<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetBoolField(TEXT("success"), true);
	Result->SetStringField(TEXT("node_id"), NewNode->NodeGuid.ToString());
	Result->SetStringField(TEXT("node_title"), NewNode->GetNodeTitle(ENodeTitleType::FullTitle).ToString());

	// List available pins
	TArray<TSharedPtr<FJsonValue>> PinArray;
	for (UEdGraphPin* Pin : NewNode->Pins)
	{
		TSharedPtr<FJsonObject> PinObj = MakeShared<FJsonObject>();
		PinObj->SetStringField(TEXT("name"), Pin->PinName.ToString());
		PinObj->SetStringField(TEXT("direction"), Pin->Direction == EGPD_Input ? TEXT("Input") : TEXT("Output"));
		PinObj->SetStringField(TEXT("type"), Pin->PinType.PinCategory.ToString());
		PinObj->SetStringField(TEXT("friendly_name"), Pin->PinFriendlyName.IsEmpty() ? Pin->PinName.ToString() : Pin->PinFriendlyName.ToString());
		PinArray.Add(MakeShared<FJsonValueObject>(PinObj));
	}
	Result->SetArrayField(TEXT("pins"), PinArray);

	return Result;
}

TSharedPtr<FJsonObject> FBlueprintMCPCommands::ConnectPins(TSharedPtr<FJsonObject> Params)
{
	FString BlueprintPath = Params->GetStringField(TEXT("blueprint_path"));
	FString SourceNodeId = Params->GetStringField(TEXT("source_node_id"));
	FString SourcePinName = Params->GetStringField(TEXT("source_pin_name"));
	FString TargetNodeId = Params->GetStringField(TEXT("target_node_id"));
	FString TargetPinName = Params->GetStringField(TEXT("target_pin_name"));

	if (BlueprintPath.IsEmpty() || SourceNodeId.IsEmpty() || SourcePinName.IsEmpty()
		|| TargetNodeId.IsEmpty() || TargetPinName.IsEmpty())
	{
		return MakeErrorResult(TEXT("Missing required params"));
	}

	FString Error;
	UBlueprint* Blueprint = LoadBlueprintAsset(BlueprintPath, Error);
	if (!Blueprint)
	{
		return MakeErrorResult(Error);
	}

	// Search all graphs for the nodes
	UEdGraphNode* SourceNode = nullptr;
	UEdGraphNode* TargetNode = nullptr;

	auto SearchGraphs = [&](const FString& NodeId) -> UEdGraphNode*
	{
		for (UEdGraph* Graph : Blueprint->UbergraphPages)
		{
			UEdGraphNode* Found = FindNodeById(Graph, NodeId);
			if (Found) return Found;
		}
		for (UEdGraph* Graph : Blueprint->FunctionGraphs)
		{
			UEdGraphNode* Found = FindNodeById(Graph, NodeId);
			if (Found) return Found;
		}
		return nullptr;
	};

	SourceNode = SearchGraphs(SourceNodeId);
	TargetNode = SearchGraphs(TargetNodeId);

	if (!SourceNode)
	{
		return MakeErrorResult(FString::Printf(TEXT("Source node not found: %s"), *SourceNodeId));
	}
	if (!TargetNode)
	{
		return MakeErrorResult(FString::Printf(TEXT("Target node not found: %s"), *TargetNodeId));
	}

	// Find pins - try both directions to be flexible
	UEdGraphPin* SourcePin = SourceNode->FindPin(FName(*SourcePinName), EGPD_Output);
	if (!SourcePin)
	{
		SourcePin = SourceNode->FindPin(FName(*SourcePinName));
	}

	UEdGraphPin* TargetPin = TargetNode->FindPin(FName(*TargetPinName), EGPD_Input);
	if (!TargetPin)
	{
		TargetPin = TargetNode->FindPin(FName(*TargetPinName));
	}

	if (!SourcePin)
	{
		// List available pins for debugging
		FString AvailablePins;
		for (UEdGraphPin* Pin : SourceNode->Pins)
		{
			AvailablePins += FString::Printf(TEXT("\n  %s (%s)"),
				*Pin->PinName.ToString(),
				Pin->Direction == EGPD_Input ? TEXT("Input") : TEXT("Output"));
		}
		return MakeErrorResult(FString::Printf(TEXT("Source pin '%s' not found on node %s. Available pins:%s"),
			*SourcePinName, *SourceNodeId, *AvailablePins));
	}

	if (!TargetPin)
	{
		FString AvailablePins;
		for (UEdGraphPin* Pin : TargetNode->Pins)
		{
			AvailablePins += FString::Printf(TEXT("\n  %s (%s)"),
				*Pin->PinName.ToString(),
				Pin->Direction == EGPD_Input ? TEXT("Input") : TEXT("Output"));
		}
		return MakeErrorResult(FString::Printf(TEXT("Target pin '%s' not found on node %s. Available pins:%s"),
			*TargetPinName, *TargetNodeId, *AvailablePins));
	}

	// Try to make the connection
	const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();
	bool bConnected = Schema->TryCreateConnection(SourcePin, TargetPin);

	if (!bConnected)
	{
		// Get more info about why it failed
		FPinConnectionResponse Response = Schema->CanCreateConnection(SourcePin, TargetPin);
		return MakeErrorResult(FString::Printf(TEXT("Failed to connect pins: %s"), *Response.Message.ToString()));
	}

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);

	return MakeSuccess(TEXT("Pins connected"));
}

TSharedPtr<FJsonObject> FBlueprintMCPCommands::AddBlueprintVariable(TSharedPtr<FJsonObject> Params)
{
	FString BlueprintPath = Params->GetStringField(TEXT("blueprint_path"));
	FString VariableName = Params->GetStringField(TEXT("variable_name"));
	FString VariableType = Params->GetStringField(TEXT("variable_type"));
	FString DefaultValue = Params->GetStringField(TEXT("default_value"));

	if (BlueprintPath.IsEmpty() || VariableName.IsEmpty() || VariableType.IsEmpty())
	{
		return MakeErrorResult(TEXT("Missing required params: blueprint_path, variable_name, variable_type"));
	}

	FString Error;
	UBlueprint* Blueprint = LoadBlueprintAsset(BlueprintPath, Error);
	if (!Blueprint)
	{
		return MakeErrorResult(Error);
	}

	// Map common type names to pin categories
	FEdGraphPinType PinType;

	if (VariableType == TEXT("bool") || VariableType == TEXT("Boolean"))
	{
		PinType.PinCategory = UEdGraphSchema_K2::PC_Boolean;
	}
	else if (VariableType == TEXT("int") || VariableType == TEXT("Integer") || VariableType == TEXT("int32"))
	{
		PinType.PinCategory = UEdGraphSchema_K2::PC_Int;
	}
	else if (VariableType == TEXT("float") || VariableType == TEXT("Float"))
	{
		PinType.PinCategory = UEdGraphSchema_K2::PC_Real;
		PinType.PinSubCategory = TEXT("float");
	}
	else if (VariableType == TEXT("double") || VariableType == TEXT("Double"))
	{
		PinType.PinCategory = UEdGraphSchema_K2::PC_Real;
		PinType.PinSubCategory = TEXT("double");
	}
	else if (VariableType == TEXT("string") || VariableType == TEXT("String") || VariableType == TEXT("FString"))
	{
		PinType.PinCategory = UEdGraphSchema_K2::PC_String;
	}
	else if (VariableType == TEXT("text") || VariableType == TEXT("Text") || VariableType == TEXT("FText"))
	{
		PinType.PinCategory = UEdGraphSchema_K2::PC_Text;
	}
	else if (VariableType == TEXT("name") || VariableType == TEXT("Name") || VariableType == TEXT("FName"))
	{
		PinType.PinCategory = UEdGraphSchema_K2::PC_Name;
	}
	else if (VariableType == TEXT("Vector") || VariableType == TEXT("FVector"))
	{
		PinType.PinCategory = UEdGraphSchema_K2::PC_Struct;
		PinType.PinSubCategoryObject = TBaseStructure<FVector>::Get();
	}
	else if (VariableType == TEXT("Rotator") || VariableType == TEXT("FRotator"))
	{
		PinType.PinCategory = UEdGraphSchema_K2::PC_Struct;
		PinType.PinSubCategoryObject = TBaseStructure<FRotator>::Get();
	}
	else if (VariableType == TEXT("Transform") || VariableType == TEXT("FTransform"))
	{
		PinType.PinCategory = UEdGraphSchema_K2::PC_Struct;
		PinType.PinSubCategoryObject = TBaseStructure<FTransform>::Get();
	}
	else
	{
		// Try to find as a UClass (for object references)
		UClass* TypeClass = UClass::TryFindTypeSlow<UClass>(VariableType);
		if (!TypeClass)
		{
			TypeClass = LoadObject<UClass>(nullptr, *VariableType);
		}
		if (TypeClass)
		{
			PinType.PinCategory = UEdGraphSchema_K2::PC_Object;
			PinType.PinSubCategoryObject = TypeClass;
		}
		else
		{
			return MakeErrorResult(FString::Printf(TEXT("Unknown variable type: %s"), *VariableType));
		}
	}

	// Add the variable
	bool bSuccess = FBlueprintEditorUtils::AddMemberVariable(Blueprint, FName(*VariableName), PinType);

	if (!bSuccess)
	{
		return MakeErrorResult(TEXT("Failed to add variable (name may already exist)"));
	}

	// Set default value if provided
	if (!DefaultValue.IsEmpty())
	{
		FBPVariableDescription* VarDesc = nullptr;
		for (FBPVariableDescription& Desc : Blueprint->NewVariables)
		{
			if (Desc.VarName == FName(*VariableName))
			{
				VarDesc = &Desc;
				break;
			}
		}
		if (VarDesc)
		{
			VarDesc->DefaultValue = DefaultValue;
		}
	}

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);

	return MakeSuccess(TEXT("Variable added"));
}

TSharedPtr<FJsonObject> FBlueprintMCPCommands::CompileBlueprint(TSharedPtr<FJsonObject> Params)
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

	// Compile
	FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::None);

	// Check compile status
	bool bHasErrors = (Blueprint->Status == BS_Error);

	// Save
	UPackage* Package = Blueprint->GetOutermost();
	FString PackageFilename = FPackageName::LongPackageNameToFilename(
		Package->GetName(), FPackageName::GetAssetPackageExtension());
	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	UPackage::SavePackage(Package, Blueprint, *PackageFilename, SaveArgs);

	TSharedPtr<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetBoolField(TEXT("success"), !bHasErrors);
	Result->SetBoolField(TEXT("compiled"), true);
	Result->SetBoolField(TEXT("has_errors"), bHasErrors);
	Result->SetStringField(TEXT("status"),
		bHasErrors ? TEXT("error") : TEXT("success"));

	return Result;
}

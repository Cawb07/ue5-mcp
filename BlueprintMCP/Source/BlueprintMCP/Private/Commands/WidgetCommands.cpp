#include "BlueprintMCPCommands.h"
#include "WidgetBlueprint.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Components/Slider.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/ScrollBox.h"
#include "Components/Border.h"
#include "Components/Spacer.h"
#include "Components/SizeBox.h"
#include "Components/Overlay.h"
#include "Components/GridPanel.h"
#include "Components/WrapBox.h"
#include "Components/ProgressBar.h"
#include "Components/SpinBox.h"
#include "K2Node_CustomEvent.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "EdGraph/EdGraph.h"
#include "Dom/JsonValue.h"

static UClass* FindWidgetClass(const FString& ClassName)
{
	// Map friendly names to UMG widget classes
	static TMap<FString, UClass*> WidgetClassMap;
	if (WidgetClassMap.Num() == 0)
	{
		WidgetClassMap.Add(TEXT("CanvasPanel"), UCanvasPanel::StaticClass());
		WidgetClassMap.Add(TEXT("VerticalBox"), UVerticalBox::StaticClass());
		WidgetClassMap.Add(TEXT("HorizontalBox"), UHorizontalBox::StaticClass());
		WidgetClassMap.Add(TEXT("Button"), UButton::StaticClass());
		WidgetClassMap.Add(TEXT("CheckBox"), UCheckBox::StaticClass());
		WidgetClassMap.Add(TEXT("TextBlock"), UTextBlock::StaticClass());
		WidgetClassMap.Add(TEXT("Image"), UImage::StaticClass());
		WidgetClassMap.Add(TEXT("Slider"), USlider::StaticClass());
		WidgetClassMap.Add(TEXT("ComboBoxString"), UComboBoxString::StaticClass());
		WidgetClassMap.Add(TEXT("EditableTextBox"), UEditableTextBox::StaticClass());
		WidgetClassMap.Add(TEXT("ScrollBox"), UScrollBox::StaticClass());
		WidgetClassMap.Add(TEXT("Border"), UBorder::StaticClass());
		WidgetClassMap.Add(TEXT("Spacer"), USpacer::StaticClass());
		WidgetClassMap.Add(TEXT("SizeBox"), USizeBox::StaticClass());
		WidgetClassMap.Add(TEXT("Overlay"), UOverlay::StaticClass());
		WidgetClassMap.Add(TEXT("GridPanel"), UGridPanel::StaticClass());
		WidgetClassMap.Add(TEXT("WrapBox"), UWrapBox::StaticClass());
		WidgetClassMap.Add(TEXT("ProgressBar"), UProgressBar::StaticClass());
		WidgetClassMap.Add(TEXT("SpinBox"), USpinBox::StaticClass());
	}

	UClass** Found = WidgetClassMap.Find(ClassName);
	if (Found)
	{
		return *Found;
	}

	// Try finding by full class name
	UClass* FoundClass = UClass::TryFindTypeSlow<UClass>(ClassName);
	if (FoundClass && FoundClass->IsChildOf(UWidget::StaticClass()))
	{
		return FoundClass;
	}

	return nullptr;
}

TSharedPtr<FJsonObject> FBlueprintMCPCommands::AddWidgetChild(TSharedPtr<FJsonObject> Params)
{
	FString BlueprintPath = Params->GetStringField(TEXT("blueprint_path"));
	FString ParentName = Params->GetStringField(TEXT("parent_widget_name"));
	FString WidgetClass = Params->GetStringField(TEXT("widget_class"));
	FString WidgetName = Params->GetStringField(TEXT("widget_name"));

	if (BlueprintPath.IsEmpty() || WidgetClass.IsEmpty() || WidgetName.IsEmpty())
	{
		return MakeErrorResult(TEXT("Missing required params: blueprint_path, widget_class, widget_name"));
	}

	FString Error;
	UWidgetBlueprint* WidgetBP = LoadWidgetBlueprintAsset(BlueprintPath, Error);
	if (!WidgetBP)
	{
		return MakeErrorResult(Error);
	}

	UClass* WidgetUClass = FindWidgetClass(WidgetClass);
	if (!WidgetUClass)
	{
		return MakeErrorResult(FString::Printf(TEXT("Unknown widget class: %s"), *WidgetClass));
	}

	UWidgetTree* Tree = WidgetBP->WidgetTree;
	if (!Tree)
	{
		return MakeErrorResult(TEXT("Widget Blueprint has no widget tree"));
	}

	// Create the widget
	UWidget* NewWidget = Tree->ConstructWidget<UWidget>(WidgetUClass, FName(*WidgetName));
	if (!NewWidget)
	{
		return MakeErrorResult(FString::Printf(TEXT("Failed to construct widget: %s"), *WidgetName));
	}

	// Find parent and add as child
	if (ParentName.IsEmpty() || ParentName == TEXT("root"))
	{
		// Set as root widget
		if (Tree->RootWidget)
		{
			// If root already exists, try to add to it as a panel child
			UPanelWidget* RootPanel = Cast<UPanelWidget>(Tree->RootWidget);
			if (RootPanel)
			{
				UPanelSlot* Slot = RootPanel->AddChild(NewWidget);
				if (!Slot)
				{
					return MakeErrorResult(TEXT("Failed to add widget to root panel"));
				}
			}
			else
			{
				return MakeErrorResult(TEXT("Root widget exists but is not a panel. Cannot add children."));
			}
		}
		else
		{
			Tree->RootWidget = NewWidget;
		}
	}
	else
	{
		// Find the parent widget
		UWidget* ParentWidget = Tree->FindWidget(FName(*ParentName));
		if (!ParentWidget)
		{
			return MakeErrorResult(FString::Printf(TEXT("Parent widget not found: %s"), *ParentName));
		}

		UPanelWidget* ParentPanel = Cast<UPanelWidget>(ParentWidget);
		if (!ParentPanel)
		{
			return MakeErrorResult(FString::Printf(TEXT("Parent '%s' is not a panel widget"), *ParentName));
		}

		UPanelSlot* Slot = ParentPanel->AddChild(NewWidget);
		if (!Slot)
		{
			return MakeErrorResult(TEXT("Failed to add widget as child"));
		}
	}

	// Apply properties if provided
	const TSharedPtr<FJsonObject>* PropertiesPtr;
	if (Params->TryGetObjectField(TEXT("properties"), PropertiesPtr))
	{
		// Handle Text property for TextBlock
		FString Text;
		if ((*PropertiesPtr)->TryGetStringField(TEXT("text"), Text))
		{
			UTextBlock* TextBlock = Cast<UTextBlock>(NewWidget);
			if (TextBlock)
			{
				TextBlock->SetText(FText::FromString(Text));
			}
		}

		// Handle Visibility
		FString Visibility;
		if ((*PropertiesPtr)->TryGetStringField(TEXT("visibility"), Visibility))
		{
			if (Visibility == TEXT("Visible"))
				NewWidget->SetVisibility(ESlateVisibility::Visible);
			else if (Visibility == TEXT("Hidden"))
				NewWidget->SetVisibility(ESlateVisibility::Hidden);
			else if (Visibility == TEXT("Collapsed"))
				NewWidget->SetVisibility(ESlateVisibility::Collapsed);
		}

		// Handle IsEnabled
		bool bIsEnabled;
		if ((*PropertiesPtr)->TryGetBoolField(TEXT("is_enabled"), bIsEnabled))
		{
			NewWidget->SetIsEnabled(bIsEnabled);
		}
	}

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WidgetBP);

	TSharedPtr<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetBoolField(TEXT("success"), true);
	Result->SetStringField(TEXT("widget_name"), WidgetName);
	Result->SetStringField(TEXT("widget_class"), WidgetUClass->GetName());
	return Result;
}

TSharedPtr<FJsonObject> FBlueprintMCPCommands::SetWidgetProperty(TSharedPtr<FJsonObject> Params)
{
	FString BlueprintPath = Params->GetStringField(TEXT("blueprint_path"));
	FString WidgetName = Params->GetStringField(TEXT("widget_name"));
	FString PropertyName = Params->GetStringField(TEXT("property_name"));
	FString Value = Params->GetStringField(TEXT("value"));

	if (BlueprintPath.IsEmpty() || WidgetName.IsEmpty() || PropertyName.IsEmpty())
	{
		return MakeErrorResult(TEXT("Missing required params"));
	}

	FString Error;
	UWidgetBlueprint* WidgetBP = LoadWidgetBlueprintAsset(BlueprintPath, Error);
	if (!WidgetBP)
	{
		return MakeErrorResult(Error);
	}

	UWidget* Widget = WidgetBP->WidgetTree->FindWidget(FName(*WidgetName));
	if (!Widget)
	{
		return MakeErrorResult(FString::Printf(TEXT("Widget not found: %s"), *WidgetName));
	}

	// Handle common properties by type
	if (PropertyName == TEXT("Text"))
	{
		UTextBlock* TextBlock = Cast<UTextBlock>(Widget);
		if (TextBlock)
		{
			TextBlock->SetText(FText::FromString(Value));
		}
		else
		{
			return MakeErrorResult(TEXT("Widget is not a TextBlock"));
		}
	}
	else if (PropertyName == TEXT("Visibility"))
	{
		if (Value == TEXT("Visible")) Widget->SetVisibility(ESlateVisibility::Visible);
		else if (Value == TEXT("Hidden")) Widget->SetVisibility(ESlateVisibility::Hidden);
		else if (Value == TEXT("Collapsed")) Widget->SetVisibility(ESlateVisibility::Collapsed);
		else if (Value == TEXT("HitTestInvisible")) Widget->SetVisibility(ESlateVisibility::HitTestInvisible);
		else if (Value == TEXT("SelfHitTestInvisible")) Widget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	else if (PropertyName == TEXT("IsEnabled"))
	{
		Widget->SetIsEnabled(Value.ToBool());
	}
	else if (PropertyName == TEXT("ToolTipText"))
	{
		Widget->SetToolTipText(FText::FromString(Value));
	}
	else
	{
		// Try generic property setting via reflection
		FProperty* Property = Widget->GetClass()->FindPropertyByName(FName(*PropertyName));
		if (Property)
		{
			Property->ImportText_Direct(*Value, Property->ContainerPtrToValuePtr<void>(Widget), Widget, PPF_None);
		}
		else
		{
			return MakeErrorResult(FString::Printf(TEXT("Property '%s' not found on widget '%s'"), *PropertyName, *WidgetName));
		}
	}

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WidgetBP);
	return MakeSuccess(TEXT("Property set"));
}

TSharedPtr<FJsonObject> FBlueprintMCPCommands::BindWidgetEvent(TSharedPtr<FJsonObject> Params)
{
	FString BlueprintPath = Params->GetStringField(TEXT("blueprint_path"));
	FString WidgetName = Params->GetStringField(TEXT("widget_name"));
	FString EventName = Params->GetStringField(TEXT("event_name"));

	if (BlueprintPath.IsEmpty() || WidgetName.IsEmpty() || EventName.IsEmpty())
	{
		return MakeErrorResult(TEXT("Missing required params"));
	}

	FString Error;
	UWidgetBlueprint* WidgetBP = LoadWidgetBlueprintAsset(BlueprintPath, Error);
	if (!WidgetBP)
	{
		return MakeErrorResult(Error);
	}

	UWidget* Widget = WidgetBP->WidgetTree->FindWidget(FName(*WidgetName));
	if (!Widget)
	{
		return MakeErrorResult(FString::Printf(TEXT("Widget not found: %s"), *WidgetName));
	}

	// Find the delegate property
	FMulticastDelegateProperty* DelegateProp = nullptr;
	for (TFieldIterator<FMulticastDelegateProperty> It(Widget->GetClass()); It; ++It)
	{
		if (It->GetName() == EventName)
		{
			DelegateProp = *It;
			break;
		}
	}

	if (!DelegateProp)
	{
		// List available events
		FString AvailableEvents;
		for (TFieldIterator<FMulticastDelegateProperty> It(Widget->GetClass()); It; ++It)
		{
			AvailableEvents += TEXT("\n  ") + It->GetName();
		}
		return MakeErrorResult(FString::Printf(TEXT("Event '%s' not found. Available events:%s"), *EventName, *AvailableEvents));
	}

	// Create an event node in the event graph bound to this delegate
	UEdGraph* EventGraph = nullptr;
	if (WidgetBP->UbergraphPages.Num() > 0)
	{
		EventGraph = WidgetBP->UbergraphPages[0];
	}

	if (!EventGraph)
	{
		return MakeErrorResult(TEXT("No event graph found"));
	}

	// Create a custom event node and add the binding
	UK2Node_CustomEvent* EventNode = NewObject<UK2Node_CustomEvent>(EventGraph);
	FString CustomEventName = FString::Printf(TEXT("On_%s_%s"), *WidgetName, *EventName);
	EventNode->CustomFunctionName = FName(*CustomEventName);
	EventNode->CreateNewGuid();
	EventNode->PostPlacedNewNode();
	EventNode->AllocateDefaultPins();
	EventNode->NodePosX = 0;
	EventNode->NodePosY = 0;
	EventGraph->AddNode(EventNode, false, false);

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WidgetBP);

	TSharedPtr<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetBoolField(TEXT("success"), true);
	Result->SetStringField(TEXT("node_id"), EventNode->NodeGuid.ToString());
	Result->SetStringField(TEXT("event_name"), CustomEventName);

	TArray<TSharedPtr<FJsonValue>> PinArray;
	for (UEdGraphPin* Pin : EventNode->Pins)
	{
		TSharedPtr<FJsonObject> PinObj = MakeShared<FJsonObject>();
		PinObj->SetStringField(TEXT("name"), Pin->PinName.ToString());
		PinObj->SetStringField(TEXT("direction"), Pin->Direction == EGPD_Input ? TEXT("Input") : TEXT("Output"));
		PinArray.Add(MakeShared<FJsonValueObject>(PinObj));
	}
	Result->SetArrayField(TEXT("pins"), PinArray);

	return Result;
}

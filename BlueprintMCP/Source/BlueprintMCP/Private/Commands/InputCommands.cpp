#include "BlueprintMCPCommands.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "UObject/SavePackage.h"
#include "EnhancedInputSubsystems.h"
#include "Dom/JsonValue.h"

TSharedPtr<FJsonObject> FBlueprintMCPCommands::CreateInputAction(TSharedPtr<FJsonObject> Params)
{
	FString Path = Params->GetStringField(TEXT("path"));
	FString Name = Params->GetStringField(TEXT("name"));
	FString ValueTypeStr = Params->GetStringField(TEXT("value_type"));

	if (Path.IsEmpty() || Name.IsEmpty())
	{
		return MakeErrorResult(TEXT("Missing required params: path, name"));
	}

	FString PackagePath = Path / Name;
	UPackage* Package = CreatePackage(*PackagePath);
	if (!Package)
	{
		return MakeErrorResult(TEXT("Failed to create package"));
	}

	UInputAction* NewAction = NewObject<UInputAction>(Package, FName(*Name), RF_Public | RF_Standalone);
	if (!NewAction)
	{
		return MakeErrorResult(TEXT("Failed to create InputAction"));
	}

	// Set value type
	if (ValueTypeStr == TEXT("Axis1D"))
	{
		NewAction->ValueType = EInputActionValueType::Axis1D;
	}
	else if (ValueTypeStr == TEXT("Axis2D"))
	{
		NewAction->ValueType = EInputActionValueType::Axis2D;
	}
	else if (ValueTypeStr == TEXT("Axis3D"))
	{
		NewAction->ValueType = EInputActionValueType::Axis3D;
	}
	else
	{
		// Default: Digital (bool)
		NewAction->ValueType = EInputActionValueType::Boolean;
	}

	FAssetRegistryModule::AssetCreated(NewAction);
	NewAction->MarkPackageDirty();

	FString PackageFilename = FPackageName::LongPackageNameToFilename(PackagePath, FPackageName::GetAssetPackageExtension());
	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	UPackage::SavePackage(Package, NewAction, *PackageFilename, SaveArgs);

	TSharedPtr<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetStringField(TEXT("asset_path"), PackagePath);
	Result->SetBoolField(TEXT("success"), true);
	return Result;
}

TSharedPtr<FJsonObject> FBlueprintMCPCommands::CreateInputMappingContext(TSharedPtr<FJsonObject> Params)
{
	FString Path = Params->GetStringField(TEXT("path"));
	FString Name = Params->GetStringField(TEXT("name"));

	if (Path.IsEmpty() || Name.IsEmpty())
	{
		return MakeErrorResult(TEXT("Missing required params: path, name"));
	}

	FString PackagePath = Path / Name;
	UPackage* Package = CreatePackage(*PackagePath);
	if (!Package)
	{
		return MakeErrorResult(TEXT("Failed to create package"));
	}

	UInputMappingContext* NewContext = NewObject<UInputMappingContext>(Package, FName(*Name), RF_Public | RF_Standalone);
	if (!NewContext)
	{
		return MakeErrorResult(TEXT("Failed to create InputMappingContext"));
	}

	FAssetRegistryModule::AssetCreated(NewContext);
	NewContext->MarkPackageDirty();

	FString PackageFilename = FPackageName::LongPackageNameToFilename(PackagePath, FPackageName::GetAssetPackageExtension());
	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	UPackage::SavePackage(Package, NewContext, *PackageFilename, SaveArgs);

	TSharedPtr<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetStringField(TEXT("asset_path"), PackagePath);
	Result->SetBoolField(TEXT("success"), true);
	return Result;
}

TSharedPtr<FJsonObject> FBlueprintMCPCommands::AddInputMapping(TSharedPtr<FJsonObject> Params)
{
	FString ContextPath = Params->GetStringField(TEXT("context_path"));
	FString ActionPath = Params->GetStringField(TEXT("action_path"));
	FString KeyStr = Params->GetStringField(TEXT("key"));

	if (ContextPath.IsEmpty() || ActionPath.IsEmpty() || KeyStr.IsEmpty())
	{
		return MakeErrorResult(TEXT("Missing required params: context_path, action_path, key"));
	}

	UInputMappingContext* Context = LoadObject<UInputMappingContext>(nullptr, *ContextPath);
	if (!Context)
	{
		return MakeErrorResult(FString::Printf(TEXT("Failed to load InputMappingContext: %s"), *ContextPath));
	}

	UInputAction* Action = LoadObject<UInputAction>(nullptr, *ActionPath);
	if (!Action)
	{
		return MakeErrorResult(FString::Printf(TEXT("Failed to load InputAction: %s"), *ActionPath));
	}

	// Parse key name to FKey
	FKey Key{FName{*KeyStr}};
	if (!Key.IsValid())
	{
		return MakeErrorResult(FString::Printf(TEXT("Invalid key name: %s"), *KeyStr));
	}

	// Map the key
	Context->MapKey(Action, Key);

	Context->MarkPackageDirty();

	// Save
	UPackage* Package = Context->GetOutermost();
	FString PackageFilename = FPackageName::LongPackageNameToFilename(
		Package->GetName(), FPackageName::GetAssetPackageExtension());
	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	UPackage::SavePackage(Package, Context, *PackageFilename, SaveArgs);

	return MakeSuccess(TEXT("Input mapping added"));
}

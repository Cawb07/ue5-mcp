#include "BlueprintMCPCommands.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Factories/BlueprintFactory.h"
#include "WidgetBlueprint.h"
#include "Blueprint/UserWidget.h"
#include "Components/Widget.h"
#include "WidgetBlueprintFactory.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "EditorAssetLibrary.h"
#include "UObject/SavePackage.h"
#include "FileHelpers.h"

TSharedPtr<FJsonObject> FBlueprintMCPCommands::CreateBlueprint(TSharedPtr<FJsonObject> Params)
{
	FString Path = Params->GetStringField(TEXT("path"));
	FString Name = Params->GetStringField(TEXT("name"));
	FString ParentClassName = Params->GetStringField(TEXT("parent_class"));

	if (Path.IsEmpty() || Name.IsEmpty())
	{
		return MakeErrorResult(TEXT("Missing required params: path, name"));
	}

	// Default parent class to Actor
	if (ParentClassName.IsEmpty())
	{
		ParentClassName = TEXT("Actor");
	}

	// Find parent class
	UClass* ParentClass = UClass::TryFindTypeSlow<UClass>(ParentClassName);
	if (!ParentClass)
	{
		// Try with full path
		ParentClass = LoadObject<UClass>(nullptr, *ParentClassName);
	}
	if (!ParentClass)
	{
		return MakeErrorResult(FString::Printf(TEXT("Parent class not found: %s"), *ParentClassName));
	}

	FString PackagePath = Path / Name;
	UPackage* Package = CreatePackage(*PackagePath);
	if (!Package)
	{
		return MakeErrorResult(FString::Printf(TEXT("Failed to create package: %s"), *PackagePath));
	}

	UBlueprint* NewBP = FKismetEditorUtilities::CreateBlueprint(
		ParentClass,
		Package,
		FName(*Name),
		BPTYPE_Normal,
		UBlueprint::StaticClass(),
		UBlueprintGeneratedClass::StaticClass()
	);

	if (!NewBP)
	{
		return MakeErrorResult(TEXT("Failed to create Blueprint"));
	}

	FAssetRegistryModule::AssetCreated(NewBP);
	NewBP->MarkPackageDirty();

	// Save
	FString PackageFilename = FPackageName::LongPackageNameToFilename(PackagePath, FPackageName::GetAssetPackageExtension());
	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	UPackage::SavePackage(Package, NewBP, *PackageFilename, SaveArgs);

	TSharedPtr<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetStringField(TEXT("asset_path"), PackagePath);
	Result->SetBoolField(TEXT("success"), true);
	return Result;
}

TSharedPtr<FJsonObject> FBlueprintMCPCommands::CreateWidgetBlueprint(TSharedPtr<FJsonObject> Params)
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
		return MakeErrorResult(FString::Printf(TEXT("Failed to create package: %s"), *PackagePath));
	}

	UWidgetBlueprintFactory* Factory = NewObject<UWidgetBlueprintFactory>();
	Factory->ParentClass = UUserWidget::StaticClass();

	UObject* NewAsset = Factory->FactoryCreateNew(
		UWidgetBlueprint::StaticClass(),
		Package,
		FName(*Name),
		RF_Public | RF_Standalone,
		nullptr,
		GWarn
	);

	UWidgetBlueprint* WidgetBP = Cast<UWidgetBlueprint>(NewAsset);
	if (!WidgetBP)
	{
		return MakeErrorResult(TEXT("Failed to create Widget Blueprint"));
	}

	FAssetRegistryModule::AssetCreated(WidgetBP);
	WidgetBP->MarkPackageDirty();

	FString PackageFilename = FPackageName::LongPackageNameToFilename(PackagePath, FPackageName::GetAssetPackageExtension());
	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	UPackage::SavePackage(Package, WidgetBP, *PackageFilename, SaveArgs);

	TSharedPtr<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetStringField(TEXT("asset_path"), PackagePath);
	Result->SetBoolField(TEXT("success"), true);
	return Result;
}

TSharedPtr<FJsonObject> FBlueprintMCPCommands::DuplicateAsset(TSharedPtr<FJsonObject> Params)
{
	FString SourcePath = Params->GetStringField(TEXT("source_path"));
	FString DestPath = Params->GetStringField(TEXT("dest_path"));
	FString DestName = Params->GetStringField(TEXT("dest_name"));

	if (SourcePath.IsEmpty() || DestPath.IsEmpty() || DestName.IsEmpty())
	{
		return MakeErrorResult(TEXT("Missing required params: source_path, dest_path, dest_name"));
	}

	FString FullDestPath = DestPath / DestName;
	UObject* DuplicatedAsset = UEditorAssetLibrary::DuplicateAsset(SourcePath, FullDestPath);

	if (!DuplicatedAsset)
	{
		return MakeErrorResult(FString::Printf(TEXT("Failed to duplicate %s to %s"), *SourcePath, *FullDestPath));
	}

	TSharedPtr<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetStringField(TEXT("asset_path"), FullDestPath);
	Result->SetBoolField(TEXT("success"), true);
	return Result;
}

TSharedPtr<FJsonObject> FBlueprintMCPCommands::DeleteAsset(TSharedPtr<FJsonObject> Params)
{
	FString AssetPath = Params->GetStringField(TEXT("asset_path"));

	if (AssetPath.IsEmpty())
	{
		return MakeErrorResult(TEXT("Missing required param: asset_path"));
	}

	bool bSuccess = UEditorAssetLibrary::DeleteAsset(AssetPath);

	if (!bSuccess)
	{
		return MakeErrorResult(FString::Printf(TEXT("Failed to delete asset: %s"), *AssetPath));
	}

	return MakeSuccess(TEXT("Asset deleted"));
}

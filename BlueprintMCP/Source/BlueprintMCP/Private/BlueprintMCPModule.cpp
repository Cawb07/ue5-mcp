#include "BlueprintMCPModule.h"
#include "BlueprintMCPServer.h"

#define LOCTEXT_NAMESPACE "FBlueprintMCPModule"

void FBlueprintMCPModule::StartupModule()
{
	Server = MakeShared<FBlueprintMCPServer>();
	Server->Start(8765);
	UE_LOG(LogTemp, Log, TEXT("BlueprintMCP: Module started, WebSocket server listening on port 8765"));
}

void FBlueprintMCPModule::ShutdownModule()
{
	if (Server.IsValid())
	{
		Server->Stop();
		Server.Reset();
	}
	UE_LOG(LogTemp, Log, TEXT("BlueprintMCP: Module shut down"));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FBlueprintMCPModule, BlueprintMCP)

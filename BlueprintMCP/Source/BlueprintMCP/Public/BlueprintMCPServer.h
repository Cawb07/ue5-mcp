#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Containers/Ticker.h"

class FBlueprintMCPCommands;

/**
 * Simple TCP-based JSON-RPC server for Blueprint manipulation.
 * Listens on localhost:8765, accepts one client at a time.
 * Uses a raw TCP socket with a simple framing protocol:
 *   4 bytes (little-endian uint32) message length + JSON payload
 */
class FBlueprintMCPServer : public TSharedFromThis<FBlueprintMCPServer>
{
public:
	FBlueprintMCPServer();
	~FBlueprintMCPServer();

	void Start(int32 Port = 8765);
	void Stop();

private:
	/** Called each tick to accept connections and read data */
	bool Tick(float DeltaTime);

	/** Process a complete JSON-RPC message */
	void ProcessMessage(const FString& Message);

	/** Send a JSON response back to the client */
	void SendResponse(TSharedPtr<FJsonObject> Response);

	/** Build a JSON-RPC success response */
	TSharedPtr<FJsonObject> MakeResult(TSharedPtr<FJsonValue> Id, TSharedPtr<FJsonObject> Result);

	/** Build a JSON-RPC error response */
	TSharedPtr<FJsonObject> MakeError(TSharedPtr<FJsonValue> Id, int32 Code, const FString& Message);

	class FSocket* ListenSocket;
	class FSocket* ClientSocket;
	TArray<uint8> ReceiveBuffer;

	FTSTicker::FDelegateHandle TickHandle;
	TSharedPtr<FBlueprintMCPCommands> Commands;
	int32 ServerPort;
};

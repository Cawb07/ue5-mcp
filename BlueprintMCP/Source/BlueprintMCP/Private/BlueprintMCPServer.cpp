#include "BlueprintMCPServer.h"
#include "BlueprintMCPCommands.h"
#include "Sockets.h"
#include "SocketSubsystem.h"
#include "IPAddress.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonWriter.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonValue.h"

FBlueprintMCPServer::FBlueprintMCPServer()
	: ListenSocket(nullptr)
	, ClientSocket(nullptr)
	, ServerPort(8765)
{
	Commands = MakeShared<FBlueprintMCPCommands>();
}

FBlueprintMCPServer::~FBlueprintMCPServer()
{
	Stop();
}

void FBlueprintMCPServer::Start(int32 Port)
{
	ServerPort = Port;

	ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!SocketSubsystem)
	{
		UE_LOG(LogTemp, Error, TEXT("BlueprintMCP: Failed to get socket subsystem"));
		return;
	}

	ListenSocket = SocketSubsystem->CreateSocket(NAME_Stream, TEXT("BlueprintMCP Listen"), false);
	if (!ListenSocket)
	{
		UE_LOG(LogTemp, Error, TEXT("BlueprintMCP: Failed to create listen socket"));
		return;
	}

	ListenSocket->SetReuseAddr(true);
	ListenSocket->SetNonBlocking(true);

	TSharedRef<FInternetAddr> Addr = SocketSubsystem->CreateInternetAddr();
	Addr->SetAnyAddress();
	Addr->SetPort(ServerPort);

	if (!ListenSocket->Bind(*Addr))
	{
		UE_LOG(LogTemp, Error, TEXT("BlueprintMCP: Failed to bind to port %d"), ServerPort);
		SocketSubsystem->DestroySocket(ListenSocket);
		ListenSocket = nullptr;
		return;
	}

	if (!ListenSocket->Listen(1))
	{
		UE_LOG(LogTemp, Error, TEXT("BlueprintMCP: Failed to listen on port %d"), ServerPort);
		SocketSubsystem->DestroySocket(ListenSocket);
		ListenSocket = nullptr;
		return;
	}

	// Register a tick function to poll for connections and data
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateRaw(this, &FBlueprintMCPServer::Tick), 0.01f);

	UE_LOG(LogTemp, Log, TEXT("BlueprintMCP: Server listening on port %d"), ServerPort);
}

void FBlueprintMCPServer::Stop()
{
	if (TickHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
		TickHandle.Reset();
	}

	ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (SocketSubsystem)
	{
		if (ClientSocket)
		{
			ClientSocket->Close();
			SocketSubsystem->DestroySocket(ClientSocket);
			ClientSocket = nullptr;
		}
		if (ListenSocket)
		{
			ListenSocket->Close();
			SocketSubsystem->DestroySocket(ListenSocket);
			ListenSocket = nullptr;
		}
	}

	ReceiveBuffer.Empty();
	UE_LOG(LogTemp, Log, TEXT("BlueprintMCP: Server stopped"));
}

bool FBlueprintMCPServer::Tick(float DeltaTime)
{
	if (!ListenSocket)
	{
		return true;
	}

	// Accept new connections
	bool bHasPendingConnection = false;
	if (ListenSocket->HasPendingConnection(bHasPendingConnection) && bHasPendingConnection)
	{
		TSharedRef<FInternetAddr> RemoteAddr = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->CreateInternetAddr();
		FSocket* NewSocket = ListenSocket->Accept(*RemoteAddr, TEXT("BlueprintMCP Client"));
		if (NewSocket)
		{
			// Close existing client if any
			if (ClientSocket)
			{
				ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(ClientSocket);
				ReceiveBuffer.Empty();
			}
			ClientSocket = NewSocket;
			ClientSocket->SetNonBlocking(true);
			UE_LOG(LogTemp, Log, TEXT("BlueprintMCP: Client connected"));
		}
	}

	// Read data from client
	if (ClientSocket)
	{
		uint32 DataSize = 0;
		while (ClientSocket->HasPendingData(DataSize))
		{
			uint8 TempBuffer[4096];
			int32 BytesRead = 0;
			if (ClientSocket->Recv(TempBuffer, sizeof(TempBuffer), BytesRead))
			{
				ReceiveBuffer.Append(TempBuffer, BytesRead);
			}
			else
			{
				// Connection lost
				UE_LOG(LogTemp, Log, TEXT("BlueprintMCP: Client disconnected"));
				ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(ClientSocket);
				ClientSocket = nullptr;
				ReceiveBuffer.Empty();
				return true;
			}
		}

		// Process complete messages (4-byte length prefix + payload)
		while (ReceiveBuffer.Num() >= 4)
		{
			uint32 MessageLength = 0;
			FMemory::Memcpy(&MessageLength, ReceiveBuffer.GetData(), 4);

			if (MessageLength > 10 * 1024 * 1024) // 10MB sanity check
			{
				UE_LOG(LogTemp, Error, TEXT("BlueprintMCP: Message too large (%u bytes), disconnecting"), MessageLength);
				ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(ClientSocket);
				ClientSocket = nullptr;
				ReceiveBuffer.Empty();
				return true;
			}

			if ((uint32)ReceiveBuffer.Num() < 4 + MessageLength)
			{
				break; // Incomplete message, wait for more data
			}

			// Extract the JSON payload
			FString JsonString;
			FUTF8ToTCHAR Converter((const ANSICHAR*)(ReceiveBuffer.GetData() + 4), MessageLength);
			JsonString = FString(MessageLength, Converter.Get());

			// Remove processed bytes
			ReceiveBuffer.RemoveAt(0, 4 + MessageLength);

			ProcessMessage(JsonString);
		}
	}

	return true; // Keep ticking
}

void FBlueprintMCPServer::ProcessMessage(const FString& Message)
{
	UE_LOG(LogTemp, Verbose, TEXT("BlueprintMCP: Received: %s"), *Message);

	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Message);
	TSharedPtr<FJsonObject> Request;

	if (!FJsonSerializer::Deserialize(Reader, Request) || !Request.IsValid())
	{
		SendResponse(MakeError(nullptr, -32700, TEXT("Parse error")));
		return;
	}

	// Extract JSON-RPC fields
	TSharedPtr<FJsonValue> Id = Request->TryGetField(TEXT("id"));
	FString Method = Request->GetStringField(TEXT("method"));
	TSharedPtr<FJsonObject> Params = Request->GetObjectField(TEXT("params"));

	if (Method.IsEmpty())
	{
		SendResponse(MakeError(Id, -32600, TEXT("Invalid request: missing method")));
		return;
	}

	// Execute command
	TSharedPtr<FJsonObject> Result = Commands->Execute(Method, Params);

	if (!Result.IsValid())
	{
		SendResponse(MakeError(Id, -32601, FString::Printf(TEXT("Unknown method: %s"), *Method)));
		return;
	}

	// Check if result contains an error
	if (Result->HasField(TEXT("error")))
	{
		FString ErrorMsg = Result->GetStringField(TEXT("error"));
		SendResponse(MakeError(Id, -1, ErrorMsg));
	}
	else
	{
		SendResponse(MakeResult(Id, Result));
	}
}

void FBlueprintMCPServer::SendResponse(TSharedPtr<FJsonObject> Response)
{
	if (!ClientSocket)
	{
		return;
	}

	FString ResponseString;
	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&ResponseString);
	FJsonSerializer::Serialize(Response.ToSharedRef(), Writer);

	FTCHARToUTF8 Converter(*ResponseString);
	int32 PayloadSize = Converter.Length();

	// Send length prefix + payload
	uint32 Length = (uint32)PayloadSize;
	int32 BytesSent = 0;
	ClientSocket->Send((const uint8*)&Length, 4, BytesSent);
	ClientSocket->Send((const uint8*)Converter.Get(), PayloadSize, BytesSent);

	UE_LOG(LogTemp, Verbose, TEXT("BlueprintMCP: Sent: %s"), *ResponseString);
}

TSharedPtr<FJsonObject> FBlueprintMCPServer::MakeResult(TSharedPtr<FJsonValue> Id, TSharedPtr<FJsonObject> Result)
{
	TSharedPtr<FJsonObject> Response = MakeShared<FJsonObject>();
	Response->SetStringField(TEXT("jsonrpc"), TEXT("2.0"));
	if (Id.IsValid())
	{
		Response->SetField(TEXT("id"), Id);
	}
	Response->SetObjectField(TEXT("result"), Result);
	return Response;
}

TSharedPtr<FJsonObject> FBlueprintMCPServer::MakeError(TSharedPtr<FJsonValue> Id, int32 Code, const FString& Message)
{
	TSharedPtr<FJsonObject> Error = MakeShared<FJsonObject>();
	Error->SetNumberField(TEXT("code"), Code);
	Error->SetStringField(TEXT("message"), Message);

	TSharedPtr<FJsonObject> Response = MakeShared<FJsonObject>();
	Response->SetStringField(TEXT("jsonrpc"), TEXT("2.0"));
	if (Id.IsValid())
	{
		Response->SetField(TEXT("id"), Id);
	}
	Response->SetObjectField(TEXT("error"), Error);
	return Response;
}

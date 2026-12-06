#pragma once

#include "Core/Types.h"
#include "Core/EngineString.h"
#include "Containers/Array.h"
#include "Network/LanProtocol.h"
#include "Network/LanNetConnection.h"

struct _ENetHost;
struct _ENetPeer;
typedef struct _ENetHost ENetHost;
typedef struct _ENetPeer ENetPeer;

class UWorld;
class AActor;
struct FFunction;

// ENet 기반 LAN 리슨 서버와 클라이언트 연결 드라이버
class FLanNetDriver
{
public:
	FLanNetDriver();
	~FLanNetDriver();
	static bool AcquireENetRuntime();
	static void ReleaseENetRuntime();

	bool InitListen(uint16 Port);
	bool InitClient(const FString& HostAddress, uint16 Port);
	void TickDispatch();
	void CaptureWorldState(float DeltaTime);
	void TickFlush();
	void Shutdown();
	void PrepareWorldTravel();
	void RestoreConnectionsAfterWorldTravel();
	bool SendClientInputCommand(const FLanPlayerInputCommand& Command, bool bReliable);
	bool SendClientWorldReady();
	bool SendActorRpc(AActor* Actor, const FFunction& Function, const TArray<FScriptValue>& Args);
	void HandleServerActorRpc(FLanNetConnection* Connection, const FLanActorRpc& Rpc);
	void HandleClientWorldReady(FLanNetConnection* Connection, const FString& ClientMapId);
	void FlushPendingActorRpcs();

	void SetWorld(UWorld* InWorld) { World = InWorld; }
	UWorld* GetWorld() const { return World; }

	void SetMapIdentifier(const FString& InMapId);
	const FString& GetMapIdentifier() const { return MapIdentifier; }

	bool IsActive() const { return Host != nullptr; }
	bool IsListenServer() const { return Host != nullptr && bIsListenServer; }
	bool IsClient() const { return Host != nullptr && bIsClient; }
	uint16 GetPort() const { return ActivePort; }
	uint32 GetLocalClientPlayerId() const { return LocalClientPlayerId; }

	void HandleLoginRequest(FLanNetConnection* Connection, const FLanLoginRequest& Request);

	void BroadcastReliable(const TArray<uint8>& Message, const FLanNetConnection* ExcludeConnection = nullptr);
	void BroadcastUnreliable(const TArray<uint8>& Message, const FLanNetConnection* ExcludeConnection = nullptr);

	int32 GetConnectionCount() const { return Connections.Num(); }
	FLanNetConnection* FindConnectionByController(const APlayerController* Controller) const;

private:

	void HandleServerConnect(ENetPeer* Peer);
	void HandleServerReceive(ENetPeer* Peer, const uint8* Data, size_t Size);
	void HandleServerDisconnect(ENetPeer* Peer);

	void HandleClientConnect(ENetPeer* Peer);
	void HandleClientReceive(const uint8* Data, size_t Size);
	void HandleClientActorRpc(const FLanActorRpc& Rpc);
	void HandleClientDisconnect();

	void RemoveConnection(FLanNetConnection* Connection);

	ENetHost* Host = nullptr;
	ENetPeer* ServerPeer = nullptr;
	UWorld* World = nullptr;
	FString MapIdentifier;
	uint16 ActivePort = 0;
	uint32 NextConnectionId = 1;
	uint32 LocalClientPlayerId = LanInvalidPlayerId;
	bool bIsListenServer = false;
	bool bIsClient = false;
	bool bENetAcquired = false;
	bool bClientConnected = false;
	float EscapeStateTimeLeft = 0.0f;

	TArray<TUniquePtr<FLanNetConnection>> Connections;
	struct FPendingActorRpc { bool bReliable; TArray<uint8> Packet; uint32 OwnerPlayerId; bool bMulticast; };
	TArray<FPendingActorRpc> PendingActorRpcs;
	TArray<TArray<uint8>> DeferredTravelPackets;
	bool bDeferringTravelSnapshot = false;
};

#include "EnginePCH.h"
#include "Game/EscapeNetwork.h"
#include "Network/LanNetDriver.h"
#include "Network/ReplicationManager.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "GameFramework/GameMode.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Actor.h"

#include <enet/enet.h>

namespace
{
	int32 GENetRuntimeRefCount = 0;
}

FLanNetDriver::FLanNetDriver() = default;

FLanNetDriver::~FLanNetDriver()
{
	Shutdown();
}

namespace
{
	// 맵 이동은 로딩 동안 패킷을 못 받는다. ENet 기본값(최대 30초)이면 느린 PC나 Debug 빌드가
	// 다음 맵을 읽는 사이 연결이 끊겨 메인 메뉴로 돌아간다. UE의 ConnectionTimeout처럼 넉넉히 준다
	void ExtendPeerTimeout(ENetPeer* Peer)
	{
		if (Peer) enet_peer_timeout(Peer, 32, 60000, 120000);
	}
}

bool FLanNetDriver::AcquireENetRuntime()
{
	if (GENetRuntimeRefCount == 0)
	{
		if (enet_initialize() != 0)
		{
			KRS_LOG(Error, "[LanNet] Failed to initialize ENet runtime");
			return false;
		}
	}
	++GENetRuntimeRefCount;
	return true;
}

void FLanNetDriver::ReleaseENetRuntime()
{
	if (GENetRuntimeRefCount <= 0)
	{
		return;
	}
	--GENetRuntimeRefCount;
	if (GENetRuntimeRefCount == 0)
	{
		enet_deinitialize();
	}
}

void FLanNetDriver::SetMapIdentifier(const FString& InMapId)
{
	MapIdentifier = LanProtocol::NormalizeMapIdentifier(InMapId);
}

bool FLanNetDriver::InitListen(uint16 Port)
{
	Shutdown();

	if (Port == 0)
	{
		KRS_LOG(Error, "[LanNet] Invalid listen port");
		return false;
	}

	if (!AcquireENetRuntime())
	{
		return false;
	}
	bENetAcquired = true;

	ENetAddress Address{};
	Address.host = ENET_HOST_ANY;
	Address.port = Port;

	// 호스트 외 원격 피어 한도를 제한한다
	Host = enet_host_create(
		&Address,
		static_cast<size_t>(LanMaxRemotePeers),
		LanChannelCount,
		0,
		0);
	if (!Host)
	{
		KRS_LOG(Error, "[LanNet] Failed to bind ENet listen host on port {}", Port);
		Shutdown();
		return false;
	}

	ActivePort = Port;
	bIsListenServer = true;
	bIsClient = false;
	KRS_LOG(Info, "[LanNet] Listen server started on port {} (max remote peers: {})", Port, LanMaxRemotePeers);
	return true;
}

bool FLanNetDriver::InitClient(const FString& HostAddress, uint16 Port)
{
	Shutdown();

	if (HostAddress.empty() || Port == 0)
	{
		KRS_LOG(Error, "[LanNet] Invalid client target address or port");
		return false;
	}

	if (!AcquireENetRuntime())
	{
		return false;
	}
	bENetAcquired = true;

	Host = enet_host_create(nullptr, 1, LanChannelCount, 0, 0);
	if (!Host)
	{
		KRS_LOG(Error, "[LanNet] Failed to create ENet client host");
		Shutdown();
		return false;
	}

	ENetAddress Address{};
	if (enet_address_set_host(&Address, HostAddress.c_str()) != 0)
	{
		KRS_LOG(Error, "[LanNet] Failed to resolve host address: {}", HostAddress);
		Shutdown();
		return false;
	}
	Address.port = Port;

	ServerPeer = enet_host_connect(Host, &Address, LanChannelCount, 0);
	if (!ServerPeer)
	{
		KRS_LOG(Error, "[LanNet] Failed to create ENet peer for {}:{}", HostAddress, Port);
		Shutdown();
		return false;
	}

	ActivePort = Port;
	bIsListenServer = false;
	bIsClient = true;
	bClientConnected = false;
	LocalClientPlayerId = LanInvalidPlayerId;
	KRS_LOG(Info, "[LanNet] Connecting to listen server {}:{}", HostAddress, Port);
	return true;
}

void FLanNetDriver::TickDispatch()
{
	if (!Host)
	{
		return;
	}

	ENetEvent Event{};
	int ServiceResult = 0;
	while ((ServiceResult = enet_host_service(Host, &Event, 0)) > 0)
	{
		if (bIsListenServer)
		{
			switch (Event.type)
			{
			case ENET_EVENT_TYPE_CONNECT:
				ExtendPeerTimeout(Event.peer);
				HandleServerConnect(Event.peer);
				break;
			case ENET_EVENT_TYPE_RECEIVE:
				if (Event.packet)
				{
					HandleServerReceive(Event.peer, Event.packet->data, Event.packet->dataLength);
					enet_packet_destroy(Event.packet);
				}
				break;
			case ENET_EVENT_TYPE_DISCONNECT:
				HandleServerDisconnect(Event.peer);
				break;
			default:
				break;
			}
		}
		else if (bIsClient)
		{
			switch (Event.type)
			{
			case ENET_EVENT_TYPE_CONNECT:
				ExtendPeerTimeout(Event.peer);
				HandleClientConnect(Event.peer);
				break;
			case ENET_EVENT_TYPE_RECEIVE:
				if (Event.packet)
				{
					HandleClientReceive(Event.packet->data, Event.packet->dataLength);
					enet_packet_destroy(Event.packet);
				}
				break;
			case ENET_EVENT_TYPE_DISCONNECT:
				HandleClientDisconnect();
				break;
			default:
				break;
			}
		}
	}
	if (ServiceResult < 0) KRS_LOG(Error, "[LanNet] ENet host service failed. WSA={}", WSAGetLastError());
}

void FLanNetDriver::CaptureWorldState(float DeltaTime)
{
	if (!IsListenServer() || !World)
	{
		return;
	}

	if (FReplicationManager* ReplicationManager = World->GetReplicationManager())
	{
		ReplicationManager->CaptureTransforms();
		ReplicationManager->CaptureReplicatedProperties();
		ReplicationManager->CaptureReplicatedComponentProperties();
		ReplicationManager->CaptureStatusEffectStates();
		ReplicationManager->CaptureAnimationStates(DeltaTime);
		ReplicationManager->CaptureClothStates(DeltaTime);
	}
	EscapeStateTimeLeft -= DeltaTime;
}

void FLanNetDriver::TickFlush()
{
	if (!Host)
	{
		return;
	}

	if (bIsListenServer && World)
	{
		if (FReplicationManager* ReplicationManager = World->GetReplicationManager())
		{
			ReplicationManager->FlushServerEvents(this);
		}
		else FlushPendingActorRpcs();

		if (EscapeStateTimeLeft <= 0.0f)
		{
			EscapeNetwork::SendState(*this);
			EscapeStateTimeLeft = 1.0f / 15.0f;
		}
	}

	enet_host_flush(Host);
}

void FLanNetDriver::FlushPendingActorRpcs()
{
	for (const FPendingActorRpc& Rpc : PendingActorRpcs)
	{
		for (const TUniquePtr<FLanNetConnection>& Connection : Connections)
		{
			if (!Connection || !Connection->IsLoggedIn() || (!Rpc.bMulticast && Connection->GetPlayerId() != Rpc.OwnerPlayerId)) continue;
			if (Rpc.bReliable) Connection->SendReliable(Rpc.Packet);
			else Connection->SendUnreliable(Rpc.Packet);
		}
	}
	PendingActorRpcs.Reset();
}

bool FLanNetDriver::SendActorRpc(AActor* Actor, const FFunction& Function, const TArray<FScriptValue>& Args)
{
	if (!World || !Actor || Actor->GetWorld() != World || !Actor->GetIsReplicated() || Actor->GetNetActorId() == LanInvalidActorId ||
		Args.Num() != Function.ParamTypes.Num()) return false;
	for (int32 Index = 0; Index < Args.Num(); ++Index)
	{
		if (GetScriptValueType(Args[Index]) != Function.ParamTypes[Index]) return false;
	}
	FLanActorRpc Rpc;
	Rpc.NetActorId = Actor->GetNetActorId();
	Rpc.FunctionName = Function.Name;
	Rpc.Args = Args;
	TArray<uint8> Packet;
	if (!LanProtocol::BuildActorRpcPacket(Rpc, Packet)) return false;
	const bool bReliable = Function.HasAnyFlags(FUNC_NetReliable);
	if (IsClient())
	{
		if (!Function.HasAnyFlags(FUNC_NetServer) || LocalClientPlayerId == LanInvalidPlayerId || Actor->GetNetOwnerPlayerId() != LocalClientPlayerId ||
			!bClientConnected || !ServerPeer) return false;
		ENetPacket* NetPacket = enet_packet_create(Packet.GetData(), Packet.size(), bReliable ? ENET_PACKET_FLAG_RELIABLE : 0);
		if (!NetPacket) return false;
		if (enet_peer_send(ServerPeer, bReliable ? LanChannelReliable : LanChannelUnreliable, NetPacket) == 0) return true;
		enet_packet_destroy(NetPacket);
		return false;
	}
	if (!IsListenServer() || Function.HasAnyFlags(FUNC_NetServer))
	{
		if (!IsListenServer()) return false;
		FScriptValue Return;
		FString Error;
		return Function.HasAnyFlags(FUNC_NetServer) && Function.Invoke(Actor, Args, Return, Error);
	}
	if (Function.HasAnyFlags(FUNC_NetClient))
	{
		const uint32 OwnerId = Actor->GetNetOwnerPlayerId();
		if (OwnerId == LanInvalidPlayerId) return false;
		for (const TUniquePtr<FLanNetConnection>& Connection : Connections)
		{
			if (Connection && Connection->IsLoggedIn() && Connection->GetPlayerId() == OwnerId)
			{
				PendingActorRpcs.Add({ bReliable, Packet, OwnerId, false });
				return true;
			}
		}
		if (!World->GetPlayerController() || World->GetPlayerController()->GetNetPlayerId() != OwnerId) return false;
	}
	if (Function.HasAnyFlags(FUNC_NetMulticast))
	{
		PendingActorRpcs.Add({ bReliable, Packet, LanInvalidPlayerId, true });
	}
	FScriptValue Return;
	FString Error;
	return Function.Invoke(Actor, Args, Return, Error);
}

void FLanNetDriver::HandleServerActorRpc(FLanNetConnection* Connection, const FLanActorRpc& Rpc)
{
	if (!Connection || !Connection->IsLoggedIn() || !World) return;
	FReplicationManager* Manager = World->GetReplicationManager();
	AActor* Actor = Manager ? Manager->FindActorByNetId(Rpc.NetActorId) : nullptr;
	if (!Actor || !FReplicationManager::IsReplicableActor(Actor) ||
		Actor->GetNetOwnerPlayerId() != Connection->GetPlayerId()) return;
	const FFunction* Function = Actor->GetClass()->FindFunction(Rpc.FunctionName);
	if (!Function || !Function->HasAnyFlags(FUNC_NetServer)) return;
	FScriptValue Return;
	FString Error;
	Function->Invoke(Actor, Rpc.Args, Return, Error);
}

bool FLanNetDriver::SendClientWorldReady()
{
	if (!IsClient() || !bClientConnected || !ServerPeer || LocalClientPlayerId == LanInvalidPlayerId)
	{
		return false;
	}
	TArray<uint8> Packet;
	if (!LanProtocol::BuildClientWorldReadyPacket(LocalClientPlayerId, MapIdentifier, Packet))
	{
		return false;
	}
	ENetPacket* NetPacket = enet_packet_create(Packet.GetData(), Packet.size(), ENET_PACKET_FLAG_RELIABLE);
	if (!NetPacket)
	{
		return false;
	}
	if (enet_peer_send(ServerPeer, LanChannelReliable, NetPacket) != 0)
	{
		enet_packet_destroy(NetPacket);
		return false;
	}
	return true;
}

void FLanNetDriver::HandleClientWorldReady(FLanNetConnection* Connection, const FString& ClientMapId)
{
	if (!IsListenServer() || !Connection || !Connection->IsLoggedIn() || !World || !GEngine)
	{
		return;
	}
	FWorldContext* Context = GEngine->GetWorldContextFromWorld(World);
	if (Context && Context->OwningGameInstance)
	{
		Context->OwningGameInstance->OnClientWorldReady(Connection->GetPlayerId(), ClientMapId);
	}
}

void FLanNetDriver::HandleClientActorRpc(const FLanActorRpc& Rpc)
{
	FReplicationManager* Manager = World ? World->GetReplicationManager() : nullptr;
	AActor* Actor = Manager ? Manager->FindActorByNetId(Rpc.NetActorId) : nullptr;
	if (!Actor || !Actor->GetIsReplicated()) return;
	const FFunction* Function = Actor->GetClass()->FindFunction(Rpc.FunctionName);
	if (!Function || !(Function->Flags & (FUNC_NetClient | FUNC_NetMulticast)) ||
		(Function->HasAnyFlags(FUNC_NetClient) && Actor->GetNetOwnerPlayerId() != LocalClientPlayerId)) return;
	FScriptValue Return;
	FString Error;
	Function->Invoke(Actor, Rpc.Args, Return, Error);
}

bool FLanNetDriver::SendClientInputCommand(const FLanPlayerInputCommand& Command, bool bReliable)
{
	if (!IsClient() || !bClientConnected || !ServerPeer)
	{
		return false;
	}

	TArray<uint8> InputPacket;
	if (!LanProtocol::BuildPlayerInputPacket(Command, InputPacket))
	{
		return false;
	}

	ENetPacket* Packet = enet_packet_create(
		InputPacket.GetData(),
		InputPacket.size(),
		bReliable ? ENET_PACKET_FLAG_RELIABLE : 0);
	if (!Packet)
	{
		return false;
	}

	if (enet_peer_send(ServerPeer, bReliable ? LanChannelReliable : LanChannelUnreliable, Packet) != 0)
	{
		enet_packet_destroy(Packet);
		return false;
	}
	return true;
}

void FLanNetDriver::Shutdown()
{
	if (Host)
	{
		if (bIsListenServer)
		{
			for (int32 Index = 0; Index < Connections.Num(); ++Index)
			{
				if (Connections[Index])
				{
					Connections[Index]->DisconnectNow(0);
				}
			}
		}
		else if (bIsClient && ServerPeer)
		{
			enet_peer_disconnect_now(ServerPeer, 0);
			ServerPeer = nullptr;
		}

		enet_host_flush(Host);
		enet_host_destroy(Host);
		Host = nullptr;
	}

	Connections.Empty();
	PendingActorRpcs.Reset();
	DeferredTravelPackets.Reset();
	bDeferringTravelSnapshot = false;
	ServerPeer = nullptr;
	ActivePort = 0;
	LocalClientPlayerId = LanInvalidPlayerId;
	bIsListenServer = false;
	bIsClient = false;
	bClientConnected = false;

	if (bENetAcquired)
	{
		bENetAcquired = false;
		ReleaseENetRuntime();
	}
}

void FLanNetDriver::PrepareWorldTravel()
{
	PendingActorRpcs.Reset();
	if (bIsListenServer)
		for (auto& Connection : Connections)
			if (Connection) Connection->SetOwningController(nullptr);
	World = nullptr;
}

void FLanNetDriver::RestoreConnectionsAfterWorldTravel()
{
	if (bIsClient)
	{
		if (World && World->GetPlayerController())
			World->GetPlayerController()->SetNetPlayerId(LocalClientPlayerId);
		if (World && World->GetReplicationManager())
			World->GetReplicationManager()->SetLocalClientPlayerId(LocalClientPlayerId);
		bDeferringTravelSnapshot = false;
		TArray<TArray<uint8>> Packets = std::move(DeferredTravelPackets);
		for (const TArray<uint8>& Packet : Packets)
			HandleClientReceive(Packet.GetData(), Packet.Num());
		return;
	}
	if (!bIsListenServer || !World || !World->GetGameMode()) return;
	for (auto& Connection : Connections)
	{
		if (!Connection || !Connection->IsLoggedIn() || !Connection->IsConnected()) continue;
		APlayerController* Controller = World->GetGameMode()->RestorePlayerForTravel(Connection.get());
		if (!Controller) continue;
		if (FReplicationManager* Manager = World->GetReplicationManager())
			Manager->BuildInitialState(Connection.get());
	}
}

void FLanNetDriver::HandleLoginRequest(FLanNetConnection* Connection, const FLanLoginRequest& Request)
{
	if (!Connection || !IsListenServer())
	{
		return;
	}

	AGameMode* GameMode = World ? World->GetGameMode() : nullptr;
	if (!GameMode)
	{
		FLanLoginResult RejectResult;
		RejectResult.bApproved = false;
		RejectResult.Reason = ELanLoginRejectReason::NotListening;
		RejectResult.ReasonText = "Server GameMode is not ready";
		TArray<uint8> RejectPacket;
		if (LanProtocol::BuildLoginRejectPacket(RejectResult, RejectPacket))
		{
			Connection->SendReliable(RejectPacket);
		}
		Connection->DisconnectLater(static_cast<uint32>(RejectResult.Reason));
		return;
	}

	const FLanLoginResult LoginResult = GameMode->PreLogin(Request);
	if (!LoginResult.bApproved)
	{
		KRS_LOG(Warning, "[LanNet] Login rejected for connection {}: {}",
			Connection->GetConnectionId(), LoginResult.ReasonText);
		TArray<uint8> RejectPacket;
		if (LanProtocol::BuildLoginRejectPacket(LoginResult, RejectPacket))
		{
			Connection->SendReliable(RejectPacket);
		}
		Connection->DisconnectLater(static_cast<uint32>(LoginResult.Reason));
		return;
	}

	AGameSession* Session = GameMode->GetGameSession();
	if (Session)
	{
		Session->BeginPendingLogin(Connection);
	}
	Connection->SetPendingLogin(true);

	APlayerController* NewController = GameMode->Login(Connection);
	Connection->SetPendingLogin(false);
	if (Session)
	{
		Session->EndPendingLogin(Connection);
	}

	if (!NewController)
	{
		FLanLoginResult RejectResult;
		RejectResult.bApproved = false;
		RejectResult.Reason = ELanLoginRejectReason::ServerFull;
		RejectResult.ReasonText = "Failed to assign player slot";
		TArray<uint8> RejectPacket;
		if (LanProtocol::BuildLoginRejectPacket(RejectResult, RejectPacket))
		{
			Connection->SendReliable(RejectPacket);
		}
		Connection->DisconnectLater(static_cast<uint32>(RejectResult.Reason));
		return;
	}

	Connection->SetLoggedIn(true);
	GameMode->PostLogin(NewController);
}

void FLanNetDriver::BroadcastReliable(const TArray<uint8>& Message, const FLanNetConnection* ExcludeConnection)
{
	for (int32 Index = 0; Index < Connections.Num(); ++Index)
	{
		FLanNetConnection* Connection = Connections[Index].get();
		if (!Connection || Connection == ExcludeConnection || !Connection->IsLoggedIn())
		{
			continue;
		}
		Connection->SendReliable(Message);
	}
}

void FLanNetDriver::BroadcastUnreliable(const TArray<uint8>& Message, const FLanNetConnection* ExcludeConnection)
{
	for (int32 Index = 0; Index < Connections.Num(); ++Index)
	{
		FLanNetConnection* Connection = Connections[Index].get();
		if (!Connection || Connection == ExcludeConnection || !Connection->IsLoggedIn())
		{
			continue;
		}
		Connection->SendUnreliable(Message);
	}
}

FLanNetConnection* FLanNetDriver::FindConnectionByController(const APlayerController* Controller) const
{
	if (!Controller)
	{
		return nullptr;
	}

	for (int32 Index = 0; Index < Connections.Num(); ++Index)
	{
		FLanNetConnection* Connection = Connections[Index].get();
		if (Connection && Connection->GetOwningController() == Controller)
		{
			return Connection;
		}
	}
	return nullptr;
}

void FLanNetDriver::HandleServerConnect(ENetPeer* Peer)
{
	if (!Peer)
	{
		return;
	}

	TUniquePtr<FLanNetConnection> Connection = MakeUnique<FLanNetConnection>(this, NextConnectionId++);
	Connection->HandleConnect(Peer);
	const uint32 Id = Connection->GetConnectionId();
	Connections.Add(std::move(Connection));
	KRS_LOG(Info, "[LanNet] Peer connected (connection {})", Id);
}

void FLanNetDriver::HandleServerReceive(ENetPeer* Peer, const uint8* Data, size_t Size)
{
	if (!Peer || !Peer->data)
	{
		return;
	}

	FLanNetConnection* Connection = static_cast<FLanNetConnection*>(Peer->data);
	Connection->HandlePacket(Data, Size);
}

void FLanNetDriver::HandleServerDisconnect(ENetPeer* Peer)
{
	if (!Peer)
	{
		return;
	}

	FLanNetConnection* Connection = static_cast<FLanNetConnection*>(Peer->data);
	if (!Connection)
	{
		return;
	}

	const uint32 ConnectionId = Connection->GetConnectionId();
	APlayerController* Controller = Connection->GetOwningController();

	AGameMode* GameMode = World ? World->GetGameMode() : nullptr;
	if (GameMode)
	{
		if (AGameSession* Session = GameMode->GetGameSession())
		{
			Session->EndPendingLogin(Connection);
		}

		if (Controller)
		{
			GameMode->Logout(Controller);
		}
		else if (AGameSession* Session = GameMode->GetGameSession())
		{
			Session->UnregisterPlayer(Connection);
		}
	}

	Connection->DetachPeer();
	RemoveConnection(Connection);
	KRS_LOG(Info, "[LanNet] Peer disconnected (connection {})", ConnectionId);
}

void FLanNetDriver::HandleClientConnect(ENetPeer* Peer)
{
	bClientConnected = true;
	ServerPeer = Peer;

	FLanLoginRequest Request;
	Request.ProtocolVersion = LanProtocolVersion;
	Request.MapId = MapIdentifier;
	Request.PlayerName = "Client";

	TArray<uint8> LoginPacket;
	bool bLoginSent = false;
	if (LanProtocol::BuildLoginRequestPacket(Request, LoginPacket) && ServerPeer)
	{
		ENetPacket* Packet = enet_packet_create(
			LoginPacket.GetData(),
			LoginPacket.size(),
			ENET_PACKET_FLAG_RELIABLE);
		if (Packet && enet_peer_send(ServerPeer, LanChannelReliable, Packet) != 0)
		{
			enet_packet_destroy(Packet);
		}
		else bLoginSent = Packet != nullptr;
	}
	if (bLoginSent) KRS_LOG(Info, "[LanNet] Connected to listen server, login request sent (map: {})", MapIdentifier);
	else KRS_LOG(Error, "[LanNet] Connected to listen server but login request send failed (map: {})", MapIdentifier);
}

void FLanNetDriver::HandleClientReceive(const uint8* Data, size_t Size)
{
	if (!Data || Size < static_cast<size_t>(LanPacketHeaderSize))
	{
		return;
	}

	FLanPacketReader Reader(Data, Size);
	FLanPacketHeader Header;
	if (!LanProtocol::ReadPacketHeader(Reader, Header))
	{
		return;
	}

	if (Header.MessageType == ELanMessageType::LoginReject)
	{
		FLanLoginResult RejectResult;
		if (LanProtocol::ParseLoginRejectPayload(Reader, RejectResult))
		{
			KRS_LOG(Warning, "[LanNet] Login rejected by server: {}", RejectResult.ReasonText);
		}
		return;
	}

	if (Header.ProtocolVersion != LanProtocolVersion)
	{
		KRS_LOG(Warning, "[LanNet] Client dropped packet with mismatched protocol version {}",
			Header.ProtocolVersion);
		return;
	}
	FWorldContext* Context = World && GEngine ? GEngine->GetWorldContextFromWorld(World) : nullptr;
	if (Context && !Context->TravelURL.empty() && Header.MessageType != ELanMessageType::ActorRpc)
	{
		if (Header.MessageType == ELanMessageType::InitialStateBegin)
			bDeferringTravelSnapshot = true;
		if (bDeferringTravelSnapshot)
		{
			TArray<uint8> Packet;
			Packet.SetNum(static_cast<int32>(Size));
			std::memcpy(Packet.GetData(), Data, Size);
			DeferredTravelPackets.Add(std::move(Packet));
		}
		return;
	}

	FReplicationManager* ReplicationManager = World ? World->GetReplicationManager() : nullptr;

	if (Header.MessageType == ELanMessageType::LoginAccept)
	{
		uint32 AssignedId = LanInvalidPlayerId;
		FString AcceptedMap;
		if (LanProtocol::ParseLoginAcceptPayload(Reader, Header, AssignedId, AcceptedMap))
		{
			LocalClientPlayerId = AssignedId;
			if (World && World->GetPlayerController())
			{
				World->GetPlayerController()->SetNetPlayerId(AssignedId);
			}
			if (ReplicationManager)
			{
				ReplicationManager->SetLocalClientPlayerId(AssignedId);
			}
			KRS_LOG(Info, "[LanNet] Login accepted by server (playerId={}, map={})", AssignedId, AcceptedMap);
		}
		return;
	}

	if (!ReplicationManager)
	{
		return;
	}

	switch (Header.MessageType)
	{
	case ELanMessageType::EscapeState:
	case ELanMessageType::EscapeEffect:
	case ELanMessageType::RagdollPose:
		EscapeNetwork::Receive(*World, Header.MessageType, Reader);
		break;
	case ELanMessageType::InitialStateBegin:
		{
			uint32 SnapshotSeq = 0;
			if (LanProtocol::ParseInitialStateMarkerPayload(Reader, Header, SnapshotSeq))
			{
				ReplicationManager->ApplyInitialStateBegin(SnapshotSeq);
			}
		}
		break;
	case ELanMessageType::InitialStateEnd:
		{
			uint32 SnapshotSeq = 0;
			if (LanProtocol::ParseInitialStateMarkerPayload(Reader, Header, SnapshotSeq))
			{
				ReplicationManager->ApplyInitialStateEnd(SnapshotSeq);
				// 초기 복제 상태 반영이 끝났으므로 서버에 맵 진입 완료를 알린다
				SendClientWorldReady();
			}
		}
		break;
	case ELanMessageType::ActorSpawn:
		{
			FLanActorSpawnInfo SpawnInfo;
			if (LanProtocol::ParseActorSpawnPayload(Reader, SpawnInfo))
			{
				ReplicationManager->ApplySpawn(SpawnInfo);
			}
		}
		break;
	case ELanMessageType::ActorDestroy:
		{
			uint32 NetActorId = LanInvalidActorId;
			if (LanProtocol::ParseActorDestroyPayload(Reader, NetActorId))
			{
				ReplicationManager->ApplyDestroy(NetActorId);
			}
		}
		break;
	case ELanMessageType::ActorStopReplication:
		{
			FLanActorStopReplication StopInfo;
			if (LanProtocol::ParseActorStopReplicationPayload(Reader, StopInfo))
			{
				ReplicationManager->ApplyStopReplication(StopInfo);
			}
		}
		break;
	case ELanMessageType::ActorTransformSnapshot:
		{
			FLanActorTransformSnapshot Snapshot;
			if (LanProtocol::ParseActorTransformSnapshotPayload(Reader, Header, Snapshot))
			{
				ReplicationManager->ApplyTransformSnapshot(Snapshot);
			}
		}
		break;
	case ELanMessageType::ActorAnimEvent:
	case ELanMessageType::ActorAnimSnapshot:
		{
			FLanAnimState AnimState;
			if (LanProtocol::ParseActorAnimPayload(Reader, Header, AnimState))
			{
				const bool bReliableEvent = (Header.MessageType == ELanMessageType::ActorAnimEvent);
				ReplicationManager->ApplyAnimationState(AnimState, bReliableEvent);
			}
		}
		break;
	case ELanMessageType::ActorClothChunk:
		{
			FLanClothChunk ClothChunk;
			if (LanProtocol::ParseActorClothChunkPayload(Reader, Header, ClothChunk))
			{
				ReplicationManager->ApplyClothChunk(ClothChunk);
			}
		}
		break;
	case ELanMessageType::ActorRpc:
		{
			FLanActorRpc Rpc;
			if (LanProtocol::ParseActorRpcPayload(Reader, Rpc))
			{
				HandleClientActorRpc(Rpc);
			}
		}
		break;
	case ELanMessageType::ActorProperty:
		{
			FLanActorPropertyUpdate Update;
			if (LanProtocol::ParseActorPropertyPayload(Reader, Update))
			{
				ReplicationManager->ApplyPropertyUpdate(Update);
			}
		}
		break;
	case ELanMessageType::ComponentProperty:
		{
			FLanComponentPropertyUpdate Update;
			if (LanProtocol::ParseComponentPropertyPayload(Reader, Update))
			{
				ReplicationManager->ApplyComponentPropertyUpdate(Update);
			}
		}
		break;
	case ELanMessageType::ComponentStatusEffects:
		{
			FLanComponentStatusEffectUpdate Update;
			if (LanProtocol::ParseComponentStatusEffectPayload(Reader, Update))
			{
				ReplicationManager->ApplyComponentStatusEffectUpdate(Update);
			}
		}
		break;
	default:
		break;
	}
}

void FLanNetDriver::HandleClientDisconnect()
{
	bClientConnected = false;
	ServerPeer = nullptr;
	LocalClientPlayerId = LanInvalidPlayerId;
	if (World)
	{
		if (World->GetPlayerController())
		{
			World->GetPlayerController()->SetNetPlayerId(LanInvalidPlayerId);
		}
		World->BindClientOwnedPawn(nullptr);
	}
	KRS_LOG(Info, "[LanNet] Disconnected from listen server");
}

void FLanNetDriver::RemoveConnection(FLanNetConnection* Connection)
{
	for (int32 Index = 0; Index < Connections.Num(); ++Index)
	{
		if (Connections[Index].get() == Connection)
		{
			Connections.RemoveAt(static_cast<uint32>(Index));
			return;
		}
	}
}

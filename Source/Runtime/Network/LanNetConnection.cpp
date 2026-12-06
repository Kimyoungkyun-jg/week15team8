#include "EnginePCH.h"
#include "Network/LanNetConnection.h"
#include "Network/LanNetDriver.h"
#include "GameFramework/PlayerController.h"

#include <enet/enet.h>

FLanNetConnection::FLanNetConnection(FLanNetDriver* InOwnerDriver, uint32 InConnectionId)
	: OwnerDriver(InOwnerDriver)
	, ConnectionId(InConnectionId)
{
}

FLanNetConnection::~FLanNetConnection()
{
	DetachPeer();
}

void FLanNetConnection::HandleConnect(ENetPeer* InPeer)
{
	// 연결 시점에는 피어만 연결 객체에 묶고 폰은 생성하지 않는다
	Peer = InPeer;
	bConnected = (Peer != nullptr);
	bLoggedIn = false;
	bPendingLogin = false;
	PlayerSlot = INDEX_NONE;
	PlayerId = LanInvalidPlayerId;
	OwningController = nullptr;

	if (Peer)
	{
		Peer->data = this;
	}
}

void FLanNetConnection::HandlePacket(const uint8* Data, size_t Size)
{
	if (!Data || Size < static_cast<size_t>(LanPacketHeaderSize))
	{
		return;
	}

	FLanPacketReader Reader(Data, Size);
	FLanPacketHeader Header;
	if (!LanProtocol::ReadPacketHeader(Reader, Header))
	{
		KRS_LOG(Warning, "[LanNet] Dropped malformed packet on connection {}", ConnectionId);
		return;
	}

	// 서버는 입장 요청, 이동 입력, 소유 액터의 Server RPC를 처리한다
	if (Header.MessageType == ELanMessageType::LoginRequest)
	{
		if (bLoggedIn || bPendingLogin)
		{
			return;
		}

		FLanLoginRequest Request;
		if (!LanProtocol::ParseLoginRequestPayload(Reader, Header, Request))
		{
			FLanLoginResult RejectResult;
			RejectResult.bApproved = false;
			RejectResult.Reason = ELanLoginRejectReason::InvalidRequest;
			RejectResult.ReasonText = "Invalid login request packet";
			TArray<uint8> RejectPacket;
			if (LanProtocol::BuildLoginRejectPacket(RejectResult, RejectPacket))
			{
				SendReliable(RejectPacket);
			}
			DisconnectLater(static_cast<uint32>(RejectResult.Reason));
			return;
		}

		if (OwnerDriver)
		{
			OwnerDriver->HandleLoginRequest(this, Request);
		}
		return;
	}

	if (Header.ProtocolVersion != LanProtocolVersion)
	{
		KRS_LOG(Warning, "[LanNet] Dropped packet with mismatched protocol version {} on connection {}",
			Header.ProtocolVersion, ConnectionId);
		return;
	}

	if (Header.MessageType == ELanMessageType::PlayerInput)
	{
		if (!bLoggedIn || !OwningController)
		{
			return;
		}

		FLanPlayerInputCommand Command;
		if (!LanProtocol::ParsePlayerInputPayload(Reader, Header, Command))
		{
			return;
		}

		// 슬롯 소유권이 일치하는 참가자의 컨트롤러에만 입력을 전달한다
		if (Command.PlayerId != PlayerId)
		{
			return;
		}

		OwningController->ApplyInputCommand(Command, Command.DeltaTime);
	}
	else if (Header.MessageType == ELanMessageType::ActorRpc && bLoggedIn && OwnerDriver)
	{
		FLanActorRpc Rpc;
		if (LanProtocol::ParseActorRpcPayload(Reader, Rpc))
		{
			OwnerDriver->HandleServerActorRpc(this, Rpc);
		}
	}
	else if (Header.MessageType == ELanMessageType::ClientWorldReady && bLoggedIn && OwnerDriver)
	{
		uint32 ReadyPlayerId = LanInvalidPlayerId;
		FString ReadyMapId;
		if (LanProtocol::ParseClientWorldReadyPayload(Reader, Header, ReadyPlayerId, ReadyMapId) &&
			ReadyPlayerId == PlayerId)
		{
			OwnerDriver->HandleClientWorldReady(this, ReadyMapId);
		}
	}
}

bool FLanNetConnection::SendReliable(const TArray<uint8>& Message)
{
	if (!Peer || !bConnected || Message.IsEmpty())
	{
		return false;
	}

	ENetPacket* Packet = enet_packet_create(
		Message.GetData(),
		Message.size(),
		ENET_PACKET_FLAG_RELIABLE);
	if (!Packet)
	{
		return false;
	}

	if (enet_peer_send(Peer, LanChannelReliable, Packet) != 0)
	{
		enet_packet_destroy(Packet);
		return false;
	}
	return true;
}

bool FLanNetConnection::SendUnreliable(const TArray<uint8>& Message)
{
	if (!Peer || !bConnected || Message.IsEmpty())
	{
		return false;
	}

	ENetPacket* Packet = enet_packet_create(
		Message.GetData(),
		Message.size(),
		0);
	if (!Packet)
	{
		return false;
	}

	if (enet_peer_send(Peer, LanChannelUnreliable, Packet) != 0)
	{
		enet_packet_destroy(Packet);
		return false;
	}
	return true;
}

void FLanNetConnection::DisconnectLater(uint32 ReasonCode)
{
	if (Peer)
	{
		enet_peer_disconnect_later(Peer, ReasonCode);
	}
}

void FLanNetConnection::DisconnectNow(uint32 ReasonCode)
{
	if (Peer)
	{
		enet_peer_disconnect_now(Peer, ReasonCode);
		Peer->data = nullptr;
		Peer = nullptr;
	}
	bConnected = false;
	bLoggedIn = false;
	bPendingLogin = false;
}

void FLanNetConnection::DetachPeer()
{
	if (Peer)
	{
		Peer->data = nullptr;
		Peer = nullptr;
	}
	bConnected = false;
}

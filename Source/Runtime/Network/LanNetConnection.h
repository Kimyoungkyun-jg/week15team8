#pragma once

#include "Core/Types.h"
#include "Containers/Array.h"
#include "Network/LanProtocol.h"

struct _ENetPeer;
typedef struct _ENetPeer ENetPeer;

class FLanNetDriver;
class APlayerController;

// 원격 피어 하나에 대응하는 서버 연결 객체
class FLanNetConnection
{
public:
	FLanNetConnection(FLanNetDriver* InOwnerDriver, uint32 InConnectionId);
	~FLanNetConnection();

	void HandleConnect(ENetPeer* InPeer);
	void HandlePacket(const uint8* Data, size_t Size);

	bool SendReliable(const TArray<uint8>& Message);
	bool SendUnreliable(const TArray<uint8>& Message);

	void DisconnectLater(uint32 ReasonCode = 0);
	void DisconnectNow(uint32 ReasonCode = 0);
	void DetachPeer();

	ENetPeer* GetPeer() const { return Peer; }
	uint32 GetConnectionId() const { return ConnectionId; }
	int32 GetPlayerSlot() const { return PlayerSlot; }
	void SetPlayerSlot(int32 InSlot) { PlayerSlot = InSlot; }
	uint32 GetPlayerId() const { return PlayerId; }
	void SetPlayerId(uint32 InPlayerId) { PlayerId = InPlayerId; }

	bool IsConnected() const { return Peer != nullptr && bConnected; }
	bool IsLoggedIn() const { return bLoggedIn; }
	void SetLoggedIn(bool bInLoggedIn) { bLoggedIn = bInLoggedIn; }
	bool IsPendingLogin() const { return bPendingLogin; }
	void SetPendingLogin(bool bInPending) { bPendingLogin = bInPending; }

	APlayerController* GetOwningController() const { return OwningController; }
	void SetOwningController(APlayerController* InController) { OwningController = InController; }

private:
	FLanNetDriver* OwnerDriver = nullptr;
	ENetPeer* Peer = nullptr;
	APlayerController* OwningController = nullptr;
	uint32 ConnectionId = 0;
	int32 PlayerSlot = INDEX_NONE;
	uint32 PlayerId = LanInvalidPlayerId;
	bool bConnected = false;
	bool bLoggedIn = false;
	bool bPendingLogin = false;
};

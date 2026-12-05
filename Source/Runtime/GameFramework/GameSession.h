#pragma once

#include "GameFramework/Actor.h"
#include "Network/LanProtocol.h"
#include "GameSession.generated.h"

class APlayerController;
class FLanNetConnection;

struct FGameSessionPlayerSlot
{
	bool bOccupied = false;
	uint32 PlayerId = LanInvalidPlayerId;
	FLanNetConnection* Connection = nullptr;
	APlayerController* Controller = nullptr;
};

// 호스트와 원격 참가자 슬롯 및 정원을 관리하는 세션 액터
UCLASS()
class AGameSession : public AActor
{
	GENERATED_BODY()
public:
	static constexpr int32 MaxPlayers = LanMaxTotalPlayers;
	static constexpr int32 HostSlotIndex = 0;

	bool AtCapacity() const;
	FLanLoginResult ApproveLogin(const FLanLoginRequest& Request, const FString& ExpectedMapId) const;

	bool RegisterHost(APlayerController* HostController);
	int32 RegisterPlayer(FLanNetConnection* Connection, APlayerController* Controller);
	bool RestorePlayer(FLanNetConnection* Connection, APlayerController* Controller);
	bool UnregisterPlayer(FLanNetConnection* Connection);
	bool UnregisterController(APlayerController* Controller);

	void BeginPendingLogin(FLanNetConnection* Connection);
	void EndPendingLogin(FLanNetConnection* Connection);

	int32 FindSlotByConnection(const FLanNetConnection* Connection) const;
	int32 FindSlotByController(const APlayerController* Controller) const;
	int32 FindSlotByPlayerId(uint32 PlayerId) const;
	const FGameSessionPlayerSlot& GetSlot(int32 SlotIndex) const;
	int32 GetOccupiedCount() const;
	void ClearAllSlots();

private:
	FGameSessionPlayerSlot Slots[MaxPlayers];
	TArray<FLanNetConnection*> PendingLogins;
};

#pragma once

#include "Engine/GameInstance.h"
#include "Network/LanSessionDiscovery.h"
#include "CoopGameInstance.generated.h"

UCLASS()
class UCoopGameInstance : public UGameInstance
{
	GENERATED_BODY()
public:
	void Shutdown() override;
	void TickSession(float DeltaTime) override;
	void OnWorldLoaded(const FString& MapPath) override;
	void CreateLobby(uint16 Port = 7777);
	void FindLobby(uint16 Port);
	void JoinByAddress(const FString& Address, uint16 Port);
	void LeaveLobby();
	const FString& GetSessionStatus() const { return SessionStatus; }
	uint16 GetSessionPort() const { return SessionPort; }
	void SaveCharacterSelection(uint32 PlayerId, int32 CharacterIndex);
	int32 GetCharacterSelection(uint32 PlayerId) const;
	void ClearCharacterSelection(uint32 PlayerId);

private:
	enum class ESessionFlow { Menu, Searching, Hosting, Connecting, Lobby, Playing };
	FLanSessionDiscovery Discovery;
	ESessionFlow Flow = ESessionFlow::Menu;
	FString SessionStatus;
	FString HostAddress;
	uint16 SessionPort = 7777;
	int32 CharacterSelections[4] = { -1, -1, -1, -1 };
	float SearchElapsed = 0.0f;
	float ConnectElapsed = 0.0f;
};

#pragma once

#include "Engine/GameInstance.h"
#include "Network/LanSessionDiscovery.h"
#include "Game/GameTypes.h"
#include "CoopGameInstance.generated.h"

UCLASS()
class UCoopGameInstance : public UGameInstance
{
	GENERATED_BODY()
public:
	void Shutdown() override;
	bool LoadWorldScene(UWorld* World, const FString& MapPath) override;
	void TickSession(float DeltaTime) override;
	void OnWorldLoaded(const FString& MapPath) override;
	void OnClientWorldReady(uint32 PlayerId, const FString& MapId) override;
	void OnSequenceStopped(class ALevelSequenceActor* Actor) override;
	void CreateLobby(uint16 Port = 7777);
	void FindLobby(uint16 Port);
	void JoinByAddress(const FString& Address, uint16 Port);
	void LeaveLobby();
	const FString& GetSessionStatus() const { return SessionStatus; }
	uint16 GetSessionPort() const { return SessionPort; }
	void BeginIntroTravel(uint8 ExpectedPlayers);
	void FinishIntro();
	bool IsIntroPending() const { return bIntroPending; }
	uint8 GetIntroExpectedPlayers() const { return IntroExpectedPlayers; }
	void RemoveIntroPlayer(uint32 PlayerId);
	float GetMenuStreetTime() const { return MenuStreetTime; }
	void SaveCharacterSelection(uint32 PlayerId, int32 CharacterIndex);
	int32 GetCharacterSelection(uint32 PlayerId) const;
	void ClearCharacterSelection(uint32 PlayerId);

	// 맵을 넘어가도 유지할 플레이어별 상태. 서버만 쓴다.
	// UE에선 Seamless Travel 때 APlayerState::CopyProperties로 넘기는 값이다 (이 엔진엔 PlayerState가 없다)
	void SavePlayerName(uint32 PlayerId, const FString& Name);
	FString GetPlayerName(uint32 PlayerId) const;
	void SaveAugments(uint32 PlayerId, const TArray<int32>& Augments);
	TArray<int32> GetSavedAugments(uint32 PlayerId) const;
	void SaveTravelState(uint32 PlayerId, const FSurvivorTravelState& State);
	FSurvivorTravelState GetTravelState(uint32 PlayerId) const;
	// 새 캠페인(로비 진입·메뉴 복귀)에서 이전 이름·증강을 지운다
	void ClearCampaignState();

private:
	void NotifyIntroPlayerArrived(uint32 PlayerId);
	void TryDispatchIntroStart();
	void DispatchIntroStartToGameMode();

	void TravelToLobby(EWorldNetMode Mode);
	void BeginLobbyConnection(const FString& Address, const char* Status);
	enum class ESessionFlow { Menu, Searching, Hosting, Connecting, Lobby, Playing };
	FLanSessionDiscovery Discovery;
	ESessionFlow Flow = ESessionFlow::Menu;
	FString SessionStatus;
	FString HostAddress;
	uint16 SessionPort = 7777;
	uint8 IntroExpectedPlayers = 0;
	uint8 IntroArrivedPlayers = 0;
	bool bIntroPending = false;
	bool bIntroStartDispatched = false;
	float IntroWaitElapsed = 0.0f;
	int32 CharacterSelections[4] = { -1, -1, -1, -1 };
	FString PlayerNames[4];
	TArray<int32> SavedAugments[4];
	FSurvivorTravelState SavedTravelStates[4];
	float SearchElapsed = 0.0f;
	float ConnectElapsed = 0.0f;
	float MenuStreetTime = 0.0f;
};

#include "EnginePCH.h"
#include "Game/Lobby/CoopGameInstance.h"
#include "Game/Lobby/LobbyGameMode.h"
#include "Engine/GameplayStatics.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Network/LanNetDriver.h"

namespace
{
	bool IsLobbyMap(const FString& MapId)
	{
		return MapId == "content/scenes/lobby.scene" || MapId == "lobby.scene";
	}
}

bool UCoopGameInstance::LoadWorldScene(UWorld* World, const FString& MapPath)
{
	if (!IsLobbyMap(LanProtocol::NormalizeMapIdentifier(MapPath)))
		return Super::LoadWorldScene(World, MapPath);

	// The lobby has its own game mode and network map identifier, with the menu street as its scenery.
	return Super::LoadWorldScene(World, UGameplayStatics::ResolveLevelPath("MainMenu")) &&
		World->SetGameModeClass(ALobbyGameMode::StaticClass());
}

void UCoopGameInstance::Shutdown()
{
	Discovery.Stop();
	Super::Shutdown();
}

void UCoopGameInstance::TravelToLobby(EWorldNetMode Mode)
{
	SetPendingNetMode(Mode);
	UGameplayStatics::OpenLevel(GetWorld(), "Lobby", false);
}

void UCoopGameInstance::BeginLobbyConnection(const FString& Address, const char* Status)
{
	HostAddress = Address;
	Discovery.Stop();
	Flow = ESessionFlow::Connecting;
	ConnectElapsed = 0.0f;
	SessionStatus = Status;
	TravelToLobby(EWorldNetMode::Client);
}

void UCoopGameInstance::CreateLobby(uint16 Port)
{
	if (!GetWorld() || Port == 0 || Port == 65535) return;
	Discovery.Stop();
	for (int32& Selection : CharacterSelections) Selection = -1;
	SessionPort = Port;
	Flow = ESessionFlow::Hosting;
	SessionStatus = "로비 생성 중...";
	TravelToLobby(EWorldNetMode::ListenServer);
}

void UCoopGameInstance::FindLobby(uint16 Port)
{
	KRS_LOG(Info, "[Discovery] FindLobby called. Port={}", Port);
	if (!GetWorld() || Port == 0 || Port == 65535) { KRS_LOG(Error, "[Discovery] FindLobby invalid world or port"); return; }
	if (Flow == ESessionFlow::Searching || Flow == ESessionFlow::Connecting)
	{ KRS_LOG(Warning, "[Discovery] Duplicate search ignored. Port={}", Port); return; }
	for (int32& Selection : CharacterSelections) Selection = -1;
	SessionPort = Port;
	SearchElapsed = 0.0f;
	if (!Discovery.Search(Port))
	{
		SessionStatus = "LAN 검색을 시작하지 못했습니다.";
		return;
	}
	Flow = ESessionFlow::Searching;
	SessionStatus = "LAN에서 로비 검색 중...";
}

void UCoopGameInstance::JoinByAddress(const FString& Address, uint16 Port)
{
	if (!GetWorld() || Port == 0 || Port == 65535) return;
	if (Flow == ESessionFlow::Searching || Flow == ESessionFlow::Connecting)
	{ KRS_LOG(Warning, "[Discovery] Direct join ignored during active search/connect"); return; }
	ENetAddress Parsed{};
	if (enet_address_set_host_ip(&Parsed, Address.c_str()) != 0)
	{ SessionStatus = "유효한 IPv4 주소를 입력하세요."; KRS_LOG(Error, "[Discovery] Invalid direct join IP {}", Address); return; }
	for (int32& Selection : CharacterSelections) Selection = -1;
	SessionPort = Port;
	KRS_LOG(Info, "[Discovery] Direct join. Host={}:{}", Address, SessionPort);
	BeginLobbyConnection(Address, "IP로 로비 접속 중...");
}

void UCoopGameInstance::TickSession(float DeltaTime)
{
	if (Flow != ESessionFlow::Playing) MenuStreetTime += DeltaTime;
	Discovery.Tick(DeltaTime);
	if (Flow == ESessionFlow::Searching)
	{
		SearchElapsed += DeltaTime;
		if (Discovery.HasResult())
		{
			const FString& Address = Discovery.GetFoundAddress();
			KRS_LOG(Info, "[Discovery] Traveling to Lobby. Host={}:{}", Address, SessionPort);
			BeginLobbyConnection(Address, "로비 접속 중...");
		}
		else if (SearchElapsed >= 5.0f)
		{
			KRS_LOG(Warning, "[Discovery] Search timeout. Port={} elapsed={}s", SessionPort, SearchElapsed);
			Discovery.Stop();
			Flow = ESessionFlow::Menu;
			SessionStatus = "해당 포트의 로비를 찾지 못했습니다.";
		}
	}
	else if (Flow == ESessionFlow::Connecting)
	{
		ConnectElapsed += DeltaTime;
		if (GetNetDriver() && GetNetDriver()->GetLocalClientPlayerId() != LanInvalidPlayerId)
		{
			Flow = ESessionFlow::Lobby;
			SessionStatus = "로비에 접속했습니다.";
		}
		else if (ConnectElapsed >= 8.0f)
		{
			KRS_LOG(Error, "[LanNet] Login/connect timeout. Host={}:{}", HostAddress, SessionPort);
			SessionStatus = "로비 접속 시간이 초과되었습니다.";
			LeaveLobby();
		}
	}
	else if ((Flow == ESessionFlow::Lobby || Flow == ESessionFlow::Playing) &&
		GetNetDriver() && GetNetDriver()->IsClient() &&
		GetNetDriver()->GetLocalClientPlayerId() == LanInvalidPlayerId)
	{
		SessionStatus = "호스트와 연결이 끊어졌습니다.";
		LeaveLobby();
	}
}

void UCoopGameInstance::OnWorldLoaded(const FString& MapPath)
{
	const FString MapId = LanProtocol::NormalizeMapIdentifier(MapPath);
	if (IsLobbyMap(MapId))
	{
		ClearCampaignState();
		if (Flow == ESessionFlow::Hosting)
		{
			KRS_LOG(Info, "[Discovery] Hosting Lobby. GamePort={} discoveryPort={}", SessionPort, SessionPort + 1);
			if (!StartListenServer(SessionPort))
			{
				SessionStatus = "서버 포트를 열지 못했습니다.";
				LeaveLobby();
				return;
			}
			if (!Discovery.Advertise(SessionPort))
			{
				SessionStatus = "LAN 검색 포트를 열지 못했습니다.";
				LeaveLobby();
				return;
			}
			Flow = ESessionFlow::Lobby;
			SessionStatus = "호스트 로비가 열렸습니다.";
		}
		else if (Flow == ESessionFlow::Connecting)
		{
			KRS_LOG(Info, "[LanNet] Lobby loaded. Connecting to {}:{}", HostAddress, SessionPort);
			if (!ConnectToListenServer(HostAddress, SessionPort))
			{
				SessionStatus = "로비에 접속하지 못했습니다.";
				LeaveLobby();
			}
		}
		else if (GetNetDriver()) GetNetDriver()->RestoreConnectionsAfterWorldTravel();
		return;
	}
	if (MapId == "content/scenes/mainmenu.scene" || MapId == "mainmenu.scene")
	{
		ClearCampaignState();
		Flow = ESessionFlow::Menu;
		SetPendingNetMode(EWorldNetMode::Standalone);
		return;
	}

	// 로비·메인 메뉴가 아니면 게임 맵이다 (L4DCity → L4DCity2처럼 세이프룸에서 이어지는 맵 포함).
	// 맵 이름을 하나씩 적어 두면 새 맵으로 넘어갈 때 접속 복원과 마우스 잠금이 빠져 클라이언트가 멈춘다
	Discovery.Stop();
	Flow = ESessionFlow::Playing;
	if (GetNetDriver()) GetNetDriver()->RestoreConnectionsAfterWorldTravel();
	if (UWorld* World = GetWorld())
		if (APlayerController* Controller = World->GetPlayerController())
			Controller->SetCursorMode(ECursorMode::Locked);
}

void UCoopGameInstance::LeaveLobby()
{
	Discovery.Stop();
	ShutdownNetDriver();
	for (int32& Selection : CharacterSelections) Selection = -1;
	Flow = ESessionFlow::Menu;
	SetPendingNetMode(EWorldNetMode::Standalone);
	if (GetWorld()) UGameplayStatics::OpenLevel(GetWorld(), "MainMenu", !IsLobbyMap(GetMapIdentifier()));
}

void UCoopGameInstance::SaveCharacterSelection(uint32 PlayerId, int32 CharacterIndex)
{
	if (PlayerId < 4 && CharacterIndex >= 0 && CharacterIndex < 4)
		CharacterSelections[PlayerId] = CharacterIndex;
}

int32 UCoopGameInstance::GetCharacterSelection(uint32 PlayerId) const
{
	return PlayerId < 4 ? CharacterSelections[PlayerId] : -1;
}

void UCoopGameInstance::ClearCharacterSelection(uint32 PlayerId)
{
	if (PlayerId < 4) CharacterSelections[PlayerId] = -1;
}

void UCoopGameInstance::SavePlayerName(uint32 PlayerId, const FString& Name)
{
	if (PlayerId < 4) PlayerNames[PlayerId] = Name;
}

FString UCoopGameInstance::GetPlayerName(uint32 PlayerId) const
{
	return PlayerId < 4 ? PlayerNames[PlayerId] : FString();
}

void UCoopGameInstance::SaveAugments(uint32 PlayerId, const TArray<int32>& Augments)
{
	if (PlayerId < 4) SavedAugments[PlayerId] = Augments;
}

TArray<int32> UCoopGameInstance::GetSavedAugments(uint32 PlayerId) const
{
	return PlayerId < 4 ? SavedAugments[PlayerId] : TArray<int32>();
}

void UCoopGameInstance::SaveTravelState(uint32 PlayerId, const FSurvivorTravelState& State)
{
	if (PlayerId < 4) SavedTravelStates[PlayerId] = State;
}

FSurvivorTravelState UCoopGameInstance::GetTravelState(uint32 PlayerId) const
{
	return PlayerId < 4 ? SavedTravelStates[PlayerId] : FSurvivorTravelState();
}

void UCoopGameInstance::ClearCampaignState()
{
	for (FString& Name : PlayerNames) Name.clear();
	for (TArray<int32>& Augments : SavedAugments) Augments.Reset();
	for (FSurvivorTravelState& State : SavedTravelStates) State = FSurvivorTravelState();
}

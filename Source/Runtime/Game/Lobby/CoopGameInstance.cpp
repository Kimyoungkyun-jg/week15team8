#include "EnginePCH.h"
#include "Game/Lobby/CoopGameInstance.h"
#include "Game/EscapeGameMode.h"
#include "Game/Lobby/LobbyGameMode.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/World/HeliFinaleRadio.h"
#include "Engine/Engine.h"
#include "Engine/GameplayStatics.h"
#include "Engine/World.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "LevelSequence/LevelSequenceActor.h"
#include "Network/LanNetDriver.h"
#include <iterator>
#include <utility>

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
	FinishIntro();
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

	// 이동 중인 클라이언트가 장시간 응답하지 않으면 타임아웃 후 인트로를 시작한다
	if (bIntroPending && !bIntroStartDispatched && Flow == ESessionFlow::Playing)
	{
		UWorld* World = GetWorld();
		constexpr float IntroArrivalTimeout = 15.0f;
		IntroWaitElapsed += DeltaTime;
		if (World && World->HasAuthority())
		{
			if (IntroWaitElapsed >= IntroArrivalTimeout)
			{
				KRS_LOG(Warning, "[Intro] Arrival wait timed out. Expected={} Arrived={}", IntroExpectedPlayers, IntroArrivedPlayers);
				DispatchIntroStartToGameMode();
			}
		}
		else if (IntroWaitElapsed >= IntroArrivalTimeout + 5.0f)
		{
			// 서버 시작 신호를 받지 못한 클라이언트가 로딩 화면에 갇히지 않게 해제한다
			KRS_LOG(Warning, "[Intro] Client intro start wait timed out.");
			FinishIntro();
		}
	}
}

void UCoopGameInstance::PrepareWorldTravel()
{
	ClearTravelStates();
	if (UWorld* World = GetWorld(); World && World->HasAuthority())
	{
		if (const auto* Mode = Cast<AEscapeGameMode>(World->GetGameMode()))
		{
			if (const AGameSession* Session = Mode->GetGameSession())
			{
				for (int32 Index = 0; Index < AGameSession::MaxPlayers; ++Index)
				{
					const FGameSessionPlayerSlot& Slot = Session->GetSlot(Index);
					if (!Slot.bOccupied || !Slot.Controller || Slot.PlayerId >= std::size(SavedTravelStates)) continue;
					if (const auto* Survivor = Cast<ASurvivorCharacter>(Slot.Controller->GetPawn()))
						SavedTravelStates[Slot.PlayerId] = Survivor->MakeTravelState();
				}
			}
		}
	}

	Super::PrepareWorldTravel();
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
	ClearTravelStates();
	if (UWorld* World = GetWorld())
	{
		if (APlayerController* Controller = World->GetPlayerController())
			Controller->SetCursorMode(ECursorMode::Locked);
		// 서버가 새 맵을 다 읽고 스냅샷을 보내기 전에는 폰이 없어 카메라가 원점에 선다.
		// 폰을 받을 때까지 로딩 화면을 이어서 그리게 한다 (UGameEngine::Tick).
		if (World->IsNetClient() && !World->GetPlayerPawn() && GEngine)
		{
			if (FWorldContext* Context = GEngine->GetWorldContextFromWorld(World))
			{
				Context->bAwaitingLocalPawn = true;
				Context->AwaitingLocalPawnElapsed = 0.0f;
			}
		}
		if (bIntroPending && World->HasAuthority())
			NotifyIntroPlayerArrived(AGameSession::HostSlotIndex);
	}
}

void UCoopGameInstance::OnClientWorldReady(uint32 PlayerId, const FString& MapId)
{
	if (!bIntroPending || bIntroStartDispatched || Flow != ESessionFlow::Playing) return;
	if (!MapId.empty() && MapId != GetMapIdentifier()) return;
	NotifyIntroPlayerArrived(PlayerId);
}

void UCoopGameInstance::OnSequencePlayed(ALevelSequenceActor* Actor)
{
	if (Actor && Actor->GetName() == AHeliFinaleRadio::OutroActorName && Actor->GetSequencePlayer())
		if (UWorld* World = Actor->GetWorld())
			if (AHeliFinaleRadio* Radio = AHeliFinaleRadio::Find(*World)) Radio->PlayEndingMusic();

	if (bIntroPending)
	{
		bIntroStartDispatched = true;
	}
}

void UCoopGameInstance::OnSequenceStopped(ALevelSequenceActor* Actor)
{
	(void)Actor;
	UWorld* World = GetWorld();
	if (World && !World->HasAuthority() && bIntroPending)
	{
		FinishIntro();
	}
}

bool UCoopGameInstance::ShouldKeepLoadingScreen() const
{
	return bIntroPending && !bIntroStartDispatched && Flow == ESessionFlow::Playing;
}

void UCoopGameInstance::LeaveLobby()
{
	Discovery.Stop();
	FinishIntro();
	ShutdownNetDriver();
	for (int32& Selection : CharacterSelections) Selection = -1;
	Flow = ESessionFlow::Menu;
	SetPendingNetMode(EWorldNetMode::Standalone);
	if (GetWorld()) UGameplayStatics::OpenLevel(GetWorld(), "MainMenu", !IsLobbyMap(GetMapIdentifier()));
}

void UCoopGameInstance::BeginIntroTravel(uint8 ExpectedPlayers)
{
	bIntroPending = true;
	bIntroStartDispatched = false;
	IntroArrivedPlayers = 0;
	IntroWaitElapsed = 0.0f;
	if (ExpectedPlayers != 0) IntroExpectedPlayers = ExpectedPlayers;
}

void UCoopGameInstance::FinishIntro()
{
	bIntroPending = false;
	bIntroStartDispatched = false;
	IntroExpectedPlayers = 0;
	IntroArrivedPlayers = 0;
	IntroWaitElapsed = 0.0f;
}

void UCoopGameInstance::RemoveIntroPlayer(uint32 PlayerId)
{
	if (PlayerId < 4)
	{
		const uint8 Mask = static_cast<uint8>(~(1u << PlayerId));
		IntroExpectedPlayers &= Mask;
		IntroArrivedPlayers &= Mask;
	}
	if (bIntroPending && !bIntroStartDispatched)
	{
		TryDispatchIntroStart();
	}
}

void UCoopGameInstance::NotifyIntroPlayerArrived(uint32 PlayerId)
{
	if (PlayerId >= 4) return;
	const uint8 Bit = static_cast<uint8>(1u << PlayerId);
	if (!(IntroArrivedPlayers & Bit))
	{
		IntroArrivedPlayers |= Bit;
		KRS_LOG(Info, "[Intro] Player {} arrived in game world (Arrived={} Expected={})", PlayerId, IntroArrivedPlayers, IntroExpectedPlayers);
	}
	TryDispatchIntroStart();
}

void UCoopGameInstance::TryDispatchIntroStart()
{
	if (!bIntroPending || bIntroStartDispatched || Flow != ESessionFlow::Playing) return;
	UWorld* World = GetWorld();
	if (!World || !World->HasAuthority()) return;
	if (IntroExpectedPlayers == 0)
	{
		FinishIntro();
		return;
	}
	if ((IntroArrivedPlayers & IntroExpectedPlayers) == IntroExpectedPlayers)
	{
		DispatchIntroStartToGameMode();
	}
}

void UCoopGameInstance::DispatchIntroStartToGameMode()
{
	if (bIntroStartDispatched) return;
	bIntroStartDispatched = true;
	UWorld* World = GetWorld();
	AEscapeGameMode* EscapeMode = World ? Cast<AEscapeGameMode>(World->GetGameMode()) : nullptr;
	if (EscapeMode)
	{
		EscapeMode->StartIntroSequence();
	}
	else
	{
		FinishIntro();
	}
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

FSurvivorTravelState UCoopGameInstance::TakeTravelState(uint32 PlayerId)
{
	if (PlayerId >= std::size(SavedTravelStates)) return {};
	return std::exchange(SavedTravelStates[PlayerId], FSurvivorTravelState{});
}

void UCoopGameInstance::ClearTravelStates()
{
	for (FSurvivorTravelState& State : SavedTravelStates) State = {};
}

void UCoopGameInstance::ClearCampaignState()
{
	for (FString& Name : PlayerNames) Name.clear();
	ClearTravelStates();
}

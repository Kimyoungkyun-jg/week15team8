#include "EnginePCH.h"
#include "Game/Lobby/CoopGameInstance.h"
#include "Engine/GameplayStatics.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Network/LanNetDriver.h"

void UCoopGameInstance::Shutdown()
{
	Discovery.Stop();
	Super::Shutdown();
}

void UCoopGameInstance::CreateLobby(uint16 Port)
{
	if (!GetWorld() || Port == 0 || Port == 65535) return;
	Discovery.Stop();
	for (int32& Selection : CharacterSelections) Selection = -1;
	SessionPort = Port;
	Flow = ESessionFlow::Hosting;
	SessionStatus = "로비 생성 중...";
	SetPendingNetMode(EWorldNetMode::ListenServer);
	UGameplayStatics::OpenLevel(GetWorld(), "Lobby");
}

void UCoopGameInstance::FindLobby(uint16 Port)
{
	if (!GetWorld() || Port == 0 || Port == 65535) return;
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

void UCoopGameInstance::TickSession(float DeltaTime)
{
	Discovery.Tick();
	if (Flow == ESessionFlow::Searching)
	{
		SearchElapsed += DeltaTime;
		if (Discovery.HasResult())
		{
			HostAddress = Discovery.GetFoundAddress();
			Discovery.Stop();
			Flow = ESessionFlow::Connecting;
			ConnectElapsed = 0.0f;
			SessionStatus = "로비 접속 중...";
			SetPendingNetMode(EWorldNetMode::Client);
			UGameplayStatics::OpenLevel(GetWorld(), "Lobby");
		}
		else if (SearchElapsed >= 5.0f)
		{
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
	if (MapId == "content/scenes/lobby.scene" || MapId == "lobby.scene")
	{
		if (Flow == ESessionFlow::Hosting)
		{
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
			if (!ConnectToListenServer(HostAddress, SessionPort))
			{
				SessionStatus = "로비에 접속하지 못했습니다.";
				LeaveLobby();
			}
		}
		else if (GetNetDriver()) GetNetDriver()->RestoreConnectionsAfterWorldTravel();
		return;
	}
	if (MapId == "content/scenes/main.scene" || MapId == "main.scene" ||
		MapId == "content/scenes/l4dcity.scene" || MapId == "l4dcity.scene")
	{
		Discovery.Stop();
		Flow = ESessionFlow::Playing;
		if (GetNetDriver()) GetNetDriver()->RestoreConnectionsAfterWorldTravel();
		if (UWorld* World = GetWorld())
			if (APlayerController* Controller = World->GetPlayerController())
				Controller->SetCursorMode(ECursorMode::Locked);
		return;
	}
	if (MapId == "content/scenes/mainmenu.scene" || MapId == "mainmenu.scene")
	{
		Flow = ESessionFlow::Menu;
		SetPendingNetMode(EWorldNetMode::Standalone);
	}
}

void UCoopGameInstance::LeaveLobby()
{
	Discovery.Stop();
	ShutdownNetDriver();
	for (int32& Selection : CharacterSelections) Selection = -1;
	Flow = ESessionFlow::Menu;
	SetPendingNetMode(EWorldNetMode::Standalone);
	if (GetWorld()) UGameplayStatics::OpenLevel(GetWorld(), "MainMenu");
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

#include "EnginePCH.h"
#include "Game/Lobby/LobbyGameMode.h"
#include "Game/Lobby/LobbyPawn.h"
#include "Game/Lobby/LobbyHUD.h"
#include "Game/Survivor/SurvivorPlayerController.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Components/ScriptComponent.h"

UClass* AMainMenuGameMode::GetPlayerControllerClass() const { return ASurvivorPlayerController::StaticClass(); }
UClass* AMainMenuGameMode::GetHUDClass() const { return AMainMenuHUD::StaticClass(); }

ALobbyGameMode::ALobbyGameMode()
{
	UScriptComponent* Script = CreateDefaultSubobject<UScriptComponent>("LobbyFlowScript");
	Script->SetScriptPath("Content/Scripts/LobbyFlow.lua");
}
UClass* ALobbyGameMode::GetDefaultPawnClass() const { return ALobbyPawn::StaticClass(); }
UClass* ALobbyGameMode::GetPlayerControllerClass() const { return ASurvivorPlayerController::StaticClass(); }
UClass* ALobbyGameMode::GetHUDClass() const { return ALobbyHUD::StaticClass(); }

bool ALobbyGameMode::AreAllPlayersReady() const
{
	if (bTravelStarted || !GetWorld() || !GetWorld()->IsNetServer()) return false;
	AGameSession* Session = GetGameSession();
	if (!Session || Session->GetOccupiedCount() == 0) return false;
	for (int32 Index = 0; Index < AGameSession::MaxPlayers; ++Index)
	{
		const FGameSessionPlayerSlot& Slot = Session->GetSlot(Index);
		if (!Slot.bOccupied) continue;
		ALobbyPawn* Pawn = Slot.Controller ? Cast<ALobbyPawn>(Slot.Controller->GetPawn()) : nullptr;
		if (!Pawn || !Pawn->IsReady()) return false;
	}
	return true;
}

void ALobbyGameMode::StartGameFromLobby(const FString& MapPath)
{
	if (!AreAllPlayersReady() || MapPath.empty()) return;
	const FGameSessionPlayerSlot& HostSlot = GetGameSession()->GetSlot(AGameSession::HostSlotIndex);
	ALobbyPawn* HostPawn = HostSlot.Controller ? Cast<ALobbyPawn>(HostSlot.Controller->GetPawn()) : nullptr;
	if (!HostPawn) return;
	bTravelStarted = true;
	HostPawn->MulticastTravel(MapPath);
}

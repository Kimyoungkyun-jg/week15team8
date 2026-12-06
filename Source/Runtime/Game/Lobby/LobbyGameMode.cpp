#include "EnginePCH.h"
#include "Game/Lobby/LobbyGameMode.h"
#include "Game/Lobby/LobbyPawn.h"
#include "Game/Lobby/LobbyHUD.h"
#include "Game/Lobby/CoopGameInstance.h"
#include "Game/Survivor/SurvivorPlayerController.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Engine/GameplayStatics.h"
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

bool ALobbyGameMode::TrySelectCharacter(ALobbyPawn* Player, int32 Index)
{
	if (!Player || !GetWorld() || !GetWorld()->HasAuthority() || Index < 0 || Index >= 4 || bTravelStarted)
		return false;
	AGameSession* Session = GetGameSession();
	if (!Session) return false;
	bool bRegistered = false;
	ALobbyPawn* PreviousOwner = nullptr;
	for (int32 SlotIndex = 0; SlotIndex < AGameSession::MaxPlayers; ++SlotIndex)
	{
		const auto& Slot = Session->GetSlot(SlotIndex);
		if (!Slot.bOccupied || !Slot.Controller) continue;
		ALobbyPawn* Other = Cast<ALobbyPawn>(Slot.Controller->GetPawn());
		if (Other == Player) bRegistered = true;
		else if (Other && Other->GetCharacterIndex() == Index) PreviousOwner = Other;
	}
	if (!bRegistered) return false;
	if (Player->GetCharacterIndex() == Index) return true;
	if (PreviousOwner) PreviousOwner->SetCharacterIndex(Player->GetCharacterIndex());
	Player->SetCharacterIndex(Index);
	return true;
}

void ALobbyGameMode::RequestStartGame()
{
	if (!AreAllPlayersReady()) return;
	const APlayerController* LocalController = GetWorld()->GetPlayerController();
	if (!LocalController || LocalController->GetNetPlayerId() != AGameSession::HostSlotIndex) return;
	CallScripts("StartGame", nullptr);
}

void ALobbyGameMode::StartGameFromLobby(const FString& MapPath)
{
	if (!AreAllPlayersReady() || MapPath.empty()) return;
	const FGameSessionPlayerSlot& HostSlot = GetGameSession()->GetSlot(AGameSession::HostSlotIndex);
	ALobbyPawn* HostPawn = HostSlot.Controller ? Cast<ALobbyPawn>(HostSlot.Controller->GetPawn()) : nullptr;
	if (!HostPawn) return;
	if (auto* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(GetWorld())))
	{
		uint8 ExpectedPlayers = 0;
		for (int32 Index = 0; Index < AGameSession::MaxPlayers; ++Index)
		{
			const auto& Slot = GetGameSession()->GetSlot(Index);
			if (auto* Pawn = Slot.Controller ? Cast<ALobbyPawn>(Slot.Controller->GetPawn()) : nullptr)
			{
				ExpectedPlayers |= static_cast<uint8>(1u << Slot.PlayerId);
				Instance->SaveCharacterSelection(Slot.PlayerId, Pawn->GetCharacterIndex());
				Instance->SavePlayerName(Slot.PlayerId, Pawn->GetPlayerName());
			}
		}
		Instance->BeginIntroTravel(ExpectedPlayers);
	}
	bTravelStarted = true;
	HostPawn->MulticastTravel(MapPath);
}

void ALobbyGameMode::Logout(APlayerController* Exiting)
{
	const uint32 PlayerId = Exiting ? Exiting->GetNetPlayerId() : LanInvalidPlayerId;
	if (!bTravelStarted)
		if (auto* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(GetWorld())))
			Instance->ClearCharacterSelection(PlayerId);
	Super::Logout(Exiting);
}

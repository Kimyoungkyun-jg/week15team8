#include "EnginePCH.h"
#include "Game/Lobby/LobbyWidgets.h"
#include "Game/Lobby/CoopGameInstance.h"
#include "Game/Lobby/LobbyGameMode.h"
#include "Game/Lobby/LobbyPawn.h"
#include "Engine/GameplayStatics.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "UI/Button.h"
#include "UI/EditableTextBox.h"
#include "UI/TextBlock.h"

namespace
{
	constexpr const char* CharacterNames[] = { "Nick", "Coach", "Rochelle", "Ellis" };

	UCoopGameInstance* Session(UWorld* World)
	{
		return Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(World));
	}
}

void UMainMenuWidget::NativeConstruct()
{
	auto* PortBox = GetWidget<UEditableTextBox>("PortBox");
	auto* ConnectButton = GetWidget<UButton>("ConnectButton");
	if (PortBox) { PortBox->SetText("7777"); PortBox->Visibility = static_cast<int32>(EUIVisibility::Hidden); }
	if (ConnectButton) ConnectButton->Visibility = static_cast<int32>(EUIVisibility::Hidden);
	if (auto* Button = GetWidget<UButton>("FindButton"))
		Button->OnClicked = [PortBox, ConnectButton]
		{
			if (PortBox) PortBox->Visibility = static_cast<int32>(EUIVisibility::Visible);
			if (ConnectButton) ConnectButton->Visibility = static_cast<int32>(EUIVisibility::Visible);
		};
	if (auto* Button = GetWidget<UButton>("CreateButton"))
		Button->OnClicked = [this] { if (auto* Instance = Session(GetOwningWorld())) Instance->CreateLobby(); };
	auto Connect = [this, PortBox]
	{
		if (!PortBox) return;
		const FString& Text = PortBox->GetText();
		if (Text.empty()) return;
		const size_t Colon = Text.find(':');
		const bool bAddressOnly = Colon == FString::npos && Text.find('.') != FString::npos;
		const FString PortText = bAddressOnly ? "7777" : Colon == FString::npos ? Text : Text.substr(Colon + 1);
		const FString Address = bAddressOnly ? Text : Colon == FString::npos ? FString() : Text.substr(0, Colon);
		if (PortText.empty() || PortText.size() > 5 || (Colon != FString::npos && Address.empty())) return;
		int32 Port = 0;
		for (char Digit : PortText)
		{
			if (Digit < '0' || Digit > '9') return;
			Port = Port * 10 + Digit - '0';
		}
		if (Port > 0 && Port < 65535)
			if (auto* Instance = Session(GetOwningWorld()))
			{
				if (Address.empty()) Instance->FindLobby(static_cast<uint16>(Port));
				else Instance->JoinByAddress(Address, static_cast<uint16>(Port));
			}
	};
	if (ConnectButton) ConnectButton->OnClicked = Connect;
	if (PortBox) PortBox->OnCommitted = [Connect](const FString&) { Connect(); };
}

void UMainMenuWidget::NativeTick(float)
{
	if (auto* Text = GetWidget<UTextBlock>("StatusText"))
		if (auto* Instance = Session(GetOwningWorld())) Text->SetText(Instance->GetSessionStatus());
}

ALobbyPawn* ULobbyWidget::FindLocalPawn() const
{
	UWorld* World = GetOwningWorld();
	if (!World) return nullptr;
	const APlayerController* Controller = World->GetPlayerController();
	const uint32 PlayerId = Controller ? Controller->GetNetPlayerId() : LanInvalidPlayerId;
	if (PlayerId == LanInvalidPlayerId) return nullptr;
	if (ULevel* Level = World->GetPersistentLevel())
		for (AActor* Actor : Level->GetActors())
			if (auto* Pawn = Cast<ALobbyPawn>(Actor))
				if (Pawn->GetNetOwnerPlayerId() == PlayerId) return Pawn;
	return nullptr;
}

void ULobbyWidget::NativeConstruct()
{
	for (int32 Index = 0; Index < 4; ++Index)
		if (auto* Button = GetWidget<UButton>("CharacterButton" + std::to_string(Index)))
			Button->OnClicked = [this, Index]
			{
				if (auto* Pawn = FindLocalPawn()) Pawn->ServerSelectCharacter(Index);
			};
	auto SetName = [this]
	{
		auto* Pawn = FindLocalPawn();
		auto* NameBox = GetWidget<UEditableTextBox>("NameBox");
		if (Pawn && NameBox) Pawn->ServerSetName(NameBox->GetText());
	};
	if (auto* Button = GetWidget<UButton>("SetNameButton")) Button->OnClicked = SetName;
	if (auto* NameBox = GetWidget<UEditableTextBox>("NameBox"))
		NameBox->OnCommitted = [SetName](const FString&) { SetName(); };
	if (auto* Button = GetWidget<UButton>("ReadyButton"))
		Button->OnClicked = [this]
		{
			if (auto* Pawn = FindLocalPawn()) Pawn->ServerSetReady(!Pawn->IsReady());
		};
	if (auto* Button = GetWidget<UButton>("StartButton"))
		Button->OnClicked = [this]
		{
			if (UWorld* World = GetOwningWorld())
				if (auto* Mode = Cast<ALobbyGameMode>(World->GetGameMode())) Mode->RequestStartGame();
		};
	if (auto* Button = GetWidget<UButton>("LeaveButton"))
		Button->OnClicked = [this] { if (auto* Instance = Session(GetOwningWorld())) Instance->LeaveLobby(); };
}

void ULobbyWidget::NativeTick(float)
{
	if (auto* Instance = Session(GetOwningWorld()))
	{
		if (auto* Text = GetWidget<UTextBlock>("PortText"))
			Text->SetText("방 포트: " + std::to_string(Instance->GetSessionPort()));
		if (auto* Text = GetWidget<UTextBlock>("StatusText")) Text->SetText(Instance->GetSessionStatus());
	}
	ALobbyPawn* LocalPawn = FindLocalPawn();
	if (auto* Button = GetWidget<UButton>("StartButton"))
	{
		UWorld* World = GetOwningWorld();
		auto* Mode = World ? Cast<ALobbyGameMode>(World->GetGameMode()) : nullptr;
		const bool bHost = Mode && LocalPawn && LocalPawn->GetNetOwnerPlayerId() == AGameSession::HostSlotIndex;
		const bool bCanStart = bHost && Mode->AreAllPlayersReady();
		Button->Visibility = static_cast<int32>(bHost ? (bCanStart ? EUIVisibility::Visible : EUIVisibility::HitTestInvisible) : EUIVisibility::Collapsed);
		Button->RenderOpacity = bCanStart ? 1.0f : 0.45f;
	}
	if (LocalPawn)
		if (auto* Instance = Session(GetOwningWorld()))
			Instance->SaveCharacterSelection(LocalPawn->GetNetOwnerPlayerId(), LocalPawn->GetCharacterIndex());
	for (int32 Index = 0; Index < 4; ++Index)
		if (auto* Label = GetWidget<UTextBlock>("CharacterButtonLabel" + std::to_string(Index)))
			Label->SetText(FString(LocalPawn && LocalPawn->GetCharacterIndex() == Index ? "✓ " : "") + CharacterNames[Index]);
	if (!bNameInitialized && LocalPawn && !LocalPawn->GetPlayerName().empty())
	{
		if (auto* Box = GetWidget<UEditableTextBox>("NameBox")) Box->SetText(LocalPawn->GetPlayerName());
		bNameInitialized = true;
	}
	if (auto* Label = GetWidget<UTextBlock>("ReadyButtonLabel"))
		Label->SetText(LocalPawn && LocalPawn->IsReady() ? "준비 취소" : "준비");
	ALobbyPawn* Players[4]{};
	if (UWorld* World = GetOwningWorld())
		if (ULevel* Level = World->GetPersistentLevel())
			for (AActor* Actor : Level->GetActors())
				if (auto* Pawn = Cast<ALobbyPawn>(Actor))
				{
					const uint32 Id = Pawn->GetNetOwnerPlayerId();
					if (Id < 4) Players[Id] = Pawn;
				}
	for (int32 Index = 0; Index < 4; ++Index)
		if (auto* Text = GetWidget<UTextBlock>("Roster" + std::to_string(Index)))
			Text->SetText(Players[Index]
				? Players[Index]->GetPlayerName() + "  [" + CharacterNames[Players[Index]->GetCharacterIndex()] + "]" +
					(Players[Index]->IsReady() ? "  [준비]" : "  [대기]")
				: "빈 자리");
}

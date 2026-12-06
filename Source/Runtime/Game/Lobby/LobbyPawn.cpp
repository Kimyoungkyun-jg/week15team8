#include "EnginePCH.h"
#include "Game/Lobby/LobbyPawn.h"
#include "Game/Lobby/LobbyGameMode.h"
#include "Game/Lobby/CoopGameInstance.h"
#include "Engine/World.h"
#include "Engine/GameplayStatics.h"
#include "Network/LanProtocol.h"

void ALobbyPawn::BeginPlay()
{
	Super::BeginPlay();
	if (GetWorld() && GetWorld()->HasAuthority() && PlayerName.empty())
	{
		const uint32 Id = GetNetOwnerPlayerId();
		PlayerName = "user" + std::to_string(Id == LanInvalidPlayerId ? 1 : Id + 1);
		SetCharacterIndex(Id < 4 ? static_cast<int32>(Id) : 0);
	}
}

void ALobbyPawn::SetCharacterIndex(int32 Index)
{
	if (!GetWorld() || !GetWorld()->HasAuthority() || Index < 0 || Index >= 4) return;
	CharacterIndex = Index;
	bReady = false;
	OnRep_CharacterIndex();
}

void ALobbyPawn::OnRep_CharacterIndex()
{
	if (UWorld* World = GetWorld())
		if (auto* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(World)))
			Instance->SaveCharacterSelection(GetNetOwnerPlayerId(), CharacterIndex);
}

void ALobbyPawn::ServerSelectCharacter_Implementation(int32 Index)
{
	if (UWorld* World = GetWorld())
		if (auto* Mode = Cast<ALobbyGameMode>(World->GetGameMode()))
			Mode->TrySelectCharacter(this, Index);
}

void ALobbyPawn::ServerSetName_Implementation(FString InName)
{
	if (!GetWorld() || !GetWorld()->IsNetServer() || InName.empty() || InName.size() > 48) return;
	if (InName.find_first_not_of(" \t\r\n") == FString::npos) return;
	for (unsigned char Ch : InName) if (Ch < 32 || Ch == 127) return;
	PlayerName = InName;
	bReady = false;
}

void ALobbyPawn::ServerSetReady_Implementation(bool bInReady)
{
	if (!GetWorld() || !GetWorld()->IsNetServer() || PlayerName.empty()) return;
	bReady = bInReady;
}

void ALobbyPawn::MulticastTravel_Implementation(FString MapPath)
{
	if (GetWorld())
	{
		if (auto* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(GetWorld())))
			Instance->BeginIntroTravel(0);
		UGameplayStatics::OpenLevel(GetWorld(), MapPath);
	}
}

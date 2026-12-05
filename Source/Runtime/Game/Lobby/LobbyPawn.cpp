#include "EnginePCH.h"
#include "Game/Lobby/LobbyPawn.h"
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
	}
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
	if (GetWorld()) UGameplayStatics::OpenLevel(GetWorld(), MapPath);
}

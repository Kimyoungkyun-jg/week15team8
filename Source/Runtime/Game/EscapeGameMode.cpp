#include "EnginePCH.h"
#include "Game/EscapeGameMode.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/Survivor/SurvivorPlayerController.h"
#include "Game/EscapeHUD.h"

UClass* AEscapeGameMode::GetDefaultPawnClass() const
{
	return ASurvivorCharacter::StaticClass();
}

UClass* AEscapeGameMode::GetPlayerControllerClass() const
{
	return ASurvivorPlayerController::StaticClass();
}

UClass* AEscapeGameMode::GetHUDClass() const
{
	return AEscapeHUD::StaticClass();
}

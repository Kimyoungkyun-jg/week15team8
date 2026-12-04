#include "EnginePCH.h"
#include "Game/EscapeGameMode.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/Survivor/SurvivorPlayerController.h"
#include "Game/Survivor/InteractionComponent.h"
#include "Game/EscapeHUD.h"
#include "Engine/Level.h"
#include "Engine/World.h"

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

void AEscapeGameMode::Logout(APlayerController* Exiting)
{
	if (ASurvivorCharacter* Leaving = Exiting ? Cast<ASurvivorCharacter>(Exiting->GetPawn()) : nullptr)
	{
		Leaving->GetInteraction()->Cancel();
		for (ULevel* Level : GetWorld()->GetLevels())
		{
			for (AActor* Actor : Level->GetActors())
			{
				if (auto* Survivor = Cast<ASurvivorCharacter>(Actor))
					Survivor->GetInteraction()->CancelForTarget(Leaving);
			}
		}
	}
	Super::Logout(Exiting);
}

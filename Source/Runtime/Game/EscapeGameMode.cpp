#include "EnginePCH.h"
#include "Game/EscapeGameMode.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/Survivor/SurvivorPlayerController.h"
#include "Game/Survivor/InteractionComponent.h"
#include "Game/EscapeHUD.h"
#include "Game/GameTuningLua.h"
#include "Game/GameTypes.h"
#include "Game/Lobby/CoopGameInstance.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Engine/GameplayStatics.h"

AEscapeGameMode::AEscapeGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AEscapeGameMode::BeginPlay()
{
	Super::BeginPlay();
	if (GetWorld()) ApplyPlayerSettings(GetWorld()->GetPlayerController());
}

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

void AEscapeGameMode::RestartPlayer(APlayerController* NewPlayer)
{
	Super::RestartPlayer(NewPlayer);
	ApplyPlayerSettings(NewPlayer);
}

void AEscapeGameMode::ApplyPlayerSettings(APlayerController* NewPlayer)
{
	if (!NewPlayer) return;
	ASurvivorCharacter* Survivor = Cast<ASurvivorCharacter>(NewPlayer->GetPawn());
	if (!Survivor) return;
	if (auto* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(GetWorld())))
	{
		const int32 Index = Instance->GetCharacterSelection(NewPlayer->GetNetPlayerId());
		if (Index >= 0) Survivor->SetSurvivorCharacterIndex(Index);
	}
	GameTuningLua::Update();
	Survivor->SetBaseMoveSpeeds(GameTuning::MoveSpeed, GameTuning::CrouchMoveSpeed);
}

void AEscapeGameMode::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!GetWorld() || !GetWorld()->HasAuthority()) return;
	GameTuningLua::Update();
	const uint32 Version = GameTuningLua::GetVersion();
	if (Version == AppliedTuningVersion) return;
	AppliedTuningVersion = Version;
	for (ULevel* Level : GetWorld()->GetLevels())
	{
		if (!Level) continue;
		for (AActor* Actor : Level->GetActors())
			if (auto* Survivor = Cast<ASurvivorCharacter>(Actor))
				Survivor->SetBaseMoveSpeeds(GameTuning::MoveSpeed, GameTuning::CrouchMoveSpeed);
	}
}

void AEscapeGameMode::Logout(APlayerController* Exiting)
{
	if (Exiting)
		if (auto* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(GetWorld())))
			Instance->ClearCharacterSelection(Exiting->GetNetPlayerId());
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

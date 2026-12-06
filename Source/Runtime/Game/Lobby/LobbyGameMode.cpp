#include "EnginePCH.h"
#include "Game/Lobby/LobbyGameMode.h"
#include "Game/Lobby/LobbyPawn.h"
#include "Game/Lobby/LobbyHUD.h"
#include "Game/Lobby/CoopGameInstance.h"
#include "Game/Survivor/SurvivorPlayerController.h"
#include "Asset/AssetManager.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Engine/GameplayStatics.h"
#include "Components/ParticleSystemComponent.h"
#include "Components/ScriptComponent.h"

namespace
{
	struct FLampFlickerStep
	{
		float EndTime;
		float IntensityMultiplier;
	};
	constexpr FLampFlickerStep LampFlickerSteps[] = {
		{ 0.09f, 0.02f }, { 0.16f, 0.92f }, { 0.24f, 0.04f }, { 0.30f, 1.27f },
		{ 0.42f, 0.03f }, { 0.48f, 0.78f }, { 0.60f, 0.07f }, { 0.71f, 1.10f },
	};
}

AMenuFlickeringSpotLight::AMenuFlickeringSpotLight()
{
	PrimaryActorTick.bCanEverTick = true;
	Sparks = CreateDefaultSubobject<UParticleSystemComponent>("StreetLampSparks");
	Sparks->SetupAttachment(GetRootComponent());
	Sparks->SetAutoActivate(false);
	Sparks->SetComponentTickEnabled(false);
}

void AMenuFlickeringSpotLight::BeginPlay()
{
	Super::BeginPlay();
	BaseIntensity = GetSpotLightComponent()->GetIntensity();
	FlickerRandom.GenerateNewSeed();
	TimeUntilFlicker = InitialFlickerDelay;

	if (const USceneComponent* LampRoot = GetRootComponent()->GetAttachParent())
	{
		Lens = Cast<UStaticMeshComponent>(LampRoot->GetOwner()->FindComponentByName(FName("LampLens")));
	}

	Sparks->SetWorldRotation(FRotator(), false);
	Sparks->SetTemplate(UAssetManager::LoadParticleSystem("Particles/StreetLampSparks.particle"));
}

void AMenuFlickeringSpotLight::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (FlickerTime < 0.0f)
	{
		TimeUntilFlicker -= DeltaTime;
		if (TimeUntilFlicker > 0.0f) return;

		FlickerTime = 0.0f;
		Sparks->Activate(true);
	}
	else
	{
		FlickerTime += DeltaTime;
	}

	for (const FLampFlickerStep& Step : LampFlickerSteps)
	{
		if (FlickerTime >= Step.EndTime) continue;
		GetSpotLightComponent()->SetIntensity(BaseIntensity * Step.IntensityMultiplier);
		if (Lens) Lens->SetVisibility(Step.IntensityMultiplier >= 0.5f);
		return;
	}

	GetSpotLightComponent()->SetIntensity(BaseIntensity);
	if (Lens) Lens->SetVisibility(true);
	FlickerTime = -1.0f;
	TimeUntilFlicker = FlickerRandom.FRandRange(0.80f, 1.20f) * FlickerInterval;
}

void AMenuFlickeringSpotLight::TickClientPresentation(float DeltaTime)
{
	Tick(DeltaTime);
	if (Sparks->IsActive()) Sparks->TickComponent(DeltaTime);
}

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

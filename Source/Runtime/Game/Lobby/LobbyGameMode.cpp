#include "EnginePCH.h"
#include "Game/Lobby/LobbyGameMode.h"
#include "Game/Lobby/LobbyPawn.h"
#include "Game/Lobby/LobbyHUD.h"
#include "Game/Lobby/CoopGameInstance.h"
#include "Game/Survivor/SurvivorPlayerController.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Asset/AssetManager.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Actor/SkeletalMeshActor.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Engine/GameplayStatics.h"
#include "Components/ParticleSystemComponent.h"
#include "Components/ScriptComponent.h"
#include "Render/SkeletalMesh.h"
#include <cmath>

namespace
{
	struct FAlleyPatrol
	{
		FVector Center;
		float RadiusX;
		float RadiusY;
		float Period;
		float StartPhase;
		float Scale;
	};
	constexpr float InfectedWalkSpeed = 1.5f;

	// L4DCity 큰길의 차선을 따라 순찰한다. 카메라 가까운 차선과 먼 차선에 나눠 배치한다.
	const FAlleyPatrol AlleyPatrols[] = {
		{ FVector(48.20f, 66.05f, 0.015f), 2.45f, 0.45f, 16.0f, 0.46f, 0.87f },
		{ FVector(54.00f, 63.05f, 0.015f), 2.10f, 0.65f, 19.0f, 0.14f, 0.81f },
		{ FVector(60.20f, 65.95f, 0.015f), 2.55f, 0.45f, 21.0f, 0.53f, 0.93f },
	};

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

AMainMenuGameMode::AMainMenuGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AMainMenuGameMode::BeginPlay()
{
	Super::BeginPlay();
	UWorld* World = GetWorld();
	if (!World || !World->GetPersistentLevel()) return;

	APlayerController* Controller = World->GetPlayerController();
	APlayerCameraManager* CameraManager = Controller ? Controller->GetCameraManager() : nullptr;
	if (CameraManager)
	{
		for (AActor* Actor : World->GetPersistentLevel()->GetActors())
		{
			auto* Camera = Cast<ACameraActor>(Actor);
			if (!Camera) continue;
			Camera->GetCameraComponent()->SetFieldOfView(52.0f);
			Camera->GetCameraComponent()->SetFarZ(160.0f);
			CameraManager->SetViewTarget(Camera);
			CameraManager->UpdateCamera(0.0f);
			break;
		}
	}

	USkeletalMesh* Mesh = UAssetManager::GetAssetByPath<USkeletalMesh>("FBX/Infected_Common/Infected_Common.fbx.bin");
	UAnimSequence* Walk = UAssetManager::LoadAnimSequence("FBX/Infected_Common/Infected_Common_Skeleton_Walk.anim.bin");
	if (!Mesh || !Walk)
	{
		KRS_LOG(Warning, "Main menu alley: unable to load the common infected walk assets");
		return;
	}

	for (const FAlleyPatrol& Patrol : AlleyPatrols)
	{
		auto* Zombie = Cast<ASkeletalMeshActor>(World->SpawnActor(ASkeletalMeshActor::StaticClass()));
		AlleyZombies.Add(Zombie);
		if (!Zombie) continue;
		USkeletalMeshComponent* Model = Zombie->GetSkeletalMeshComponent();
		Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Model->SetPreferGPUSkinning(true);
		Model->SetRelativeScale3D(FVector(Patrol.Scale, Patrol.Scale, Patrol.Scale));
		Model->SetSkeletalMesh(Mesh);
		Model->PlayAnimation(Walk, true);
	}
	Tick(0.0f);
}

void AMainMenuGameMode::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	AlleyTime += DeltaTime;
	for (int32 Index = 0; Index < AlleyZombies.Num(); ++Index)
	{
		ASkeletalMeshActor* Zombie = AlleyZombies[Index];
		if (!Zombie) continue;
		const FAlleyPatrol& Patrol = AlleyPatrols[Index];
		const float AngularSpeed = 2.0f * PI / Patrol.Period;
		const float Phase = 2.0f * PI * Patrol.StartPhase + AlleyTime * AngularSpeed;
		const float Cos = std::cos(Phase);
		const float Sin = std::sin(Phase);
		const FVector Location = Patrol.Center + FVector(Patrol.RadiusX * Cos, Patrol.RadiusY * Sin, 0.0f);
		const FVector Velocity = FVector(-Patrol.RadiusX * Sin, Patrol.RadiusY * Cos, 0.0f) * AngularSpeed;
		FRotator Facing;
		Facing.LookDirection(Velocity);
		Zombie->GetRootComponent()->SetWorldLocationAndRotation(Location, Facing, false);
		if (UAnimSingleNodeInstance* Animation = Zombie->GetSkeletalMeshComponent()->GetSingleNodeInstance())
		{
			// BeginPlay가 애니메이션 시계를 초기화한 뒤에 각 걸음 주기의 시작점을 다르게 둔다.
			if (!bAlleyWalkStarted && DeltaTime > 0.0f)
				Animation->SetPosition(Patrol.StartPhase * Animation->GetLength());
			Animation->SetPlayRate(Velocity.Size() / (InfectedWalkSpeed * Patrol.Scale));
		}
	}
	if (DeltaTime > 0.0f) bAlleyWalkStarted = true;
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
		for (int32 Index = 0; Index < AGameSession::MaxPlayers; ++Index)
		{
			const auto& Slot = GetGameSession()->GetSlot(Index);
			if (auto* Pawn = Slot.Controller ? Cast<ALobbyPawn>(Slot.Controller->GetPawn()) : nullptr)
			{
				Instance->SaveCharacterSelection(Slot.PlayerId, Pawn->GetCharacterIndex());
				Instance->SavePlayerName(Slot.PlayerId, Pawn->GetPlayerName());
			}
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

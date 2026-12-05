#include "EnginePCH.h"
#include "GameFramework/GameMode.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/MyPlayerController.h"
#include "GameFramework/GameHUD.h"
#include "GameFramework/Actor/PlayerStart.h"
#include "Components/ScriptComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Script/LuaScriptManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Camera/CameraActor.h"
#include "Network/LanNetDriver.h"
#include "Network/LanNetConnection.h"
#include "Network/ReplicationManager.h"

namespace
{
	FLanNetDriver* ResolveNetDriver(const UWorld* World)
	{
		if (!World || !GEngine)
		{
			return nullptr;
		}
		FWorldContext* Context = GEngine->GetWorldContextFromWorld(World);
		if (!Context || !Context->OwningGameInstance)
		{
			return nullptr;
		}
		return Context->OwningGameInstance->GetNetDriver();
	}

	FString ResolveExpectedMapId(const UWorld* World)
	{
		if (!World || !GEngine)
		{
			return FString();
		}
		FWorldContext* Context = GEngine->GetWorldContextFromWorld(World);
		if (!Context || !Context->OwningGameInstance)
		{
			return FString();
		}
		return Context->OwningGameInstance->GetMapIdentifier();
	}
}

UClass* AGameMode::GetDefaultPawnClass() const { return ADefaultPawn::StaticClass(); }
UClass* AGameMode::GetPlayerControllerClass() const { return AMyPlayerController::StaticClass(); }
UClass* AGameMode::GetHUDClass() const { return AGameHUD::StaticClass(); }

FString AGameMode::GetDefaultScriptPath() const
{
	// 등록된 스크립트 컴포넌트에서 기본 경로를 찾는다
	for (UActorComponent* Component : GetComponents())
	{
		if (UScriptComponent* Script = Cast<UScriptComponent>(Component))
		{
			if (!Script->GetScriptPath().empty())
			{
				return Script->GetScriptPath();
			}
		}
	}
	return FString();
}

void AGameMode::ApplyScriptPath(const FString& InScriptPath)
{
	const FString NormalizedPath = FLuaScriptManager::NormalizeScriptPath(InScriptPath);
	if (NormalizedPath.empty())
	{
		return;
	}

	// 기존 스크립트 컴포넌트가 있으면 교체하고 없으면 새로 붙인다
	for (UActorComponent* Component : GetComponents())
	{
		if (UScriptComponent* Script = Cast<UScriptComponent>(Component))
		{
			Script->SetScriptPath(NormalizedPath);
			return;
		}
	}

	UScriptComponent* Script = Cast<UScriptComponent>(AddComponent(UScriptComponent::StaticClass(), FName("GameModeScript")));
	if (Script)
	{
		Script->SetScriptPath(NormalizedPath);
	}
}

AGameSession* AGameMode::InitGameSession()
{
	if (GameSession)
	{
		return GameSession;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	GameSession = World->SpawnActor<AGameSession>();
	return GameSession;
}

bool AGameMode::RegisterHostPlayer(APlayerController* HostController)
{
	AGameSession* Session = InitGameSession();
	if (!Session || !HostController)
	{
		return false;
	}

	HostController->SetIsLocalController(true);
	return Session->RegisterHost(HostController);
}

FTransform AGameMode::ChoosePlayerStartTransform(APlayerController* Player)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return FTransform::Identity;
	}

	TArray<APlayerStart*> PlayerStarts;
	if (ULevel* Level = World->GetPersistentLevel())
	{
		for (AActor* Actor : Level->GetActors())
		{
			if (APlayerStart* Start = Cast<APlayerStart>(Actor))
			{
				if (!World->IsPendingDestroy(Start))
				{
					PlayerStarts.Add(Start);
				}
			}
		}
	}

	int32 SlotHint = NextPlayerStartIndex++;
	if (Player && Player->GetNetPlayerId() != LanInvalidPlayerId)
	{
		SlotHint = static_cast<int32>(Player->GetNetPlayerId());
	}

	if (!PlayerStarts.IsEmpty())
	{
		const int32 StartIndex = SlotHint % PlayerStarts.Num();
		const int32 ReuseCount = SlotHint / PlayerStarts.Num();
		APlayerStart* ChosenStart = PlayerStarts[StartIndex];
		FTransform Transform(ChosenStart->GetActorRotation(), ChosenStart->GetActorLocation());
		if (ReuseCount > 0)
		{
			const FVector RightOffset = Transform.Rotation.GetRightVector() * (static_cast<float>(ReuseCount) * 2.0f);
			Transform.Location = Transform.Location + RightOffset;
		}
		return Transform;
	}

	FTransform Fallback = World->GetMainCamera() ? World->GetMainCamera()->GetActorTransform() : FTransform::Identity;
	if (SlotHint > 0)
	{
		Fallback.Location = Fallback.Location + Fallback.Rotation.GetRightVector() * (static_cast<float>(SlotHint) * 2.0f);
	}
	return Fallback;
}

APawn* AGameMode::SpawnDefaultPawnAtTransform(APlayerController* NewPlayer, const FTransform& SpawnTransform)
{
	UWorld* World = GetWorld();
	if (!World || !NewPlayer)
	{
		return nullptr;
	}

	// 소유자 식별자를 먼저 기록한 뒤 스폰을 완료해 복제 패킷에 소유권이 포함되게 한다
	APawn* SpawnedPawn = Cast<APawn>(World->SpawnActorDeferred(World->GetDefaultPawnClass(), NAME_None, &SpawnTransform));
	if (!SpawnedPawn)
	{
		return nullptr;
	}

	SpawnedPawn->SetNetOwnerPlayerId(NewPlayer->GetNetPlayerId());
	SpawnedPawn->SetReplicates(true);
	World->FinishSpawningActor(SpawnedPawn);

	// 원격 기본 폰은 호스트 화면에서 식별되도록 메시 표시를 켠다
	if (!NewPlayer->IsLocalController())
	{
		if (ADefaultPawn* DefaultPawn = Cast<ADefaultPawn>(SpawnedPawn))
		{
			if (UStaticMeshComponent* MeshComp = DefaultPawn->GetStaticMeshComponent())
			{
				MeshComp->SetHiddenInGame(false);
			}
		}
	}

	NewPlayer->Possess(SpawnedPawn);
	return SpawnedPawn;
}

void AGameMode::RestartPlayer(APlayerController* NewPlayer)
{
	if (!NewPlayer)
	{
		return;
	}

	const FTransform SpawnTransform = ChoosePlayerStartTransform(NewPlayer);
	SpawnDefaultPawnAtTransform(NewPlayer, SpawnTransform);
	CallScripts("OnRestartPlayer", NewPlayer);
}

void AGameMode::SpawnPlayer(APawn*& OutPawn, APlayerController*& OutController)
{
	UWorld* World = GetWorld();
	if (!World) return;

	if (!OutController)
	{
		OutController = Cast<APlayerController>(World->SpawnActor(World->GetPlayerControllerClass()));
	}
	if (OutController)
	{
		OutController->SetIsLocalController(true);
		OutController->SpawnPlayerCameraManager();
	}

	bool bHasPlayerStart = false;
	if (ULevel* Level = World->GetPersistentLevel())
	{
		for (AActor* Actor : Level->GetActors())
		{
			if (APlayerStart* Start = Cast<APlayerStart>(Actor))
			{
				if (!World->IsPendingDestroy(Start))
				{
					bHasPlayerStart = true;
					break;
				}
			}
		}
	}

	const FTransform Transform = ChoosePlayerStartTransform(OutController);
	if (!OutPawn)
	{
		if (OutController)
		{
			OutPawn = SpawnDefaultPawnAtTransform(OutController, Transform);
		}
		else
		{
			APawn* FallbackPawn = Cast<APawn>(World->SpawnActorDeferred(World->GetDefaultPawnClass(), NAME_None, &Transform));
			if (FallbackPawn)
			{
				FallbackPawn->SetReplicates(true);
				World->FinishSpawningActor(FallbackPawn);
			}
			OutPawn = FallbackPawn;
		}
	}
	else
	{
		// 맵에 미리 배치된 플레이어 폰도 초기 상태 전송 전에 복제 대상으로 등록한다
		OutPawn->SetReplicates(true);
		if (bHasPlayerStart && OutPawn->GetRootComponent())
		{
			OutPawn->GetRootComponent()->SetWorldLocationAndRotation(Transform.Location, Transform.Rotation.ToFRotator(), false);
		}
		if (OutController)
		{
			OutController->Possess(OutPawn);
		}
	}
}

FLanLoginResult AGameMode::PreLogin(const FLanLoginRequest& Request)
{
	AGameSession* Session = InitGameSession();
	if (!Session)
	{
		FLanLoginResult Failed;
		Failed.bApproved = false;
		Failed.Reason = ELanLoginRejectReason::NotListening;
		Failed.ReasonText = "GameSession is not available";
		return Failed;
	}

	return Session->ApproveLogin(Request, ResolveExpectedMapId(GetWorld()));
}

APlayerController* AGameMode::Login(FLanNetConnection* Connection)
{
	UWorld* World = GetWorld();
	AGameSession* Session = InitGameSession();
	if (!World || !Session || !Connection)
	{
		return nullptr;
	}

	APlayerController* RemoteController = Cast<APlayerController>(World->SpawnActor(World->GetPlayerControllerClass()));
	if (!RemoteController)
	{
		return nullptr;
	}

	RemoteController->SetIsLocalController(false);
	const int32 AssignedSlot = Session->RegisterPlayer(Connection, RemoteController);
	if (AssignedSlot == INDEX_NONE)
	{
		World->DestroyActor(RemoteController);
		return nullptr;
	}

	RestartPlayer(RemoteController);
	KRS_LOG(Info, "[LanNet] Player logged in (slot={}, playerId={})", AssignedSlot, RemoteController->GetNetPlayerId());
	return RemoteController;
}

APlayerController* AGameMode::RestorePlayerForTravel(FLanNetConnection* Connection)
{
	UWorld* World = GetWorld();
	AGameSession* Session = InitGameSession();
	if (!World || !Session || !Connection) return nullptr;
	APlayerController* Controller = Cast<APlayerController>(World->SpawnActor(World->GetPlayerControllerClass()));
	if (!Controller) return nullptr;
	if (!Session->RestorePlayer(Connection, Controller))
	{
		World->DestroyActor(Controller);
		return nullptr;
	}
	RestartPlayer(Controller);
	return Controller;
}

void AGameMode::PostLogin(APlayerController* NewPlayer)
{
	if (!NewPlayer || !GameSession)
	{
		return;
	}

	FLanNetDriver* NetDriver = ResolveNetDriver(GetWorld());
	if (!NetDriver || !NetDriver->IsListenServer())
	{
		return;
	}

	const int32 NewSlotIndex = GameSession->FindSlotByController(NewPlayer);
	if (NewSlotIndex == INDEX_NONE)
	{
		return;
	}

	const FGameSessionPlayerSlot& NewSlot = GameSession->GetSlot(NewSlotIndex);
	FLanNetConnection* NewConnection = NewSlot.Connection;
	if (!NewConnection)
	{
		return;
	}

	TArray<uint8> AcceptPacket;
	if (LanProtocol::BuildLoginAcceptPacket(NewSlot.PlayerId, ResolveExpectedMapId(GetWorld()), AcceptPacket))
	{
		NewConnection->SendReliable(AcceptPacket);
	}

	// 모든 플레이어 폰을 포함한 현재 월드 액터 초기 상태를 일반 복제 경로로 보낸다
	UWorld* World = GetWorld();
	if (FReplicationManager* ReplicationManager = World ? World->GetReplicationManager() : nullptr)
	{
		ReplicationManager->BuildInitialState(NewConnection);
	}

	CallScripts("OnPostLogin", NewPlayer);
}

void AGameMode::Logout(APlayerController* Exiting)
{
	if (!Exiting)
	{
		return;
	}

	CallScripts("OnLogout", Exiting);

	UWorld* World = GetWorld();
	uint32 ExitingPlayerId = Exiting->GetNetPlayerId();
	FLanNetConnection* ExitingConnection = nullptr;

	if (GameSession)
	{
		const int32 SlotIndex = GameSession->FindSlotByController(Exiting);
		if (SlotIndex != INDEX_NONE)
		{
			const FGameSessionPlayerSlot& Slot = GameSession->GetSlot(SlotIndex);
			ExitingPlayerId = Slot.PlayerId;
			ExitingConnection = Slot.Connection;
		}
	}

	APawn* ExitingPawn = Exiting->GetPawn();
	Exiting->ClearInputState();
	Exiting->UnPossess();

	// 폰 제거는 일반 액터 삭제 복제 경로를 통해 모든 클라이언트에 전달된다
	if (World && ExitingPawn && !World->IsPendingDestroy(ExitingPawn))
	{
		World->DestroyActor(ExitingPawn);
	}

	if (GameSession)
	{
		if (ExitingConnection)
		{
			GameSession->UnregisterPlayer(ExitingConnection);
		}
		else
		{
			GameSession->UnregisterController(Exiting);
		}
	}

	if (World && !World->IsPendingDestroy(Exiting))
	{
		World->DestroyActor(Exiting);
	}

	if (ExitingPlayerId != LanInvalidPlayerId)
	{
		KRS_LOG(Info, "[LanNet] Player logged out (playerId={})", ExitingPlayerId);
	}
}

void AGameMode::OnSessionActorDestroyed(AActor* Actor)
{
	if (!Actor)
	{
		return;
	}

	if (GameSession == Actor)
	{
		GameSession = nullptr;
		return;
	}

	if (!GameSession)
	{
		return;
	}

	if (APlayerController* Controller = Cast<APlayerController>(Actor))
	{
		GameSession->UnregisterController(Controller);
		return;
	}

	if (APawn* Pawn = Cast<APawn>(Actor))
	{
		if (APlayerController* Controller = Pawn->GetController())
		{
			if (Controller->GetPawn() == Pawn)
			{
				Controller->UnPossess();
			}
		}
	}
}

#include "EnginePCH.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Character.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/SwordCharacter.h"
#include "GameFramework/TestCharacter.h"
#include "GameFramework/GameMode.h"
#include "GameFramework/GameHUD.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Network/LanNetDriver.h"
#include "Camera/PlayerCameraManager.h" 
#include "Engine/World.h"               
#include "Camera/CameraShakeBase.h"
#include <cmath>
#include <cstring>
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/Actor/WheeledVehiclePawn.h"
#include "Components/PathFollowingComponent.h"

APlayerController::APlayerController()
	: ControlRotation(FRotator::Identitiy)
{
	PrimaryActorTick.bCanEverTick = true;
}

void APlayerController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (GetWorld() && GetWorld()->IsNetClient())
		if (ATestCharacter* Character = Cast<ATestCharacter>(PossessedPawn))
			Character->UpdateLocalAimPresentation(DeltaTime);

	if (IsLocalController() && !UsesFreeCursorInput())
		ProcessPlayerInput(DeltaTime);
	else if (!IsLocalController())
		ApplyHeldRemoteMoveInput(DeltaTime);
}

void APlayerController::ApplyHeldRemoteMoveInput(float DeltaTime)
{
	if (HeldRemoteForward == 0.0f && HeldRemoteRight == 0.0f && HeldRemoteUp == 0.0f) return;

	// 패킷이 한동안 끊기면(클라이언트 멈춤·연결 문제) 마지막 입력으로 계속 달려가지 않게 멈춘다
	constexpr float HeldRemoteInputTimeout = 0.25f;
	HeldRemoteInputAge += DeltaTime;
	const bool bInputBlocked = GetWorld() && GetWorld()->GetGameMode() && !GetWorld()->GetGameMode()->AllowsPlayerControllerInput();
	if (!PossessedPawn || bInputBlocked || HeldRemoteInputAge > HeldRemoteInputTimeout)
	{
		HeldRemoteForward = HeldRemoteRight = HeldRemoteUp = 0.0f;
		return;
	}
	ApplyMovementAndLookInput(HeldRemoteForward, HeldRemoteRight, HeldRemoteUp, 0.0f, 0.0f);
}

FLanPlayerInputCommand APlayerController::ReadLocalInputCommand(float DeltaTime)
{
	FLanPlayerInputCommand Command;
	Command.PlayerId = NetPlayerId;
	Command.DeltaTime = DeltaTime;
	Command.Forward = static_cast<float>(bKeyDown[static_cast<int32>(EKeyCode::W)]) -
		static_cast<float>(bKeyDown[static_cast<int32>(EKeyCode::S)]);
	Command.Right = static_cast<float>(bKeyDown[static_cast<int32>(EKeyCode::D)]) -
		static_cast<float>(bKeyDown[static_cast<int32>(EKeyCode::A)]);

	if (UsesFreeCursorInput())
	{
		const bool bManualMoveRequested =
			IsKeyDown(static_cast<int32>(EKeyCode::W)) ||
			IsKeyDown(static_cast<int32>(EKeyCode::A)) ||
			IsKeyDown(static_cast<int32>(EKeyCode::S)) ||
			IsKeyDown(static_cast<int32>(EKeyCode::D));

		if (bManualMoveRequested)
		{
			if (ACharacter* Character = Cast<ACharacter>(PossessedPawn))
			{
				if (UPathFollowingComponent* Follower = Character->GetPathFollowingComponent())
					Follower->CancelMove();
			}
		}
	}

	Command.YawDelta = MouseAxisX * LookSensitivity;
	Command.PitchDelta = MouseAxisY * LookSensitivity;
	MouseAxisX = MouseAxisY = 0.0f;

	if (!PossessedPawn || Cast<ADefaultPawn>(PossessedPawn))
	{
		Command.Up = static_cast<float>(bKeyDown[static_cast<int32>(EKeyCode::E)]) -
			static_cast<float>(bKeyDown[static_cast<int32>(EKeyCode::Q)]);
	}
	return Command;
}

void APlayerController::BindClientReplicatedPawn(APawn* InPawn)
{
	if (PossessedPawn == InPawn) return;
	Possess(InPawn);
}

void APlayerController::ApplyMovementAndLookInput(float Forward, float Right, float Up, float YawDelta, float PitchDelta)
{
	if (!PossessedPawn) return;

	PossessedPawn->AddControllerYawInput(YawDelta);
	PossessedPawn->AddControllerPitchInput(PitchDelta);

	// ControlRotation 업데이트
	ControlRotation.Yaw += YawDelta;
	ControlRotation.Pitch = FMath::Clamp(
		ControlRotation.Pitch + PitchDelta,
		-89.9f, 89.9f);

	const FQuat Rotation = PossessedPawn->GetMovementInputRotation().Quaternion();
	// UE와 같이 축 값(-1~1)만 넘긴다. DeltaTime은 입력을 소비해 실제로 움직이는 쪽(MovementComponent / Pawn Tick)이 곱한다.
	if (Forward != 0.0f) PossessedPawn->AddMovementInput(Rotation.GetForwardVector(), Forward);
	if (Right != 0.0f) PossessedPawn->AddMovementInput(Rotation.GetRightVector(), Right);
	if (Cast<ADefaultPawn>(PossessedPawn) && Up != 0.0f)
	{
		PossessedPawn->AddMovementInput(FVector(0, 0, 1), Up);
	}
}

void APlayerController::ProcessPlayerInput(float DeltaTime)
{
	if (!IsLocalController()) return;

	UWorld* World = GetWorld();
	if (World && World->IsNetClient())
	{
		// 클라이언트는 이동을 직접 적용하지 않고 입력 명령만 서버로 전송한다
		FLanPlayerInputCommand Command = ReadLocalInputCommand(DeltaTime);
		if (NetPlayerId == LanInvalidPlayerId || !GEngine)
		{
			return;
		}

		// 순번은 프로세스 전체에서 이어 센다. 맵을 옮기면 컨트롤러가 새로 생기는데, 컨트롤러마다 1부터 다시 세면
		// 서버 쪽 새 컨트롤러가 이동 중에 먼저 받은 옛 순번(수만)보다 작아서 입력이 전부 버려진다
		static uint32 GClientInputSequence = 0;
		++GClientInputSequence;
		if (GClientInputSequence == 0)
		{
			++GClientInputSequence;
		}
		NextClientInputSequence = GClientInputSequence;
		Command.PlayerId = NetPlayerId;
		Command.InputSequence = NextClientInputSequence;

		FWorldContext* Context = GEngine->GetWorldContextFromWorld(World);
		FLanNetDriver* NetDriver = (Context && Context->OwningGameInstance)
			? Context->OwningGameInstance->GetNetDriver()
			: nullptr;
		if (NetDriver && NetDriver->IsClient())
		{
			NetDriver->SendClientInputCommand(Command, UsesReliableLanInput());
		}
		return;
	}

	if (!PossessedPawn) return;
	if (World && World->GetGameMode() && !World->GetGameMode()->AllowsPlayerControllerInput())
	{
		MouseAxisX = MouseAxisY = 0.0f;
		return;
	}

	const FLanPlayerInputCommand Command = ReadLocalInputCommand(DeltaTime);
	ApplyMovementAndLookInput(
		Command.Forward,
		Command.Right,
		Command.Up,
		Command.YawDelta,
		Command.PitchDelta);
}

bool APlayerController::ApplyInputCommand(const FLanPlayerInputCommand& Command, float DeltaTime)
{
	if (!PossessedPawn) return false;
	if (GetWorld() && GetWorld()->GetGameMode() && !GetWorld()->GetGameMode()->AllowsPlayerControllerInput())
	{
		return false;
	}

	// 슬롯 소유권 검사
	if (NetPlayerId == LanInvalidPlayerId || Command.PlayerId != NetPlayerId)
	{
		return false;
	}

	// 입력 순번 역전 및 중복 검사
	if (bHasProcessedInputSequence)
	{
		const int32 SequenceDiff = static_cast<int32>(Command.InputSequence - LastProcessedInputSequence);
		// 크게 뒤로 간 순번은 늦게 온 패킷이 아니라 클라이언트가 다시 시작한 것이다 (재접속 등). 새 기준으로 받는다
		constexpr int32 SequenceRestartWindow = 600;   // 60Hz 기준 약 10초
		if (SequenceDiff <= 0 && SequenceDiff > -SequenceRestartWindow)
		{
			return false;
		}
	}

	// 값 유한성 및 허용 범위 검사
	if (!std::isfinite(Command.Forward) ||
		!std::isfinite(Command.Right) ||
		!std::isfinite(Command.Up) ||
		!std::isfinite(Command.YawDelta) ||
		!std::isfinite(Command.PitchDelta) ||
		!std::isfinite(DeltaTime))
	{
		return false;
	}

	const float ClampedForward = FMath::Clamp(Command.Forward, -1.0f, 1.0f);
	const float ClampedRight = FMath::Clamp(Command.Right, -1.0f, 1.0f);
	const float ClampedUp = FMath::Clamp(Command.Up, -1.0f, 1.0f);
	const float ClampedYaw = FMath::Clamp(Command.YawDelta, -45.0f, 45.0f);
	const float ClampedPitch = FMath::Clamp(Command.PitchDelta, -45.0f, 45.0f);
	(void)DeltaTime;

	LastProcessedInputSequence = Command.InputSequence;
	bHasProcessedInputSequence = true;

	// 시점 회전은 델타이므로 받은 순간 한 번만 적용한다.
	// 이동 축은 저장해 두고 Tick에서 매 서버 프레임 넣는다 (ApplyHeldRemoteMoveInput)
	ApplyMovementAndLookInput(0.0f, 0.0f, 0.0f, ClampedYaw, ClampedPitch);
	HeldRemoteForward = ClampedForward;
	HeldRemoteRight = ClampedRight;
	HeldRemoteUp = ClampedUp;
	HeldRemoteInputAge = 0.0f;
	return true;
}

void APlayerController::Possess(APawn* InPawn)
{
	if (PossessedPawn == InPawn) return;
	UnPossess();
	PossessedPawn = InPawn;
	if (PossessedPawn)
	{
		PossessedPawn->PossessedBy(this);
		ControlRotation = PossessedPawn->GetActorRotation();
	}
	if (PlayerCameraManager) PlayerCameraManager->SetViewTarget(PossessedPawn);
}

void APlayerController::UnPossess()
{
	SetPlayerMouseMode(EPlayerMouseMode::Default);
	if (ATestCharacter* Character = Cast<ATestCharacter>(PossessedPawn))
		Character->StopAim();
	if (PossessedPawn) PossessedPawn->UnPossessed();
	PossessedPawn = nullptr;
	HeldRemoteForward = HeldRemoteRight = HeldRemoteUp = 0.0f;
}

void APlayerController::InputKey(int32 Key, bool bDown)
{
	if (!IsLocalController()) return;
	if (Key < 0 || Key >= 256) return;
	const bool bJustPressed = bDown && !bKeyDown[Key];
	bKeyDown[Key] = bDown;
	if (GetWorld() && GetWorld()->IsNetClient())
	{
		if (ATestCharacter* TestCharacter = Cast<ATestCharacter>(PossessedPawn))
		{
			const bool bInputAllowed = !GetWorld()->IsPaused();
			if (Key == static_cast<int32>(EKeyCode::RButton))
			{
				if (!bDown) TestCharacter->StopAim();
				else if (bJustPressed && bInputAllowed) TestCharacter->StartAim();
			}
			if (bJustPressed && bInputAllowed)
			{
				if (Key == static_cast<int32>(EKeyCode::Space)) TestCharacter->Jump();
				else if (Key == static_cast<int32>(EKeyCode::F) || Key == static_cast<int32>(EKeyCode::LButton)) TestCharacter->Attack();
				else if (Key == static_cast<int32>(EKeyCode::Shift) || Key == static_cast<int32>(EKeyCode::LShift) || Key == static_cast<int32>(EKeyCode::RShift)) TestCharacter->Dash();
			}
		}
		return;
	}
	ACharacter* Character = Cast<ACharacter>(PossessedPawn);
	const bool bInputAllowed = GetWorld() && !GetWorld()->IsPaused() &&
		(!GetWorld()->GetGameMode() || GetWorld()->GetGameMode()->AllowsPlayerControllerInput());
	if (bJustPressed && (Key == static_cast<int32>(EKeyCode::K) || Key == static_cast<int32>(EKeyCode::L)))
		KRS_LOG(Info, "[RagdollInput] key={}, allowed={}, pawn={}, testCharacter={}", Key,
			bInputAllowed, PossessedPawn ? PossessedPawn->GetName() : FString("none"),
			Cast<ATestCharacter>(PossessedPawn) != nullptr);
	if (Key == static_cast<int32>(EKeyCode::RButton))
	{
		if (ATestCharacter* TestCharacter = Cast<ATestCharacter>(PossessedPawn))
		{
			if (!bDown) TestCharacter->StopAim();
			else if (bJustPressed && bInputAllowed)
				TestCharacter->StartAim();
		}
	}
	if (Key == static_cast<int32>(EKeyCode::Space) && Character)
	{
		if (!bDown) Character->StopJumping();
		else if (bJustPressed && bInputAllowed &&
			(Cast<ASwordCharacter>(PossessedPawn) || Cast<ATestCharacter>(PossessedPawn)))
			Character->Jump();
	}
	if ((Key == static_cast<int32>(EKeyCode::F) || Key == static_cast<int32>(EKeyCode::LButton)) &&
		bJustPressed && Character && bInputAllowed)
		Character->Attack();
	if ((Key == static_cast<int32>(EKeyCode::Shift) ||
		Key == static_cast<int32>(EKeyCode::LShift) ||
		Key == static_cast<int32>(EKeyCode::RShift)) && bJustPressed && bInputAllowed)
	{
		if (ATestCharacter* TestCharacter = Cast<ATestCharacter>(PossessedPawn))
			TestCharacter->Dash();
	}
	if (Key == static_cast<int32>(EKeyCode::R) && bJustPressed && bInputAllowed)
	{
		if (ASwordCharacter* SwordCharacter = Cast<ASwordCharacter>(PossessedPawn))
			SwordCharacter->CastBeam();
	}
	if (AWheeledVehiclePawn* Vehicle = Cast<AWheeledVehiclePawn>(PossessedPawn))
	{
		if (Key == static_cast<int32>(EKeyCode::Space))
		{
			Vehicle->SetHandbrakeInput(bDown);
		}
		else if (Key == static_cast<int32>(EKeyCode::E) && bJustPressed && bInputAllowed)
		{
			Vehicle->ToggleDRS();
		}
		else if (Key == static_cast<int32>(EKeyCode::Q) && bJustPressed && bInputAllowed)
		{
			Vehicle->ToggleTractionControl();
		}
	}
	// Physics Asset이 있는 캐릭터의 바디를 물리 시뮬레이션으로 전환한다.
	if (Key == static_cast<int32>(EKeyCode::F9) && bJustPressed && bInputAllowed && Character)
	{
		if (Character->GetSkeletalMeshComponent()->IsRagdollActive()) Character->StopRagdoll();
		else Character->StartRagdoll();
	}
	if (bJustPressed && bInputAllowed)
	{
		if (ATestCharacter* TestCharacter = Cast<ATestCharacter>(PossessedPawn))
		{
			if (Key == static_cast<int32>(EKeyCode::K))
			{
				const bool bStarted = TestCharacter->StartRagdoll();
				KRS_LOG(Info, "[RagdollInput] K start result={}, assetPresent={}", bStarted,
					TestCharacter->GetSkeletalMeshComponent()->GetPhysicsAsset() != nullptr);
			}
			else if (Key == static_cast<int32>(EKeyCode::L))
			{
				TestCharacter->StopRagdoll();
				KRS_LOG(Info, "[RagdollInput] L stop, active={}",
					TestCharacter->GetSkeletalMeshComponent()->IsRagdollActive());
			}
		}
	}
	if (!bInputAllowed)
		return;
	if (!bJustPressed || !PlayerCameraManager) return;

	if (Key == static_cast<int32>(EKeyCode::F6))
	{
		UClass* ShakeClass = UCameraShakeBase::StaticClass();
		auto* Settings = static_cast<UCameraShakeBase*>(
			ShakeClass->GetDefaultObject());

		if (!Settings) return;

		// 새 Shake를 생성할 때 복사할 테스트용 기본 설정.
		Settings->Duration = 1.0f;
		Settings->BlendInTime = 0.05f;
		Settings->BlendOutTime = 0.3f;

		Settings->RotationPitch.Amplitude = 2.0f;
		Settings->RotationPitch.Frequency = 10.0f;

		Settings->RotationYaw.Amplitude = 1.0f;
		Settings->RotationYaw.Frequency = 13.0f;

		// 이전 테스트를 끊고 새로 실행한다.
		PlayerCameraManager->StopAllCameraShakes(true);
		PlayerCameraManager->StartCameraShake(ShakeClass, 1.0f);

	}
	else if (Key == static_cast<int32>(EKeyCode::F7))
	{
		PlayerCameraManager->StopAllCameraShakes(true);
	}
}

void APlayerController::InputAxis(EGameInputAxis Axis, float Delta)
{
	if (!IsLocalController()) return;
	if (UsesFreeCursorInput() && !bRightDragLookActive) return;
	if (Axis == EGameInputAxis::MouseX) MouseAxisX += Delta;
	else if (Axis == EGameInputAxis::MouseY) MouseAxisY += Delta;
}

void APlayerController::SetHUD(AGameHUD* InHUD)
{
	if (!IsLocalController() && InHUD != nullptr)
	{
		return;
	}
	HUD = InHUD;
}

void APlayerController::ClearInputState()
{
	EndRightDragLook();
	const bool bClientWorld = GetWorld() && GetWorld()->IsNetClient();
	if (PossessedPawn)
	{
		if (ATestCharacter* Character = Cast<ATestCharacter>(PossessedPawn)) Character->StopAim();
		if (!bClientWorld)
		{
			if (ACharacter* Character = Cast<ACharacter>(PossessedPawn)) Character->StopJumping();
			PossessedPawn->ConsumeMovementInputVector();
		}
	}
	std::memset(bKeyDown, 0, sizeof(bKeyDown));
	MouseAxisX = MouseAxisY = 0.0f;
}
void APlayerController::SpawnPlayerCameraManager()
{
	// 중복생성방지
	if (!IsLocalController() || PlayerCameraManager || !GetWorld()) return;

	UWorld* World = GetWorld();
	PlayerCameraManager = World->IsNetClient()
		? Cast<APlayerCameraManager>(World->SpawnClientPresentationActor(APlayerCameraManager::StaticClass()))
		: World->SpawnActor<APlayerCameraManager>();
	if (PlayerCameraManager) PlayerCameraManager->InitializeFor(this);
}
void APlayerController::UpdateCameraManager(float DeltaTime)
{
	if (IsLocalController() && PlayerCameraManager)
	{
		PlayerCameraManager->UpdateCamera(DeltaTime);
	}
}

void APlayerController::GetAudioListenerPosition(FVector& OutLocation, FVector& OutFrontDir, FVector& OutRightDir) const
{
	FVector Location(0.0f, 0.0f, 0.0f);
	FRotator Rotation = ControlRotation;
	if (PlayerCameraManager)
	{
		const FMinimalViewInfo& POV = PlayerCameraManager->GetCameraCachePOV();
		Location = POV.Location;
		Rotation = POV.Rotation;
	}
	else if (PossessedPawn)
	{
		Location = PossessedPawn->GetActorLocation();
	}
	const FQuat Quat = Rotation.Quaternion();
	OutLocation = Location;
	OutFrontDir = Quat.GetForwardVector();
	OutRightDir = Quat.GetRightVector();
}

void APlayerController::SetCursorMode(ECursorMode Mode)
{
	if (!IsLocalController()) return;
	if (Mode == ECursorMode::Locked && UsesFreeCursorInput())
		SetPlayerMouseMode(EPlayerMouseMode::Default);

	EndRightDragLook();
	CursorMode = Mode;
	MouseAxisX = MouseAxisY = 0.0f;
	if (GEngine)
		GEngine->SetGameMouseCapture(GetWorld(), Mode == ECursorMode::Locked);
}

void APlayerController::SetPlayerMouseMode(EPlayerMouseMode Mode)
{
	if (!IsLocalController()) return;
	if (PlayerMouseMode == Mode)
		return;
	
	ClearInputState();

	if (Mode == EPlayerMouseMode::RightDragLook)
		SetCursorMode(ECursorMode::Free);

	PlayerMouseMode = Mode;
}

bool APlayerController::BeginRightDragLook()
{
	if (!IsLocalController())
		return false;
	UWorld* World = GetWorld();
	if (!UsesFreeCursorInput() || bRightDragLookActive ||
		!PossessedPawn || !World || World->IsPaused() || !GEngine)
	{
		return false;
	}
	if (!World->AllowsMouseCapture()) return false;

	const AGameMode* GameMode = World->GetGameMode();
	if (GameMode && !GameMode->AllowsPlayerControllerInput())
		return false;

	MouseAxisX = MouseAxisY = 0.0f;
	bRightDragLookActive = GEngine->SetGameMouseCapture(World, true);
	return bRightDragLookActive;
}

void APlayerController::EndRightDragLook()
{
	if (!bRightDragLookActive)
		return;

	bRightDragLookActive = false;
	MouseAxisX = MouseAxisY = 0.0f;

	if (GEngine)
		GEngine->SetGameMouseCapture(GetWorld(), false);
}

void APlayerController::EndPlay()
{
	SetPlayerMouseMode(EPlayerMouseMode::Default);
	if (CursorMode == ECursorMode::Locked)
		SetCursorMode(ECursorMode::Free);
	Super::EndPlay();
}

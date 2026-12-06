#include "EnginePCH.h"
#include "Game/Survivor/SurvivorPlayerController.h"
#include "Game/EscapeHUD.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Engine/World.h"
#include "Engine/GameplayStatics.h"
#include "Game/Lobby/CoopGameInstance.h"
#include "GameFramework/Actor/ChargerZombie.h"
#include "GameFramework/Actor/HunterZombie.h"
#include "GameFramework/Actor/JockeyZombie.h"
#include "GameFramework/Actor/SmokerZombie.h"
#include "GameFramework/Actor/SpitterZombie.h"
#include "GameFramework/Actor/TankZombie.h"
#include "GameFramework/GameMode.h"
#include <chrono>

namespace
{
	using EAction = ELanSurvivorAction;
	constexpr int32 KeyOf(EKeyCode Key) { return static_cast<int32>(Key); }

	// [InputDiag] 맵 이동 뒤 입력이 안 먹는 문제 추적용 임시 로그. 원인을 찾으면 지운다
	bool InputDiagAllowed(double& LastTime)
	{
		const double Now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
		if (Now - LastTime < 1.0) return false;
		LastTime = Now;
		return true;
	}
	double LastLocalInputDiag = 0.0;
	double LastServerInputDiag = 0.0;

	struct FHeldAction
	{
		EKeyCode Key;
		EAction Press;
		EAction Release;
	};

	constexpr FHeldAction HeldActions[] = {
		{ EKeyCode::LButton, EAction::PrimaryOn, EAction::PrimaryOff },
		{ EKeyCode::RButton, EAction::SecondaryOn, EAction::SecondaryOff },
		{ EKeyCode::MButton, EAction::AimOn, EAction::AimOff },
		{ EKeyCode::E, EAction::InteractOn, EAction::InteractOff },
		{ EKeyCode::Space, EAction::JumpOn, EAction::JumpOff },
	};
}

void ASurvivorPlayerController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}

void ASurvivorPlayerController::InputKey(int32 Key, bool bDown)
{
	if (!IsLocalController() || Key < 0 || Key >= 256) return;
	if (auto* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(GetWorld())))
		if (Instance->IsIntroPending()) return;
	if (bDown && (Key == KeyOf(EKeyCode::W) || Key == KeyOf(EKeyCode::LButton) || Key == KeyOf(EKeyCode::Space)) &&
		InputDiagAllowed(LastLocalInputDiag))
	{
		const ASurvivorCharacter* Survivor = GetSurvivor();
		const UWorld* World = GetWorld();
		KRS_LOG(Info, "[InputDiag] local key={} pawn={} netId={} client={} menu={} freeCursor={} allowed={} offer={} locked={} paused={}",
			Key, Survivor ? Survivor->GetName() : FString("none"), GetNetPlayerId(), World && World->IsNetClient(),
			bAugmentMenuOpen, UsesFreeCursorInput(), IsInputAllowed(), Survivor && Survivor->HasAugmentOffer(),
			Survivor && Survivor->IsInputLocked(), World && World->IsPaused());
	}
	// 증강 목록은 누르는 동안만 보인다. 놓기는 증강 선택 창이 열려 있어도 받아야 목록이 켜진 채로 남지 않는다
	if (Key == KeyOf(EKeyCode::Tab))
	{
		bAugmentListOpen = bDown && !bAugmentMenuOpen && !bControlsGuideOpen && !bDeveloperOverlayOpen && !bPauseMenuOpen;
		return;
	}
	if (bPauseMenuOpen) return;
	if (bAugmentMenuOpen) return;
	// 개발자 모드는 죽어 있어도 연다 (치트 패널의 즉시 부활)
	if (Key == KeyOf(EKeyCode::Tilde))
	{
		if (bDown && !bControlsGuideOpen) SetDeveloperOverlayOpen(!bDeveloperOverlayOpen);
		return;
	}
	if (const ASurvivorCharacter* Survivor = GetSurvivor(); bDown && Survivor && Survivor->IsSurvivorDead()) return;
	if (bDeveloperOverlayOpen) return;

	if (Key == KeyOf(EKeyCode::F1))
	{
		if (bDown)
		{
			bAugmentListOpen = false;
			AEscapeHUD* EscapeHUD = Cast<AEscapeHUD>(GetHUD());
			bControlsGuideOpen = EscapeHUD && EscapeHUD->ToggleControlsGuide();
			if (bControlsGuideOpen) ClearInputState();
		}
		return;
	}
	if (bControlsGuideOpen) return;

	// 기본 컨트롤러에서는 F가 공격 키이므로 여기서 처리한다.
	if (Key == KeyOf(EKeyCode::F))
	{
		const bool bPressed = bDown && !bFlashlightKeyDown;
		bFlashlightKeyDown = bDown;
		if (bPressed && IsInputAllowed()) QueueAction(EAction::ToggleFlashlight);
		return;
	}

	if (Key == KeyOf(EKeyCode::F6))
	{
		const bool bPressed = bDown && !bFreezeKeyDown;
		bFreezeKeyDown = bDown;
		if (bPressed) QueueAction(EAction::ToggleZombieFreeze);
		return;
	}

	const bool bChanged = bDown != IsKeyDown(Key);
	const auto IsCrouchHeld = [this]()
	{
		return IsKeyDown(KeyOf(EKeyCode::Control)) || IsKeyDown(KeyOf(EKeyCode::LControl)) ||
			IsKeyDown(KeyOf(EKeyCode::RControl));
	};
	const bool bWasCrouching = IsCrouchHeld();
	Super::InputKey(Key, bDown);

	// 디버그 비행 중 Q 상승, E 하강. 슬롯·상호작용 입력은 막는다
	if (Key == KeyOf(EKeyCode::Q) || Key == KeyOf(EKeyCode::E))
	{
		ASurvivorCharacter* Survivor = GetSurvivor();
		if (Survivor && Survivor->IsDebugFly())
		{
			Survivor->SetDebugFlyInput((IsKeyDown(KeyOf(EKeyCode::Q)) ? 1.0f : 0.0f) - (IsKeyDown(KeyOf(EKeyCode::E)) ? 1.0f : 0.0f));
			return;
		}
	}

	if (!bChanged) return;

	if (bWasCrouching != IsCrouchHeld())
		QueueAction(bWasCrouching ? EAction::CrouchOff : EAction::CrouchOn);

	for (const FHeldAction& Binding : HeldActions)
	{
		if (Key == KeyOf(Binding.Key))
		{
			QueueAction(bDown ? Binding.Press : Binding.Release);
			return;
		}
	}

	if (!bDown || !IsInputAllowed()) return;
	if (Key == KeyOf(EKeyCode::R)) QueueAction(EAction::Reload);
	else if (Key == KeyOf(EKeyCode::Q)) QueueAction(EAction::LastSlot);
	else if (Key == KeyOf(EKeyCode::F7)) QueueAction(EAction::SpawnZombie);
	else if (Key == KeyOf(EKeyCode::F5))
	{
		if (ASurvivorCharacter* Survivor = GetSurvivor()) Survivor->OnToggleDebugView();
	}
	else if (Key == KeyOf(EKeyCode::C))
	{
		if (ASurvivorCharacter* Survivor = GetSurvivor()) Survivor->OnDebugCycleCharacter();
	}
	else if (Key >= KeyOf(EKeyCode::Num1) && Key <= KeyOf(EKeyCode::Num5))
	{
		QueueAction(static_cast<EAction>(static_cast<int32>(EAction::Slot1) + Key - KeyOf(EKeyCode::Num1)));
	}
}

void ASurvivorPlayerController::InputAxis(EGameInputAxis Axis, float Delta)
{
	if (auto* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(GetWorld())))
		if (Instance->IsIntroPending()) return;
	if (bAugmentMenuOpen || bDeveloperOverlayOpen || bPauseMenuOpen) return;
	if (bControlsGuideOpen) return;

	if (Axis == EGameInputAxis::MouseWheel)
	{
		if (Delta != 0.0f && IsInputAllowed())
			QueueAction(Delta > 0.0f ? EAction::WheelNext : EAction::WheelPrev);
		return;
	}

	if (ASurvivorCharacter* Survivor = GetSurvivor())
	{
		if (Survivor->IsOrbitCamera())
		{
			if (!IsLocalController() || (UsesFreeCursorInput() && !IsRightDragLookActive())) return;
			if (Axis == EGameInputAxis::MouseX)
			{
				Survivor->AddOrbitInput(Delta, 0.0f);
				return;
			}
			if (Axis == EGameInputAxis::MouseY)
			{
				Survivor->AddOrbitInput(0.0f, Delta);
				return;
			}
		}
	}

	Super::InputAxis(Axis, Delta);
}

void ASurvivorPlayerController::ClearInputState()
{
	for (const FHeldAction& Binding : HeldActions)
	{
		if (IsKeyDown(KeyOf(Binding.Key))) QueueAction(Binding.Release);
	}
	if (IsKeyDown(KeyOf(EKeyCode::Control)) || IsKeyDown(KeyOf(EKeyCode::LControl)) ||
		IsKeyDown(KeyOf(EKeyCode::RControl)))
		QueueAction(EAction::CrouchOff);

	bFlashlightKeyDown = false;
	bAugmentListOpen = false;
	bFreezeKeyDown = false;
	Super::ClearInputState();
}

void ASurvivorPlayerController::SetAugmentMenuOpen(bool bOpen)
{
	if (!IsLocalController() || bAugmentMenuOpen == bOpen) return;
	if (bOpen) { SetDeveloperOverlayOpen(false); SetPauseMenuOpen(false); }
	bAugmentMenuOpen = bOpen;
	SetMenuCursor(bOpen);
}

void ASurvivorPlayerController::SetDeveloperOverlayOpen(bool bOpen)
{
	if (!IsLocalController() || bDeveloperOverlayOpen == bOpen) return;
	auto* EscapeHUD = Cast<AEscapeHUD>(GetHUD());
	if (bOpen && (!EscapeHUD || !EscapeHUD->SetDeveloperOverlayVisible(true))) return;
	if (!bOpen && EscapeHUD) EscapeHUD->SetDeveloperOverlayVisible(false);

	bDeveloperOverlayOpen = bOpen;
	SetMenuCursor(bOpen);
}

bool ASurvivorPlayerController::HandleEscapeKey()
{
	// 게임 맵(EscapeHUD)에서만 메뉴를 연다. 메인 메뉴·로비에서는 기존처럼 뷰포트가 종료를 처리한다
	if (!IsLocalController() || !Cast<AEscapeHUD>(GetHUD())) return false;
	// 열린 창이 있으면 그 창부터 닫는다 (UE의 UI 스택처럼 위에 있는 것부터)
	if (bPauseMenuOpen) { SetPauseMenuOpen(false); return true; }
	if (bDeveloperOverlayOpen) { SetDeveloperOverlayOpen(false); return true; }
	if (bControlsGuideOpen)
	{
		if (auto* EscapeHUD = Cast<AEscapeHUD>(GetHUD())) bControlsGuideOpen = EscapeHUD->ToggleControlsGuide();
		return true;
	}
	// 증강 선택 중에는 메뉴를 열지 않는다 (선택 창이 커서를 쓰고 있다)
	if (bAugmentMenuOpen) return true;
	SetPauseMenuOpen(true);
	return true;
}

void ASurvivorPlayerController::SetPauseMenuOpen(bool bOpen)
{
	if (!IsLocalController() || bPauseMenuOpen == bOpen) return;
	auto* EscapeHUD = Cast<AEscapeHUD>(GetHUD());
	if (bOpen && (!EscapeHUD || !EscapeHUD->SetPauseMenuVisible(true))) return;
	if (!bOpen && EscapeHUD) EscapeHUD->SetPauseMenuVisible(false);
	bAugmentListOpen = false;
	bPauseMenuOpen = bOpen;
	SetMenuCursor(bOpen);
}

void ASurvivorPlayerController::SetMenuCursor(bool bOpen)
{
	ClearInputState();
	if (bOpen)
	{
		bPreviousFreeCursorInput = UsesFreeCursorInput();
		PreviousMenuCursorMode = GetCursorMode();
		SetPlayerMouseMode(EPlayerMouseMode::RightDragLook);
		SetCursorMode(ECursorMode::Free);
	}
	else
	{
		SetPlayerMouseMode(bPreviousFreeCursorInput ? EPlayerMouseMode::RightDragLook : EPlayerMouseMode::Default);
		SetCursorMode(PreviousMenuCursorMode);
	}
}

void ASurvivorPlayerController::QueueAction(EAction Action)
{
	if (GetWorld() && GetWorld()->IsNetClient())
	{
		if (GetSurvivor()) PendingActions.Add(Action);
		return;
	}
	HandleAction(Action);
}

FLanPlayerInputCommand ASurvivorPlayerController::ReadLocalInputCommand(float DeltaTime)
{
	FLanPlayerInputCommand Command = Super::ReadLocalInputCommand(DeltaTime);
	if (auto* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(GetWorld())))
		if (Instance->IsIntroPending())
		{
			Command.Forward = Command.Right = Command.Up = Command.YawDelta = Command.PitchDelta = 0.0f;
			PendingActions.Reset();
			return Command;
		}
	if (const ASurvivorCharacter* Survivor = GetSurvivor(); Survivor && Survivor->IsInputLocked())
		Command.Forward = Command.Right = Command.Up = Command.YawDelta = Command.PitchDelta = 0.0f;
	const int32 Count = std::min(PendingActions.Num(), LanMaxSurvivorActions);
	for (int32 Index = 0; Index < Count; ++Index)
		Command.SurvivorActions.Add(PendingActions[Index]);
	if (Count > 0) PendingActions.RemoveAt(0, Count);
	return Command;
}

bool ASurvivorPlayerController::ApplyInputCommand(const FLanPlayerInputCommand& Command, float DeltaTime)
{
	const ASurvivorCharacter* Survivor = GetSurvivor();
	if (Survivor && Survivor->IsInputLocked())
	{
		FLanPlayerInputCommand LockedInput = Command;
		LockedInput.Forward = LockedInput.Right = LockedInput.Up = LockedInput.YawDelta = LockedInput.PitchDelta = 0.0f;
		if (!Super::ApplyInputCommand(LockedInput, DeltaTime)) return false;
	}
	else if (!Super::ApplyInputCommand(Command, DeltaTime))
	{
		if ((Command.Forward != 0.0f || Command.Right != 0.0f || !Command.SurvivorActions.IsEmpty()) &&
			InputDiagAllowed(LastServerInputDiag))
		{
			KRS_LOG(Warning, "[InputDiag] server rejected input: controller={} pawn={} netId={} cmdId={} seq={} lastSeq={}",
				GetName(), GetPawn() ? GetPawn()->GetName() : FString("none"), GetNetPlayerId(), Command.PlayerId,
				Command.InputSequence, GetLastProcessedInputSequence());
		}
		return false;
	}
	for (EAction Action : Command.SurvivorActions)
		HandleAction(Action);
	return true;
}

void ASurvivorPlayerController::HandleAction(EAction Action)
{
	ASurvivorCharacter* Survivor = GetSurvivor();
	if (!Survivor) return;

	// 입력이 막힌 동안에도 버튼을 놓으면 연사·상호작용을 종료한다
	switch (Action)
	{
	case EAction::PrimaryOff: Survivor->OnPrimary(false); return;
	case EAction::SecondaryOff: Survivor->OnSecondary(false); return;
	case EAction::AimOff: Survivor->OnAim(false); return;
	case EAction::InteractOff: Survivor->OnInteract(false); return;
	case EAction::CrouchOff: Survivor->OnCrouch(false); return;
	case EAction::JumpOff: Survivor->StopJumping(); return;
	default: break;
	}

	// 개발자 모드 명령은 붙잡혀 입력이 막힌 동안에도 받는다 (붙잡은 특수 좀비 제거 등)
	if (Action >= EAction::GiveWeaponFirst && Action <= EAction::GiveWeaponLast)
	{
		const int32 Item = static_cast<int32>(EItemId::Pistol) + static_cast<int32>(Action) - static_cast<int32>(EAction::GiveWeaponFirst);
		Survivor->OnDebugGiveWeapon(static_cast<EItemId>(Item));
		return;
	}
	switch (Action)
	{
	case EAction::KillTargetingSpecials: Survivor->OnDebugKillTargetingSpecials(); return;
	case EAction::TravelL4DCity: Survivor->OnDebugTravel("L4DCity"); return;
	case EAction::TravelL4DCity2: Survivor->OnDebugTravel("L4DCity2"); return;
	case EAction::SetFinaleRadioTenSeconds: Survivor->OnDebugSetFinaleRadioSeconds(10.0f); return;
	case EAction::CheatHeal: Survivor->OnDebugHeal(); return;
	case EAction::CheatRevive: Survivor->OnDebugRevive(); return;
	default: break;
	}

	if (!IsInputAllowed()) return;
	if (Action >= EAction::GrantAugmentFirst && Action < EAction::ToggleFlashlight)
	{
		const int32 Id = static_cast<int32>(Action) - static_cast<int32>(EAction::GrantAugmentFirst) + 1;
		Survivor->OnDebugGrantAugment(static_cast<EEscapeAugment>(Id));
		return;
	}

	switch (Action)
	{
	case EAction::PrimaryOn: Survivor->OnPrimary(true); break;
	case EAction::SecondaryOn: Survivor->OnSecondary(true); break;
	case EAction::AimOn: Survivor->OnAim(true); break;
	case EAction::InteractOn: Survivor->OnInteract(true); break;
	case EAction::CrouchOn: Survivor->OnCrouch(true); break;
	case EAction::JumpOn: Survivor->Jump(); break;
	case EAction::Reload: Survivor->OnReload(); break;
	case EAction::ToggleFlashlight: Survivor->OnToggleFlashlight(); break;
	case EAction::LastSlot: Survivor->OnLastSlot(); break;
	case EAction::Slot1: case EAction::Slot2: case EAction::Slot3: case EAction::Slot4: case EAction::Slot5:
		Survivor->OnSelectSlot(static_cast<int32>(Action) - static_cast<int32>(EAction::Slot1));
		break;
	case EAction::WheelNext: Survivor->OnWheel(1); break;
	case EAction::WheelPrev: Survivor->OnWheel(-1); break;
	case EAction::SpawnZombie: Survivor->OnDebugSpawnZombie(); break;
	case EAction::SpawnAugmentPickup: Survivor->OnDebugSpawnAugmentPickup(); break;
	case EAction::ToggleZombieFreeze: Survivor->OnDebugToggleZombieFreeze(); break;
	case EAction::SpawnSmoker: Survivor->OnDebugSpawnZombie(ASmokerZombie::StaticClass()); break;
	case EAction::SpawnHunter: Survivor->OnDebugSpawnZombie(AHunterZombie::StaticClass()); break;
	case EAction::SpawnSpitter: Survivor->OnDebugSpawnZombie(ASpitterZombie::StaticClass()); break;
	case EAction::SpawnCharger: Survivor->OnDebugSpawnZombie(AChargerZombie::StaticClass()); break;
	case EAction::SpawnTank: Survivor->OnDebugSpawnZombie(ATankZombie::StaticClass()); break;
	case EAction::SpawnJockey: Survivor->OnDebugSpawnZombie(AJockeyZombie::StaticClass()); break;
	case EAction::SelectNick: case EAction::SelectCoach: case EAction::SelectRochelle: case EAction::SelectEllis:
		Survivor->SetSurvivorCharacterIndex(static_cast<int32>(Action) - static_cast<int32>(EAction::SelectNick));
		break;
	default: break;
	}
}

ASurvivorCharacter* ASurvivorPlayerController::GetSurvivor() const
{
	return Cast<ASurvivorCharacter>(GetPawn());
}

bool ASurvivorPlayerController::IsInputAllowed() const
{
	UWorld* World = GetWorld();
	if (!World || World->IsPaused()) return false;
	if (auto* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(World)))
		if (Instance->IsIntroPending()) return false;
	if (const ASurvivorCharacter* Survivor = GetSurvivor(); Survivor && Survivor->IsInputLocked()) return false;
	const AGameMode* GameMode = World->GetGameMode();
	return !GameMode || GameMode->AllowsPlayerControllerInput();
}

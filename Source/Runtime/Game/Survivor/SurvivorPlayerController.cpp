#include "EnginePCH.h"
#include "Game/Survivor/SurvivorPlayerController.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Engine/World.h"
#include "GameFramework/GameMode.h"

namespace
{
	using EAction = ELanSurvivorAction;
	constexpr int32 KeyOf(EKeyCode Key) { return static_cast<int32>(Key); }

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

void ASurvivorPlayerController::InputKey(int32 Key, bool bDown)
{
	if (!IsLocalController() || Key < 0 || Key >= 256) return;
	if (bAugmentMenuOpen) return;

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
	if (bAugmentMenuOpen) return;
	if (Axis == EGameInputAxis::MouseWheel)
	{
		if (Delta != 0.0f && IsInputAllowed())
			QueueAction(Delta > 0.0f ? EAction::WheelNext : EAction::WheelPrev);
		return;
	}

	if (ASurvivorCharacter* Survivor = GetSurvivor())
	{
		if (Survivor->IsDebugOrbitCamera())
		{
			if (Axis == EGameInputAxis::MouseX)
			{
				Survivor->AddDebugOrbitInput(Delta, 0.0f);
				return;
			}
			if (Axis == EGameInputAxis::MouseY)
			{
				Survivor->AddDebugOrbitInput(0.0f, Delta);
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

	bFreezeKeyDown = false;
	Super::ClearInputState();
}

void ASurvivorPlayerController::SetAugmentMenuOpen(bool bOpen)
{
	if (!IsLocalController() || bAugmentMenuOpen == bOpen) return;
	ClearInputState();
	bAugmentMenuOpen = bOpen;
	if (bOpen)
	{
		bPreviousFreeCursorInput = UsesFreeCursorInput();
		PreviousAugmentCursorMode = GetCursorMode();
		SetPlayerMouseMode(EPlayerMouseMode::RightDragLook);
		SetCursorMode(ECursorMode::Free);
	}
	else
	{
		SetPlayerMouseMode(bPreviousFreeCursorInput ? EPlayerMouseMode::RightDragLook : EPlayerMouseMode::Default);
		SetCursorMode(PreviousAugmentCursorMode);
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
	else if (!Super::ApplyInputCommand(Command, DeltaTime)) return false;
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

	if (!IsInputAllowed()) return;
	switch (Action)
	{
	case EAction::PrimaryOn: Survivor->OnPrimary(true); break;
	case EAction::SecondaryOn: Survivor->OnSecondary(true); break;
	case EAction::AimOn: Survivor->OnAim(true); break;
	case EAction::InteractOn: Survivor->OnInteract(true); break;
	case EAction::CrouchOn: Survivor->OnCrouch(true); break;
	case EAction::JumpOn: Survivor->Jump(); break;
	case EAction::Reload: Survivor->OnReload(); break;
	case EAction::LastSlot: Survivor->OnLastSlot(); break;
	case EAction::Slot1: case EAction::Slot2: case EAction::Slot3: case EAction::Slot4: case EAction::Slot5:
		Survivor->OnSelectSlot(static_cast<int32>(Action) - static_cast<int32>(EAction::Slot1));
		break;
	case EAction::WheelNext: Survivor->OnWheel(1); break;
	case EAction::WheelPrev: Survivor->OnWheel(-1); break;
	case EAction::SpawnZombie: Survivor->OnDebugSpawnZombie(); break;
	case EAction::ToggleZombieFreeze: Survivor->OnDebugToggleZombieFreeze(); break;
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
	if (const ASurvivorCharacter* Survivor = GetSurvivor(); Survivor && Survivor->IsInputLocked()) return false;
	const AGameMode* GameMode = World->GetGameMode();
	return !GameMode || GameMode->AllowsPlayerControllerInput();
}

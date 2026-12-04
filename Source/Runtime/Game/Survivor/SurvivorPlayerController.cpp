#include "EnginePCH.h"
#include "Game/Survivor/SurvivorPlayerController.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Engine/World.h"
#include "GameFramework/GameMode.h"

namespace
{
	constexpr int32 KeyOf(EKeyCode Key) { return static_cast<int32>(Key); }

	bool IsCtrlKey(int32 Key)
	{
		return Key == KeyOf(EKeyCode::Control) || Key == KeyOf(EKeyCode::LControl) || Key == KeyOf(EKeyCode::RControl);
	}
}

void ASurvivorPlayerController::InputKey(int32 Key, bool bDown)
{
	if (Key < 0 || Key >= 256) return;

	// F6: 엔진 PlayerController는 F6에 테스트용 화면 흔들기가 걸려 있다. Super로 넘기지 않고 여기서 끝낸다
	if (Key == KeyOf(EKeyCode::F6))
	{
		const bool bFreezePressed = bDown && !bFreezeKeyDown;
		bFreezeKeyDown = bDown;
		ASurvivorCharacter* FreezeSurvivor = GetSurvivor();
		if (bFreezePressed && FreezeSurvivor && IsInputAllowed())
			FreezeSurvivor->OnDebugToggleZombieFreeze();
		return;
	}

	// Super가 키 상태를 갱신하므로 눌림 순간 판정은 호출 전에 잡아 둔다
	const bool bJustPressed = bDown && !IsKeyDown(Key);
	const bool bJustReleased = !bDown && IsKeyDown(Key);

	// WASD 등 이동 키 상태는 부모가 기록한다. Space 놓기의 StopJumping도 부모가 처리한다
	Super::InputKey(Key, bDown);

	ASurvivorCharacter* Survivor = GetSurvivor();
	if (!Survivor) return;

	// 누르는 동안 유지되는 입력: 누를 때는 입력 허용일 때만, 놓기는 항상 전달해 눌린 채로 남지 않게 한다
	const auto HoldInput = [&](void (ASurvivorCharacter::*Handler)(bool))
	{
		if (bJustPressed && IsInputAllowed()) (Survivor->*Handler)(true);
		else if (bJustReleased) (Survivor->*Handler)(false);
	};

	if (Key == KeyOf(EKeyCode::LButton))      HoldInput(&ASurvivorCharacter::OnPrimary);
	else if (Key == KeyOf(EKeyCode::RButton)) HoldInput(&ASurvivorCharacter::OnSecondary);
	else if (Key == KeyOf(EKeyCode::MButton)) HoldInput(&ASurvivorCharacter::OnAim);
	else if (Key == KeyOf(EKeyCode::E))       HoldInput(&ASurvivorCharacter::OnInteract);
	else if (IsCtrlKey(Key))                  HoldInput(&ASurvivorCharacter::OnCrouch);

	if (!bJustPressed || !IsInputAllowed()) return;

	if (Key == KeyOf(EKeyCode::Space))
		Survivor->Jump();   // 부모는 Sword/TestCharacter만 점프시킨다
	else if (Key == KeyOf(EKeyCode::R))
		Survivor->OnReload();
	else if (Key == KeyOf(EKeyCode::Q))
		Survivor->OnLastSlot();
	else if (Key == KeyOf(EKeyCode::F5))
		Survivor->OnToggleDebugView();
	else if (Key == KeyOf(EKeyCode::F7))
		Survivor->OnDebugSpawnZombie();
	else if (Key >= KeyOf(EKeyCode::Num1) && Key <= KeyOf(EKeyCode::Num5))
		Survivor->OnSelectSlot(Key - KeyOf(EKeyCode::Num1));
}

void ASurvivorPlayerController::InputAxis(EGameInputAxis Axis, float Delta)
{
	if (Axis == EGameInputAxis::MouseWheel)
	{
		if (Delta != 0.0f && IsInputAllowed())
		{
			if (ASurvivorCharacter* Survivor = GetSurvivor())
				Survivor->OnWheel(Delta > 0.0f ? 1 : -1);
		}
		return;
	}
	Super::InputAxis(Axis, Delta);
}

void ASurvivorPlayerController::ClearInputState()
{
	if (ASurvivorCharacter* Survivor = GetSurvivor())
	{
		if (IsKeyDown(KeyOf(EKeyCode::LButton))) Survivor->OnPrimary(false);
		if (IsKeyDown(KeyOf(EKeyCode::RButton))) Survivor->OnSecondary(false);
		if (IsKeyDown(KeyOf(EKeyCode::MButton))) Survivor->OnAim(false);
		if (IsKeyDown(KeyOf(EKeyCode::E)))       Survivor->OnInteract(false);
		if (IsKeyDown(KeyOf(EKeyCode::Control)) || IsKeyDown(KeyOf(EKeyCode::LControl)) ||
			IsKeyDown(KeyOf(EKeyCode::RControl)))
			Survivor->OnCrouch(false);
	}
	Super::ClearInputState();
}

ASurvivorCharacter* ASurvivorPlayerController::GetSurvivor() const
{
	return Cast<ASurvivorCharacter>(GetPawn());
}

bool ASurvivorPlayerController::IsInputAllowed() const
{
	UWorld* World = GetWorld();
	if (!World || World->IsPaused()) return false;
	const AGameMode* GameMode = World->GetGameMode();
	return !GameMode || GameMode->AllowsPlayerControllerInput();
}

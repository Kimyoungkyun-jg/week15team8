#pragma once

#include "Input/InputSystem.h"

// PIE and standalone play must forward the same movement keys, including releases.
// Escape is handled separately by each host's play-session controls.
// Ctrl은 WM_KEYDOWN이 VK_CONTROL(EKeyCode::Control)로 보고한다 (Shift와 같음). LControl/RControl은 오지 않는다.
template <typename TReceiver>
void DispatchGameKeyboardInput(TReceiver&& Receive)
{
	constexpr EKeyCode Keys[] = {
		EKeyCode::W, EKeyCode::A, EKeyCode::S, EKeyCode::D,
		EKeyCode::Q, EKeyCode::E, EKeyCode::Space, EKeyCode::Shift,
		EKeyCode::C, EKeyCode::R, EKeyCode::K, EKeyCode::L,
		EKeyCode::Control,
		EKeyCode::Num1, EKeyCode::Num2, EKeyCode::Num3, EKeyCode::Num4, EKeyCode::Num5,
		EKeyCode::F5, EKeyCode::F6, EKeyCode::F7,  // ZombieEscape 디버그: 3인칭 전환, 좀비 정지, 좀비 소환
		// UI 텍스트 박스 편집 키. 글자는 WM_CHAR로 들어오지만 지우기·확정은 키 이벤트로만 온다
		EKeyCode::Backspace, EKeyCode::Enter
	};
	for (EKeyCode Key : Keys)
	{
		if (FInputSystem::IsKeyPressed(Key)) Receive(static_cast<int32>(Key), true);
		if (FInputSystem::IsKeyReleased(Key)) Receive(static_cast<int32>(Key), false);
	}

	// 안내, 손전등, 개발자 오버레이는 프레임 사이의 짧은 입력도 받는다.
	if (FInputSystem::WasKeyPressedThisFrame(EKeyCode::Tilde))
		Receive(static_cast<int32>(EKeyCode::Tilde), true);

	constexpr EKeyCode ToggleKeys[] = { EKeyCode::Tab, EKeyCode::F, EKeyCode::F1 };
	for (EKeyCode Key : ToggleKeys)
	{
		const bool bPressed = FInputSystem::WasKeyPressedThisFrame(Key);
		if (bPressed) Receive(static_cast<int32>(Key), true);
		if (FInputSystem::IsKeyReleased(Key) || (bPressed && !FInputSystem::IsKeyDown(Key)))
			Receive(static_cast<int32>(Key), false);
	}
}

// 게임에 넘기는 마우스 버튼과 그 키 코드. PIE와 독립 실행이 같은 목록을 쓴다.
inline constexpr EMouseButton GameMouseButtons[] = { EMouseButton::Left, EMouseButton::Right, EMouseButton::Middle };

inline int32 GetGameMouseButtonKey(EMouseButton Button)
{
	switch (Button)
	{
	case EMouseButton::Left:   return static_cast<int32>(EKeyCode::LButton);
	case EMouseButton::Right:  return static_cast<int32>(EKeyCode::RButton);
	case EMouseButton::Middle: return static_cast<int32>(EKeyCode::MButton);
	default:                   return -1;
	}
}

// 이번 프레임의 휠 이동량을 칸 단위(위 +1, 아래 -1)로 넘긴다. 움직임이 없으면 호출하지 않는다.
// GetWheelDelta는 에디터 뷰포트 카메라·UCameraComponent가 소비하므로 소비하지 않는 프레임 값을 쓴다.
template <typename TReceiver>
void DispatchGameWheelInput(TReceiver&& Receive)
{
	const int32 Wheel = FInputSystem::GetFrameWheelDelta();
	if (Wheel != 0)
		Receive(static_cast<float>(Wheel) / 120.0f);
}

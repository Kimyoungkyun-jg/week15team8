#pragma once

#include "KeyCode.h"
#include "MouseButton.h"
#include "Core/Types.h"
#include "Core/EngineString.h"
#include <string>

enum class EGameInputAxis : uint8 { MouseX, MouseY, MouseWheel };

class FInputSystem
{
public:
    static bool IsKeyPressed(EKeyCode KeyCode);
    static bool IsKeyReleased(EKeyCode KeyCode);
    static bool IsKeyDown(EKeyCode KeyCode);
    // 한 프레임 안에서 눌렀다 놓은 키도 감지한다.
    static bool WasKeyPressedThisFrame(EKeyCode KeyCode);

    static bool IsMouseDown(EMouseButton MouseButton);
    static bool IsMousePressed(EMouseButton MouseButton);
    static bool IsMouseReleased(EMouseButton MouseButton);

    static void UpdateInputStates();
    static void ClearAllStates();
    static void SyncMousePosition(int32 x, int32 y);
	static void OnRawMouseMove(int32 X, int32 Y);
	static void SetRelativeMouseMode(bool bEnabled);
    static void OnKeyUp(int VirtualKey);
    static void OnMouseUp(EMouseButton MouseButton);
    static void OnKeyDown(int VirtualKey);
	static void OnCharacter(wchar_t Character);
	static FString ConsumeTextInput();
    static void OnMouseDown(EMouseButton MouseButton);
    static void OnMouseMove(int32 x, int32 y);
    static void OnMouseWheelDelta(int32 Wheel);

    static inline int32 GetMouseX() { return MouseX; }
    static inline int32 GetMouseY() { return MouseY; }

    static inline int32 GetMouseDeltaX() { return DeltaX; }
    static inline int32 GetMouseDeltaY() { return DeltaY; }

    static inline int32 GetWheelDelta() 
    { 
        int32 Delta = WheelDelta;
        WheelDelta = 0;
        return Delta;
    }

    // 이번 프레임에 들어온 휠 이동량 (WHEEL_DELTA=120 단위 합). GetWheelDelta와 달리 소비하지 않으므로
    // 에디터 카메라 등 다른 곳이 GetWheelDelta로 먼저 읽어 가도 게임 입력 전달에 그대로 쓸 수 있다.
    static inline int32 GetFrameWheelDelta() { return FrameWheelDelta; }

private:
    FInputSystem() = delete;

    static inline bool bMouseStates[5] = {};
    static inline bool bPrevMouseStates[5] = {};

    static inline bool bKeyStates[256] = {};
    static inline bool bPrevKeyStates[256] = {};
    static inline bool bKeyPressEvents[256] = {};

    static inline int32 MouseX = 0, MouseY = 0;
    static inline int32 PrevMouseX = 0, PrevMouseY = 0;
    static inline int32 DeltaX = 0, DeltaY = 0;

    static inline int32 WheelDelta = 0;
    static inline int32 FrameWheelDelta = 0;
	static inline bool bRelativeMouseMode = false;
	static inline std::wstring PendingCharacters;
};

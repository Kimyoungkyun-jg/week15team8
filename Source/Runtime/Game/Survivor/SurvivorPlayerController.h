#pragma once

#include "GameFramework/PlayerController.h"
#include "SurvivorPlayerController.generated.h"

class ASurvivorCharacter;

// 키 → ASurvivorCharacter 함수 호출만 한다. 규칙은 캐릭터·컴포넌트에 둔다.
//
//   WASD 이동 / 마우스 시점          기본 APlayerController 처리
//   Space 점프   Ctrl 앉기            R 재장전   E 상호작용   Q 이전 슬롯
//   좌클릭 OnPrimary   우클릭 OnSecondary   휠 클릭 OnAim
//   1~5 슬롯 선택   휠 슬롯 변경
//
// TODO 입력 전달: Input/GameKeyboardInput.h의 키 목록에 Num1~Num5, LControl, MButton이 없다.
//      휠은 FInputSystem::GetWheelDelta()로 읽어야 한다. 둘 다 추가해야 이 컨트롤러에 들어온다.
UCLASS()
class ASurvivorPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	virtual void InputKey(int32 Key, bool bDown) override;
	virtual void Tick(float DeltaTime) override;   // 휠 입력 처리

private:
	ASurvivorCharacter* GetSurvivor() const;
};

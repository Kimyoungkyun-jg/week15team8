#pragma once

#include "GameFramework/PlayerController.h"
#include "Network/LanProtocol.h"
#include "SurvivorPlayerController.generated.h"

class ASurvivorCharacter;

// 키 → ASurvivorCharacter 함수 호출만 한다. 규칙은 캐릭터·컴포넌트에 둔다.
//
//   WASD 이동 / 마우스 시점          기본 APlayerController 처리
//   Space 점프   Ctrl 앉기            R 재장전   E 상호작용   Q 이전 슬롯
//   F 손전등 켜기·끄기   F1 조작 방법   Tab(누르는 동안) 획득한 증강 목록
//   좌클릭 OnPrimary   우클릭 OnSecondary   휠 클릭 OnAim
//   1~5 슬롯 선택   휠 슬롯 변경
//
// 입력 전달: Input/GameKeyboardInput.h가 Num1~Num5·Control·MButton을 InputKey로,
//      휠을 InputAxis(MouseWheel, 칸 단위)로 PIE와 독립 실행 양쪽에서 넘긴다.
UCLASS()
class ASurvivorPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	void Tick(float DeltaTime) override;
	virtual void InputKey(int32 Key, bool bDown) override;
	virtual void InputAxis(EGameInputAxis Axis, float Delta) override;   // 휠 → OnWheel
	// 포커스를 잃으면 눌려 있던 버튼의 놓기를 캐릭터에 전달한 뒤 부모가 상태를 비운다
	virtual void ClearInputState() override;
	virtual bool UsesReliableLanInput() const override { return true; }
	virtual bool ApplyInputCommand(const FLanPlayerInputCommand& Command, float DeltaTime) override;
	virtual bool HandleEscapeKey() override;
	void SetPauseMenuOpen(bool bOpen);
	bool IsPauseMenuOpen() const { return bPauseMenuOpen; }
	void SetAugmentMenuOpen(bool bOpen);
	void SetDeveloperOverlayOpen(bool bOpen);
	bool IsAugmentListOpen() const { return bAugmentListOpen; }   // PowerUpSystem.lua가 읽어 목록을 띄운다

protected:
	virtual FLanPlayerInputCommand ReadLocalInputCommand(float DeltaTime) override;

private:
	friend class AEscapeHUD;

	ASurvivorCharacter* GetSurvivor() const;
	bool IsInputAllowed() const;
	void HandleAction(ELanSurvivorAction Action);
	void QueueAction(ELanSurvivorAction Action);
	void SetMenuCursor(bool bOpen);

	TArray<ELanSurvivorAction> PendingActions;
	bool bAugmentMenuOpen = false;
	bool bPreviousFreeCursorInput = false;
	ECursorMode PreviousMenuCursorMode = ECursorMode::Free;

	bool bControlsGuideOpen = false;
	bool bAugmentListOpen = false;   // Tab을 누르고 있는 동안만 true
	bool bDeveloperOverlayOpen = false;
	bool bPauseMenuOpen = false;   // ESC 메뉴. 협동 게임이라 월드는 멈추지 않고 입력만 막는다
	bool bFlashlightKeyDown = false;
	bool bFreezeKeyDown = false;   // F6은 Super로 넘기지 않으므로 눌림 상태를 따로 기억한다
};

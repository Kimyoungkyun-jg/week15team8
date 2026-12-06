#pragma once

#include "Components/ActorComponent.h"
#include "Game/GameTypes.h"
#include <functional>
#include "InventoryComponent.generated.h"

// 슬롯 5개와 슬롯 전환 규칙. 데이터와 규칙만 다루고, 화면 표시·발사는 하지 않는다.
UCLASS()
class UInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UInventoryComponent();

	// 픽업을 집었을 때. 반환값 = 바닥에 떨굴 물건 (없으면 빈 슬롯).
	//   - 같은 총기를 이미 갖고 있으면 교체하지 않는다.
	//       일회용 픽업: 픽업의 장탄 + 탄약만큼 탄약 보충 (최대치까지)
	//       무한 픽업:   FillAmmo와 같다
	//   - 아니면 해당 슬롯에 넣고, 원래 있던 물건을 돌려준다.
	//       무기(총·근접)는 그 슬롯으로 바로 전환한다 (전환 시간 포함). 그 외 물건은 빈 손일 때만 든다
	FInventorySlot Give(const FInventorySlot& Item, bool bFromInfinitePickup);

	bool FillAmmo();                       // 주무기 예비 탄약을 최대치로 채우고 실제로 늘었으면 true
	void AddAmmo(int32 Amount);            // 주무기 탄약 + Amount (최대치까지)

	bool Select(ESlot Slot);               // 1~5번 키. 빈 슬롯이면 무시하고 false
	void SelectNext(int32 Direction);      // 휠. 빈 슬롯은 건너뛴다
	void SelectLast();                     // Q. 직전 슬롯 (비었으면 무시)
	void ConsumeCurrent();                 // 아이템을 다 썼을 때: 비우고 직전 슬롯으로 자동 전환
	void ApplyPresentation(const FInventorySlot (&InSlots)[static_cast<int32>(ESlot::Count)],
		ESlot Slot, bool bSwitching);
	void Clear();                          // 사망
	// 맵 이동: 장비와 현재·직전 슬롯을 복원한다.
	void RestoreSlots(const FInventorySlot (&InSlots)[static_cast<int32>(ESlot::Count)], ESlot InCurrent, ESlot InLast);

	FInventorySlot& GetSlot(ESlot Slot);
	const FInventorySlot& GetSlot(ESlot Slot) const;
	FInventorySlot& GetCurrent() { return GetSlot(CurrentSlot); }
	ESlot GetCurrentSlot() const { return CurrentSlot; }
	ESlot GetLastSlot() const { return LastSlot; }
	bool IsSwitching() const { return SwitchTimeLeft > 0.0f; }   // 전환 0.5초 동안 아무것도 못 쓴다

	// 현재 슬롯이 바뀌었거나 들고 있는 물건이 바뀌었을 때.
	// 받는 쪽: 무기 메시·애니 자세 교체, 재장전 취소
	std::function<void(ESlot)> OnCurrentChanged;

	virtual void TickComponent(float DeltaTime) override;

private:
	void SetCurrent(ESlot Slot);           // 전환 타이머 시작 + OnCurrentChanged

	FInventorySlot Slots[static_cast<int32>(ESlot::Count)];
	ESlot CurrentSlot = ESlot::Secondary;
	ESlot LastSlot = ESlot::None;
	float SwitchTimeLeft = 0.0f;
};

#pragma once

#include "Components/ActorComponent.h"
#include "Game/GameTypes.h"
#include "Math/Vector.h"
#include <functional>
#include "InteractionComponent.generated.h"

// 진행 바 왼쪽 아이콘. 네트워크로 uint8 그대로 보낸다
enum class EInteractionIcon : uint8
{
	Interact,   // 범용 (문, 무전기, 줍기 등)
	Medical,    // 치료·일으키기
	Count
};

// 상호작용 하나. 물체·픽업·빈사 동료·회복 아이템이 이걸 만들어 넘긴다.
struct FInteraction
{
	AActor* Target = nullptr;            // 대상이 세션에서 나가면 진행 중인 행동을 취소한다
	FString Text;                       // 진행 바에 띄울 문구. 예: "일으키는 중", "치료 중"
	EInteractionIcon Icon = EInteractionIcon::Interact;
	float Duration = 0.0f;              // 0이면 누르는 즉시 완료 (UI·멈춤 없음)
	bool bCancelOnZombieHit = true;     // 일으키기만 false
	std::function<void()> OnComplete;
	std::function<void()> OnCancel;     // 예: 부활 대상의 SetBeingRevived(false)
};

// 꾹 눌러서 하는 행동의 진행과 취소를 맡는다.
// 취소 조건
//   1. 누르던 키를 뗐다 (E, 좌클릭, 우클릭 중 시작한 키)
//   2. 외부 충격으로 시작 위치에서 0.1m 넘게 밀려났다 (진행 중에는 직접 이동할 수 없다)
//   3. 좀비에게 맞았다 (bCancelOnZombieHit일 때만)
// 크로스헤어가 대상에서 벗어나는 것은 취소 조건이 아니다.
UCLASS()
class UInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UInteractionComponent();

	// Duration이 0이면 즉시 OnComplete를 부르고 끝난다.
	void Begin(const FInteraction& InInteraction, int32 HoldKey);
	void Release(int32 Key);             // 시작한 키와 같으면 취소
	void Cancel();
	void CancelForTarget(const AActor* Target) { if (bActive && Current.Target == Target) Cancel(); }
	void NotifyDamaged(const FDamageInfo& Info);   // Health의 OnDamaged에서 호출

	bool IsBusy() const { return bActive; }
	void ApplyPresentation(float Progress, const FString& Text, EInteractionIcon Icon)
	{
		bActive = Progress >= 0.0f;
		Elapsed = Progress;
		RequiredTime = 1.0f;
		Current.Text = Text;
		Current.Icon = Icon;
	}
	float GetProgress() const;           // 0~1, 진행 바용
	float GetRequiredTime() const { return RequiredTime; }   // 상호작용 속도를 반영한 실제 걸리는 시간
	const FString& GetText() const { return Current.Text; }
	EInteractionIcon GetIcon() const { return Current.Icon; }

	virtual void TickComponent(float DeltaTime) override;
	// 진행 += DeltaTime / Stats->ApplyTime(InteractSpeed, Duration) (아드레날린이면 2배 빠르게)

private:
	void Finish();

	FInteraction Current;
	bool bActive = false;
	int32 HoldKey = -1;
	float Elapsed = 0.0f;
	float RequiredTime = 0.0f;           // 시작 시점의 상호작용 속도로 계산
	FVector StartLocation;
};

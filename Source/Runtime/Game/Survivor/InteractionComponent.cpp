#include "EnginePCH.h"
#include "Game/Survivor/InteractionComponent.h"
#include "Game/Survivor/StatComponent.h"
#include "GameFramework/Actor.h"

namespace
{
	UStatComponent* FindStats(AActor* Actor)
	{
		if (!Actor) return nullptr;
		for (UActorComponent* Component : Actor->GetComponents())
		{
			if (UStatComponent* Stats = Cast<UStatComponent>(Component))
				return Stats;
		}
		return nullptr;
	}
}

UInteractionComponent::UInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UInteractionComponent::Begin(const FInteraction& InInteraction, int32 InHoldKey)
{
	if (bActive) return;

	// 0초 상호작용: UI·멈춤 없이 즉시 완료
	if (InInteraction.Duration <= 0.0f)
	{
		if (InInteraction.OnComplete) InInteraction.OnComplete();
		return;
	}

	AActor* Owner = GetOwner();

	Current = InInteraction;
	HoldKey = InHoldKey;
	Elapsed = 0.0f;
	StartLocation = Owner ? Owner->GetActorLocation() : FVector();

	// 시작 시점의 상호작용 속도로 한 번만 계산 (아드레날린이면 절반)
	RequiredTime = Current.Duration;
	if (UStatComponent* Stats = FindStats(Owner))
		RequiredTime = Stats->ApplyTime(EStat::InteractSpeed, Current.Duration);

	bActive = true;
}

void UInteractionComponent::Release(int32 Key)
{
	if (bActive && Key == HoldKey) Cancel();
}

void UInteractionComponent::Cancel()
{
	if (!bActive) return;

	// 콜백 안에서 다시 Begin을 불러도 안전하도록 먼저 비활성화하고 복사본을 호출
	std::function<void()> OnCancel = std::move(Current.OnCancel);
	bActive = false;
	HoldKey = -1;
	Elapsed = 0.0f;
	Current = FInteraction();

	if (OnCancel) OnCancel();
}

void UInteractionComponent::NotifyDamaged(const FDamageInfo& Info)
{
	if (bActive && Info.Source == EDamageSource::Zombie && Current.bCancelOnZombieHit) Cancel();
}

float UInteractionComponent::GetProgress() const
{
	if (!bActive || RequiredTime <= 0.0f) return 0.0f;
	const float Progress = Elapsed / RequiredTime;
	return Progress < 0.0f ? 0.0f : (Progress > 1.0f ? 1.0f : Progress);
}

void UInteractionComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);
	if (!bActive) return;

	// 외부 충격으로 시작 위치에서 밀려나면 취소
	if (AActor* Owner = GetOwner())
	{
		if (FVector::Distance(Owner->GetActorLocation(), StartLocation) > GameTuning::InteractCancelDistance)
		{
			Cancel();
			return;
		}
	}

	Elapsed += DeltaTime;
	if (Elapsed >= RequiredTime) Finish();
}

void UInteractionComponent::Finish()
{
	if (!bActive) return;

	std::function<void()> OnComplete = std::move(Current.OnComplete);
	bActive = false;
	HoldKey = -1;
	Elapsed = 0.0f;
	Current = FInteraction();

	if (OnComplete) OnComplete();
}

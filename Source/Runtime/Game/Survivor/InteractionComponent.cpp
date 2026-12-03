#include "EnginePCH.h"
#include "Game/Survivor/InteractionComponent.h"

UInteractionComponent::UInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UInteractionComponent::Begin(const FInteraction& InInteraction, int32 InHoldKey)
{
	// TODO Duration 0이면 즉시 OnComplete. 아니면 StartLocation 저장, RequiredTime 계산
}

void UInteractionComponent::Release(int32 Key)
{
	if (bActive && Key == HoldKey) Cancel();
}

void UInteractionComponent::Cancel()
{
	// TODO bActive = false, OnCancel
}

void UInteractionComponent::NotifyDamaged(const FDamageInfo& Info)
{
	if (bActive && Info.Source == EDamageSource::Zombie && Current.bCancelOnZombieHit) Cancel();
}

float UInteractionComponent::GetProgress() const
{
	if (!bActive || RequiredTime <= 0.0f) return 0.0f;
	return Elapsed / RequiredTime;
}

void UInteractionComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);
	// TODO 진행, 시작 위치에서 InteractCancelDistance 넘게 벗어나면 Cancel, 다 차면 Finish
}

void UInteractionComponent::Finish()
{
	// TODO bActive = false, OnComplete
}

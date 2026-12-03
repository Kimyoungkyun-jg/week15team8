#include "EnginePCH.h"
#include "Game/Survivor/InventoryComponent.h"
#include "Game/ItemTable.h"

UInventoryComponent::UInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

FInventorySlot UInventoryComponent::Give(const FInventorySlot& Item, bool bFromInfinitePickup)
{
	// TODO 헤더 주석 참고
	return FInventorySlot();
}

void UInventoryComponent::FillAmmo()
{
	// TODO
}

void UInventoryComponent::AddAmmo(int32 Amount)
{
	// TODO
}

bool UInventoryComponent::Select(ESlot Slot)
{
	// TODO
	return false;
}

void UInventoryComponent::SelectNext(int32 Direction)
{
	// TODO
}

void UInventoryComponent::SelectLast()
{
	// TODO
}

void UInventoryComponent::ConsumeCurrent()
{
	// TODO
}

void UInventoryComponent::Clear()
{
	// TODO
}

FInventorySlot& UInventoryComponent::GetSlot(ESlot Slot)
{
	const int32 Index = static_cast<int32>(Slot);
	if (Index < 0 || Index >= static_cast<int32>(ESlot::Count))
	{
		static FInventorySlot Dummy;
		Dummy.Reset();
		return Dummy;
	}
	return Slots[Index];
}

const FInventorySlot& UInventoryComponent::GetSlot(ESlot Slot) const
{
	return const_cast<UInventoryComponent*>(this)->GetSlot(Slot);
}

void UInventoryComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);
	// TODO SwitchTimeLeft 감소
}

void UInventoryComponent::SetCurrent(ESlot Slot)
{
	// TODO LastSlot 기록, SwitchTimeLeft = SlotSwitchTime, OnCurrentChanged
}

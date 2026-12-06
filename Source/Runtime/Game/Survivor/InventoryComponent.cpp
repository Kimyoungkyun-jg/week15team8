#include "EnginePCH.h"
#include "Game/Survivor/InventoryComponent.h"
#include "Game/ItemTable.h"
#include "Game/Survivor/SurvivorCharacter.h"

namespace
{
	constexpr int32 InventoryNumSlots = static_cast<int32>(ESlot::Count);

	bool IsValidInventorySlot(ESlot Slot)
	{
		const int32 Index = static_cast<int32>(Slot);
		return Index >= 0 && Index < InventoryNumSlots;
	}
}

UInventoryComponent::UInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

FInventorySlot UInventoryComponent::Give(const FInventorySlot& Item, bool bFromInfinitePickup)
{
	if (Item.IsEmpty()) return FInventorySlot();

	const FItemDef& Def = GetItemDef(Item.Id);
	if (!IsValidInventorySlot(Def.Slot)) return FInventorySlot();

	FInventorySlot& Slot = GetSlot(Def.Slot);

	// 같은 물건을 이미 들고 있으면 교체하지 않는다
	if (Slot.Id == Item.Id)
	{
		if (Def.IsGun())
		{
			if (bFromInfinitePickup)
			{
				FillAmmo();
			}
			else if (Def.Slot == ESlot::Primary)
			{
				// 일회용 픽업: 픽업의 장탄 + 소지 탄약만큼 보충 (권총은 무제한이라 보충할 것이 없다)
				AddAmmo(Item.Clip + Item.Reserve);
			}
			return FInventorySlot();
		}

		// 총이 아닌 같은 물건: 무한 픽업이면 아무 일도 없다 (복제 방지).
		// 일회용 픽업이면 아래에서 그대로 교체한다 (결과적으로 변화 없음).
		if (bFromInfinitePickup) return FInventorySlot();
	}

	const FInventorySlot Previous = Slot;
	Slot = Item;
	if (Slot.Id == EItemId::Pistol)
	{
		const ASurvivorCharacter* Survivor = Cast<ASurvivorCharacter>(GetOwner());
		const int32 Capacity = Survivor ? Survivor->GetMagazineCapacity(Slot.Id) : Def.MagSize;
		Slot.Clip = std::min(Slot.Clip, Capacity);
	}

	if (Def.IsGun() || Def.IsMelee())
	{
		// 무기를 집으면 바로 든다. 같은 슬롯 교체여도 꺼내는 시간은 똑같이 준다
		if (Def.Slot != CurrentSlot)
		{
			SetCurrent(Def.Slot);
		}
		else
		{
			SwitchTimeLeft = GameTuning::SlotSwitchTime;
			if (OnCurrentChanged) OnCurrentChanged(CurrentSlot);
		}
	}
	else if (Def.Slot == CurrentSlot)
	{
		if (OnCurrentChanged) OnCurrentChanged(CurrentSlot);
	}
	else if (GetCurrent().IsEmpty())
	{
		// 빈 손이면 방금 집은 물건을 바로 든다
		SetCurrent(Def.Slot);
	}

	return Previous;
}

bool UInventoryComponent::FillAmmo()
{
	FInventorySlot& Primary = GetSlot(ESlot::Primary);
	if (Primary.IsEmpty()) return false;

	const FItemDef& Def = GetItemDef(Primary.Id);
	if (!Def.IsGun() || Def.HasInfiniteReserve()) return false;

	const bool bReceivedAmmo = Primary.Reserve < Def.MaxReserve;
	Primary.Reserve = Def.MaxReserve;
	return bReceivedAmmo;
}

void UInventoryComponent::AddAmmo(int32 Amount)
{
	if (Amount <= 0) return;

	FInventorySlot& Primary = GetSlot(ESlot::Primary);
	if (Primary.IsEmpty()) return;

	const FItemDef& Def = GetItemDef(Primary.Id);
	if (!Def.IsGun() || Def.HasInfiniteReserve()) return;

	Primary.Reserve += Amount;
	if (Primary.Reserve > Def.MaxReserve) Primary.Reserve = Def.MaxReserve;
}

bool UInventoryComponent::Select(ESlot Slot)
{
	if (!IsValidInventorySlot(Slot)) return false;
	if (Slot == CurrentSlot) return false;
	if (GetSlot(Slot).IsEmpty()) return false;

	SetCurrent(Slot);
	return true;
}

void UInventoryComponent::SelectNext(int32 Direction)
{
	if (Direction == 0) return;
	const int32 Step = Direction > 0 ? 1 : -1;

	int32 Index = static_cast<int32>(CurrentSlot);
	if (!IsValidInventorySlot(CurrentSlot)) Index = 0;

	// 현재 슬롯을 제외한 나머지 4칸을 한 바퀴 돈다
	for (int32 i = 1; i < InventoryNumSlots; ++i)
	{
		const int32 Candidate = ((Index + Step * i) % InventoryNumSlots + InventoryNumSlots) % InventoryNumSlots;
		const ESlot CandidateSlot = static_cast<ESlot>(Candidate);
		if (!GetSlot(CandidateSlot).IsEmpty())
		{
			SetCurrent(CandidateSlot);
			return;
		}
	}
}

void UInventoryComponent::SelectLast()
{
	Select(LastSlot);
}

void UInventoryComponent::ConsumeCurrent()
{
	if (!IsValidInventorySlot(CurrentSlot)) return;

	GetSlot(CurrentSlot).Reset();

	if (Select(LastSlot)) return;

	const ESlot Before = CurrentSlot;
	SelectNext(1);

	// 남은 물건이 하나도 없으면 빈 손 상태를 알려준다
	if (CurrentSlot == Before && OnCurrentChanged)
	{
		OnCurrentChanged(CurrentSlot);
	}
}

void UInventoryComponent::ApplyPresentation(const FInventorySlot (&InSlots)[static_cast<int32>(ESlot::Count)],
	ESlot Slot, bool bSwitching)
{
	std::copy_n(InSlots, static_cast<int32>(ESlot::Count), Slots);
	CurrentSlot = Slot;
	SwitchTimeLeft = bSwitching ? 1.0f : 0.0f;
}

void UInventoryComponent::Clear()
{
	for (FInventorySlot& Slot : Slots)
	{
		Slot.Reset();
	}
	CurrentSlot = ESlot::Secondary;
	LastSlot = ESlot::None;
	SwitchTimeLeft = 0.0f;

	if (OnCurrentChanged) OnCurrentChanged(CurrentSlot);
}

void UInventoryComponent::RestoreSlots(const FInventorySlot (&InSlots)[static_cast<int32>(ESlot::Count)], ESlot InCurrent, ESlot InLast)
{
	for (int32 Index = 0; Index < InventoryNumSlots; ++Index)
		Slots[Index] = InSlots[Index];
	CurrentSlot = IsValidInventorySlot(InCurrent) && !GetSlot(InCurrent).IsEmpty() ? InCurrent : ESlot::Secondary;
	LastSlot = InLast;
	SwitchTimeLeft = 0.0f;
	if (OnCurrentChanged) OnCurrentChanged(CurrentSlot);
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

	if (SwitchTimeLeft > 0.0f)
	{
		SwitchTimeLeft -= DeltaTime;
		if (SwitchTimeLeft < 0.0f) SwitchTimeLeft = 0.0f;
	}
}

void UInventoryComponent::SetCurrent(ESlot Slot)
{
	if (!IsValidInventorySlot(Slot)) return;

	LastSlot = CurrentSlot;
	CurrentSlot = Slot;
	SwitchTimeLeft = GameTuning::SlotSwitchTime;

	if (OnCurrentChanged) OnCurrentChanged(CurrentSlot);
}

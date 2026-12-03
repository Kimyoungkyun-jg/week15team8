#include "EnginePCH.h"
#include "Game/World/PickupActor.h"
#include "Game/Survivor/InteractionComponent.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Components/StaticMeshComponent.h"

APickupActor::APickupActor()
{
	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>("Mesh");
	// TODO 루트 설정, 레이캐스트에 맞도록 충돌 설정
}

bool APickupActor::GetInteraction(ASurvivorCharacter* User, FInteraction& OutInteraction)
{
	// TODO Duration 0, OnComplete = Take(User). 증강은 이미 집은 플레이어면 false
	return false;
}

APickupActor* APickupActor::SpawnDropped(UWorld* World, const FVector& Location, const FInventorySlot& InItem)
{
	// TODO World->SpawnActor로 만들고 SetItem, bInfinite = false
	return nullptr;
}

void APickupActor::SetItem(const FInventorySlot& InItem)
{
	Item = InItem;
	// TODO 메시 교체 (GetItemDef(Item.Id).MeshPath)
}

bool APickupActor::IsTakenBy(const ASurvivorCharacter* User) const
{
	for (const ASurvivorCharacter* Taken : TakenBy)
	{
		if (Taken == User) return true;
	}
	return false;
}

void APickupActor::Take(ASurvivorCharacter* User)
{
	// TODO Type별: Item → Inventory->Give, 떨군 물건은 SpawnDropped, 일회용이면 Destroy
	//               Ammo → FillAmmo / Augment → 증강 선택 UI, TakenBy에 추가
}

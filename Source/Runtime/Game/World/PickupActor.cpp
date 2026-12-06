#include "EnginePCH.h"
#include "Game/World/PickupActor.h"
#include "Game/Survivor/InteractionComponent.h"
#include "Game/Survivor/InventoryComponent.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/ItemTable.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Asset/AssetManager.h"
#include "Engine/World.h"

namespace
{
	// 메시 경로가 비어 있을 때 쓰는 임시 큐브 크기 (m)
	constexpr float PickupPlaceholderScale = 0.3f;
	// 교체로 떨어진 물건을 원래 픽업과 겹치지 않게 살짝 옆에 둔다 (m)
	constexpr float PickupDropOffset = 0.4f;
}

APickupActor::APickupActor()
{
	SetReplicates(true);
	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>("Mesh");
	SetRootComponent(MeshComponent);

	// 크로스헤어 레이(Visibility)에만 맞고, 플레이어·좀비·총알은 통과한다
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	MeshComponent->SetCollisionObjectType(ECollisionChannel::WorldDynamic);
	MeshComponent->SetCollisionResponseToAllChannels(ECollisionResponse::Ignore);
	MeshComponent->SetCollisionResponseToChannel(ECollisionChannel::Visibility, ECollisionResponse::Block);

	// 기본 메시(Cube)는 1m라서 임시로 줄여 둔다
	MeshComponent->SetRelativeScale3D(FVector(PickupPlaceholderScale, PickupPlaceholderScale, PickupPlaceholderScale));

	// 작은 바닥 픽업(구급상자·진통제·아드레날린 등)도 크로스헤어 레이에 안정적으로 맞도록 전용 충돌 박스를 둔다
	InteractBox = CreateDefaultSubobject<UBoxComponent>("InteractBox");
	InteractBox->SetupAttachment(MeshComponent);
	InteractBox->BoxExtent = FVector(0.28f, 0.28f, 0.28f);
	InteractBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractBox->SetCollisionObjectType(ECollisionChannel::WorldDynamic);
	InteractBox->SetCollisionResponseToAllChannels(ECollisionResponse::Ignore);
	InteractBox->SetCollisionResponseToChannel(ECollisionChannel::Visibility, ECollisionResponse::Block);
}

void APickupActor::BeginPlay()
{
	Super::BeginPlay();

	// 씬에 미리 배치된 픽업은 역직렬화 시 생성자의 InteractBox가 없을 수 있으므로 BeginPlay에서 보장한다
	if (!InteractBox)
	{
		InteractBox = Cast<UBoxComponent>(AddComponent(UBoxComponent::StaticClass(), FName("InteractBox")));
		if (InteractBox)
			InteractBox->SetupAttachment(MeshComponent);
	}
	if (InteractBox)
	{
		InteractBox->SetRelativeLocation(FVector(0.0f, 0.0f, 0.15f));
		InteractBox->BoxExtent = FVector(0.40f, 0.40f, 0.35f);
		InteractBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		InteractBox->SetCollisionObjectType(ECollisionChannel::WorldDynamic);
		InteractBox->SetCollisionResponseToAllChannels(ECollisionResponse::Ignore);
		InteractBox->SetCollisionResponseToChannel(ECollisionChannel::Visibility, ECollisionResponse::Block);
		InteractBox->RecreatePhysicsState();
	}

	if (PickupKey.empty()) return;
	if (PickupKey == "Augment")
	{
		Type = EPickupType::Augment;
		return;
	}
	if (PickupKey == "Ammo")
	{
		Type = EPickupType::Ammo;
		bInfinite = true;   // 탄약 더미는 항상 무한
		return;
	}
	const EItemId Id = FindItemIdByKey(PickupKey);
	if (Id == EItemId::None)
	{
		KRS_LOG(Warning, "APickupActor: unknown PickupKey '{}'", PickupKey);
		return;
	}
	Type = EPickupType::Item;
	SetItem(MakeFullSlot(Id));
}

bool APickupActor::CanBeTakenBy(const ASurvivorCharacter& User) const
{
	if (IsInUse()) return false;
	switch (Type)
	{
	case EPickupType::Item: return !Item.IsEmpty();
	case EPickupType::Ammo: return true;
	case EPickupType::Augment: return !IsTakenBy(&User) && User.CanStartAugmentOffer();
	}
	return false;
}

bool APickupActor::GetInteraction(ASurvivorCharacter* User, FInteraction& OutInteraction)
{
	if (!User || !CanBeTakenBy(*User)) return false;

	switch (Type)
	{
	case EPickupType::Item:
		OutInteraction.Text = FString(GetItemDef(Item.Id).Name) + " 줍기";
		break;
	case EPickupType::Ammo:
		OutInteraction.Text = "탄약 보충";
		break;
	case EPickupType::Augment:
		OutInteraction.Text = "증강 선택";
		break;
	}

	OutInteraction.Duration = 0.0f;
	OutInteraction.OnComplete = [this, User]() { Take(User); };
	return true;
}

APickupActor* APickupActor::SpawnDropped(UWorld* World, const FVector& Location, const FInventorySlot& InItem)
{
	if (!World || InItem.IsEmpty()) return nullptr;

	FTransform SpawnTransform;
	SpawnTransform.Location = Location;
	APickupActor* Pickup = Cast<APickupActor>(World->SpawnActor(APickupActor::StaticClass(), NAME_None, &SpawnTransform));
	if (!Pickup) return nullptr;

	Pickup->Type = EPickupType::Item;
	Pickup->bInfinite = false;
	Pickup->SetItem(InItem);
	return Pickup;
}

void APickupActor::SetItem(const FInventorySlot& InItem)
{
	Item = InItem;
	if (!MeshComponent) return;

	const char* MeshPath = GetItemDef(Item.Id).MeshPath;
	if (!MeshPath || MeshPath[0] == '\0')
	{
		// 아직 메시가 없다: 생성자의 임시 큐브를 그대로 쓴다
		return;
	}

	if (UStaticMesh* Mesh = UAssetManager::GetAssetByPath<UStaticMesh>(MeshPath))
	{
		MeshComponent->SetStaticMesh(Mesh);
		MeshComponent->SetRelativeScale3D(FVector(1.0f, 1.0f, 1.0f));
	}
	else
	{
		KRS_LOG(Error, "APickupActor: failed to load mesh {}", MeshPath);
	}
}

bool APickupActor::IsTakenBy(const ASurvivorCharacter* User) const
{
	if (!User) return false;
	const uint32 PlayerId = User->GetNetOwnerPlayerId();
	return TakenBy.Contains(User->GetUUID()) ||
		(PlayerId < 4 && (TakenByMask & (1u << PlayerId)) != 0);
}

bool APickupActor::ShouldShowOutlineTo(const ASurvivorCharacter* User) const
{
	const float Radius = GameTuning::PickupOutlineRadius;
	return User && Radius > 0.0f &&
		(GetActorLocation() - User->GetActorLocation()).SizeSquared() <= Radius * Radius &&
		(Type != EPickupType::Augment ||
		(!IsTakenBy(User) && User->CanStartAugmentOffer()));
}

bool APickupActor::ClaimAugment(const ASurvivorCharacter& User)
{
	if (Type != EPickupType::Augment || !GetWorld() || !GetWorld()->HasAuthority() || IsTakenBy(&User)) return false;
	TakenBy.Add(User.GetUUID());
	const uint32 PlayerId = User.GetNetOwnerPlayerId();
	if (PlayerId < 4) TakenByMask |= static_cast<int32>(1u << PlayerId);
	return true;
}

void APickupActor::Take(ASurvivorCharacter* User)
{
	if (!User) return;
	UInventoryComponent* Inventory = User->GetInventory();

	switch (Type)
	{
	case EPickupType::Item:
	{
		if (!Inventory || Item.IsEmpty()) return;

		// 무한 픽업은 항상 꽉 찬 상태로 준다
		const FInventorySlot Given = bInfinite ? MakeFullSlot(Item.Id) : Item;
		const FInventorySlot Dropped = Inventory->Give(Given, bInfinite);

		if (!Dropped.IsEmpty())
		{
			const FVector DropLocation = GetActorLocation() + FVector(0.0f, PickupDropOffset, 0.0f);
			SpawnDropped(GetWorld(), DropLocation, Dropped);
		}

		if (!bInfinite)
		{
			Destroy();
		}
		break;
	}
	case EPickupType::Ammo:
		if (Inventory) Inventory->FillAmmo();
		break;
	case EPickupType::Augment:
		User->BeginAugmentOffer(*this);
		break;
	}
}

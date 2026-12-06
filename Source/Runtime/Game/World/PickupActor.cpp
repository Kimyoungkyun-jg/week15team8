#include "EnginePCH.h"
#include "Game/World/PickupActor.h"
#include "Game/Survivor/InteractionComponent.h"
#include "Game/Survivor/InventoryComponent.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/Survivor/WeaponFeelComponent.h"
#include "Game/ItemTable.h"
#include "Components/BoxComponent.h"
#include "Components/ParticleSystemComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Asset/AssetManager.h"
#include "Collision/HitResult.h"
#include "Collision/Ray.h"
#include "Engine/World.h"
#include "Render/Mesh.h"

namespace
{
	// 메시 경로가 비어 있을 때 쓰는 임시 큐브 크기 (m)
	constexpr float PickupPlaceholderScale = 0.3f;
	constexpr float InteractBoxPadding = 0.05f;   // 모델 표면에서 각 방향으로 추가하는 여유 (m)
	constexpr float InteractBoxMinExtent = 0.12f; // 얇거나 작은 아이템의 최소 반크기 (m)
	// 교체로 떨어진 물건을 원래 픽업과 겹치지 않게 살짝 옆에 둔다 (m)
	constexpr float PickupDropOffset = 0.4f;
	constexpr const char* AmmoPileMeshPath = "Meshes/Props/AmmoStack.obj";
	constexpr const char* AugmentMeshPath = "Meshes/Props/Augment/LightningBolt.obj";
	constexpr const char* AugmentMaterialPath = "Materials/Props/AugmentBolt.material";
	constexpr const char* AugmentParticlePath = "Particles/AugmentSparks.particle";
	constexpr float AugmentSpinDegPerSec = 90.0f;   // 번개 아이콘이 제자리에서 도는 속도
}

APickupActor::APickupActor()
{
	SetReplicates(true);
	PrimaryActorTick.bCanEverTick = true;   // 증강 번개 아이콘 회전용
	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>("Mesh");
	SetRootComponent(MeshComponent);

	// 픽업 조준 판정은 InteractBox에서만 처리한다.
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);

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
	// 기존 씬에 저장된 메시 충돌 설정도 덮어쓴다.
	if (MeshComponent) MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Super::BeginPlay();

	// 씬에 미리 배치된 픽업은 역직렬화 시 생성자의 InteractBox가 없을 수 있으므로 BeginPlay에서 보장한다
	if (!InteractBox)
		InteractBox = Cast<UBoxComponent>(AddComponent(UBoxComponent::StaticClass(), FName("InteractBox")));
	if (InteractBox)
	{
		if (InteractBox->GetAttachParent() != MeshComponent)
			InteractBox->SetupAttachment(MeshComponent);
		InteractBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		InteractBox->SetCollisionObjectType(ECollisionChannel::WorldDynamic);
		InteractBox->SetCollisionResponseToAllChannels(ECollisionResponse::Ignore);
		InteractBox->SetCollisionResponseToChannel(ECollisionChannel::Visibility, ECollisionResponse::Block);
		UpdateInteractBoxBounds();
	}

	if (PickupKey.empty()) return;
	if (PickupKey == "Augment")
	{
		Type = EPickupType::Augment;
		ApplyAugmentVisual();
		return;
	}
	if (PickupKey == "Ammo")
	{
		Type = EPickupType::Ammo;
		bInfinite = true;   // 탄약 더미는 항상 무한
		// L4D2 탄약 더미(ammo_stack). 피벗이 바닥에서 0.15 m 위라서 임시 큐브 자리에 그대로 놓인다
		if (!MeshComponent) return;
		if (UStaticMesh* Mesh = UAssetManager::GetAssetByPath<UStaticMesh>(AmmoPileMeshPath))
		{
			MeshComponent->SetStaticMesh(Mesh);
			MeshComponent->SetRelativeScale3D(FVector(1.0f, 1.0f, 1.0f));
			UpdateInteractBoxBounds();   // 탄약 더미 모델 크기에 맞춰 조준 박스를 다시 잡는다
		}
		else
		{
			KRS_LOG(Error, "APickupActor: failed to load mesh {}", AmmoPileMeshPath);
		}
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
	if (PickupKey == "Shotgun" && GetWorld() && GetWorld()->HasAuthority()) SnapToGround();
}

void APickupActor::ApplyAugmentVisual()
{
	if (bAugmentVisualApplied || Type != EPickupType::Augment || !MeshComponent) return;
	bAugmentVisualApplied = true;
	const bool bClient = IsReplicatedClientActor();

	// 루트(임시 큐브)는 조준 박스·자식의 기준으로만 남기고 메시를 뺀다.
	// 숨기면(SetHiddenInGame) 자식인 번개·파티클까지 함께 안 보이므로 숨기지 않는다.
	// 클라이언트 루트 스케일은 서버 값이 덮어쓴다
	if (!bClient) MeshComponent->SetRelativeScale3D(FVector(1.0f, 1.0f, 1.0f));
	MeshComponent->SetStaticMesh(nullptr);

	UStaticMesh* Mesh = UAssetManager::GetAssetByPath<UStaticMesh>(AugmentMeshPath);
	if (!Mesh) KRS_LOG(Error, "APickupActor: failed to load mesh {}", AugmentMeshPath);
	AugmentBolt = Mesh ? Cast<UStaticMeshComponent>(AddComponent(UStaticMeshComponent::StaticClass(), FName("AugmentBolt"))) : nullptr;
	if (AugmentBolt)
	{
		AugmentBolt->SetupAttachment(MeshComponent, EAttachmentRule::KeepRelative);
		AugmentBolt->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		AugmentBolt->SetStaticMesh(Mesh);
		// OBJ 슬롯 0은 기본 머티리얼, 슬롯 1이 usemtl 본체라 모든 슬롯을 덮는다
		if (UMaterialInterface* Material = UAssetManager::LoadMaterialAsset(AugmentMaterialPath))
			for (int32 Slot = 0; Slot < FMath::Max(AugmentBolt->GetNumMaterials(), 1); ++Slot)
				AugmentBolt->SetMaterial(Slot, Material);
		else
			KRS_LOG(Error, "APickupActor: failed to load material {}", AugmentMaterialPath);
		AugmentBolt->SetCastShadow(false);
		if (!bClient) UpdateInteractBoxBounds();
	}

	if (UParticleSystem* Template = UAssetManager::LoadParticleSystem(AugmentParticlePath))
	{
		AugmentSparks = Cast<UParticleSystemComponent>(AddComponent(UParticleSystemComponent::StaticClass(), FName("AugmentSparks")));
		if (AugmentSparks)
		{
			AugmentSparks->SetupAttachment(MeshComponent, EAttachmentRule::KeepRelative);
			AugmentSparks->SetRelativeLocation(FVector(0.0f, 0.0f, 0.08f));
			AugmentSparks->InitializeSystem(Template);
			AugmentSparks->Activate(true);
			// 클라이언트 복제 액터는 Tick이 꺼져 있어 TickReplicatedPresentation에서 직접 돌린다
			if (bClient) AugmentSparks->SetComponentTickEnabled(false);
		}
	}
	else
	{
		KRS_LOG(Error, "APickupActor: failed to load particle {}", AugmentParticlePath);
	}
}

void APickupActor::TickAugmentVisual(float DeltaTime, bool bTickParticles)
{
	if (Type != EPickupType::Augment) return;
	// 네트워크로 Type만 받아 Augment가 된 픽업도 같은 모양을 쓴다
	if (!bAugmentVisualApplied) ApplyAugmentVisual();

	// 각 머신에서 따로 돌리는 순수 연출이라 복제하지 않는다
	AugmentSpinYaw = FMath::Fmod(AugmentSpinYaw + DeltaTime * AugmentSpinDegPerSec, 360.0f);
	if (AugmentBolt) AugmentBolt->SetRelativeRotation(FRotator(0.0f, AugmentSpinYaw, 0.0f));
	if (bTickParticles && AugmentSparks) AugmentSparks->TickComponent(DeltaTime);
}

void APickupActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	TickAugmentVisual(DeltaTime, false);
}

void APickupActor::InitializeReplicatedPresentation()
{
	Super::InitializeReplicatedPresentation();
	ApplyAugmentVisual();
}

void APickupActor::TickReplicatedPresentation(float DeltaTime)
{
	Super::TickReplicatedPresentation(DeltaTime);
	TickAugmentVisual(DeltaTime, true);
}

void APickupActor::SnapToGround()
{
	if (!GetWorld() || !MeshComponent || !MeshComponent->GetStaticMesh()) return;
	FHitResult Hit;
	const FVector Position = GetActorLocation();
	if (!GetWorld()->RaycastSingle(FRay(Position + FVector(0.0f, 0.0f, 0.25f), FVector(0.0f, 0.0f, -1.0f)),
		Hit, 50.0f, ECollisionChannel::WorldStatic, FCollisionQueryParams(this))) return;
	const float MeshBottom = MeshComponent->GetStaticMesh()->GetMeshData().AABB.Min.Z * MeshComponent->GetWorldScale3D().Z;
	MeshComponent->SetWorldLocation(FVector(Position.X, Position.Y, Hit.ImpactPoint.Z - MeshBottom + 0.01f), false);
}

void APickupActor::UpdateInteractBoxBounds()
{
	if (!InteractBox || !MeshComponent) return;

	const UStaticMesh* Mesh = GetPickupMesh()->GetStaticMesh();
	const FBox Bounds = Mesh ? Mesh->GetMeshData().AABB : FBox{ FVector(-0.5f), FVector(0.5f) };
	FVector Center = (Bounds.Min + Bounds.Max) * 0.5f;
	FVector Extent = (Bounds.Max - Bounds.Min) * 0.5f;

	// 박스는 메시 좌표계를 따르고, 조준 여유와 최소 크기는 월드 단위로 적용한다.
	const FVector Scale = MeshComponent->GetWorldScale3D().GetAbs();
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		const float AxisScale = FMath::Max(Scale[Axis], KINDA_SMALL_NUMBER);
		Extent[Axis] = FMath::Max(Extent[Axis] * AxisScale + InteractBoxPadding, InteractBoxMinExtent) / AxisScale;
	}
	if (AugmentBolt)
	{
		// 번개가 제자리에서 돌기 때문에 수평으로는 어느 방향이든 덮도록 정사각형으로 잡는다
		const float Horizontal = FMath::Max(Extent.X, Extent.Y);
		Extent.X = Extent.Y = Horizontal;
		Center.X = Center.Y = 0.0f;
	}

	InteractBox->SetTransform(FTransform(FQuat::Identity(), Center));
	InteractBox->BoxExtent = Extent;
	InteractBox->UpdateBodySetup();
	InteractBox->RecreatePhysicsState();
}

bool APickupActor::CanInteract(const ASurvivorCharacter& User) const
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
	if (!User || !CanInteract(*User)) return false;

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
	Pickup->SnapToGround();
	return Pickup;
}

void APickupActor::SetItem(const FInventorySlot& InItem)
{
	Item = InItem;
	if (!MeshComponent) return;
	if (Type == EPickupType::Ammo)
	{
		if (UStaticMesh* Mesh = UAssetManager::GetAssetByPath<UStaticMesh>(AmmoPileMeshPath))
		{
			MeshComponent->SetStaticMesh(Mesh);
			MeshComponent->SetRelativeScale3D(FVector(1.0f, 1.0f, 1.0f));
			UpdateInteractBoxBounds();
		}
		else KRS_LOG(Error, "APickupActor: failed to load mesh {}", AmmoPileMeshPath);
		return;
	}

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
		UpdateInteractBoxBounds();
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

		// 무엇을 줍든 픽업 소리. 무기는 Give에서 슬롯 전환되며 꺼내는 소리가 함께 난다
		if (UWeaponFeelComponent* Feel = User->GetWeaponFeel()) Feel->OnItemPickedUp(Given.Id);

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
		if (GetWorld() && GetWorld()->HasAuthority() && Inventory && Inventory->FillAmmo())
			User->ClientShowAmmoPickup();
		break;
	case EPickupType::Augment:
		User->BeginAugmentOffer(*this);
		break;
	}
}

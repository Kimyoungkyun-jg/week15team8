#pragma once

#include "Game/World/InteractableActor.h"
#include "Game/GameTypes.h"
#include "PickupActor.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UWorld;

enum class EPickupType : uint8
{
	Item,      // 무기·회복 아이템 (투척물은 추가 구현)
	Ammo,      // 탄약 더미 (항상 무한)
	Augment,   // 증강 (플레이어마다 따로 사라진다)
};

// 맵에 놓인 픽업. 모두 0초 상호작용으로 즉시 획득한다.
//   Item    일회용: 집으면 사라진다. 장탄·탄약은 이 인스턴스가 따로 가진다
//           무한:   사라지지 않고 항상 꽉 찬 상태 (회복 아이템은 무한으로 배치하지 않는다)
//           슬롯에 원래 있던 물건은 일회용 픽업으로 그 자리에 떨어진다 (SpawnDropped)
//   Ammo    FillAmmo
//   Augment 집은 플레이어에게만 사라진다 (TakenBy)
UCLASS()
class APickupActor : public AInteractableActor
{
	GENERATED_BODY()

public:
	APickupActor();
	virtual void BeginPlay() override;

	virtual bool GetInteraction(ASurvivorCharacter* User, FInteraction& OutInteraction) override;

	// 교체로 떨어지는 물건을 일회용 픽업으로 만든다.
	static APickupActor* SpawnDropped(UWorld* World, const FVector& Location, const FInventorySlot& Item);

	void SetItem(const FInventorySlot& InItem);   // 메시도 함께 바꾼다
	bool IsTakenBy(const ASurvivorCharacter* User) const;   // 증강: 이미 집은 플레이어에게는 안 보인다

	EPickupType Type = EPickupType::Item;
	FInventorySlot Item;

	UPROPERTY(EditAnywhere)
	bool bInfinite = false;

	// 씬에 배치할 때 무엇인지 정한다: EItemId 이름("Pistol", "SMG", "Medkit" ...) 또는 "Ammo"(탄약 더미).
	// 비어 있으면 코드에서 정한 Type·Item을 그대로 쓴다 (SpawnDropped 등)
	UPROPERTY(EditAnywhere)
	FString PickupKey;

private:
	void Take(ASurvivorCharacter* User);

	UStaticMeshComponent* MeshComponent = nullptr;
	UBoxComponent* InteractBox = nullptr;   // 작은 바닥 픽업(구급상자·진통제·아드레날린)도 안정적으로 조준되도록 하는 전용 충돌 박스
	TArray<const ASurvivorCharacter*> TakenBy;
};

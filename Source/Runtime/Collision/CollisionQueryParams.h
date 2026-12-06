#pragma once

#include "Containers/Array.h"
#include "Collision/CollisionTypes.h"

class AActor;
class UPrimitiveComponent;
class UClass;

// UE FCollisionQueryParams 중 제외 목록만 둔다. 어떤 shape에 맞을지는 channel response가 정한다.
struct FCollisionQueryParams
{
	explicit FCollisionQueryParams(const AActor* InIgnoreActor = nullptr) : IgnoreActor(InIgnoreActor) {}

	const AActor* IgnoreActor = nullptr;
	const UClass* IgnoredActorClass = nullptr;
	TArray<const UPrimitiveComponent*> IgnoredComponents;
	// 구 sweep에서 시작부터 겹쳐 있고 그 겹침에서 빠져나가는 방향인 hit는 건너뛴다 (UE ShouldIgnoreHitResult).
	// 겹친 상대를 하나씩 제외하며 다시 조회하지 않고, 한 번의 조회에서 PhysX postFilter로 걸러낸다
	bool bIgnoreMovingOutInitialOverlaps = false;

	void AddIgnoredComponent(const UPrimitiveComponent* Component) { IgnoredComponents.AddUnique(Component); }
	bool AllowsComponent(const UPrimitiveComponent& Component) const;
};

// UE FCollisionResponseParams: query 쪽에서 각 object type에 보이는 반응. 기본은 모두 Block이다.
struct FCollisionResponseParams
{
	FCollisionResponseParams() = default;
	explicit FCollisionResponseParams(const FCollisionResponseContainer& InResponse) : CollisionResponse(InResponse) {}

	FCollisionResponseContainer CollisionResponse;
};

// UE FCollisionObjectQueryParams: response 대신 object type 목록으로 찾는다.
struct FCollisionObjectQueryParams
{
	FCollisionObjectQueryParams() = default;
	explicit FCollisionObjectQueryParams(ECollisionChannel ObjectType) { AddObjectTypesToQuery(ObjectType); }

	void AddObjectTypesToQuery(ECollisionChannel ObjectType) { ObjectTypesToQuery |= CollisionChannelBit(ObjectType); }

	uint32 ObjectTypesToQuery = 0;
};

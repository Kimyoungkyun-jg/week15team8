#pragma once

#include "Components/PrimitiveComponent.h"
#include "Game/ZombieDataStore.h"
#include "ZombieCrowdComponent.generated.h"

class UStaticMesh;
class UMaterialInterface;

struct FZombieCrowdInstance
{
	FVector Position = FVector::ZeroVector;
	float Yaw = 0.0f;
	float Phase = 0.0f;
	float Scale = 0.85f;
	int32 Appearance = 0;
};

// Actor가 없는 일반 좀비를 하나의 프리미티브로 그린다.
UCLASS()
class UZombieCrowdComponent : public UPrimitiveComponent
{
	GENERATED_BODY()
public:
	void BeginPlay() override;
	void SetZombies(const FZombieDataStore& Zombies);
	void SetInstances(const TArray<FZombieCrowdInstance>& InInstances);
	FPrimitiveSceneProxy* CreateSceneProxy() override;
	FBox CalcBounds() const override;
	const TArray<FZombieCrowdInstance>& GetInstances() const { return Instances; }
	const TArray<UStaticMesh*>& GetCrowdMeshes() const { return CrowdMeshes; }
	UMaterialInterface* GetCompassShirtMaterial(int32 Slot) const { return Slot == CompassShirtSlot ? CompassShirtMaterial : nullptr; }

private:
	void UpdateBounds();
	UPROPERTY()
	TArray<UStaticMesh*> CrowdMeshes;
	int32 CompassShirtSlot = -1;
	UMaterialInterface* CompassShirtMaterial = nullptr;
	TArray<FZombieCrowdInstance> Instances;
	FBox CrowdBounds = FBox(FVector(-1.0f), FVector(1.0f));
};

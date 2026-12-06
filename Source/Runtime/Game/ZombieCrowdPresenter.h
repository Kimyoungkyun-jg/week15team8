#pragma once

#include "GameFramework/Actor.h"
#include "ZombieCrowdPresenter.generated.h"

class UZombieCrowdComponent;
class FZombieDataStore;
struct FZombieCrowdInstance;

// 월드당 한 개의 군중 렌더 프리미티브를 소유한다.
UCLASS()
class AZombieCrowdPresenter : public AActor
{
	GENERATED_BODY()
public:
	AZombieCrowdPresenter();
	void SetZombies(const FZombieDataStore& Zombies);
	void SetInstances(const TArray<FZombieCrowdInstance>& Instances);

private:
	UZombieCrowdComponent* CrowdComponent = nullptr;
};

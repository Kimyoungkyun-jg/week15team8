#include "EnginePCH.h"
#include "Game/ZombieCrowdPresenter.h"
#include "Game/ZombieCrowdComponent.h"

AZombieCrowdPresenter::AZombieCrowdPresenter()
{
	CrowdComponent = CreateDefaultSubobject<UZombieCrowdComponent>("CrowdComponent");
	CrowdComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetRootComponent(CrowdComponent);
	SetReplicates(false);
}

void AZombieCrowdPresenter::SetZombies(const FZombieDataStore& Zombies)
{
	if (CrowdComponent) CrowdComponent->SetZombies(Zombies);
}

void AZombieCrowdPresenter::SetInstances(const TArray<FZombieCrowdInstance>& Instances)
{
	if (CrowdComponent) CrowdComponent->SetInstances(Instances);
}

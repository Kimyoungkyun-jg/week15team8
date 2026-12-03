#include "EnginePCH.h"
#include "Game/Survivor/HealthComponent.h"
#include "GameFramework/Actor.h"

void UHealthComponent::BeginPlay()
{
	Super::BeginPlay();
	Health = GetMaxHealth();
}

void UHealthComponent::ApplyDamage(const FDamageInfo& Info)
{
	// TODO Health -= Info.Amount, OnDamaged, 0이면 Die
}

void UHealthComponent::Die()
{
	// TODO bDead = true, OnDied
}

UHealthComponent* FindHealth(AActor* Actor)
{
	if (!Actor) return nullptr;
	for (UActorComponent* Component : Actor->GetComponents())
	{
		if (UHealthComponent* Health = Cast<UHealthComponent>(Component))
			return Health;
	}
	return nullptr;
}

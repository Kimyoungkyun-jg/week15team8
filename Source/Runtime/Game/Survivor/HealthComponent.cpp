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
	if (IsDead()) return;

	Health -= Info.Amount;
	if (Health < 0.0f) Health = 0.0f;

	if (OnDamaged) OnDamaged(Info);

	if (Health <= 0.0f) Die();
}

void UHealthComponent::Die()
{
	if (bDead) return;   // OnDied는 한 번만

	bDead = true;
	if (OnDied) OnDied();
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

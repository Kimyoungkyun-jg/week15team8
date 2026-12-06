#include "EnginePCH.h"
#include "Game/World/ZombieWaveTrigger.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include <cmath>

AZombieWaveTrigger::AZombieWaveTrigger()
{
	TriggerSphere = CreateDefaultSubobject<USphereComponent>("TriggerSphere");
	SetRootComponent(TriggerSphere);
	TriggerSphere->SphereRadius = 18.0f;
	TriggerSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TriggerSphere->bGenerateOverlapEvents = false;
}

bool AZombieWaveTrigger::IsPlayerInside(const FVector& PlayerLocation) const
{
	if (bActivated || !GetWorld() || !GetWorld()->HasAuthority() || WaveId.empty() ||
		TotalZombies < 0 || (TotalZombies == 0 && !HasSpecialSpawns()) ||
		!std::isfinite(SpawnPerSecond) || SpawnPerSecond <= 0.0f)
		return false;
	const float Radius = TriggerSphere->GetScaledSphereRadius();
	if (Radius <= 0.0f || (PlayerLocation - GetActorLocation()).SizeSquared() > Radius * Radius)
		return false;
	return true;
}

void AZombieWaveTrigger::MarkActivated()
{
	if (bActivated) return;
	bActivated = true;
	KRS_LOG(Info, "[ZombieWave] {} activated (id {}, common {}, smoker {}, hunter {}, spitter {}, charger {}, tank {}, jockey {})",
		GetName(), WaveId, TotalZombies, SmokerCount, HunterCount, SpitterCount, ChargerCount, TankCount, JockeyCount);
}

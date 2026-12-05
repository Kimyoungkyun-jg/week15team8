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

bool AZombieWaveTrigger::TryActivate(const FVector& PlayerLocation)
{
	if (bActivated || !GetWorld() || !GetWorld()->HasAuthority() || WaveId.empty() ||
		TotalZombies <= 0 || !std::isfinite(SpawnPerSecond) || SpawnPerSecond <= 0.0f)
		return false;
	const float Radius = TriggerSphere->GetScaledSphereRadius();
	if (Radius <= 0.0f || (PlayerLocation - GetActorLocation()).SizeSquared() > Radius * Radius)
		return false;
	bActivated = true;
	KRS_LOG(Info, "[ZombieWave] {} activated (id {}, total {})", GetName(), WaveId, TotalZombies);
	return true;
}

#include "EnginePCH.h"
#include "Game/World/ZombieWaveTrigger.h"
#include "Game/GameTuningLua.h"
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

void AZombieWaveTrigger::BeginPlay()
{
	Super::BeginPlay();
	if (GetWorld() && GetWorld()->IsGameWorld() && GetWorld()->HasAuthority())
	{
		GameTuningLua::Update();
		GameTuningLua::ApplyToWaveTrigger(*this);
	}
}

void AZombieWaveTrigger::SetTriggerRadius(float InRadius)
{
	if (TriggerSphere && std::isfinite(InRadius) && InRadius > 0.0f)
		TriggerSphere->SphereRadius = InRadius;
}

float AZombieWaveTrigger::GetTriggerRadius() const
{
	return TriggerSphere ? TriggerSphere->SphereRadius : 0.0f;
}

bool AZombieWaveTrigger::IsPlayerInside(const FVector& PlayerLocation) const
{
	if (bActivated || !GetWorld() || !GetWorld()->HasAuthority() || WaveId.empty() ||
		TotalZombies < 0 || (TotalZombies == 0 && !HasSpecialSpawns()) ||
		!std::isfinite(SpawnPerSecond) || SpawnPerSecond <= 0.0f)
		return false;
	if (bRequireExplicitActivation) return bActivationRequested;
	const float Radius = TriggerSphere->GetScaledSphereRadius();
	if (Radius <= 0.0f || (PlayerLocation - GetActorLocation()).SizeSquared() > Radius * Radius)
		return false;
	return true;
}

void AZombieWaveTrigger::RequestActivation()
{
	if (!bActivated && GetWorld() && GetWorld()->HasAuthority()) bActivationRequested = true;
}

void AZombieWaveTrigger::MarkActivated()
{
	if (bActivated) return;
	bActivated = true;
	KRS_LOG(Info, "[ZombieWave] {} activated (id {}, common {}, smoker {}, hunter {}, spitter {}, charger {}, tank {}, jockey {})",
		GetName(), WaveId, TotalZombies, SmokerCount, HunterCount, SpitterCount, ChargerCount, TankCount, JockeyCount);
}

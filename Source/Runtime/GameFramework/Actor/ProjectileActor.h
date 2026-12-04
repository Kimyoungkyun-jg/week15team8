#pragma once

#include "GameFramework/Actor.h"
#include "ProjectileActor.generated.h"

class AParticleSystemActor;
class UStaticMeshComponent;
class UPointLightComponent;
class UProjectileMovementComponent;
struct FHitResult;

UCLASS()
class AProjectileActor : public AActor
{
	GENERATED_BODY()
public:
	AProjectileActor();
	void BeginPlay() override;
	void EndPlay() override;
	void Tick(float DeltaTime) override;
	void Launch(const FVector& Position, const FVector& Direction, bool bUseStaticMesh = false);
	void ReturnToPool();
	UFUNCTION()
	void OnRep_InFlight();
	bool IsInFlight() const { return bInFlight; }
	UStaticMeshComponent* GetStaticMeshComponent() const { return StaticMeshComponent; }
	UStaticMeshComponent* GetFireBallMeshComponent() const { return FireBallMeshComponent; }
	UPointLightComponent* GetFireBallLightComponent() const { return FireBallLightComponent; }
	UProjectileMovementComponent* GetProjectileMovementComponent() const { return ProjectileMovementComponent; }

private:
	void HandleProjectileImpact(AActor* OtherActor, const FHitResult& Hit);
	void EnsureBloodParticleActor();
	AParticleSystemActor* BloodParticleActor = nullptr;
	UStaticMeshComponent* StaticMeshComponent = nullptr;
	UStaticMeshComponent* FireBallMeshComponent = nullptr;
	UPointLightComponent* FireBallLightComponent = nullptr;
	UProjectileMovementComponent* ProjectileMovementComponent = nullptr;
	UPROPERTY(ReplicatedUsing=OnRep_InFlight)
	bool bInFlight = false;
	float RemainingLife = 0.0f;
	float LifeTime = 5.0f;
};

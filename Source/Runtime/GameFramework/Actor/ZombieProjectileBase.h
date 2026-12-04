#pragma once

#include "GameFramework/Actor.h"
#include "ZombieProjectileBase.generated.h"

class UProjectileMovementComponent;
class UStaticMeshComponent;
struct FHitResult;

// 특수 좀비 투사체의 공통 이동과 서버 충돌 처리를 담당한다
UCLASS()
class AZombieProjectileBase : public AActor
{
	GENERATED_BODY()
public:
	AZombieProjectileBase();

	void BeginPlay() override;
	void Tick(float DeltaTime) override;

	void LaunchProjectile(
		const FVector& StartLocation,
		const FVector& Direction,
		float Speed,
		float GravityScale,
		AActor* InInstigator);

	UStaticMeshComponent* GetMeshComponent() const { return MeshComponent; }
	UProjectileMovementComponent* GetProjectileMovement() const { return ProjectileMovement; }

protected:
	void ConfigureProjectileVisual(const FVector& Scale, const FVector4& BaseColor, const FVector& EmissiveColor, float EmissiveFactor);
	virtual void OnProjectileHit(AActor* OtherActor, const FHitResult& Hit) {}

	UStaticMeshComponent* MeshComponent = nullptr;
	UProjectileMovementComponent* ProjectileMovement = nullptr;
	AActor* InstigatorActor = nullptr;
	FVector CachedFlightVelocity = FVector::ZeroVector;
	float RemainingLifeTime = 6.0f;
	bool bHasImpacted = false;
	bool bResumeAfterInstigatorGraze = false;

private:
	void HandleMovementImpact(AActor* OtherActor, const FHitResult& Hit);
};

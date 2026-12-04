#pragma once

#include "GameFramework/Character.h"
#include "SwordCharacter.generated.h"

class AZombieActor;
class UCameraComponent;
class UClothComponent;
class UMaterialInstanceDynamic;
class UParticleSystemComponent;
class USpringArmComponent;
class UStaticMeshComponent;
class USurvivorStatusComponent;
struct FParticleEventCollisionData;

UCLASS()
class ASwordCharacter : public ACharacter
{
	GENERATED_BODY()
public:
	ASwordCharacter();
	void BeginPlay() override;
	void InitializeReplicatedPresentation() override;
	void Tick(float DeltaTime) override;
	void EndPlay() override;
	void AddMovementInput(const FVector& WorldDirection, float ScaleValue = 1.0f) override;
	void Jump() override;
	void Attack() override;
	void CastBeam();
	void ReactToHit();
	void TakeZombieDamage(int32 DamageAmount, AActor* DamageInstigator) override;
	bool IsSurvivorDead() const override { return IsDead(); }
	USurvivorStatusComponent* GetSurvivorStatusComponent() const override { return StatusComponent; }
	USurvivorStatusComponent* GetStatusComponent() const { return StatusComponent; }
	void OnParticleCollide(UParticleSystemComponent* Comp, const FParticleEventCollisionData& Event) override;
	bool IsDead() const;
	int32 GetHealth() const;
	bool SetHealth(int32 InHealth);
	USpringArmComponent* GetSpringArmComponent() const { return SpringArmComponent; }
	UCameraComponent* GetCameraComponent() const { return CameraComponent; }
	UClothComponent* GetCapeClothComponent() const { return CapeClothComponent; }

private:
	bool IsPlayingFullBodyMontage() const;
	void EnsureCapeSetup();
	void BindStatusCallbacks();
	void HandleStatusDamaged(int32 DamageAmount, int32 NewHealth, AActor* Instigator);
	void HandleStatusDied(AActor* Killer);
	USpringArmComponent* SpringArmComponent = nullptr;
	UCameraComponent* CameraComponent = nullptr;
	UStaticMeshComponent* SwordMeshComponent = nullptr;
	UParticleSystemComponent* SwordRibbonComponent = nullptr;
	UClothComponent* CapeClothComponent = nullptr;
	UMaterialInstanceDynamic* CapeMaterialInstance = nullptr;
	TMap<AZombieActor*, float> ZombieHitCooldowns;
	float ElapsedTime = 0.0f;
	bool bBeamMontageActive = false;
	USurvivorStatusComponent* StatusComponent = nullptr;
};

#pragma once

#include "Pawn.h"
#include <Math/Vector.h>
#include "Character.generated.h"

class USkeletalMeshComponent;
class UCapsuleComponent;
class UCharacterMovementComponent;
class UMaterialInstanceDynamic;
class UParticleSystemComponent;
class UPathFollowingComponent;
class USurvivorStatusComponent;
struct FHitResult;
struct FParticleEventCollisionData;

UCLASS()
class ACharacter : public APawn
{
	GENERATED_BODY()

public:
	ACharacter();
	virtual void AddControllerYawInput(float Value) override;
	virtual void AddControllerPitchInput(float Value) override;
	virtual FRotator GetMovementInputRotation() const override;

	UPROPERTY(EditAnywhere)
	bool bUseControllerRotationPitch = false;
	UPROPERTY(EditAnywhere)
	bool bUseControllerRotationYaw = true;
	UPROPERTY(EditAnywhere)
	bool bUseControllerRotationRoll = false;

	USkeletalMeshComponent* SkeletalMeshComponent = nullptr;
	UCapsuleComponent* CapsuleComponent = nullptr;
	UCharacterMovementComponent* CharacterMovementComponent = nullptr;

	UCapsuleComponent* GetCapsuleComponent() const { return CapsuleComponent; }
	UCharacterMovementComponent* GetCharacterMovement() const { return CharacterMovementComponent; }
	UPathFollowingComponent* GetPathFollowingComponent() const;
	USkeletalMeshComponent* GetSkeletalMeshComponent() const { return SkeletalMeshComponent; }

	virtual void BeginPlay() override;
	virtual FVector GetVelocity() const override;

	// UE ACharacter::Jump: 바닥에 있으면 CharacterMovementComponent::JumpZVelocity로 뛴다
	virtual void Jump();
	virtual void StopJumping();
	virtual bool CanJump() const;
	bool IsFalling() const;
	virtual void LaunchCharacter(const FVector& Direction, float Strength);
	bool StartRagdoll();
	void StopRagdoll();
	virtual void Attack() {}
	float PlayAnimMontage(const FString& MontagePath, float InPlayRate = 1.0f, const FString& StartSection = "");
	void SetDeathDissolveParams(float InDuration, const FVector4& InEdgeColor);
	void StartDeathDissolve();
	void UpdateDeathDissolve(float DeltaTime);
	// 녹아 사라진 몸을 다시 보이게 한다 (풀링된 액터를 다시 쓸 때)
	void ResetDeathDissolve();
	bool HasStartedDeathDissolve() const { return bDissolveStarted; }
	bool IsDeathDissolveFinished() const;
	virtual void OnParticleCollide(UParticleSystemComponent* Comp, const FParticleEventCollisionData& Event) {}
	// 공중에서 바닥에 닿은 순간 (점프 착지, 떨어진 뒤 착지 모두)
	virtual void Landed(const FHitResult& Hit) {}
	virtual void TakeZombieDamage(int32 DamageAmount, AActor* DamageInstigator) {}
	virtual void TakeZombieMeleeDamage(int32 DamageAmount, AActor* DamageInstigator)
	{
		TakeZombieDamage(DamageAmount, DamageInstigator);
	}
	// 충격으로 잠깐 넘어져 조작하지 못한다 (차저에게 치임 등). 생존자만 구현한다
	virtual void ApplyStagger(float Duration) {}
	virtual bool IsSurvivorDead() const { return false; }
	// 자키가 올라탔을 때 기준으로 삼는 목 높이(발에서 m). 캐릭터마다 키가 달라 자키가 앉는 높이도 달라진다.
	// UE라면 생존자 스켈레톤의 소켓(예: jockey_attach)에 붙이는 자리다. 기본값은 Rochelle 높이
	virtual float GetJockeyRideNeckHeight() const { return 1.31f; }
	virtual USurvivorStatusComponent* GetSurvivorStatusComponent() const { return nullptr; }
	bool IsControlLocked() const;
	void SetControlLocked(bool bInLocked) { bControlLocked = bInLocked; }

protected:
	void SetDeathParticlePath(const FString& InPath);
	FString DeathParticlePath = "Particles/ZombieDeathParticles.particle";
	FVector4 DissolveEdgeColor = FVector4(0.75f, 0.78f, 0.85f, 1.0f);
	float DissolveDuration = 1.45f;

private:
	friend class USkeletalMeshComponent;
	void RestoreRagdollMovementAndCollision();
	bool bMovementTickBeforeRagdoll = false;
	bool bCapsuleOverlapBeforeRagdoll = false;
	uint8 CapsuleCollisionBeforeRagdoll = 0;
	bool bMeshResponsesSavedForRagdoll = false;
	ECollisionChannel MeshObjectTypeBeforeRagdoll = ECollisionChannel::Pawn;
	FCollisionResponseContainer MeshResponsesBeforeRagdoll;
	void EnsureDeathDissolveSetup();
	UParticleSystemComponent* DeathParticleComponent = nullptr;
	TArray<UMaterialInstanceDynamic*> DissolveMaterials;
	bool bDissolveStarted = false;
	bool bDissolveCompleted = false;
	float DissolveElapsed = 0.0f;
	UPROPERTY(Replicated)
	bool bControlLocked = false;
};

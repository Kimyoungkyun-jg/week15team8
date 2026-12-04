#pragma once

#include "GameFramework/Character.h"
#include "TestCharacter.generated.h"

class ARifleActor;
class UCameraComponent;
class UClothComponent;
class UMaterialInstanceDynamic;
class UParticleSystemComponent;
class USpringArmComponent;
class USurvivorStatusComponent;
class UUserWidget;

UCLASS()
class ATestCharacter : public ACharacter
{
	GENERATED_BODY()
public:
	ATestCharacter();
	void BeginPlay() override;
	void InitializeReplicatedPresentation() override;
	void Tick(float DeltaTime) override;
	void EndPlay() override;
	void AddMovementInput(const FVector& WorldDirection, float ScaleValue = 1.0f) override;
	void Jump() override;
	void Attack() override;
	void Dash();
	void StartAim();
	void StopAim();
	void UpdateLocalAimPresentation(float DeltaTime);
	UFUNCTION(Server, Reliable)
	void ServerJump();
	UFUNCTION(Server, Reliable)
	void ServerAttack();
	UFUNCTION(Server, Reliable)
	void ServerDash();
	UFUNCTION(Server, Reliable)
	void ServerSetAiming(bool bNewAiming);
	UFUNCTION(Client, Unreliable)
	void ClientPlayFireShake();
	UFUNCTION()
	void OnRep_IsAiming();
	void ReactToHit();
	void TakeZombieDamage(int32 DamageAmount, AActor* DamageInstigator) override;
	bool IsSurvivorDead() const override { return IsDead(); }
	USurvivorStatusComponent* GetSurvivorStatusComponent() const override { return StatusComponent; }
	USurvivorStatusComponent* GetStatusComponent() const { return StatusComponent; }
	bool IsDead() const;
	int32 GetHealth() const;
	bool SetHealth(int32 InHealth);
	USpringArmComponent* GetSpringArmComponent() const { return SpringArmComponent; }
	UCameraComponent* GetCameraComponent() const { return CameraComponent; }
	UClothComponent* GetSkirtClothComponent() const { return SkirtClothComponent; }
	bool SetCameraTuning(float InNormalArmLength, float InNormalFOV, float InAimArmLength, float InAimFOV);
	bool SetAimBlendAlphaOverride(float Alpha);
	void ClearAimBlendAlphaOverride() { bAimBlendAlphaOverridden = false; }
	void LockJumpUntilLandingAnimation() { bJumpLocked = true; }
	void OnLandingAnimationFinished() { bJumpLocked = false; }
	void OnAttackAnimationStarted() { bAttackLocked = true; }
	void OnAttackAnimationFinished() { bAttackLocked = false; }

protected:
	virtual const char* GetAnimationBlueprintPath() const { return "Animations/rifleanimgraph.animblueprint"; }

private:
	void FireRifle();
	void EnsureSkirtSetup();
	void BindStatusCallbacks();
	void HandleStatusDamaged(int32 DamageAmount, int32 NewHealth, AActor* Instigator);
	void HandleStatusDied(AActor* Killer);
	USpringArmComponent* SpringArmComponent = nullptr;
	UCameraComponent* CameraComponent = nullptr;
	ARifleActor* EquippedRifle = nullptr;
	UClothComponent* SkirtClothComponent = nullptr;
	UMaterialInstanceDynamic* SkirtMaterialInstance = nullptr;
	int32 RightHandBoneIndex = -1;
	int32 LeftHandBoneIndex = -1;
	UPROPERTY(EditAnywhere)
	FVector RifleGripOffset = FVector(0.10f, 0.0f, -0.02f);
	UPROPERTY(EditAnywhere)
	FRotator RifleGripRotation = FRotator(8.0f, 0.0f, 0.0f);
	bool bJumpLocked = false;
	bool bAttackLocked = false;
	UPROPERTY(ReplicatedUsing=OnRep_IsAiming)
	bool bIsAiming = false;
	bool bLocalAimRequested = false;
	bool bAimBlendAlphaOverridden = false;
	float AimBlendAlpha = 0.0f;
	float NormalArmLength = 2.8f;
	float NormalFOV = 80.0f;
	UPROPERTY(EditAnywhere)
	float AimArmLength = 1.0f;
	UPROPERTY(EditAnywhere)
	float AimFOV = 70.0f;
	UParticleSystemComponent* DashRibbonComponent = nullptr;
	UUserWidget* AimWidget = nullptr;
	USurvivorStatusComponent* StatusComponent = nullptr;
};

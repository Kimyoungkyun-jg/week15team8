#include "EnginePCH.h"
#include "GameFramework/Actor/TankZombie.h"
#include "Game/GameTuningLua.h"
#include "Components/ZombieVoiceComponent.h"
#include "Components/CharacterMovementComponent.h"
#include "Components/PathFollowingComponent.h"
#include "Components/ZombieStatusComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Actor/TankRockProjectile.h"
#include <cmath>

ATankZombie::ATankZombie()
{
	SetReplicates(true);
	DisableDefaultCombatTuningScript();
	if (VoiceComponent) VoiceComponent->SetVoiceSet("Tank");
	bUseBaseRightHandMelee = false;

	if (StatusComponent) StatusComponent->InitializeHealth(40);
	DetectionRadius = 26.0f;
	AttackRadius = 2.8f;
	AttackCooldown = 1.6f;
	BulletHitLaunchStrength = 0.0f;
	GetCharacterMovement()->MaxWalkSpeed = 520.0f;

	ConfigureZombieAssets(
		"FBX/Tank_All/Tank_All.fbx.bin",
		"Animations/Tank.animblueprint",
		FVector(0.0115f, 0.0115f, 0.0115f),
		FVector(0.0f, 0.0f, -1.0f));
}

void ATankZombie::ApplySpecialAbilityTuning()
{
	const auto Value = [](const char* Field, float Default)
	{
		return GameTuningLua::GetSpecialZombieValue("Tank", Field, Default);
	};
	RockMinRange = Value("RockMinRange", RockMinRange);
	RockMaxRange = Value("RockMaxRange", RockMaxRange);
	RockThrowSpeed = Value("RockThrowSpeed", RockThrowSpeed);
	RockCooldown = Value("RockCooldown", RockCooldown);
	MeleeHitRange = Value("MeleeHitRange", MeleeHitRange);
	MeleeKnockbackStrength = Value("MeleeKnockbackStrength", MeleeKnockbackStrength);
	MeleeDamage = static_cast<int32>(std::lround(Value("MeleeDamage", static_cast<float>(MeleeDamage))));
}

void ATankZombie::ChooseAttack()
{
	if (!HasServerAuthority() || IsDead() || AbilityPhase != PhaseIdle || !IsValidTarget(Target))
	{
		return;
	}
	if (StatusComponent && !StatusComponent->CanUseAbility())
	{
		return;
	}

	if (!bHasRoared)
	{
		bHasRoared = true;
		if (PathFollowingComponent) PathFollowingComponent->CancelMove();
		if (GetCharacterMovement()) GetCharacterMovement()->StopMovementImmediately();
		FaceTargetHorizontal(Target->GetActorLocation());
		AbilityElapsed = 0.0f;
		SetAbilityState(PhaseRoaring, nullptr);
		PlayAbilityMontage("Animations/Tank_Roar.animmontage", 1.2f);
		return;
	}

	const float DistSq = (Target->GetActorLocation() - GetActorLocation()).SizeSquared();
	if (DistSq <= AttackRadius * AttackRadius && AttackTimer <= 0.0f)
	{
		StartMelee();
		return;
	}

	if (RockCooldownTimer <= 0.0f &&
		DistSq >= RockMinRange * RockMinRange &&
		DistSq <= RockMaxRange * RockMaxRange)
	{
		if (PathFollowingComponent) PathFollowingComponent->CancelMove();
		if (GetCharacterMovement()) GetCharacterMovement()->StopMovementImmediately();
		FaceTargetHorizontal(Target->GetActorLocation());
		AbilityElapsed = 0.0f;
		SetAbilityState(PhaseThrowingRock, nullptr);
		PlayAbilityMontage("Animations/Tank_ThrowRock.animmontage", 1.0f);
	}
}

void ATankZombie::StartMelee()
{
	if (!HasServerAuthority() || !IsValidTarget(Target))
	{
		return;
	}

	if (PathFollowingComponent) PathFollowingComponent->CancelMove();
	if (GetCharacterMovement()) GetCharacterMovement()->StopMovementImmediately();
	FaceTargetHorizontal(Target->GetActorLocation());
	AbilityElapsed = 0.0f;
	AttackTimer = AttackCooldown;
	SetAbilityState(PhaseMelee, nullptr);
	PlayAbilityMontage("Animations/Tank_Melee.animmontage", 1.15f);
}

void ATankZombie::ApplyMeleeHit()
{
	UWorld* World = GetWorld();
	if (!World || !HasServerAuthority() || IsDead() || !World->GetPersistentLevel())
	{
		return;
	}

	const FVector TankPos = GetActorLocation();
	FVector Forward = GetActorQuat().GetForwardVector();
	Forward.Z = 0.0f;
	Forward = Forward.GetSafeNormal();
	const float RangeSq = MeleeHitRange * MeleeHitRange;

	for (AActor* Actor : World->GetPersistentLevel()->GetActors())
	{
		ACharacter* Survivor = Cast<ACharacter>(Actor);
		if (!IsValidTarget(Survivor))
		{
			continue;
		}

		FVector ToSurvivor = Survivor->GetActorLocation() - TankPos;
		const float DistSq = ToSurvivor.SizeSquared();
		if (DistSq > RangeSq)
		{
			continue;
		}

		FVector HorizDir = ToSurvivor;
		HorizDir.Z = 0.0f;
		HorizDir = HorizDir.GetSafeNormal();
		if (HorizDir.SizeSquared() > SMALL_NUMBER && Forward.Dot(HorizDir) < -0.15f)
		{
			continue;
		}

		Survivor->TakeZombieMeleeDamage(MeleeDamage, this);
		if (!Survivor->IsSurvivorDead())
		{
			const FVector KnockDir = ((HorizDir.SizeSquared() > SMALL_NUMBER ? HorizDir : Forward) + FVector(0.0f, 0.0f, 0.4f)).GetSafeNormal();
			Survivor->LaunchCharacter(KnockDir, MeleeKnockbackStrength);
		}
	}
}

void ATankZombie::ThrowRock()
{
	UWorld* World = GetWorld();
	if (!World || !HasServerAuthority() || IsDead())
	{
		return;
	}

	const FVector LaunchOrigin = GetActorLocation() + GetActorQuat().GetForwardVector() * 1.0f + FVector(0.0f, 0.0f, 1.35f);
	FVector AimDirection = GetActorQuat().GetForwardVector();
	if (IsValidTarget(Target))
	{
		const FVector ToTarget = Target->GetActorLocation() - LaunchOrigin;
		const float Dist = ToTarget.Size();
		const FVector ArcGoal = Target->GetActorLocation() + FVector(0.0f, 0.0f, FMath::Clamp(Dist * 0.14f, 0.3f, 2.5f));
		AimDirection = (ArcGoal - LaunchOrigin).GetSafeNormal();
	}

	FTransform SpawnTransform(FRotator::Identitiy, LaunchOrigin, FVector::OneVector);
	ATankRockProjectile* Rock = Cast<ATankRockProjectile>(
		World->SpawnActorDeferred(ATankRockProjectile::StaticClass(), NAME_None, &SpawnTransform));
	if (Rock)
	{
		World->FinishSpawningActor(Rock);
		Rock->LaunchProjectile(LaunchOrigin, AimDirection, RockThrowSpeed, 0.9f, this);
	}
	RockCooldownTimer = RockCooldown;
}

void ATankZombie::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!HasServerAuthority() || IsDead())
	{
		return;
	}

	RockCooldownTimer = FMath::Max(0.0f, RockCooldownTimer - DeltaTime);
	if (AbilityPhase != PhaseIdle)
	{
		AbilityElapsed += DeltaTime;
		if (IsValidTarget(Target))
		{
			FaceTargetHorizontal(Target->GetActorLocation());
		}

		float MaxDuration = 1.2f;
		if (AbilityPhase == PhaseThrowingRock) MaxDuration = 1.75f;
		else if (AbilityPhase == PhaseRoaring) MaxDuration = 2.4f;

		if (AbilityElapsed >= MaxDuration)
		{
			SetAbilityState(PhaseIdle, nullptr);
			AbilityElapsed = 0.0f;
		}
	}
}

void ATankZombie::UpdateMovement(float DeltaTime)
{
	if (AbilityPhase != PhaseIdle)
	{
		if (PathFollowingComponent) PathFollowingComponent->CancelMove();
		if (GetCharacterMovement()) GetCharacterMovement()->StopMovementImmediately();
		return;
	}
	AZombieActor::UpdateMovement(DeltaTime);
}

void ATankZombie::TryPrimaryAttack(float DeltaTime)
{
	(void)DeltaTime;
	ChooseAttack();
}

void ATankZombie::OnAbilityNotify(const FString& NotifyName)
{
	if (!HasServerAuthority() || IsDead())
	{
		return;
	}

	if (NotifyName == "MeleeHit" && AbilityPhase == PhaseMelee)
	{
		ApplyMeleeHit();
	}
	else if (NotifyName == "RockRelease" && AbilityPhase == PhaseThrowingRock)
	{
		ThrowRock();
	}
}

void ATankZombie::ReleaseActiveAbilityEffects()
{
	SetAbilityState(PhaseIdle, nullptr);
	AbilityElapsed = 0.0f;
}

void ATankZombie::ResetPooledAbilityState()
{
	RockCooldownTimer = 0.0f;
	AbilityElapsed = 0.0f;
	bHasRoared = false;
}

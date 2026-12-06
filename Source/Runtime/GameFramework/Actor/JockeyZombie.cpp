#include "EnginePCH.h"
#include "GameFramework/Actor/JockeyZombie.h"
#include "Game/GameTuningLua.h"
#include "Components/ZombieVoiceComponent.h"
#include "Collision/HitResult.h"
#include "Components/CapsuleComponent.h"
#include "Components/CharacterMovementComponent.h"
#include "Components/PathFollowingComponent.h"
#include "Components/ZombieStatusComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include <cmath>
#include <random>

namespace
{
	std::mt19937& JockeyRandom()
	{
		static std::mt19937 Random(std::random_device{}());
		return Random;
	}

	float RandomRange(float Min, float Max)
	{
		return std::uniform_real_distribution<float>(Min, Max)(JockeyRandom());
	}

	constexpr const char* JockeyLeapMontage = "Animations/Jockey_Pounce.animmontage";
	constexpr const char* JockeyRideMontage = "Animations/Jockey_Ride.animmontage";
	constexpr const char* JockeyVictimMontage = "Animations/Survivor/Victim_JockeyRidden.animmontage";
}

AJockeyZombie::AJockeyZombie()
{
	SetReplicates(true);
	DisableDefaultCombatTuningScript();
	if (VoiceComponent) VoiceComponent->SetVoiceSet("Jockey");
	// 간보기 AI: 도약 거리(2.5~10m) 안에서 간을 보다가 뛰어오른다
	bUseStalkAI = true;
	StalkMinRange = 5.0f;
	StalkMaxRange = 8.0f;
	// 낄낄거리며 깡충깡충 뛰어다니다가 머리 위로 뛰어오른다
	bStalkHop = true;
	bUseBaseRightHandMelee = false;

	if (StatusComponent) StatusComponent->InitializeHealth(10);
	DetectionRadius = 20.0f;
	AttackRadius = 1.8f;
	AttackCooldown = 1.2f;
	GetCharacterMovement()->MaxWalkSpeed = 520.0f;
	GetCharacterMovement()->JumpZVelocity = 330.0f;   // 깡충 뛰기 높이 약 0.55m

	ConfigureZombieAssets(
		"FBX/Jockey_All/Jockey_All.fbx.bin",
		"Animations/Jockey.animblueprint",
		FVector(0.01f, 0.01f, 0.01f),
		FVector(0.0f, 0.0f, -1.0f));
}

void AJockeyZombie::ApplySpecialAbilityTuning()
{
	const auto Value = [](const char* Field, float Default)
	{
		return GameTuningLua::GetSpecialZombieValue("Jockey", Field, Default);
	};
	LeapMinRange = Value("LeapMinRange", LeapMinRange);
	LeapMaxRange = Value("LeapMaxRange", LeapMaxRange);
	LeapLaunchStrength = Value("LeapLaunchStrength", LeapLaunchStrength);
	LeapHitRadius = Value("LeapHitRadius", LeapHitRadius);
	LeapCooldown = Value("LeapCooldown", LeapCooldown);
	RideDamageInterval = Value("RideDamageInterval", RideDamageInterval);
	SteerChangeMin = Value("SteerChangeMin", SteerChangeMin);
	SteerChangeMax = Value("SteerChangeMax", SteerChangeMax);
	RideRootBelowVictimNeck = Value("RideRootBelowVictimNeck", RideRootBelowVictimNeck);
	RideForwardOffset = Value("RideForwardOffset", RideForwardOffset);
	RideDamage = static_cast<int32>(std::lround(Value("RideDamage", static_cast<float>(RideDamage))));
	MeleeDamage = static_cast<int32>(std::lround(Value("MeleeDamage", static_cast<float>(MeleeDamage))));
}

bool AJockeyZombie::CanLeap() const
{
	if (!HasServerAuthority() || IsDead() || AbilityPhase != PhaseIdle)
	{
		return false;
	}
	if (StatusComponent && !StatusComponent->CanUseAbility())
	{
		return false;
	}
	if (LeapCooldownTimer > 0.0f || !CanJump() || !IsValidTarget(Target) || IsHeldByOtherSpecial(Target))
	{
		return false;
	}
	const float DistSq = (Target->GetActorLocation() - GetActorLocation()).SizeSquared();
	return DistSq >= LeapMinRange * LeapMinRange && DistSq <= LeapMaxRange * LeapMaxRange;
}

void AJockeyZombie::StartLeap()
{
	if (!HasServerAuthority() || !IsValidTarget(Target))
	{
		return;
	}

	if (PathFollowingComponent) PathFollowingComponent->CancelMove();
	if (GetCharacterMovement()) GetCharacterMovement()->StopMovementImmediately();

	FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
	ToTarget.Z = 0.0f;
	LeapDirection = (ToTarget.GetSafeNormal() + FVector(0.0f, 0.0f, 0.55f)).GetSafeNormal();

	FaceTargetHorizontal(Target->GetActorLocation());
	LeapElapsed = 0.0f;
	bLeapLaunched = false;
	SetAbilityState(PhaseLeaping, nullptr);
	PlayAbilityMontage(JockeyLeapMontage, 1.0f);
}

ACharacter* AJockeyZombie::FindLeapImpactSurvivor() const
{
	UWorld* World = GetWorld();
	if (!World || !World->GetPersistentLevel())
	{
		return nullptr;
	}

	ACharacter* Best = nullptr;
	float BestDistSq = LeapHitRadius * LeapHitRadius;
	for (AActor* Actor : World->GetPersistentLevel()->GetActors())
	{
		ACharacter* Candidate = Cast<ACharacter>(Actor);
		if (!IsValidTarget(Candidate))
		{
			continue;
		}
		// 이미 다른 특수 좀비에게 붙잡힌 생존자에게는 올라타지 않는다
		if (IsHeldByOtherSpecial(Candidate))
		{
			continue;
		}
		const float DistSq = (Candidate->GetActorLocation() - GetActorLocation()).SizeSquared();
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Candidate;
		}
	}
	return Best;
}

void AJockeyZombie::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	if (!HasServerAuthority() || IsDead() || AbilityPhase != PhaseLeaping)
	{
		return;
	}

	if (ACharacter* Victim = FindLeapImpactSurvivor())
	{
		BeginRide(Victim);
		return;
	}

	SetAbilityState(PhaseIdle, nullptr);
	bLeapLaunched = false;
	LeapCooldownTimer = LeapCooldown;
	StopAbilityMontage(0.15f);
}

void AJockeyZombie::SetRideCollision(bool bRiding)
{
	// 올라탄 동안은 생존자 캡슐과 겹쳐 있으므로 자기 캡슐 충돌과 이동 계산을 끈다.
	// 끄지 않으면 매 틱 두 캡슐이 서로 밀어내 생존자가 튀고, 중력이 자키를 생존자 몸 안으로 끌어내린다
	UCapsuleComponent* Capsule = GetCapsuleComponent();
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (bRiding)
	{
		if (bRideCollisionSaved) return;
		bRideCollisionSaved = true;
		if (Capsule)
		{
			CapsuleCollisionBeforeRide = static_cast<uint8>(Capsule->BodyInstance.CollisionEnabled);
			Capsule->BodyInstance.SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		if (Movement)
		{
			bMovementTickBeforeRide = Movement->IsComponentTickEnabled();
			Movement->StopMovementImmediately();
			Movement->SetComponentTickEnabled(false);
		}
		return;
	}

	if (!bRideCollisionSaved) return;
	bRideCollisionSaved = false;
	if (Capsule) Capsule->BodyInstance.SetCollisionEnabled(static_cast<ECollisionEnabled>(CapsuleCollisionBeforeRide));
	if (Movement)
	{
		Movement->SetComponentTickEnabled(bMovementTickBeforeRide);
		Movement->StopMovementImmediately();
	}
}

void AJockeyZombie::BeginRide(ACharacter* Victim)
{
	if (!HasServerAuthority() || !IsValidTarget(Victim) || IsHeldByOtherSpecial(Victim))
	{
		return;
	}

	RiddenTarget = Victim;
	RideDamageTimer = 0.0f;
	SteerTimer = 0.0f;
	bLeapLaunched = false;
	if (PathFollowingComponent) PathFollowingComponent->CancelMove();
	SetRideCollision(true);

	SetAbilityState(PhaseRiding, RiddenTarget);
	PlayAbilityMontage(JockeyRideMontage, 1.0f);
	UpdateRide(0.0f);
}

void AJockeyZombie::UpdateRide(float DeltaTime)
{
	if (!HasServerAuthority() || AbilityPhase != PhaseRiding)
	{
		return;
	}
	if (!IsActorAliveInWorld(RiddenTarget) || RiddenTarget->IsSurvivorDead())
	{
		EndRide();
		return;
	}

	// 생존자 발 위치에 자키 루트를 맞춘다. 올라탄 클립(jockey_ride)이 몸을 어깨 높이로 올려 둔다.
	// 높이는 생존자 목 높이를 따라간다: 키가 큰 생존자일수록 자키도 높이 앉는다
	const FVector VictimLocation = RiddenTarget->GetActorLocation();
	const UCapsuleComponent* VictimCapsule = RiddenTarget->GetCapsuleComponent();
	const float VictimFeetZ = VictimLocation.Z - (VictimCapsule ? VictimCapsule->GetScaledCapsuleHalfHeight() : 0.9f);
	const float RootZ = VictimFeetZ + RiddenTarget->GetJockeyRideNeckHeight() - RideRootBelowVictimNeck;
	const FRotator VictimRotation(0.0f, RiddenTarget->GetActorRotation().Yaw, 0.0f);
	const FVector Forward = RiddenTarget->GetActorQuat().GetForwardVector();
	if (USceneComponent* Root = GetRootComponent())
	{
		Root->SetWorldLocationAndRotation(
			FVector(VictimLocation.X + Forward.X * RideForwardOffset, VictimLocation.Y + Forward.Y * RideForwardOffset, RootZ),
			VictimRotation, false);
	}

	if (DeltaTime <= 0.0f) return;

	// 무작위 방향으로 생존자를 끌고 다닌다. 생존자 입력은 붙잡힌 동안 막혀 있어 서버의 이 입력만 먹는다
	SteerTimer -= DeltaTime;
	if (SteerTimer <= 0.0f)
	{
		SteerTimer = RandomRange(SteerChangeMin, SteerChangeMax);
		const float Yaw = RandomRange(-180.0f, 180.0f) * 3.14159265f / 180.0f;
		SteerDirection = FVector(std::cos(Yaw), std::sin(Yaw), 0.0f);
	}
	RiddenTarget->AddMovementInput(SteerDirection, 1.0f);

	RideDamageTimer += DeltaTime;
	if (RideDamageTimer >= RideDamageInterval)
	{
		RideDamageTimer = 0.0f;
		RiddenTarget->TakeZombieDamage(RideDamage, this);
		if (RiddenTarget->IsSurvivorDead())
		{
			EndRide();
		}
	}
}

void AJockeyZombie::EndRide()
{
	const bool bWasRiding = (AbilityPhase == PhaseRiding);
	RiddenTarget = nullptr;
	RideDamageTimer = 0.0f;
	bLeapLaunched = false;
	SetRideCollision(false);
	SetAbilityState(PhaseIdle, nullptr);
	LeapCooldownTimer = LeapCooldown;
	if (bWasRiding)
	{
		// 생존자 뒤쪽 바닥으로 떨어진다
		if (USceneComponent* Root = GetRootComponent())
		{
			const FVector Back = -GetActorQuat().GetForwardVector() * 0.8f;
			Root->SetWorldLocation(GetActorLocation() + FVector(Back.X, Back.Y, 0.3f), false);
		}
		StopAbilityMontage(0.15f);
	}
}

const char* AJockeyZombie::GetVictimPoseMontage() const
{
	return AbilityPhase == PhaseRiding ? JockeyVictimMontage : nullptr;
}

void AJockeyZombie::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!HasServerAuthority() || IsDead())
	{
		return;
	}

	LeapCooldownTimer = FMath::Max(0.0f, LeapCooldownTimer - DeltaTime);
	if (AbilityPhase == PhaseLeaping)
	{
		LeapElapsed += DeltaTime;
		if (bLeapLaunched)
		{
			if (ACharacter* Victim = FindLeapImpactSurvivor())
			{
				BeginRide(Victim);
				return;
			}
		}
		if (LeapElapsed > 2.5f)
		{
			SetAbilityState(PhaseIdle, nullptr);
			bLeapLaunched = false;
			LeapCooldownTimer = LeapCooldown;
			StopAbilityMontage(0.2f);
		}
	}
	else if (AbilityPhase == PhaseRiding)
	{
		UpdateRide(DeltaTime);
	}
}

void AJockeyZombie::UpdateMovement(float DeltaTime)
{
	if (AbilityPhase != PhaseIdle)
	{
		if (PathFollowingComponent) PathFollowingComponent->CancelMove();
		return;
	}
	AZombieActor::UpdateMovement(DeltaTime);
}

void AJockeyZombie::TryPrimaryAttack(float DeltaTime)
{
	if (AbilityPhase != PhaseIdle)
	{
		return;
	}

	if (CanCommitSpecialAbility() && CanLeap())
	{
		StartLeap();
		return;
	}

	if (IsValidTarget(Target))
	{
		FVector Diff = Target->GetActorLocation() - GetActorLocation();
		Diff.Z = 0.0f;
		if (Diff.SizeSquared() <= AttackRadius * AttackRadius && AttackTimer <= 0.0f)
		{
			Target->TakeZombieMeleeDamage(MeleeDamage, this);
			AttackTimer = AttackCooldown;
			AZombieActor::TryPrimaryAttack(DeltaTime);
		}
	}
}

void AJockeyZombie::OnAbilityNotify(const FString& NotifyName)
{
	if (!HasServerAuthority() || IsDead())
	{
		return;
	}

	if (NotifyName == "PounceStart" && AbilityPhase == PhaseLeaping && !bLeapLaunched)
	{
		bLeapLaunched = true;
		LaunchCharacter(LeapDirection, LeapLaunchStrength);
	}
}

void AJockeyZombie::ApplyDamage(int32 DamageAmount, AActor* DamageInstigator)
{
	// 동료가 맞히면 떨어진다
	if (HasServerAuthority() && DamageAmount > 0 && AbilityPhase == PhaseRiding)
	{
		EndRide();
	}
	AZombieActor::ApplyDamage(DamageAmount, DamageInstigator);
}

void AJockeyZombie::ReleaseActiveAbilityEffects()
{
	EndRide();
}

void AJockeyZombie::ResetPooledAbilityState()
{
	SetRideCollision(false);
	RiddenTarget = nullptr;
	LeapCooldownTimer = 0.0f;
	LeapElapsed = 0.0f;
	RideDamageTimer = 0.0f;
	SteerTimer = 0.0f;
	bLeapLaunched = false;
}

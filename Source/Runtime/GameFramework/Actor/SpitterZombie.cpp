#include "EnginePCH.h"
#include "GameFramework/Actor/SpitterZombie.h"
#include "Game/GameTuningLua.h"
#include "Components/ZombieVoiceComponent.h"
#include "Components/CharacterMovementComponent.h"
#include "Components/PathFollowingComponent.h"
#include "Components/ZombieStatusComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Actor/AcidSpitProjectile.h"
#include "GameFramework/Actor/AcidPoolActor.h"
#include "Collision/HitResult.h"
#include <cmath>

ASpitterZombie::ASpitterZombie()
{
	SetReplicates(true);
	DisableDefaultCombatTuningScript();
	if (VoiceComponent) VoiceComponent->SetVoiceSet("Spitter");
	// 간보기 AI: 침 사거리(최대 18m) 안쪽 먼 곳에서 간을 보다가 침을 뱉는다
	bUseStalkAI = true;
	StalkMinRange = 9.0f;
	StalkMaxRange = 14.0f;
	// 침을 뱉으면 곧장 도망쳐 다음 기회를 기다린다. 다른 특수 감염자에게 붙잡힌 생존자를 즐겨 노린다
	bFleeUntilReady = true;
	bPreferPinnedTargets = true;
	RetreatMaxTime = 9.0f;
	bUseBaseRightHandMelee = false;

	if (StatusComponent) StatusComponent->InitializeHealth(10);
	DetectionRadius = 22.0f;
	AttackRadius = 2.0f;
	AttackCooldown = 1.5f;
	GetCharacterMovement()->MaxWalkSpeed = 420.0f;

	ConfigureZombieAssets(
		"FBX/Spitter_All/Spitter_All.fbx.bin",
		"Animations/Spitter.animblueprint",
		FVector(0.01f, 0.01f, 0.01f),
		FVector(0.0f, 0.0f, -1.0f));
}

void ASpitterZombie::ApplySpecialAbilityTuning()
{
	const auto Value = [](const char* Field, float Default)
	{
		return GameTuningLua::GetSpecialZombieValue("Spitter", Field, Default);
	};
	SpitMinRange = Value("SpitMinRange", SpitMinRange);
	SpitMaxRange = Value("SpitMaxRange", SpitMaxRange);
	SpitHorizontalSpeed = Value("SpitHorizontalSpeed", SpitHorizontalSpeed);
	SpitMinFlightTime = Value("SpitMinFlightTime", SpitMinFlightTime);
	SpitMaxFlightTime = Value("SpitMaxFlightTime", SpitMaxFlightTime);
	SpitGravityScale = Value("SpitGravityScale", SpitGravityScale);
	SpitCooldown = Value("SpitCooldown", SpitCooldown);
	DeathPoolRadius = Value("DeathPoolRadius", DeathPoolRadius);
	DeathPoolDuration = Value("DeathPoolDuration", DeathPoolDuration);
	MeleeDamage = static_cast<int32>(std::lround(Value("MeleeDamage", static_cast<float>(MeleeDamage))));
}

bool ASpitterZombie::CanSpit() const
{
	if (!HasServerAuthority() || IsDead() || AbilityPhase != PhaseIdle)
	{
		return false;
	}
	if (StatusComponent && !StatusComponent->CanUseAbility())
	{
		return false;
	}
	if (SpitCooldownTimer > 0.0f || !IsValidTarget(Target))
	{
		return false;
	}

	const float DistSq = (Target->GetActorLocation() - GetActorLocation()).SizeSquared();
	return DistSq >= SpitMinRange * SpitMinRange && DistSq <= SpitMaxRange * SpitMaxRange;
}

void ASpitterZombie::Spit()
{
	UWorld* World = GetWorld();
	if (!World || !HasServerAuthority() || IsDead())
	{
		return;
	}

	const FVector MouthOrigin = GetActorLocation() + GetActorQuat().GetForwardVector() * 1.05f + FVector(0.0f, 0.0f, 0.70f);
	FVector LaunchVelocity = GetActorQuat().GetForwardVector() * SpitHorizontalSpeed;
	if (IsValidTarget(Target))
	{
		// 비행 시간을 거리에 비례해 정하고 그 시간에 대상 캡슐 중심에 닿는 속도를 역산한다
		// 수평 속도 = 수평 거리 / T, 수직 속도 = (높이차 + g*T^2/2) / T
		// 침이 눈에 보이는 포물선을 그리며 날아가 대상 발밑에 떨어진다
		const FVector ToTarget = Target->GetActorLocation() - MouthOrigin;
		const FVector Horizontal(ToTarget.X, ToTarget.Y, 0.0f);
		const float G = 9.81f * SpitGravityScale;
		const float FlightTime = FMath::Clamp(Horizontal.Size() / SpitHorizontalSpeed, SpitMinFlightTime, SpitMaxFlightTime);
		LaunchVelocity = Horizontal / FlightTime;
		LaunchVelocity.Z = (ToTarget.Z + 0.5f * G * FlightTime * FlightTime) / FlightTime;
	}

	FTransform SpawnTransform(FRotator::Identitiy, MouthOrigin, FVector::OneVector);
	AAcidSpitProjectile* Projectile = Cast<AAcidSpitProjectile>(
		World->SpawnActorDeferred(AAcidSpitProjectile::StaticClass(), NAME_None, &SpawnTransform));
	if (Projectile)
	{
		World->FinishSpawningActor(Projectile);
		Projectile->LaunchProjectile(MouthOrigin, LaunchVelocity.GetSafeNormal(), LaunchVelocity.Size(), SpitGravityScale, this);
	}
	SpitCooldownTimer = SpitCooldown;
}

void ASpitterZombie::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!HasServerAuthority() || IsDead())
	{
		return;
	}

	SpitCooldownTimer = FMath::Max(0.0f, SpitCooldownTimer - DeltaTime);
	if (AbilityPhase != PhaseIdle)
	{
		AbilityElapsed += DeltaTime;
		if (IsValidTarget(Target))
		{
			FaceTargetHorizontal(Target->GetActorLocation());
		}
		const float MaxDuration = (AbilityPhase == PhaseSpitting) ? 1.45f : 0.95f;
		if (AbilityElapsed >= MaxDuration)
		{
			SetAbilityState(PhaseIdle, nullptr);
			AbilityElapsed = 0.0f;
		}
	}
}

ACharacter* ASpitterZombie::FindTarget()
{
	ACharacter* Found = AZombieActor::FindTarget();
	UWorld* World = GetWorld();
	// 아직 아무도 알아채지 못했으면 붙잡힌 생존자도 모른다
	if (!Found || !World || !World->GetPersistentLevel()) return Found;

	TArray<ACharacter*> Survivors;
	TArray<AZombieActor*> Specials;
	for (AActor* Actor : World->GetPersistentLevel()->GetActors())
	{
		if (AZombieActor* Zombie = Cast<AZombieActor>(Actor))
		{
			if (Zombie != this && Zombie->IsPooledActive() && !Zombie->IsDead()) Specials.Add(Zombie);
		}
		else if (ACharacter* Candidate = Cast<ACharacter>(Actor); Candidate && IsValidTarget(Candidate))
		{
			Survivors.Add(Candidate);
		}
	}
	const float RangeSquared = SpitMaxRange * SpitMaxRange;
	ACharacter* BestPrey = nullptr;
	float BestSquared = RangeSquared;
	for (ACharacter* Survivor : Survivors)
	{
		const float DistanceSquared = (Survivor->GetActorLocation() - GetActorLocation()).SizeSquared();
		if (DistanceSquared > BestSquared) continue;
		for (AZombieActor* Special : Specials)
		{
			if (Special->IsPinning(Survivor))
			{
				BestPrey = Survivor;
				BestSquared = DistanceSquared;
				break;
			}
		}
	}
	return BestPrey ? BestPrey : Found;
}

void ASpitterZombie::UpdateMovement(float DeltaTime)
{
	if (AbilityPhase != PhaseIdle)
	{
		if (PathFollowingComponent) PathFollowingComponent->CancelMove();
		if (GetCharacterMovement()) GetCharacterMovement()->StopMovementImmediately();
		return;
	}
	AZombieActor::UpdateMovement(DeltaTime);
}

void ASpitterZombie::TryPrimaryAttack(float DeltaTime)
{
	(void)DeltaTime;
	if (AbilityPhase != PhaseIdle || !IsValidTarget(Target))
	{
		return;
	}

	if (CanCommitSpecialAbility() && CanSpit())
	{
		if (PathFollowingComponent) PathFollowingComponent->CancelMove();
		if (GetCharacterMovement()) GetCharacterMovement()->StopMovementImmediately();
		FaceTargetHorizontal(Target->GetActorLocation());
		AbilityElapsed = 0.0f;
		SetAbilityState(PhaseSpitting, nullptr);
		PlayAbilityMontage("Animations/Spitter_Spit.animmontage", 1.1f);
		return;
	}

	FVector Diff = Target->GetActorLocation() - GetActorLocation();
	Diff.Z = 0.0f;
	if (Diff.SizeSquared() <= AttackRadius * AttackRadius && AttackTimer <= 0.0f)
	{
		if (PathFollowingComponent) PathFollowingComponent->CancelMove();
		if (GetCharacterMovement()) GetCharacterMovement()->StopMovementImmediately();
		FaceTargetHorizontal(Target->GetActorLocation());
		AbilityElapsed = 0.0f;
		AttackTimer = AttackCooldown;
		SetAbilityState(PhaseMelee, nullptr);
		PlayAbilityMontage("Animations/Spitter_Melee.animmontage", 1.1f);
	}
}

void ASpitterZombie::OnAbilityNotify(const FString& NotifyName)
{
	if (!HasServerAuthority() || IsDead())
	{
		return;
	}

	if (NotifyName == "SpitRelease" && AbilityPhase == PhaseSpitting)
	{
		Spit();
	}
	else if (NotifyName == "MeleeHit" && AbilityPhase == PhaseMelee)
	{
		if (IsValidTarget(Target))
		{
			FVector Diff = Target->GetActorLocation() - GetActorLocation();
			Diff.Z = 0.0f;
			if (Diff.SizeSquared() <= (AttackRadius + 0.6f) * (AttackRadius + 0.6f))
			{
				Target->TakeZombieMeleeDamage(MeleeDamage, this);
			}
		}
	}
}

void ASpitterZombie::ReleaseActiveAbilityEffects()
{
	SetAbilityState(PhaseIdle, nullptr);
	AbilityElapsed = 0.0f;
}

void ASpitterZombie::ResetPooledAbilityState()
{
	SpitCooldownTimer = 0.0f;
	AbilityElapsed = 0.0f;
}

void ASpitterZombie::OnDeath(AActor* Killer)
{
	Super::OnDeath(Killer);
	SpawnDeathAcidPool();
}

void ASpitterZombie::SpawnDeathAcidPool()
{
	UWorld* World = GetWorld();
	if (!World || !HasServerAuthority())
	{
		return;
	}

	// 캡슐 중심에서 아래로 쏴서 발밑 바닥을 찾는다. 못 찾으면 발 높이를 쓴다
	FVector SpawnLocation = GetActorLocation() - FVector(0.0f, 0.0f, 1.0f);
	FHitResult GroundHit;
	const FCollisionQueryParams GroundParams(this);
	if (World->RaycastSingle(
		FRay(GetActorLocation(), FVector(0.0f, 0.0f, -1.0f)),
		GroundHit,
		4.0f,
		ECollisionChannel::WorldStatic,
		GroundParams))
	{
		SpawnLocation = GroundHit.ImpactPoint;
	}
	SpawnLocation.Z += 0.04f;

	FTransform PoolTransform(FRotator::Identitiy, SpawnLocation, FVector::OneVector);
	AAcidPoolActor* Pool = Cast<AAcidPoolActor>(
		World->SpawnActorDeferred(AAcidPoolActor::StaticClass(), NAME_None, &PoolTransform));
	if (Pool)
	{
		Pool->ActivatePool(DeathPoolRadius, DeathPoolDuration, this);
		World->FinishSpawningActor(Pool);
	}
}

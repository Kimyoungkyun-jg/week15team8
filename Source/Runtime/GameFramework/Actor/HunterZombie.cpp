#include "EnginePCH.h"
#include "GameFramework/Actor/HunterZombie.h"
#include "Game/GameTuningLua.h"
#include "Components/ZombieVoiceComponent.h"
#include "Animation/AnimGraphInstance.h"
#include "Collision/HitResult.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CharacterMovementComponent.h"
#include "Components/PathFollowingComponent.h"
#include "Components/SurvivorStatusComponent.h"
#include "Components/ZombieStatusComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include <cmath>

AHunterZombie::AHunterZombie()
{
	SetReplicates(true);
	DisableDefaultCombatTuningScript();
	if (VoiceComponent) VoiceComponent->SetVoiceSet("Hunter");
	// 간보기 AI: 덮치기 거리(3.5~14m) 안에서 간을 보다가 덮친다
	bUseStalkAI = true;
	StalkMinRange = 7.0f;
	StalkMaxRange = 11.0f;
	// 한 방향으로 둘레를 돌다가 빈틈(생존자가 다른 곳을 볼 때)에 멈춰 비명을 지르고 덮친다
	bStalkCircle = true;
	AbilityWindupTime = 0.5f;
	bUseBaseRightHandMelee = false;

	if (StatusComponent) StatusComponent->InitializeHealth(12);
	DetectionRadius = 20.0f;
	AttackRadius = 2.0f;
	AttackCooldown = 1.4f;
	GetCharacterMovement()->MaxWalkSpeed = 500.0f;

	ConfigureZombieAssets(
		"FBX/Hunter_All/Hunter_All.fbx.bin",
		"Animations/Hunter.animblueprint",
		FVector(0.01f, 0.01f, 0.01f), 
		FVector(0.0f, 0.0f, -1.0f));
}

void AHunterZombie::ApplySpecialAbilityTuning()
{
	const auto Value = [](const char* Field, float Default)
	{
		return GameTuningLua::GetSpecialZombieValue("Hunter", Field, Default);
	};
	PounceMinRange = Value("PounceMinRange", PounceMinRange);
	PounceMaxRange = Value("PounceMaxRange", PounceMaxRange);
	PounceLaunchStrength = Value("PounceLaunchStrength", PounceLaunchStrength);
	PounceHitRadius = Value("PounceHitRadius", PounceHitRadius);
	PounceCooldown = Value("PounceCooldown", PounceCooldown);
	PinDamage = static_cast<int32>(std::lround(Value("PinDamage", static_cast<float>(PinDamage))));
	MeleeDamage = static_cast<int32>(std::lround(Value("MeleeDamage", static_cast<float>(MeleeDamage))));
	PinDamageInterval = Value("PinDamageInterval", PinDamageInterval);
}

bool AHunterZombie::CanPounce() const
{
	if (!HasServerAuthority() || IsDead() || AbilityPhase != PhaseIdle)
	{
		return false;
	}
	if (StatusComponent && !StatusComponent->CanUseAbility())
	{
		return false;
	}
	if (PounceCooldownTimer > 0.0f || !CanJump() || !IsValidTarget(Target) || IsHeldByOtherSpecial(Target))
	{
		return false;
	}

	const float DistSq = (Target->GetActorLocation() - GetActorLocation()).SizeSquared();
	return DistSq >= PounceMinRange * PounceMinRange && DistSq <= PounceMaxRange * PounceMaxRange;
}

void AHunterZombie::StartPounce()
{
	if (!HasServerAuthority() || !IsValidTarget(Target))
	{
		return;
	}

	if (PathFollowingComponent) PathFollowingComponent->CancelMove();
	if (GetCharacterMovement()) GetCharacterMovement()->StopMovementImmediately();

	FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
	ToTarget.Z = 0.0f;
	const FVector Forward = ToTarget.GetSafeNormal();
	PounceLaunchDirection = (Forward + FVector(0.0f, 0.0f, 0.48f)).GetSafeNormal();

	FaceTargetHorizontal(Target->GetActorLocation());
	PounceAirElapsed = 0.0f;
	bPounceLaunched = false;
	SetAbilityState(PhasePouncing, nullptr);
	PlayAbilityMontage("Animations/Hunter_Pounce.animmontage", 1.0f);
}

ACharacter* AHunterZombie::FindPounceImpactSurvivor() const
{
	UWorld* World = GetWorld();
	if (!World || !World->GetPersistentLevel())
	{
		return nullptr;
	}

	ACharacter* Best = nullptr;
	float BestDistSq = PounceHitRadius * PounceHitRadius;
	for (AActor* Actor : World->GetPersistentLevel()->GetActors())
	{
		ACharacter* Candidate = Cast<ACharacter>(Actor);
		if (!IsValidTarget(Candidate) || IsHeldByOtherSpecial(Candidate))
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

void AHunterZombie::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	if (!HasServerAuthority() || IsDead() || AbilityPhase != PhasePouncing)
	{
		return;
	}

	if (ACharacter* Victim = FindPounceImpactSurvivor())
	{
		BeginPin(Victim);
		return;
	}

	SetAbilityState(PhaseIdle, nullptr);
	bPounceLaunched = false;
	PounceCooldownTimer = PounceCooldown;
	PlayAbilityMontage("Animations/Hunter_Land.animmontage", 1.0f);
}

void AHunterZombie::BeginPin(ACharacter* Victim)
{
	if (!HasServerAuthority() || !IsValidTarget(Victim) || IsHeldByOtherSpecial(Victim))
	{
		return;
	}

	PinnedTarget = Victim;
	PinDamageTimer = 0.0f;
	bPounceLaunched = false;
	if (GetCharacterMovement()) GetCharacterMovement()->StopMovementImmediately();
	if (PathFollowingComponent) PathFollowingComponent->CancelMove();

	if (USurvivorStatusComponent* Status = PinnedTarget->GetSurvivorStatusComponent())
	{
		Status->ApplyPinEffect(GetUniqueEffectSourceId(), this);
	}

	if (GetRootComponent())
	{
		const FVector PinPos = PinnedTarget->GetActorLocation();
		GetRootComponent()->SetWorldLocation(PinPos, false);
	}
	FaceTargetHorizontal(PinnedTarget->GetActorLocation());

	SetAbilityState(PhasePinning, PinnedTarget);
	PlayAbilityMontage("Animations/Hunter_Pummel.animmontage", 1.0f);
}

void AHunterZombie::UpdatePinDamage(float DeltaTime)
{
	if (!HasServerAuthority() || AbilityPhase != PhasePinning)
	{
		return;
	}

	if (!IsActorAliveInWorld(PinnedTarget) || PinnedTarget->IsSurvivorDead())
	{
		EndPin();
		return;
	}

	if (GetCharacterMovement()) GetCharacterMovement()->StopMovementImmediately();
	PinDamageTimer += DeltaTime;
	if (PinDamageTimer >= PinDamageInterval)
	{
		PinDamageTimer = 0.0f;
		PinnedTarget->TakeZombieMeleeDamage(PinDamage, this);
		if (PinnedTarget->IsSurvivorDead())
		{
			EndPin();
		}
	}
}

void AHunterZombie::EndPin()
{
	if (IsActorAliveInWorld(PinnedTarget))
	{
		if (USurvivorStatusComponent* Status = PinnedTarget->GetSurvivorStatusComponent())
		{
			Status->ClearEffectsFrom(GetUniqueEffectSourceId());
		}
	}

	const bool bWasPinning = (AbilityPhase == PhasePinning);
	PinnedTarget = nullptr;
	PinDamageTimer = 0.0f;
	bPounceLaunched = false;
	SetAbilityState(PhaseIdle, nullptr);
	PounceCooldownTimer = PounceCooldown;
	if (bWasPinning)
	{
		StopAbilityMontage(0.1f);
	}
}

void AHunterZombie::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!HasServerAuthority() || IsDead())
	{
		return;
	}

	PounceCooldownTimer = FMath::Max(0.0f, PounceCooldownTimer - DeltaTime);
	if (AbilityPhase == PhasePouncing)
	{
		PounceAirElapsed += DeltaTime;
		if (bPounceLaunched)
		{
			if (ACharacter* Victim = FindPounceImpactSurvivor())
			{
				BeginPin(Victim);
				return;
			}
			HoldPounceAirPose();
		}
		if (PounceAirElapsed > 2.5f)
		{
			SetAbilityState(PhaseIdle, nullptr);
			bPounceLaunched = false;
			PounceCooldownTimer = PounceCooldown;
			StopAbilityMontage(0.2f);   // 멈춰 둔 공중 자세를 푼다
		}
	}
	else if (AbilityPhase == PhasePinning)
	{
		UpdatePinDamage(DeltaTime);
	}
}

void AHunterZombie::HoldPounceAirPose()
{
	// 도약 클립(0.33초)은 몸을 뻗는 자세로 끝난다. 끝나서 걷기 자세로 돌아가지 않도록
	// 끝 직전에 멈춰 착지(Landed → Hunter_Land)나 덮치기(Hunter_Pummel)가 바꿀 때까지 유지한다.
	// 멈춤 상태는 몽타주 복제(MontagePaused)로 클라이언트에도 간다
	USkeletalMeshComponent* MeshComponent = GetSkeletalMeshComponent();
	UAnimGraphInstance* Anim = Cast<UAnimGraphInstance>(MeshComponent ? MeshComponent->GetAnimInstance() : nullptr);
	if (!Anim || !Anim->IsPlayingMontage() || Anim->IsMontagePaused()) return;
	const float Length = Anim->GetMontageLength();
	if (Length > 0.0f && Anim->GetMontagePosition() >= Length * 0.9f)
		Anim->SetMontagePosition(Length * 0.95f, true);
}

const char* AHunterZombie::GetVictimPoseMontage() const
{
	// 덮친 동안 생존자는 등을 대고 깔린 자세 (L4D2 Idle_Incap_Pounced)
	return AbilityPhase == PhasePinning ? "Animations/Survivor/Victim_Pounced.animmontage" : nullptr;
}

void AHunterZombie::UpdateMovement(float DeltaTime)
{
	if (AbilityPhase != PhaseIdle)
	{
		if (PathFollowingComponent) PathFollowingComponent->CancelMove();
		return;
	}
	AZombieActor::UpdateMovement(DeltaTime);
}

void AHunterZombie::TryPrimaryAttack(float DeltaTime)
{
	(void)DeltaTime;
	if (AbilityPhase != PhaseIdle)
	{
		return;
	}

	if (CanCommitSpecialAbility() && CanPounce())
	{
		StartPounce();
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

void AHunterZombie::OnAbilityNotify(const FString& NotifyName)
{
	if (!HasServerAuthority() || IsDead())
	{
		return;
	}

	if (NotifyName == "PounceStart" && AbilityPhase == PhasePouncing && !bPounceLaunched)
	{
		bPounceLaunched = true;
		LaunchCharacter(PounceLaunchDirection, PounceLaunchStrength);
	}
	else if (NotifyName == "PummelHit" && AbilityPhase == PhasePinning)
	{
		if (!IsActorAliveInWorld(PinnedTarget) || PinnedTarget->IsSurvivorDead())
		{
			EndPin();
			return;
		}
		PinDamageTimer = 0.0f;
		PinnedTarget->TakeZombieMeleeDamage(PinDamage, this);
		if (PinnedTarget->IsSurvivorDead())
		{
			EndPin();
		}
	}
}

void AHunterZombie::ApplyDamage(int32 DamageAmount, AActor* DamageInstigator)
{
	if (HasServerAuthority() && DamageAmount > 0 && AbilityPhase == PhasePinning)
	{
		EndPin();
	}
	AZombieActor::ApplyDamage(DamageAmount, DamageInstigator);
}

void AHunterZombie::ReleaseActiveAbilityEffects()
{
	EndPin();
}

void AHunterZombie::ResetPooledAbilityState()
{
	PinnedTarget = nullptr;
	PounceCooldownTimer = 0.0f;
	PounceAirElapsed = 0.0f;
	PinDamageTimer = 0.0f;
	bPounceLaunched = false;
}

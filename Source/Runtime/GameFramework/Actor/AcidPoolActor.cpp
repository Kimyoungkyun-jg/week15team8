#include "EnginePCH.h"
#include "GameFramework/Actor/AcidPoolActor.h"
#include "Game/GameTuningLua.h"
#include "Asset/AssetManager.h"
#include "Components/ParticleSystemComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SurvivorStatusComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Actor/ZombieActor.h"
#include "GameFramework/Character.h"
#include "Particles/ParticleSystem.h"
#include <cmath>

AAcidPoolActor::AAcidPoolActor()
{
	SetReplicates(true);
	SetActorEnableCollision(false);
	PrimaryActorTick.bCanEverTick = true;

	PoolParticleComponent = CreateDefaultSubobject<UParticleSystemComponent>("AcidPoolParticle");
	PoolParticleComponent->SetupAttachment(GetRootComponent());
	PoolParticleComponent->SetAutoActivate(false);
	PoolParticleComponent->SetVisibility(false);
	PoolParticleComponent->SetHiddenInGame(true);
	if (UParticleSystem* AcidTemplate = UAssetManager::LoadParticleSystem("Particles/SpitterAcidPool.particle"))
	{
		PoolParticleComponent->InitializeSystem(AcidTemplate);
	}
	PoolParticleComponent->Deactivate();

	PoolLightComponent = CreateDefaultSubobject<UPointLightComponent>("AcidPoolLight");
	PoolLightComponent->SetupAttachment(GetRootComponent());
	PoolLightComponent->SetRelativeLocation(FVector(0.0f, 0.0f, 0.45f));
	PoolLightComponent->SetLightColor(FColor(75, 255, 45, 255));
	PoolLightComponent->SetIntensity(1.6f);
	PoolLightComponent->SetCastShadows(false);
	PoolLightComponent->SetAttenuationRadius(2.0f);
	UpdatePoolPresentation();
}

void AAcidPoolActor::BeginPlay()
{
	Super::BeginPlay();
	UpdatePoolPresentation();
}

void AAcidPoolActor::InitializeReplicatedPresentation()
{
	Super::InitializeReplicatedPresentation();
	UpdatePoolPresentation();
}

void AAcidPoolActor::TickReplicatedPresentation(float DeltaTime)
{
	Super::TickReplicatedPresentation(DeltaTime);
	if (!bPoolActive)
	{
		return;
	}
	UpdateLightPulse(DeltaTime);
	if (PoolParticleComponent)
	{
		if (!PoolParticleComponent->IsActive())
		{
			UpdatePoolPresentation();
		}
		PoolParticleComponent->TickComponent(DeltaTime);
	}
}

void AAcidPoolActor::ActivatePool(float InRadius, float InDuration, AActor* InInstigator)
{
	if (GetWorld() && GetWorld()->IsNetClient())
	{
		return;
	}

	PoolRadius = FMath::Max(InRadius, 0.5f);
	RemainingDuration = FMath::Max(InDuration, 0.5f);
	DamageInterval = GameTuningLua::GetSpecialZombieValue("Spitter", "PoolDamageInterval", DamageInterval);
	DamagePerTick = static_cast<int32>(std::lround(GameTuningLua::GetSpecialZombieValue(
		"Spitter", "PoolDamagePerTick", static_cast<float>(DamagePerTick))));
	InstigatorActor = InInstigator;
	bPoolActive = true;
	UpdatePoolPresentation();
}

void AAcidPoolActor::OnRep_PoolState()
{
	UpdatePoolPresentation();
}

void AAcidPoolActor::UpdatePoolPresentation()
{
	if (PoolParticleComponent)
	{
		// SpitterAcidPool.particle은 반지름 1m 기준으로 만들어져 있어 XY 스케일이 곧 반지름이다
		const float ScaleRatio = FMath::Max(PoolRadius, 0.5f);
		PoolParticleComponent->SetRelativeScale3D(FVector(ScaleRatio, ScaleRatio, 1.0f));
		if (bPoolActive)
		{
			if (!PoolParticleComponent->GetTemplate())
			{
				if (UParticleSystem* AcidTemplate = UAssetManager::LoadParticleSystem("Particles/SpitterAcidPool.particle"))
				{
					PoolParticleComponent->InitializeSystem(AcidTemplate);
				}
			}
			PoolParticleComponent->SetVisibility(true);
			PoolParticleComponent->SetHiddenInGame(false);
			if (!PoolParticleComponent->IsActive())
			{
				PoolParticleComponent->Activate(true);
			}
			else if (!GetWorld() || !GetWorld()->IsNetClient())
			{
				PoolParticleComponent->SetComponentTickEnabled(true);
			}
		}
		else
		{
			PoolParticleComponent->DeactivateSystem();
			PoolParticleComponent->SetVisibility(false);
			PoolParticleComponent->SetHiddenInGame(true);
		}
	}
	if (PoolLightComponent)
	{
		PoolLightComponent->SetAttenuationRadius(FMath::Max(PoolRadius, 0.5f) * 1.3f);
		PoolLightComponent->SetVisibility(bPoolActive);
		PoolLightComponent->SetHiddenInGame(!bPoolActive);
	}
}

void AAcidPoolActor::UpdateLightPulse(float DeltaTime)
{
	if (!std::isfinite(DeltaTime) || DeltaTime <= 0.0f)
	{
		return;
	}
	VisualElapsed += DeltaTime;
	if (PoolLightComponent && bPoolActive)
	{
		const float Pulse = 1.2f + 0.25f * std::sin(VisualElapsed * 6.5f);
		PoolLightComponent->SetIntensity(Pulse);
	}
}

uint32 AAcidPoolActor::GetPoolEffectSourceId() const
{
	if (GetNetActorId() != 0)
	{
		return GetNetActorId();
	}
	return GetUUID() != 0 ? GetUUID() : 1u;
}

void AAcidPoolActor::ClearAllPoolEffects()
{
	UWorld* World = GetWorld();
	if (!World || World->IsNetClient() || !World->GetPersistentLevel())
	{
		return;
	}

	const uint32 SourceId = GetPoolEffectSourceId();
	for (AActor* Actor : World->GetPersistentLevel()->GetActors())
	{
		ACharacter* Character = Cast<ACharacter>(Actor);
		if (!IsValid(Character) || Cast<AZombieActor>(Character))
		{
			continue;
		}
		if (USurvivorStatusComponent* Status = Character->GetSurvivorStatusComponent())
		{
			Status->ClearEffectsFrom(SourceId);
		}
	}
}

void AAcidPoolActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || World->IsNetClient() || !bPoolActive)
	{
		return;
	}

	RemainingDuration -= DeltaTime;
	UpdateLightPulse(DeltaTime);
	if (RemainingDuration <= 0.0f)
	{
		bPoolActive = false;
		ClearAllPoolEffects();
		World->DestroyActor(this);
		return;
	}

	if (!World->GetPersistentLevel())
	{
		return;
	}

	const uint32 SourceId = GetPoolEffectSourceId();
	const FVector PoolLocation = GetActorLocation();
	const float RadiusSq = PoolRadius * PoolRadius;
	AActor* ValidInstigator = this;
	if (InstigatorActor)
	{
		const TArray<AActor*>& LevelActors = World->GetPersistentLevel()->GetActors();
		for (int32 ActorIdx = 0; ActorIdx < LevelActors.Num(); ++ActorIdx)
		{
			if (LevelActors[ActorIdx] == InstigatorActor && !World->IsPendingDestroy(InstigatorActor))
			{
				ValidInstigator = InstigatorActor;
				break;
			}
		}
	}

	for (AActor* Actor : World->GetPersistentLevel()->GetActors())
	{
		ACharacter* Candidate = Cast<ACharacter>(Actor);
		if (!IsValid(Candidate) || Cast<AZombieActor>(Candidate) || Candidate->IsSurvivorDead())
		{
			continue;
		}

		USurvivorStatusComponent* Status = Candidate->GetSurvivorStatusComponent();
		const FVector Delta = Candidate->GetActorLocation() - PoolLocation;
		const float HorizDistSq = Delta.X * Delta.X + Delta.Y * Delta.Y;
		// 캡슐 중심은 발에서 약 1m 위다. 위층·계단 위 생존자까지 맞지 않도록 높이 허용치를 좁힌다
		const bool bInsidePool = (HorizDistSq <= RadiusSq) && (std::fabs(Delta.Z) <= 1.4f);
		if (Status)
		{
			if (bInsidePool) Status->ApplyDamageOverTime(SourceId, DamagePerTick, DamageInterval, DamageInterval + 0.15f, ValidInstigator);
			else Status->ClearEffectsFrom(SourceId);
			continue;
		}
		// 상태 컴포넌트가 없는 생존자: 들어온 순간 한 번, 그 뒤로 DamageInterval마다 피해를 준다
		if (!bInsidePool)
		{
			DamageTimers.Remove(Candidate);
			continue;
		}
		float* Timer = DamageTimers.Find(Candidate);
		if (!Timer)
		{
			DamageTimers.Add(Candidate, 0.0f);
			Candidate->TakeZombieDamage(DamagePerTick, ValidInstigator);
			continue;
		}
		*Timer += DeltaTime;
		if (*Timer >= DamageInterval)
		{
			*Timer -= DamageInterval;
			Candidate->TakeZombieDamage(DamagePerTick, ValidInstigator);
		}
	}
}

void AAcidPoolActor::EndPlay()
{
	bPoolActive = false;
	if (PoolParticleComponent)
	{
		PoolParticleComponent->DeactivateSystem();
	}
	ClearAllPoolEffects();
	Super::EndPlay();
}

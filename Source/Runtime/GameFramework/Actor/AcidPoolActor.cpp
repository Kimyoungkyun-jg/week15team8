#include "EnginePCH.h"
#include "GameFramework/Actor/AcidPoolActor.h"
#include "Asset/AssetManager.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SurvivorStatusComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Actor/ZombieActor.h"
#include "GameFramework/Character.h"
#include "Render/Material.h"
#include "Render/Mesh.h"
#include <cmath>

AAcidPoolActor::AAcidPoolActor()
{
	SetReplicates(true);
	SetActorEnableCollision(false);
	PrimaryActorTick.bCanEverTick = true;

	PoolMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>("AcidPoolMesh");
	PoolMeshComponent->SetupAttachment(GetRootComponent());
	PoolMeshComponent->BodyInstance.CollisionEnabled = ECollisionEnabled::NoCollision;
	if (UStaticMesh* SphereMesh = UAssetManager::GetAssetByPath<UStaticMesh>("Sphere"))
	{
		PoolMeshComponent->SetStaticMesh(SphereMesh);
	}
	if (UMaterial* BaseMaterial = UAssetManager::GetAssetByPath<UMaterial>("DefaultMaterial"))
	{
		UMaterial* AcidMat = NewObject<UMaterial>();
		if (AcidMat)
		{
			AcidMat->CopySettingsFrom(*BaseMaterial);
			AcidMat->BaseColor = FVector4(0.18f, 0.92f, 0.14f, 1.0f);
			AcidMat->EmissiveColor = FVector(0.22f, 1.0f, 0.12f);
			AcidMat->EmissiveFactor = 2.5f;
			PoolMeshComponent->SetMaterial(0, AcidMat);
		}
	}

	PoolLightComponent = CreateDefaultSubobject<UPointLightComponent>("AcidPoolLight");
	PoolLightComponent->SetupAttachment(GetRootComponent());
	PoolLightComponent->SetRelativeLocation(FVector(0.0f, 0.0f, 0.35f));
	PoolLightComponent->SetLightColor(FColor(70, 255, 50, 255));
	PoolLightComponent->SetIntensity(1.6f);
	PoolLightComponent->SetAttenuationRadius(5.5f);
	UpdatePoolPresentation();
}

void AAcidPoolActor::InitializeReplicatedPresentation()
{
	Super::InitializeReplicatedPresentation();
	UpdatePoolPresentation();
}

void AAcidPoolActor::ActivatePool(float InRadius, float InDuration, AActor* InInstigator)
{
	if (GetWorld() && GetWorld()->IsNetClient())
	{
		return;
	}

	PoolRadius = FMath::Max(InRadius, 0.5f);
	RemainingDuration = FMath::Max(InDuration, 0.5f);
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
	if (PoolMeshComponent)
	{
		const float Diameter = FMath::Max(PoolRadius, 0.5f) * 2.0f;
		PoolMeshComponent->SetRelativeScale3D(FVector(Diameter, Diameter, 0.08f));
		PoolMeshComponent->SetVisibility(bPoolActive);
		PoolMeshComponent->SetHiddenInGame(!bPoolActive);
	}
	if (PoolLightComponent)
	{
		PoolLightComponent->SetAttenuationRadius(FMath::Max(PoolRadius, 0.5f) * 1.8f);
		PoolLightComponent->SetVisibility(bPoolActive);
		PoolLightComponent->SetHiddenInGame(!bPoolActive);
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
		if (!Status)
		{
			continue;
		}

		const FVector Delta = Candidate->GetActorLocation() - PoolLocation;
		const float HorizDistSq = Delta.X * Delta.X + Delta.Y * Delta.Y;
		const bool bInsidePool = (HorizDistSq <= RadiusSq) && (std::fabs(Delta.Z) <= 2.2f);
		if (bInsidePool)
		{
			Status->ApplyDamageOverTime(SourceId, DamagePerTick, DamageInterval, DamageInterval + 0.15f, ValidInstigator);
		}
		else
		{
			Status->ClearEffectsFrom(SourceId);
		}
	}
}

void AAcidPoolActor::EndPlay()
{
	bPoolActive = false;
	ClearAllPoolEffects();
	Super::EndPlay();
}

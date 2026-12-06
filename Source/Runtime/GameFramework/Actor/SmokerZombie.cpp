#include "EnginePCH.h"
#include "GameFramework/Actor/SmokerZombie.h"
#include "Game/GameTuningLua.h"
#include "Components/ZombieVoiceComponent.h"
#include "Asset/AssetManager.h"
#include "Collision/HitResult.h"
#include "Collision/Ray.h"
#include "Components/CapsuleComponent.h"
#include "Components/CharacterMovementComponent.h"
#include "Components/PathFollowingComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SurvivorStatusComponent.h"
#include "Components/ZombieStatusComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Render/Material.h"
#include "Render/Mesh.h"
#include <cmath>

ASmokerZombie::ASmokerZombie()
{
	SetReplicates(true);
	DisableDefaultCombatTuningScript();
	if (VoiceComponent) VoiceComponent->SetVoiceSet("Smoker");
	// 간보기 AI: 혀가 닿는 거리(최대 18m) 안쪽 먼 곳에서 간을 보다가 시야가 트이면 혀를 쏜다
	bUseStalkAI = true;
	StalkMinRange = 10.0f;
	StalkMaxRange = 15.0f;
	// 혀가 끊기거나 빗나가면 쿨다운 동안 멀리 도망쳐 숨었다가 다시 노린다
	bFleeUntilReady = true;
	RetreatMaxTime = 9.0f;
	bUseBaseRightHandMelee = false;

	if (StatusComponent) StatusComponent->InitializeHealth(12);
	DetectionRadius = 22.0f;
	AttackRadius = 2.0f;
	AttackCooldown = 1.6f;
	GetCharacterMovement()->MaxWalkSpeed = 380.0f;

	ConfigureZombieAssets(
		"FBX/Smoker_All/Smoker_All.fbx.bin",
		"Animations/Smoker.animblueprint",
		FVector(0.01f, 0.01f, 0.01f),
		FVector(0.0f, 0.0f, -1.0f));

	TongueBeamComponent = CreateDefaultSubobject<UStaticMeshComponent>("TongueBeamComponent");
	TongueBeamComponent->SetupAttachment(GetRootComponent());
	TongueBeamComponent->BodyInstance.CollisionEnabled = ECollisionEnabled::NoCollision;
	if (UStaticMesh* TongueMesh = UAssetManager::GetAssetByPath<UStaticMesh>("SmokerTongue"))
	{
		TongueBeamComponent->SetStaticMesh(TongueMesh);
	}
	else if (UStaticMesh* SphereMesh = UAssetManager::GetAssetByPath<UStaticMesh>("Sphere"))
	{
		TongueBeamComponent->SetStaticMesh(SphereMesh);
	}
	if (UMaterial* BaseMat = UAssetManager::GetAssetByPath<UMaterial>("DefaultMaterial"))
	{
		UMaterial* TongueMat = NewObject<UMaterial>();
		if (TongueMat)
		{
			TongueMat->CopySettingsFrom(*BaseMat);
			TongueMat->BaseColor = FVector4(0.75f, 0.22f, 0.28f, 1.0f);
			TongueMat->EmissiveColor = FVector(0.35f, 0.08f, 0.12f);
			TongueMat->EmissiveFactor = 1.2f;
			TongueBeamComponent->SetMaterial(0, TongueMat);
		}
	}
	TongueBeamComponent->SetVisibility(false);
	TongueBeamComponent->SetHiddenInGame(true);
}

void ASmokerZombie::ApplySpecialAbilityTuning()
{
	const auto Value = [](const char* Field, float Default)
	{
		return GameTuningLua::GetSpecialZombieValue("Smoker", Field, Default);
	};
	TongueMinRange = Value("TongueMinRange", TongueMinRange);
	TongueMaxRange = Value("TongueMaxRange", TongueMaxRange);
	TongueBreakDistance = Value("TongueBreakDistance", TongueBreakDistance);
	TongueExtendSpeed = Value("TongueExtendSpeed", TongueExtendSpeed);
	TongueRetractSpeed = Value("TongueRetractSpeed", TongueRetractSpeed);
	TongueHitRadius = Value("TongueHitRadius", TongueHitRadius);
	TonguePullSpeed = Value("TonguePullSpeed", TonguePullSpeed);
	TongueCooldown = Value("TongueCooldown", TongueCooldown);
	TongueMissCooldown = Value("TongueMissCooldown", TongueMissCooldown);
	ChokeStartDistance = Value("ChokeStartDistance", ChokeStartDistance);
	DragDamageInterval = Value("DragDamageInterval", DragDamageInterval);
	ChokeDamageInterval = Value("ChokeDamageInterval", ChokeDamageInterval);
	DragDamage = static_cast<int32>(std::lround(Value("DragDamage", static_cast<float>(DragDamage))));
	MeleeDamage = static_cast<int32>(std::lround(Value("MeleeDamage", static_cast<float>(MeleeDamage))));
	GrabDamage = static_cast<int32>(std::lround(Value("GrabDamage", static_cast<float>(GrabDamage))));
	GrabDamageInterval = Value("GrabDamageInterval", GrabDamageInterval);
}

void ASmokerZombie::InitializeReplicatedPresentation()
{
	Super::InitializeReplicatedPresentation();
	UpdateTongueVisual();
}

void ASmokerZombie::TickReplicatedPresentation(float DeltaTime)
{
	Super::TickReplicatedPresentation(DeltaTime);
	UpdateTongueVisual();
}

bool ASmokerZombie::HasLineOfSightTo(const ACharacter* Candidate) const
{
	UWorld* World = GetWorld();
	if (!World || !Candidate)
	{
		return false;
	}

	const FVector Origin = GetActorLocation() + FVector(0.0f, 0.0f, 0.45f);
	const FVector Goal = Candidate->GetActorLocation() + FVector(0.0f, 0.0f, 0.35f);
	const FVector Delta = Goal - Origin;
	const float Distance = Delta.Size();
	if (Distance <= SMALL_NUMBER)
	{
		return true;
	}

	FHitResult Hit;
	const FCollisionQueryParams Params(const_cast<ASmokerZombie*>(this));
	if (World->RaycastSingle(FRay(Origin, Delta / Distance), Hit, Distance, ECollisionChannel::Visibility, Params))
	{
		AActor* HitOwner = Hit.HitComponent ? Hit.HitComponent->GetOwner() : nullptr;
		if (HitOwner && HitOwner != Candidate && HitOwner != this)
		{
			return false;
		}
	}
	return true;
}

bool ASmokerZombie::CanFireTongue() const
{
	if (!HasServerAuthority() || IsDead() || AbilityPhase != PhaseIdle)
	{
		return false;
	}
	if (StatusComponent && !StatusComponent->CanUseAbility())
	{
		return false;
	}
	if (TongueCooldownTimer > 0.0f || !IsValidTarget(Target) || IsHeldByOtherSpecial(Target))
	{
		return false;
	}

	const float DistSq = (Target->GetActorLocation() - GetActorLocation()).SizeSquared();
	if (DistSq < TongueMinRange * TongueMinRange || DistSq > TongueMaxRange * TongueMaxRange)
	{
		return false;
	}

	return HasLineOfSightTo(Target);
}

FVector ASmokerZombie::GetTongueOrigin() const
{
	FVector Forward = GetActorQuat().GetForwardVector();
	Forward.Z = 0.0f;
	Forward = Forward.GetSafeNormal();
	return GetActorLocation() + Forward * 0.22f + FVector(0.0f, 0.0f, 0.48f);
}

ACharacter* ASmokerZombie::FindCharacterHitByTongue(
	const FVector& Origin,
	const FVector& Direction,
	float Length,
	float& OutHitDistance) const
{
	UWorld* World = GetWorld();
	if (!World || !World->GetPersistentLevel() || Length <= SMALL_NUMBER)
	{
		return nullptr;
	}

	ACharacter* ClosestHit = nullptr;
	float BestAlongDist = Length + 1.0f;

	for (AActor* Actor : World->GetPersistentLevel()->GetActors())
	{
		ACharacter* Candidate = Cast<ACharacter>(Actor);
		if (!IsValidTarget(Candidate))
		{
			continue;
		}

		const FVector CandidatePos = Candidate->GetActorLocation();
		const UCapsuleComponent* Capsule = Candidate->GetCapsuleComponent();
		const float CapRadius = Capsule ? Capsule->CapsuleRadius : 0.38f;
		const float CapHalfHeight = Capsule ? Capsule->CapsuleHalfHeight : 0.90f;
		const float HitThreshold = CapRadius + TongueHitRadius;

		// 혀 선분과 생존자 캡슐 중심축 사이의 최근접 거리를 구한다
		float Along = FMath::Clamp((CandidatePos - Origin).Dot(Direction), 0.0f, Length);
		FVector PointOnTongue = Origin + Direction * Along;
		const float ClampedZ = FMath::Clamp(PointOnTongue.Z, CandidatePos.Z - CapHalfHeight, CandidatePos.Z + CapHalfHeight);
		const FVector RefinedTarget(CandidatePos.X, CandidatePos.Y, ClampedZ);
		Along = FMath::Clamp((RefinedTarget - Origin).Dot(Direction), 0.0f, Length);
		PointOnTongue = Origin + Direction * Along;
		const float RefinedZ = FMath::Clamp(PointOnTongue.Z, CandidatePos.Z - CapHalfHeight, CandidatePos.Z + CapHalfHeight);
		const FVector ClosestOnCapsule(CandidatePos.X, CandidatePos.Y, RefinedZ);

		const float DistSq = (PointOnTongue - ClosestOnCapsule).SizeSquared();
		if (DistSq <= HitThreshold * HitThreshold && Along < BestAlongDist)
		{
			BestAlongDist = Along;
			ClosestHit = Candidate;
		}
	}

	if (ClosestHit)
	{
		OutHitDistance = FMath::Clamp(BestAlongDist, 0.25f, Length);
	}
	return ClosestHit;
}

void ASmokerZombie::FireTongue()
{
	if (!HasServerAuthority() || IsDead())
	{
		return;
	}

	if (!IsValidTarget(Target))
	{
		BreakTongue(false);
		return;
	}

	const FVector Origin = GetTongueOrigin();
	const FVector AimTarget = Target->GetActorLocation() + FVector(0.0f, 0.0f, 0.25f);
	const FVector ToTarget = AimTarget - Origin;
	const float DistSq = ToTarget.SizeSquared();
	if (DistSq <= SMALL_NUMBER || DistSq > TongueMaxRange * TongueMaxRange)
	{
		TongueCooldownTimer = TongueMissCooldown;
		SetAbilityState(PhaseIdle, nullptr);
		return;
	}

	// 발사 순간의 조준 방향을 고정하고 혀 스케일 확장을 시작한다
	TongueLaunchDirection = ToTarget.GetSafeNormal();
	CurrentTongueLength = 0.25f;
	ReplicatedTongueDirection = TongueLaunchDirection;
	ReplicatedTongueLength = CurrentTongueLength;
	AbilityElapsed = 0.0f;
	FaceTargetHorizontal(AimTarget);
	SetAbilityState(PhaseExtending, nullptr);
	UpdateTongueVisual();
}

void ASmokerZombie::UpdateTongueExtension(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || !HasServerAuthority() || AbilityPhase != PhaseExtending)
	{
		return;
	}

	const FVector Origin = GetTongueOrigin();
	const float PrevLength = CurrentTongueLength;
	float NextLength = FMath::Min(TongueMaxRange, PrevLength + TongueExtendSpeed * DeltaTime);
	bool bBlockedByObstacle = false;

	// 늘어난 구간에서 정적 장애물 충돌을 먼저 확인한다
	const float StepDist = NextLength - PrevLength;
	if (StepDist > SMALL_NUMBER)
	{
		FHitResult WallHit;
		const FCollisionQueryParams Params(this);
		const FVector PrevTip = Origin + TongueLaunchDirection * PrevLength;
		if (World->RaycastSingle(FRay(PrevTip, TongueLaunchDirection), WallHit, StepDist, ECollisionChannel::WorldStatic, Params))
		{
			NextLength = PrevLength + FMath::Max(0.0f, WallHit.Distance);
			bBlockedByObstacle = true;
		}
	}

	// 혀 메시가 닿은 생존자가 있으면 즉시 속박하고 끌어당기기 단계로 전환한다
	float HitDistance = NextLength;
	ACharacter* TongueHit = FindCharacterHitByTongue(Origin, TongueLaunchDirection, NextLength, HitDistance);
	// 날아가는 사이 다른 특수 좀비가 먼저 잡았으면 붙잡지 않는다
	if (TongueHit && IsHeldByOtherSpecial(TongueHit)) TongueHit = nullptr;
	if (ACharacter* HitSurvivor = TongueHit)
	{
		CurrentTongueLength = HitDistance;
		ReplicatedTongueLength = CurrentTongueLength;
		GrabbedTarget = HitSurvivor;
		DragDamageTimer = 0.0f;
		if (USurvivorStatusComponent* Status = GrabbedTarget->GetSurvivorStatusComponent())
		{
			Status->ApplyGrabEffect(GetUniqueEffectSourceId(), this);
		}
		AbilityElapsed = 0.0f;
		SetAbilityState(PhaseGrabbing, GrabbedTarget);
		PlayAbilityMontage("Animations/Smoker_TongueGrab.animmontage", 1.2f);
		UpdateTongueVisual();
		return;
	}

	CurrentTongueLength = NextLength;
	ReplicatedTongueLength = CurrentTongueLength;

	if (bBlockedByObstacle || CurrentTongueLength >= TongueMaxRange)
	{
		AbilityElapsed = 0.0f;
		SetAbilityState(PhaseRetracting, nullptr);
	}

	UpdateTongueVisual();
}

void ASmokerZombie::UpdateTongueRetraction(float DeltaTime)
{
	if (!HasServerAuthority() || AbilityPhase != PhaseRetracting)
	{
		return;
	}

	CurrentTongueLength = FMath::Max(0.0f, CurrentTongueLength - TongueRetractSpeed * DeltaTime);
	ReplicatedTongueLength = CurrentTongueLength;

	if (CurrentTongueLength <= 0.05f)
	{
		CurrentTongueLength = 0.0f;
		ReplicatedTongueLength = 0.0f;
		AbilityElapsed = 0.0f;
		TongueCooldownTimer = TongueMissCooldown;
		SetAbilityState(PhaseIdle, nullptr);
		StopAbilityMontage(0.1f);
	}

	UpdateTongueVisual();
}

void ASmokerZombie::UpdateTonguePull(float DeltaTime)
{
	if (!HasServerAuthority() || !IsHoldingTargetPhase())
	{
		return;
	}

	if (!IsActorAliveInWorld(GrabbedTarget) || GrabbedTarget->IsSurvivorDead())
	{
		BreakTongue(true);
		return;
	}

	const FVector SmokerPos = GetActorLocation();
	const FVector VictimPos = GrabbedTarget->GetActorLocation();
	const FVector ToSmoker = SmokerPos - VictimPos;
	const float DistSq = ToSmoker.SizeSquared();
	if (DistSq > TongueBreakDistance * TongueBreakDistance)
	{
		BreakTongue(true);
		return;
	}

	FaceTargetHorizontal(VictimPos);

	// 혀에 감긴 동안 계속 숨이 막힌다. 동료가 스모커를 맞히기 전에는 풀리지 않는다
	DragDamageTimer += DeltaTime;
	if (DragDamageTimer >= (AbilityPhase == PhaseChoking ? ChokeDamageInterval : DragDamageInterval))
	{
		DragDamageTimer = 0.0f;
		GrabbedTarget->TakeZombieDamage(DragDamage, this);
		if (GrabbedTarget->IsSurvivorDead())
		{
			BreakTongue(true);
			return;
		}
	}

	FVector HorizontalPull = ToSmoker;
	HorizontalPull.Z = 0.0f;
	const float HorizontalDist = HorizontalPull.Size();
	if (HorizontalDist > 1.55f && GrabbedTarget->GetRootComponent())
	{
		const FVector Step = (HorizontalPull / HorizontalDist) * FMath::Min(TonguePullSpeed * DeltaTime, HorizontalDist - 1.50f);
		GrabbedTarget->GetRootComponent()->SetWorldLocation(VictimPos + Step, false);
	}

	// 다 끌고 왔으면 조르며 할퀸다. 동료가 생존자를 밀어 다시 멀어지면 다시 끌어당긴다
	if (AbilityPhase == PhaseDragging && HorizontalDist <= ChokeStartDistance)
	{
		SetAbilityState(PhaseChoking, GrabbedTarget);
		PlayAbilityMontage("Animations/Smoker_TongueChoke.animmontage", 1.0f);
	}
	else if (AbilityPhase == PhaseChoking && HorizontalDist > ChokeStartDistance + 1.0f)
	{
		SetAbilityState(PhaseDragging, GrabbedTarget);
		PlayAbilityMontage("Animations/Smoker_TongueDrag.animmontage", 1.0f);
	}

	const FVector Origin = GetTongueOrigin();
	const FVector End = GrabbedTarget->GetActorLocation() + FVector(0.0f, 0.0f, 0.25f);
	const FVector PullVec = End - Origin;
	const float PullLen = PullVec.Size();
	if (PullLen > SMALL_NUMBER)
	{
		TongueLaunchDirection = PullVec / PullLen;
		CurrentTongueLength = PullLen;
		ReplicatedTongueDirection = TongueLaunchDirection;
		ReplicatedTongueLength = CurrentTongueLength;
	}

	UpdateTongueVisual();
}

void ASmokerZombie::BreakTongue(bool bPlayReleaseMontage)
{
	if (IsActorAliveInWorld(GrabbedTarget))
	{
		if (USurvivorStatusComponent* Status = GrabbedTarget->GetSurvivorStatusComponent())
		{
			Status->ClearEffectsFrom(GetUniqueEffectSourceId());
		}
	}

	const bool bWasActive = (AbilityPhase != PhaseIdle);
	GrabbedTarget = nullptr;
	AbilityElapsed = 0.0f;
	CurrentTongueLength = 0.0f;
	ReplicatedTongueLength = 0.0f;
	SetAbilityState(PhaseIdle, nullptr);
	TongueCooldownTimer = TongueCooldown;
	UpdateTongueVisual();

	if (bWasActive)
	{
		if (bPlayReleaseMontage && !IsDead())
		{
			PlayAbilityMontage("Animations/Smoker_TongueRelease.animmontage", 1.0f);
		}
		else
		{
			StopAbilityMontage(0.1f);
		}
	}
}

namespace
{
	// 혀끝을 붙일 생존자 몸 위치. 끌려가는 생존자는 누운 자세라 캡슐 중심(허공)이 아니라 가슴 뼈에 붙인다
	FVector GetTongueAttachPoint(const AActor* Victim)
	{
		if (const ACharacter* Character = Cast<ACharacter>(Victim))
		{
			if (const USkeletalMeshComponent* Mesh = Character->GetSkeletalMeshComponent())
			{
				for (const char* Bone : { "ValveBiped.Bip01_Spine2", "ValveBiped.Bip01_Spine1", "bip_spine_2", "mixamorig:Spine2" })
				{
					const int32 Index = Mesh->FindBoneIndex(Bone);
					if (Index >= 0) return Mesh->GetBoneWorldMatrix(Index).TransformPosition(FVector(0.0f, 0.0f, 0.0f));
				}
			}
		}
		return Victim->GetActorLocation() + FVector(0.0f, 0.0f, 0.25f);
	}
}

bool ASmokerZombie::GetTongueVisualTip(FVector& OutTip) const
{
	if (!TongueBeamComponent || !TongueBeamComponent->IsShown(true)) return false;
	OutTip = TongueBeamComponent->GetWorldMatrix().TransformPosition(FVector(1.0f, 0.0f, 0.0f));
	return true;
}

void ASmokerZombie::UpdateTongueVisual()
{
	if (!TongueBeamComponent)
	{
		return;
	}

	if (IsDead() || !IsPooledActive())
	{
		TongueBeamComponent->SetVisibility(false);
		TongueBeamComponent->SetHiddenInGame(true);
		return;
	}

	// 보이는 혀는 입(혀뿌리 뼈 jiggle_tongue1)에서 시작한다. 끌고 가는 동안 스모커가 웅크려
	// 입이 캡슐 기준 높이(GetTongueOrigin)보다 훨씬 낮아지므로 뼈 위치를 쓴다
	FVector Start = GetTongueOrigin();
	if (const USkeletalMeshComponent* Mesh = GetSkeletalMeshComponent())
	{
		int32 MouthIndex = Mesh->FindBoneIndex("ValveBiped.jiggle_tongue1");
		if (MouthIndex < 0) MouthIndex = Mesh->FindBoneIndex("ValveBiped.Bip01_Head1");
		if (MouthIndex >= 0)
		{
			Start = Mesh->GetBoneWorldMatrix(MouthIndex).TransformPosition(FVector(0.0f, 0.0f, 0.0f));
		}
	}
	FVector Dir = FVector::ZeroVector;
	float Length = 0.0f;

	if (AbilityPhase == PhaseExtending || AbilityPhase == PhaseRetracting)
	{
		Dir = HasServerAuthority() ? TongueLaunchDirection : ReplicatedTongueDirection;
		Length = HasServerAuthority() ? CurrentTongueLength : ReplicatedTongueLength;
	}
	else if (IsHoldingTargetPhase())
	{
		AActor* VisualTarget = IsActorAliveInWorld(GrabbedTarget) ? GrabbedTarget : nullptr;
		if (!VisualTarget && PinnedTargetNetActorId > 0)
		{
			VisualTarget = ResolveReplicatedActorByNetId(PinnedTargetNetActorId);
		}
		if (IsActorAliveInWorld(VisualTarget))
		{
			const FVector End = GetTongueAttachPoint(VisualTarget);
			const FVector Diff = End - Start;
			Length = Diff.Size();
			if (Length > SMALL_NUMBER)
			{
				Dir = Diff / Length;
			}
		}
	}

	const bool bShow = Length > 0.05f && Dir.SizeSquared() > SMALL_NUMBER;
	TongueBeamComponent->SetVisibility(bShow);
	TongueBeamComponent->SetHiddenInGame(!bShow);
	if (!bShow)
	{
		return;
	}

	// 혀 메시의 원점이 입 위치이므로 X 스케일만 길이만큼 늘려 뻗어나가게 표시한다
	FRotator LookRot;
	LookRot.LookDirection(Dir.GetSafeNormal());
	TongueBeamComponent->SetWorldLocationAndRotation(Start, LookRot, false);
	// USceneComponent::SetWorldScale3D는 이 엔진에서 아직 비어 있는 함수라 아무것도 바꾸지 않는다.
	// 그래서 혀가 늘 1m 길이로 남아 생존자에게 닿지 않았다. 부모(캡슐) 월드 스케일로 나눠 상대 스케일로 넣는다
	const USceneComponent* Parent = TongueBeamComponent->GetAttachParent();
	const FVector ParentScale = Parent ? Parent->GetWorldScale3D() : FVector(1.0f, 1.0f, 1.0f);
	const auto SafeDiv = [](float Value, float Divisor) { return std::fabs(Divisor) > SMALL_NUMBER ? Value / Divisor : Value; };
	constexpr float TongueThickness = 0.5f;   // 메시 기본 굵기(폭 0.2m)의 절반. 끌려가는 생존자 시점에서 화면을 덮지 않게 한다
	TongueBeamComponent->SetRelativeScale3D(FVector(SafeDiv(Length, ParentScale.X), SafeDiv(TongueThickness, ParentScale.Y), SafeDiv(TongueThickness, ParentScale.Z)));
}

void ASmokerZombie::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!HasServerAuthority() || IsDead())
	{
		return;
	}

	TongueCooldownTimer = FMath::Max(0.0f, TongueCooldownTimer - DeltaTime);
	if (AbilityPhase != PhaseIdle)
	{
		AbilityElapsed += DeltaTime;
		if (AbilityPhase == PhaseAntic)
		{
			if (IsValidTarget(Target))
			{
				FaceTargetHorizontal(Target->GetActorLocation());
			}
			if (AbilityElapsed > 2.2f)
			{
				SetAbilityState(PhaseIdle, nullptr);
				AbilityElapsed = 0.0f;
			}
		}
		else if (AbilityPhase == PhaseExtending)
		{
			UpdateTongueExtension(DeltaTime);
		}
		else if (AbilityPhase == PhaseRetracting)
		{
			UpdateTongueRetraction(DeltaTime);
		}
		else if (IsHoldingTargetPhase())
		{
			UpdateTonguePull(DeltaTime);
		}
	}
}

const char* ASmokerZombie::GetVictimPoseMontage() const
{
	// 혀에 감기면 바닥에 누운 채 끌려간다 (L4D2 Idle_Tongued_Dragging_Ground)
	// 바로 앞까지 끌려오면 바닥에서 목이 졸린다 (L4D2 Idle_Tongued_choking_ground)
	if (AbilityPhase == PhaseChoking) return "Animations/Survivor/Victim_TongueChoke.animmontage";
	return IsHoldingTargetPhase() ? "Animations/Survivor/Victim_TongueDrag.animmontage" : nullptr;
}

void ASmokerZombie::UpdateMovement(float DeltaTime)
{
	if (AbilityPhase != PhaseIdle)
	{
		if (PathFollowingComponent) PathFollowingComponent->CancelMove();
		if (GetCharacterMovement()) GetCharacterMovement()->StopMovementImmediately();
		return;
	}
	AZombieActor::UpdateMovement(DeltaTime);
}

void ASmokerZombie::TryPrimaryAttack(float DeltaTime)
{
	(void)DeltaTime;
	if (AbilityPhase != PhaseIdle)
	{
		return;
	}

	if (CanCommitSpecialAbility() && CanFireTongue())
	{
		if (PathFollowingComponent) PathFollowingComponent->CancelMove();
		if (GetCharacterMovement()) GetCharacterMovement()->StopMovementImmediately();
		FaceTargetHorizontal(Target->GetActorLocation());
		AbilityElapsed = 0.0f;
		SetAbilityState(PhaseAntic, nullptr);
		PlayAbilityMontage("Animations/Smoker_TongueAntic.animmontage", 1.35f);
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

void ASmokerZombie::OnAbilityNotify(const FString& NotifyName)
{
	if (!HasServerAuthority() || IsDead())
	{
		return;
	}

	if (NotifyName == "TongueFire" && AbilityPhase == PhaseAntic)
	{
		FireTongue();
	}
	else if (NotifyName == "Grab" && AbilityPhase == PhaseGrabbing)
	{
		if (!IsActorAliveInWorld(GrabbedTarget) || GrabbedTarget->IsSurvivorDead())
		{
			BreakTongue(true);
			return;
		}
		if (USurvivorStatusComponent* Status = GrabbedTarget->GetSurvivorStatusComponent())
		{
			Status->ApplyDamageOverTime(GetUniqueEffectSourceId(), GrabDamage, GrabDamageInterval, 0.0f, this);
		}
		SetAbilityState(PhaseDragging, GrabbedTarget);
		PlayAbilityMontage("Animations/Smoker_TongueDrag.animmontage", 1.0f);
	}
	else if (NotifyName == "Release")
	{
		BreakTongue(false);
	}
}

void ASmokerZombie::ApplyDamage(int32 DamageAmount, AActor* DamageInstigator)
{
	if (HasServerAuthority() && DamageAmount > 0 && AbilityPhase != PhaseIdle)
	{
		BreakTongue(true);
	}
	AZombieActor::ApplyDamage(DamageAmount, DamageInstigator);
}

void ASmokerZombie::OnAbilityStateReplicated()
{
	UpdateTongueVisual();
}

void ASmokerZombie::ReleaseActiveAbilityEffects()
{
	BreakTongue(false);
}

void ASmokerZombie::ResetPooledAbilityState()
{
	GrabbedTarget = nullptr;
	TongueCooldownTimer = 0.0f;
	AbilityElapsed = 0.0f;
	CurrentTongueLength = 0.0f;
	ReplicatedTongueLength = 0.0f;
	UpdateTongueVisual();
}

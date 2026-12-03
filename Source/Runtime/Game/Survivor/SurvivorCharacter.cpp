#include "EnginePCH.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/Survivor/SurvivorHealthComponent.h"
#include "Game/Survivor/StatComponent.h"
#include "Game/Survivor/InventoryComponent.h"
#include "Game/Survivor/WeaponComponent.h"
#include "Game/Survivor/InteractionComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"

ASurvivorCharacter::ASurvivorCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	Camera = CreateDefaultSubobject<UCameraComponent>("Camera");
	Camera->SetupAttachment(GetCapsuleComponent());
	// TODO 눈 높이, bUsePawnControlRotation 같은 1인칭 설정

	WeaponMesh = CreateDefaultSubobject<UStaticMeshComponent>("WeaponMesh");
	// TODO 손 소켓에 붙이기 (SetupAttachmentToSocket)

	Health = CreateDefaultSubobject<USurvivorHealthComponent>("Health");
	Stats = CreateDefaultSubobject<UStatComponent>("Stats");
	Inventory = CreateDefaultSubobject<UInventoryComponent>("Inventory");
	Weapon = CreateDefaultSubobject<UWeaponComponent>("Weapon");
	Interaction = CreateDefaultSubobject<UInteractionComponent>("Interaction");
}

void ASurvivorCharacter::BeginPlay()
{
	Super::BeginPlay();
	// TODO 컴포넌트 콜백 연결 (OnDowned, OnRevived, OnDied, OnDamaged, OnCurrentChanged)
	//      JumpZVelocity = sqrt(2 * 9.81 * JumpHeight), 기본 장비(권총) 지급, 애니 그래프 설정
}

void ASurvivorCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UpdateMovementSpeed();
	UpdateAnimationVariables(DeltaTime);
	// TODO 공중이면 LastFallSpeed 기록
}

void ASurvivorCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	// TODO LastFallSpeed >= FallDamageMinSpeed면 낙하 피해 (Source = Fall)
}

void ASurvivorCharacter::OnPrimary(bool bDown) { /* TODO */ }
void ASurvivorCharacter::OnSecondary(bool bDown) { /* TODO */ }
void ASurvivorCharacter::OnInteract(bool bDown) { /* TODO */ }
void ASurvivorCharacter::OnReload() { /* TODO */ }
void ASurvivorCharacter::OnCrouch(bool bDown) { /* TODO */ }
void ASurvivorCharacter::OnAim(bool bDown) { /* TODO */ }
void ASurvivorCharacter::OnSelectSlot(int32 Index) { /* TODO */ }
void ASurvivorCharacter::OnWheel(int32 Direction) { /* TODO */ }
void ASurvivorCharacter::OnLastSlot() { /* TODO */ }

FVector ASurvivorCharacter::GetAimOrigin() const
{
	// TODO 카메라 위치
	return GetActorLocation();
}

FVector ASurvivorCharacter::GetAimDirection() const
{
	// TODO 카메라 정면
	return FVector(1.0f, 0.0f, 0.0f);
}

ASurvivorCharacter* ASurvivorCharacter::TraceSurvivor(float MaxDistance) const
{
	// TODO
	return nullptr;
}

AActor* ASurvivorCharacter::TraceInteractTarget(float MaxDistance) const
{
	// TODO
	return nullptr;
}

bool ASurvivorCharacter::CanAct() const
{
	// TODO
	return true;
}

ELifeState ASurvivorCharacter::GetLifeState() const
{
	return Health ? Health->GetState() : ELifeState::Alive;
}

bool ASurvivorCharacter::MakeReviveInteraction(ASurvivorCharacter* Reviver, FInteraction& OutInteraction)
{
	// TODO Duration = ReviveTime, bCancelOnZombieHit = false, OnComplete = Revive
	return false;
}

void ASurvivorCharacter::Respawn(const FVector& Location, const FRotator& Rotation)
{
	// TODO
}

void ASurvivorCharacter::HandleDowned() { /* TODO */ }
void ASurvivorCharacter::HandleRevived() { /* TODO */ }
void ASurvivorCharacter::HandleDied() { /* TODO */ }
void ASurvivorCharacter::HandleDamaged(const FDamageInfo& Info) { /* TODO Interaction->NotifyDamaged */ }
void ASurvivorCharacter::HandleCurrentSlotChanged(ESlot Slot) { /* TODO */ }
void ASurvivorCharacter::UseHealItemOnSelf() { /* TODO */ }

bool ASurvivorCharacter::UseHealItemOnTarget(ASurvivorCharacter* Target)
{
	// TODO
	return false;
}

void ASurvivorCharacter::UpdateMovementSpeed()
{
	// TODO 헤더 주석의 공식
}

void ASurvivorCharacter::UpdateAnimationVariables(float DeltaTime)
{
	// TODO 헤더 주석의 변수 목록
}

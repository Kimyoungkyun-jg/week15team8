#include "EnginePCH.h"
#include "Game/World/SaferoomDoorActor.h"
#include "Game/Survivor/InteractionComponent.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include <cmath>
#include <cstdio>

ASaferoomDoorActor::ASaferoomDoorActor()
{
	// 서버 권한: 문 상태·회전은 서버만 바꾸고, 회전은 액터 Transform 복제로 클라이언트에 간다
	SetReplicates(true);
	PrimaryActorTick.bCanEverTick = true;

	DoorMesh = CreateDefaultSubobject<UStaticMeshComponent>("UStaticMeshComponent");
	DoorMesh->SetCollisionProfile(ECollisionProfile::BlockAll);
	DoorMesh->SetupAttachment(GetRootComponent());
}

bool ASaferoomDoorActor::ParseLegacyName()
{
	// SafeDoor0_c-90.0_o0.0_s0
	const FString& Name = GetName();
	const size_t Pos = Name.find("_c");
	if (Pos == FString::npos) return false;

	float C = 0.0f, O = 0.0f;
	int S = 0;
	if (std::sscanf(Name.c_str() + Pos, "_c%f_o%f_s%d", &C, &O, &S) != 3) return false;

	ClosedYaw = C;
	OpenYaw = O;
	bStartOpen = (S != 0);
	return true;
}

void ASaferoomDoorActor::BeginPlay()
{
	Super::BeginPlay();

	UWorld* World = GetWorld();
	// 클라이언트는 서버가 보내는 Transform을 그대로 그린다
	if (World && World->IsNetClient()) return;

	// 씬에 값이 기본값 그대로면 맵 생성기가 만든 이름 규칙에서 읽는다
	if (ClosedYaw == 0.0f && OpenYaw == 90.0f && !bStartOpen)
	{
		ParseLegacyName();
	}

	bOpen = bStartOpen;
	CurrentYaw = bOpen ? OpenYaw : ClosedYaw;
	ApplyYaw(CurrentYaw);
	UpdatePawnBlocking();
}

void ASaferoomDoorActor::UpdatePawnBlocking()
{
	const bool bShouldBlock = !bOpen && CurrentYaw == ClosedYaw;
	if (!DoorMesh || bShouldBlock == bBlockingPawns) return;
	bBlockingPawns = bShouldBlock;
	DoorMesh->SetCollisionResponseToChannel(ECollisionChannel::Pawn,
		bShouldBlock ? ECollisionResponse::Block : ECollisionResponse::Ignore);
}

void ASaferoomDoorActor::ApplyYaw(float Yaw)
{
	FRotator Rot = GetActorRotation();
	Rot.Yaw = Yaw;
	if (USceneComponent* Root = GetRootComponent())
	{
		Root->SetWorldRotation(Rot, false, ETeleportType::TeleportPhysics);
	}
}

void ASaferoomDoorActor::SetOpen(bool bInOpen)
{
	UWorld* World = GetWorld();
	if (!World || !World->HasAuthority()) return;
	bOpen = bInOpen;
	UpdatePawnBlocking();   // 열기 시작하는 순간 바로 통과시킨다
}

void ASaferoomDoorActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || !World->HasAuthority()) return;

	const float TargetYaw = bOpen ? OpenYaw : ClosedYaw;
	if (CurrentYaw == TargetYaw) return;

	const float Step = SwingSpeed * DeltaTime;
	const float Diff = TargetYaw - CurrentYaw;
	if (std::fabs(Diff) <= Step) CurrentYaw = TargetYaw;
	else CurrentYaw += (Diff > 0.0f ? Step : -Step);
	ApplyYaw(CurrentYaw);
	UpdatePawnBlocking();   // 다 닫힌 순간 다시 막는다
}

bool ASaferoomDoorActor::CanInteract(const ASurvivorCharacter& User) const
{
	// 문 가운데(경첩에서 0.7m)에서 2.2m 안에 있어야 쓸 수 있다
	const float Radians = FMath::DegreesToRadians(ClosedYaw);
	const FVector Center = GetActorLocation() + FVector(std::cos(Radians) * 0.7f, std::sin(Radians) * 0.7f, 0.0f);
	const FVector Offset = User.GetActorLocation() - Center;
	return !IsInUse() && Offset.SizeSquared() <= 2.2f * 2.2f && std::fabs(Offset.Z) <= 2.5f;
}

bool ASaferoomDoorActor::GetInteraction(ASurvivorCharacter* User, FInteraction& OutInteraction)
{
	if (!User || !CanInteract(*User)) return false;

	OutInteraction.Text = bOpen ? "문 닫기" : "문 열기";
	OutInteraction.Duration = 0.0f;
	OutInteraction.OnComplete = [this]() { SetOpen(!bOpen); };
	return true;
}

#include "EnginePCH.h"
#include "Game/World/SaferoomDoorActor.h"
#include "Game/Survivor/InteractionComponent.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

ASaferoomDoorActor::ASaferoomDoorActor()
{
	UStaticMeshComponent* DoorMesh = CreateDefaultSubobject<UStaticMeshComponent>("UStaticMeshComponent");
	DoorMesh->SetCollisionProfile(ECollisionProfile::BlockAll);
	DoorMesh->SetupAttachment(GetRootComponent());
	SetReplicates(true);
	PrimaryActorTick.bCanEverTick = true;
}

void ASaferoomDoorActor::BeginPlay()
{
	Super::BeginPlay();
	int32 InitiallyOpen = 0;
	if (std::sscanf(GetName().c_str(), "SafeDoor%*d_c%f_o%f_s%d", &ClosedYaw, &OpenYaw, &InitiallyOpen) != 3)
	{
		KRS_LOG(Warning, "[SaferoomDoor] Invalid door name {}", GetName());
		return;
	}
	bOpen = InitiallyOpen != 0;
	CurrentYaw = TargetYaw = bOpen ? OpenYaw : ClosedYaw;
	if (USceneComponent* Root = GetRootComponent())
		Root->SetWorldRotation(FRotator(0.0f, CurrentYaw, 0.0f), false);
}

bool ASaferoomDoorActor::GetInteraction(ASurvivorCharacter* User, FInteraction& OutInteraction)
{
	if (!User || !GetWorld() || !GetWorld()->HasAuthority()) return false;
	const float Radians = FMath::DegreesToRadians(ClosedYaw);
	const FVector Center = GetActorLocation() + FVector(std::cos(Radians) * 0.7f, std::sin(Radians) * 0.7f, 0.0f);
	const FVector Offset = User->GetActorLocation() - Center;
	if (Offset.SizeSquared() > 2.2f * 2.2f || std::abs(Offset.Z) > 2.5f) return false;
	OutInteraction.Text = bOpen ? "문 닫기" : "문 열기";
	OutInteraction.Duration = 0.0f;
	OutInteraction.OnComplete = [this] { ToggleDoor(); };
	return true;
}

void ASaferoomDoorActor::ToggleDoor()
{
	if (!GetWorld() || !GetWorld()->HasAuthority()) return;
	bOpen = !bOpen;
	TargetYaw = bOpen ? OpenYaw : ClosedYaw;
}

void ASaferoomDoorActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!GetWorld() || !GetWorld()->HasAuthority() || CurrentYaw == TargetYaw) return;
	const float Step = 220.0f * DeltaTime;
	CurrentYaw += std::clamp(TargetYaw - CurrentYaw, -Step, Step);
	if (USceneComponent* Root = GetRootComponent())
		Root->SetWorldRotation(FRotator(0.0f, CurrentYaw, 0.0f), false);
}

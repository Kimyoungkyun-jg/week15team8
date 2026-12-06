#include "EnginePCH.h"
#include "Game/World/SaferoomVolume.h"
#include "Collision/CollisionQueryParams.h"
#include "Collision/HitResult.h"
#include "Collision/Ray.h"
#include "Engine/GameplayStatics.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include <algorithm>
#include <cmath>

ASaferoomVolume::ASaferoomVolume()
{
	// 클라이언트 HUD가 bRoundEnded를 읽고, 이동 RPC를 받아야 하므로 복제한다
	SetReplicates(true);
}

bool ASaferoomVolume::IsInside(const FVector& Location) const
{
	return IsNear(Location, 0.0f);
}

bool ASaferoomVolume::IsNear(const FVector& Location, float Margin) const
{
	const FVector Center = GetActorLocation();
	return std::fabs(Location.X - Center.X) <= BoxExtent.X + Margin &&
		std::fabs(Location.Y - Center.Y) <= BoxExtent.Y + Margin &&
		std::fabs(Location.Z - Center.Z) <= BoxExtent.Z + Margin;
}

void ASaferoomVolume::MulticastTravel_Implementation(FString MapPath)
{
	if (GetWorld() && !MapPath.empty()) UGameplayStatics::OpenLevel(GetWorld(), MapPath);
}

FVector ASaferoomVolume::GetCheckpointRespawnLocation(int32 SlotIndex, float CapsuleHalfHeight) const
{
	const FVector Center = GetActorLocation();
	const int32 NormalizedSlot = SlotIndex >= 0 ? SlotIndex % 4 : 0;
	const float SignX = (NormalizedSlot & 1) ? 1.0f : -1.0f;
	const float SignY = (NormalizedSlot & 2) ? 1.0f : -1.0f;
	const float OffsetX = std::min(0.8f, std::max(0.0f, BoxExtent.X - 0.8f)) * SignX;
	const float OffsetY = std::min(0.8f, std::max(0.0f, BoxExtent.Y - 0.8f)) * SignY;
	FVector Location(Center.X + OffsetX, Center.Y + OffsetY, Center.Z);

	// 천장 아래에서 바닥을 찾아 캡슐 반높이만큼 올려 배치
	UWorld* World = GetWorld();
	if (World)
	{
		FCollisionQueryParams Params(this);
		Params.IgnoredActorClass = ACharacter::StaticClass();
		FHitResult Hit;
		const FVector TraceStart(Location.X, Location.Y, Center.Z + BoxExtent.Z);
		const float TraceLength = std::max(1.0f, BoxExtent.Z * 2.0f + 1.0f);
		if (World->RaycastSingle(FRay(TraceStart, FVector(0.0f, 0.0f, -1.0f)), Hit, TraceLength, ECollisionChannel::WorldStatic, Params))
		{
			const float SafeHalfHeight = CapsuleHalfHeight > 0.0f ? CapsuleHalfHeight : 0.88f;
			Location.Z = Hit.ImpactPoint.Z + SafeHalfHeight + 0.05f;
		}
	}
	return Location;
}

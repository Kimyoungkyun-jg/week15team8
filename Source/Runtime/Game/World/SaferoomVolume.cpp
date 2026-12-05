#include "EnginePCH.h"
#include "Game/World/SaferoomVolume.h"
#include "Engine/GameplayStatics.h"
#include "Engine/World.h"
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

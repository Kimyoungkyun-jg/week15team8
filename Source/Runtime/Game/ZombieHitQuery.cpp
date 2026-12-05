#include "EnginePCH.h"
#include "Game/ZombieHitQuery.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>

namespace
{
	constexpr float ZombieRadius = 0.35f;
	constexpr float ZombieHalfCylinder = 0.55f;

	float IntersectSphere(const FVector& Origin, const FVector& Direction,
		const FVector& Center, float Radius)
	{
		const FVector Offset = Origin - Center;
		const float B = Offset.Dot(Direction);
		const float C = Offset.SizeSquared() - Radius * Radius;
		const float Discriminant = B * B - C;
		if (Discriminant < 0.0f) return std::numeric_limits<float>::infinity();
		return C <= 0.0f ? 0.0f : -B - std::sqrt(Discriminant);
	}

	float IntersectCapsule(const FVector& Origin, const FVector& Direction, const FVector& Center)
	{
		float Nearest = std::numeric_limits<float>::infinity();
		const FVector Offset = Origin - Center;
		const float A = Direction.X * Direction.X + Direction.Y * Direction.Y;
		if (A > 1e-6f)
		{
			const float B = Offset.X * Direction.X + Offset.Y * Direction.Y;
			const float C = Offset.X * Offset.X + Offset.Y * Offset.Y - ZombieRadius * ZombieRadius;
			if (C <= 0.0f && std::abs(Offset.Z) <= ZombieHalfCylinder) return 0.0f;
			const float Discriminant = B * B - A * C;
			if (Discriminant >= 0.0f)
			{
				const float T = (-B - std::sqrt(Discriminant)) / A;
				const float Z = Offset.Z + T * Direction.Z;
				if (T >= 0.0f && std::abs(Z) <= ZombieHalfCylinder) Nearest = T;
			}
		}
		const FVector Top = Center + FVector(0.0f, 0.0f, ZombieHalfCylinder);
		const FVector Bottom = Center - FVector(0.0f, 0.0f, ZombieHalfCylinder);
		const float TopHit = IntersectSphere(Origin, Direction, Top, ZombieRadius);
		const float BottomHit = IntersectSphere(Origin, Direction, Bottom, ZombieRadius);
		if (TopHit >= 0.0f) Nearest = std::min(Nearest, TopHit);
		if (BottomHit >= 0.0f) Nearest = std::min(Nearest, BottomHit);
		return Nearest;
	}
}

uint64 FZombieHitQuery::CellKey(int32 X, int32 Y)
{
	return (static_cast<uint64>(static_cast<uint32>(X)) << 32) | static_cast<uint32>(Y);
}

void FZombieHitQuery::Rebuild(const FZombieDataStore& Zombies)
{
	Cells.Reset();
	for (const FZombieData& Zombie : Zombies.GetAll())
	{
		if (!Zombie.bAlive || Zombie.LOD == EZombieLOD::Combat) continue;
		const int32 X = static_cast<int32>(std::floor(Zombie.Position.X / CellSize));
		const int32 Y = static_cast<int32>(std::floor(Zombie.Position.Y / CellSize));
		Cells.FindOrAdd(CellKey(X, Y)).Add(Zombie.Handle.Index);
	}
}

bool FZombieHitQuery::Trace(const FZombieDataStore& Zombies, const FRay& Ray,
	float MaxDistance, FZombieTraceHit& OutHit) const
{
	if (!std::isfinite(MaxDistance) || MaxDistance <= 0.0f) return false;
	const FVector Direction = Ray.Direction.GetSafeNormal();
	if (Direction.SizeSquared() <= 0.0f) return false;
	float Nearest = MaxDistance;
	bool bFound = false;
	std::unordered_set<uint32> Seen;
	for (float Travel = 0.0f; Travel <= MaxDistance + CellSize; Travel += CellSize * 0.5f)
	{
		if (Travel > Nearest + CellSize) break;
		const FVector Sample = Ray.Origin + Direction * std::min(Travel, MaxDistance);
		const int32 CellX = static_cast<int32>(std::floor(Sample.X / CellSize));
		const int32 CellY = static_cast<int32>(std::floor(Sample.Y / CellSize));
		for (int32 Y = CellY - 1; Y <= CellY + 1; ++Y)
			for (int32 X = CellX - 1; X <= CellX + 1; ++X)
			{
				const TArray<uint32>* Candidates = Cells.Find(CellKey(X, Y));
				if (!Candidates) continue;
				for (uint32 Index : *Candidates)
				{
					if (!Seen.insert(Index).second) continue;
					const TArray<FZombieData>& All = Zombies.GetAll();
					if (Index >= static_cast<uint32>(All.Num())) continue;
					const FZombieData* Zombie = Zombies.Find(All[Index].Handle);
					if (!Zombie || Zombie->LOD == EZombieLOD::Combat) continue;
					const float HitDistance = IntersectCapsule(Ray.Origin, Direction, Zombie->Position);
					if (HitDistance < 0.0f || HitDistance > Nearest) continue;
					Nearest = HitDistance;
					OutHit = { Zombie->Handle, Ray.Origin + Direction * Nearest, Nearest };
					bFound = true;
				}
			}
	}
	return bFound;
}

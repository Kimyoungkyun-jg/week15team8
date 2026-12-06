#pragma once

#include "Containers/Array.h"
#include "Core/Types.h"
#include "Math/Vector.h"
#include <limits>

class AZombieActor;

struct FZombieHandle
{
	uint32 Index = std::numeric_limits<uint32>::max();
	uint32 Generation = 0;
	bool IsValid() const { return Generation != 0 && Index != std::numeric_limits<uint32>::max(); }
};

enum class EZombieLOD : uint8
{
	Combat,
	Crowd,
	Spline,
};

// 모든 LOD에서 유지되는 서버 기준 상태. Actor는 Combat LOD에서만 연결한다.
struct FZombieData
{
	FZombieHandle Handle;
	FVector Position = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	FVector FacingDirection = FVector::ForwardVector;
	int32 Health = 0;
	float MoveSpeed = 0.0f;
	uint32 TargetPlayerId = 0;
	uint32 WaveId = 0;
	uint32 PathId = 0;
	float DistanceAlongPath = 0.0f;
	float LaneOffset = 0.0f;
	float AnimationPhase = 0.0f;
	float StunRemaining = 0.0f;
	FVector DropStart = FVector::ZeroVector;
	FVector DropLanding = FVector::ZeroVector;
	float DropElapsed = 0.0f;
	float DropDuration = 0.0f;
	bool bDropping = false;
	EZombieLOD LOD = EZombieLOD::Spline;
	AZombieActor* CombatActor = nullptr;
	bool bAlive = false;
};

class FZombieDataStore
{
public:
	static constexpr int32 MaxAliveZombies = 5000;
	FZombieDataStore() { Zombies.Reserve(MaxAliveZombies); FreeIndices.Reserve(MaxAliveZombies); }
	FZombieHandle Create(const FVector& Position, int32 Health, float MoveSpeed);
	FZombieData* Find(FZombieHandle Handle);
	const FZombieData* Find(FZombieHandle Handle) const;
	bool Remove(FZombieHandle Handle);
	int32 GetAliveCount() const { return AliveCount; }
	const TArray<FZombieData>& GetAll() const { return Zombies; }

private:
	TArray<FZombieData> Zombies;
	TArray<uint32> FreeIndices;
	int32 AliveCount = 0;
};

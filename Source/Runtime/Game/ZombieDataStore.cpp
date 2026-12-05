#include "EnginePCH.h"
#include "Game/ZombieDataStore.h"
#include <cmath>

FZombieHandle FZombieDataStore::Create(const FVector& Position, int32 Health, float MoveSpeed)
{
	if (AliveCount >= MaxAliveZombies || Health <= 0 || !std::isfinite(MoveSpeed) || MoveSpeed <= 0.0f ||
		!std::isfinite(Position.X) || !std::isfinite(Position.Y) || !std::isfinite(Position.Z))
		return {};
	uint32 Index = 0;
	uint32 Generation = 1;
	if (FreeIndices.IsEmpty())
	{
		Index = static_cast<uint32>(Zombies.Num());
		Zombies.Add(FZombieData{});
	}
	else
	{
		Index = FreeIndices.Last();
		FreeIndices.Pop();
		Generation = Zombies[Index].Handle.Generation + 1;
		if (Generation == 0) Generation = 1;
	}
	FZombieData& Zombie = Zombies[Index];
	Zombie = {};
	Zombie.Handle = { Index, Generation };
	Zombie.Position = Position;
	Zombie.Health = Health;
	Zombie.MoveSpeed = MoveSpeed;
	Zombie.bAlive = true;
	++AliveCount;
	return Zombie.Handle;
}

FZombieData* FZombieDataStore::Find(FZombieHandle Handle)
{
	if (!Handle.IsValid() || Handle.Index >= static_cast<uint32>(Zombies.Num())) return nullptr;
	FZombieData& Zombie = Zombies[Handle.Index];
	return Zombie.bAlive && Zombie.Handle.Generation == Handle.Generation ? &Zombie : nullptr;
}

const FZombieData* FZombieDataStore::Find(FZombieHandle Handle) const
{
	return const_cast<FZombieDataStore*>(this)->Find(Handle);
}

bool FZombieDataStore::Remove(FZombieHandle Handle)
{
	FZombieData* Zombie = Find(Handle);
	if (!Zombie) return false;
	Zombie->bAlive = false;
	Zombie->Health = 0;
	FreeIndices.Add(Handle.Index);
	--AliveCount;
	return true;
}

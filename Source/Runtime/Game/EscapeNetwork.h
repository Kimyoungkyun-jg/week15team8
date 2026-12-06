#pragma once

#include "Core/EngineString.h"
#include "Game/GameTypes.h"
#include "Game/MeleeCombo.h"
#include "Math/Vector.h"

class UWorld;
class FLanNetDriver;
class FLanPacketReader;
class ASurvivorCharacter;
enum class ELanMessageType : uint8;

struct FEscapeSurvivorState
{
	enum : uint8
	{
		Crouching = 1 << 0,
		Aiming = 1 << 1,
		Switching = 1 << 2,
		ZombieFrozen = 1 << 3,
		Ragdoll = 1 << 4,
		Falling = 1 << 5,
		BeingRevived = 1 << 6,
		FlashlightOn = 1 << 7,
	};

	FInventorySlot Slots[static_cast<int32>(ESlot::Count)];
	ESlot CurrentSlot = ESlot::None;
	FInventorySlot DownedPistol;
	ELifeState Life = ELifeState::Alive;
	float Health = 0.0f;
	float MaxHealth = 0.0f;
	float TempHealth = 0.0f;
	float DownedHealth = 0.0f;
	float RespawnTime = 0.0f;
	float ReloadProgress = -1.0f;
	float ReloadDuration = 0.0f;
	uint16 ReloadSequence = 0;
	float InteractionProgress = -1.0f;
	float Spread = -1.0f;
	float HitAge = 1000.0f;
	float MoveSpeed = 0.0f;
	float AimPitch = 0.0f;
	FString HitText;
	FString InteractionText;
	uint32 AimInteractableId = 0;
	uint8 Flags = 0;
	uint8 ShotgunReloadShellCount = 0;
	uint8 InteractionIcon = 0;   // EInteractionIcon
};

enum class EEscapeEffect : uint8
{
	Gunshot, Impact, FleshImpact, Melee, Shove, UseItem, ZombieHit, MeleeHit, DryFire, ShoveHit, MeleeComboMove, Pickup,
	ZombieMeleeHit, Count
};

namespace EscapeNetwork
{
	void SendState(FLanNetDriver& Driver);
	void Receive(UWorld& World, ELanMessageType Type, FLanPacketReader& Reader);
	void EmitEffect(const ASurvivorCharacter& Survivor, EEscapeEffect Effect, EItemId Item = EItemId::None,
		const FVector& Location = FVector::ZeroVector);
	void EmitMeleeComboMove(const ASurvivorCharacter& Survivor, EItemId Item, EMeleeMove Move, float Duration);
	void TickPresentation(UWorld& World, float DeltaTime);
}

#include "EnginePCH.h"
#include "Game/EscapeNetwork.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Game/ItemTable.h"
#include "Game/EscapeGameMode.h"
#include "Game/ZombieCrowdPresenter.h"
#include "Game/ZombieCrowdComponent.h"
#include "Game/CommonZombieAppearance.h"
#include "Game/Survivor/InteractionComponent.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/Survivor/WeaponFeelComponent.h"
#include "Game/World/PickupActor.h"
#include "GameFramework/Actor/ZombieActor.h"
#include "Network/ReplicationManager.h"
#include "Network/LanNetDriver.h"
#include <cmath>
#include <algorithm>

namespace
{
	enum class EEscapeStateKind : uint8 { Survivor, Pickup, Crowd };
	constexpr uint8 BonesPerPacket = 28;  // ENet 데이터그램 안에 포즈를 여러 조각으로 나눠 전송
	constexpr uint16 CrowdSlotsPerPacket = 75;
	constexpr uint16 CrowdSlotsPerTick = 300;
	UWorld* CrowdClientWorld = nullptr;
	AZombieCrowdPresenter* CrowdClientPresenter = nullptr;
	TArray<FZombieCrowdInstance> CrowdClientSlots;
	TArray<FVector> CrowdClientVelocities;
	TArray<uint32> CrowdClientSequences;
	TArray<uint8> CrowdClientVisible;
	void Send(FLanNetDriver& Driver, ELanMessageType Type, const FLanPacketWriter& Payload, bool bReliable);

	void SendCrowd(FLanNetDriver& Driver, const FZombieDataStore& Store)
	{
		static UWorld* LastWorld = nullptr;
		static uint16 Cursor = 0;
		static uint32 Sequence = 0;
		static TArray<uint64> SentStates;
		if (LastWorld != Driver.GetWorld())
		{
			LastWorld = Driver.GetWorld(); Cursor = 0; Sequence = 0;
			SentStates.SetNum(FZombieDataStore::MaxAliveZombies);
			for (uint64& State : SentStates) State = 0;
		}
		const TArray<FZombieData>& All = Store.GetAll();
		if (All.IsEmpty()) return;
		const auto SendRange = [&](uint16 Start, uint16 Count)
		{
			FLanPacketWriter Payload;
			Payload.WriteUInt32(LanInvalidActorId);
			Payload.WriteUInt8(static_cast<uint8>(EEscapeStateKind::Crowd));
			Payload.WriteUInt32(++Sequence);
			Payload.WriteUInt16(Start);
			Payload.WriteUInt16(Count);
			for (uint16 Index = Start; Index < Start + Count; ++Index)
			{
				const FZombieData& Zombie = All[Index];
				const bool bVisible = Zombie.bAlive && Zombie.LOD != EZombieLOD::Combat;
				SentStates[Index] = (static_cast<uint64>(Zombie.Handle.Generation) << 1) | (bVisible ? 1u : 0u);
				Payload.WriteUInt32(Zombie.Handle.Generation);
				Payload.WriteUInt8(bVisible ? 1 : 0);
				if (bVisible)
				{
					Payload.WriteVector(Zombie.Position);
					Payload.WriteVector(Zombie.Velocity);
					const FVector LookDir = Zombie.FacingDirection.SizeSquared() > 0.001f
						? Zombie.FacingDirection : Zombie.Velocity;
					const float Yaw = LookDir.SizeSquared() > 0.001f
						? std::atan2(LookDir.Y, LookDir.X) : 0.0f;
					Payload.WriteUInt16(static_cast<uint16>(std::lround((Yaw + PI) * (65535.0f / (2.0f * PI)))));
					Payload.WriteUInt8(static_cast<uint8>(std::clamp(Zombie.AnimationPhase, 0.0f, 1.0f) * 255.0f));
				}
			}
			Send(Driver, ELanMessageType::EscapeState, Payload, false);
		};
		int32 DirtySent = 0;
		for (uint16 Index = 0; Index < All.Num() && DirtySent < 16; ++Index)
		{
			const FZombieData& Zombie = All[Index];
			const uint64 State = (static_cast<uint64>(Zombie.Handle.Generation) << 1) |
				(Zombie.bAlive && Zombie.LOD != EZombieLOD::Combat ? 1u : 0u);
			if (State == SentStates[Index]) continue;
			SendRange(Index, 1);
			++DirtySent;
		}
		const uint16 End = static_cast<uint16>(std::min<int32>(All.Num(), Cursor + CrowdSlotsPerTick));
		while (Cursor < End)
		{
			const uint16 Count = std::min<uint16>(CrowdSlotsPerPacket, End - Cursor);
			SendRange(Cursor, Count);
			Cursor += Count;
		}
		if (Cursor >= All.Num()) Cursor = 0;
	}

	void ApplyCrowd(UWorld& World, FLanPacketReader& Reader)
	{
		uint32 Sequence = 0;
		uint16 Start = 0, Count = 0;
		if (!Reader.ReadUInt32(Sequence) || !Reader.ReadUInt16(Start) || !Reader.ReadUInt16(Count) ||
			Count == 0 || Count > CrowdSlotsPerPacket || Start + Count > FZombieDataStore::MaxAliveZombies) return;
		if (CrowdClientWorld != &World)
		{
			CrowdClientWorld = &World;
			CrowdClientPresenter = nullptr;
			CrowdClientSlots.SetNum(FZombieDataStore::MaxAliveZombies);
			CrowdClientVelocities.SetNum(FZombieDataStore::MaxAliveZombies);
			CrowdClientSequences.SetNum(FZombieDataStore::MaxAliveZombies);
			CrowdClientVisible.SetNum(FZombieDataStore::MaxAliveZombies);
			for (uint32& Value : CrowdClientSequences) Value = 0;
			for (uint8& Value : CrowdClientVisible) Value = 0;
		}
		for (uint16 Index = Start; Index < Start + Count; ++Index)
		{
			uint32 Generation = 0;
			uint8 Visible = 0;
			if (!Reader.ReadUInt32(Generation) || !Reader.ReadUInt8(Visible) || Visible > 1) return;
			FVector Position;
			FVector Velocity;
			uint16 Yaw = 0;
			uint8 Phase = 0;
			if (Visible && (!Reader.ReadVector(Position) || !Reader.ReadVector(Velocity) ||
				!Reader.ReadUInt16(Yaw) || !Reader.ReadUInt8(Phase) ||
				!std::isfinite(Position.X) || !std::isfinite(Position.Y) || !std::isfinite(Position.Z) ||
				!std::isfinite(Velocity.X) || !std::isfinite(Velocity.Y) || !std::isfinite(Velocity.Z))) return;
			if (Sequence <= CrowdClientSequences[Index]) continue;
			CrowdClientSequences[Index] = Sequence;
			CrowdClientVisible[Index] = Visible;
			if (Visible)
			{
				CrowdClientSlots[Index] = { Position, static_cast<float>(Yaw) * (360.0f / 65535.0f) - 180.0f,
					static_cast<float>(Phase) / 255.0f,
					0.81f + static_cast<float>((Index * 17u) % 9u) * 0.01f,
					CommonZombieAppearance::FromZombieSlot(Index, Generation) };
				CrowdClientVelocities[Index] = Velocity;
			}
		}
		if (!Reader.IsAtEnd()) return;
	}

	void WriteSlot(FLanPacketWriter& Writer, const FInventorySlot& Slot)
	{
		Writer.WriteUInt8(static_cast<uint8>(Slot.Id));
		Writer.WriteUInt16(static_cast<uint16>(Slot.Clip));
		Writer.WriteUInt16(static_cast<uint16>(Slot.Reserve));
	}

	bool ReadSlot(FLanPacketReader& Reader, FInventorySlot& Slot)
	{
		uint8 Item = 0;
		uint16 Clip = 0;
		uint16 Reserve = 0;
		if (!Reader.ReadUInt8(Item) || Item >= static_cast<uint8>(EItemId::Count) ||
			!Reader.ReadUInt16(Clip) || !Reader.ReadUInt16(Reserve))
			return false;

		Slot = { static_cast<EItemId>(Item), Clip, Reserve };
		return true;
	}

	void Send(FLanNetDriver& Driver, ELanMessageType Type, const FLanPacketWriter& Payload, bool bReliable = false)
	{
		TArray<uint8> Packet;
		if (Payload.HasError() || !LanProtocol::FinalizePacket(Type, LanInvalidPlayerId, 0, Payload.GetBytes(), Packet))
			return;
		if (bReliable) Driver.BroadcastReliable(Packet);
		else Driver.BroadcastUnreliable(Packet);
	}

	void SendSurvivor(FLanNetDriver& Driver, ASurvivorCharacter& Survivor)
	{
		FEscapeSurvivorState State;
		Survivor.CaptureNetworkState(State);

		FLanPacketWriter Payload;
		Payload.WriteUInt32(Survivor.GetNetActorId());
		Payload.WriteUInt8(static_cast<uint8>(EEscapeStateKind::Survivor));
		for (const FInventorySlot& Slot : State.Slots) WriteSlot(Payload, Slot);
		WriteSlot(Payload, State.DownedPistol);
		Payload.WriteUInt8(static_cast<uint8>(State.CurrentSlot));
		Payload.WriteUInt8(static_cast<uint8>(State.Life));
		Payload.WriteUInt8(State.Flags);
		Payload.WriteUInt8(State.ShotgunReloadShellCount);
		Payload.WriteUInt8(State.InteractionIcon);
		Payload.WriteUInt16(State.ReloadSequence);
		Payload.WriteFloat(State.Health);
		Payload.WriteFloat(State.MaxHealth);
		Payload.WriteFloat(State.TempHealth);
		Payload.WriteFloat(State.DownedHealth);
		Payload.WriteFloat(State.RespawnTime);
		Payload.WriteFloat(State.ReloadProgress);
		Payload.WriteFloat(State.ReloadDuration);
		Payload.WriteFloat(State.InteractionProgress);
		Payload.WriteFloat(State.Spread);
		Payload.WriteFloat(State.HitAge);
		Payload.WriteFloat(State.MoveSpeed);
		Payload.WriteFloat(State.AimPitch);
		Payload.WriteUInt32(State.AimInteractableId);
		Payload.WriteString(State.HitText);
		Payload.WriteString(State.InteractionText);
		Send(Driver, ELanMessageType::EscapeState, Payload);
	}

	bool ReadSurvivor(FLanPacketReader& Reader, FEscapeSurvivorState& State)
	{
		for (FInventorySlot& Slot : State.Slots)
		{
			if (!ReadSlot(Reader, Slot)) return false;
		}

		uint8 Slot = 0;
		uint8 Life = 0;
		if (!ReadSlot(Reader, State.DownedPistol) ||
			!Reader.ReadUInt8(Slot) || (Slot >= static_cast<uint8>(ESlot::Count) && Slot != static_cast<uint8>(ESlot::None)) ||
			!Reader.ReadUInt8(Life) || Life > static_cast<uint8>(ELifeState::Dead) ||
			!Reader.ReadUInt8(State.Flags) || !Reader.ReadUInt8(State.ShotgunReloadShellCount) ||
			!Reader.ReadUInt8(State.InteractionIcon) || State.InteractionIcon >= static_cast<uint8>(EInteractionIcon::Count) ||
			!Reader.ReadUInt16(State.ReloadSequence))
			return false;

		State.CurrentSlot = static_cast<ESlot>(Slot);
		State.Life = static_cast<ELifeState>(Life);
		for (float* Value : { &State.Health, &State.MaxHealth, &State.TempHealth, &State.DownedHealth, &State.RespawnTime,
			&State.ReloadProgress, &State.ReloadDuration, &State.InteractionProgress, &State.Spread, &State.HitAge, &State.MoveSpeed, &State.AimPitch })
		{
			if (!Reader.ReadFloat(*Value) || !std::isfinite(*Value)) return false;
		}

		return Reader.ReadUInt32(State.AimInteractableId) && Reader.ReadString(State.HitText) &&
			Reader.ReadString(State.InteractionText) && Reader.IsAtEnd();
	}

	void SendPickup(FLanNetDriver& Driver, const APickupActor& Pickup)
	{
		FLanPacketWriter Payload;
		Payload.WriteUInt32(Pickup.GetNetActorId());
		Payload.WriteUInt8(static_cast<uint8>(EEscapeStateKind::Pickup));
		Payload.WriteUInt8(static_cast<uint8>(Pickup.Type));
		Payload.WriteUInt8(Pickup.bInfinite ? 1 : 0);
		WriteSlot(Payload, Pickup.Item);
		Send(Driver, ELanMessageType::EscapeState, Payload);
	}

	void ApplyPickup(FLanPacketReader& Reader, APickupActor& Pickup)
	{
		uint8 Type = 0;
		uint8 Infinite = 0;
		FInventorySlot Slot;
		if (!Reader.ReadUInt8(Type) || Type > static_cast<uint8>(EPickupType::Augment) ||
			!Reader.ReadUInt8(Infinite) || !ReadSlot(Reader, Slot) || !Reader.IsAtEnd())
			return;

		Pickup.Type = static_cast<EPickupType>(Type);
		Pickup.bInfinite = Infinite != 0;
		if (Pickup.Item.Id != Slot.Id || Pickup.Type == EPickupType::Ammo) Pickup.SetItem(Slot);
		else Pickup.Item = Slot;
	}

	void WriteTransform(FLanPacketWriter& Writer, const FTransform& Transform)
	{
		Writer.WriteVector(Transform.Location);
		Writer.WriteRotator(Transform.Rotation.ToFRotator());
		Writer.WriteVector(Transform.Scale);
	}

	bool ReadTransform(FLanPacketReader& Reader, FTransform& Transform)
	{
		FVector Location;
		FRotator Rotation;
		FVector Scale;
		if (!Reader.ReadVector(Location) || !Reader.ReadRotator(Rotation) || !Reader.ReadVector(Scale) ||
			!std::isfinite(Location.X) || !std::isfinite(Location.Y) || !std::isfinite(Location.Z) ||
			!std::isfinite(Rotation.Pitch) || !std::isfinite(Rotation.Yaw) || !std::isfinite(Rotation.Roll) ||
			!std::isfinite(Scale.X) || !std::isfinite(Scale.Y) || !std::isfinite(Scale.Z))
			return false;
		Transform = FTransform(Rotation, Location, Scale);
		return true;
	}

	void SendRagdoll(FLanNetDriver& Driver, uint32 ActorId, const USkeletalMeshComponent& Mesh)
	{
		if (!Mesh.IsRagdollActive()) return;
		const FTransform Relative(Mesh.GetRelativeRotationQuat(), Mesh.GetRelativeLocation(), Mesh.GetRelativeScale3D());
		const TArray<FTransform>& Bones = Mesh.GetBoneSpaceTransforms();
		for (int32 Start = 0; Start < Bones.Num(); Start += BonesPerPacket)
		{
			const int32 Count = std::min<int32>(BonesPerPacket, Bones.Num() - Start);
			FLanPacketWriter Payload;
			Payload.WriteUInt32(ActorId);
			Payload.WriteUInt16(static_cast<uint16>(Start));
			Payload.WriteUInt8(static_cast<uint8>(Count));
			WriteTransform(Payload, Relative);
			for (int32 Index = 0; Index < Count; ++Index) WriteTransform(Payload, Bones[Start + Index]);
			Send(Driver, ELanMessageType::RagdollPose, Payload);
		}
	}

	void ApplyRagdoll(FLanPacketReader& Reader, ACharacter& Character)
	{
		uint16 Start = 0;
		uint8 Count = 0;
		FTransform Relative;
		if (!Reader.ReadUInt16(Start) || !Reader.ReadUInt8(Count) || Count == 0 || Count > BonesPerPacket ||
			!ReadTransform(Reader, Relative))
			return;

		TArray<FTransform> Pose;
		Pose.SetNum(Count);
		for (FTransform& Bone : Pose)
		{
			if (!ReadTransform(Reader, Bone)) return;
		}
		if (Reader.IsAtEnd())
		{
			if (const AZombieActor* Zombie = Cast<AZombieActor>(&Character); Zombie && !Zombie->IsPooledActive()) return;
			Character.GetSkeletalMeshComponent()->ApplyReplicatedRagdollPose(Relative, Start, Pose);
		}
	}

	void ApplyEffect(UWorld& World, FLanPacketReader& Reader, ASurvivorCharacter& Survivor)
	{
		uint8 Effect = 0;
		if (!Reader.ReadUInt8(Effect) || Effect >= static_cast<uint8>(EEscapeEffect::Count)) return;
		UWeaponFeelComponent* Feel = Survivor.GetWeaponFeel();
		if (Effect == static_cast<uint8>(EEscapeEffect::MeleeComboMove))
		{
			uint8 ItemId = 0;
			uint8 Move = 0;
			float Duration = 0.0f;
			if (!Reader.ReadUInt8(ItemId) || !Reader.ReadUInt8(Move) || !Reader.ReadFloat(Duration) ||
				!std::isfinite(Duration) || Duration <= 0.0f || !Reader.IsAtEnd()) return;
			const EItemId Item = static_cast<EItemId>(ItemId);
			const EMeleeMove MeleeMove = static_cast<EMeleeMove>(Move);
			if (MeleeCombo::SupportsMove(Item, MeleeMove)) Feel->OnMeleeComboMove(Item, MeleeMove, Duration);
			return;
		}
		uint8 Item = 0;
		FVector Location;
		if (!Reader.ReadUInt8(Item) || Item >= static_cast<uint8>(EItemId::Count) ||
			!Reader.ReadVector(Location) || !Reader.IsAtEnd())
			return;

		switch (static_cast<EEscapeEffect>(Effect))
		{
		case EEscapeEffect::Gunshot: Feel->OnGunFired(GetItemDef(static_cast<EItemId>(Item))); break;
		case EEscapeEffect::Impact: Feel->OnBulletImpact(Location, false); break;
		case EEscapeEffect::FleshImpact: Feel->OnBulletImpact(Location, true); break;
		case EEscapeEffect::Melee: Feel->OnMeleeSwing(static_cast<EItemId>(Item)); break;
		case EEscapeEffect::MeleeHit: Feel->OnMeleeHit(static_cast<EItemId>(Item), Location); break;
		case EEscapeEffect::DryFire: Feel->OnDryFire(static_cast<EItemId>(Item)); break;
		case EEscapeEffect::ShoveHit: Feel->OnShoveHit(Location); break;
		case EEscapeEffect::Shove: Feel->OnShove(); break;
		case EEscapeEffect::UseItem: Feel->OnItemUsed(static_cast<EItemId>(Item)); break;
		case EEscapeEffect::Pickup: Feel->OnItemPickedUp(static_cast<EItemId>(Item)); break;
		case EEscapeEffect::ZombieMeleeHit:
			Feel->OnZombieMeleeHit();
			[[fallthrough]];
		case EEscapeEffect::ZombieHit:
			if (World.GetPlayerPawn() == &Survivor) Survivor.PlayZombieHitShake();
			break;
		default: break;
		}
	}
}

namespace EscapeNetwork
{
	void SendState(FLanNetDriver& Driver)
	{
		UWorld* World = Driver.GetWorld();
		if (!World || Driver.GetConnectionCount() == 0) return;

		for (ULevel* Level : World->GetLevels())
		{
			for (AActor* Actor : Level->GetActors())
			{
				if (!Actor || Actor->GetNetActorId() == LanInvalidActorId) continue;
				if (auto* Survivor = Cast<ASurvivorCharacter>(Actor))
				{
					SendSurvivor(Driver, *Survivor);
					SendRagdoll(Driver, Actor->GetNetActorId(), *Survivor->GetSkeletalMeshComponent());
				}
				else if (const auto* Pickup = Cast<APickupActor>(Actor))
				{
					SendPickup(Driver, *Pickup);
				}

				if (const auto* Zombie = Cast<AZombieActor>(Actor))
				{
					SendRagdoll(Driver, Actor->GetNetActorId(), *Zombie->GetSkeletalMeshComponent());
				}
			}
		}
		if (auto* Mode = Cast<AEscapeGameMode>(World->GetGameMode()))
			SendCrowd(Driver, Mode->GetWaveManager().GetZombieData());
	}

	void Receive(UWorld& World, ELanMessageType Type, FLanPacketReader& Reader)
	{
		uint32 ActorId = LanInvalidActorId;
		if (!Reader.ReadUInt32(ActorId)) return;
		if (Type == ELanMessageType::EscapeState && ActorId == LanInvalidActorId)
		{
			uint8 Kind = 0;
			if (Reader.ReadUInt8(Kind) && Kind == static_cast<uint8>(EEscapeStateKind::Crowd)) ApplyCrowd(World, Reader);
			return;
		}
		AActor* Actor = World.GetReplicationManager()->FindActorByNetId(ActorId);
		if (!Actor) return;

		ASurvivorCharacter* Survivor = Cast<ASurvivorCharacter>(Actor);
		if (Type == ELanMessageType::EscapeEffect)
		{
			if (Survivor) ApplyEffect(World, Reader, *Survivor);
			return;
		}
		if (Type == ELanMessageType::RagdollPose)
		{
			if (auto* Character = Cast<ACharacter>(Actor)) ApplyRagdoll(Reader, *Character);
			return;
		}

		uint8 Kind = 0;
		if (!Reader.ReadUInt8(Kind)) return;
		if (Kind == static_cast<uint8>(EEscapeStateKind::Survivor) && Survivor)
		{
			FEscapeSurvivorState State;
			if (ReadSurvivor(Reader, State)) Survivor->ApplyNetworkState(State);
		}
		else if (Kind == static_cast<uint8>(EEscapeStateKind::Pickup))
		{
			if (auto* Pickup = Cast<APickupActor>(Actor)) ApplyPickup(Reader, *Pickup);
		}
	}

	static FLanNetDriver* GetEffectDriver(const ASurvivorCharacter& Survivor)
	{
		const UWorld* World = Survivor.GetWorld();
		if (!World || !World->IsNetServer() || !GEngine || Survivor.GetNetActorId() == LanInvalidActorId) return nullptr;
		const FWorldContext* Context = GEngine->GetWorldContextFromWorld(World);
		FLanNetDriver* Driver = Context && Context->OwningGameInstance ? Context->OwningGameInstance->GetNetDriver() : nullptr;
		return Driver && Driver->GetConnectionCount() > 0 ? Driver : nullptr;
	}

	void EmitEffect(const ASurvivorCharacter& Survivor, EEscapeEffect Effect, EItemId Item, const FVector& Location)
	{
		FLanNetDriver* Driver = GetEffectDriver(Survivor);
		if (!Driver) return;
		FLanPacketWriter Payload;
		Payload.WriteUInt32(Survivor.GetNetActorId());
		Payload.WriteUInt8(static_cast<uint8>(Effect));
		Payload.WriteUInt8(static_cast<uint8>(Item));
		Payload.WriteVector(Location);
		Send(*Driver, ELanMessageType::EscapeEffect, Payload, true);
	}

	void EmitMeleeComboMove(const ASurvivorCharacter& Survivor, EItemId Item, EMeleeMove Move, float Duration)
	{
		FLanNetDriver* Driver = GetEffectDriver(Survivor);
		if (!Driver) return;
		FLanPacketWriter Payload;
		Payload.WriteUInt32(Survivor.GetNetActorId());
		Payload.WriteUInt8(static_cast<uint8>(EEscapeEffect::MeleeComboMove));
		Payload.WriteUInt8(static_cast<uint8>(Item));
		Payload.WriteUInt8(static_cast<uint8>(Move));
		Payload.WriteFloat(Duration);
		Send(*Driver, ELanMessageType::EscapeEffect, Payload, true);
	}

	void TickPresentation(UWorld& World, float DeltaTime)
	{
		if (CrowdClientWorld == &World && !CrowdClientVisible.IsEmpty())
		{
			if (!CrowdClientPresenter)
				CrowdClientPresenter = Cast<AZombieCrowdPresenter>(World.SpawnClientPresentationActor(AZombieCrowdPresenter::StaticClass()));
			if (CrowdClientPresenter)
			{
				TArray<FZombieCrowdInstance> Instances;
				for (int32 Index = 0; Index < CrowdClientVisible.Num(); ++Index)
					if (CrowdClientVisible[Index])
					{
						CrowdClientSlots[Index].Position += CrowdClientVelocities[Index] * std::clamp(DeltaTime, 0.0f, 0.05f);
						CrowdClientSlots[Index].Phase = std::fmod(CrowdClientSlots[Index].Phase + DeltaTime * 1.5f, 1.0f);
						Instances.Add(CrowdClientSlots[Index]);
					}
				CrowdClientPresenter->SetInstances(Instances);
			}
		}
		for (ULevel* Level : World.GetLevels())
		{
			for (AActor* Actor : Level->GetActors())
			{
				if (!Actor || !Actor->IsReplicatedClientActor()) continue;
				if (auto* Survivor = Cast<ASurvivorCharacter>(Actor))
					Survivor->TickClientPresentation(DeltaTime);
			}
		}
	}
}

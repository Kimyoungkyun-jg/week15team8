#include "EnginePCH.h"
#include "Network/ReplicationManager.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Network/LanNetConnection.h"
#include "Network/LanNetDriver.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/GameMode.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameHUD.h"
#include "GameFramework/Actor/PlayerStart.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/ClothComponent.h"
#include "Components/StatusComponent.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr float PositionDirtyEpsilonSq = 0.0001f;
	constexpr float RotationDirtyEpsilon = 0.01f;
	constexpr float ScaleDirtyEpsilonSq = 0.0001f;
	constexpr float PitchDirtyEpsilon = 0.01f;
	constexpr float PresentationInterpSpeed = 18.0f;
	constexpr float TeleportSnapDistanceSq = 2500.0f;
	constexpr float AnimSnapshotInterval = 0.08f;
	constexpr float AnimSpeedDirtyEpsilon = 2.0f;
	constexpr float AnimAngleDirtyEpsilon = 2.0f;
	constexpr float AnimTimeDirtyEpsilon = 0.05f;
	constexpr float ClothActiveSendInterval = 0.10f;
	constexpr float ClothIdleSendInterval = 0.50f;
	constexpr float ClothParticleDirtyEpsilonSq = 0.0001f;
	constexpr float ClothTeleportDeltaSq = 4.0f;

	bool ReadReplicatedValue(const FProperty* Property, const UObject* Object, FScriptValue& OutValue)
	{
		if (CastField<FBoolProperty>(Property)) OutValue = *Property->ContainerPtrToValuePtr<bool>(Object);
		else if (CastField<FIntProperty>(Property)) OutValue = *Property->ContainerPtrToValuePtr<int32>(Object);
		else if (CastField<FFloatProperty>(Property)) OutValue = *Property->ContainerPtrToValuePtr<float>(Object);
		else if (CastField<FStrProperty>(Property)) OutValue = *Property->ContainerPtrToValuePtr<FString>(Object);
		else if (CastField<FVectorProperty>(Property)) OutValue = *Property->ContainerPtrToValuePtr<FVector>(Object);
		else if (CastField<FRotatorProperty>(Property)) OutValue = *Property->ContainerPtrToValuePtr<FRotator>(Object);
		else return false;
		return true;
	}

	bool SameReplicatedValue(const FScriptValue& Left, const FScriptValue& Right)
	{
		if (Left.index() != Right.index()) return false;
		switch (GetScriptValueType(Left))
		{
		case EScriptValueType::Bool: return std::get<bool>(Left) == std::get<bool>(Right);
		case EScriptValueType::Int: return std::get<int32>(Left) == std::get<int32>(Right);
		case EScriptValueType::Float: return std::get<float>(Left) == std::get<float>(Right);
		case EScriptValueType::String: return std::get<FString>(Left) == std::get<FString>(Right);
		case EScriptValueType::Vector:
		{
			const FVector& A = std::get<FVector>(Left);
			const FVector& B = std::get<FVector>(Right);
			return A.X == B.X && A.Y == B.Y && A.Z == B.Z;
		}
		case EScriptValueType::Rotator:
		{
			const FRotator& A = std::get<FRotator>(Left);
			const FRotator& B = std::get<FRotator>(Right);
			return A.Pitch == B.Pitch && A.Yaw == B.Yaw && A.Roll == B.Roll;
		}
		default: return false;
		}
	}

	bool WriteReplicatedValue(const FProperty* Property, UObject* Object, const FScriptValue& Value)
	{
		if (CastField<FBoolProperty>(Property) && std::holds_alternative<bool>(Value)) *Property->ContainerPtrToValuePtr<bool>(Object) = std::get<bool>(Value);
		else if (CastField<FIntProperty>(Property) && std::holds_alternative<int32>(Value)) *Property->ContainerPtrToValuePtr<int32>(Object) = std::get<int32>(Value);
		else if (CastField<FFloatProperty>(Property) && std::holds_alternative<float>(Value)) *Property->ContainerPtrToValuePtr<float>(Object) = std::get<float>(Value);
		else if (CastField<FStrProperty>(Property) && std::holds_alternative<FString>(Value)) *Property->ContainerPtrToValuePtr<FString>(Object) = std::get<FString>(Value);
		else if (CastField<FVectorProperty>(Property) && std::holds_alternative<FVector>(Value)) *Property->ContainerPtrToValuePtr<FVector>(Object) = std::get<FVector>(Value);
		else if (CastField<FRotatorProperty>(Property) && std::holds_alternative<FRotator>(Value)) *Property->ContainerPtrToValuePtr<FRotator>(Object) = std::get<FRotator>(Value);
		else return false;
		return true;
	}

	bool NeedsStatusEffectResend(const FLanStatusEffectEntry& Previous, const FLanStatusEffectEntry& Current)
	{
		return Previous.Duration != Current.Duration ||
			Previous.DamagePerTick != Current.DamagePerTick ||
			Previous.TickInterval != Current.TickInterval ||
			Previous.DamageMultiplier != Current.DamageMultiplier ||
			Previous.Restrictions != Current.Restrictions ||
			Current.RemainingTime > Previous.RemainingTime + 0.05f;
	}

	USkeletalMeshComponent* FindSkeletalMeshComponentByName(AActor* Actor, const FString& ComponentName)
	{
		if (!Actor)
		{
			return nullptr;
		}
		USkeletalMeshComponent* FirstFallback = nullptr;
		for (UActorComponent* Component : Actor->GetComponents())
		{
			if (USkeletalMeshComponent* SkeletalComp = Cast<USkeletalMeshComponent>(Component))
			{
				if (!FirstFallback)
				{
					FirstFallback = SkeletalComp;
				}
				if (ComponentName.empty() || SkeletalComp->GetName() == ComponentName)
				{
					return SkeletalComp;
				}
			}
		}
		return FirstFallback;
	}

	UClothComponent* FindClothComponentByName(AActor* Actor, const FString& ComponentName)
	{
		if (!Actor)
		{
			return nullptr;
		}
		UClothComponent* FirstFallback = nullptr;
		for (UActorComponent* Component : Actor->GetComponents())
		{
			if (UClothComponent* ClothComp = Cast<UClothComponent>(Component))
			{
				if (!FirstFallback)
				{
					FirstFallback = ClothComp;
				}
				if (ComponentName.empty() || ClothComp->GetName() == ComponentName)
				{
					return ClothComp;
				}
			}
		}
		return FirstFallback;
	}

	uint16 QuantizeCoordinateToU16(float Value, float MinVal, float MaxVal)
	{
		const float Span = MaxVal - MinVal;
		if (Span <= 1.0e-5f)
		{
			return 0;
		}
		const float Normalized = std::clamp((Value - MinVal) / Span, 0.0f, 1.0f);
		return static_cast<uint16>(std::lround(Normalized * 65535.0f));
	}

	float NormalizeAngleDelta(float DeltaDegrees)
	{
		while (DeltaDegrees > 180.0f) DeltaDegrees -= 360.0f;
		while (DeltaDegrees < -180.0f) DeltaDegrees += 360.0f;
		return DeltaDegrees;
	}

	float LerpAngleDegrees(float Current, float Target, float Alpha)
	{
		const float Delta = NormalizeAngleDelta(Target - Current);
		return Current + Delta * Alpha;
	}

	FRotator LerpRotatorDegrees(const FRotator& Current, const FRotator& Target, float Alpha)
	{
		return FRotator(
			LerpAngleDegrees(Current.Pitch, Target.Pitch, Alpha),
			LerpAngleDegrees(Current.Yaw, Target.Yaw, Alpha),
			LerpAngleDegrees(Current.Roll, Target.Roll, Alpha));
	}

	bool HasRotatorChanged(const FRotator& A, const FRotator& B)
	{
		return std::fabs(NormalizeAngleDelta(A.Pitch - B.Pitch)) > RotationDirtyEpsilon ||
			std::fabs(NormalizeAngleDelta(A.Yaw - B.Yaw)) > RotationDirtyEpsilon ||
			std::fabs(NormalizeAngleDelta(A.Roll - B.Roll)) > RotationDirtyEpsilon;
	}
}

FReplicationManager::FReplicationManager(UWorld* InWorld)
	: World(InWorld)
{
}

bool FReplicationManager::IsReplicableActor(const AActor* Actor)
{
	if (!Actor || !Actor->GetClass())
	{
		return false;
	}

	// 서버 전용 프레임워크와 로컬 표시용 액터는 복제 대상에서 제외한다
	if (Cast<AGameMode>(Actor) ||
		Cast<AGameSession>(Actor) ||
		Cast<APlayerController>(Actor) ||
		Cast<APlayerCameraManager>(Actor) ||
		Cast<AGameHUD>(Actor) ||
		Cast<APlayerStart>(Actor))
	{
		return false;
	}

	return Actor->GetIsReplicated();
}

uint32 FReplicationManager::ResolveActorOwnerPlayerId(const AActor* Actor) const
{
	if (!Actor)
	{
		return LanInvalidPlayerId;
	}

	if (const APawn* Pawn = Cast<APawn>(Actor))
	{
		if (const APlayerController* Controller = Pawn->GetController())
		{
			if (Controller->GetNetPlayerId() != LanInvalidPlayerId)
			{
				return Controller->GetNetPlayerId();
			}
		}
	}

	return Actor->GetNetOwnerPlayerId();
}

float FReplicationManager::ResolveActorControlPitch(const AActor* Actor) const
{
	if (!Actor)
	{
		return 0.0f;
	}

	if (const ADefaultPawn* DefaultPawn = Cast<ADefaultPawn>(Actor))
	{
		if (const UCameraComponent* Camera = DefaultPawn->GetCameraComponent())
		{
			return Camera->GetRelativeRotation().Pitch;
		}
	}

	if (const APawn* Pawn = Cast<APawn>(Actor))
	{
		if (const APlayerController* Controller = Pawn->GetController())
		{
			return Controller->ControlRotation.Pitch;
		}
	}

	return 0.0f;
}

bool FReplicationManager::BuildSpawnInfo(const FServerReplicatedEntry& Entry, FLanActorSpawnInfo& OutInfo) const
{
	if (!Entry.Actor || !Entry.Actor->GetClass() || Entry.NetActorId == LanInvalidActorId)
	{
		return false;
	}

	OutInfo.NetActorId = Entry.NetActorId;
	OutInfo.OwnerPlayerId = ResolveActorOwnerPlayerId(Entry.Actor);
	OutInfo.bFromLevel = Entry.bFromLevel;
	OutInfo.ClassName = Entry.Actor->GetClass()->Name;
	OutInfo.ActorName = Entry.Actor->GetName();
	OutInfo.Location = Entry.Actor->GetActorLocation();
	OutInfo.Rotation = Entry.Actor->GetActorRotation();
	OutInfo.Scale = Entry.Actor->GetActorScale3D();
	OutInfo.ControlPitch = ResolveActorControlPitch(Entry.Actor);
	return true;
}

uint32 FReplicationManager::RegisterActor(AActor* Actor, bool bFromLevel)
{
	if (!World || !World->IsNetServer() || !IsReplicableActor(Actor))
	{
		return LanInvalidActorId;
	}

	if (Actor->GetNetActorId() != LanInvalidActorId)
	{
		if (ServerActors.Contains(Actor->GetNetActorId()))
		{
			return Actor->GetNetActorId();
		}
	}

	// 액터 식별자는 단조 증가하며 삭제 후에도 재사용하지 않는다
	uint32 AssignedId = NextNetActorId++;
	if (AssignedId == LanInvalidActorId)
	{
		AssignedId = NextNetActorId++;
	}

	Actor->SetNetActorId(AssignedId);

	FServerReplicatedEntry Entry;
	Entry.NetActorId = AssignedId;
	Entry.Actor = Actor;
	Entry.bFromLevel = bFromLevel;
	Entry.LastOwnerPlayerId = ResolveActorOwnerPlayerId(Actor);
	Entry.LastLocation = Actor->GetActorLocation();
	Entry.LastRotation = Actor->GetActorRotation();
	Entry.LastScale = Actor->GetActorScale3D();
	Entry.LastControlPitch = ResolveActorControlPitch(Actor);
	Entry.bHasCapturedState = true;

	ServerActors.Add(AssignedId, Entry);
	ServerActorOrder.Add(AssignedId);

	if (bFromLevel && Actor->GetClass())
	{
		const FString& ActorName = Actor->GetName();
		const FString& ClassName = Actor->GetClass()->Name;
		for (int32 Index = ServerDetachedLevelActors.Num() - 1; Index >= 0; --Index)
		{
			if (ServerDetachedLevelActors[Index].ActorName == ActorName &&
				ServerDetachedLevelActors[Index].ClassName == ClassName)
			{
				ServerDetachedLevelActors.RemoveAt(static_cast<uint32>(Index));
			}
		}
	}

	return AssignedId;
}

void FReplicationManager::StopReplicatingActor(AActor* Actor)
{
	if (!World || !World->IsNetServer() || !Actor)
	{
		return;
	}

	const uint32 NetActorId = Actor->GetNetActorId();
	if (NetActorId == LanInvalidActorId)
	{
		return;
	}

	bool bFromLevel = Actor->IsPlacedInLevel();
	if (const FServerReplicatedEntry* Entry = ServerActors.Find(NetActorId))
	{
		bFromLevel = bFromLevel || Entry->bFromLevel;
	}

	ServerActors.Remove(NetActorId);
	for (int32 Index = ServerActorOrder.Num() - 1; Index >= 0; --Index)
	{
		if (ServerActorOrder[Index] == NetActorId)
		{
			ServerActorOrder.RemoveAt(static_cast<uint32>(Index));
			break;
		}
	}

	bool bWasUnsentSpawn = false;
	for (int32 Index = PendingSpawnEvents.Num() - 1; Index >= 0; --Index)
	{
		if (PendingSpawnEvents[Index].NetActorId == NetActorId)
		{
			PendingSpawnEvents.RemoveAt(static_cast<uint32>(Index));
			bWasUnsentSpawn = true;
		}
	}

	const FString KeyPrefix = std::to_string(NetActorId) + ":";
	TArray<FString> AnimKeysToRemove;
	for (const auto& Pair : ServerAnimTracks)
	{
		if (Pair.first.rfind(KeyPrefix, 0) == 0)
		{
			AnimKeysToRemove.Add(Pair.first);
		}
	}
	for (int32 Index = 0; Index < AnimKeysToRemove.Num(); ++Index)
	{
		ServerAnimTracks.Remove(AnimKeysToRemove[Index]);
	}

	TArray<FString> ClothKeysToRemove;
	for (const auto& Pair : ServerClothTracks)
	{
		if (Pair.first.rfind(KeyPrefix, 0) == 0)
		{
			ClothKeysToRemove.Add(Pair.first);
		}
	}
	for (int32 Index = 0; Index < ClothKeysToRemove.Num(); ++Index)
	{
		ServerClothTracks.Remove(ClothKeysToRemove[Index]);
	}

	TArray<FString> StatusEffectKeysToRemove;
	for (const auto& Pair : ServerStatusEffectTracks)
	{
		if (Pair.first.rfind(KeyPrefix, 0) == 0)
		{
			StatusEffectKeysToRemove.Add(Pair.first);
		}
	}
	for (int32 Index = 0; Index < StatusEffectKeysToRemove.Num(); ++Index)
	{
		ServerStatusEffectTracks.Remove(StatusEffectKeysToRemove[Index]);
	}

	Actor->SetNetActorId(LanInvalidActorId);

	FLanActorStopReplication StopInfo;
	StopInfo.NetActorId = NetActorId;
	StopInfo.bFromLevel = bFromLevel;
	StopInfo.ClassName = Actor->GetClass() ? Actor->GetClass()->Name : FString();
	StopInfo.ActorName = Actor->GetName();

	if (bFromLevel && !StopInfo.ClassName.empty() && !StopInfo.ActorName.empty())
	{
		bool bAlreadyRecorded = false;
		for (int32 Index = 0; Index < ServerDetachedLevelActors.Num(); ++Index)
		{
			if (ServerDetachedLevelActors[Index].ActorName == StopInfo.ActorName &&
				ServerDetachedLevelActors[Index].ClassName == StopInfo.ClassName)
			{
				bAlreadyRecorded = true;
				break;
			}
		}
		if (!bAlreadyRecorded)
		{
			FLanActorStopReplication DetachedMarker;
			DetachedMarker.NetActorId = LanInvalidActorId;
			DetachedMarker.bFromLevel = true;
			DetachedMarker.ClassName = StopInfo.ClassName;
			DetachedMarker.ActorName = StopInfo.ActorName;
			ServerDetachedLevelActors.Add(DetachedMarker);
		}
	}

	// 아직 전송되지 않은 동적 생성 액터가 아니라면 클라이언트에 복제 중단을 통지한다
	if (bFromLevel || !bWasUnsentSpawn)
	{
		PendingStopReplicationEvents.Add(StopInfo);
	}
}

void FReplicationManager::BuildInitialState(FLanNetConnection* Connection)
{
	if (!World || !World->IsNetServer() || !Connection)
	{
		return;
	}

	const uint32 CurrentSeq = ServerSnapshotSequence;
	TArray<uint8> BeginPacket;
	if (LanProtocol::BuildInitialStateMarkerPacket(ELanMessageType::InitialStateBegin, CurrentSeq, BeginPacket))
	{
		Connection->SendReliable(BeginPacket);
	}

	// 등록된 복제 액터만 초기 상태에 포함해 전송한다
	for (int32 Index = 0; Index < ServerActorOrder.Num(); ++Index)
	{
		const uint32 NetActorId = ServerActorOrder[Index];
		const FServerReplicatedEntry* Entry = ServerActors.Find(NetActorId);
		if (!Entry || !Entry->Actor || World->IsPendingDestroy(Entry->Actor) || !IsReplicableActor(Entry->Actor))
		{
			continue;
		}

		FLanActorSpawnInfo SpawnInfo;
		if (!BuildSpawnInfo(*Entry, SpawnInfo))
		{
			continue;
		}

		TArray<uint8> SpawnPacket;
		if (LanProtocol::BuildActorSpawnPacket(SpawnInfo, SpawnPacket))
		{
			Connection->SendReliable(SpawnPacket);
		}
		for (const UStruct* Struct = Entry->Actor->GetClass(); Struct; Struct = Struct->GetSuperStruct())
		{
			for (const FProperty* Property : Struct->GetProperties())
			{
				if (!Property || !Property->HasAnyFlags(CPF_Replicated)) continue;
				FLanActorPropertyUpdate Update;
				Update.NetActorId = NetActorId;
				Update.PropertyName = Property->Name;
				if (!ReadReplicatedValue(Property, Entry->Actor, Update.Value)) continue;
				TArray<uint8> PropertyPacket;
				if (LanProtocol::BuildActorPropertyPacket(Update, PropertyPacket)) Connection->SendReliable(PropertyPacket);
			}
		}

		// 복제 컴포넌트의 현재 프로퍼티와 활성 상태 효과 전체 목록을 중도 참가자에게 전송한다
		for (UActorComponent* Component : Entry->Actor->GetComponents())
		{
			if (!Component || !Component->GetIsReplicated() || !Component->GetClass())
			{
				continue;
			}
			const FString ComponentName = Component->GetName();
			if (ComponentName.empty())
			{
				continue;
			}
			for (const UStruct* Struct = Component->GetClass(); Struct; Struct = Struct->GetSuperStruct())
			{
				for (const FProperty* Property : Struct->GetProperties())
				{
					if (!Property || !Property->HasAnyFlags(CPF_Replicated)) continue;
					FLanComponentPropertyUpdate CompUpdate;
					CompUpdate.NetActorId = NetActorId;
					CompUpdate.ComponentName = ComponentName;
					CompUpdate.PropertyName = Property->Name;
					if (!ReadReplicatedValue(Property, Component, CompUpdate.Value)) continue;
					TArray<uint8> CompPropPacket;
					if (LanProtocol::BuildComponentPropertyPacket(CompUpdate, CompPropPacket))
					{
						Connection->SendReliable(CompPropPacket);
					}
				}
			}
			if (UStatusComponent* StatusComp = Cast<UStatusComponent>(Component))
			{
				FLanComponentStatusEffectUpdate EffectSnapshot;
				EffectSnapshot.NetActorId = NetActorId;
				EffectSnapshot.ComponentName = ComponentName;
				EffectSnapshot.Operation = ELanStatusEffectUpdateOp::FullSnapshot;
				StatusComp->BuildReplicatedEffects(EffectSnapshot.Entries);
				TArray<uint8> EffectPacket;
				if (LanProtocol::BuildComponentStatusEffectPacket(EffectSnapshot, EffectPacket))
				{
					Connection->SendReliable(EffectPacket);
				}
			}
		}

		// 늦게 입장한 클라이언트에게 현재 애니메이션과 망토 초기 상태를 함께 보낸다
		for (UActorComponent* Component : Entry->Actor->GetComponents())
		{
			if (!Component)
			{
				continue;
			}
			if (USkeletalMeshComponent* SkeletalComp = Cast<USkeletalMeshComponent>(Component))
			{
				FLanAnimState AnimState;
				AnimState.NetActorId = NetActorId;
				if (SkeletalComp->CaptureReplicatedAnimationState(AnimState))
				{
					AnimState.Sequence = ServerAnimSequence != 0 ? ServerAnimSequence : 1u;
					TArray<uint8> AnimPacket;
					if (LanProtocol::BuildActorAnimPacket(ELanMessageType::ActorAnimEvent, AnimState, AnimPacket))
					{
						Connection->SendReliable(AnimPacket);
					}
				}
			}
			else if (UClothComponent* ClothComp = Cast<UClothComponent>(Component))
			{
				TArray<FVector> Particles;
				if (ClothComp->CaptureReplicatedParticles(Particles))
				{
					TArray<FLanClothChunk> InitialChunks;
					BuildClothChunksFromParticles(
						NetActorId,
						ClothComp->GetName(),
						ClothComp->GetReplicationConfigVersion(),
						ServerClothSequence != 0 ? ServerClothSequence : 1u,
						true,
						Particles,
						InitialChunks);
					for (int32 ChunkIdx = 0; ChunkIdx < InitialChunks.Num(); ++ChunkIdx)
					{
						TArray<uint8> ChunkPacket;
						if (LanProtocol::BuildActorClothChunkPacket(InitialChunks[ChunkIdx], ChunkPacket))
						{
							Connection->SendReliable(ChunkPacket);
						}
					}
				}
			}
		}
	}

	// 실행 중 복제가 꺼진 맵 배치 액터는 로컬 레벨 액터로 유지되도록 알린다
	for (int32 Index = 0; Index < ServerDetachedLevelActors.Num(); ++Index)
	{
		TArray<uint8> StopPacket;
		if (LanProtocol::BuildActorStopReplicationPacket(ServerDetachedLevelActors[Index], StopPacket))
		{
			Connection->SendReliable(StopPacket);
		}
	}

	TArray<uint8> EndPacket;
	if (LanProtocol::BuildInitialStateMarkerPacket(ELanMessageType::InitialStateEnd, CurrentSeq, EndPacket))
	{
		Connection->SendReliable(EndPacket);
	}
}

void FReplicationManager::QueueSpawn(AActor* Actor)
{
	if (!World || !World->IsNetServer() || !IsReplicableActor(Actor))
	{
		return;
	}

	uint32 NetActorId = Actor->GetNetActorId();
	if (NetActorId == LanInvalidActorId)
	{
		NetActorId = RegisterActor(Actor, false);
	}
	if (NetActorId == LanInvalidActorId)
	{
		return;
	}

	const FServerReplicatedEntry* Entry = ServerActors.Find(NetActorId);
	if (!Entry)
	{
		return;
	}

	FLanActorSpawnInfo SpawnInfo;
	if (!BuildSpawnInfo(*Entry, SpawnInfo))
	{
		return;
	}

	for (int32 Index = 0; Index < PendingSpawnEvents.Num(); ++Index)
	{
		if (PendingSpawnEvents[Index].NetActorId == NetActorId)
		{
			PendingSpawnEvents[Index] = SpawnInfo;
			return;
		}
	}
	PendingSpawnEvents.Add(SpawnInfo);
}

void FReplicationManager::QueueDestroy(uint32 NetActorId)
{
	if (!World || !World->IsNetServer() || NetActorId == LanInvalidActorId)
	{
		return;
	}

	if (ServerDestroyedIds.Contains(NetActorId))
	{
		return;
	}

	ServerDestroyedIds.Add(NetActorId);
	ServerActors.Remove(NetActorId);

	for (int32 Index = ServerActorOrder.Num() - 1; Index >= 0; --Index)
	{
		if (ServerActorOrder[Index] == NetActorId)
		{
			ServerActorOrder.RemoveAt(static_cast<uint32>(Index));
			break;
		}
	}

	// 같은 틱에 생성 직후 삭제된 경우 미전송 생성 이벤트를 제거한다
	for (int32 Index = PendingSpawnEvents.Num() - 1; Index >= 0; --Index)
	{
		if (PendingSpawnEvents[Index].NetActorId == NetActorId)
		{
			PendingSpawnEvents.RemoveAt(static_cast<uint32>(Index));
		}
	}

	PendingDestroyEvents.Add(NetActorId);

	const FString KeyPrefix = std::to_string(NetActorId) + ":";
	TArray<FString> StatusEffectKeysToRemove;
	for (const auto& Pair : ServerStatusEffectTracks)
	{
		if (Pair.first.rfind(KeyPrefix, 0) == 0)
		{
			StatusEffectKeysToRemove.Add(Pair.first);
		}
	}
	for (int32 Index = 0; Index < StatusEffectKeysToRemove.Num(); ++Index)
	{
		ServerStatusEffectTracks.Remove(StatusEffectKeysToRemove[Index]);
	}
}

void FReplicationManager::CaptureReplicatedProperties()
{
	PendingPropertyUpdates.Reset();
	if (!World || !World->IsNetServer()) return;
	for (uint32 NetActorId : ServerActorOrder)
	{
		FServerReplicatedEntry* Entry = ServerActors.Find(NetActorId);
		if (!Entry || !Entry->Actor || World->IsPendingDestroy(Entry->Actor)) continue;
		for (const UStruct* Struct = Entry->Actor->GetClass(); Struct; Struct = Struct->GetSuperStruct())
		{
			for (const FProperty* Property : Struct->GetProperties())
			{
				if (!Property || !Property->HasAnyFlags(CPF_Replicated)) continue;
				FLanActorPropertyUpdate Update;
				Update.NetActorId = NetActorId;
				Update.PropertyName = Property->Name;
				if (!ReadReplicatedValue(Property, Entry->Actor, Update.Value)) continue;
				const FScriptValue* Previous = Entry->LastReplicatedProperties.Find(Update.PropertyName);
				if (Previous && SameReplicatedValue(*Previous, Update.Value)) continue;
				Entry->LastReplicatedProperties.Add(Update.PropertyName, Update.Value);
				PendingPropertyUpdates.Add(Update);
			}
		}
	}
}

void FReplicationManager::CaptureReplicatedComponentProperties()
{
	PendingComponentPropertyUpdates.Reset();
	if (!World || !World->IsNetServer()) return;
	for (uint32 NetActorId : ServerActorOrder)
	{
		FServerReplicatedEntry* Entry = ServerActors.Find(NetActorId);
		if (!Entry || !Entry->Actor || World->IsPendingDestroy(Entry->Actor)) continue;
		for (UActorComponent* Component : Entry->Actor->GetComponents())
		{
			if (!Component || !Component->GetIsReplicated() || !Component->GetClass()) continue;
			const FString ComponentName = Component->GetName();
			if (ComponentName.empty()) continue;
			for (const UStruct* Struct = Component->GetClass(); Struct; Struct = Struct->GetSuperStruct())
			{
				for (const FProperty* Property : Struct->GetProperties())
				{
					if (!Property || !Property->HasAnyFlags(CPF_Replicated)) continue;
					FLanComponentPropertyUpdate Update;
					Update.NetActorId = NetActorId;
					Update.ComponentName = ComponentName;
					Update.PropertyName = Property->Name;
					if (!ReadReplicatedValue(Property, Component, Update.Value)) continue;
					const FString PropKey = MakeComponentPropertyKey(ComponentName, Update.PropertyName);
					const FScriptValue* Previous = Entry->LastReplicatedComponentProperties.Find(PropKey);
					if (Previous && SameReplicatedValue(*Previous, Update.Value)) continue;
					Entry->LastReplicatedComponentProperties.Add(PropKey, Update.Value);
					PendingComponentPropertyUpdates.Add(Update);
				}
			}
		}
	}
}

void FReplicationManager::CaptureStatusEffectStates()
{
	PendingStatusEffectUpdates.Reset();
	if (!World || !World->IsNetServer()) return;
	for (uint32 NetActorId : ServerActorOrder)
	{
		FServerReplicatedEntry* Entry = ServerActors.Find(NetActorId);
		if (!Entry || !Entry->Actor || World->IsPendingDestroy(Entry->Actor)) continue;
		for (UActorComponent* Component : Entry->Actor->GetComponents())
		{
			UStatusComponent* StatusComp = Cast<UStatusComponent>(Component);
			if (!StatusComp || !StatusComp->GetIsReplicated()) continue;
			const FString ComponentName = StatusComp->GetName();
			if (ComponentName.empty()) continue;

			TArray<FLanStatusEffectEntry> CurrentEffects;
			StatusComp->BuildReplicatedEffects(CurrentEffects);

			const FString TrackKey = MakeComponentTrackKey(NetActorId, ComponentName);
			FServerStatusEffectTrackState& Track = ServerStatusEffectTracks.FindOrAdd(TrackKey);

			if (!Track.bHasSent)
			{
				Track.bHasSent = true;
				Track.LastSentEffects = CurrentEffects;
				if (!CurrentEffects.IsEmpty())
				{
					FLanComponentStatusEffectUpdate InitialAdd;
					InitialAdd.NetActorId = NetActorId;
					InitialAdd.ComponentName = ComponentName;
					InitialAdd.Operation = ELanStatusEffectUpdateOp::AddOrUpdate;
					InitialAdd.Entries = CurrentEffects;
					PendingStatusEffectUpdates.Add(InitialAdd);
				}
				continue;
			}

			if (CurrentEffects.IsEmpty() && !Track.LastSentEffects.IsEmpty())
			{
				FLanComponentStatusEffectUpdate ClearUpdate;
				ClearUpdate.NetActorId = NetActorId;
				ClearUpdate.ComponentName = ComponentName;
				ClearUpdate.Operation = ELanStatusEffectUpdateOp::ClearAll;
				PendingStatusEffectUpdates.Add(ClearUpdate);
				Track.LastSentEffects.Reset();
				continue;
			}

			FLanComponentStatusEffectUpdate RemoveUpdate;
			RemoveUpdate.NetActorId = NetActorId;
			RemoveUpdate.ComponentName = ComponentName;
			RemoveUpdate.Operation = ELanStatusEffectUpdateOp::Remove;
			for (int32 PrevIdx = 0; PrevIdx < Track.LastSentEffects.Num(); ++PrevIdx)
			{
				const FLanStatusEffectEntry& PrevEntry = Track.LastSentEffects[PrevIdx];
				bool bStillPresent = false;
				for (int32 CurrIdx = 0; CurrIdx < CurrentEffects.Num(); ++CurrIdx)
				{
					if (CurrentEffects[CurrIdx].EffectType == PrevEntry.EffectType &&
						CurrentEffects[CurrIdx].SourceActorId == PrevEntry.SourceActorId)
					{
						bStillPresent = true;
						break;
					}
				}
				if (!bStillPresent)
				{
					RemoveUpdate.Entries.Add(PrevEntry);
				}
			}

			FLanComponentStatusEffectUpdate AddOrUpdate;
			AddOrUpdate.NetActorId = NetActorId;
			AddOrUpdate.ComponentName = ComponentName;
			AddOrUpdate.Operation = ELanStatusEffectUpdateOp::AddOrUpdate;
			for (int32 CurrIdx = 0; CurrIdx < CurrentEffects.Num(); ++CurrIdx)
			{
				const FLanStatusEffectEntry& CurrEntry = CurrentEffects[CurrIdx];
				const FLanStatusEffectEntry* PrevMatch = nullptr;
				for (int32 PrevIdx = 0; PrevIdx < Track.LastSentEffects.Num(); ++PrevIdx)
				{
					if (Track.LastSentEffects[PrevIdx].EffectType == CurrEntry.EffectType &&
						Track.LastSentEffects[PrevIdx].SourceActorId == CurrEntry.SourceActorId)
					{
						PrevMatch = &Track.LastSentEffects[PrevIdx];
						break;
					}
				}
				if (!PrevMatch || NeedsStatusEffectResend(*PrevMatch, CurrEntry))
				{
					AddOrUpdate.Entries.Add(CurrEntry);
				}
			}

			if (!RemoveUpdate.Entries.IsEmpty())
			{
				PendingStatusEffectUpdates.Add(RemoveUpdate);
			}
			if (!AddOrUpdate.Entries.IsEmpty())
			{
				PendingStatusEffectUpdates.Add(AddOrUpdate);
			}
			Track.LastSentEffects = CurrentEffects;
		}
	}
}

void FReplicationManager::CaptureTransforms()
{
	PendingTransformEntries.Reset();

	if (!World || !World->IsNetServer())
	{
		return;
	}

	for (int32 Index = 0; Index < ServerActorOrder.Num(); ++Index)
	{
		const uint32 NetActorId = ServerActorOrder[Index];
		FServerReplicatedEntry* Entry = ServerActors.Find(NetActorId);
		if (!Entry || !Entry->Actor || World->IsPendingDestroy(Entry->Actor))
		{
			continue;
		}

		const FVector CurrentLocation = Entry->Actor->GetActorLocation();
		const FRotator CurrentRotation = Entry->Actor->GetActorRotation();
		const FVector CurrentScale = Entry->Actor->GetActorScale3D();
		const uint32 CurrentOwner = ResolveActorOwnerPlayerId(Entry->Actor);
		const float CurrentPitch = ResolveActorControlPitch(Entry->Actor);

		const bool bLocationDirty = (CurrentLocation - Entry->LastLocation).SizeSquared() > PositionDirtyEpsilonSq;
		const bool bRotationDirty = HasRotatorChanged(CurrentRotation, Entry->LastRotation);
		const bool bScaleDirty = (CurrentScale - Entry->LastScale).SizeSquared() > ScaleDirtyEpsilonSq;
		const bool bOwnerDirty = (CurrentOwner != Entry->LastOwnerPlayerId);
		const bool bPitchDirty = std::fabs(CurrentPitch - Entry->LastControlPitch) > PitchDirtyEpsilon;

		if (!Entry->bHasCapturedState || bLocationDirty || bRotationDirty || bScaleDirty || bOwnerDirty || bPitchDirty)
		{
			Entry->LastLocation = CurrentLocation;
			Entry->LastRotation = CurrentRotation;
			Entry->LastScale = CurrentScale;
			Entry->LastOwnerPlayerId = CurrentOwner;
			Entry->LastControlPitch = CurrentPitch;
			Entry->bHasCapturedState = true;

			FLanActorTransformEntry TransformEntry;
			TransformEntry.NetActorId = NetActorId;
			TransformEntry.OwnerPlayerId = CurrentOwner;
			TransformEntry.Location = CurrentLocation;
			TransformEntry.Rotation = CurrentRotation;
			TransformEntry.Scale = CurrentScale;
			TransformEntry.ControlPitch = CurrentPitch;
			PendingTransformEntries.Add(TransformEntry);
		}
	}

	if (!PendingTransformEntries.IsEmpty())
	{
		++ServerSnapshotSequence;
		if (ServerSnapshotSequence == 0)
		{
			++ServerSnapshotSequence;
		}
		PendingTransformSequence = ServerSnapshotSequence;
	}
}

FString FReplicationManager::MakeComponentTrackKey(uint32 NetActorId, const FString& ComponentName)
{
	return std::to_string(NetActorId) + ":" + ComponentName;
}

FString FReplicationManager::MakeComponentPropertyKey(const FString& ComponentName, const FString& PropertyName)
{
	return ComponentName + "." + PropertyName;
}

void FReplicationManager::BuildClothChunksFromParticles(
	uint32 NetActorId,
	const FString& ComponentName,
	uint32 ConfigVersion,
	uint32 Sequence,
	bool bSnapImmediate,
	const TArray<FVector>& Particles,
	TArray<FLanClothChunk>& OutChunks)
{
	OutChunks.Reset();
	if (Particles.IsEmpty() || NetActorId == LanInvalidActorId || ComponentName.empty())
	{
		return;
	}

	FVector BoundsMin = Particles[0];
	FVector BoundsMax = Particles[0];
	for (int32 Index = 1; Index < Particles.Num(); ++Index)
	{
		const FVector& P = Particles[Index];
		BoundsMin.X = std::min(BoundsMin.X, P.X);
		BoundsMin.Y = std::min(BoundsMin.Y, P.Y);
		BoundsMin.Z = std::min(BoundsMin.Z, P.Z);
		BoundsMax.X = std::max(BoundsMax.X, P.X);
		BoundsMax.Y = std::max(BoundsMax.Y, P.Y);
		BoundsMax.Z = std::max(BoundsMax.Z, P.Z);
	}

	const uint16 TotalCount = static_cast<uint16>(Particles.Num());
	uint16 Cursor = 0;
	while (Cursor < TotalCount)
	{
		const uint16 Remaining = static_cast<uint16>(TotalCount - Cursor);
		const uint16 ChunkCount = std::min(Remaining, LanMaxClothParticlesPerChunk);

		FLanClothChunk Chunk;
		Chunk.NetActorId = NetActorId;
		Chunk.ComponentName = ComponentName;
		Chunk.ConfigVersion = ConfigVersion;
		Chunk.Sequence = Sequence;
		Chunk.TotalParticleCount = TotalCount;
		Chunk.StartIndex = Cursor;
		Chunk.ChunkParticleCount = ChunkCount;
		Chunk.bSnapImmediate = bSnapImmediate;
		Chunk.BoundsMin = BoundsMin;
		Chunk.BoundsMax = BoundsMax;
		Chunk.QuantizedCoords.Reserve(static_cast<int32>(ChunkCount) * 3);

		for (uint16 LocalIdx = 0; LocalIdx < ChunkCount; ++LocalIdx)
		{
			const FVector& P = Particles[static_cast<int32>(Cursor + LocalIdx)];
			Chunk.QuantizedCoords.Add(QuantizeCoordinateToU16(P.X, BoundsMin.X, BoundsMax.X));
			Chunk.QuantizedCoords.Add(QuantizeCoordinateToU16(P.Y, BoundsMin.Y, BoundsMax.Y));
			Chunk.QuantizedCoords.Add(QuantizeCoordinateToU16(P.Z, BoundsMin.Z, BoundsMax.Z));
		}

		OutChunks.Add(std::move(Chunk));
		Cursor = static_cast<uint16>(Cursor + ChunkCount);
	}
}

void FReplicationManager::CaptureAnimationStates(float DeltaTime)
{
	PendingReliableAnimEvents.Reset();
	PendingUnreliableAnimSnapshots.Reset();

	if (!World || !World->IsNetServer())
	{
		return;
	}

	for (int32 Index = 0; Index < ServerActorOrder.Num(); ++Index)
	{
		const uint32 NetActorId = ServerActorOrder[Index];
		const FServerReplicatedEntry* Entry = ServerActors.Find(NetActorId);
		if (!Entry || !Entry->Actor || World->IsPendingDestroy(Entry->Actor))
		{
			continue;
		}

		for (UActorComponent* Component : Entry->Actor->GetComponents())
		{
			USkeletalMeshComponent* SkeletalComp = Cast<USkeletalMeshComponent>(Component);
			if (!SkeletalComp)
			{
				continue;
			}

			FLanAnimState CurrentState;
			CurrentState.NetActorId = NetActorId;
			if (!SkeletalComp->CaptureReplicatedAnimationState(CurrentState))
			{
				continue;
			}

			const FString TrackKey = MakeComponentTrackKey(NetActorId, CurrentState.ComponentName);
			FServerAnimTrackState& Track = ServerAnimTracks.FindOrAdd(TrackKey);
			Track.TimeSinceSnapshot += std::max(DeltaTime, 0.0f);

			const FLanAnimState& Prev = Track.LastState;
			const bool bReliableChange =
				!Track.bHasSent ||
				CurrentState.AnimAssetId != Prev.AnimAssetId ||
				CurrentState.AnimAssetHash != Prev.AnimAssetHash ||
				CurrentState.CurrentStateName != Prev.CurrentStateName ||
				CurrentState.Flags != Prev.Flags ||
				CurrentState.MontagePath != Prev.MontagePath ||
				CurrentState.MontageSlotName != Prev.MontageSlotName ||
				CurrentState.MontageSectionName != Prev.MontageSectionName;

			const bool bContinuousChange =
				std::fabs(CurrentState.GroundSpeed - Prev.GroundSpeed) > AnimSpeedDirtyEpsilon ||
				std::fabs(CurrentState.Direction - Prev.Direction) > AnimAngleDirtyEpsilon ||
				std::fabs(CurrentState.AimPitch - Prev.AimPitch) > AnimAngleDirtyEpsilon ||
				std::fabs(CurrentState.MontagePosition - Prev.MontagePosition) > AnimTimeDirtyEpsilon ||
				std::fabs(CurrentState.SingleNodePosition - Prev.SingleNodePosition) > AnimTimeDirtyEpsilon;

			if (bReliableChange)
			{
				++ServerAnimSequence;
				if (ServerAnimSequence == 0) ++ServerAnimSequence;
				CurrentState.Sequence = ServerAnimSequence;
				Track.LastState = CurrentState;
				Track.TimeSinceSnapshot = 0.0f;
				Track.bHasSent = true;
				PendingReliableAnimEvents.Add(CurrentState);
			}
			else if (bContinuousChange && Track.TimeSinceSnapshot >= AnimSnapshotInterval)
			{
				++ServerAnimSequence;
				if (ServerAnimSequence == 0) ++ServerAnimSequence;
				CurrentState.Sequence = ServerAnimSequence;
				Track.LastState = CurrentState;
				Track.TimeSinceSnapshot = 0.0f;
				PendingUnreliableAnimSnapshots.Add(CurrentState);
			}
		}
	}
}

void FReplicationManager::CaptureClothStates(float DeltaTime)
{
	PendingClothChunks.Reset();

	if (!World || !World->IsNetServer())
	{
		return;
	}

	const float ClampedDt = std::max(DeltaTime, 0.0f);
	for (int32 Index = 0; Index < ServerActorOrder.Num(); ++Index)
	{
		const uint32 NetActorId = ServerActorOrder[Index];
		const FServerReplicatedEntry* Entry = ServerActors.Find(NetActorId);
		if (!Entry || !Entry->Actor || World->IsPendingDestroy(Entry->Actor))
		{
			continue;
		}

		for (UActorComponent* Component : Entry->Actor->GetComponents())
		{
			UClothComponent* ClothComp = Cast<UClothComponent>(Component);
			if (!ClothComp || !ClothComp->bEnableClothSimulation)
			{
				continue;
			}

			TArray<FVector> Particles;
			if (!ClothComp->CaptureReplicatedParticles(Particles) || Particles.IsEmpty())
			{
				continue;
			}

			const uint32 ConfigVersion = ClothComp->GetReplicationConfigVersion();
			const FString TrackKey = MakeComponentTrackKey(NetActorId, ClothComp->GetName());
			FServerClothTrackState& Track = ServerClothTracks.FindOrAdd(TrackKey);
			Track.TimeSinceSend += ClampedDt;

			float MaxDeltaSq = 0.0f;
			const bool bCountOrConfigChanged =
				!Track.bHasSent ||
				Track.LastConfigVersion != ConfigVersion ||
				Track.LastSentParticles.Num() != Particles.Num();

			if (!bCountOrConfigChanged)
			{
				for (int32 PIdx = 0; PIdx < Particles.Num(); ++PIdx)
				{
					const float DeltaSq = (Particles[PIdx] - Track.LastSentParticles[PIdx]).SizeSquared();
					if (DeltaSq > MaxDeltaSq)
					{
						MaxDeltaSq = DeltaSq;
					}
				}
			}

			const bool bSnapImmediate = bCountOrConfigChanged || MaxDeltaSq > ClothTeleportDeltaSq;
			const bool bMoving = bCountOrConfigChanged || MaxDeltaSq > ClothParticleDirtyEpsilonSq;

			bool bShouldSend = false;
			if (bSnapImmediate)
			{
				bShouldSend = true;
			}
			else if (bMoving && Track.TimeSinceSend >= ClothActiveSendInterval)
			{
				bShouldSend = true;
			}
			else if (!bMoving && !Track.bRestingSynced && Track.TimeSinceSend >= ClothIdleSendInterval)
			{
				bShouldSend = true;
			}

			if (!bShouldSend)
			{
				continue;
			}

			++ServerClothSequence;
			if (ServerClothSequence == 0) ++ServerClothSequence;

			TArray<FLanClothChunk> Chunks;
			BuildClothChunksFromParticles(
				NetActorId,
				ClothComp->GetName(),
				ConfigVersion,
				ServerClothSequence,
				bSnapImmediate,
				Particles,
				Chunks);

			for (int32 ChunkIdx = 0; ChunkIdx < Chunks.Num(); ++ChunkIdx)
			{
				PendingClothChunks.Add(std::move(Chunks[ChunkIdx]));
			}

			Track.LastSentParticles = std::move(Particles);
			Track.LastConfigVersion = ConfigVersion;
			Track.TimeSinceSend = 0.0f;
			Track.bHasSent = true;
			Track.bRestingSynced = !bMoving;
		}
	}
}

void FReplicationManager::FlushServerEvents(FLanNetDriver* NetDriver)
{
	if (!NetDriver || !NetDriver->IsListenServer())
	{
		PendingSpawnEvents.Reset();
		PendingDestroyEvents.Reset();
		PendingStopReplicationEvents.Reset();
		PendingTransformEntries.Reset();
		PendingPropertyUpdates.Reset();
		PendingComponentPropertyUpdates.Reset();
		PendingStatusEffectUpdates.Reset();
		PendingReliableAnimEvents.Reset();
		PendingUnreliableAnimSnapshots.Reset();
		PendingClothChunks.Reset();
		return;
	}

	// 복제 중단 이벤트를 생성 이벤트보다 먼저 보내 동일 틱 재등록 시 레벨 액터 재결합을 보장한다
	for (int32 Index = 0; Index < PendingStopReplicationEvents.Num(); ++Index)
	{
		TArray<uint8> StopPacket;
		if (LanProtocol::BuildActorStopReplicationPacket(PendingStopReplicationEvents[Index], StopPacket))
		{
			NetDriver->BroadcastReliable(StopPacket, nullptr);
		}
	}
	PendingStopReplicationEvents.Reset();

	// 생성 이벤트는 신뢰성 패킷으로 전송한다
	for (int32 Index = 0; Index < PendingSpawnEvents.Num(); ++Index)
	{
		TArray<uint8> SpawnPacket;
		if (LanProtocol::BuildActorSpawnPacket(PendingSpawnEvents[Index], SpawnPacket))
		{
			NetDriver->BroadcastReliable(SpawnPacket, nullptr);
		}
	}
	PendingSpawnEvents.Reset();
	for (const FLanActorPropertyUpdate& Update : PendingPropertyUpdates)
	{
		TArray<uint8> PropertyPacket;
		if (LanProtocol::BuildActorPropertyPacket(Update, PropertyPacket)) NetDriver->BroadcastReliable(PropertyPacket, nullptr);
	}
	PendingPropertyUpdates.Reset();
	for (const FLanComponentPropertyUpdate& Update : PendingComponentPropertyUpdates)
	{
		TArray<uint8> CompPropertyPacket;
		if (LanProtocol::BuildComponentPropertyPacket(Update, CompPropertyPacket)) NetDriver->BroadcastReliable(CompPropertyPacket, nullptr);
	}
	PendingComponentPropertyUpdates.Reset();
	for (const FLanComponentStatusEffectUpdate& Update : PendingStatusEffectUpdates)
	{
		TArray<uint8> EffectPacket;
		if (LanProtocol::BuildComponentStatusEffectPacket(Update, EffectPacket)) NetDriver->BroadcastReliable(EffectPacket, nullptr);
	}
	PendingStatusEffectUpdates.Reset();

	// 생성 패킷 뒤, 삭제 패킷 전에 RPC를 보내 같은 틱의 액터 수명 순서를 유지한다
	NetDriver->FlushPendingActorRpcs();

	// 삭제 이벤트는 신뢰성 패킷으로 전송한다
	for (int32 Index = 0; Index < PendingDestroyEvents.Num(); ++Index)
	{
		TArray<uint8> DestroyPacket;
		if (LanProtocol::BuildActorDestroyPacket(PendingDestroyEvents[Index], DestroyPacket))
		{
			NetDriver->BroadcastReliable(DestroyPacket, nullptr);
		}
	}
	PendingDestroyEvents.Reset();

	// 변경된 변환 스냅샷은 순번과 함께 비신뢰성 패킷으로 묶어 전송한다
	int32 Cursor = 0;
	while (Cursor < PendingTransformEntries.Num())
	{
		FLanActorTransformSnapshot Chunk;
		Chunk.SnapshotSequence = PendingTransformSequence;
		const int32 End = std::min(Cursor + LanMaxTransformEntriesPerPacket, PendingTransformEntries.Num());
		for (int32 Index = Cursor; Index < End; ++Index)
		{
			Chunk.Entries.Add(PendingTransformEntries[Index]);
		}

		TArray<uint8> SnapshotPacket;
		if (LanProtocol::BuildActorTransformSnapshotPacket(Chunk, SnapshotPacket))
		{
			NetDriver->BroadcastUnreliable(SnapshotPacket, nullptr);
		}
		Cursor = End;
	}
	PendingTransformEntries.Reset();

	// 애니메이션 상태 전환과 몽타주 이벤트는 신뢰성 패킷으로 전송한다
	for (int32 Index = 0; Index < PendingReliableAnimEvents.Num(); ++Index)
	{
		TArray<uint8> AnimPacket;
		if (LanProtocol::BuildActorAnimPacket(ELanMessageType::ActorAnimEvent, PendingReliableAnimEvents[Index], AnimPacket))
		{
			NetDriver->BroadcastReliable(AnimPacket, nullptr);
		}
	}
	PendingReliableAnimEvents.Reset();

	// 연속 애니메이션 변수 스냅샷은 비신뢰성 패킷으로 전송한다
	for (int32 Index = 0; Index < PendingUnreliableAnimSnapshots.Num(); ++Index)
	{
		TArray<uint8> AnimPacket;
		if (LanProtocol::BuildActorAnimPacket(ELanMessageType::ActorAnimSnapshot, PendingUnreliableAnimSnapshots[Index], AnimPacket))
		{
			NetDriver->BroadcastUnreliable(AnimPacket, nullptr);
		}
	}
	PendingUnreliableAnimSnapshots.Reset();

	// 망토 양자화 청크는 비신뢰성 패킷으로 전송한다
	for (int32 Index = 0; Index < PendingClothChunks.Num(); ++Index)
	{
		TArray<uint8> ClothPacket;
		if (LanProtocol::BuildActorClothChunkPacket(PendingClothChunks[Index], ClothPacket))
		{
			NetDriver->BroadcastUnreliable(ClothPacket, nullptr);
		}
	}
	PendingClothChunks.Reset();
}

void FReplicationManager::SetLocalClientPlayerId(uint32 InPlayerId)
{
	LocalClientPlayerId = InPlayerId;
	if (!World || !World->IsNetClient() || LocalClientPlayerId == LanInvalidPlayerId)
	{
		return;
	}

	// 이미 수신된 복제 액터 중 내 소유 폰이 있으면 즉시 연결한다
	for (auto& Pair : ClientActors)
	{
		FClientReplicatedEntry& Entry = Pair.second;
		if (Entry.Actor)
		{
			ApplyActorOwnershipPresentation(Entry.Actor, Entry.OwnerPlayerId);
		}
	}
}

void FReplicationManager::ApplyInitialStateBegin(uint32 SnapshotSequence)
{
	if (!World || !World->IsNetClient())
	{
		return;
	}

	bReceivingInitialState = true;
	InitialStateReceivedIds.Reset();
	if (SnapshotSequence != 0)
	{
		LastAppliedSnapshotSequence = SnapshotSequence;
		bHasAppliedSnapshot = true;
	}
}

void FReplicationManager::ApplyPropertyUpdate(const FLanActorPropertyUpdate& Update)
{
	if (!World || !World->IsNetClient() || Update.NetActorId == LanInvalidActorId) return;
	FClientReplicatedEntry* Entry = ClientActors.Find(Update.NetActorId);
	if (!Entry || !Entry->Actor || !Entry->Actor->GetClass()) return;
	AActor* Actor = Entry->Actor;
	FProperty* Property = Actor->GetClass()->FindPropertyByName(Update.PropertyName);
	if (!Property || !Property->HasAnyFlags(CPF_Replicated)) return;
	FScriptValue Previous;
	if (!ReadReplicatedValue(Property, Actor, Previous) || SameReplicatedValue(Previous, Update.Value)) return;
	if (!WriteReplicatedValue(Property, Actor, Update.Value)) return;
	if (Property->RepNotifyName.empty()) return;
	const FFunction* RepNotify = Actor->GetClass()->FindFunction(Property->RepNotifyName);
	if (!RepNotify || !RepNotify->ParamTypes.IsEmpty() || RepNotify->HasAnyFlags(FUNC_NetServer | FUNC_NetClient | FUNC_NetMulticast)) return;
	TArray<FScriptValue> Args;
	FScriptValue Result;
	FString Error;
	RepNotify->Invoke(Actor, Args, Result, Error);
}

void FReplicationManager::ApplyComponentPropertyUpdate(const FLanComponentPropertyUpdate& Update)
{
	if (!World || !World->IsNetClient() || Update.NetActorId == LanInvalidActorId ||
		Update.ComponentName.empty() || Update.PropertyName.empty()) return;
	FClientReplicatedEntry* Entry = ClientActors.Find(Update.NetActorId);
	if (!Entry || !Entry->Actor || World->IsPendingDestroy(Entry->Actor)) return;
	UActorComponent* Component = Entry->Actor->FindComponentByName(FName(Update.ComponentName));
	if (!Component || !Component->GetClass()) return;
	FProperty* Property = Component->GetClass()->FindPropertyByName(Update.PropertyName);
	if (!Property || !Property->HasAnyFlags(CPF_Replicated)) return;
	FScriptValue Previous;
	if (!ReadReplicatedValue(Property, Component, Previous) || SameReplicatedValue(Previous, Update.Value)) return;
	if (!WriteReplicatedValue(Property, Component, Update.Value)) return;
	if (Property->RepNotifyName.empty()) return;
	const FFunction* RepNotify = Component->GetClass()->FindFunction(Property->RepNotifyName);
	if (!RepNotify || !RepNotify->ParamTypes.IsEmpty() || RepNotify->HasAnyFlags(FUNC_NetServer | FUNC_NetClient | FUNC_NetMulticast)) return;
	TArray<FScriptValue> Args;
	FScriptValue Result;
	FString Error;
	RepNotify->Invoke(Component, Args, Result, Error);
}

void FReplicationManager::ApplyComponentStatusEffectUpdate(const FLanComponentStatusEffectUpdate& Update)
{
	if (!World || !World->IsNetClient() || Update.NetActorId == LanInvalidActorId || Update.ComponentName.empty()) return;
	FClientReplicatedEntry* Entry = ClientActors.Find(Update.NetActorId);
	if (!Entry || !Entry->Actor || World->IsPendingDestroy(Entry->Actor)) return;
	UActorComponent* Component = Entry->Actor->FindComponentByName(FName(Update.ComponentName));
	UStatusComponent* StatusComp = Cast<UStatusComponent>(Component);
	if (!StatusComp) return;
	StatusComp->ApplyReplicatedStatusEffectUpdate(Update);
}

void FReplicationManager::ApplyInitialStateEnd(uint32 SnapshotSequence)
{
	if (!World || !World->IsNetClient())
	{
		return;
	}

	bReceivingInitialState = false;
	if (SnapshotSequence != 0)
	{
		LastAppliedSnapshotSequence = SnapshotSequence;
		bHasAppliedSnapshot = true;
	}

	// 서버가 복제 대상으로 지정한 맵 액터만 대조하고 비복제 맵 액터는 로드한 그대로 유지한다
	ULevel* Level = World->GetPersistentLevel();
	if (!Level)
	{
		return;
	}

	TArray<AActor*> UnboundActors;
	for (AActor* Actor : Level->GetActors())
	{
		if (!Actor || World->IsPendingDestroy(Actor))
		{
			continue;
		}
		if (!IsReplicableActor(Actor))
		{
			continue;
		}
		if (Actor->GetNetActorId() == LanInvalidActorId || !InitialStateReceivedIds.Contains(Actor->GetNetActorId()))
		{
			UnboundActors.Add(Actor);
		}
	}

	for (int32 Index = 0; Index < UnboundActors.Num(); ++Index)
	{
		World->DestroyUnboundClientMapActor(UnboundActors[Index]);
	}
	InitialStateReceivedIds.Reset();
}

AActor* FReplicationManager::FindUnboundLevelActor(const FString& ActorName, const FString& ClassName) const
{
	if (!World || ActorName.empty())
	{
		return nullptr;
	}

	ULevel* Level = World->GetPersistentLevel();
	if (!Level)
	{
		return nullptr;
	}

	for (AActor* Actor : Level->GetActors())
	{
		if (!Actor || World->IsPendingDestroy(Actor))
		{
			continue;
		}
		if (Actor->GetNetActorId() != LanInvalidActorId)
		{
			continue;
		}
		if (Actor->GetName() == ActorName && Actor->GetClass() && Actor->GetClass()->Name == ClassName)
		{
			return Actor;
		}
	}

	return nullptr;
}

void FReplicationManager::ApplyActorOwnershipPresentation(AActor* Actor, uint32 OwnerPlayerId)
{
	if (!World || !World->IsNetClient() || !Actor)
	{
		return;
	}

	Actor->SetNetOwnerPlayerId(OwnerPlayerId);

	APawn* Pawn = Cast<APawn>(Actor);
	if (!Pawn)
	{
		return;
	}

	const bool bIsOwnedByLocalClient =
		(LocalClientPlayerId != LanInvalidPlayerId && OwnerPlayerId == LocalClientPlayerId);

	if (ADefaultPawn* DefaultPawn = Cast<ADefaultPawn>(Pawn))
	{
		if (UStaticMeshComponent* MeshComp = DefaultPawn->GetStaticMeshComponent())
		{
			// 본인 일인칭 구는 숨기고 다른 플레이어 폰은 화면에 표시한다
			MeshComp->SetHiddenInGame(bIsOwnedByLocalClient);
		}
	}

	if (bIsOwnedByLocalClient)
	{
		World->BindClientOwnedPawn(Pawn);
	}
	if (ASurvivorCharacter* Survivor = Cast<ASurvivorCharacter>(Pawn))
		Survivor->UpdateLocalPresentation(bIsOwnedByLocalClient);
}

void FReplicationManager::ApplyTransformToClientActor(
	AActor* Actor,
	const FVector& Location,
	const FRotator& Rotation,
	const FVector& Scale,
	float ControlPitch) const
{
	if (!Actor)
	{
		return;
	}

	if (USceneComponent* Root = Actor->GetRootComponent())
	{
		Root->SetWorldLocationAndRotation(Location, Rotation, false, ETeleportType::TeleportPhysics);
		Root->SetWorldScale3D(Scale, ETeleportType::TeleportPhysics);
	}

	if (ASurvivorCharacter* Survivor = Cast<ASurvivorCharacter>(Actor))
	{
		if (APlayerController* Controller = Survivor->GetController())
			Controller->ControlRotation = FRotator(ControlPitch, Rotation.Yaw, 0.0f);
	}

	if (ADefaultPawn* DefaultPawn = Cast<ADefaultPawn>(Actor))
	{
		if (UCameraComponent* Camera = DefaultPawn->GetCameraComponent())
		{
			FRotator CameraRot = Camera->GetRelativeRotation();
			CameraRot.Pitch = FMath::Clamp(ControlPitch, -89.0f, 89.0f);
			Camera->SetRelativeRotation(CameraRot);
		}
	}
}

void FReplicationManager::ApplySpawn(const FLanActorSpawnInfo& Info)
{
	if (!World || !World->IsNetClient() || Info.NetActorId == LanInvalidActorId)
	{
		return;
	}

	// 이미 제거된 식별자에 대한 지연 생성 패킷은 무시한다
	if (ClientDestroyedIds.Contains(Info.NetActorId))
	{
		return;
	}

	if (bReceivingInitialState)
	{
		InitialStateReceivedIds.Add(Info.NetActorId);
	}

	// 중복 생성 패킷이면 기존 복제 액터의 상태만 갱신한다
	if (FClientReplicatedEntry* Existing = ClientActors.Find(Info.NetActorId))
	{
		Existing->OwnerPlayerId = Info.OwnerPlayerId;
		Existing->TargetLocation = Info.Location;
		Existing->TargetRotation = Info.Rotation;
		Existing->TargetScale = Info.Scale;
		Existing->TargetControlPitch = Info.ControlPitch;
		ApplyActorOwnershipPresentation(Existing->Actor, Info.OwnerPlayerId);
		return;
	}

	AActor* TargetActor = nullptr;
	if (Info.bFromLevel)
	{
		TargetActor = FindUnboundLevelActor(Info.ActorName, Info.ClassName);
		if (TargetActor)
		{
			TargetActor->SetNetActorId(Info.NetActorId);
			TargetActor->SetNetOwnerPlayerId(Info.OwnerPlayerId);
			TargetActor->SetIsReplicatedClientActor(true);
			TargetActor->SetReplicates(true);
			TargetActor->SetActorEnableCollision(false);
			TargetActor->InitializeReplicatedPresentation();
			TargetActor->RegisterAllActorTickFunctions(false);
		}
	}

	if (!TargetActor)
	{
		TargetActor = World->SpawnReplicatedActor(Info);
	}

	if (!TargetActor)
	{
		KRS_LOG(Warning, "[LanRep] Failed to apply spawn for actor id {} (class {})",
			Info.NetActorId, Info.ClassName);
		return;
	}

	FClientReplicatedEntry Entry;
	Entry.NetActorId = Info.NetActorId;
	Entry.Actor = TargetActor;
	Entry.OwnerPlayerId = Info.OwnerPlayerId;
	Entry.CurrentLocation = Info.Location;
	Entry.CurrentRotation = Info.Rotation;
	Entry.CurrentScale = Info.Scale;
	Entry.CurrentControlPitch = Info.ControlPitch;
	Entry.TargetLocation = Info.Location;
	Entry.TargetRotation = Info.Rotation;
	Entry.TargetScale = Info.Scale;
	Entry.TargetControlPitch = Info.ControlPitch;

	ClientActors.Add(Info.NetActorId, Entry);
	ApplyTransformToClientActor(TargetActor, Info.Location, Info.Rotation, Info.Scale, Info.ControlPitch);
	ApplyActorOwnershipPresentation(TargetActor, Info.OwnerPlayerId);
	ApplyPendingAnimationStatesForActor(Info.NetActorId);
}

void FReplicationManager::ApplyDestroy(uint32 NetActorId)
{
	if (!World || !World->IsNetClient() || NetActorId == LanInvalidActorId)
	{
		return;
	}

	if (ClientDestroyedIds.Contains(NetActorId))
	{
		return;
	}

	ClientDestroyedIds.Add(NetActorId);

	for (int32 Index = PendingClientAnimStates.Num() - 1; Index >= 0; --Index)
	{
		if (PendingClientAnimStates[Index].NetActorId == NetActorId)
		{
			PendingClientAnimStates.RemoveAt(static_cast<uint32>(Index));
		}
	}

	FClientReplicatedEntry* Entry = ClientActors.Find(NetActorId);
	if (!Entry)
	{
		return;
	}

	World->DestroyReplicatedActor(NetActorId);
	ClientActors.Remove(NetActorId);
}

void FReplicationManager::ApplyStopReplication(const FLanActorStopReplication& Info)
{
	if (!World || !World->IsNetClient())
	{
		return;
	}

	// 늦게 접속한 클라이언트가 복제 해제된 맵 배치 액터를 로컬로 남기도록 처리한다
	if (Info.NetActorId == LanInvalidActorId && Info.bFromLevel)
	{
		if (AActor* LevelActor = FindUnboundLevelActor(Info.ActorName, Info.ClassName))
		{
			LevelActor->SetIsReplicatedClientActor(false);
			LevelActor->SetReplicates(false);
		}
		return;
	}

	if (Info.NetActorId == LanInvalidActorId)
	{
		return;
	}

	for (int32 Index = PendingClientAnimStates.Num() - 1; Index >= 0; --Index)
	{
		if (PendingClientAnimStates[Index].NetActorId == Info.NetActorId)
		{
			PendingClientAnimStates.RemoveAt(static_cast<uint32>(Index));
		}
	}

	ClientDestroyedIds.Add(Info.NetActorId);

	FClientReplicatedEntry* Entry = ClientActors.Find(Info.NetActorId);
	if (!Entry)
	{
		return;
	}

	AActor* TargetActor = Entry->Actor;
	const bool bIsLevelActor = Info.bFromLevel || (TargetActor && TargetActor->IsPlacedInLevel());
	if (!bIsLevelActor)
	{
		World->DestroyReplicatedActor(Info.NetActorId);
		ClientActors.Remove(Info.NetActorId);
		return;
	}

	// 맵 배치 액터는 제거하지 않고 복제 연결만 해제해 로컬 레벨 액터로 남긴다
	if (TargetActor)
	{
		if (World->GetPlayerPawn() == TargetActor)
		{
			World->BindClientOwnedPawn(nullptr);
		}
		TargetActor->SetNetActorId(LanInvalidActorId);
		TargetActor->SetNetOwnerPlayerId(LanInvalidPlayerId);
		TargetActor->SetIsReplicatedClientActor(false);
		TargetActor->SetReplicates(false);
	}
	ClientActors.Remove(Info.NetActorId);
}

void FReplicationManager::ApplyTransformSnapshot(const FLanActorTransformSnapshot& Snapshot)
{
	if (!World || !World->IsNetClient())
	{
		return;
	}

	// 오래된 스냅샷 순번은 무시해 역행 적용을 막는다
	if (bHasAppliedSnapshot && Snapshot.SnapshotSequence != 0)
	{
		const int32 SeqDiff = static_cast<int32>(Snapshot.SnapshotSequence - LastAppliedSnapshotSequence);
		if (SeqDiff < 0)
		{
			return;
		}
	}

	if (Snapshot.SnapshotSequence != 0)
	{
		LastAppliedSnapshotSequence = Snapshot.SnapshotSequence;
		bHasAppliedSnapshot = true;
	}

	for (int32 Index = 0; Index < Snapshot.Entries.Num(); ++Index)
	{
		const FLanActorTransformEntry& TransformEntry = Snapshot.Entries[Index];
		if (TransformEntry.NetActorId == LanInvalidActorId ||
			ClientDestroyedIds.Contains(TransformEntry.NetActorId))
		{
			continue;
		}

		FClientReplicatedEntry* ClientEntry = ClientActors.Find(TransformEntry.NetActorId);
		if (!ClientEntry || !ClientEntry->Actor || World->IsPendingDestroy(ClientEntry->Actor))
		{
			continue;
		}

		ClientEntry->TargetLocation = TransformEntry.Location;
		ClientEntry->TargetRotation = TransformEntry.Rotation;
		ClientEntry->TargetScale = TransformEntry.Scale;
		ClientEntry->TargetControlPitch = TransformEntry.ControlPitch;

		if (ClientEntry->OwnerPlayerId != TransformEntry.OwnerPlayerId)
		{
			ClientEntry->OwnerPlayerId = TransformEntry.OwnerPlayerId;
			ApplyActorOwnershipPresentation(ClientEntry->Actor, TransformEntry.OwnerPlayerId);
		}
	}
}

void FReplicationManager::TickPresentation(float DeltaTime)
{
	if (!World || !World->IsNetClient())
	{
		return;
	}

	const float ClampedDt = std::clamp(DeltaTime, 0.0f, 0.1f);
	const float Alpha = ClampedDt > 0.0f
		? std::clamp(1.0f - std::exp(-PresentationInterpSpeed * ClampedDt), 0.0f, 1.0f)
		: 1.0f;

	for (auto& Pair : ClientActors)
	{
		FClientReplicatedEntry& Entry = Pair.second;
		if (!Entry.Actor || World->IsPendingDestroy(Entry.Actor))
		{
			continue;
		}

		const float DistSq = (Entry.TargetLocation - Entry.CurrentLocation).SizeSquared();
		if (DistSq > TeleportSnapDistanceSq)
		{
			Entry.CurrentLocation = Entry.TargetLocation;
			Entry.CurrentRotation = Entry.TargetRotation;
			Entry.CurrentScale = Entry.TargetScale;
			Entry.CurrentControlPitch = Entry.TargetControlPitch;
		}
		else
		{
			Entry.CurrentLocation = Entry.CurrentLocation + (Entry.TargetLocation - Entry.CurrentLocation) * Alpha;
			Entry.CurrentRotation = LerpRotatorDegrees(Entry.CurrentRotation, Entry.TargetRotation, Alpha);
			Entry.CurrentScale = Entry.CurrentScale + (Entry.TargetScale - Entry.CurrentScale) * Alpha;
			Entry.CurrentControlPitch = Entry.CurrentControlPitch + (Entry.TargetControlPitch - Entry.CurrentControlPitch) * Alpha;
		}

		ApplyTransformToClientActor(
			Entry.Actor,
			Entry.CurrentLocation,
			Entry.CurrentRotation,
			Entry.CurrentScale,
			Entry.CurrentControlPitch);
		Entry.Actor->TickReplicatedPresentation(ClampedDt);
	}
}

void FReplicationManager::ApplyPendingAnimationStatesForActor(uint32 NetActorId)
{
	for (int32 Index = PendingClientAnimStates.Num() - 1; Index >= 0; --Index)
	{
		if (PendingClientAnimStates[Index].NetActorId != NetActorId)
		{
			continue;
		}
		const FLanAnimState State = PendingClientAnimStates[Index];
		PendingClientAnimStates.RemoveAt(static_cast<uint32>(Index));
		ApplyAnimationState(State, true);
	}
}

void FReplicationManager::ApplyAnimationState(const FLanAnimState& State, bool bReliableEvent)
{
	if (!World || !World->IsNetClient() || State.NetActorId == LanInvalidActorId)
	{
		return;
	}

	if (ClientDestroyedIds.Contains(State.NetActorId))
	{
		return;
	}

	const FString TrackKey = MakeComponentTrackKey(State.NetActorId, State.ComponentName);
	if (const uint32* LastSeq = ClientAnimAppliedSequences.Find(TrackKey))
	{
		if (State.Sequence != 0 && !bReliableEvent)
		{
			const int32 SeqDiff = static_cast<int32>(State.Sequence - *LastSeq);
			if (SeqDiff < 0)
			{
				return;
			}
		}
	}

	FClientReplicatedEntry* Entry = ClientActors.Find(State.NetActorId);
	if (!Entry || !Entry->Actor || World->IsPendingDestroy(Entry->Actor))
	{
		// 액터 생성보다 먼저 도착한 애니메이션 상태는 버퍼링 후 생성 직후 적용한다
		for (int32 Index = 0; Index < PendingClientAnimStates.Num(); ++Index)
		{
			if (PendingClientAnimStates[Index].NetActorId == State.NetActorId &&
				PendingClientAnimStates[Index].ComponentName == State.ComponentName)
			{
				PendingClientAnimStates[Index] = State;
				return;
			}
		}
		PendingClientAnimStates.Add(State);
		return;
	}

	USkeletalMeshComponent* SkeletalComp = FindSkeletalMeshComponentByName(Entry->Actor, State.ComponentName);
	if (!SkeletalComp)
	{
		return;
	}

	if (State.Sequence != 0)
	{
		ClientAnimAppliedSequences.Add(TrackKey, State.Sequence);
	}
	SkeletalComp->ApplyReplicatedAnimationState(State);
}

void FReplicationManager::ApplyClothChunk(const FLanClothChunk& Chunk)
{
	if (!World || !World->IsNetClient() || Chunk.NetActorId == LanInvalidActorId)
	{
		return;
	}

	if (ClientDestroyedIds.Contains(Chunk.NetActorId))
	{
		return;
	}

	FClientReplicatedEntry* Entry = ClientActors.Find(Chunk.NetActorId);
	if (!Entry || !Entry->Actor || World->IsPendingDestroy(Entry->Actor))
	{
		return;
	}

	UClothComponent* ClothComp = FindClothComponentByName(Entry->Actor, Chunk.ComponentName);
	if (!ClothComp)
	{
		return;
	}

	ClothComp->ReceiveReplicatedClothChunk(Chunk);
}

void FReplicationManager::TickReplicatedAnimations(float DeltaTime)
{
	if (!World || !World->IsNetClient())
	{
		return;
	}

	for (auto& Pair : ClientActors)
	{
		FClientReplicatedEntry& Entry = Pair.second;
		if (!Entry.Actor || World->IsPendingDestroy(Entry.Actor))
		{
			continue;
		}

		for (UActorComponent* Component : Entry.Actor->GetComponents())
		{
			if (USkeletalMeshComponent* SkeletalComp = Cast<USkeletalMeshComponent>(Component))
			{
				SkeletalComp->TickReplicatedAnimation(DeltaTime);
			}
		}
	}
}

void FReplicationManager::TickReplicatedCloths(float DeltaTime)
{
	if (!World || !World->IsNetClient())
	{
		return;
	}

	for (auto& Pair : ClientActors)
	{
		FClientReplicatedEntry& Entry = Pair.second;
		if (!Entry.Actor || World->IsPendingDestroy(Entry.Actor))
		{
			continue;
		}

		for (UActorComponent* Component : Entry.Actor->GetComponents())
		{
			if (UClothComponent* ClothComp = Cast<UClothComponent>(Component))
			{
				ClothComp->TickReplicatedPresentation(DeltaTime);
			}
		}
	}
}

AActor* FReplicationManager::FindActorByNetId(uint32 NetActorId) const
{
	if (NetActorId == LanInvalidActorId)
	{
		return nullptr;
	}

	if (World && World->IsNetClient())
	{
		const FClientReplicatedEntry* Entry = ClientActors.Find(NetActorId);
		return Entry ? Entry->Actor : nullptr;
	}

	const FServerReplicatedEntry* Entry = ServerActors.Find(NetActorId);
	return Entry ? Entry->Actor : nullptr;
}

void FReplicationManager::OnActorRemovedFromWorld(AActor* Actor)
{
	if (!Actor || Actor->GetNetActorId() == LanInvalidActorId)
	{
		return;
	}

	const uint32 NetActorId = Actor->GetNetActorId();
	if (World && World->IsNetClient())
	{
		ClientActors.Remove(NetActorId);
	}
	else
	{
		ServerActors.Remove(NetActorId);
		for (int32 Index = ServerActorOrder.Num() - 1; Index >= 0; --Index)
		{
			if (ServerActorOrder[Index] == NetActorId)
			{
				ServerActorOrder.RemoveAt(static_cast<uint32>(Index));
				break;
			}
		}
	}
}

void FReplicationManager::Clear()
{
	NextNetActorId = 1;
	ServerSnapshotSequence = 0;
	ServerAnimSequence = 0;
	ServerClothSequence = 0;
	ServerActors.Reset();
	ServerActorOrder.Empty();
	ServerDestroyedIds.Reset();
	PendingSpawnEvents.Empty();
	PendingDestroyEvents.Empty();
	PendingStopReplicationEvents.Empty();
	ServerDetachedLevelActors.Empty();
	PendingTransformEntries.Empty();
	PendingPropertyUpdates.Empty();
	PendingComponentPropertyUpdates.Empty();
	PendingStatusEffectUpdates.Empty();
	PendingTransformSequence = 0;
	ServerAnimTracks.Reset();
	ServerClothTracks.Reset();
	ServerStatusEffectTracks.Reset();
	PendingReliableAnimEvents.Empty();
	PendingUnreliableAnimSnapshots.Empty();
	PendingClothChunks.Empty();

	LocalClientPlayerId = LanInvalidPlayerId;
	LastAppliedSnapshotSequence = 0;
	bHasAppliedSnapshot = false;
	bReceivingInitialState = false;
	ClientActors.Reset();
	ClientDestroyedIds.Reset();
	InitialStateReceivedIds.Reset();
	ClientAnimAppliedSequences.Reset();
	PendingClientAnimStates.Empty();
}

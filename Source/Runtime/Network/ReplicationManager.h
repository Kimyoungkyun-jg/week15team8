#pragma once

#include "Core/Types.h"
#include "Containers/Array.h"
#include "Containers/Map.h"
#include "Containers/Set.h"
#include "Network/LanProtocol.h"

class UWorld;
class AActor;
class FLanNetConnection;
class FLanNetDriver;

// 서버 권한 액터 복제 상태와 클라이언트 표현 보간을 관리한다
class FReplicationManager
{
public:
	explicit FReplicationManager(UWorld* InWorld);
	~FReplicationManager() = default;

	static bool IsReplicableActor(const AActor* Actor);

	// 서버 전용 경로
	uint32 RegisterActor(AActor* Actor, bool bFromLevel = false);
	void StopReplicatingActor(AActor* Actor);
	void BuildInitialState(FLanNetConnection* Connection);
	void QueueSpawn(AActor* Actor);
	void QueueDestroy(uint32 NetActorId);
	void CaptureTransforms();
	void CaptureReplicatedProperties();
	void CaptureReplicatedComponentProperties();
	void CaptureStatusEffectStates();
	void CaptureAnimationStates(float DeltaTime);
	void CaptureClothStates(float DeltaTime);
	void FlushServerEvents(FLanNetDriver* NetDriver);

	// 클라이언트 전용 경로
	void SetLocalClientPlayerId(uint32 InPlayerId);
	uint32 GetLocalClientPlayerId() const { return LocalClientPlayerId; }
	void ApplyInitialStateBegin(uint32 SnapshotSequence);
	void ApplyInitialStateEnd(uint32 SnapshotSequence);
	void ApplySpawn(const FLanActorSpawnInfo& Info);
	void ApplyDestroy(uint32 NetActorId);
	void ApplyStopReplication(const FLanActorStopReplication& Info);
	void ApplyTransformSnapshot(const FLanActorTransformSnapshot& Snapshot);
	void ApplyPropertyUpdate(const FLanActorPropertyUpdate& Update);
	void ApplyComponentPropertyUpdate(const FLanComponentPropertyUpdate& Update);
	void ApplyComponentStatusEffectUpdate(const FLanComponentStatusEffectUpdate& Update);
	void ApplyAnimationState(const FLanAnimState& State, bool bReliableEvent);
	void ApplyClothChunk(const FLanClothChunk& Chunk);
	void TickPresentation(float DeltaTime);
	void TickReplicatedAnimations(float DeltaTime);
	void TickReplicatedCloths(float DeltaTime);

	AActor* FindActorByNetId(uint32 NetActorId) const;
	void OnActorRemovedFromWorld(AActor* Actor);
	void Clear();

private:
	struct FServerReplicatedEntry
	{
		uint32 NetActorId = LanInvalidActorId;
		AActor* Actor = nullptr;
		bool bFromLevel = false;
		uint32 LastOwnerPlayerId = LanInvalidPlayerId;
		FVector LastLocation = FVector(0.0f, 0.0f, 0.0f);
		FRotator LastRotation = FRotator(0.0f, 0.0f, 0.0f);
		FVector LastScale = FVector(1.0f, 1.0f, 1.0f);
		float LastControlPitch = 0.0f;
		bool bHasCapturedState = false;
		TMap<FString, FScriptValue> LastReplicatedProperties;
		TMap<FString, FScriptValue> LastReplicatedComponentProperties;
	};

	struct FClientReplicatedEntry
	{
		uint32 NetActorId = LanInvalidActorId;
		AActor* Actor = nullptr;
		uint32 OwnerPlayerId = LanInvalidPlayerId;
		FVector CurrentLocation = FVector(0.0f, 0.0f, 0.0f);
		FRotator CurrentRotation = FRotator(0.0f, 0.0f, 0.0f);
		FVector CurrentScale = FVector(1.0f, 1.0f, 1.0f);
		float CurrentControlPitch = 0.0f;
		FVector TargetLocation = FVector(0.0f, 0.0f, 0.0f);
		FRotator TargetRotation = FRotator(0.0f, 0.0f, 0.0f);
		FVector TargetScale = FVector(1.0f, 1.0f, 1.0f);
		float TargetControlPitch = 0.0f;
	};

	struct FServerAnimTrackState
	{
		FLanAnimState LastState;
		float TimeSinceSnapshot = 0.0f;
		bool bHasSent = false;
	};

	struct FServerClothTrackState
	{
		TArray<FVector> LastSentParticles;
		float TimeSinceSend = 0.0f;
		uint32 LastConfigVersion = 0;
		bool bHasSent = false;
		bool bRestingSynced = false;
	};

	struct FServerStatusEffectTrackState
	{
		TArray<FLanStatusEffectEntry> LastSentEffects;
		bool bHasSent = false;
	};

	static FString MakeComponentTrackKey(uint32 NetActorId, const FString& ComponentName);
	static FString MakeComponentPropertyKey(const FString& ComponentName, const FString& PropertyName);
	static void BuildClothChunksFromParticles(
		uint32 NetActorId,
		const FString& ComponentName,
		uint32 ConfigVersion,
		uint32 Sequence,
		bool bSnapImmediate,
		const TArray<FVector>& Particles,
		TArray<FLanClothChunk>& OutChunks);
	void ApplyPendingAnimationStatesForActor(uint32 NetActorId);

	bool BuildSpawnInfo(const FServerReplicatedEntry& Entry, FLanActorSpawnInfo& OutInfo) const;
	uint32 ResolveActorOwnerPlayerId(const AActor* Actor) const;
	float ResolveActorControlPitch(const AActor* Actor) const;
	AActor* FindUnboundLevelActor(const FString& ActorName, const FString& ClassName) const;
	void ApplyActorOwnershipPresentation(AActor* Actor, uint32 OwnerPlayerId);
	void ApplyTransformToClientActor(
		AActor* Actor,
		const FVector& Location,
		const FRotator& Rotation,
		const FVector& Scale,
		float ControlPitch) const;

	UWorld* World = nullptr;

	// 서버 상태
	uint32 NextNetActorId = 1;
	uint32 ServerSnapshotSequence = 0;
	uint32 ServerAnimSequence = 0;
	uint32 ServerClothSequence = 0;
	TMap<uint32, FServerReplicatedEntry> ServerActors;
	TArray<uint32> ServerActorOrder;
	TSet<uint32> ServerDestroyedIds;
	TArray<FLanActorSpawnInfo> PendingSpawnEvents;
	TArray<uint32> PendingDestroyEvents;
	TArray<FLanActorStopReplication> PendingStopReplicationEvents;
	TArray<FLanActorStopReplication> ServerDetachedLevelActors;
	TArray<FLanActorTransformEntry> PendingTransformEntries;
	TArray<FLanActorPropertyUpdate> PendingPropertyUpdates;
	TArray<FLanComponentPropertyUpdate> PendingComponentPropertyUpdates;
	TArray<FLanComponentStatusEffectUpdate> PendingStatusEffectUpdates;
	uint32 PendingTransformSequence = 0;
	TMap<FString, FServerAnimTrackState> ServerAnimTracks;
	TMap<FString, FServerClothTrackState> ServerClothTracks;
	TMap<FString, FServerStatusEffectTrackState> ServerStatusEffectTracks;
	TArray<FLanAnimState> PendingReliableAnimEvents;
	TArray<FLanAnimState> PendingUnreliableAnimSnapshots;
	TArray<FLanClothChunk> PendingClothChunks;

	// 클라이언트 상태
	uint32 LocalClientPlayerId = LanInvalidPlayerId;
	uint32 LastAppliedSnapshotSequence = 0;
	bool bHasAppliedSnapshot = false;
	bool bReceivingInitialState = false;
	TMap<uint32, FClientReplicatedEntry> ClientActors;
	TSet<uint32> ClientDestroyedIds;
	TSet<uint32> InitialStateReceivedIds;
	TMap<FString, uint32> ClientAnimAppliedSequences;
	TArray<FLanAnimState> PendingClientAnimStates;
};

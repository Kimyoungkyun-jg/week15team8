#pragma once

#include "Core/Types.h"
#include "Core/EngineString.h"
#include "Containers/Array.h"
#include "Game/EscapeAugment.h"
#include "Game/GameTypes.h"
#include "Math/Vector.h"
#include "Math/Rotator.h"
#include "UObject/Function.h"

// LAN 프로토콜 상수
inline constexpr uint16 LanProtocolVersion = 16;
inline constexpr uint32 LanPacketHeaderSize = 16;
inline constexpr uint32 LanMaxPacketPayloadSize = 4096;
inline constexpr uint16 LanMaxStringLength = 512;
inline constexpr uint32 LanInvalidPlayerId = 0xFFFFFFFFu;
inline constexpr uint32 LanInvalidActorId = 0u;
inline constexpr uint16 LanDefaultServerPort = 7777;
inline constexpr uint8 LanChannelReliable = 0;
inline constexpr uint8 LanChannelUnreliable = 1;
inline constexpr size_t LanChannelCount = 2;
inline constexpr int32 LanMaxTotalPlayers = 4;
inline constexpr int32 LanMaxRemotePeers = 3;
inline constexpr int32 LanMaxTransformEntriesPerPacket = 64;
inline constexpr uint16 LanMaxClothParticlesPerChunk = 96;

enum class ELanMessageType : uint8
{
	None = 0,
	LoginRequest = 1,
	LoginAccept = 2,
	LoginReject = 3,
	PlayerInput = 4,
	InitialStateBegin = 5,
	InitialStateEnd = 6,
	ActorSpawn = 7,
	ActorDestroy = 8,
	ActorTransformSnapshot = 9,
	ActorAnimEvent = 10,
	ActorAnimSnapshot = 11,
	ActorClothChunk = 12,
	ActorStopReplication = 13,
	ActorRpc = 14,
	ActorProperty = 15,
	ComponentProperty = 16,
	ComponentStatusEffects = 17,
	RagdollPose = 18,
	EscapeState = 19,
	EscapeEffect = 20,
	ClientWorldReady = 21,
};

struct FLanActorRpc
{
	uint32 NetActorId = LanInvalidActorId;
	FString FunctionName;
	TArray<FScriptValue> Args;
};

struct FLanActorPropertyUpdate
{
	uint32 NetActorId = LanInvalidActorId;
	FString PropertyName;
	FScriptValue Value;
};

struct FLanComponentPropertyUpdate
{
	uint32 NetActorId = LanInvalidActorId;
	FString ComponentName;
	FString PropertyName;
	FScriptValue Value;
};

enum class ELanStatusEffectUpdateOp : uint8
{
	FullSnapshot = 0,
	AddOrUpdate = 1,
	Remove = 2,
	ClearAll = 3,
};

struct FLanStatusEffectEntry
{
	uint8 EffectType = 0;
	uint32 SourceActorId = 0;
	float Duration = 0.0f;
	float RemainingTime = 0.0f;
	int32 DamagePerTick = 0;
	float TickInterval = 0.0f;
	float DamageMultiplier = 1.0f;
	uint8 Restrictions = 0;
};

struct FLanComponentStatusEffectUpdate
{
	uint32 NetActorId = LanInvalidActorId;
	FString ComponentName;
	ELanStatusEffectUpdateOp Operation = ELanStatusEffectUpdateOp::FullSnapshot;
	TArray<FLanStatusEffectEntry> Entries;
};

enum class ELanAnimStateFlags : uint8
{
	None = 0,
	IsFalling = 1 << 0,
	IsAiming = 1 << 1,
	IsAttacking = 1 << 2,
	IsHit = 1 << 3,
	IsDead = 1 << 4,
	SingleNodePlaying = 1 << 5,
	MontagePlaying = 1 << 6,
	MontagePaused = 1 << 7,
};
DEFINE_ENUM_OPERATORS(ELanAnimStateFlags)

enum class ELanLoginRejectReason : uint8
{
	None = 0,
	ServerFull = 1,
	VersionMismatch = 2,
	MapMismatch = 3,
	InvalidRequest = 4,
	NotListening = 5,
};

struct FLanPacketHeader
{
	uint16 ProtocolVersion = LanProtocolVersion;
	ELanMessageType MessageType = ELanMessageType::None;
	uint8 Reserved = 0;
	uint32 PayloadLength = 0;
	uint32 PlayerId = LanInvalidPlayerId;
	uint32 InputSequence = 0;
};

struct FLanLoginRequest
{
	uint16 ProtocolVersion = LanProtocolVersion;
	FString MapId;
	FString PlayerName;
};

struct FLanLoginResult
{
	bool bApproved = false;
	ELanLoginRejectReason Reason = ELanLoginRejectReason::None;
	FString ReasonText;
};

// 누름·놓음 순서를 보존하는 생존자 조작 명령
enum class ELanSurvivorAction : uint8
{
	PrimaryOn, PrimaryOff, SecondaryOn, SecondaryOff, AimOn, AimOff,
	InteractOn, InteractOff, CrouchOn, CrouchOff, JumpOn, JumpOff,
	Reload, LastSlot, Slot1, Slot2, Slot3, Slot4, Slot5, WheelNext, WheelPrev,
	SpawnZombie, ToggleZombieFreeze,
	SpawnSmoker, SpawnHunter, SpawnSpitter, SpawnCharger, SpawnTank,
	SelectNick, SelectCoach, SelectRochelle, SelectEllis,
	SpawnAugmentPickup,
	// 부여 명령은 None을 제외한 증강 ID 순서대로 한 바이트에 담는다.
	GrantAugmentFirst,
	ToggleFlashlight = GrantAugmentFirst + static_cast<int32>(EEscapeAugment::Count) - 1,
	// 개발자 모드: 나를 노리는 특수 좀비 제거, 무기 지급(EItemId 순서), 맵 이동, 피날레 무전 10초 남기기
	KillTargetingSpecials,
	GiveWeaponFirst,
	GiveWeaponLast = GiveWeaponFirst + static_cast<int32>(EItemId::Machete) - static_cast<int32>(EItemId::Pistol),
	TravelL4DCity,
	TravelL4DCity2,
	SetFinaleRadioTenSeconds,
	// 개발자 모드 치트: 체력 최대 회복, 빈사·사망에서 즉시 부활
	CheatHeal,
	CheatRevive,
	SpawnJockey,
	Count
};
inline constexpr int32 LanMaxSurvivorActions = 32;

struct FLanPlayerInputCommand
{
	uint32 PlayerId = LanInvalidPlayerId;
	uint32 InputSequence = 0;
	float Forward = 0.0f;
	float Right = 0.0f;
	float Up = 0.0f;
	float YawDelta = 0.0f;
	float PitchDelta = 0.0f;
	float DeltaTime = 0.0f;
	TArray<ELanSurvivorAction> SurvivorActions;
};

struct FLanActorSpawnInfo
{
	uint32 NetActorId = LanInvalidActorId;
	uint32 OwnerPlayerId = LanInvalidPlayerId;
	bool bFromLevel = false;
	FString ClassName;
	FString ActorName;
	FVector Location = FVector(0.0f, 0.0f, 0.0f);
	FRotator Rotation = FRotator(0.0f, 0.0f, 0.0f);
	FVector Scale = FVector(1.0f, 1.0f, 1.0f);
	float ControlPitch = 0.0f;
};

struct FLanActorStopReplication
{
	uint32 NetActorId = LanInvalidActorId;
	bool bFromLevel = false;
	FString ClassName;
	FString ActorName;
};

struct FLanActorTransformEntry
{
	uint32 NetActorId = LanInvalidActorId;
	uint32 OwnerPlayerId = LanInvalidPlayerId;
	FVector Location = FVector(0.0f, 0.0f, 0.0f);
	FRotator Rotation = FRotator(0.0f, 0.0f, 0.0f);
	FVector Scale = FVector(1.0f, 1.0f, 1.0f);
	float ControlPitch = 0.0f;
};

struct FLanActorTransformSnapshot
{
	uint32 SnapshotSequence = 0;
	TArray<FLanActorTransformEntry> Entries;
};

struct FLanAnimState
{
	uint32 NetActorId = LanInvalidActorId;
	FString ComponentName;
	FString AnimAssetId;
	uint32 AnimAssetHash = 0;
	float GroundSpeed = 0.0f;
	float Direction = 0.0f;
	float AimPitch = 0.0f;
	ELanAnimStateFlags Flags = ELanAnimStateFlags::None;
	FString CurrentStateName;
	FString MontagePath;
	FString MontageSlotName;
	FString MontageSectionName;
	float MontagePosition = 0.0f;
	float MontagePlayRate = 1.0f;
	float SingleNodePosition = 0.0f;
	float SingleNodePlayRate = 1.0f;
	uint32 Sequence = 0;
};

struct FLanClothChunk
{
	uint32 NetActorId = LanInvalidActorId;
	FString ComponentName;
	uint32 ConfigVersion = 0;
	uint32 Sequence = 0;
	uint16 TotalParticleCount = 0;
	uint16 StartIndex = 0;
	uint16 ChunkParticleCount = 0;
	bool bSnapImmediate = false;
	FVector BoundsMin = FVector(0.0f, 0.0f, 0.0f);
	FVector BoundsMax = FVector(0.0f, 0.0f, 0.0f);
	TArray<uint16> QuantizedCoords;
};

// 필드 단위 리틀엔디안 패킷 쓰기 버퍼
class FLanPacketWriter
{
public:
	void Reset();
	void WriteUInt8(uint8 Value);
	void WriteUInt16(uint16 Value);
	void WriteUInt32(uint32 Value);
	void WriteFloat(float Value);
	void WriteVector(const FVector& Value);
	void WriteRotator(const FRotator& Value);
	bool WriteString(const FString& Value);

	const TArray<uint8>& GetBytes() const { return Buffer; }
	TArray<uint8>& GetMutableBytes() { return Buffer; }
	bool HasError() const { return bHasError; }

private:
	TArray<uint8> Buffer;
	bool bHasError = false;
};

// 필드 단위 리틀엔디안 패킷 읽기 뷰
class FLanPacketReader
{
public:
	FLanPacketReader(const uint8* InData, size_t InSize);

	bool ReadUInt8(uint8& OutValue);
	bool ReadUInt16(uint16& OutValue);
	bool ReadUInt32(uint32& OutValue);
	bool ReadFloat(float& OutValue);
	bool ReadVector(FVector& OutValue);
	bool ReadRotator(FRotator& OutValue);
	bool ReadString(FString& OutValue);

	size_t GetRemainingBytes() const;
	bool IsAtEnd() const;
	bool HasError() const { return bHasError; }

private:
	const uint8* Data = nullptr;
	size_t Size = 0;
	size_t Offset = 0;
	bool bHasError = false;
};

namespace LanProtocol
{
	FString NormalizeMapIdentifier(const FString& RawMapPath);

	void WritePacketHeader(FLanPacketWriter& Writer, const FLanPacketHeader& Header);
	bool ReadPacketHeader(FLanPacketReader& Reader, FLanPacketHeader& OutHeader);
	bool FinalizePacket(
		ELanMessageType MessageType,
		uint32 PlayerId,
		uint32 InputSequence,
		const TArray<uint8>& Payload,
		TArray<uint8>& OutPacket);

	bool BuildLoginRequestPacket(const FLanLoginRequest& Request, TArray<uint8>& OutPacket);
	bool ParseLoginRequestPayload(FLanPacketReader& Reader, const FLanPacketHeader& Header, FLanLoginRequest& OutRequest);

	bool BuildLoginAcceptPacket(uint32 AssignedPlayerId, const FString& MapId, TArray<uint8>& OutPacket);
	bool ParseLoginAcceptPayload(FLanPacketReader& Reader, const FLanPacketHeader& Header, uint32& OutAssignedPlayerId, FString& OutMapId);

	bool BuildLoginRejectPacket(const FLanLoginResult& Result, TArray<uint8>& OutPacket);
	bool ParseLoginRejectPayload(FLanPacketReader& Reader, FLanLoginResult& OutResult);

	bool BuildPlayerInputPacket(const FLanPlayerInputCommand& Command, TArray<uint8>& OutPacket);
	bool ParsePlayerInputPayload(FLanPacketReader& Reader, const FLanPacketHeader& Header, FLanPlayerInputCommand& OutCommand);

	bool BuildInitialStateMarkerPacket(ELanMessageType MarkerType, uint32 SnapshotSequence, TArray<uint8>& OutPacket);
	bool ParseInitialStateMarkerPayload(FLanPacketReader& Reader, const FLanPacketHeader& Header, uint32& OutSnapshotSequence);

	bool BuildActorSpawnPacket(const FLanActorSpawnInfo& Info, TArray<uint8>& OutPacket);
	bool ParseActorSpawnPayload(FLanPacketReader& Reader, FLanActorSpawnInfo& OutInfo);

	bool BuildActorDestroyPacket(uint32 NetActorId, TArray<uint8>& OutPacket);
	bool ParseActorDestroyPayload(FLanPacketReader& Reader, uint32& OutNetActorId);

	bool BuildActorStopReplicationPacket(const FLanActorStopReplication& Info, TArray<uint8>& OutPacket);
	bool ParseActorStopReplicationPayload(FLanPacketReader& Reader, FLanActorStopReplication& OutInfo);
	bool BuildActorRpcPacket(const FLanActorRpc& Rpc, TArray<uint8>& OutPacket);
	bool ParseActorRpcPayload(FLanPacketReader& Reader, FLanActorRpc& OutRpc);
	bool BuildActorPropertyPacket(const FLanActorPropertyUpdate& Update, TArray<uint8>& OutPacket);
	bool ParseActorPropertyPayload(FLanPacketReader& Reader, FLanActorPropertyUpdate& OutUpdate);
	bool BuildComponentPropertyPacket(const FLanComponentPropertyUpdate& Update, TArray<uint8>& OutPacket);
	bool ParseComponentPropertyPayload(FLanPacketReader& Reader, FLanComponentPropertyUpdate& OutUpdate);
	bool BuildComponentStatusEffectPacket(const FLanComponentStatusEffectUpdate& Update, TArray<uint8>& OutPacket);
	bool ParseComponentStatusEffectPayload(FLanPacketReader& Reader, FLanComponentStatusEffectUpdate& OutUpdate);

	bool BuildActorTransformSnapshotPacket(const FLanActorTransformSnapshot& Snapshot, TArray<uint8>& OutPacket);
	bool ParseActorTransformSnapshotPayload(FLanPacketReader& Reader, const FLanPacketHeader& Header, FLanActorTransformSnapshot& OutSnapshot);

	uint32 HashStringIdentifier(const FString& Text);

	bool BuildActorAnimPacket(ELanMessageType MessageType, const FLanAnimState& State, TArray<uint8>& OutPacket);
	bool ParseActorAnimPayload(FLanPacketReader& Reader, const FLanPacketHeader& Header, FLanAnimState& OutState);

	bool BuildActorClothChunkPacket(const FLanClothChunk& Chunk, TArray<uint8>& OutPacket);
	bool ParseActorClothChunkPayload(FLanPacketReader& Reader, const FLanPacketHeader& Header, FLanClothChunk& OutChunk);

	bool BuildClientWorldReadyPacket(uint32 PlayerId, const FString& MapId, TArray<uint8>& OutPacket);
	bool ParseClientWorldReadyPayload(FLanPacketReader& Reader, const FLanPacketHeader& Header, uint32& OutPlayerId, FString& OutMapId);
}

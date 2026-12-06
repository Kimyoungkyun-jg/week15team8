#include "EnginePCH.h"
#include "Network/LanProtocol.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

namespace
{
	bool IsFiniteVector(const FVector& V)
	{
		return std::isfinite(V.X) && std::isfinite(V.Y) && std::isfinite(V.Z);
	}

	bool IsFiniteRotator(const FRotator& R)
	{
		return std::isfinite(R.Pitch) && std::isfinite(R.Yaw) && std::isfinite(R.Roll);
	}
}

void FLanPacketWriter::Reset()
{
	Buffer.Reset();
	bHasError = false;
}

void FLanPacketWriter::WriteUInt8(uint8 Value)
{
	Buffer.Add(Value);
}

void FLanPacketWriter::WriteUInt16(uint16 Value)
{
	Buffer.Add(static_cast<uint8>(Value & 0xFFu));
	Buffer.Add(static_cast<uint8>((Value >> 8) & 0xFFu));
}

void FLanPacketWriter::WriteUInt32(uint32 Value)
{
	Buffer.Add(static_cast<uint8>(Value & 0xFFu));
	Buffer.Add(static_cast<uint8>((Value >> 8) & 0xFFu));
	Buffer.Add(static_cast<uint8>((Value >> 16) & 0xFFu));
	Buffer.Add(static_cast<uint8>((Value >> 24) & 0xFFu));
}

void FLanPacketWriter::WriteFloat(float Value)
{
	uint32 Bits = 0;
	std::memcpy(&Bits, &Value, sizeof(uint32));
	WriteUInt32(Bits);
}

void FLanPacketWriter::WriteVector(const FVector& Value)
{
	WriteFloat(Value.X);
	WriteFloat(Value.Y);
	WriteFloat(Value.Z);
}

void FLanPacketWriter::WriteRotator(const FRotator& Value)
{
	WriteFloat(Value.Pitch);
	WriteFloat(Value.Yaw);
	WriteFloat(Value.Roll);
}

bool FLanPacketWriter::WriteString(const FString& Value)
{
	if (Value.size() > static_cast<size_t>(LanMaxStringLength))
	{
		bHasError = true;
		return false;
	}

	const uint16 Length = static_cast<uint16>(Value.size());
	WriteUInt16(Length);
	for (size_t Index = 0; Index < Value.size(); ++Index)
	{
		WriteUInt8(static_cast<uint8>(Value[Index]));
	}
	return true;
}

FLanPacketReader::FLanPacketReader(const uint8* InData, size_t InSize)
	: Data(InData)
	, Size(InSize)
	, Offset(0)
	, bHasError(InData == nullptr && InSize > 0)
{
}

bool FLanPacketReader::ReadUInt8(uint8& OutValue)
{
	if (bHasError || !Data || GetRemainingBytes() < 1)
	{
		bHasError = true;
		return false;
	}

	OutValue = Data[Offset];
	Offset += 1;
	return true;
}

bool FLanPacketReader::ReadUInt16(uint16& OutValue)
{
	if (bHasError || !Data || GetRemainingBytes() < 2)
	{
		bHasError = true;
		return false;
	}

	OutValue = static_cast<uint16>(
		static_cast<uint16>(Data[Offset]) |
		(static_cast<uint16>(Data[Offset + 1]) << 8));
	Offset += 2;
	return true;
}

bool FLanPacketReader::ReadUInt32(uint32& OutValue)
{
	if (bHasError || !Data || GetRemainingBytes() < 4)
	{
		bHasError = true;
		return false;
	}

	OutValue =
		static_cast<uint32>(Data[Offset]) |
		(static_cast<uint32>(Data[Offset + 1]) << 8) |
		(static_cast<uint32>(Data[Offset + 2]) << 16) |
		(static_cast<uint32>(Data[Offset + 3]) << 24);
	Offset += 4;
	return true;
}

bool FLanPacketReader::ReadFloat(float& OutValue)
{
	uint32 Bits = 0;
	if (!ReadUInt32(Bits))
	{
		return false;
	}

	std::memcpy(&OutValue, &Bits, sizeof(float));
	return true;
}

bool FLanPacketReader::ReadVector(FVector& OutValue)
{
	return ReadFloat(OutValue.X) && ReadFloat(OutValue.Y) && ReadFloat(OutValue.Z);
}

bool FLanPacketReader::ReadRotator(FRotator& OutValue)
{
	return ReadFloat(OutValue.Pitch) && ReadFloat(OutValue.Yaw) && ReadFloat(OutValue.Roll);
}

bool FLanPacketReader::ReadString(FString& OutValue)
{
	uint16 Length = 0;
	if (!ReadUInt16(Length))
	{
		return false;
	}
	if (Length > LanMaxStringLength || GetRemainingBytes() < static_cast<size_t>(Length))
	{
		bHasError = true;
		return false;
	}

	OutValue.assign(reinterpret_cast<const char*>(Data + Offset), static_cast<size_t>(Length));
	Offset += static_cast<size_t>(Length);
	return true;
}

size_t FLanPacketReader::GetRemainingBytes() const
{
	return Offset <= Size ? (Size - Offset) : 0;
}

bool FLanPacketReader::IsAtEnd() const
{
	return !bHasError && Offset == Size;
}

namespace LanProtocol
{
	FString NormalizeMapIdentifier(const FString& RawMapPath)
	{
		if (RawMapPath.empty())
		{
			return FString();
		}

		FString Normalized = RawMapPath;
		std::replace(Normalized.begin(), Normalized.end(), '\\', '/');

		// 절대 경로가 들어오면 씬 파일 이름 기준으로 정규화한다
		const size_t ContentPos = Normalized.find("/Content/");
		if (ContentPos != FString::npos)
		{
			Normalized = Normalized.substr(ContentPos + 1);
		}
		else
		{
			const size_t SlashPos = Normalized.find_last_of('/');
			if (SlashPos != FString::npos && Normalized.find(':') != FString::npos)
			{
				Normalized = Normalized.substr(SlashPos + 1);
			}
		}

		for (char& Ch : Normalized)
		{
			Ch = static_cast<char>(std::tolower(static_cast<unsigned char>(Ch)));
		}
		return Normalized;
	}

	void WritePacketHeader(FLanPacketWriter& Writer, const FLanPacketHeader& Header)
	{
		Writer.WriteUInt16(Header.ProtocolVersion);
		Writer.WriteUInt8(static_cast<uint8>(Header.MessageType));
		Writer.WriteUInt8(Header.Reserved);
		Writer.WriteUInt32(Header.PayloadLength);
		Writer.WriteUInt32(Header.PlayerId);
		Writer.WriteUInt32(Header.InputSequence);
	}

	bool ReadPacketHeader(FLanPacketReader& Reader, FLanPacketHeader& OutHeader)
	{
		uint8 RawType = 0;
		if (!Reader.ReadUInt16(OutHeader.ProtocolVersion) ||
			!Reader.ReadUInt8(RawType) ||
			!Reader.ReadUInt8(OutHeader.Reserved) ||
			!Reader.ReadUInt32(OutHeader.PayloadLength) ||
			!Reader.ReadUInt32(OutHeader.PlayerId) ||
			!Reader.ReadUInt32(OutHeader.InputSequence))
		{
			return false;
		}

		OutHeader.MessageType = static_cast<ELanMessageType>(RawType);
		if (OutHeader.PayloadLength > LanMaxPacketPayloadSize)
		{
			return false;
		}
		return Reader.GetRemainingBytes() == static_cast<size_t>(OutHeader.PayloadLength);
	}

	bool FinalizePacket(
		ELanMessageType MessageType,
		uint32 PlayerId,
		uint32 InputSequence,
		const TArray<uint8>& Payload,
		TArray<uint8>& OutPacket)
	{
		if (Payload.size() > static_cast<size_t>(LanMaxPacketPayloadSize))
		{
			return false;
		}

		FLanPacketHeader Header;
		Header.ProtocolVersion = LanProtocolVersion;
		Header.MessageType = MessageType;
		Header.Reserved = 0;
		Header.PayloadLength = static_cast<uint32>(Payload.size());
		Header.PlayerId = PlayerId;
		Header.InputSequence = InputSequence;

		FLanPacketWriter Writer;
		WritePacketHeader(Writer, Header);
		for (int32 Index = 0; Index < Payload.Num(); ++Index)
		{
			Writer.WriteUInt8(Payload[Index]);
		}

		if (Writer.HasError())
		{
			return false;
		}

		OutPacket = Writer.GetBytes();
		return true;
	}

	bool BuildLoginRequestPacket(const FLanLoginRequest& Request, TArray<uint8>& OutPacket)
	{
		FLanPacketWriter Payload;
		Payload.WriteUInt16(Request.ProtocolVersion);
		if (!Payload.WriteString(Request.MapId) || !Payload.WriteString(Request.PlayerName))
		{
			return false;
		}

		return FinalizePacket(
			ELanMessageType::LoginRequest,
			LanInvalidPlayerId,
			0,
			Payload.GetBytes(),
			OutPacket);
	}

	bool ParseLoginRequestPayload(FLanPacketReader& Reader, const FLanPacketHeader& Header, FLanLoginRequest& OutRequest)
	{
		uint16 PayloadVersion = 0;
		if (!Reader.ReadUInt16(PayloadVersion) ||
			!Reader.ReadString(OutRequest.MapId) ||
			!Reader.ReadString(OutRequest.PlayerName) ||
			!Reader.IsAtEnd())
		{
			return false;
		}

		OutRequest.ProtocolVersion = PayloadVersion != 0 ? PayloadVersion : Header.ProtocolVersion;
		return true;
	}

	bool BuildLoginAcceptPacket(uint32 AssignedPlayerId, const FString& MapId, TArray<uint8>& OutPacket)
	{
		FLanPacketWriter Payload;
		Payload.WriteUInt32(AssignedPlayerId);
		if (!Payload.WriteString(MapId))
		{
			return false;
		}

		return FinalizePacket(
			ELanMessageType::LoginAccept,
			AssignedPlayerId,
			0,
			Payload.GetBytes(),
			OutPacket);
	}

	bool ParseLoginAcceptPayload(FLanPacketReader& Reader, const FLanPacketHeader& Header, uint32& OutAssignedPlayerId, FString& OutMapId)
	{
		uint32 PayloadPlayerId = LanInvalidPlayerId;
		if (!Reader.ReadUInt32(PayloadPlayerId) ||
			!Reader.ReadString(OutMapId) ||
			!Reader.IsAtEnd())
		{
			return false;
		}

		OutAssignedPlayerId = (PayloadPlayerId != LanInvalidPlayerId) ? PayloadPlayerId : Header.PlayerId;
		return true;
	}

	bool BuildLoginRejectPacket(const FLanLoginResult& Result, TArray<uint8>& OutPacket)
	{
		FLanPacketWriter Payload;
		Payload.WriteUInt8(static_cast<uint8>(Result.Reason));
		if (!Payload.WriteString(Result.ReasonText))
		{
			return false;
		}

		return FinalizePacket(
			ELanMessageType::LoginReject,
			LanInvalidPlayerId,
			0,
			Payload.GetBytes(),
			OutPacket);
	}

	bool ParseLoginRejectPayload(FLanPacketReader& Reader, FLanLoginResult& OutResult)
	{
		uint8 RawReason = 0;
		if (!Reader.ReadUInt8(RawReason) ||
			!Reader.ReadString(OutResult.ReasonText) ||
			!Reader.IsAtEnd())
		{
			return false;
		}

		OutResult.bApproved = false;
		OutResult.Reason = static_cast<ELanLoginRejectReason>(RawReason);
		return true;
	}

	bool BuildPlayerInputPacket(const FLanPlayerInputCommand& Command, TArray<uint8>& OutPacket)
	{
		FLanPacketWriter Payload;
		Payload.WriteFloat(Command.Forward);
		Payload.WriteFloat(Command.Right);
		Payload.WriteFloat(Command.Up);
		Payload.WriteFloat(Command.YawDelta);
		Payload.WriteFloat(Command.PitchDelta);
		Payload.WriteFloat(Command.DeltaTime);
		if (Command.SurvivorActions.Num() > LanMaxSurvivorActions) return false;
		Payload.WriteUInt8(static_cast<uint8>(Command.SurvivorActions.Num()));
		for (ELanSurvivorAction Action : Command.SurvivorActions)
			Payload.WriteUInt8(static_cast<uint8>(Action));

		return FinalizePacket(
			ELanMessageType::PlayerInput,
			Command.PlayerId,
			Command.InputSequence,
			Payload.GetBytes(),
			OutPacket);
	}

	bool ParsePlayerInputPayload(FLanPacketReader& Reader, const FLanPacketHeader& Header, FLanPlayerInputCommand& OutCommand)
	{
		OutCommand.PlayerId = Header.PlayerId;
		OutCommand.InputSequence = Header.InputSequence;

		if (!Reader.ReadFloat(OutCommand.Forward) ||
			!Reader.ReadFloat(OutCommand.Right) ||
			!Reader.ReadFloat(OutCommand.Up) ||
			!Reader.ReadFloat(OutCommand.YawDelta) ||
			!Reader.ReadFloat(OutCommand.PitchDelta) ||
			!Reader.ReadFloat(OutCommand.DeltaTime))
		{
			return false;
		}

		uint8 ActionCount = 0;
		if (!Reader.ReadUInt8(ActionCount) || ActionCount > LanMaxSurvivorActions ||
			Reader.GetRemainingBytes() != ActionCount)
			return false;

		OutCommand.SurvivorActions.Empty();
		for (uint8 Index = 0; Index < ActionCount; ++Index)
		{
			uint8 Action = 0;
			if (!Reader.ReadUInt8(Action) || Action >= static_cast<uint8>(ELanSurvivorAction::Count))
				return false;
			OutCommand.SurvivorActions.Add(static_cast<ELanSurvivorAction>(Action));
		}

		return std::isfinite(OutCommand.Forward) &&
			std::isfinite(OutCommand.Right) &&
			std::isfinite(OutCommand.Up) &&
			std::isfinite(OutCommand.YawDelta) &&
			std::isfinite(OutCommand.PitchDelta) &&
			std::isfinite(OutCommand.DeltaTime);
	}

	bool BuildInitialStateMarkerPacket(ELanMessageType MarkerType, uint32 SnapshotSequence, TArray<uint8>& OutPacket)
	{
		FLanPacketWriter Payload;
		Payload.WriteUInt32(SnapshotSequence);
		return FinalizePacket(MarkerType, LanInvalidPlayerId, SnapshotSequence, Payload.GetBytes(), OutPacket);
	}

	bool ParseInitialStateMarkerPayload(FLanPacketReader& Reader, const FLanPacketHeader& Header, uint32& OutSnapshotSequence)
	{
		uint32 PayloadSeq = 0;
		if (!Reader.ReadUInt32(PayloadSeq) || !Reader.IsAtEnd())
		{
			return false;
		}
		OutSnapshotSequence = PayloadSeq != 0 ? PayloadSeq : Header.InputSequence;
		return true;
	}

	bool BuildActorSpawnPacket(const FLanActorSpawnInfo& Info, TArray<uint8>& OutPacket)
	{
		if (Info.NetActorId == LanInvalidActorId || Info.ClassName.empty())
		{
			return false;
		}

		FLanPacketWriter Payload;
		Payload.WriteUInt32(Info.NetActorId);
		Payload.WriteUInt32(Info.OwnerPlayerId);
		Payload.WriteUInt8(Info.bFromLevel ? 1u : 0u);
		if (!Payload.WriteString(Info.ClassName) || !Payload.WriteString(Info.ActorName))
		{
			return false;
		}
		Payload.WriteVector(Info.Location);
		Payload.WriteRotator(Info.Rotation);
		Payload.WriteVector(Info.Scale);
		Payload.WriteFloat(Info.ControlPitch);

		return FinalizePacket(
			ELanMessageType::ActorSpawn,
			Info.OwnerPlayerId,
			0,
			Payload.GetBytes(),
			OutPacket);
	}

	bool ParseActorSpawnPayload(FLanPacketReader& Reader, FLanActorSpawnInfo& OutInfo)
	{
		uint8 RawFromLevel = 0;
		if (!Reader.ReadUInt32(OutInfo.NetActorId) ||
			!Reader.ReadUInt32(OutInfo.OwnerPlayerId) ||
			!Reader.ReadUInt8(RawFromLevel) ||
			!Reader.ReadString(OutInfo.ClassName) ||
			!Reader.ReadString(OutInfo.ActorName) ||
			!Reader.ReadVector(OutInfo.Location) ||
			!Reader.ReadRotator(OutInfo.Rotation) ||
			!Reader.ReadVector(OutInfo.Scale) ||
			!Reader.ReadFloat(OutInfo.ControlPitch) ||
			!Reader.IsAtEnd())
		{
			return false;
		}

		OutInfo.bFromLevel = (RawFromLevel != 0);
		return OutInfo.NetActorId != LanInvalidActorId &&
			!OutInfo.ClassName.empty() &&
			IsFiniteVector(OutInfo.Location) &&
			IsFiniteRotator(OutInfo.Rotation) &&
			IsFiniteVector(OutInfo.Scale) &&
			std::isfinite(OutInfo.ControlPitch);
	}

	bool BuildActorDestroyPacket(uint32 NetActorId, TArray<uint8>& OutPacket)
	{
		if (NetActorId == LanInvalidActorId)
		{
			return false;
		}

		FLanPacketWriter Payload;
		Payload.WriteUInt32(NetActorId);
		return FinalizePacket(
			ELanMessageType::ActorDestroy,
			LanInvalidPlayerId,
			0,
			Payload.GetBytes(),
			OutPacket);
	}

	bool ParseActorDestroyPayload(FLanPacketReader& Reader, uint32& OutNetActorId)
	{
		if (!Reader.ReadUInt32(OutNetActorId) || !Reader.IsAtEnd())
		{
			return false;
		}
		return OutNetActorId != LanInvalidActorId;
	}

	bool BuildActorStopReplicationPacket(const FLanActorStopReplication& Info, TArray<uint8>& OutPacket)
	{
		if (Info.NetActorId == LanInvalidActorId && (!Info.bFromLevel || Info.ActorName.empty() || Info.ClassName.empty()))
		{
			return false;
		}

		FLanPacketWriter Payload;
		Payload.WriteUInt32(Info.NetActorId);
		Payload.WriteUInt8(Info.bFromLevel ? 1u : 0u);
		if (!Payload.WriteString(Info.ClassName) || !Payload.WriteString(Info.ActorName))
		{
			return false;
		}

		return FinalizePacket(
			ELanMessageType::ActorStopReplication,
			LanInvalidPlayerId,
			0,
			Payload.GetBytes(),
			OutPacket);
	}

	bool ParseActorStopReplicationPayload(FLanPacketReader& Reader, FLanActorStopReplication& OutInfo)
	{
		uint8 RawFromLevel = 0;
		if (!Reader.ReadUInt32(OutInfo.NetActorId) ||
			!Reader.ReadUInt8(RawFromLevel) ||
			!Reader.ReadString(OutInfo.ClassName) ||
			!Reader.ReadString(OutInfo.ActorName) ||
			!Reader.IsAtEnd())
		{
			return false;
		}

		OutInfo.bFromLevel = (RawFromLevel != 0);
		if (OutInfo.NetActorId == LanInvalidActorId)
		{
			return OutInfo.bFromLevel && !OutInfo.ClassName.empty() && !OutInfo.ActorName.empty();
		}
		return true;
	}

	bool BuildActorTransformSnapshotPacket(const FLanActorTransformSnapshot& Snapshot, TArray<uint8>& OutPacket)
	{
		if (Snapshot.Entries.Num() > LanMaxTransformEntriesPerPacket)
		{
			return false;
		}

		FLanPacketWriter Payload;
		Payload.WriteUInt32(Snapshot.SnapshotSequence);
		Payload.WriteUInt16(static_cast<uint16>(Snapshot.Entries.Num()));
		for (int32 Index = 0; Index < Snapshot.Entries.Num(); ++Index)
		{
			const FLanActorTransformEntry& Entry = Snapshot.Entries[Index];
			Payload.WriteUInt32(Entry.NetActorId);
			Payload.WriteUInt32(Entry.OwnerPlayerId);
			Payload.WriteVector(Entry.Location);
			Payload.WriteRotator(Entry.Rotation);
			Payload.WriteVector(Entry.Scale);
			Payload.WriteFloat(Entry.ControlPitch);
		}

		return FinalizePacket(
			ELanMessageType::ActorTransformSnapshot,
			LanInvalidPlayerId,
			Snapshot.SnapshotSequence,
			Payload.GetBytes(),
			OutPacket);
	}

	bool ParseActorTransformSnapshotPayload(
		FLanPacketReader& Reader,
		const FLanPacketHeader& Header,
		FLanActorTransformSnapshot& OutSnapshot)
	{
		OutSnapshot.Entries.Reset();

		uint32 PayloadSeq = 0;
		uint16 Count = 0;
		if (!Reader.ReadUInt32(PayloadSeq) || !Reader.ReadUInt16(Count))
		{
			return false;
		}
		if (Count > static_cast<uint16>(LanMaxTransformEntriesPerPacket))
		{
			return false;
		}

		OutSnapshot.SnapshotSequence = PayloadSeq != 0 ? PayloadSeq : Header.InputSequence;
		for (uint16 Index = 0; Index < Count; ++Index)
		{
			FLanActorTransformEntry Entry;
			if (!Reader.ReadUInt32(Entry.NetActorId) ||
				!Reader.ReadUInt32(Entry.OwnerPlayerId) ||
				!Reader.ReadVector(Entry.Location) ||
				!Reader.ReadRotator(Entry.Rotation) ||
				!Reader.ReadVector(Entry.Scale) ||
				!Reader.ReadFloat(Entry.ControlPitch))
			{
				OutSnapshot.Entries.Reset();
				return false;
			}
			if (Entry.NetActorId == LanInvalidActorId ||
				!IsFiniteVector(Entry.Location) ||
				!IsFiniteRotator(Entry.Rotation) ||
				!IsFiniteVector(Entry.Scale) ||
				!std::isfinite(Entry.ControlPitch))
			{
				OutSnapshot.Entries.Reset();
				return false;
			}
			OutSnapshot.Entries.Add(Entry);
		}

		return Reader.IsAtEnd();
	}

	uint32 HashStringIdentifier(const FString& Text)
	{
		uint32 Hash = 2166136261u;
		for (size_t Index = 0; Index < Text.size(); ++Index)
		{
			Hash ^= static_cast<uint8>(Text[Index]);
			Hash *= 16777619u;
		}
		return Hash;
	}

	bool BuildActorAnimPacket(ELanMessageType MessageType, const FLanAnimState& State, TArray<uint8>& OutPacket)
	{
		if (State.NetActorId == LanInvalidActorId || State.ComponentName.empty())
		{
			return false;
		}
		if (MessageType != ELanMessageType::ActorAnimEvent && MessageType != ELanMessageType::ActorAnimSnapshot)
		{
			return false;
		}

		FLanPacketWriter Payload;
		Payload.WriteUInt32(State.NetActorId);
		if (!Payload.WriteString(State.ComponentName) ||
			!Payload.WriteString(State.AnimAssetId))
		{
			return false;
		}
		Payload.WriteUInt32(State.AnimAssetHash);
		Payload.WriteFloat(State.GroundSpeed);
		Payload.WriteFloat(State.Direction);
		Payload.WriteFloat(State.AimPitch);
		Payload.WriteUInt8(static_cast<uint8>(State.Flags));
		if (!Payload.WriteString(State.CurrentStateName) ||
			!Payload.WriteString(State.MontagePath) ||
			!Payload.WriteString(State.MontageSlotName) ||
			!Payload.WriteString(State.MontageSectionName))
		{
			return false;
		}
		Payload.WriteFloat(State.MontagePosition);
		Payload.WriteFloat(State.MontagePlayRate);
		Payload.WriteFloat(State.SingleNodePosition);
		Payload.WriteFloat(State.SingleNodePlayRate);
		Payload.WriteUInt32(State.Sequence);

		return FinalizePacket(MessageType, LanInvalidPlayerId, State.Sequence, Payload.GetBytes(), OutPacket);
	}

	bool ParseActorAnimPayload(FLanPacketReader& Reader, const FLanPacketHeader& Header, FLanAnimState& OutState)
	{
		uint8 RawFlags = 0;
		uint32 PayloadSeq = 0;
		if (!Reader.ReadUInt32(OutState.NetActorId) ||
			!Reader.ReadString(OutState.ComponentName) ||
			!Reader.ReadString(OutState.AnimAssetId) ||
			!Reader.ReadUInt32(OutState.AnimAssetHash) ||
			!Reader.ReadFloat(OutState.GroundSpeed) ||
			!Reader.ReadFloat(OutState.Direction) ||
			!Reader.ReadFloat(OutState.AimPitch) ||
			!Reader.ReadUInt8(RawFlags) ||
			!Reader.ReadString(OutState.CurrentStateName) ||
			!Reader.ReadString(OutState.MontagePath) ||
			!Reader.ReadString(OutState.MontageSlotName) ||
			!Reader.ReadString(OutState.MontageSectionName) ||
			!Reader.ReadFloat(OutState.MontagePosition) ||
			!Reader.ReadFloat(OutState.MontagePlayRate) ||
			!Reader.ReadFloat(OutState.SingleNodePosition) ||
			!Reader.ReadFloat(OutState.SingleNodePlayRate) ||
			!Reader.ReadUInt32(PayloadSeq) ||
			!Reader.IsAtEnd())
		{
			return false;
		}

		OutState.Flags = static_cast<ELanAnimStateFlags>(RawFlags);
		OutState.Sequence = PayloadSeq != 0 ? PayloadSeq : Header.InputSequence;
		return OutState.NetActorId != LanInvalidActorId &&
			!OutState.ComponentName.empty() &&
			std::isfinite(OutState.GroundSpeed) &&
			std::isfinite(OutState.Direction) &&
			std::isfinite(OutState.AimPitch) &&
			std::isfinite(OutState.MontagePosition) &&
			std::isfinite(OutState.MontagePlayRate) &&
			std::isfinite(OutState.SingleNodePosition) &&
			std::isfinite(OutState.SingleNodePlayRate);
	}

	bool BuildActorClothChunkPacket(const FLanClothChunk& Chunk, TArray<uint8>& OutPacket)
	{
		if (Chunk.NetActorId == LanInvalidActorId ||
			Chunk.ComponentName.empty() ||
			Chunk.TotalParticleCount == 0 ||
			Chunk.ChunkParticleCount == 0 ||
			Chunk.ChunkParticleCount > LanMaxClothParticlesPerChunk ||
			static_cast<uint32>(Chunk.StartIndex) + static_cast<uint32>(Chunk.ChunkParticleCount) > static_cast<uint32>(Chunk.TotalParticleCount) ||
			Chunk.QuantizedCoords.Num() != static_cast<int32>(Chunk.ChunkParticleCount) * 3)
		{
			return false;
		}

		FLanPacketWriter Payload;
		Payload.WriteUInt32(Chunk.NetActorId);
		if (!Payload.WriteString(Chunk.ComponentName))
		{
			return false;
		}
		Payload.WriteUInt32(Chunk.ConfigVersion);
		Payload.WriteUInt32(Chunk.Sequence);
		Payload.WriteUInt16(Chunk.TotalParticleCount);
		Payload.WriteUInt16(Chunk.StartIndex);
		Payload.WriteUInt16(Chunk.ChunkParticleCount);
		Payload.WriteUInt8(Chunk.bSnapImmediate ? 1u : 0u);
		Payload.WriteVector(Chunk.BoundsMin);
		Payload.WriteVector(Chunk.BoundsMax);
		for (int32 Index = 0; Index < Chunk.QuantizedCoords.Num(); ++Index)
		{
			Payload.WriteUInt16(Chunk.QuantizedCoords[Index]);
		}

		return FinalizePacket(
			ELanMessageType::ActorClothChunk,
			LanInvalidPlayerId,
			Chunk.Sequence,
			Payload.GetBytes(),
			OutPacket);
	}

	bool ParseActorClothChunkPayload(FLanPacketReader& Reader, const FLanPacketHeader& Header, FLanClothChunk& OutChunk)
	{
		OutChunk.QuantizedCoords.Reset();
		uint8 RawSnap = 0;
		uint32 PayloadSeq = 0;
		if (!Reader.ReadUInt32(OutChunk.NetActorId) ||
			!Reader.ReadString(OutChunk.ComponentName) ||
			!Reader.ReadUInt32(OutChunk.ConfigVersion) ||
			!Reader.ReadUInt32(PayloadSeq) ||
			!Reader.ReadUInt16(OutChunk.TotalParticleCount) ||
			!Reader.ReadUInt16(OutChunk.StartIndex) ||
			!Reader.ReadUInt16(OutChunk.ChunkParticleCount) ||
			!Reader.ReadUInt8(RawSnap) ||
			!Reader.ReadVector(OutChunk.BoundsMin) ||
			!Reader.ReadVector(OutChunk.BoundsMax))
		{
			return false;
		}

		if (OutChunk.NetActorId == LanInvalidActorId ||
			OutChunk.ComponentName.empty() ||
			OutChunk.TotalParticleCount == 0 ||
			OutChunk.ChunkParticleCount == 0 ||
			OutChunk.ChunkParticleCount > LanMaxClothParticlesPerChunk ||
			static_cast<uint32>(OutChunk.StartIndex) + static_cast<uint32>(OutChunk.ChunkParticleCount) > static_cast<uint32>(OutChunk.TotalParticleCount) ||
			!IsFiniteVector(OutChunk.BoundsMin) ||
			!IsFiniteVector(OutChunk.BoundsMax))
		{
			return false;
		}

		OutChunk.bSnapImmediate = (RawSnap != 0);
		OutChunk.Sequence = PayloadSeq != 0 ? PayloadSeq : Header.InputSequence;

		const int32 CoordCount = static_cast<int32>(OutChunk.ChunkParticleCount) * 3;
		OutChunk.QuantizedCoords.Reserve(CoordCount);
		for (int32 Index = 0; Index < CoordCount; ++Index)
		{
			uint16 Value = 0;
			if (!Reader.ReadUInt16(Value))
			{
				OutChunk.QuantizedCoords.Reset();
				return false;
			}
			OutChunk.QuantizedCoords.Add(Value);
		}

		return Reader.IsAtEnd();
	}

	bool WriteScriptValueToPayload(FLanPacketWriter& Payload, const FScriptValue& Value)
	{
		const EScriptValueType Type = GetScriptValueType(Value);
		Payload.WriteUInt8(static_cast<uint8>(Type));
		switch (Type)
		{
		case EScriptValueType::Bool: Payload.WriteUInt8(std::get<bool>(Value) ? 1 : 0); return true;
		case EScriptValueType::Int: Payload.WriteUInt32(static_cast<uint32>(std::get<int32>(Value))); return true;
		case EScriptValueType::Float: Payload.WriteFloat(std::get<float>(Value)); return true;
		case EScriptValueType::String: return Payload.WriteString(std::get<FString>(Value));
		case EScriptValueType::Vector: Payload.WriteVector(std::get<FVector>(Value)); return true;
		case EScriptValueType::Rotator: Payload.WriteRotator(std::get<FRotator>(Value)); return true;
		default: return false;
		}
	}

	bool ReadScriptValueFromPayload(FLanPacketReader& Reader, FScriptValue& OutValue)
	{
		uint8 RawType = 0;
		if (!Reader.ReadUInt8(RawType)) return false;
		switch (static_cast<EScriptValueType>(RawType))
		{
		case EScriptValueType::Bool:
		{
			uint8 Value = 0;
			if (!Reader.ReadUInt8(Value) || Value > 1) return false;
			OutValue = (Value != 0);
			return true;
		}
		case EScriptValueType::Int:
		{
			uint32 Value = 0;
			if (!Reader.ReadUInt32(Value)) return false;
			OutValue = static_cast<int32>(Value);
			return true;
		}
		case EScriptValueType::Float:
		{
			float Value = 0.0f;
			if (!Reader.ReadFloat(Value) || !std::isfinite(Value)) return false;
			OutValue = Value;
			return true;
		}
		case EScriptValueType::String:
		{
			FString Value;
			if (!Reader.ReadString(Value)) return false;
			OutValue = Value;
			return true;
		}
		case EScriptValueType::Vector:
		{
			FVector Value;
			if (!Reader.ReadVector(Value) || !IsFiniteVector(Value)) return false;
			OutValue = Value;
			return true;
		}
		case EScriptValueType::Rotator:
		{
			FRotator Value;
			if (!Reader.ReadRotator(Value) || !IsFiniteRotator(Value)) return false;
			OutValue = Value;
			return true;
		}
		default: return false;
		}
	}

	bool BuildActorValuePacket(const FLanActorRpc& Rpc, ELanMessageType MessageType, TArray<uint8>& OutPacket)
	{
		if (Rpc.NetActorId == LanInvalidActorId || Rpc.FunctionName.empty() || Rpc.Args.Num() > 16)
		{
			return false;
		}
		FLanPacketWriter Payload;
		Payload.WriteUInt32(Rpc.NetActorId);
		Payload.WriteString(Rpc.FunctionName);
		Payload.WriteUInt8(static_cast<uint8>(Rpc.Args.Num()));
		for (const FScriptValue& Arg : Rpc.Args)
		{
			if (!WriteScriptValueToPayload(Payload, Arg)) return false;
		}
		return !Payload.HasError() && FinalizePacket(MessageType, LanInvalidPlayerId, 0, Payload.GetBytes(), OutPacket);
	}

	bool BuildActorRpcPacket(const FLanActorRpc& Rpc, TArray<uint8>& OutPacket)
	{
		return BuildActorValuePacket(Rpc, ELanMessageType::ActorRpc, OutPacket);
	}

	bool ParseActorRpcPayload(FLanPacketReader& Reader, FLanActorRpc& OutRpc)
	{
		uint8 Count = 0;
		if (!Reader.ReadUInt32(OutRpc.NetActorId) || !Reader.ReadString(OutRpc.FunctionName) ||
			!Reader.ReadUInt8(Count) || OutRpc.NetActorId == LanInvalidActorId || OutRpc.FunctionName.empty() || Count > 16)
		{
			return false;
		}
		OutRpc.Args.Reset();
		for (uint8 Index = 0; Index < Count; ++Index)
		{
			FScriptValue Arg;
			if (!ReadScriptValueFromPayload(Reader, Arg)) return false;
			OutRpc.Args.Add(Arg);
		}
		return Reader.IsAtEnd();
	}

	bool BuildActorPropertyPacket(const FLanActorPropertyUpdate& Update, TArray<uint8>& OutPacket)
	{
		FLanActorRpc Values;
		Values.NetActorId = Update.NetActorId;
		Values.FunctionName = Update.PropertyName;
		Values.Args.Add(Update.Value);
		return BuildActorValuePacket(Values, ELanMessageType::ActorProperty, OutPacket);
	}

	bool ParseActorPropertyPayload(FLanPacketReader& Reader, FLanActorPropertyUpdate& OutUpdate)
	{
		FLanActorRpc Values;
		if (!ParseActorRpcPayload(Reader, Values) || Values.Args.Num() != 1)
		{
			return false;
		}
		OutUpdate.NetActorId = Values.NetActorId;
		OutUpdate.PropertyName = Values.FunctionName;
		OutUpdate.Value = Values.Args[0];
		return true;
	}

	bool BuildComponentPropertyPacket(const FLanComponentPropertyUpdate& Update, TArray<uint8>& OutPacket)
	{
		if (Update.NetActorId == LanInvalidActorId || Update.ComponentName.empty() || Update.PropertyName.empty())
		{
			return false;
		}
		FLanPacketWriter Payload;
		Payload.WriteUInt32(Update.NetActorId);
		if (!Payload.WriteString(Update.ComponentName) || !Payload.WriteString(Update.PropertyName))
		{
			return false;
		}
		if (!WriteScriptValueToPayload(Payload, Update.Value))
		{
			return false;
		}
		return !Payload.HasError() && FinalizePacket(ELanMessageType::ComponentProperty, LanInvalidPlayerId, 0, Payload.GetBytes(), OutPacket);
	}

	bool ParseComponentPropertyPayload(FLanPacketReader& Reader, FLanComponentPropertyUpdate& OutUpdate)
	{
		if (!Reader.ReadUInt32(OutUpdate.NetActorId) ||
			!Reader.ReadString(OutUpdate.ComponentName) ||
			!Reader.ReadString(OutUpdate.PropertyName) ||
			OutUpdate.NetActorId == LanInvalidActorId ||
			OutUpdate.ComponentName.empty() ||
			OutUpdate.PropertyName.empty())
		{
			return false;
		}
		if (!ReadScriptValueFromPayload(Reader, OutUpdate.Value))
		{
			return false;
		}
		return Reader.IsAtEnd();
	}

	bool BuildComponentStatusEffectPacket(const FLanComponentStatusEffectUpdate& Update, TArray<uint8>& OutPacket)
	{
		if (Update.NetActorId == LanInvalidActorId || Update.ComponentName.empty() || Update.Entries.Num() > 64)
		{
			return false;
		}
		FLanPacketWriter Payload;
		Payload.WriteUInt32(Update.NetActorId);
		if (!Payload.WriteString(Update.ComponentName))
		{
			return false;
		}
		Payload.WriteUInt8(static_cast<uint8>(Update.Operation));
		Payload.WriteUInt16(static_cast<uint16>(Update.Entries.Num()));
		for (int32 Index = 0; Index < Update.Entries.Num(); ++Index)
		{
			const FLanStatusEffectEntry& Entry = Update.Entries[Index];
			Payload.WriteUInt8(Entry.EffectType);
			Payload.WriteUInt32(Entry.SourceActorId);
			Payload.WriteFloat(Entry.Duration);
			Payload.WriteFloat(Entry.RemainingTime);
			Payload.WriteUInt32(static_cast<uint32>(Entry.DamagePerTick));
			Payload.WriteFloat(Entry.TickInterval);
			Payload.WriteFloat(Entry.DamageMultiplier);
			Payload.WriteUInt8(Entry.Restrictions);
		}
		return !Payload.HasError() && FinalizePacket(ELanMessageType::ComponentStatusEffects, LanInvalidPlayerId, 0, Payload.GetBytes(), OutPacket);
	}

	bool ParseComponentStatusEffectPayload(FLanPacketReader& Reader, FLanComponentStatusEffectUpdate& OutUpdate)
	{
		OutUpdate.Entries.Reset();
		uint8 RawOp = 0;
		uint16 Count = 0;
		if (!Reader.ReadUInt32(OutUpdate.NetActorId) ||
			!Reader.ReadString(OutUpdate.ComponentName) ||
			!Reader.ReadUInt8(RawOp) ||
			!Reader.ReadUInt16(Count))
		{
			return false;
		}
		if (OutUpdate.NetActorId == LanInvalidActorId ||
			OutUpdate.ComponentName.empty() ||
			RawOp > static_cast<uint8>(ELanStatusEffectUpdateOp::ClearAll) ||
			Count > 64)
		{
			return false;
		}
		OutUpdate.Operation = static_cast<ELanStatusEffectUpdateOp>(RawOp);
		OutUpdate.Entries.Reserve(static_cast<int32>(Count));
		for (uint16 Index = 0; Index < Count; ++Index)
		{
			FLanStatusEffectEntry Entry;
			uint32 RawDamage = 0;
			if (!Reader.ReadUInt8(Entry.EffectType) ||
				!Reader.ReadUInt32(Entry.SourceActorId) ||
				!Reader.ReadFloat(Entry.Duration) ||
				!Reader.ReadFloat(Entry.RemainingTime) ||
				!Reader.ReadUInt32(RawDamage) ||
				!Reader.ReadFloat(Entry.TickInterval) ||
				!Reader.ReadFloat(Entry.DamageMultiplier) ||
				!Reader.ReadUInt8(Entry.Restrictions))
			{
				OutUpdate.Entries.Reset();
				return false;
			}
			if (!std::isfinite(Entry.Duration) ||
				!std::isfinite(Entry.RemainingTime) ||
				!std::isfinite(Entry.TickInterval) ||
				!std::isfinite(Entry.DamageMultiplier))
			{
				OutUpdate.Entries.Reset();
				return false;
			}
			Entry.DamagePerTick = static_cast<int32>(RawDamage);
			OutUpdate.Entries.Add(Entry);
		}
		return Reader.IsAtEnd();
	}

	bool BuildClientWorldReadyPacket(uint32 PlayerId, const FString& MapId, TArray<uint8>& OutPacket)
	{
		if (PlayerId == LanInvalidPlayerId)
		{
			return false;
		}
		FLanPacketWriter Payload;
		if (!Payload.WriteString(NormalizeMapIdentifier(MapId)))
		{
			return false;
		}
		return FinalizePacket(ELanMessageType::ClientWorldReady, PlayerId, 0, Payload.GetBytes(), OutPacket);
	}

	bool ParseClientWorldReadyPayload(FLanPacketReader& Reader, const FLanPacketHeader& Header, uint32& OutPlayerId, FString& OutMapId)
	{
		if (!Reader.ReadString(OutMapId) || !Reader.IsAtEnd())
		{
			return false;
		}
		OutPlayerId = Header.PlayerId;
		OutMapId = NormalizeMapIdentifier(OutMapId);
		return OutPlayerId != LanInvalidPlayerId;
	}
}

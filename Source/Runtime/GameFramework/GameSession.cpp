#include "EnginePCH.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "Network/LanNetConnection.h"

bool AGameSession::AtCapacity() const
{
	const int32 TotalCount = GetOccupiedCount() + PendingLogins.Num();
	return TotalCount >= MaxPlayers;
}

FLanLoginResult AGameSession::ApproveLogin(const FLanLoginRequest& Request, const FString& ExpectedMapId) const
{
	FLanLoginResult Result;
	Result.bApproved = false;

	if (Request.ProtocolVersion != LanProtocolVersion)
	{
		Result.Reason = ELanLoginRejectReason::VersionMismatch;
		Result.ReasonText = "Protocol version mismatch";
		return Result;
	}

	const FString NormalizedExpected = LanProtocol::NormalizeMapIdentifier(ExpectedMapId);
	const FString NormalizedRequested = LanProtocol::NormalizeMapIdentifier(Request.MapId);
	if (!NormalizedExpected.empty() && !NormalizedRequested.empty() && NormalizedExpected != NormalizedRequested)
	{
		Result.Reason = ELanLoginRejectReason::MapMismatch;
		Result.ReasonText = "Map mismatch";
		return Result;
	}

	if (AtCapacity())
	{
		Result.Reason = ELanLoginRejectReason::ServerFull;
		Result.ReasonText = "Server is full";
		return Result;
	}

	Result.bApproved = true;
	Result.Reason = ELanLoginRejectReason::None;
	Result.ReasonText = "Approved";
	return Result;
}

bool AGameSession::RegisterHost(APlayerController* HostController)
{
	if (!HostController)
	{
		return false;
	}

	FGameSessionPlayerSlot& HostSlot = Slots[HostSlotIndex];
	HostSlot.bOccupied = true;
	HostSlot.PlayerId = static_cast<uint32>(HostSlotIndex);
	HostSlot.Connection = nullptr;
	HostSlot.Controller = HostController;
	HostController->SetNetPlayerId(HostSlot.PlayerId);
	return true;
}

int32 AGameSession::RegisterPlayer(FLanNetConnection* Connection, APlayerController* Controller)
{
	if (!Connection || !Controller)
	{
		return INDEX_NONE;
	}

	// 원격 참가자는 호스트 다음 슬롯부터 빈 자리에 배정한다
	for (int32 SlotIndex = HostSlotIndex + 1; SlotIndex < MaxPlayers; ++SlotIndex)
	{
		FGameSessionPlayerSlot& Slot = Slots[SlotIndex];
		if (Slot.bOccupied)
		{
			continue;
		}

		Slot.bOccupied = true;
		Slot.PlayerId = static_cast<uint32>(SlotIndex);
		Slot.Connection = Connection;
		Slot.Controller = Controller;

		Connection->SetPlayerSlot(SlotIndex);
		Connection->SetPlayerId(Slot.PlayerId);
		Connection->SetOwningController(Controller);
		Controller->SetNetPlayerId(Slot.PlayerId);
		return SlotIndex;
	}

	return INDEX_NONE;
}

bool AGameSession::UnregisterPlayer(FLanNetConnection* Connection)
{
	if (!Connection)
	{
		return false;
	}

	EndPendingLogin(Connection);

	const int32 SlotIndex = FindSlotByConnection(Connection);
	if (SlotIndex == INDEX_NONE)
	{
		return false;
	}

	FGameSessionPlayerSlot& Slot = Slots[SlotIndex];
	Slot.bOccupied = false;
	Slot.PlayerId = LanInvalidPlayerId;
	Slot.Connection = nullptr;
	Slot.Controller = nullptr;

	Connection->SetPlayerSlot(INDEX_NONE);
	Connection->SetPlayerId(LanInvalidPlayerId);
	Connection->SetOwningController(nullptr);
	Connection->SetLoggedIn(false);
	return true;
}

bool AGameSession::RestorePlayer(FLanNetConnection* Connection, APlayerController* Controller)
{
	if (!Connection || !Controller || !Connection->IsLoggedIn()) return false;
	const int32 SlotIndex = Connection->GetPlayerSlot();
	if (SlotIndex <= HostSlotIndex || SlotIndex >= MaxPlayers || Slots[SlotIndex].bOccupied) return false;
	FGameSessionPlayerSlot& Slot = Slots[SlotIndex];
	Slot.bOccupied = true;
	Slot.PlayerId = Connection->GetPlayerId();
	Slot.Connection = Connection;
	Slot.Controller = Controller;
	Connection->SetOwningController(Controller);
	Controller->SetNetPlayerId(Slot.PlayerId);
	Controller->SetIsLocalController(false);
	return true;
}

bool AGameSession::UnregisterController(APlayerController* Controller)
{
	if (!Controller)
	{
		return false;
	}

	const int32 SlotIndex = FindSlotByController(Controller);
	if (SlotIndex == INDEX_NONE)
	{
		return false;
	}

	FGameSessionPlayerSlot& Slot = Slots[SlotIndex];
	if (Slot.Connection)
	{
		EndPendingLogin(Slot.Connection);
		Slot.Connection->SetPlayerSlot(INDEX_NONE);
		Slot.Connection->SetPlayerId(LanInvalidPlayerId);
		Slot.Connection->SetOwningController(nullptr);
		Slot.Connection->SetLoggedIn(false);
	}

	Slot.bOccupied = false;
	Slot.PlayerId = LanInvalidPlayerId;
	Slot.Connection = nullptr;
	Slot.Controller = nullptr;
	return true;
}

void AGameSession::BeginPendingLogin(FLanNetConnection* Connection)
{
	if (!Connection)
	{
		return;
	}
	if (PendingLogins.Find(Connection) == INDEX_NONE)
	{
		PendingLogins.Add(Connection);
	}
}

void AGameSession::EndPendingLogin(FLanNetConnection* Connection)
{
	if (!Connection)
	{
		return;
	}
	const int32 FoundIndex = PendingLogins.Find(Connection);
	if (FoundIndex != INDEX_NONE)
	{
		PendingLogins.RemoveAt(static_cast<uint32>(FoundIndex));
	}
}

int32 AGameSession::FindSlotByConnection(const FLanNetConnection* Connection) const
{
	if (!Connection)
	{
		return INDEX_NONE;
	}

	for (int32 SlotIndex = 0; SlotIndex < MaxPlayers; ++SlotIndex)
	{
		if (Slots[SlotIndex].bOccupied && Slots[SlotIndex].Connection == Connection)
		{
			return SlotIndex;
		}
	}
	return INDEX_NONE;
}

int32 AGameSession::FindSlotByController(const APlayerController* Controller) const
{
	if (!Controller)
	{
		return INDEX_NONE;
	}

	for (int32 SlotIndex = 0; SlotIndex < MaxPlayers; ++SlotIndex)
	{
		if (Slots[SlotIndex].bOccupied && Slots[SlotIndex].Controller == Controller)
		{
			return SlotIndex;
		}
	}
	return INDEX_NONE;
}

int32 AGameSession::FindSlotByPlayerId(uint32 PlayerId) const
{
	if (PlayerId == LanInvalidPlayerId)
	{
		return INDEX_NONE;
	}

	for (int32 SlotIndex = 0; SlotIndex < MaxPlayers; ++SlotIndex)
	{
		if (Slots[SlotIndex].bOccupied && Slots[SlotIndex].PlayerId == PlayerId)
		{
			return SlotIndex;
		}
	}
	return INDEX_NONE;
}

const FGameSessionPlayerSlot& AGameSession::GetSlot(int32 SlotIndex) const
{
	static const FGameSessionPlayerSlot EmptySlot{};
	if (SlotIndex < 0 || SlotIndex >= MaxPlayers)
	{
		return EmptySlot;
	}
	return Slots[SlotIndex];
}

int32 AGameSession::GetOccupiedCount() const
{
	int32 Count = 0;
	for (int32 SlotIndex = 0; SlotIndex < MaxPlayers; ++SlotIndex)
	{
		if (Slots[SlotIndex].bOccupied)
		{
			++Count;
		}
	}
	return Count;
}

void AGameSession::ClearAllSlots()
{
	for (int32 SlotIndex = 0; SlotIndex < MaxPlayers; ++SlotIndex)
	{
		Slots[SlotIndex] = FGameSessionPlayerSlot{};
	}
	PendingLogins.Empty();
}

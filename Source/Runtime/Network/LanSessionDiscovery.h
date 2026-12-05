#pragma once

#include "Core/EngineString.h"
#include "Network/LanProtocol.h"
#include <enet/enet.h>

class FLanSessionDiscovery
{
public:
	~FLanSessionDiscovery();
	bool Advertise(uint16 GamePort);
	bool Search(uint16 GamePort);
	void Tick();
	void Stop();
	bool IsSearching() const { return bSearching; }
	bool HasResult() const { return !FoundAddress.empty(); }
	const FString& GetFoundAddress() const { return FoundAddress; }
	uint16 GetGamePort() const { return GamePort; }

private:
	ENetSocket Socket = ENET_SOCKET_NULL;
	uint16 GamePort = 0;
	bool bSearching = false;
	FString FoundAddress;
};

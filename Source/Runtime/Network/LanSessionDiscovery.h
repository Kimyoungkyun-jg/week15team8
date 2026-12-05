#pragma once

#include "Core/EngineString.h"
#include "Network/LanProtocol.h"
#include <enet/enet.h>
#include <vector>

class FLanSessionDiscovery
{
public:
	~FLanSessionDiscovery();
	bool Advertise(uint16 GamePort);
	bool Search(uint16 GamePort, const FString& ProbeAddress = {});
	void Tick(float DeltaTime);
	void Stop();
	bool IsSearching() const { return State == EState::Searching; }
	bool HasResult() const { return !FoundAddress.empty(); }
	const FString& GetFoundAddress() const { return FoundAddress; }
	uint16 GetGamePort() const { return GamePort; }

private:
	enum class EState { Idle, Advertising, Searching, Found, Failed };
	bool SendQuery(bool bRetry);
	ENetSocket Socket = ENET_SOCKET_NULL;
	uint16 GamePort = 0;
	EState State = EState::Idle;
	float RetryElapsed = 0.0f;
	int32 QueryAttempts = 0;
	std::vector<ENetAddress> QueryTargets;
	FString FoundAddress;
};

#include "EnginePCH.h"
#include "Network/LanSessionDiscovery.h"
#include "Network/LanNetDriver.h"

#include <cstring>

namespace
{
	constexpr char Query[] = "KRS_LOBBY_QUERY_1";
	constexpr char Reply[] = "KRS_LOBBY_REPLY_1";
	bool Send(ENetSocket Socket, const ENetAddress& Address, const char* Message, size_t Size)
	{
		ENetBuffer Buffer{ Size, const_cast<char*>(Message) };
		return enet_socket_send(Socket, &Address, &Buffer, 1) == static_cast<int>(Size);
	}
}

FLanSessionDiscovery::~FLanSessionDiscovery() { Stop(); }

void FLanSessionDiscovery::Stop()
{
	if (Socket != ENET_SOCKET_NULL)
	{
		enet_socket_destroy(Socket);
		Socket = ENET_SOCKET_NULL;
		FLanNetDriver::ReleaseENetRuntime();
	}
	bSearching = false;
}

bool FLanSessionDiscovery::Advertise(uint16 InGamePort)
{
	Stop();
	if (!InGamePort || InGamePort == 65535 || !FLanNetDriver::AcquireENetRuntime()) return false;
	Socket = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
	if (Socket == ENET_SOCKET_NULL) { FLanNetDriver::ReleaseENetRuntime(); return false; }
	ENetAddress Address{ ENET_HOST_ANY, static_cast<enet_uint16>(InGamePort + 1) };
	if (enet_socket_bind(Socket, &Address) < 0 ||
		enet_socket_set_option(Socket, ENET_SOCKOPT_NONBLOCK, 1) < 0)
	{
		Stop();
		return false;
	}
	GamePort = InGamePort;
	FoundAddress.clear();
	return true;
}

bool FLanSessionDiscovery::Search(uint16 InGamePort)
{
	Stop();
	if (!InGamePort || InGamePort == 65535 || !FLanNetDriver::AcquireENetRuntime()) return false;
	Socket = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
	if (Socket == ENET_SOCKET_NULL) { FLanNetDriver::ReleaseENetRuntime(); return false; }
	ENetAddress BindAddress{ ENET_HOST_ANY, 0 };
	if (enet_socket_bind(Socket, &BindAddress) < 0 ||
		enet_socket_set_option(Socket, ENET_SOCKOPT_NONBLOCK, 1) < 0 ||
		enet_socket_set_option(Socket, ENET_SOCKOPT_BROADCAST, 1) < 0)
	{
		Stop();
		return false;
	}
	GamePort = InGamePort;
	FoundAddress.clear();
	bSearching = true;
	ENetAddress Broadcast{ ENET_HOST_BROADCAST, static_cast<enet_uint16>(GamePort + 1) };
	return Send(Socket, Broadcast, Query, sizeof(Query)) || (Stop(), false);
}

void FLanSessionDiscovery::Tick()
{
	if (Socket == ENET_SOCKET_NULL) return;
	char Data[128]{};
	ENetBuffer Buffer{ sizeof(Data), Data };
	ENetAddress Sender{};
	for (int32 Count = 0; Count < 16; ++Count)
	{
		const int Length = enet_socket_receive(Socket, &Sender, &Buffer, 1);
		if (Length <= 0) break;
		if (bSearching && Length == sizeof(Reply) && std::memcmp(Data, Reply, sizeof(Reply)) == 0)
		{
			char Host[64]{};
			if (enet_address_get_host_ip(&Sender, Host, sizeof(Host)) == 0) FoundAddress = Host;
			bSearching = false;
			break;
		}
		if (!bSearching && Length == sizeof(Query) && std::memcmp(Data, Query, sizeof(Query)) == 0)
			Send(Socket, Sender, Reply, sizeof(Reply));
	}
}

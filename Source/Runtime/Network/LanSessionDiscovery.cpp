#include "EnginePCH.h"
#include "Network/LanSessionDiscovery.h"
#include "Network/LanNetDriver.h"

#include <cstring>
#include <iphlpapi.h>
#include <ws2tcpip.h>
#include <set>
#pragma comment(lib, "Iphlpapi.lib")

namespace
{
	constexpr char Query[] = "KRS_LOBBY_QUERY_1";
	constexpr char Reply[] = "KRS_LOBBY_REPLY_1";
	int Send(ENetSocket Socket, const ENetAddress& Address, const char* Message, size_t Size)
	{
		ENetBuffer Buffer{ Size, const_cast<char*>(Message) };
		return enet_socket_send(Socket, &Address, &Buffer, 1);
	}
	FString AddressText(const ENetAddress& Address)
	{
		char Host[64]{};
		return FString(enet_address_get_host_ip(&Address, Host, sizeof(Host)) == 0 ? Host : "<unresolved>")
			+ ":" + std::to_string(Address.port);
	}
	std::vector<ENetAddress> BroadcastTargets(uint16 Port)
	{
		std::vector<ENetAddress> Targets{ ENetAddress{ ENET_HOST_BROADCAST, Port } };
		ULONG Size = 16 * 1024;
		std::vector<BYTE> Storage(Size);
		ULONG Result = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
			GAA_FLAG_SKIP_DNS_SERVER, nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(Storage.data()), &Size);
		if (Result == ERROR_BUFFER_OVERFLOW)
		{
			Storage.resize(Size);
			Result = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
				GAA_FLAG_SKIP_DNS_SERVER, nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(Storage.data()), &Size);
		}
		if (Result != NO_ERROR)
		{
			KRS_LOG(Warning, "[Discovery] IPv4 adapter enumeration failed: {}", Result);
			return Targets;
		}
		std::set<enet_uint32> Seen{ ENET_HOST_BROADCAST };
		for (auto* Adapter = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(Storage.data()); Adapter; Adapter = Adapter->Next)
		{
			if (Adapter->OperStatus != IfOperStatusUp || Adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
			for (auto* Unicast = Adapter->FirstUnicastAddress; Unicast; Unicast = Unicast->Next)
			{
				if (!Unicast->Address.lpSockaddr || Unicast->Address.lpSockaddr->sa_family != AF_INET ||
					Unicast->OnLinkPrefixLength >= 31) continue;
				const auto* IPv4 = reinterpret_cast<const sockaddr_in*>(Unicast->Address.lpSockaddr);
				const uint32 Mask = Unicast->OnLinkPrefixLength == 0 ? 0 : 0xffffffffu << (32 - Unicast->OnLinkPrefixLength);
				const enet_uint32 Broadcast = htonl((ntohl(IPv4->sin_addr.s_addr) & Mask) | ~Mask);
				if (Seen.insert(Broadcast).second) Targets.push_back(ENetAddress{ Broadcast, Port });
			}
		}
		return Targets;
	}
}

FLanSessionDiscovery::~FLanSessionDiscovery() { Stop(); }

void FLanSessionDiscovery::Stop()
{
	if (Socket != ENET_SOCKET_NULL)
	{
		KRS_LOG(Info, "[Discovery] Socket closed. Port={} state={}", GamePort + 1, static_cast<int>(State));
		enet_socket_destroy(Socket);
		Socket = ENET_SOCKET_NULL;
		FLanNetDriver::ReleaseENetRuntime();
	}
	State = EState::Idle;
	RetryElapsed = 0.0f;
	QueryAttempts = 0;
	QueryTargets.clear();
}

bool FLanSessionDiscovery::Advertise(uint16 InGamePort)
{
	Stop();
	if (!InGamePort || InGamePort == 65535) { KRS_LOG(Error, "[Discovery] Invalid advertise port {}", InGamePort); return false; }
	if (!FLanNetDriver::AcquireENetRuntime()) { KRS_LOG(Error, "[Discovery] ENet initialization failed for advertise"); return false; }
	Socket = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
	if (Socket == ENET_SOCKET_NULL) { KRS_LOG(Error, "[Discovery] Advertise socket creation failed: WSA={}", WSAGetLastError()); FLanNetDriver::ReleaseENetRuntime(); return false; }
	ENetAddress Address{ ENET_HOST_ANY, static_cast<enet_uint16>(InGamePort + 1) };
	if (enet_socket_bind(Socket, &Address) < 0) { KRS_LOG(Error, "[Discovery] Advertise bind failed. Port={} WSA={}", Address.port, WSAGetLastError()); Stop(); return false; }
	if (enet_socket_set_option(Socket, ENET_SOCKOPT_NONBLOCK, 1) < 0) { KRS_LOG(Error, "[Discovery] Advertise nonblock option failed. WSA={}", WSAGetLastError()); Stop(); return false; }
	GamePort = InGamePort;
	FoundAddress.clear();
	State = EState::Advertising;
	KRS_LOG(Info, "[Discovery] Advertise started. Port={} protocol={}", Address.port, Query);
	return true;
}

bool FLanSessionDiscovery::Search(uint16 InGamePort, const FString& ProbeAddress)
{
	Stop();
	if (!InGamePort || InGamePort == 65535) { KRS_LOG(Error, "[Discovery] Invalid search port {}", InGamePort); return false; }
	if (!FLanNetDriver::AcquireENetRuntime()) { KRS_LOG(Error, "[Discovery] ENet initialization failed for search"); return false; }
	Socket = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
	if (Socket == ENET_SOCKET_NULL) { KRS_LOG(Error, "[Discovery] Search socket creation failed: WSA={}", WSAGetLastError()); FLanNetDriver::ReleaseENetRuntime(); return false; }
	ENetAddress BindAddress{ ENET_HOST_ANY, 0 };
	if (enet_socket_bind(Socket, &BindAddress) < 0) { KRS_LOG(Error, "[Discovery] Search bind failed: WSA={}", WSAGetLastError()); Stop(); return false; }
	if (enet_socket_set_option(Socket, ENET_SOCKOPT_NONBLOCK, 1) < 0) { KRS_LOG(Error, "[Discovery] Search nonblock option failed: WSA={}", WSAGetLastError()); Stop(); return false; }
	if (enet_socket_set_option(Socket, ENET_SOCKOPT_BROADCAST, 1) < 0) { KRS_LOG(Error, "[Discovery] Search broadcast option failed: WSA={}", WSAGetLastError()); Stop(); return false; }
	GamePort = InGamePort;
	FoundAddress.clear();
	State = EState::Searching;
	ENetAddress Local{};
	if (enet_socket_get_address(Socket, &Local) == 0) KRS_LOG(Info, "[Discovery] Search socket created. Local={}", AddressText(Local));
	if (!ProbeAddress.empty())
	{
		ENetAddress Target{};
		Target.port = static_cast<enet_uint16>(GamePort + 1);
		if (enet_address_set_host_ip(&Target, ProbeAddress.c_str()) != 0)
		{ KRS_LOG(Error, "[Discovery] Invalid direct probe IP {}", ProbeAddress); Stop(); return false; }
		QueryTargets.push_back(Target);
	}
	else QueryTargets = BroadcastTargets(static_cast<enet_uint16>(GamePort + 1));
	if (!SendQuery(false)) { Stop(); return false; }
	return true;
}

bool FLanSessionDiscovery::SendQuery(bool bRetry)
{
	++QueryAttempts;
	bool bSent = false;
	for (const ENetAddress& Target : QueryTargets)
	{
		const int Bytes = Send(Socket, Target, Query, sizeof(Query));
		if (Bytes == sizeof(Query))
			KRS_LOG(Info, "[Discovery] {} query. Attempt={} target={} bytes={}",
				bRetry ? "Retry" : "Initial", QueryAttempts, AddressText(Target), Bytes);
		else
			KRS_LOG(Warning, "[Discovery] Query send failed. Attempt={} target={} bytes={}/{} WSA={}",
				QueryAttempts, AddressText(Target), Bytes, sizeof(Query), WSAGetLastError());
		bSent |= Bytes == sizeof(Query);
	}
	return bSent;
}

void FLanSessionDiscovery::Tick(float DeltaTime)
{
	if (Socket == ENET_SOCKET_NULL) return;
	if (State == EState::Searching)
	{
		RetryElapsed += DeltaTime;
		if (RetryElapsed >= 0.5f)
		{
			RetryElapsed = 0.0f;
			SendQuery(true);
		}
	}
	char Data[128]{};
	ENetBuffer Buffer{ sizeof(Data), Data };
	ENetAddress Sender{};
	for (int32 Count = 0; Count < 16; ++Count)
	{
		const int Length = enet_socket_receive(Socket, &Sender, &Buffer, 1);
		if (Length == 0) break;
		if (Length < 0) { KRS_LOG(Error, "[Discovery] Receive failed. Code={} WSA={}", Length, WSAGetLastError()); break; }
		KRS_LOG(Info, "[Discovery] Packet received. From={} bytes={}", AddressText(Sender), Length);
		if (State == EState::Searching)
		{
			if (Length != sizeof(Reply) || std::memcmp(Data, Reply, sizeof(Reply)) != 0)
			{ KRS_LOG(Warning, "[Discovery] Reply validation failed. From={} bytes={} expected={} protocol={}", AddressText(Sender), Length, sizeof(Reply), Reply); continue; }
			char Host[64]{};
			if (enet_address_get_host_ip(&Sender, Host, sizeof(Host)) != 0)
			{ KRS_LOG(Error, "[Discovery] Sender IP conversion failed. From={}", AddressText(Sender)); continue; }
			FoundAddress = Host;
			State = EState::Found;
			KRS_LOG(Info, "[Discovery] Reply validated. Host found. IP={} gamePort={}", FoundAddress, GamePort);
			break;
		}
		if (State == EState::Advertising)
		{
			if (Length != sizeof(Query) || std::memcmp(Data, Query, sizeof(Query)) != 0)
			{ KRS_LOG(Warning, "[Discovery] Query validation failed. From={} bytes={} expected={} protocol={}", AddressText(Sender), Length, sizeof(Query), Query); continue; }
			KRS_LOG(Info, "[Discovery] Query validated. From={}", AddressText(Sender));
			const int Bytes = Send(Socket, Sender, Reply, sizeof(Reply));
			if (Bytes == sizeof(Reply))
				KRS_LOG(Info, "[Discovery] Reply sent. To={} bytes={}", AddressText(Sender), Bytes);
			else
				KRS_LOG(Error, "[Discovery] Reply send failed. To={} bytes={}/{} WSA={}",
					AddressText(Sender), Bytes, sizeof(Reply), WSAGetLastError());
		}
	}
}

#include "RelayHostTunnel.h"

#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HAL/RunnableThread.h"
#include "IPAddress.h"
#include "SocketSubsystem.h"
#include "Sockets.h"

DEFINE_LOG_CATEGORY_STATIC(LogRelayTunnel, Log, All);

// Named, not anonymous, so these never clash with another file's helpers when files are compiled together.
namespace RelayTunnelPrivate
{
	// The frame format, as in the server's internal/protocol package.
	constexpr uint8 Magic[4] = { 'C', 'C', 'R', '1' };
	constexpr int32 HeaderSize = 5;
	constexpr int32 DataHeaderSize = HeaderSize + 4;

	constexpr uint8 TypeRegister = 0x01;
	constexpr uint8 TypeRegisterOK = 0x02;
	constexpr uint8 TypeData = 0x03;
	constexpr uint8 TypeClientGone = 0x04;
	constexpr uint8 TypeRejected = 0x05;

	/** Bigger than any packet the game sends, and the most the relay forwards. */
	constexpr int32 BufferSize = 2048;

	/** Registering again this often keeps the session alive on the server and the router's mapping open. */
	constexpr double RegisterInterval = 5.0;

	/** Until the relay answers, ask more often. */
	constexpr double FirstRegisterInterval = 1.0;

	/** The relay forgets quiet players after 60 seconds and says so; this cleans up if that message is lost. */
	constexpr double ClientIdleTimeout = 120.0;

	/** The most players the tunnel keeps sockets for, matching the relay's own limit. */
	constexpr int32 MaxClients = 32;

	/** How long the thread waits for the relay when nothing is happening. Players' packets are checked in between. */
	const FTimespan IdleWait = FTimespan::FromMilliseconds(1);

	constexpr int32 SocketBufferBytes = 256 * 1024;

	void WriteHeader(uint8* Buffer, uint8 Type)
	{
		FMemory::Memcpy(Buffer, Magic, sizeof(Magic));
		Buffer[4] = Type;
	}

	void WriteUint32(uint8* Buffer, uint32 Value)
	{
		Buffer[0] = static_cast<uint8>(Value >> 24);
		Buffer[1] = static_cast<uint8>(Value >> 16);
		Buffer[2] = static_cast<uint8>(Value >> 8);
		Buffer[3] = static_cast<uint8>(Value);
	}

	uint32 ReadUint32(const uint8* Buffer)
	{
		return (static_cast<uint32>(Buffer[0]) << 24) | (static_cast<uint32>(Buffer[1]) << 16)
			| (static_cast<uint32>(Buffer[2]) << 8) | static_cast<uint32>(Buffer[3]);
	}
}

namespace RelayPrivate = RelayTunnelPrivate;

FRelayHostTunnel::FRelayHostTunnel(const FString& InRelayHost, int32 InTunnelPort, const FString& InHostToken)
	: RelayHost(InRelayHost)
	, TunnelPort(InTunnelPort)
	, HostToken(InHostToken)
{
}

FRelayHostTunnel::~FRelayHostTunnel()
{
	Shutdown();
}

bool FRelayHostTunnel::Start()
{
	if (Thread)
	{
		return true;
	}

	SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!SocketSubsystem)
	{
		return false;
	}

	bStopping.store(false);
	Thread = FRunnableThread::Create(this, TEXT("RelayHostTunnel"), 0, TPri_AboveNormal);
	return Thread != nullptr;
}

void FRelayHostTunnel::Shutdown()
{
	if (Thread)
	{
		Stop();
		Thread->WaitForCompletion();
		delete Thread;
		Thread = nullptr;
	}
}

/**
 * Looks up the relay, then relays until stopped. Sockets are made and destroyed on this thread.
 */
uint32 FRelayHostTunnel::Run()
{
	if (!ResolveRelay())
	{
		bFailed.store(true);
		return 1;
	}

	TSharedRef<FInternetAddr> AnyAddress = SocketSubsystem->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
	AnyAddress->SetAnyAddress();
	AnyAddress->SetPort(0);

	TunnelSocket = MakeSocket(TEXT("RelayHostTunnel"), *AnyAddress);
	if (!TunnelSocket)
	{
		UE_LOG(LogRelayTunnel, Error, TEXT("Could not open the tunnel's socket."));
		bFailed.store(true);
		return 1;
	}

	ListenAddress = SocketSubsystem->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
	ListenAddress->SetLoopbackAddress();

	UE_LOG(LogRelayTunnel, Log, TEXT("Connecting to the relay at %s."), *RelayAddress->ToString(true));

	double LastRegister = -RelayPrivate::RegisterInterval;
	double LastIdleCheck = FPlatformTime::Seconds();

	while (!bStopping.load() && !bRejected.load())
	{
		const double Now = FPlatformTime::Seconds();
		const double Interval = bRegistered.load() ? RelayPrivate::RegisterInterval : RelayPrivate::FirstRegisterInterval;
		if (Now - LastRegister >= Interval)
		{
			SendRegister();
			LastRegister = Now;
		}

		if (Now - LastIdleCheck >= 10.0)
		{
			RemoveIdleClients(Now);
			LastIdleCheck = Now;
		}

		const bool bFromRelay = ReceiveFromRelay();
		const bool bFromListenServer = ReceiveFromListenServer();

		if (!bFromRelay && !bFromListenServer)
		{
			// Wakes as soon as the relay sends something; players' packets wait at most this long.
			TunnelSocket->Wait(ESocketWaitConditions::WaitForRead, RelayPrivate::IdleWait);
		}
	}

	for (TPair<uint32, FClient>& Client : Clients)
	{
		DestroySocket(Client.Value.Socket);
	}
	Clients.Empty();
	DestroySocket(TunnelSocket);

	UE_LOG(LogRelayTunnel, Log, TEXT("Tunnel closed."));
	return 0;
}

bool FRelayHostTunnel::ResolveRelay()
{
	const FAddressInfoResult Result = SocketSubsystem->GetAddressInfo(
		*RelayHost, nullptr, EAddressInfoFlags::Default, FNetworkProtocolTypes::IPv4, ESocketType::SOCKTYPE_Datagram);

	if (Result.ReturnCode != SE_NO_ERROR || Result.Results.IsEmpty())
	{
		UE_LOG(LogRelayTunnel, Error, TEXT("Could not find the online server's address (%s)."), *RelayHost);
		return false;
	}

	RelayAddress = Result.Results[0].Address->Clone();
	RelayAddress->SetPort(TunnelPort);
	return true;
}

FSocket* FRelayHostTunnel::MakeSocket(const TCHAR* Description, const FInternetAddr& BindAddress) const
{
	FSocket* Socket = SocketSubsystem->CreateSocket(NAME_DGram, Description, FNetworkProtocolTypes::IPv4);
	if (!Socket)
	{
		return nullptr;
	}

	int32 ActualSize = 0;
	Socket->SetNonBlocking(true);
	Socket->SetReceiveBufferSize(RelayPrivate::SocketBufferBytes, ActualSize);
	Socket->SetSendBufferSize(RelayPrivate::SocketBufferBytes, ActualSize);

	if (!Socket->Bind(BindAddress))
	{
		SocketSubsystem->DestroySocket(Socket);
		return nullptr;
	}

	return Socket;
}

void FRelayHostTunnel::DestroySocket(FSocket*& Socket) const
{
	if (Socket)
	{
		Socket->Close();
		SocketSubsystem->DestroySocket(Socket);
		Socket = nullptr;
	}
}

void FRelayHostTunnel::SendRegister()
{
	const FTCHARToUTF8 Token(*HostToken);

	TArray<uint8, TInlineAllocator<128>> Frame;
	Frame.SetNumUninitialized(RelayPrivate::HeaderSize + Token.Length());
	RelayPrivate::WriteHeader(Frame.GetData(), RelayPrivate::TypeRegister);
	FMemory::Memcpy(Frame.GetData() + RelayPrivate::HeaderSize, Token.Get(), Token.Length());

	int32 Sent = 0;
	TunnelSocket->SendTo(Frame.GetData(), Frame.Num(), Sent, *RelayAddress);
}

bool FRelayHostTunnel::ReceiveFromRelay()
{
	uint8 Buffer[RelayPrivate::BufferSize];
	TSharedRef<FInternetAddr> From = SocketSubsystem->CreateInternetAddr();
	bool bReceivedAny = false;

	int32 Read = 0;
	while (TunnelSocket->RecvFrom(Buffer, sizeof(Buffer), Read, *From))
	{
		// Only the relay may talk to the tunnel.
		if (From->CompareEndpoints(*RelayAddress))
		{
			HandleRelayFrame(Buffer, Read);
		}
		bReceivedAny = true;
	}

	return bReceivedAny;
}

void FRelayHostTunnel::HandleRelayFrame(const uint8* Data, int32 Size)
{
	if (Size < RelayPrivate::HeaderSize || FMemory::Memcmp(Data, RelayPrivate::Magic, sizeof(RelayPrivate::Magic)) != 0)
	{
		return;
	}

	switch (Data[4])
	{
	case RelayPrivate::TypeRegisterOK:
		if (!bRegistered.exchange(true))
		{
			UE_LOG(LogRelayTunnel, Log, TEXT("The relay accepted the tunnel. Players can join."));
		}
		break;

	case RelayPrivate::TypeRejected:
		UE_LOG(LogRelayTunnel, Warning, TEXT("The relay no longer knows this game. Was the online server restarted?"));
		bRejected.store(true);
		break;

	case RelayPrivate::TypeData:
	{
		const int32 Port = ListenPort.load();
		if (Size < RelayPrivate::DataHeaderSize || Port <= 0)
		{
			return;
		}

		FClient* Client = FindOrAddClient(RelayPrivate::ReadUint32(Data + RelayPrivate::HeaderSize));
		if (!Client)
		{
			return;
		}

		Client->LastActive = FPlatformTime::Seconds();
		ListenAddress->SetPort(Port);

		int32 Sent = 0;
		Client->Socket->SendTo(Data + RelayPrivate::DataHeaderSize, Size - RelayPrivate::DataHeaderSize, Sent, *ListenAddress);
		break;
	}

	case RelayPrivate::TypeClientGone:
		if (Size >= RelayPrivate::DataHeaderSize)
		{
			RemoveClient(RelayPrivate::ReadUint32(Data + RelayPrivate::HeaderSize));
		}
		break;

	default:
		break;
	}
}

bool FRelayHostTunnel::ReceiveFromListenServer()
{
	uint8 Buffer[RelayPrivate::BufferSize];
	TSharedRef<FInternetAddr> From = SocketSubsystem->CreateInternetAddr();
	bool bReceivedAny = false;

	for (TPair<uint32, FClient>& Client : Clients)
	{
		int32 Read = 0;
		while (Client.Value.Socket->RecvFrom(Buffer + RelayPrivate::DataHeaderSize, sizeof(Buffer) - RelayPrivate::DataHeaderSize, Read, *From))
		{
			RelayPrivate::WriteHeader(Buffer, RelayPrivate::TypeData);
			RelayPrivate::WriteUint32(Buffer + RelayPrivate::HeaderSize, Client.Key);

			int32 Sent = 0;
			TunnelSocket->SendTo(Buffer, RelayPrivate::DataHeaderSize + Read, Sent, *RelayAddress);

			Client.Value.LastActive = FPlatformTime::Seconds();
			bReceivedAny = true;
		}
	}

	return bReceivedAny;
}

FRelayHostTunnel::FClient* FRelayHostTunnel::FindOrAddClient(uint32 ClientId)
{
	if (FClient* Existing = Clients.Find(ClientId))
	{
		return Existing;
	}

	if (Clients.Num() >= RelayPrivate::MaxClients)
	{
		return nullptr;
	}

	TSharedRef<FInternetAddr> LocalAddress = SocketSubsystem->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
	LocalAddress->SetLoopbackAddress();
	LocalAddress->SetPort(0);

	FSocket* Socket = MakeSocket(TEXT("RelayHostTunnelClient"), *LocalAddress);
	if (!Socket)
	{
		UE_LOG(LogRelayTunnel, Warning, TEXT("Could not open a socket for player %u."), ClientId);
		return nullptr;
	}

	UE_LOG(LogRelayTunnel, Log, TEXT("Player %u connected through the relay."), ClientId);

	FClient& Client = Clients.Add(ClientId);
	Client.Socket = Socket;
	Client.LastActive = FPlatformTime::Seconds();
	return &Client;
}

void FRelayHostTunnel::RemoveClient(uint32 ClientId)
{
	if (FClient* Client = Clients.Find(ClientId))
	{
		UE_LOG(LogRelayTunnel, Log, TEXT("Player %u left the relay."), ClientId);
		DestroySocket(Client->Socket);
		Clients.Remove(ClientId);
	}
}

void FRelayHostTunnel::RemoveIdleClients(double Now)
{
	TArray<uint32, TInlineAllocator<8>> Idle;
	for (const TPair<uint32, FClient>& Client : Clients)
	{
		if (Now - Client.Value.LastActive > RelayPrivate::ClientIdleTimeout)
		{
			Idle.Add(Client.Key);
		}
	}

	for (const uint32 ClientId : Idle)
	{
		RemoveClient(ClientId);
	}
}
